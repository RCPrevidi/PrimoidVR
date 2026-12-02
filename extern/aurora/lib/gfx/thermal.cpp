#include "thermal.hpp"

#include "../logging.hpp"
#include "../webgpu/gpu.hpp"
#include "../webgpu/gpu_prof.hpp"
#include "hdr_tone.hpp"
#include "recording.hpp"
#include "render_worker.hpp"
#include "stereo_eyes.hpp"
#include "stereo_shadow.hpp"

#include <aurora/gfx.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>
#include "texture_sites.hpp"

namespace aurora::gfx::thermal {
namespace {
Module Log("aurora::gfx::thermal");
using webgpu::g_device;

constexpr wgpu::TextureFormat TargetFormat = wgpu::TextureFormat::RGBA16Float;
constexpr uint32_t NoiseSize = 64;
constexpr size_t LutBytes = 256 * 4 * 4;

constexpr uint32_t MonoView = 0;
constexpr uint32_t ViewCount = 1 + AURORA_STEREO_EYE_COUNT;
static_assert(ViewCount == 3, "the per-view labels below name two eyes");
constexpr std::array<const char*, ViewCount> ViewNames{"mono", "eye 0", "eye 1"};

struct PassLabels {
  const char* cold;
  const char* copy;
  const char* hot;
  const char* blurH;
  const char* blurV;
  const char* ghost;
  const char* upscale;
};
constexpr std::array<PassLabels, ViewCount> Labels{{
    {"Thermal cold", "Thermal opaque copy", "Thermal hot", "Thermal blur H", "Thermal blur V", "Thermal ghost",
     "Thermal upscale"},
    {"Thermal cold e0", "Thermal opaque copy e0", "Thermal hot e0", "Thermal blur H e0", "Thermal blur V e0",
     "Thermal ghost e0", "Thermal upscale e0"},
    {"Thermal cold e1", "Thermal opaque copy e1", "Thermal hot e1", "Thermal blur H e1", "Thermal blur V e1",
     "Thermal ghost e1", "Thermal upscale e1"},
}};

constexpr const char* SourceHead = R"(
struct Uniforms {
  tone: array<vec4f, 3>,
  v: vec4f,
  r: vec4f,
  rt: vec4f,  // the target's region this frame (w, h) and the previous frame's
  fb: vec4f,  // the frame's size, the target's allocation
};
@group(0) @binding(0) var<uniform> u: Uniforms;
@group(0) @binding(1) var src: texture_2d<f32>;
@group(0) @binding(2) var lutTex: texture_2d<f32>;
@group(0) @binding(3) var noiseTex: texture_2d<f32>;
@group(0) @binding(4) var prevTex: texture_2d<f32>;
@group(0) @binding(5) var clampSamp: sampler;
@group(0) @binding(6) var repeatSamp: sampler;

struct VertexOutput {
  @builtin(position) pos: vec4f,
};

@vertex
fn vs_main(@builtin(vertex_index) i: u32) -> VertexOutput {
  var corners = array<vec2f, 3>(vec2f(-1.0, -1.0), vec2f(3.0, -1.0), vec2f(-1.0, 3.0));
  var out: VertexOutput;
  out.pos = vec4f(corners[i], 0.0, 1.0);
  return out;
}
)";

constexpr const char* HdrIo = R"(
// The HDR scene holds the exposed linear light itself; the result goes back as it is, for the
// post's tonemap to encode once.
fn scene(uv: vec2f) -> vec3f {
  return textureSampleLevel(src, clampSamp, uv, 0.0).rgb;
}
fn enc(c: vec3f) -> vec3f { return c; }
)";

constexpr const char* LdrIo = R"(
fn scene(uv: vec2f) -> vec3f {
  return hdr_exposed(textureSampleLevel(src, clampSamp, uv, 0.0).rgb, u.tone[0], u.tone[1], u.tone[2]);
}
fn enc(c: vec3f) -> vec3f { return hdr_post_tone(c, u.tone[0], u.tone[1], u.tone[2]); }
)";

constexpr const char* SourceBody = R"(
@fragment
fn fs_cold(@builtin(position) pos: vec4f) -> @location(0) vec4f {
  let size = u.fb.xy;
  let uv = pos.xy / size;
  // uv scale = viewport width / noise width (0xfb1aa0); the R8 noise reads as (r, 0).
  let n = textureSampleLevel(noiseTex, repeatSamp, uv * (size.x / 64.0) + u.r.xy, 0.0).r;
  let off = vec2f(n, 0.0) * 0.02 - 0.01;
  let x = scene(uv + vec2f(off.x, -off.y));
  let g = x / (x + vec3f(1.0)) * 0.5;
  return vec4f(enc(g), 1.0);
}

fn lut(v: f32) -> vec3f {
  return textureSampleLevel(lutTex, clampSamp, vec2f(clamp(v, 0.0, 1.0), 0.5), 0.0).rgb;
}

