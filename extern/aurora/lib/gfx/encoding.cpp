#include "encoding.hpp"
#include "overdraw.hpp"
#include "vis_query.hpp"

#include "frame.hpp"
#include "geometry_buffer.hpp"

#include "clear.hpp"
#include "depth_peek.hpp"
#include "draw_payload.hpp"
#include "stereo_multiview.hpp"
#include "stereo_shadow.hpp"
#include "pipeline_cache.hpp"
#include "resource_cache.hpp"
#include "probe.hpp"
#include "resource_cache.hpp"
#include "tex_copy_conv.hpp"
#include "tex_palette_conv.hpp"
#include "thermal.hpp"
#include "../gx/gx.hpp"
#include "../gx/pipeline.hpp"
#ifdef AURORA_ENABLE_RMLUI
#include "../rmlui/pipeline.hpp"
#endif
#include "../webgpu/gpu.hpp"
#include "../webgpu/gpu_prof.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include <tracy/Tracy.hpp>

namespace aurora::gfx {
using namespace detail;
using webgpu::g_device;
using webgpu::g_queue;

namespace {
constexpr Module Log{"aurora::gfx"};
PipelineRef g_currentPipeline;
WGPUBindGroup g_currentUniform = nullptr;
uint32_t g_currentUniformOffset = 0;
BindGroupRef g_currentTextures = 0;
int8_t g_currentTexturesLayout = -1;
uint64_t g_currentIndexOffset = UINT64_MAX;
uint64_t g_currentIndexSize = 0;
wgpu::IndexFormat g_currentIndexFormat = wgpu::IndexFormat::Uint16;
int8_t g_currentGeometry = -1;
WGPUBuffer g_currentVertexBuffer = nullptr;

void forget_gx_binds() {
  g_currentUniform = nullptr;
  g_currentTextures = 0;
  g_currentTexturesLayout = -1;
  g_currentIndexOffset = UINT64_MAX;
  g_currentIndexSize = 0;
  g_currentGeometry = -1;
  g_currentVertexBuffer = nullptr;
}

void bind_empty_textures(const wgpu::RenderPassEncoder& pass, gx::TextureLayout layout, bool multiview = false) {
  const auto& groups = multiview ? gx::g_emptyMultiviewTextureBindGroups : gx::g_emptyTextureBindGroups;
  const size_t index = layout == gx::TextureLayout::Lean ? 0 : 1;
  pass.SetBindGroup(2, groups[index]);
  g_currentTextures = 0;
  g_currentTexturesLayout = static_cast<int8_t>(index);
}

void bind_frame_geometry(const wgpu::RenderPassEncoder& pass) {
  pass.SetBindGroup(0, resources().staticBindGroup);
  g_currentGeometry = 0;
}

void forget_bound_state() {
  g_currentPipeline = UINTPTR_MAX;
  forget_gx_binds();
}

void apply_viewport(const wgpu::RenderPassEncoder& pass, const Viewport& vp) {
  const float minDepth = gx::UseReversedZ ? 1.f - vp.zfar : vp.znear;
  const float maxDepth = gx::UseReversedZ ? 1.f - vp.znear : vp.zfar;
  pass.SetViewport(vp.left, vp.top, vp.width, vp.height, minDepth, maxDepth);
}

void apply_scissor(const wgpu::RenderPassEncoder& pass, const ClipRect& sc, const wgpu::Extent3D& size) {
  const auto x = std::clamp(static_cast<uint32_t>(sc.x), 0u, size.width);
  const auto y = std::clamp(static_cast<uint32_t>(sc.y), 0u, size.height);
  const auto w = std::clamp(static_cast<uint32_t>(sc.width), 0u, size.width - x);
  const auto h = std::clamp(static_cast<uint32_t>(sc.height), 0u, size.height - y);
  pass.SetScissorRect(x, y, w, h);
}

DrawContext make_draw_context(const RenderPass& passInfo);

void render_stereo_eye_pass_commands(const wgpu::RenderPassEncoder& pass, RenderPass& passInfo, uint32_t eye,
                                     bool multiview = false) {
  const auto& eyePass = passInfo.stereo.eyes[eye];
  const auto& sourceSize = passInfo.colorAttachments[SceneColorAttachmentIndex].size;
  const float scaleX =
      sourceSize.width != 0 ? static_cast<float>(eyePass.size.width) / static_cast<float>(sourceSize.width) : 1.f;
  const float scaleY = sourceSize.height != 0
                           ? static_cast<float>(eyePass.size.height) / static_cast<float>(sourceSize.height)
                           : 1.f;
  forget_bound_state();
  bind_frame_geometry(pass);
  bind_empty_textures(pass, gx::TextureLayout::Lean, multiview);
  Viewport eyeViewport{};
  ClipRect eyeScissor{};
  bool hasViewport = false;
  bool hasScissor = false;

  std::optional<DrawContext> eyeContext;
  DrawTypeId lastCustomType = 0;
  std::optional<RegisteredDrawType> lastCustomDraw;
  bool haveCustomDraw = false;
  for (auto& cmd : passInfo.commands) {
    switch (cmd.type) {
    case CommandType::SetViewport: {
      const auto& vp = cmd.data.setViewport;
      eyeViewport = Viewport{
          .left = vp.left * scaleX,
          .top = vp.top * scaleY,
          .width = vp.width * scaleX,
          .height = vp.height * scaleY,
          .znear = vp.znear,
          .zfar = vp.zfar,
      };
      hasViewport = true;
      apply_viewport(pass, eyeViewport);
    } break;
    case CommandType::SetScissor: {
      const auto& sc = cmd.data.setScissor;
      const auto left = static_cast<int32_t>(std::lround(static_cast<float>(sc.x) * scaleX));
      const auto top = static_cast<int32_t>(std::lround(static_cast<float>(sc.y) * scaleY));
      const auto right = static_cast<int32_t>(std::lround(static_cast<float>(sc.x + sc.width) * scaleX));
      const auto bottom = static_cast<int32_t>(std::lround(static_cast<float>(sc.y + sc.height) * scaleY));
      eyeScissor = ClipRect{
          .x = std::max(left, 0),
          .y = std::max(top, 0),
          .width = std::max(right - std::max(left, 0), 0),
          .height = std::max(bottom - std::max(top, 0), 0),
      };
      hasScissor = true;
      apply_scissor(pass, eyeScissor, eyePass.size);
    } break;
    case CommandType::Draw: {
      auto& draw = cmd.data.draw;
      if (draw.kind == DrawKind::GX) {
        if (multiview) {
          gx::render_multiview(inline_payload<gx::DrawData>(draw.payload.data()), pass);
        } else {
          gx::render_eye(inline_payload<gx::DrawData>(draw.payload.data()), pass, eye);
        }
      } else if (draw.kind == DrawKind::Clear) {
        if (multiview) {
          clear::render_multiview(inline_payload<clear::DrawData>(draw.payload.data()), pass, eyePass.size);
        } else {
          clear::render(inline_payload<clear::DrawData>(draw.payload.data()), pass, eyePass.size);
        }
      }
    } break;
    case CommandType::CustomDraw: {
      if (multiview) {
        break;
      }
      const auto& custom = cmd.data.customDraw;
      if (!haveCustomDraw || custom.type != lastCustomType) {
        lastCustomDraw = find_runtime_draw_type(custom.type);
        lastCustomType = custom.type;
        haveCustomDraw = true;
      }
      const auto& drawType = lastCustomDraw;
      if (!drawType || !drawType->replayPerEye) {
        break;
      }
      if (!eyeContext) {
        eyeContext = make_draw_context(passInfo);
        eyeContext->eye = static_cast<int32_t>(eye);
      }
      drawType->draw(*eyeContext, pass, custom.payload.data(), custom.payloadSize, drawType->userdata);
      forget_bound_state();
      bind_frame_geometry(pass);
      bind_empty_textures(pass, gx::TextureLayout::Lean, multiview);
      if (hasViewport) {
        apply_viewport(pass, eyeViewport);
      }
      if (hasScissor) {
        apply_scissor(pass, eyeScissor, eyePass.size);
      }
    } break;
    case CommandType::DebugMarker:
      break;
    }
  }
}

bool stereo_multiview_pass_draws(const RenderPass& passInfo) {
  for (const auto& cmd : passInfo.commands) {
    if (cmd.type != CommandType::Draw) {
      continue;
    }
    const auto& draw = cmd.data.draw;
    wgpu::RenderPipeline pipeline;
    if (draw.kind == DrawKind::GX) {
      const auto& data = inline_payload<gx::DrawData>(draw.payload.data());
      if (data.stereoUniformOffset[0] != UINT32_MAX && data.multiviewPipeline != PipelineRef{} &&
          get_pipeline(data.multiviewPipeline, pipeline) && pipeline) {
        return true;
      }
    } else if (draw.kind == DrawKind::Clear) {
      const auto& data = inline_payload<clear::DrawData>(draw.payload.data());
      if (data.multiviewPipeline != PipelineRef{} && get_pipeline(data.multiviewPipeline, pipeline) && pipeline) {
        return true;
      }
    }
  }
  return false;
}

void render_stereo_eye_pass(wgpu::CommandEncoder& cmd, RenderPass& passInfo, uint32_t passIndex, uint32_t eye) {
  const auto& eyePass = passInfo.stereo.eyes[eye];
  if (!eyePass.colorView) {
    return;
  }
  const auto& source = passInfo.colorAttachments[SceneColorAttachmentIndex];
  const wgpu::RenderPassColorAttachment attachment{
      .view = eyePass.colorView,
      .resolveTarget = eyePass.resolveView,
      .loadOp = source.loadOp != wgpu::LoadOp::Undefined ? source.loadOp
                                                         : (source.clear ? wgpu::LoadOp::Clear : wgpu::LoadOp::Load),
      .storeOp = source.storeOp == wgpu::StoreOp::Discard ? wgpu::StoreOp::Store : source.storeOp,
      .clearValue =
          {
              .r = source.clearValue.x(),
              .g = source.clearValue.y(),
              .b = source.clearValue.z(),
              .a = source.clearValue.w(),
          },
  };
  wgpu::RenderPassDepthStencilAttachment depthStencilAttachment{};
  const wgpu::RenderPassDepthStencilAttachment* depthStencilAttachmentPtr = nullptr;
  if (eyePass.depthView && passInfo.depthStencilView) {
    const bool keepDepth = !passInfo.stereo.skipMono;
    depthStencilAttachment = {
        .view = eyePass.depthView,
        .depthLoadOp = passInfo.hasDepth ? (passInfo.depthLoadOp != wgpu::LoadOp::Undefined
                                                ? passInfo.depthLoadOp
                                                : (passInfo.clearDepth ? wgpu::LoadOp::Clear : wgpu::LoadOp::Load))
                                         : wgpu::LoadOp::Undefined,
        .depthStoreOp = passInfo.hasDepth ? (keepDepth ? passInfo.depthStoreOp : wgpu::StoreOp::Discard)
                                          : wgpu::StoreOp::Undefined,
        .depthClearValue = passInfo.clearDepthValue,
        .stencilLoadOp = passInfo.hasStencil ? passInfo.stencilLoadOp : wgpu::LoadOp::Undefined,
        .stencilStoreOp = passInfo.hasStencil ? (keepDepth ? passInfo.stencilStoreOp : wgpu::StoreOp::Discard)
                                              : wgpu::StoreOp::Undefined,
        .stencilClearValue = passInfo.stencilClearValue,
    };
    depthStencilAttachmentPtr = &depthStencilAttachment;
  }
  const auto label = fmt::format("Stereo eye {} pass {}", eye, passIndex);
  const wgpu::RenderPassDescriptor renderPassDescriptor{
      .label = label.c_str(),
      .colorAttachmentCount = 1,
      .colorAttachments = &attachment,
      .depthStencilAttachment = depthStencilAttachmentPtr,
      .timestampWrites = webgpu::gpu_prof::pass_writes(label),
  };
  auto pass = cmd.BeginRenderPass(&renderPassDescriptor);
  render_stereo_eye_pass_commands(pass, passInfo, eye);
  pass.End();
  forget_bound_state();
}

void render_stereo_multiview_pass(wgpu::CommandEncoder& cmd, RenderPass& passInfo, uint32_t passIndex) {
#if defined(WGPU_DAWN_RENDER_PASS_MULTIVIEW_INIT)
  const auto& source = passInfo.colorAttachments[SceneColorAttachmentIndex];
  const wgpu::RenderPassColorAttachment attachment{
      .view = passInfo.stereo.multiviewColorView,
      .loadOp = source.loadOp != wgpu::LoadOp::Undefined ? source.loadOp
                                                         : (source.clear ? wgpu::LoadOp::Clear : wgpu::LoadOp::Load),
      .storeOp = source.storeOp == wgpu::StoreOp::Discard ? wgpu::StoreOp::Store : source.storeOp,
      .clearValue =
          {
              .r = source.clearValue.x(),
              .g = source.clearValue.y(),
              .b = source.clearValue.z(),
              .a = source.clearValue.w(),
          },
  };
  wgpu::RenderPassDepthStencilAttachment depthStencilAttachment{};
  const wgpu::RenderPassDepthStencilAttachment* depthStencilAttachmentPtr = nullptr;
  if (passInfo.stereo.multiviewDepthView && passInfo.depthStencilView) {
    const bool keepDepth = !passInfo.stereo.skipMono;
    depthStencilAttachment = {
        .view = passInfo.stereo.multiviewDepthView,
        .depthLoadOp = passInfo.hasDepth ? (passInfo.depthLoadOp != wgpu::LoadOp::Undefined
                                                ? passInfo.depthLoadOp
                                                : (passInfo.clearDepth ? wgpu::LoadOp::Clear : wgpu::LoadOp::Load))
                                         : wgpu::LoadOp::Undefined,
        .depthStoreOp = passInfo.hasDepth ? (keepDepth ? passInfo.depthStoreOp : wgpu::StoreOp::Discard)
                                          : wgpu::StoreOp::Undefined,
        .depthClearValue = passInfo.clearDepthValue,
        .stencilLoadOp = passInfo.hasStencil ? passInfo.stencilLoadOp : wgpu::LoadOp::Undefined,
        .stencilStoreOp = passInfo.hasStencil ? (keepDepth ? passInfo.stencilStoreOp : wgpu::StoreOp::Discard)
                                              : wgpu::StoreOp::Undefined,
        .stencilClearValue = passInfo.stencilClearValue,
    };
    depthStencilAttachmentPtr = &depthStencilAttachment;
  }
  wgpu::DawnRenderPassMultiview multiview{};
  multiview.viewMask = stereo_multiview::kViewMask;
  const auto label = fmt::format("Stereo eyes pass {} (multiview)", passIndex);
  const wgpu::RenderPassDescriptor renderPassDescriptor{
      .nextInChain = &multiview,
      .label = label.c_str(),
      .colorAttachmentCount = 1,
      .colorAttachments = &attachment,
      .depthStencilAttachment = depthStencilAttachmentPtr,
  };
  auto pass = cmd.BeginRenderPass(&renderPassDescriptor);
  render_stereo_eye_pass_commands(pass, passInfo, 0, true);
  pass.End();
  forget_bound_state();
#else
  (void)cmd;
  (void)passInfo;
  (void)passIndex;
#endif
}

DrawContext make_draw_context(const RenderPass& passInfo) {
  auto& res = resources();
  return {
      .device = g_device,
      .queue = g_queue,
      .vertexBuffer = res.vertexBuffer,
      .indexBuffer = res.indexBuffer,
      .uniformBuffer = res.uniformBuffer,
      .storageBuffer = res.storageBuffer,
      .layout = passInfo.target_layout(),
  };
}

void render_custom_draw(const CustomDrawCommand& draw, const wgpu::RenderPassEncoder& pass,
                        const RenderPass& passInfo) {
  const auto drawType = find_runtime_draw_type(draw.type);
  if (!drawType) {
    return;
  }

  const auto context = make_draw_context(passInfo);
  drawType->draw(context, pass, draw.payload.data(), draw.payloadSize, drawType->userdata);
}

void execute_encoder_task(wgpu::CommandEncoder& cmd, FramePacket& frame, const EncoderTask& task) {
  const auto taskType = find_runtime_encoder_task_type(task.type);
  if (!taskType) {
    return;
  }

  auto& res = resources();
  const EncoderTaskContext context{
      .device = g_device,
      .queue = g_queue,
      .vertexBuffer = res.vertexBuffer,
      .indexBuffer = res.indexBuffer,
      .uniformBuffer = res.uniformBuffer,
      .storageBuffer = res.storageBuffer,
  };
  taskType->callback(context, cmd, task.payload.data(), task.payloadSize, taskType->userdata);
  if (taskType->afterSubmit != nullptr) {
    const auto payload = task.payload;
    const auto payloadSize = task.payloadSize;
    const auto callback = taskType->afterSubmit;
    const auto userdata = taskType->userdata;
    frame.afterSubmitCallbacks.emplace_back([payload, payloadSize, callback, userdata] {
      const EncoderTaskCompletionContext completionContext{
          .device = g_device,
          .queue = g_queue,
      };
      callback(completionContext, payload.data(), payloadSize, userdata);
    });
  }
}

void render_pass(const wgpu::RenderPassEncoder& pass, FramePacket& frame, RenderPass& passInfo) {
  ZoneScoped;
  forget_bound_state();
#ifdef AURORA_GFX_DEBUG_GROUPS
  std::vector<std::string> lastDebugGroupStack;
#endif
  Viewport currentViewport{};
  ClipRect currentScissor{};
  bool hasViewport = false;
  bool hasScissor = false;

  bind_frame_geometry(pass);
  bind_empty_textures(pass, gx::TextureLayout::Lean);

  for (auto& cmd : passInfo.commands) {
#ifdef AURORA_GFX_DEBUG_GROUPS
    {
      size_t firstDiff = lastDebugGroupStack.size();
      for (size_t i = 0; i < lastDebugGroupStack.size(); ++i) {
        if (i >= cmd.debugGroupStack.size() || cmd.debugGroupStack[i] != lastDebugGroupStack[i]) {
          firstDiff = i;
          break;
        }
      }
      for (size_t i = firstDiff; i < lastDebugGroupStack.size(); ++i) {
        pass.PopDebugGroup();
      }
      for (size_t i = firstDiff; i < cmd.debugGroupStack.size(); ++i) {
        pass.PushDebugGroup(cmd.debugGroupStack[i].c_str());
      }
      lastDebugGroupStack = cmd.debugGroupStack;
    }
#endif
    switch (cmd.type) {
    case CommandType::SetViewport: {
      const auto& vp = cmd.data.setViewport;
      apply_viewport(pass, vp);
      currentViewport = vp;
      hasViewport = true;
    } break;
    case CommandType::SetScissor: {
      const auto& sc = cmd.data.setScissor;
      apply_scissor(pass, sc, passInfo.colorAttachments[SceneColorAttachmentIndex].size);
      currentScissor = sc;
      hasScissor = true;
    } break;
    case CommandType::Draw: {
      auto& draw = cmd.data.draw;
      if (draw.encoder != nullptr) {
        draw.encoder(draw.payload.data(), pass, passInfo);
        if (draw.kind == DrawKind::Other) {
          forget_gx_binds();
        }
      }
    } break;
    case CommandType::CustomDraw: {
      render_custom_draw(cmd.data.customDraw, pass, passInfo);
      forget_bound_state();
      bind_frame_geometry(pass);
      bind_empty_textures(pass, gx::TextureLayout::Lean);
      if (hasViewport) {
        apply_viewport(pass, currentViewport);
      }
      if (hasScissor) {
        apply_scissor(pass, currentScissor, passInfo.colorAttachments[SceneColorAttachmentIndex].size);
      }
    } break;
    case CommandType::DebugMarker: {
#if defined(AURORA_GFX_DEBUG_GROUPS)
      pass.InsertDebugMarker(wgpu::StringView(frame.debugMarkers[cmd.data.debugMarkerIndex]));
#endif
    } break;
    }
  }

#ifdef AURORA_GFX_DEBUG_GROUPS
  for (size_t i = 0; i < lastDebugGroupStack.size(); ++i) {
    pass.PopDebugGroup();
  }
#endif
}

void encode_copy_mips(wgpu::CommandEncoder& cmd, const TextureHandle& target, const Range& uniformRange,
                      tex_copy_conv::CopyDomain domain) {
  if (target->mipLevelViews.size() != target->mipCount) {
    target->mipLevelViews.clear();
    target->mipLevelViews.reserve(target->mipCount);
    for (uint32_t mip = 0; mip < target->mipCount; ++mip) {
      const wgpu::TextureViewDescriptor desc{
          .label = "EFB copy mip view",
          .format = target->format,
          .dimension = wgpu::TextureViewDimension::e2D,
          .baseMipLevel = mip,
          .mipLevelCount = 1,
      };
      target->mipLevelViews.push_back(target->texture.CreateView(&desc));
    }
  }
  for (uint32_t m = 1; m < target->mipCount; ++m) {
    const auto level = [&](uint32_t mip) {
      const auto& view = target->mipLevelViews[mip];
      const wgpu::Extent3D size{std::max(target->size.width >> mip, 1u), std::max(target->size.height >> mip, 1u), 1};
      return std::make_shared<TextureRef>(target->texture, view, view, size, target->format, 1, target->gxFormat);
    };
    const auto src = level(m - 1);
    tex_copy_conv::blit(cmd, tex_copy_conv::ConvRequest{
                                 .fmt = GX_TF_RGBA8,
                                 .srcView = src->sampleTextureView,
                                 .uniformRange = uniformRange,
                                 .dst = level(m),
                                 .sampleFilter = tex_copy_conv::SampleFilter::Linear,
                                 .domain = domain == tex_copy_conv::CopyDomain::Linear ||
                                                   domain == tex_copy_conv::CopyDomain::DisplayLinear
                                               ? tex_copy_conv::CopyDomain::Linear
                                               : tex_copy_conv::CopyDomain::Display,
                             });
  }
}

void render(wgpu::CommandEncoder& cmd, FramePacket& frame, RenderPass& passInfo, uint32_t passIndex) {
  ZoneScoped;
  if (!passInfo.sealed) {
    return;
  }

  if (passInfo.thermalMonoSlot != UINT32_MAX) {
    thermal::encode_mono(cmd, passInfo.thermalMonoSlot, passInfo.stereo.enabled && passInfo.stereo.skipMono);
  }
  for (const auto& fill : passInfo.eyeMipFills) {
    if (fill.target && fill.target->mipCount > 1) {
      encode_copy_mips(cmd, fill.target, fill.uniformRange, fill.domain);
    }
  }
  for (const auto& conv : passInfo.paletteConvs) {
    tex_palette_conv::run(cmd, conv);
  }
  for (const auto& eyeConvs : passInfo.stereo.paletteConvs) {
    for (const auto& conv : eyeConvs) {
      tex_palette_conv::run(cmd, conv);
    }
  }
  if (passInfo.discardable) {
    return;
  }

  std::array<wgpu::RenderPassColorAttachment, MaxColorAttachments> attachments{};
  for (uint32_t i = 0; i < passInfo.colorAttachmentCount; ++i) {
    const auto& source = passInfo.colorAttachments[i];
    attachments[i] = {
        .view = source.view,
        .resolveTarget = source.resolveView,
        .loadOp = source.loadOp != wgpu::LoadOp::Undefined ? source.loadOp
                                                           : (source.clear ? wgpu::LoadOp::Clear : wgpu::LoadOp::Load),
        .storeOp = source.storeOp,
        .clearValue =
            {
                .r = source.clearValue.x(),
                .g = source.clearValue.y(),
                .b = source.clearValue.z(),
                .a = source.clearValue.w(),
            },
    };
  }
  wgpu::RenderPassDepthStencilAttachment depthStencilAttachment{};
  const wgpu::RenderPassDepthStencilAttachment* depthStencilAttachmentPtr = nullptr;
  if (passInfo.depthStencilView) {
    depthStencilAttachment = {
        .view = passInfo.depthStencilView,
        .depthLoadOp = passInfo.hasDepth ? (passInfo.depthLoadOp != wgpu::LoadOp::Undefined
                                                ? passInfo.depthLoadOp
                                                : (passInfo.clearDepth ? wgpu::LoadOp::Clear : wgpu::LoadOp::Load))
                                         : wgpu::LoadOp::Undefined,
        .depthStoreOp = passInfo.hasDepth ? passInfo.depthStoreOp : wgpu::StoreOp::Undefined,
        .depthClearValue = passInfo.clearDepthValue,
        .stencilLoadOp = passInfo.hasStencil ? passInfo.stencilLoadOp : wgpu::LoadOp::Undefined,
        .stencilStoreOp = passInfo.hasStencil ? passInfo.stencilStoreOp : wgpu::StoreOp::Undefined,
        .stencilClearValue = passInfo.stencilClearValue,
    };
    depthStencilAttachmentPtr = &depthStencilAttachment;
  }
  const auto label = passInfo.label.empty() ? fmt::format("Render pass {}", passIndex)
                                            : fmt::format("{} {}", passInfo.label, passIndex);
  const auto profName = fmt::format("EFB pass {}", passIndex);
  wgpu::QuerySet occlusion =
      overdraw::pass_begin(passIndex, passInfo.colorAttachments[SceneColorAttachmentIndex].size, passInfo.msaaSamples);
  if (wgpu::QuerySet visibility = vis_query::detail::pass_begin(static_cast<bool>(occlusion))) {
    occlusion = std::move(visibility);
  }
  const wgpu::RenderPassDescriptor renderPassDescriptor{
      .label = label.c_str(),
      .colorAttachmentCount = passInfo.colorAttachmentCount,
      .colorAttachments = attachments.data(),
      .depthStencilAttachment = depthStencilAttachmentPtr,
      .occlusionQuerySet = occlusion,
      .timestampWrites = webgpu::gpu_prof::pass_writes(profName),
  };

  if (!(passInfo.stereo.enabled && passInfo.stereo.skipMono)) {
    auto pass = cmd.BeginRenderPass(&renderPassDescriptor);
    render_pass(pass, frame, passInfo);
    pass.End();
  }

  if (passInfo.stereo.enabled && passInfo.stereo.multiview && stereo_multiview_pass_draws(passInfo)) {
    render_stereo_multiview_pass(cmd, passInfo, passIndex);
  } else if (passInfo.stereo.enabled) {
    for (uint32_t eye = 0; eye < AURORA_STEREO_EYE_COUNT; ++eye) {
      render_stereo_eye_pass(cmd, passInfo, passIndex, eye);
    }
  }
  overdraw::pass_end();
  vis_query::detail::pass_end();

  if (passInfo.captureDepthSnapshot) {
    depth_peek::encode_frame_snapshot(cmd, passInfo.copySourceDepthView,
                                      passInfo.colorAttachments[SceneColorAttachmentIndex].size, passInfo.msaaSamples);
  }

  const bool isDepthCopy = passInfo.resolveTarget && gx::is_depth_format(passInfo.resolveFormat);
  if (isDepthCopy && passInfo.msaaSamples > 1 &&
      !tex_copy_conv::depth_conversion_supported(passInfo.resolveFormat, passInfo.msaaSamples)) {
    static bool warned = false;
    if (!warned) {
      warned = true;
      Log.warn("depth tex copy (format {}) from a {}x multisampled EFB is not supported; skipped",
               static_cast<int>(passInfo.resolveFormat), passInfo.msaaSamples);
    }
  } else if (passInfo.resolveTarget) {
    const auto& dstSize = passInfo.resolveTarget->size;
    const bool needsConversion = tex_copy_conv::needs_conversion(passInfo.resolveFormat);
    const bool needsScaling = passInfo.probeFace >= 0 ||
                              dstSize.width != static_cast<uint32_t>(passInfo.resolveRect.width) ||
                              dstSize.height != static_cast<uint32_t>(passInfo.resolveRect.height);
    const bool isDepth = isDepthCopy;
    const auto domain = isDepth ? tex_copy_conv::CopyDomain::Display : passInfo.resolveDomain;
    const tex_copy_conv::ConvRequest convReq{
        .fmt = passInfo.resolveFormat,
        .srcView = isDepth ? passInfo.copySourceDepthView : passInfo.copySourceView,
        .uniformRange = passInfo.resolveUniformRange,
        .dst = passInfo.resolveTarget,
        .sampleFilter = needsScaling ? tex_copy_conv::SampleFilter::Linear : tex_copy_conv::SampleFilter::Nearest,
        .domain = domain,
        .toneRange = passInfo.resolveToneRange,
        .srcSamples = isDepth ? passInfo.msaaSamples : 1u,
    };
    const bool rawCopy = domain == tex_copy_conv::CopyDomain::Display ||
                         (domain == tex_copy_conv::CopyDomain::Linear &&
                          passInfo.copySourceTexture.GetFormat() == passInfo.resolveTarget->format);
    if (needsConversion) {
      tex_copy_conv::run(cmd, convReq);
    } else if (needsScaling || !rawCopy) {
      tex_copy_conv::blit(cmd, convReq);
    } else {
      const webgpu::gpu_prof::Zone zone{cmd, "EFB copy"};
      const wgpu::TexelCopyTextureInfo src{
          .texture = passInfo.copySourceTexture,
          .origin =
              wgpu::Origin3D{
                  .x = static_cast<uint32_t>(passInfo.resolveRect.x),
                  .y = static_cast<uint32_t>(passInfo.resolveRect.y),
              },
      };
      const wgpu::TexelCopyTextureInfo dst{
          .texture = passInfo.resolveTarget->texture,
      };
      const wgpu::Extent3D size{
          .width = static_cast<uint32_t>(passInfo.resolveRect.width),
          .height = static_cast<uint32_t>(passInfo.resolveRect.height),
          .depthOrArrayLayers = 1,
      };
      cmd.CopyTextureToTexture(&src, &dst, &size);
    }
    if (passInfo.resolveMips && passInfo.resolveTarget->mipCount > 1) {
      const webgpu::gpu_prof::Zone zone{cmd, "EFB copy mips"};
      encode_copy_mips(cmd, passInfo.resolveTarget, passInfo.resolveMipsUniformRange, domain);
    }
    if (passInfo.probeFace >= 0) {
      probe::encode_mips(cmd, passInfo.probeFace, passInfo.probeUniformRange);
    }
  }

  if (passInfo.stereo.enabled && passInfo.resolveTarget && passInfo.probeFace < 0 &&
      passInfo.stereo.copyTargets[0]) {
    const webgpu::gpu_prof::Zone zone{cmd, "Stereo eye copies"};
    for (uint32_t eye = 0; eye < AURORA_STEREO_EYE_COUNT; ++eye) {
      const auto& eyePass = passInfo.stereo.eyes[eye];
      const bool depthCopy = gx::is_depth_format(passInfo.resolveFormat);
      const auto& source = eyePass.copy_view(depthCopy);
      if (!source || !passInfo.stereo.copyTargets[eye]) {
        continue;
      }
      const auto& eyeUniform = passInfo.stereo.copyUniformRanges[eye];
      const tex_copy_conv::ConvRequest eyeReq{
          .fmt = passInfo.resolveFormat,
          .srcView = source,
          .uniformRange = eyeUniform.size != 0 ? eyeUniform : passInfo.resolveUniformRange,
          .dst = passInfo.stereo.copyTargets[eye],
          .sampleFilter = depthCopy ? tex_copy_conv::SampleFilter::Nearest : tex_copy_conv::SampleFilter::Linear,
          .domain = depthCopy ? tex_copy_conv::CopyDomain::Display : passInfo.resolveDomain,
          .toneRange = passInfo.resolveToneRange,
      };
      if (tex_copy_conv::needs_conversion(passInfo.resolveFormat)) {
        tex_copy_conv::run(cmd, eyeReq);
      } else {
        tex_copy_conv::blit(cmd, eyeReq);
      }
      if (passInfo.resolveMips && !passInfo.deferEyeMips && passInfo.stereo.copyTargets[eye]->mipCount > 1) {
        encode_copy_mips(cmd, passInfo.stereo.copyTargets[eye], passInfo.resolveMipsUniformRange, eyeReq.domain);
      }
    }
  }

  if (passInfo.snapshotColorDst) {
    const webgpu::gpu_prof::Zone zone{cmd, "Pass snapshot"};
    const wgpu::TexelCopyTextureInfo src{
        .texture = passInfo.copySourceTexture,
    };
    const wgpu::TexelCopyTextureInfo dst{
        .texture = passInfo.snapshotColorDst,
    };
    const wgpu::Extent3D size{
        .width = passInfo.colorAttachments[SceneColorAttachmentIndex].size.width,
        .height = passInfo.colorAttachments[SceneColorAttachmentIndex].size.height,
        .depthOrArrayLayers = 1,
    };
    cmd.CopyTextureToTexture(&src, &dst, &size);
  }
  if (passInfo.snapshotDepthDst) {
    tex_copy_conv::snapshot_depth(cmd, passInfo.copySourceDepthView, passInfo.msaaSamples, passInfo.snapshotDepthDst);
  }
}

constexpr uint32_t align_down_copy_offset(uint32_t value) noexcept { return value & ~3u; }

struct WrittenRange {
  uint64_t lo = 0;
  uint64_t hi = 0;

