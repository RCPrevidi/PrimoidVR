#pragma once

#include <cstdint>
#include <string>

#include <webgpu/webgpu_cpp.h>

namespace aurora::gfx::thermal {
struct Params {
  float tone[3][4];
  float v[4];
  float r[4];
};
static_assert(sizeof(Params) == 20 * 4);

std::string source_for(bool ldr);
std::string source();

bool set_lut(const uint8_t* rgba, uint32_t size);
bool has_lut();
bool ensure_task();
bool post_available();
bool record(const Params& params);
void encode_mono(const wgpu::CommandEncoder& cmd, uint32_t slot, bool skipped);
void initialize();
void shutdown();
}