fn luma(c: vec3f) -> f32 { return dot(c, vec3f(0.2126, 0.7152, 0.0722)); }

// The opaque copy at the target's own resolution (CopyOpaqueColorBuffer flags 0, 0xf4a30): Remastered
// renders the scene into the half-resolution target, so each texel holds one scene sample, never an
// average of the full-resolution pixels it covers. The region maps over the whole frame.
@fragment
fn fs_copy(@builtin(position) pos: vec4f) -> @location(0) vec4f {
  let last = vec2i(textureDimensions(src)) - vec2i(1);
  let p = min(vec2i(pos.xy * u.fb.xy / u.rt.xy), last);
  return vec4f(textureLoad(src, p, 0).rgb, 1.0);
}

// Reads the copy at its texel centres: the hot pass draws into a target the copy's size, so the
// bilinear clamp sampler returns exactly one texel.
@fragment
fn fs_hot(@builtin(position) pos: vec4f) -> @location(0) vec4f {
  let x = scene(pos.xy / u.fb.zw);
  let l = luma(x);
  let heat = u.v.y;
  let lut1 = lut(heat * 1.0 + l);
  let lut2 = lut(heat * 0.3 + l);
  let k = 2.0 * l + clamp((heat - 0.8) / 0.2, 0.0, 1.0) * 0.5;
  let col = clamp(lut1 / max(luma(lut1), 1.0 / 255.0) * k, vec3f(0.0), vec3f(1.0));
  let m = smoothstep(0.0, 1.0, clamp((l - 0.45) * 10.0, 0.0, 1.0));
  return vec4f(mix(col, lut2, m), 1.0);
}

// Blur mode 1 (blur_instance 0x187710): a 5-tap binomial (0.0625, 0.25, 0.375, 0.25, 0.0625), one axis
// a pass, taps a texel apart, clamped to the drawn region.
fn blur(pos: vec2f, dir: vec2f) -> vec4f {
  let texel = 1.0 / u.fb.zw;
  let lo = 0.5 * texel;
  let hi = (u.rt.xy - vec2f(0.5)) * texel;
  let uv = pos / u.fb.zw;
  var sum = textureSampleLevel(src, clampSamp, uv, 0.0).rgb * 0.375;
  sum += textureSampleLevel(src, clampSamp, clamp(uv + dir * texel, lo, hi), 0.0).rgb * 0.25;
  sum += textureSampleLevel(src, clampSamp, clamp(uv - dir * texel, lo, hi), 0.0).rgb * 0.25;
  sum += textureSampleLevel(src, clampSamp, clamp(uv + dir * 2.0 * texel, lo, hi), 0.0).rgb * 0.0625;
  sum += textureSampleLevel(src, clampSamp, clamp(uv - dir * 2.0 * texel, lo, hi), 0.0).rgb * 0.0625;
  return vec4f(sum, 1.0);
}

@fragment
fn fs_blur_h(@builtin(position) pos: vec4f) -> @location(0) vec4f { return blur(pos.xy, vec2f(1.0, 0.0)); }

@fragment
fn fs_blur_v(@builtin(position) pos: vec4f) -> @location(0) vec4f { return blur(pos.xy, vec2f(0.0, 1.0)); }

fn target_uv(uvFrame: vec2f, region: vec2f) -> vec2f {
  return clamp(uvFrame * region / u.fb.zw, 0.5 / u.fb.zw, (region - vec2f(0.5)) / u.fb.zw);
}

// The previous frame's target, blended over the new one by the pipeline (alpha 0.6).
@fragment
fn fs_ghost(@builtin(position) pos: vec4f) -> @location(0) vec4f {
  let uv = pos.xy / u.rt.xy;
  return vec4f(textureSampleLevel(prevTex, clampSamp, target_uv(uv, u.rt.zw), 0.0).rgb, 0.6);
}

@fragment
fn fs_upscale(@builtin(position) pos: vec4f) -> @location(0) vec4f {
  let uv = pos.xy / u.fb.xy;
  let col = textureSampleLevel(src, clampSamp, target_uv(uv, u.rt.xy), 0.0).rgb;
  let t = fract(pos.x * 200.0 / u.fb.x);
  let a = clamp(1.0 - 0.2 * (1.0 - abs(1.0 - 2.0 * t)), 0.0, 1.0);
  let s = a * a * (3.0 - 2.0 * a);
  return vec4f(enc(col * s), 1.0);
}
)";

struct Uniforms {
  Params params;
  float rt[4];
  float fb[4];
};
static_assert(sizeof(Uniforms) == 28 * 4);

struct Pipelines {
  wgpu::RenderPipeline cold;
  wgpu::RenderPipeline copy;
  wgpu::RenderPipeline hot;
  wgpu::RenderPipeline ghost;
  wgpu::RenderPipeline blurH;
  wgpu::RenderPipeline blurV;
  wgpu::RenderPipeline upscale;
  wgpu::TextureFormat format = wgpu::TextureFormat::Undefined;
  uint32_t samples = 0;
};