  bool empty() const noexcept { return hi <= lo; }
  void add(uint64_t offset, uint64_t size) noexcept {
    if (size == 0) {
      return;
    }
    lo = empty() ? offset : std::min(lo, offset);
    hi = std::max(hi, offset + size);
  }
};

void copy_staging_buffer_range(wgpu::CommandEncoder& cmd, const FramePacket& frame, uint32_t& copied,
                               uint32_t highWater, uint64_t stagingOffset, uint64_t stagingSize,
                               const SpillBuffer& spill, const wgpu::Buffer& dst, uint64_t dstBase,
                               WrittenRange& written, uint64_t srcBase = 0) {
  if (highWater <= copied) {
    return;
  }
  const uint32_t copyStart = align_down_copy_offset(copied);
  const uint32_t copyEnd = AURORA_ALIGN(highWater, 4);
  if (copyStart < stagingSize) {
    const uint64_t end = std::min<uint64_t>(copyEnd, stagingSize);
    cmd.CopyBufferToBuffer(staging_buffer(frame.stagingBuffer), stagingOffset + copyStart, dst,
                           dstBase + (copyStart - srcBase), end - copyStart);
    written.add(dstBase + (copyStart - srcBase), end - copyStart);
  }
  if (copyEnd > stagingSize) {
    const uint64_t start = std::max<uint64_t>(copyStart, stagingSize);
    const uint64_t size = copyEnd - start;
    const wgpu::BufferDescriptor descriptor{
        .label = "Spill Upload Buffer",
        .usage = wgpu::BufferUsage::MapWrite | wgpu::BufferUsage::CopySrc,
        .size = size,
        .mappedAtCreation = true,
    };
    auto buffer = webgpu::g_device.CreateBuffer(&descriptor);
    auto* mapped = static_cast<uint8_t*>(buffer.GetMappedRange(0, size));
    const uint64_t valid = highWater - start;
    memcpy(mapped, spill.data.get() + (start - stagingSize), valid);
    if (size > valid) {
      memset(mapped + valid, 0, size - valid);
    }
    buffer.Unmap();
    cmd.CopyBufferToBuffer(buffer, 0, dst, dstBase + (start - srcBase), size);
    written.add(dstBase + (start - srcBase), size);
  }
  copied = highWater;
}

bool needs_staging_copy(const FramePacket& frame, const FrameOp& op) {
  const auto& highWater = op.highWater;
  if (highWater.verts > frame.copied.verts || highWater.uniforms > frame.copied.uniforms ||
      highWater.indices > frame.copied.indices || highWater.storage > frame.copied.storage ||
      op.bufferUploads.size() > frame.copied.bufferUploadCount ||
      op.geometryUploads.size() > frame.copied.geometryUploadCount) {
    return true;
  }
  if constexpr (UseTextureBuffer) {
    return op.textureUploads.size() > frame.copied.textureUploadCount;
  }
  return false;
}

void copy_staging_to_high_water(wgpu::CommandEncoder& cmd, FramePacket& frame, const FrameOp& op) {
  if (!needs_staging_copy(frame, op)) {
    return;
  }
  const webgpu::gpu_prof::Zone zone{cmd, "Staging copies"};
  const auto& highWater = op.highWater;
  auto& res = resources();
  WrittenRange vertexWritten;
  WrittenRange storageWritten;
  WrittenRange unusedWritten;
  const auto& sizes = frame_buffer_sizes();
  const uint64_t VertexStagingOffset = 0;
  const uint64_t UniformStagingOffset = VertexStagingOffset + sizes.vertex;
  const uint64_t IndexStagingOffset = UniformStagingOffset + sizes.uniform;
  const uint64_t StorageStagingOffset = IndexStagingOffset + sizes.index;
  const uint64_t TextureUploadStagingOffset = StorageStagingOffset + sizes.storage;
  copy_staging_buffer_range(cmd, frame, frame.copied.verts, highWater.verts, VertexStagingOffset, sizes.vertex,
                            frame.spillVerts, res.vertexBuffer, sizes.base(StagingKind::Vertex), vertexWritten);
  copy_staging_buffer_range(cmd, frame, frame.copied.uniforms, highWater.uniforms, UniformStagingOffset,
                            sizes.uniform, frame.spillUniforms, res.uniformBuffer, sizes.base(StagingKind::Uniform),
                            unusedWritten);
  copy_staging_buffer_range(cmd, frame, frame.copied.indices, highWater.indices, IndexStagingOffset, sizes.index,
                            frame.spillIndices, res.indexBuffer, sizes.base(StagingKind::Index), unusedWritten);
  copy_staging_buffer_range(cmd, frame, frame.copied.storage, highWater.storage, StorageStagingOffset,
                            sizes.storage, frame.spillStorage, res.storageBuffer, sizes.base(StagingKind::Storage),
                            storageWritten);
  for (size_t i = frame.copied.geometryUploadCount; i < op.geometryUploads.size(); ++i) {
    const auto& upload = *op.geometryUploads[i];
    uint32_t copied = upload.src;
    copy_staging_buffer_range(cmd, frame, copied, upload.src + upload.size, VertexStagingOffset,
                              sizes.vertex, frame.spillVerts, detail::geometry_buffer(), upload.dst, unusedWritten, upload.src);
  }
  frame.copied.geometryUploadCount = op.geometryUploads.size();
  for (size_t i = frame.copied.bufferUploadCount; i < op.bufferUploads.size(); ++i) {
    const auto& item = *op.bufferUploads[i];
    const wgpu::Buffer& dst = item.dst == ResidentBuffer::Vertex  ? res.vertexBuffer
                              : item.dst == ResidentBuffer::Index ? res.indexBuffer
                                                                  : res.storageBuffer;
    cmd.CopyBufferToBuffer(item.src, 0, dst, item.dstOffset, item.size);
    if (item.dst == ResidentBuffer::Vertex) {
      vertexWritten.add(item.dstOffset, item.size);
    } else if (item.dst == ResidentBuffer::Storage) {
      storageWritten.add(item.dstOffset, item.size);
    }
  }
  frame.copied.bufferUploadCount = op.bufferUploads.size();

  if (g_vertexFetchTexture) {
    detail::upload_fetch_texture_rows(cmd, StagingKind::Vertex, vertexWritten.lo, vertexWritten.hi);
    detail::upload_fetch_texture_rows(cmd, StagingKind::Storage, storageWritten.lo, storageWritten.hi);
  }

  if constexpr (UseTextureBuffer) {
    for (size_t i = frame.copied.textureUploadCount; i < op.textureUploads.size(); ++i) {
      const auto& item = *op.textureUploads[i];
      const wgpu::TexelCopyBufferInfo buf{
          .layout =
              wgpu::TexelCopyBufferLayout{
                  .offset = item.buffer ? item.layout.offset : item.layout.offset + TextureUploadStagingOffset,
                  .bytesPerRow = AURORA_ALIGN(item.layout.bytesPerRow, 256),
                  .rowsPerImage = item.layout.rowsPerImage,
              },
          .buffer = item.buffer ? item.buffer : staging_buffer(frame.stagingBuffer),
      };
      cmd.CopyBufferToTexture(&buf, &item.tex, &item.size);
    }
    frame.copied.textureUpload = highWater.textureUpload;
    frame.copied.textureUploadCount = op.textureUploads.size();
  }
}
}

namespace detail {
void encode_op(wgpu::CommandEncoder& cmd, FramePacket& frame, const FrameOp& op) {
  copy_staging_to_high_water(cmd, frame, op);
  switch (op.type) {
  case FrameOpType::RenderPass:
    if (op.renderPass != nullptr) {
      render(cmd, frame, *op.renderPass, op.index);
    }
    break;
  case FrameOpType::TextureCopy:
    if (op.textureCopy != nullptr) {
      const webgpu::gpu_prof::Zone zone{cmd, "Texture copy"};
      cmd.CopyTextureToTexture(&op.textureCopy->src, &op.textureCopy->dst, &op.textureCopy->size);
    }
    break;
  case FrameOpType::EncoderTask:
    if (op.encoderTask != nullptr) {
      execute_encoder_task(cmd, frame, *op.encoderTask);
    }
    break;
  }
}
}

bool bind_pipeline(PipelineRef ref, const wgpu::RenderPassEncoder& pass) {
  if (ref == g_currentPipeline) {
    return true;
  }
  wgpu::RenderPipeline pipeline;
  if (!get_pipeline(ref, pipeline) || !pipeline) {
    note_skipped_draw();
    return false;
  }
  pass.SetPipeline(pipeline);
  g_currentPipeline = ref;
  return true;
}

void bind_gx_uniform(const wgpu::RenderPassEncoder& pass, const wgpu::BindGroup& bindGroup, uint32_t offset) {
  if (bindGroup.Get() == g_currentUniform && offset == g_currentUniformOffset) {
    return;
  }
  pass.SetBindGroup(1, bindGroup, 1, &offset);
  g_currentUniform = bindGroup.Get();
  g_currentUniformOffset = offset;
}

void bind_gx_textures(const wgpu::RenderPassEncoder& pass, BindGroupRef bindGroup, gx::TextureLayout layout,
                      bool multiview) {
  if (bindGroup == 0) {
    if (g_currentTexturesLayout != static_cast<int8_t>(layout)) {
      bind_empty_textures(pass, layout, multiview);
    }
    return;
  }
  if (bindGroup == g_currentTextures) {
    return;
  }
  pass.SetBindGroup(2, find_bind_group(bindGroup));
  g_currentTextures = bindGroup;
  g_currentTexturesLayout = static_cast<int8_t>(layout);
}

void forget_texture_group() { g_currentTextures = 0; }

void bind_gx_indices(const wgpu::RenderPassEncoder& pass, const wgpu::Buffer& buffer, uint64_t offset,
                     uint64_t size, wgpu::IndexFormat format) {
  if (offset == g_currentIndexOffset && size == g_currentIndexSize && format == g_currentIndexFormat) {
    return;
  }
  pass.SetIndexBuffer(buffer, format, offset, size);
  g_currentIndexOffset = offset;
  g_currentIndexSize = size;
  g_currentIndexFormat = format;
}

void bind_gx_native_vertices(const wgpu::RenderPassEncoder& pass) {
  const auto& buffer = detail::geometry_buffer();
  if (buffer.Get() == g_currentVertexBuffer) {
    return;
  }
  pass.SetVertexBuffer(0, buffer);
  g_currentVertexBuffer = buffer.Get();
}

void bind_gx_geometry(const wgpu::RenderPassEncoder& pass, bool cached) {
  const int8_t wanted = cached ? 1 : 0;
  if (wanted == g_currentGeometry) {
    return;
  }
  pass.SetBindGroup(0, cached ? detail::geometry_bind_group() : resources().staticBindGroup);
  g_currentGeometry = wanted;
}
}
