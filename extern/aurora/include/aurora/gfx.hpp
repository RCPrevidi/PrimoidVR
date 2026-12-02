#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include <webgpu/webgpu_cpp.h>

namespace aurora::gfx {

inline constexpr size_t InlineDrawPayloadSize = 160;
inline constexpr size_t MaxColorAttachments = 8;
inline constexpr uint32_t SceneColorAttachmentIndex = 0;

enum class ColorAttachmentSemantic : uint8_t {
  SceneColor,
  Normal,
  Auxiliary,
};

struct ColorAttachmentLayout {
  ColorAttachmentSemantic semantic = ColorAttachmentSemantic::Auxiliary;
  wgpu::TextureFormat format = wgpu::TextureFormat::Undefined;
  uint32_t width = 0;
  uint32_t height = 0;
};

struct RenderTargetLayout {
  uint64_t key = 0;
  uint32_t colorAttachmentCount = 0;
  std::array<ColorAttachmentLayout, MaxColorAttachments> colorAttachments{};
  wgpu::TextureFormat depthStencilFormat = wgpu::TextureFormat::Undefined;
  uint32_t sampleCount = 1;
};

using DrawTypeId = uint64_t;
inline constexpr DrawTypeId InvalidDrawType = 0;

struct Range {
  uint32_t offset = 0;
  uint32_t size = 0;

  bool operator==(const Range& rhs) const { return offset == rhs.offset && size == rhs.size; }
  bool operator!=(const Range& rhs) const { return !(*this == rhs); }
};

struct DrawContext {
  wgpu::Device device;
  wgpu::Queue queue;
  wgpu::Buffer vertexBuffer;
  wgpu::Buffer indexBuffer;
  wgpu::Buffer uniformBuffer;
  wgpu::Buffer storageBuffer;
  RenderTargetLayout layout;
  int32_t eye = -1;
};

using DrawCallback = void (*)(const DrawContext& ctx, const wgpu::RenderPassEncoder& pass, const void* payload,
                              size_t payloadSize, void* userdata);

struct DrawTypeDescriptor {
  const char* label = nullptr;
  DrawCallback draw = nullptr;
  void* userdata = nullptr;
  bool replayPerEye = false;
};

wgpu::Device device() noexcept;
wgpu::Queue queue() noexcept;
wgpu::TextureFormat color_format() noexcept;
wgpu::TextureFormat depth_format() noexcept;
uint32_t sample_count() noexcept;
RenderTargetLayout scene_render_target_layout() noexcept;
bool uses_reversed_z() noexcept;

DrawTypeId register_draw_type(const DrawTypeDescriptor& desc);
void unregister_draw_type(DrawTypeId type) noexcept;
bool push_custom_draw(DrawTypeId type, const void* payload, size_t payloadSize);

using EncoderTaskId = uint64_t;
inline constexpr EncoderTaskId InvalidEncoderTask = 0;

struct EncoderTaskContext {
  wgpu::Device device;
  wgpu::Queue queue;
  wgpu::Buffer vertexBuffer;
  wgpu::Buffer indexBuffer;
  wgpu::Buffer uniformBuffer;
  wgpu::Buffer storageBuffer;
};

struct EncoderTaskCompletionContext {
  wgpu::Device device;
  wgpu::Queue queue;
};

using EncoderTaskCallback = void (*)(const EncoderTaskContext& ctx, const wgpu::CommandEncoder& cmd,
                                     const void* payload, size_t payloadSize, void* userdata);

using EncoderTaskCompletionCallback = void (*)(const EncoderTaskCompletionContext& ctx, const void* payload,
                                               size_t payloadSize, void* userdata);

struct EncoderTaskDescriptor {
  const char* label = nullptr;
  EncoderTaskCallback callback = nullptr;
  void* userdata = nullptr;
  EncoderTaskCompletionCallback afterSubmit = nullptr;
};

EncoderTaskId register_encoder_task_type(const EncoderTaskDescriptor& desc);
void unregister_encoder_task_type(EncoderTaskId type) noexcept;
bool push_encoder_task(EncoderTaskId type, const void* payload, size_t payloadSize);

Range push_verts(const uint8_t* data, size_t length, size_t alignment);
Range push_indices(const uint8_t* data, size_t length, size_t alignment);
Range push_uniform(const uint8_t* data, size_t length);
Range push_storage(const uint8_t* data, size_t length);

struct ResolveDesc {
  bool color = true;
  bool depth = false;
};

struct ResolvedTargets {
  wgpu::TextureView color;
  wgpu::TextureView depth;
  wgpu::TextureFormat colorFormat = wgpu::TextureFormat::Undefined;
  uint32_t width = 0;
  uint32_t height = 0;
};

bool resolve_pass(const ResolveDesc& desc, ResolvedTargets& out);

bool create_pass(uint32_t width, uint32_t height);

bool is_offscreen() noexcept;

uint32_t current_frame() noexcept;

void synchronize();

}