struct CachedGroup {
  WGPUTextureView src = nullptr;
  WGPUTextureView previous = nullptr;
  wgpu::BindGroup group;
};

struct View {
  std::array<wgpu::Texture, 3> targets;
  std::array<wgpu::TextureView, 3> targetViews;
  wgpu::Texture opaqueCopy;
  wgpu::TextureView opaqueCopyView;
  uint32_t targetWidth = 0;
  uint32_t targetHeight = 0;
  uint32_t current = 0;
  uint32_t prevWidth = 0;
  uint32_t prevHeight = 0;
  wgpu::Texture frame;
  wgpu::TextureView frameView;
  wgpu::TextureFormat frameFormat = wgpu::TextureFormat::Undefined;
  uint32_t width = 0;
  uint32_t height = 0;
  bool logged = false;
  bool loggedLdr = false;
  uint32_t loggedWidth = 0;
  uint32_t loggedHeight = 0;
  uint32_t loggedSamples = 0;
  std::array<std::array<CachedGroup, 7>, 8> groups;
};

struct State {
  EncoderTaskId task = InvalidEncoderTask;
  std::array<Pipelines, 2> pipelines;
  wgpu::BindGroupLayout layout;
  wgpu::PipelineLayout pipelineLayout;
  wgpu::Buffer uniforms;
  wgpu::Sampler clampSampler;
  wgpu::Sampler repeatSampler;
  wgpu::Texture lut;
  wgpu::TextureView lutView;
  wgpu::Texture noise;
  wgpu::TextureView noiseView;
  std::array<View, ViewCount> views;
};
State g_state;

std::mutex g_lutMutex;
std::vector<uint8_t> g_lutData;
std::vector<uint8_t> g_noiseData;
bool g_lutUploaded = false;

struct ViewCapture {
  webgpu::TextureWithSampler color;
  webgpu::TextureWithSampler resolved;
};
struct Capture {
  std::array<ViewCapture, ViewCount> views;
  bool ldr = false;
  bool monoDeferred = false;
};

std::array<Params, 8> g_recorded;
std::array<Capture, 8> g_recordedCapture;
constexpr uint64_t SlotStride = 256;
static_assert(sizeof(Uniforms) <= SlotStride);
uint32_t g_nextSlot = 0;

enum class Refusal : uint8_t {
  NoTask,
  NotEfbPass,
  NoTarget,
  Multiview,
  EyeTarget,
  NotRecorded,
  BadTarget,
  Count,
};
constexpr std::array<const char*, size_t(Refusal::Count)> RefusalText{
    "the task is not registered (no thermal gradient imported)",
    "the pass is neither the HDR scene's nor the display EFB's (offscreen or a colour pass)",
    "the HDR scene target has no size",
    "this frame's eye passes are multiview, which the post has no path for",
    "an eye target is not valid: that eye keeps its frame without the post",
    "the encoder task could not be recorded (no active on-screen EFB pass)",
    "a captured target changed format or sample layout before the encode: that view is skipped",
};
struct RefusalLog {
  uint64_t count = 0;
  uint64_t reported = 0;
  std::chrono::steady_clock::time_point last{};
  bool any = false;
};
std::mutex g_refusalMutex;
std::array<RefusalLog, size_t(Refusal::Count)> g_refusals;

void refuse(Refusal reason) {
  const auto now = std::chrono::steady_clock::now();
  std::lock_guard lock(g_refusalMutex);
  auto& entry = g_refusals[size_t(reason)];
  ++entry.count;
  if (entry.any && now - entry.last < std::chrono::seconds(10)) {
    return;
  }
  Log.warn("[vr] thermal post refused: {} ({} time(s) since the last report)", RefusalText[size_t(reason)],
           entry.count - entry.reported);
  entry.reported = entry.count;
  entry.last = now;
  entry.any = true;
}

