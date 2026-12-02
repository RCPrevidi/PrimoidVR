#pragma once

#include "stereo_frame.hpp"
#include "stereo_replay.hpp"
#include "types.hpp"
#include "hdr_tone.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace aurora::gfx::clear {
struct PipelineConfig;
}
namespace aurora::gx {
struct PipelineConfig;
}

namespace aurora::gfx::detail {

struct FramePacket;

struct RecordedFrame {
  FramePacket* packet;
  size_t frameSlot;
};

void begin_recording(FramePacket& packet, size_t frameSlot);
RecordedFrame end_recording();
void shutdown_recording();
void increment_merged_draw_count(uint32_t count = 1) noexcept;

namespace testing {
void suppress_render_worker(bool suppress) noexcept;
void seed_offscreen_cache(uint32_t width, uint32_t height, wgpu::TextureFormat colorFormat,
                          wgpu::TextureFormat depthFormat);
}

}

namespace aurora::gfx {
struct ColorPassDescriptor {
  const char* label = nullptr;
  wgpu::TextureView colorView;
  wgpu::TextureView resolveView;
  wgpu::TextureFormat colorFormat = wgpu::TextureFormat::Undefined;
  wgpu::TextureView depthStencilView;
  wgpu::TextureFormat depthStencilFormat = wgpu::TextureFormat::Undefined;
  wgpu::Extent3D targetSize;
  uint32_t sampleCount = 1;
  wgpu::LoadOp colorLoadOp = wgpu::LoadOp::Clear;
  wgpu::StoreOp colorStoreOp = wgpu::StoreOp::Store;
  wgpu::Color clearColor{0.f, 0.f, 0.f, 0.f};
  bool hasDepth = false;
  wgpu::LoadOp depthLoadOp = wgpu::LoadOp::Undefined;
  wgpu::StoreOp depthStoreOp = wgpu::StoreOp::Undefined;
  float depthClearValue = 0.f;
  bool hasStencil = false;
  wgpu::LoadOp stencilLoadOp = wgpu::LoadOp::Undefined;
  wgpu::StoreOp stencilStoreOp = wgpu::StoreOp::Undefined;
  uint32_t stencilClearValue = 0;
};

void finish();
void set_final_pass_mono_unneeded(bool unneeded) noexcept;
void set_stereo_diagnostics(bool enabled) noexcept;
void begin_color_pass(const ColorPassDescriptor& desc);
void end_color_pass();
void queue_texture_copy(wgpu::TexelCopyTextureInfo src, wgpu::TexelCopyTextureInfo dst, wgpu::Extent3D size);
void begin_offscreen(uint32_t width, uint32_t height);
void end_offscreen();
uint32_t get_sample_count() noexcept;
RenderTargetLayout get_render_target_layout() noexcept;
bool set_scene_hdr(bool on, bool pause = false);
bool scene_hdr_active() noexcept;
bool scene_hdr_pass_active() noexcept;
bool display_efb_pass_active() noexcept;
void clear_caches() noexcept;
void clear_offscreen_cache() noexcept;
bool recording_active() noexcept;

namespace tex_palette_conv {
struct ConvRequest;
}
void queue_palette_conv(tex_palette_conv::ConvRequest req);

inline constexpr Range OverflowRange{UINT32_MAX, 0};
constexpr bool overflowed(const Range& range) noexcept { return range.offset == OverflowRange.offset; }

Range push_verts(const uint8_t* data, size_t length, size_t alignment);
template <typename T>
Range push_verts(ArrayRef<T> data, size_t alignment) {
  return push_verts(reinterpret_cast<const uint8_t*>(data.data()), data.size() * sizeof(T), alignment);
}
Range push_indices(const uint8_t* data, size_t length, size_t alignment);
ByteBuffer* staging_verts() noexcept;
ByteBuffer* staging_indices() noexcept;
template <typename T>
Range push_indices(ArrayRef<T> data, size_t alignment) {
  return push_indices(reinterpret_cast<const uint8_t*>(data.data()), data.size() * sizeof(T), alignment);
}
Range push_uniform(const uint8_t* data, size_t length);
Range map_uniform(uint8_t*& out);
void unmap_uniform(Range& range, size_t length);
template <typename T>
Range push_uniform(const T& data) {
  return push_uniform(reinterpret_cast<const uint8_t*>(&data), sizeof(T));
}
Range push_storage(const uint8_t* data, size_t length);
template <typename T>
Range push_storage(ArrayRef<T> data) {
  return push_storage(reinterpret_cast<const uint8_t*>(data.data()), data.size() * sizeof(T));
}
template <typename T>
Range push_storage(const T& data) {
  return push_storage(reinterpret_cast<const uint8_t*>(&data), sizeof(T));
}
Range push_texture_data(const uint8_t* data, uint32_t bytesPerRow, uint32_t rowsPerImage);

template <typename DrawData>
void push_draw_command(DrawData data);
bool record_encoder_task(uint64_t type, const void* payload, size_t payloadSize);
enum class DepthAfter : uint8_t {
  Load,
  Clear,
  IfUnread,
};
bool record_encoder_task_overwriting(uint64_t type, const void* payload, size_t payloadSize, uint64_t drawType,
                                     DepthAfter depth = DepthAfter::Load, const void* drawPayload = nullptr,
                                     size_t drawPayloadSize = 0, bool leaveSceneHdr = false);
template <typename DrawData>
DrawData* get_last_draw_command();
template <typename PipelineConfig>
PipelineRef pipeline_ref(const PipelineConfig& config);
PipelineRef pipeline_ref(const gx::PipelineConfig& config, bool blocking);

struct ResolveHdr {
  hdr::Tone tone{};
  bool linear = false;
};
void resolve_pass_into(TextureHandle texture, ClipRect rect, bool clearColor, bool clearAlpha, bool clearDepth,
                       Vec4<float> clearColorValue, float clearDepthValue, GXTexFmt resolveFormat = GX_TF_RGBA8,
                       int probeFace = -1, bool resolveMips = false, const ResolveHdr* hdr = nullptr,
                       bool opaqueAlpha = false);
bool resolve_scene_copy(TextureHandle color, const ResolveHdr* hdr, wgpu::TextureView& depth);
bool resolve_display_linear_copy(TextureHandle color);
void defer_thermal_mono(uint32_t slot) noexcept;
void request_scene_eye_mips(const std::array<bool, 2>& eyes) noexcept;
namespace vfx {
wgpu::TextureView scene_copy_view(bool hdr) noexcept;
}
size_t current_frame_slot() noexcept;
uint32_t align_uniform(uint32_t value);
Vec2<uint32_t> get_render_target_size() noexcept;
void set_viewport(const Viewport& viewport) noexcept;
void set_scissor(const ClipRect& scissor) noexcept;
void push_debug_group(std::string label);
void insert_debug_marker(std::string label);

struct StereoUniformLayout;
void set_frame_stereo(const StereoFrameState& state) noexcept;
StereoFrameState recorded_stereo_state() noexcept;
void set_stereo_draw_route(uint8_t route) noexcept;
bool recording_multiview() noexcept;
PipelineRef clear_multiview_pipeline_ref(const clear::PipelineConfig& config) noexcept;
uint8_t stereo_draw_route() noexcept;
void set_stereo_eye_mask(uint8_t mask) noexcept;
uint8_t stereo_eye_mask() noexcept;
void set_stereo_head_locked_plane(float tanHalfWidth, float tanHalfHeight, float distance) noexcept;
stereo_replay::HeadLockedPlane stereo_head_locked_plane() noexcept;
struct StereoPlacement3D {
  float scale = 1.0f;
  float x = 0.0f;
  float y = 0.0f;
  float z = 0.0f;
  float headX = 0.0f;
  float headY = 0.0f;
  float headZ = 0.0f;
  float follow = 0.0f;
  bool operator==(const StereoPlacement3D&) const = default;
};
void set_stereo_placement_3d(const StereoPlacement3D& placement) noexcept;
StereoPlacement3D stereo_placement_3d() noexcept;
struct StereoScreenTexMtx {
  uint8_t texSlot = 0xFF;
  uint8_t pnSlot = 0;
};
void set_stereo_screen_tex_mtx(uint8_t texSlot, uint8_t pnSlot) noexcept;
StereoScreenTexMtx stereo_screen_tex_mtx() noexcept;
std::array<uint32_t, 2> stage_stereo_uniforms(const uint8_t* mono, Range monoRange,
                                              const StereoUniformLayout& layout) noexcept;
uint8_t stereo_multiview_mode() noexcept;
enum class StereoCustomEyes : uint8_t { Skip, Same, PerEye };
struct StereoCustomEye {
  Mat4x4<float> projection{};
  Mat3x4<float> viewFromCenter{};
  float positionScaleXY = 1.0f;
  float positionScaleZ = 1.0f;
  uint32_t width = 0;
  uint32_t height = 0;
};
StereoCustomEyes stereo_custom_eyes(bool perspective,
                                    std::array<StereoCustomEye, AURORA_STEREO_EYE_COUNT>& eyes) noexcept;
}
