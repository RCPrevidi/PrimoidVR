#pragma once

#include "types.hpp"

#include <functional>

namespace aurora::gfx::clear {
struct PipelineConfig;
}

namespace aurora::gfx::vfx {
struct PipelineConfig;
}

namespace aurora::gfx::water {
struct PipelineConfig;
}

namespace aurora::gx {
struct PipelineConfig;
}

namespace aurora::rmlui {
struct PipelineConfig;
}

namespace aurora::gfx {

enum class ShaderType : uint8_t {
  Clear = 0,
  GX = 1,
  Rml = 2,
  Vfx = 3,
  Water = 4,
};

enum class PipelinePriority {
  Background,
  Normal,
  Blocking,
};

using NewPipelineCallback = std::function<wgpu::RenderPipeline()>;

void initialize_pipeline_cache();
void shutdown_pipeline_cache();
void begin_pipeline_frame();
void drop_pipelines();
void set_background_pipelines_paused(bool paused);
void end_pipeline_frame();

template <typename Config>
PipelineRef find_pipeline(ShaderType type, const Config& config, NewPipelineCallback&& cb);

PipelineRef find_pipeline(ShaderType type, const gx::PipelineConfig& config, NewPipelineCallback&& cb,
                          PipelinePriority priority);

bool get_pipeline(PipelineRef ref, wgpu::RenderPipeline& pipeline);

void note_skipped_draw();

bool touch_pipeline(PipelineRef ref);

template <typename Config>
wgpu::RenderPipeline require_pipeline(ShaderType type, const Config& config, NewPipelineCallback&& cb);

template <typename Config>
wgpu::RenderPipeline try_pipeline(ShaderType type, const Config& config, NewPipelineCallback&& cb);

}