const Pipelines& ensure_pipelines(bool ldr, wgpu::TextureFormat format, uint32_t samples) {
  Pipelines& set = g_state.pipelines[ldr ? 1 : 0];
  if (set.cold && set.format == format && set.samples == samples) {
    return set;
  }
  if (!g_state.layout) {
    const auto texture = [](uint32_t binding) {
      return wgpu::BindGroupLayoutEntry{
          .binding = binding,
          .visibility = wgpu::ShaderStage::Fragment,
          .texture = {.sampleType = wgpu::TextureSampleType::Float, .viewDimension = wgpu::TextureViewDimension::e2D},
      };
    };
    const auto sampler = [](uint32_t binding) {
      return wgpu::BindGroupLayoutEntry{
          .binding = binding,
          .visibility = wgpu::ShaderStage::Fragment,
          .sampler = {.type = wgpu::SamplerBindingType::Filtering},
      };
    };
    const std::array entries{
        wgpu::BindGroupLayoutEntry{
            .binding = 0,
            .visibility = wgpu::ShaderStage::Fragment,
            .buffer = {.type = wgpu::BufferBindingType::Uniform, .minBindingSize = sizeof(Uniforms)},
        },
        texture(1), texture(2), texture(3), texture(4), sampler(5), sampler(6),
    };
    const wgpu::BindGroupLayoutDescriptor layoutDescriptor{
        .label = "Thermal Post Layout",
        .entryCount = entries.size(),
        .entries = entries.data(),
    };
    g_state.layout = g_device.CreateBindGroupLayout(&layoutDescriptor);
    const wgpu::PipelineLayoutDescriptor pipelineLayoutDescriptor{
        .label = "Thermal Post Pipeline Layout",
        .bindGroupLayoutCount = 1,
        .bindGroupLayouts = &g_state.layout,
    };
    g_state.pipelineLayout = g_device.CreatePipelineLayout(&pipelineLayoutDescriptor);
  }
  const std::string code = source_for(ldr);
  wgpu::ShaderSourceWGSL wgsl{};
  wgsl.code = code.c_str();
  const wgpu::ShaderModuleDescriptor moduleDescriptor{.nextInChain = &wgsl,
                                                      .label = ldr ? "Thermal Post (LDR)" : "Thermal Post"};
  const auto module = g_device.CreateShaderModule(&moduleDescriptor);
  const wgpu::ColorTargetState frameTarget{.format = format, .writeMask = wgpu::ColorWriteMask::All};
  const wgpu::ColorTargetState levelTarget{.format = TargetFormat, .writeMask = wgpu::ColorWriteMask::All};
  const wgpu::BlendState alphaBlend{
      .color = {.operation = wgpu::BlendOperation::Add,
                .srcFactor = wgpu::BlendFactor::SrcAlpha,
                .dstFactor = wgpu::BlendFactor::OneMinusSrcAlpha},
      .alpha = {.operation = wgpu::BlendOperation::Add,
                .srcFactor = wgpu::BlendFactor::Zero,
                .dstFactor = wgpu::BlendFactor::One},
  };
  const wgpu::ColorTargetState ghostTarget{
      .format = TargetFormat, .blend = &alphaBlend, .writeMask = wgpu::ColorWriteMask::All};
  const auto make = [&](const char* label, const char* entry, const wgpu::ColorTargetState* target, uint32_t count) {
    const wgpu::FragmentState fragment{.module = module, .entryPoint = entry, .targetCount = 1, .targets = target};
    const wgpu::RenderPipelineDescriptor descriptor{
        .label = label,
        .layout = g_state.pipelineLayout,
        .vertex = {.module = module, .entryPoint = "vs_main"},
        .primitive = {.topology = wgpu::PrimitiveTopology::TriangleList},
        .multisample = {.count = count, .mask = UINT32_MAX},
        .fragment = &fragment,
    };
    return g_device.CreateRenderPipeline(&descriptor);
  };
  set.cold = make("Thermal Cold", "fs_cold", &frameTarget, samples);
  set.copy = make("Thermal Opaque Copy", "fs_copy", &levelTarget, 1);
  set.hot = make("Thermal Hot", "fs_hot", &levelTarget, 1);
  set.ghost = make("Thermal Ghost", "fs_ghost", &ghostTarget, 1);
  set.blurH = make("Thermal Blur H", "fs_blur_h", &levelTarget, 1);
  set.blurV = make("Thermal Blur V", "fs_blur_v", &levelTarget, 1);
  set.upscale = make("Thermal Upscale", "fs_upscale", &frameTarget, samples);
  set.format = format;
  set.samples = samples;
  if (!g_state.uniforms) {
    const wgpu::BufferDescriptor bufferDescriptor{
        .label = "Thermal Post Uniforms",
        .usage = wgpu::BufferUsage::Uniform | wgpu::BufferUsage::CopyDst,
        .size = SlotStride * g_recorded.size() * ViewCount,
    };
    g_state.uniforms = g_device.CreateBuffer(&bufferDescriptor);
    wgpu::SamplerDescriptor samplerDescriptor{
        .label = "Thermal Post Clamp",
        .addressModeU = wgpu::AddressMode::ClampToEdge,
        .addressModeV = wgpu::AddressMode::ClampToEdge,
        .magFilter = wgpu::FilterMode::Linear,
        .minFilter = wgpu::FilterMode::Linear,
    };
    g_state.clampSampler = g_device.CreateSampler(&samplerDescriptor);
    samplerDescriptor.label = "Thermal Post Repeat";
    samplerDescriptor.addressModeU = wgpu::AddressMode::Repeat;
    samplerDescriptor.addressModeV = wgpu::AddressMode::Repeat;
    samplerDescriptor.magFilter = wgpu::FilterMode::Nearest;
    samplerDescriptor.minFilter = wgpu::FilterMode::Nearest;
    g_state.repeatSampler = g_device.CreateSampler(&samplerDescriptor);
  }
  return set;
}

void ensure_textures(const wgpu::Queue& queue) {
  std::lock_guard lock(g_lutMutex);
  if (!g_state.noise) {
    const wgpu::TextureDescriptor descriptor{
        .label = "Thermal Noise",
        .usage = wgpu::TextureUsage::TextureBinding | wgpu::TextureUsage::CopyDst,
        .size = {NoiseSize, NoiseSize, 1},
        .format = wgpu::TextureFormat::R8Unorm,
    };
    AURORA_NOTE_TEXTURE(&descriptor);
    g_state.noise = g_device.CreateTexture(&descriptor);
    g_state.noiseView = g_state.noise.CreateView();
    g_lutUploaded = false;
  }
  if (!g_state.lut) {
    const wgpu::TextureDescriptor descriptor{
        .label = "Thermal Gradient",
        .usage = wgpu::TextureUsage::TextureBinding | wgpu::TextureUsage::CopyDst,
        .size = {256, 4, 1},
        .format = wgpu::TextureFormat::RGBA8UnormSrgb,
    };
    AURORA_NOTE_TEXTURE(&descriptor);
    g_state.lut = g_device.CreateTexture(&descriptor);
    g_state.lutView = g_state.lut.CreateView();
    g_lutUploaded = false;
  }
  if (!g_lutUploaded && g_lutData.size() == 256 * 4 * 4) {
    const wgpu::TexelCopyTextureInfo dst{.texture = g_state.lut};
    const wgpu::TexelCopyBufferLayout layout{.bytesPerRow = 256 * 4, .rowsPerImage = 4};
    const wgpu::Extent3D size{256, 4, 1};
    queue.WriteTexture(&dst, g_lutData.data(), g_lutData.size(), &layout, &size);
    const wgpu::TexelCopyTextureInfo noiseDst{.texture = g_state.noise};
    const wgpu::TexelCopyBufferLayout noiseLayout{.bytesPerRow = NoiseSize, .rowsPerImage = NoiseSize};
    const wgpu::Extent3D noiseSize{NoiseSize, NoiseSize, 1};
    queue.WriteTexture(&noiseDst, g_noiseData.data(), g_noiseData.size(), &noiseLayout, &noiseSize);
    g_lutUploaded = true;
  }
}

void ensure_targets(View& view, uint32_t width, uint32_t height) {
  if (view.targets[0] && view.targetWidth == width && view.targetHeight == height) {
    return;
  }
  view.targetWidth = width;
  view.targetHeight = height;
  view.prevWidth = view.prevHeight = 0;
  view.groups = {};
  for (size_t i = 0; i < view.targets.size(); ++i) {
    const wgpu::TextureDescriptor descriptor{
        .label = "Thermal Target",
        .usage = wgpu::TextureUsage::RenderAttachment | wgpu::TextureUsage::TextureBinding,
        .size = {width, height, 1},
        .format = TargetFormat,
    };
    AURORA_NOTE_TEXTURE(&descriptor);
    view.targets[i] = g_device.CreateTexture(&descriptor);
    view.targetViews[i] = view.targets[i].CreateView();
  }
  const wgpu::TextureDescriptor copyDescriptor{
      .label = "Thermal Opaque Copy",
      .usage = wgpu::TextureUsage::RenderAttachment | wgpu::TextureUsage::TextureBinding,
      .size = {width, height, 1},
      .format = TargetFormat,
  };
  AURORA_NOTE_TEXTURE(&copyDescriptor);
  view.opaqueCopy = g_device.CreateTexture(&copyDescriptor);
  view.opaqueCopyView = view.opaqueCopy.CreateView();
}

bool ldr_format(wgpu::TextureFormat format) {
  return format == wgpu::TextureFormat::RGBA8Unorm || format == wgpu::TextureFormat::BGRA8Unorm ||
         format == wgpu::TextureFormat::RGB10A2Unorm;
}

bool capture_valid(const ViewCapture& c, bool ldr, uint32_t& samples) {
  if (!c.color.texture || !c.color.view) {
    return false;
  }
  const auto format = c.color.format;
  if (ldr ? !ldr_format(format) : format != webgpu::SceneHdrFormat) {
    return false;
  }
  if (c.color.texture.GetFormat() != format) {
    return false;
  }
  samples = c.color.texture.GetSampleCount();
  if (samples > 1) {
    return c.resolved.texture && c.resolved.view && c.resolved.format == format &&
           c.resolved.texture.GetFormat() == format && c.resolved.texture.GetSampleCount() == 1 &&
           c.resolved.size.width == c.color.size.width && c.resolved.size.height == c.color.size.height;
  }
  return true;
}

void ensure_frame(View& view, uint32_t width, uint32_t height, wgpu::TextureFormat format) {
  if (view.frame && view.width == width && view.height == height && view.frameFormat == format) {
    return;
  }
  view.width = width;
  view.height = height;
  view.frameFormat = format;
  view.groups = {};
  const wgpu::TextureDescriptor descriptor{
      .label = "Thermal Post Frame Copy",
      .usage = wgpu::TextureUsage::TextureBinding | wgpu::TextureUsage::CopyDst,
      .size = {width, height, 1},
      .format = format,
  };
  AURORA_NOTE_TEXTURE(&descriptor);
  view.frame = g_device.CreateTexture(&descriptor);
  view.frameView = view.frame.CreateView();
}

void encode_view(const wgpu::Queue& queue, const wgpu::CommandEncoder& cmd, const Params& params,
                 const ViewCapture& capture, bool ldr, uint32_t slot, uint32_t viewIndex) {
  uint32_t samples = 1;
  if (!capture_valid(capture, ldr, samples)) {
    refuse(Refusal::BadTarget);
    return;
  }
  View& view = g_state.views[viewIndex];
  const PassLabels& labels = Labels[viewIndex];
  const auto& source = samples > 1 ? capture.resolved : capture.color;
  const auto& target = capture.color;
  const auto& resolveTarget = capture.resolved;
  const auto format = capture.color.format;
  const uint32_t width = source.size.width;
  const uint32_t height = source.size.height;
  if (width == 0 || height == 0 || !source.texture || !target.view) {
    refuse(Refusal::BadTarget);
    return;
  }
  const bool hot = params.v[0] == 1.f;
  const Pipelines& pipelines = ensure_pipelines(ldr, format, samples);
  ensure_frame(view, width, height, format);
  const uint32_t fullWidth = std::max(1u, width >> 1);
  const uint32_t fullHeight = std::max(1u, height >> 1);
  ensure_targets(view, fullWidth, fullHeight);
  if (!view.logged || view.loggedLdr != ldr || view.loggedWidth != width || view.loggedHeight != height ||
      view.loggedSamples != samples) {
    Log.info("[vr] thermal post: view {} {} {}x{} {}x, history {}x{}", ViewNames[viewIndex], ldr ? "LDR" : "HDR",
             width, height, samples, fullWidth, fullHeight);
    view.logged = true;
    view.loggedLdr = ldr;
    view.loggedWidth = width;
    view.loggedHeight = height;
    view.loggedSamples = samples;
  }

  float scale = 1.f;
  if (params.v[2] < 0.5f) {
    scale = float(int(std::max(params.v[2], 0.f) / 0.5f * 6.f) + 1) / 6.f;
  }
  const uint32_t regionWidth = std::max(1u, uint32_t(float(fullWidth) * scale));
  const uint32_t regionHeight = std::max(1u, uint32_t(float(fullHeight) * scale));

  Uniforms uniforms{};
  uniforms.params = params;
  uniforms.rt[0] = float(regionWidth);
  uniforms.rt[1] = float(regionHeight);
  uniforms.rt[2] = float(view.prevWidth ? view.prevWidth : regionWidth);
  uniforms.rt[3] = float(view.prevHeight ? view.prevHeight : regionHeight);
  uniforms.fb[0] = float(width);
  uniforms.fb[1] = float(height);
  uniforms.fb[2] = float(fullWidth);
  uniforms.fb[3] = float(fullHeight);
  const uint64_t offset = (uint64_t(slot) * ViewCount + viewIndex) * SlotStride;
  queue.WriteBuffer(g_state.uniforms, offset, &uniforms, sizeof(uniforms));

  const uint32_t cur = view.current;
  const uint32_t prev = cur ^ 1;
  const wgpu::TexelCopyTextureInfo copySource{.texture = source.texture};
  const wgpu::TexelCopyTextureInfo copyTarget{.texture = view.frame};
  const wgpu::Extent3D copySize{width, height, 1};
  cmd.CopyTextureToTexture(&copySource, &copyTarget, &copySize);

  const auto makeGroup = [&](uint32_t kind, const char* label, const wgpu::TextureView& src,
                             const wgpu::TextureView& previous) -> const wgpu::BindGroup& {
    CachedGroup& cached = view.groups[slot][kind];
    if (cached.group && cached.src == src.Get() && cached.previous == previous.Get()) {
      return cached.group;
    }
    const std::array groupEntries{
        wgpu::BindGroupEntry{.binding = 0, .buffer = g_state.uniforms, .offset = offset, .size = sizeof(Uniforms)},
        wgpu::BindGroupEntry{.binding = 1, .textureView = src},
        wgpu::BindGroupEntry{.binding = 2, .textureView = g_state.lutView},
        wgpu::BindGroupEntry{.binding = 3, .textureView = g_state.noiseView},
        wgpu::BindGroupEntry{.binding = 4, .textureView = previous},
        wgpu::BindGroupEntry{.binding = 5, .sampler = g_state.clampSampler},
        wgpu::BindGroupEntry{.binding = 6, .sampler = g_state.repeatSampler},
    };
    const wgpu::BindGroupDescriptor groupDescriptor{
        .label = label,
        .layout = g_state.layout,
        .entryCount = groupEntries.size(),
        .entries = groupEntries.data(),
    };
    cached.src = src.Get();
    cached.previous = previous.Get();
    cached.group = g_device.CreateBindGroup(&groupDescriptor);
    return cached.group;
  };
  const auto drawFrame = [&](const char* label, const wgpu::RenderPipeline& pipeline, const wgpu::BindGroup& group) {
    const wgpu::RenderPassColorAttachment attachment{
        .view = target.view,
        .resolveTarget = samples > 1 ? resolveTarget.view : wgpu::TextureView{},
        .loadOp = wgpu::LoadOp::Clear,
        .storeOp = wgpu::StoreOp::Store,
        .clearValue = {0.0, 0.0, 0.0, 0.0},
    };
    const wgpu::RenderPassDescriptor passDescriptor{
        .label = label,
        .colorAttachmentCount = 1,
        .colorAttachments = &attachment,
        .timestampWrites = webgpu::gpu_prof::pass_writes(label),
    };
    const auto pass = cmd.BeginRenderPass(&passDescriptor);
    pass.SetPipeline(pipeline);
    pass.SetBindGroup(0, group);
    pass.Draw(3);
    pass.End();
  };

  if (!hot) {
    drawFrame(labels.cold, pipelines.cold, makeGroup(0, "Thermal Cold", view.frameView, view.frameView));
    return;
  }
  const auto drawTarget = [&](const char* label, const wgpu::RenderPipeline& pipeline, const wgpu::BindGroup& group,
                              bool clear, uint32_t into) {
    const wgpu::RenderPassColorAttachment attachment{
        .view = view.targetViews[into],
        .loadOp = clear ? wgpu::LoadOp::Clear : wgpu::LoadOp::Load,
        .storeOp = wgpu::StoreOp::Store,
        .clearValue = {0.0, 0.0, 0.0, 0.0},
    };
    const wgpu::RenderPassDescriptor passDescriptor{
        .label = label,
        .colorAttachmentCount = 1,
        .colorAttachments = &attachment,
        .timestampWrites = webgpu::gpu_prof::pass_writes(label),
    };
    const auto pass = cmd.BeginRenderPass(&passDescriptor);
    pass.SetViewport(0.f, 0.f, float(regionWidth), float(regionHeight), 0.f, 1.f);
    pass.SetScissorRect(0, 0, regionWidth, regionHeight);
    pass.SetPipeline(pipeline);
    pass.SetBindGroup(0, group);
    pass.Draw(3);
    pass.End();
  };
  const auto& copyGroup = makeGroup(1, "Thermal Opaque Copy", view.frameView, view.targetViews[prev]);
  {
    const wgpu::RenderPassColorAttachment attachment{
        .view = view.opaqueCopyView,
        .loadOp = wgpu::LoadOp::Clear,
        .storeOp = wgpu::StoreOp::Store,
        .clearValue = {0.0, 0.0, 0.0, 0.0},
    };
    const wgpu::RenderPassDescriptor passDescriptor{
        .label = labels.copy,
        .colorAttachmentCount = 1,
        .colorAttachments = &attachment,
        .timestampWrites = webgpu::gpu_prof::pass_writes(labels.copy),
    };
    const auto pass = cmd.BeginRenderPass(&passDescriptor);
    pass.SetViewport(0.f, 0.f, float(regionWidth), float(regionHeight), 0.f, 1.f);
    pass.SetScissorRect(0, 0, regionWidth, regionHeight);
    pass.SetPipeline(pipelines.copy);
    pass.SetBindGroup(0, copyGroup);
    pass.Draw(3);
    pass.End();
  }
  drawTarget(labels.hot, pipelines.hot, makeGroup(2, "Thermal Hot", view.opaqueCopyView, view.targetViews[prev]), true,
             cur);
  drawTarget(labels.blurH, pipelines.blurH,
             makeGroup(3, "Thermal Blur H", view.targetViews[cur], view.targetViews[prev]), true, 2);
  drawTarget(labels.blurV, pipelines.blurV,
             makeGroup(4, "Thermal Blur V", view.targetViews[2], view.targetViews[prev]), true, cur);
  if (params.v[3] > 0.f && view.prevWidth != 0) {
    drawTarget(labels.ghost, pipelines.ghost, makeGroup(5, "Thermal Ghost", view.frameView, view.targetViews[prev]),
               false, cur);
  }
  drawFrame(labels.upscale, pipelines.upscale,
            makeGroup(6, "Thermal Upscale", view.targetViews[cur], view.targetViews[prev]));
  view.prevWidth = regionWidth;
  view.prevHeight = regionHeight;
  view.current = prev;
}

void encode(const EncoderTaskContext& ctx, const wgpu::CommandEncoder& cmd, const void* payload, size_t payloadSize,
            void*) {
  uint32_t slot = 0;
  if (payloadSize != sizeof(slot)) {
    return;
  }
  std::memcpy(&slot, payload, sizeof(slot));
  slot %= g_recorded.size();
  const Params& params = g_recorded[slot];
  Capture& capture = g_recordedCapture[slot];
  ensure_textures(ctx.queue);
  for (uint32_t viewIndex = 0; viewIndex < ViewCount; ++viewIndex) {
    if (viewIndex == MonoView && capture.monoDeferred) {
      continue;
    }
    if (capture.views[viewIndex].color.texture) {
      encode_view(ctx.queue, cmd, params, capture.views[viewIndex], capture.ldr, slot, viewIndex);
    }
    capture.views[viewIndex] = {};
  }
}
}

std::string source_for(bool ldr) {
  if (!ldr) {
    return std::string{SourceHead} + HdrIo + SourceBody;
  }
  std::string code{hdr::ToneWgsl};
  code += hdr::PostToneWgsl;
  code += SourceHead;
  code += LdrIo;
  code += SourceBody;
  return code;
}

std::string source() { return source_for(false); }

bool set_lut(const uint8_t* rgba, uint32_t size) {
  if (rgba == nullptr || size != LutBytes + NoiseSize * NoiseSize) {
    return false;
  }
  std::lock_guard lock(g_lutMutex);
  g_lutData.assign(rgba, rgba + LutBytes);
  g_noiseData.assign(rgba + LutBytes, rgba + size);
  g_lutUploaded = false;
  return true;
}

bool has_lut() {
  std::lock_guard lock(g_lutMutex);
  return !g_lutData.empty();
}

bool ensure_task() {
  if (!has_lut()) {
    return false;
  }
  if (g_state.task == InvalidEncoderTask) {
    g_state.task = register_encoder_task_type(EncoderTaskDescriptor{.label = "Thermal Post", .callback = encode});
    if (g_state.task == InvalidEncoderTask) {
      Log.warn("could not register the thermal post task");
      return false;
    }
  }
  return true;
}

bool post_available() {
  return !recording_multiview();
}

bool record(const Params& params) {
  if (g_state.task == InvalidEncoderTask) {
    refuse(Refusal::NoTask);
    return false;
  }
  Capture capture{};
  if (scene_hdr_pass_active()) {
    const auto& size = webgpu::g_sceneHdr.size;
    if (size.width == 0 || size.height == 0) {
      refuse(Refusal::NoTarget);
      return false;
    }
    capture.views[MonoView] = ViewCapture{.color = webgpu::g_sceneHdr, .resolved = webgpu::g_sceneHdrResolved};
  } else if (display_efb_pass_active()) {
    if (recording_multiview()) {
      refuse(Refusal::Multiview);
      return false;
    }
    capture.ldr = true;
    capture.views[MonoView] = ViewCapture{.color = webgpu::g_frameBuffer, .resolved = webgpu::g_frameBufferResolved};
    if (stereo_shadow::active()) {
      for (uint32_t eye = 0; eye < AURORA_STEREO_EYE_COUNT; ++eye) {
        const auto& eyeTarget = stereo_eye_target(eye);
        if (!eyeTarget.valid()) {
          refuse(Refusal::EyeTarget);
          continue;
        }
        capture.views[1 + eye] = ViewCapture{.color = eyeTarget.color, .resolved = eyeTarget.resolved};
        capture.monoDeferred = true;
      }
    }
  } else {
    refuse(Refusal::NotEfbPass);
    return false;
  }
  const uint32_t slot = g_nextSlot++ % g_recorded.size();
  g_recorded[slot] = params;
  g_recordedCapture[slot] = capture;
  if (!record_encoder_task(g_state.task, &slot, sizeof(slot))) {
    refuse(Refusal::NotRecorded);
    return false;
  }
  if (capture.monoDeferred) {
    defer_thermal_mono(slot);
  }
  return true;
}

void encode_mono(const wgpu::CommandEncoder& cmd, uint32_t slot, bool skipped) {
  slot %= g_recorded.size();
  const Params& params = g_recorded[slot];
  Capture& capture = g_recordedCapture[slot];
  if (skipped) {
    if (params.v[0] == 1.f) {
      g_state.views[MonoView].prevWidth = 0;
      g_state.views[MonoView].prevHeight = 0;
    }
  } else if (capture.views[MonoView].color.texture) {
    ensure_textures(webgpu::g_queue);
    encode_view(webgpu::g_queue, cmd, params, capture.views[MonoView], capture.ldr, slot, MonoView);
  }
  capture.views[MonoView] = {};
}

void initialize() {
  render_worker::enqueue_work([] {
    const auto format = webgpu::g_graphicsConfig.surfaceConfiguration.format;
    const uint32_t samples = webgpu::g_graphicsConfig.msaaSamples;
    if (ldr_format(format) && samples != 0) {
      ensure_pipelines(true, format, samples);
    }
  });
}

void shutdown() {
  const auto task = g_state.task;
  g_state = {};
  g_recordedCapture = {};
  g_lutUploaded = false;
  if (task != InvalidEncoderTask) {
    unregister_encoder_task_type(task);
  }
}
}
