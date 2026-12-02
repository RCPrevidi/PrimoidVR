#include "port_json.h"
#include "Kyoto/Graphics/CGX.hpp"
#include "Kyoto/Graphics/CGraphics.hpp"
#include "Kyoto/Graphics/CTexture.hpp"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_surface.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

namespace PortVrLaser {

struct Frame {
  CTransform4f toWorld = CTransform4f::Identity();
  CTransform4f worldView = CTransform4f::Identity();
  CVector3f muzzle = CVector3f::Zero();
  CVector3f shotDir = CVector3f::Zero();
  CVector3f barrelDir = CVector3f::Zero();
  int beam = 0;
};

struct Sword {
  bool on = false;
  float lengthM = 0.f;
  float widthM = 0.f;
};
inline Sword& SwordState() {
  static Sword s;
  return s;
}
inline void SetSword(bool on, float lengthM, float widthM) {
  Sword& s = SwordState();
  s.on = on;
  s.lengthM = lengthM;
  s.widthM = widthM;
}

struct Blade {
  bool on = false;
  float lengthM = 0.f;
  float age = 0.f;
  float charge = 0.f;
};
inline Blade& BladeState() {
  static Blade s;
  return s;
}
inline void SetBlade(bool on, float lengthM, float age, float charge) {
  Blade& s = BladeState();
  s.on = on;
  s.lengthM = lengthM;
  s.age = age;
  s.charge = charge;
}

namespace {

constexpr int kBeams = 5;
const char* const kKey[kBeams] = {"power", "ice", "wave", "plasma", "phazon"};
const char* const kName[kBeams] = {"Power", "Ice", "Wave", "Plasma", "Phazon"};
constexpr float kPi = 3.14159265f;

struct Tune {
  bool on = true;
  float range = 30.f;
  bool assist = true;
  bool hideLocked = true;
  float bright = 1.f;
  float widthScale = 1.f;
  float minDeg = 0.12f;
  float dotScale = 1.f;
  float dotDeg = 1.f;
  float muzzleGlow = 0.5f;
  bool files = true;
  int reload = 0;
  float bladeScale = 1.f;
  float bladeBright = 1.f;
  float bladeGlow = 1.f;
  float bladeCoreK = 1.5f;
  float bladeGlowK = 1.f;
  float bladeNear = 0.35f;
  float bladeNearM = 1.5f;
  float bladeFlow = 6.f;
  float bladeHz = 12.f;
  bool bladeBoil = true;
  float bladeTint[3] = {1.f, 0.16f, 0.78f};
  float bladeOpacity = 0.85f;
  float swordOpacity = 0.75f;
};
Tune sPending;
Tune sTune;

struct Look {
  float width = 0.f, tile = 0.f, scroll = 0.f;
  float pulseHz = 0.f, pulseAmount = 0.f;
  float wobble = 0.f, wobbleWavelength = 0.f, wobbleHz = 0.f;
  float flicker = 0.f;
  float dotSize = 0.f;
  float tint[3] = {1.f, 1.f, 1.f};
  float glint = 0.f, glintHz = 0.f, glintMps = 0.f;
};

Look Procedural(int beam) {
  Look l;
  switch (beam) {
  case 1:
    l.width = 0.020f, l.tile = 0.6f, l.scroll = 0.8f, l.dotSize = 0.08f;
    l.glint = 0.9f, l.glintHz = 0.9f, l.glintMps = 9.f;
    break;
  case 2:
    l.width = 0.024f, l.tile = 0.4f, l.scroll = 2.f, l.dotSize = 0.09f;
    l.pulseHz = 6.f, l.pulseAmount = 0.12f;
    l.wobble = 0.006f, l.wobbleWavelength = 0.32f, l.wobbleHz = 2.5f;
    break;
  case 3:
    l.width = 0.024f, l.tile = 0.35f, l.scroll = 7.f, l.dotSize = 0.09f;
    l.flicker = 0.3f;
    break;
  case 4:
    l.width = 0.024f, l.tile = 0.5f, l.scroll = 4.f, l.dotSize = 0.10f;
    l.pulseHz = 1.7f, l.pulseAmount = 0.3f, l.flicker = 0.1f;
    l.wobble = 0.002f, l.wobbleWavelength = 0.15f, l.wobbleHz = 7.f;
    break;
  default:
    l.width = 0.022f, l.tile = 0.5f, l.scroll = 2.5f, l.dotSize = 0.08f;
    l.pulseHz = 1.2f, l.pulseAmount = 0.25f;
    break;
  }
  return l;
}

struct Tex {
  bool ok = false;
  int w = 0, h = 0;
  GXTexObj obj{};
  std::vector< uint8_t > data;
};
std::vector< std::vector< uint8_t > > sParked;
void Park(Tex& t) {
  if (!t.data.empty()) {
    sParked.push_back(std::move(t.data));
  }
  t = Tex();
}

struct Beam {
  Tex fileLaser, fileDot;
  bool json = false;
  Look jsonLook;
  Tex procLaser, procDot;
  uint32_t procKey = 0;
  bool procMade = false;
  bool shownLogged = false;
};
Beam sBeam[kBeams];
bool sLoaded = false;
int sLoadedReload = 0;
bool sShown = false;

bool IsPow2(int v) { return v > 0 && (v & (v - 1)) == 0; }

void Finish(Tex& t, int w, int h, std::vector< uint8_t >&& rgba, bool repeatS, bool repeatT = false) {
  int levels = 1;
  if (IsPow2(w) && IsPow2(h)) {
    for (int d = std::min(w, h); d > 1; d >>= 1) {
      ++levels;
    }
  }
  size_t total = 0;
  for (int l = 0; l < levels; ++l) {
    total += size_t(w >> l) * size_t(h >> l) * 4;
  }
  rgba.resize(total);
  size_t from = 0;
  size_t to = size_t(w) * size_t(h) * 4;
  for (int l = 1; l < levels; ++l) {
    const int sw = w >> (l - 1), dw = w >> l, dh = h >> l;
    for (int y = 0; y < dh; ++y) {
      for (int x = 0; x < dw; ++x) {
        for (int c = 0; c < 4; ++c) {
          const uint8_t* q = rgba.data() + from;
          const int sum = q[((2 * y) * sw + 2 * x) * 4 + c] + q[((2 * y) * sw + 2 * x + 1) * 4 + c] +
                          q[((2 * y + 1) * sw + 2 * x) * 4 + c] + q[((2 * y + 1) * sw + 2 * x + 1) * 4 + c];
          rgba[to + (size_t(y) * dw + x) * 4 + c] = uint8_t((sum + 2) / 4);
        }
      }
    }
    from = to;
    to += size_t(dw) * size_t(dh) * 4;
  }
  t.data = std::move(rgba);
  t.w = w;
  t.h = h;
  GXInitTexObj(&t.obj, t.data.data(), u16(w), u16(h), static_cast< GXTexFmt >(GX_TF_RGBA8_PC),
               repeatS ? GX_REPEAT : GX_CLAMP, repeatT ? GX_REPEAT : GX_CLAMP, levels > 1 ? GX_TRUE : GX_FALSE);
  GXInitTexObjLOD(&t.obj, levels > 1 ? GX_LIN_MIP_LIN : GX_LINEAR, GX_LINEAR, 0.f, float(levels - 1), 0.f, GX_FALSE,
                  GX_FALSE, repeatS ? GX_ANISO_4 : GX_ANISO_1);
  t.ok = true;
}

bool LoadPng(const std::string& path, Tex& t, bool repeatS, bool repeatT = false) {
  SDL_Surface* loaded = SDL_LoadPNG(path.c_str());
  if (loaded == nullptr) {
    return false;
  }
  SDL_Surface* rgba = SDL_ConvertSurface(loaded, SDL_PIXELFORMAT_RGBA32);
  SDL_DestroySurface(loaded);
  if (rgba == nullptr) {
    PortLog::Write("[vr] laser: %s: no RGBA conversion (%s)\n", path.c_str(), SDL_GetError());
    return false;
  }
  const int w = rgba->w, h = rgba->h;
  if (w < 2 || h < 2 || w > 4096 || h > 4096) {
    PortLog::Write("[vr] laser: %s is %dx%d: not used\n", path.c_str(), w, h);
    SDL_DestroySurface(rgba);
    return false;
  }
  std::vector< uint8_t > px(size_t(w) * size_t(h) * 4);
  for (int y = 0; y < h; ++y) {
    std::memcpy(px.data() + size_t(y) * w * 4, static_cast< const uint8_t* >(rgba->pixels) + size_t(y) * rgba->pitch,
                size_t(w) * 4);
  }
  SDL_DestroySurface(rgba);
  for (size_t i = 0; i < px.size(); i += 4) {
    const unsigned a = px[i + 3];
    if (a != 255) {
      px[i] = uint8_t((px[i] * a + 127) / 255);
      px[i + 1] = uint8_t((px[i + 1] * a + 127) / 255);
      px[i + 2] = uint8_t((px[i + 2] * a + 127) / 255);
      px[i + 3] = 255;
    }
  }
  Finish(t, w, h, std::move(px), repeatS, repeatT);
  return true;
}

Look ReadLook(const PortJson::Value& e, int beam) {
  const Look proc = Procedural(beam);
  Look l;
  const auto num = [&e](const char* key) {
    const PortJson::Value* v = e.Find(key);
    return v != nullptr ? float(v->AsNumber(0.0)) : 0.f;
  };
  l.width = num("width_m");
  l.tile = num("tile_m");
  l.scroll = num("scroll_mps");
  l.pulseHz = num("pulse_hz");
  l.pulseAmount = num("pulse_amount");
  l.wobble = num("wobble_m");
  l.wobbleWavelength = num("wobble_wavelength_m");
  l.wobbleHz = num("wobble_hz");
  l.flicker = num("flicker");
  l.dotSize = num("dot_size_m");
  l.glint = num("glint");
  l.glintHz = num("glint_hz");
  l.glintMps = num("glint_mps");
  if (!(l.width > 0.f)) l.width = proc.width;
  if (!(l.tile > 0.f)) l.tile = proc.tile;
  if (!(l.dotSize > 0.f)) l.dotSize = proc.dotSize;
  if (const PortJson::Value* tint = e.Find("tint"); tint != nullptr && tint->IsArray() && tint->AsArray().size() >= 3) {
    for (int c = 0; c < 3; ++c) {
      l.tint[c] = std::max(0.f, float(tint->AsArray()[c].AsNumber(1.0)));
    }
  }
  return l;
}

constexpr int kBladeFrames = 4;
struct BladeMesh {
  bool ok = false;
  uint32_t count = 0;
  int frames = 0;
  std::vector< float > pos[kBladeFrames];
  std::vector< float > nrm[kBladeFrames];
  std::vector< float > uv;
  std::vector< uint8_t > part;
  std::vector< uint32_t > index[2];
  Tex tex[2];
  float from = 0.9f, to = 1.25f, rest = 1.73f;
  float vPerM[2] = {0.571f, 0.522f};
};
BladeMesh sBlade;

bool ReadBladeFrame(const std::string& path, BladeMesh& m, int frame) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    return false;
  }
  const std::vector< char > raw((std::istreambuf_iterator< char >(in)), std::istreambuf_iterator< char >());
  if (raw.size() < 12 || std::memcmp(raw.data(), "HLM1", 4) != 0) {
    PortLog::Write("[vr] sword: %s is not an HLM1 file\n", path.c_str());
    return false;
  }
  size_t at = 4;
  const auto u32 = [&raw, &at](uint32_t& out) {
    if (at + 4 > raw.size()) {
      return false;
    }
    std::memcpy(&out, raw.data() + at, 4);
    at += 4;
    return true;
  };
  uint32_t vertexCount = 0, materialCount = 0;
  u32(vertexCount);
  u32(materialCount);
  if (vertexCount == 0 || vertexCount > 200000u || at + size_t(vertexCount) * 32 > raw.size()) {
    PortLog::Write("[vr] sword: %s: short vertex data\n", path.c_str());
    return false;
  }
  if (frame > 0 && vertexCount != m.count) {
    PortLog::Write("[vr] sword: %s has %u vertices, frame 0 has %u: not used\n", path.c_str(), vertexCount, m.count);
    return false;
  }
  std::vector< float > all(size_t(vertexCount) * 8);
  std::memcpy(all.data(), raw.data() + at, all.size() * 4);
  at += all.size() * 4;
  m.pos[frame].resize(size_t(vertexCount) * 3);
  m.nrm[frame].resize(size_t(vertexCount) * 3);
  if (frame == 0) {
    m.uv.resize(size_t(vertexCount) * 2);
  }
  for (size_t i = 0; i < vertexCount; ++i) {
    const float* v = all.data() + i * 8;
    for (int c = 0; c < 3; ++c) {
      m.pos[frame][i * 3 + c] = v[c];
      m.nrm[frame][i * 3 + c] = v[3 + c];
    }
    if (frame == 0) {
      m.uv[i * 2] = v[6];
      m.uv[i * 2 + 1] = v[7];
    }
  }
  if (frame > 0) {
    return true;
  }
  m.count = vertexCount;
  m.part.assign(vertexCount, 0);
  m.index[0].clear();
  m.index[1].clear();
  for (uint32_t k = 0; k < materialCount; ++k) {
    uint32_t nameLength = 0, indexCount = 0;
    if (!u32(nameLength) || nameLength > 64u || at + nameLength > raw.size()) {
      PortLog::Write("[vr] sword: %s: bad material %u name\n", path.c_str(), k);
      return false;
    }
    const std::string name(raw.data() + at, nameLength);
    at += nameLength;
    if (!u32(indexCount) || indexCount % 3u != 0u || at + size_t(indexCount) * 4 > raw.size()) {
      PortLog::Write("[vr] sword: %s: short indices in %s\n", path.c_str(), name.c_str());
      return false;
    }
    const int part = name == "core" ? 0 : (name == "glow" ? 1 : -1);
    if (part >= 0) {
      std::vector< uint32_t >& idx = m.index[part];
      const size_t first = idx.size();
      idx.resize(first + indexCount);
      std::memcpy(idx.data() + first, raw.data() + at, size_t(indexCount) * 4);
      for (size_t i = first; i < idx.size(); ++i) {
        if (idx[i] >= vertexCount) {
          PortLog::Write("[vr] sword: %s: %s indexes vertex %u of %u\n", path.c_str(), name.c_str(), idx[i],
                         vertexCount);
          return false;
        }
        m.part[idx[i]] = uint8_t(part);
      }
    }
    at += size_t(indexCount) * 4;
  }
  return !m.index[0].empty() || !m.index[1].empty();
}

void LoadBlade() {
  BladeMesh& m = sBlade;
  Park(m.tex[0]);
  Park(m.tex[1]);
  m = BladeMesh();
  const char* base = SDL_GetBasePath();
  const std::string dir = std::string(base != nullptr ? base : "") + "sword/";
  if (!ReadBladeFrame(dir + "sword_f0.bin", m, 0) && !ReadBladeFrame(dir + "sword.bin", m, 0)) {
    PortLog::Write("[vr] sword: no two-handed blade model in %s: the flat blade is drawn instead\n", dir.c_str());
    return;
  }
  m.frames = 1;
  for (int i = 1; i < kBladeFrames; ++i) {
    char name[32];
    std::snprintf(name, sizeof(name), "sword_f%d.bin", i);
    if (!ReadBladeFrame(dir + name, m, i)) {
      break;
    }
    m.frames = i + 1;
  }
  std::string sizes = "sword_manifest.json missing (built-in sizes)";
  std::ifstream in(dir + "sword_manifest.json", std::ios::binary);
  if (in) {
    const std::string text((std::istreambuf_iterator< char >(in)), std::istreambuf_iterator< char >());
    PortJson::Value doc;
    size_t at = 0;
    const char* why = nullptr;
    if (!PortJson::Parse(text, doc, at, &why)) {
      sizes = "sword_manifest.json NOT READ (built-in sizes)";
    } else {
      const auto num = [&doc](const char* key) {
        const PortJson::Value* v = doc.Find(key);
        return v != nullptr ? float(v->AsNumber(0.0)) : 0.f;
      };
      const float from = num("stretch_from_m"), to = num("stretch_to_m"), rest = num("rest_length_m");
      if (from > 0.f && to > from + 0.01f && rest > to) {
        m.from = from;
        m.to = to;
        m.rest = rest;
        sizes = "sizes from sword_manifest.json";
      } else {
        sizes = "sword_manifest.json has no usable stretch values (built-in sizes)";
      }
    }
  }
  for (int part = 0; part < 2; ++part) {
    double vFrom = 0.0, vTo = 0.0;
    int nFrom = 0, nTo = 0;
    for (size_t i = 0; i < m.count; ++i) {
      if (m.part[i] != part) {
        continue;
      }
      const float y = m.pos[0][i * 3 + 1];
      if (std::fabs(y - m.from) < 2.e-3f) {
        vFrom += m.uv[i * 2 + 1];
        ++nFrom;
      } else if (std::fabs(y - m.to) < 2.e-3f) {
        vTo += m.uv[i * 2 + 1];
        ++nTo;
      }
    }
    if (nFrom > 0 && nTo > 0) {
      const float perM = float(vTo / nTo - vFrom / nFrom) / (m.to - m.from);
      if (std::fabs(perM) > 0.01f && std::fabs(perM) < 100.f) {
        m.vPerM[part] = perM;
      }
    }
  }
  const bool core = LoadPng(dir + "sword_core_emit.png", m.tex[0], true, true);
  const bool glow = LoadPng(dir + "sword_glow_emit.png", m.tex[1], false, true);
  m.ok = (core && !m.index[0].empty()) || (glow && !m.index[1].empty());
  PortLog::Write("[vr] sword: two-handed blade from %s: %u vertices, %d shape frame(s), core %zu triangles%s, glow %zu "
                 "triangles%s; %s: rest %.2f m, body %.2f to %.2f m, V per metre %.3f / %.3f%s\n",
                 dir.c_str(), m.count, m.frames, m.index[0].size() / 3, core ? "" : " (PNG missing)",
                 m.index[1].size() / 3, glow ? "" : " (PNG missing)", sizes.c_str(), m.rest, m.from, m.to, m.vPerM[0],
                 m.vPerM[1], m.ok ? "" : "; NOT usable: the flat blade is drawn instead");
}

void LoadFiles() {
  sLoaded = true;
  sLoadedReload = sTune.reload;
  for (Beam& b : sBeam) {
    Park(b.fileLaser);
    Park(b.fileDot);
    b.json = false;
    b.shownLogged = false;
  }
  const char* base = SDL_GetBasePath();
  const std::string dir = std::string(base != nullptr ? base : "") + "laser/";
  std::string found, missing;
  for (int i = 0; i < kBeams; ++i) {
    Beam& b = sBeam[i];
    const std::string laserName = std::string("laser_") + kKey[i] + ".png";
    const std::string dotName = std::string("dot_") + kKey[i] + ".png";
    char buf[96];
    if (LoadPng(dir + laserName, b.fileLaser, true)) {
      std::snprintf(buf, sizeof(buf), "%s%s %dx%d", found.empty() ? "" : ", ", laserName.c_str(), b.fileLaser.w,
                    b.fileLaser.h);
      found += buf;
    } else {
      missing += (missing.empty() ? "" : ", ") + laserName;
    }
    if (LoadPng(dir + dotName, b.fileDot, false)) {
      std::snprintf(buf, sizeof(buf), "%s%s %dx%d", found.empty() ? "" : ", ", dotName.c_str(), b.fileDot.w,
                    b.fileDot.h);
      found += buf;
    } else {
      missing += (missing.empty() ? "" : ", ") + dotName;
    }
  }
  int jsonBeams = 0;
  std::string jsonState = "laser.json missing";
  std::ifstream in(dir + "laser.json", std::ios::binary);
  if (in) {
    const std::string text((std::istreambuf_iterator< char >(in)), std::istreambuf_iterator< char >());
    PortJson::Value doc;
    size_t at = 0;
    const char* why = nullptr;
    if (!PortJson::Parse(text, doc, at, &why)) {
      char buf[160];
      std::snprintf(buf, sizeof(buf), "laser.json NOT READ (JSON error at %zu: %s)", at, why != nullptr ? why : "?");
      jsonState = buf;
    } else {
      const PortJson::Value* root = doc.Find("beams");
      if (root == nullptr || !root->IsObject()) {
        root = &doc;
      }
      for (int i = 0; i < kBeams; ++i) {
        if (const PortJson::Value* e = root->Find(kKey[i]); e != nullptr && e->IsObject()) {
          sBeam[i].jsonLook = ReadLook(*e, i);
          sBeam[i].json = true;
          ++jsonBeams;
        }
      }
      char buf[96];
      std::snprintf(buf, sizeof(buf), "laser.json: %d of 5 beams", jsonBeams);
      jsonState = buf;
    }
  }
  PortLog::Write("[vr] laser: looks from %s: found %s; %s; missing %s (each missing part = the procedural look)%s\n",
                 dir.c_str(), found.empty() ? "no PNG" : found.c_str(), jsonState.c_str(),
                 missing.empty() ? "none" : missing.c_str(), sTune.files ? "" : "; laser_files=0: procedural forced");
  LoadBlade();
}

float Hash01(uint32_t a, uint32_t b) {
  uint32_t h = a * 0x9E3779B1u + b * 0x85EBCA77u + 0x27D4EB2Fu;
  h ^= h >> 15;
  h *= 0x2C1B3C6Du;
  h ^= h >> 12;
  h *= 0x297A2D39u;
  h ^= h >> 15;
  return float(h) * (1.f / 4294967295.f);
}
float Smooth(float e0, float e1, float x) {
  const float t = std::clamp((x - e0) / (e1 - e0), 0.f, 1.f);
  return t * t * (3.f - 2.f * t);
}
float Noise(float u, int cells, uint32_t seed) {
  const float x = u * float(cells);
  const float fl = std::floor(x);
  const int i0 = ((int(fl) % cells) + cells) % cells;
  const int i1 = (i0 + 1) % cells;
  float f = x - fl;
  f = f * f * (3.f - 2.f * f);
  const float a = Hash01(uint32_t(i0), seed), b = Hash01(uint32_t(i1), seed);
  return a + (b - a) * f;
}
uint8_t Byte(float v) { return uint8_t(std::clamp(v, 0.f, 1.f) * 255.f + 0.5f); }

uint32_t BeamColours(int beam, float core[3], float mid[3]) {
  static const float kCore[kBeams][3] = {
      {1.f, 0.95f, 0.72f}, {0.92f, 1.f, 1.f}, {0.96f, 0.88f, 1.f}, {1.f, 0.86f, 0.45f}, {0.82f, 0.94f, 1.f}};
  static const float kMid[kBeams][3] = {
      {1.f, 0.72f, 0.18f}, {0.62f, 0.88f, 1.f}, {0.66f, 0.40f, 1.f}, {1.f, 0.30f, 0.06f}, {0.22f, 0.65f, 1.f}};
  const std::optional< uint32_t > pick = PortBeamColours::Colour(beam);
  if (pick.has_value()) {
    mid[0] = float((*pick >> 16) & 0xFF) / 255.f;
    mid[1] = float((*pick >> 8) & 0xFF) / 255.f;
    mid[2] = float(*pick & 0xFF) / 255.f;
    for (int c = 0; c < 3; ++c) {
      core[c] = mid[c] + (1.f - mid[c]) * 0.7f;
    }
    return 0x01000000u | (*pick & 0xFFFFFFu);
  }
  for (int c = 0; c < 3; ++c) {
    core[c] = kCore[beam][c];
    mid[c] = kMid[beam][c];
  }
  return 0u;
}

void MakeProceduralLaser(int beam, const float core[3], const float mid[3], Tex& t) {
  constexpr int w = 256, h = 32;
  std::vector< uint8_t > px(size_t(w) * h * 4);
  for (int x = 0; x < w; ++x) {
    const float u = (float(x) + 0.5f) / float(w);
    float m = 1.f;
    float dc = 0.f;
    switch (beam) {
    case 1:
      m = 0.9f;
      break;
    case 2:
      m = 0.7f + 0.3f * (0.5f + 0.5f * std::sin(2.f * kPi * 3.f * u));
      dc = 0.05f * std::sin(2.f * kPi * 2.f * u);
      break;
    case 3:
      m = (0.55f + 0.45f * Noise(u, 9, 31)) * (0.85f + 0.3f * std::pow(Noise(u, 23, 32), 3.f));
      break;
    case 4:
      m = 0.65f + 0.35f * Noise(u, 5, 41);
      dc = 0.12f * (Noise(u, 4, 42) - 0.5f);
      break;
    default:
      m = 0.8f + 0.2f * (0.5f + 0.5f * std::cos(2.f * kPi * 2.f * u));
      break;
    }
    for (int y = 0; y < h; ++y) {
      const float v = (float(y) + 0.5f) / float(h);
      const float d = std::fabs(v - 0.5f - dc) * 2.f;
      const float ic = std::exp(-(d / 0.10f) * (d / 0.10f));
      const float im = 0.85f * std::exp(-(d / 0.30f) * (d / 0.30f));
      const float ih = 0.30f * std::exp(-(d / 0.65f) * (d / 0.65f));
      const float edge = 1.f - Smooth(0.82f, 1.f, std::fabs(v - 0.5f) * 2.f);
      float rgb[3];
      for (int c = 0; c < 3; ++c) {
        rgb[c] = (core[c] * ic * (0.75f + 0.25f * m) + mid[c] * im * m + mid[c] * 0.55f * ih * m) * edge;
      }
      if (beam == 1) {
        for (int k = 0; k < 4; ++k) {
          const float uk = Hash01(uint32_t(k), 11), vk = 0.5f + (Hash01(uint32_t(k), 12) - 0.5f) * 0.3f;
          float du = std::fabs(u - uk);
          du = std::min(du, 1.f - du) * float(w);
          const float dv = (v - vk) * float(h);
          const float spot = 0.9f * std::exp(-(du / 2.2f) * (du / 2.2f) - (dv / 1.4f) * (dv / 1.4f)) * edge;
          for (float& c : rgb) c += spot;
        }
      }
      uint8_t* p = px.data() + (size_t(y) * w + x) * 4;
      p[0] = Byte(rgb[0]), p[1] = Byte(rgb[1]), p[2] = Byte(rgb[2]), p[3] = 255;
    }
  }
  Finish(t, w, h, std::move(px), true);
}

void MakeProceduralDot(int beam, const float core[3], const float mid[3], Tex& t) {
  constexpr int n = 64;
  std::vector< uint8_t > px(size_t(n) * n * 4);
  for (int y = 0; y < n; ++y) {
    for (int x = 0; x < n; ++x) {
      const float fx = (float(x) + 0.5f) / float(n) * 2.f - 1.f, fy = (float(y) + 0.5f) / float(n) * 2.f - 1.f;
      const float r = std::sqrt(fx * fx + fy * fy);
      const float ic = std::exp(-(r / 0.14f) * (r / 0.14f));
      const float ig = 0.7f * std::exp(-(r / 0.42f) * (r / 0.42f));
      const auto ray = [](float a, float b) {
        return std::exp(-(std::fabs(a) / 0.035f) * (std::fabs(a) / 0.035f)) * std::exp(-(b / 0.8f) * (b / 0.8f));
      };
      float rays = 0.4f * (ray(fx, fy) + ray(fy, fx));
      if (beam == 1 || beam == 3) {
        const float s = 0.70710678f;
        rays += 0.25f * (ray((fx - fy) * s, (fx + fy) * s) + ray((fx + fy) * s, (fx - fy) * s));
      }
      const float ring = beam == 2 ? 0.35f * std::exp(-((r - 0.6f) / 0.06f) * ((r - 0.6f) / 0.06f)) : 0.f;
      const float border = 1.f - Smooth(0.78f, 1.f, r);
      uint8_t* p = px.data() + (size_t(y) * n + x) * 4;
      for (int c = 0; c < 3; ++c) {
        p[c] = Byte((core[c] * ic + mid[c] * (ig + rays + ring)) * border);
      }
      p[3] = 255;
    }
  }
  Finish(t, n, n, std::move(px), false);
}

void EnsureProcedural(int beam) {
  Beam& b = sBeam[beam];
  float core[3], mid[3];
  const uint32_t key = BeamColours(beam, core, mid);
  if (b.procMade && b.procKey == key) {
    return;
  }
  Park(b.procLaser);
  Park(b.procDot);
  MakeProceduralLaser(beam, core, mid, b.procLaser);
  MakeProceduralDot(beam, core, mid, b.procDot);
  b.procKey = key;
  b.procMade = true;
}

double Now() {
  static const std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
  return std::chrono::duration< double >(std::chrono::steady_clock::now() - t0).count();
}

}

bool TuneKey(const std::string& key, const std::string& value, float number) {
  Tune& t = sPending;
  if (key == "laser") t.on = value != "0";
  else if (key == "laser_range") { if (number > 0.f) t.range = number; }
  else if (key == "laser_assist") t.assist = value != "0";
  else if (key == "laser_hide_locked") t.hideLocked = value != "0";
  else if (key == "laser_bright") { if (number >= 0.f) t.bright = number; }
  else if (key == "laser_width_scale") { if (number > 0.f) t.widthScale = number; }
  else if (key == "laser_min_deg") { if (number >= 0.f) t.minDeg = number; }
  else if (key == "laser_dot_scale") { if (number >= 0.f) t.dotScale = number; }
  else if (key == "laser_dot_deg") { if (number >= 0.f) t.dotDeg = number; }
  else if (key == "laser_muzzle_glow") { if (number >= 0.f) t.muzzleGlow = number; }
  else if (key == "laser_files") t.files = value != "0";
  else if (key == "laser_reload") t.reload = int(number);
  else if (key == "sword2_scale") { if (number > 0.f) t.bladeScale = number; }
  else if (key == "sword2_bright") { if (number >= 0.f) t.bladeBright = number; }
  else if (key == "sword2_glow") { if (number >= 0.f) t.bladeGlow = number; }
  else if (key == "sword2_core_k") { if (number >= 0.f) t.bladeCoreK = number; }
  else if (key == "sword2_glow_k") { if (number >= 0.f) t.bladeGlowK = number; }
  else if (key == "sword2_near") { if (number >= 0.f) t.bladeNear = number; }
  else if (key == "sword2_near_m") { if (number > 0.f) t.bladeNearM = number; }
  else if (key == "sword2_flow") t.bladeFlow = number;
  else if (key == "sword2_hz") { if (number >= 0.f) t.bladeHz = number; }
  else if (key == "sword2_boil") t.bladeBoil = value != "0";
  else if (key == "sword2_opacity") { if (number >= 0.f) t.bladeOpacity = number; }
  else if (key == "sword_opacity") { if (number >= 0.f) t.swordOpacity = number; }
  else if (key == "sword2_tint") {
    char* end = nullptr;
    const unsigned long rgb = std::strtoul(value.c_str(), &end, 16);
    if (value.size() == 6 && end != nullptr && *end == '\0') {
      t.bladeTint[0] = float((rgb >> 16) & 0xFF) / 255.f;
      t.bladeTint[1] = float((rgb >> 8) & 0xFF) / 255.f;
      t.bladeTint[2] = float(rgb & 0xFF) / 255.f;
    }
  }
  else return false;
  return true;
}

void TuneDone() {
  sTune = sPending;
  sPending = Tune();
  if ((!sLoaded && PortVr::VrImmersive()) || (sLoaded && sTune.reload != sLoadedReload)) {
    LoadFiles();
  }
}

void Preload() {
  if (!sLoaded && PortVr::VrImmersive()) {
    LoadFiles();
  }
}

bool Allowed(const CStateManager& mgr) {
  const CPlayer* player = mgr.GetPlayer();
  return PortVr::VrImmersive() && player != nullptr &&
         player->GetMorphballTransitionState() == CPlayer::kMS_Unmorphed &&
         player->GetCameraState() == CPlayer::kCS_FirstPerson && mgr.GetCameraManager()->IsInFPCamera() &&
         player->GetOrbitState() != CPlayer::kOS_Grapple && player->GetGrappleState() == CPlayer::kGS_None;
}
bool PointerWanted(const CStateManager& mgr) {
  return Allowed(mgr) && sTune.on &&
         ControlMapper::GetDigitalInput(ControlMapper::kC_OrbitObject, mgr.GetFinalInput());
}

bool LockedOnTarget(const CStateManager& mgr) {
  const CPlayer* player = mgr.GetPlayer();
  if (player == nullptr || player->GetOrbitTargetId() == kInvalidUniqueId) {
    return false;
  }
  const CPlayer::EPlayerOrbitState s = player->GetOrbitState();
  return s == CPlayer::kOS_OrbitObject || s == CPlayer::kOS_ForcedOrbitObject;
}

void RenderBlade(const Frame& f, const Blade& blade) {
  const Tune& tune = sTune;
  const BladeMesh& m = sBlade;
  if (!f.barrelDir.CanBeNormalized()) {
    return;
  }
  const float worldScale = PortVr::GetVrSettings().world_scale;
  const float upm = worldScale > 0.f ? worldScale : 1.53f;
  const CVector3f start = f.toWorld * f.muzzle;
  const CVector3f axisY = f.toWorld.Rotate(f.barrelDir).AsNormalized();
  CVector3f axisX = CVector3f::Cross(axisY, f.toWorld.Rotate(CVector3f(0.f, 0.f, 1.f)));
  if (!axisX.CanBeNormalized()) {
    axisX = CVector3f::Cross(axisY, f.toWorld.Rotate(CVector3f(1.f, 0.f, 0.f)));
  }
  if (!axisX.CanBeNormalized()) {
    return;
  }
  axisX = axisX.AsNormalized();
  const CVector3f axisZ = CVector3f::Cross(axisX, axisY);

  static CVector3f sEyeBefore = CVector3f::Zero();
  const CVector3f eyeNow = f.worldView.GetTranslation();
  const CVector3f eye = (eyeNow - sEyeBefore).Magnitude() < 0.12f * upm ? (eyeNow + sEyeBefore) * 0.5f : eyeNow;
  sEyeBefore = eyeNow;

  const double now = Now();
  const bool charging = !blade.on;
  const float charge = std::clamp(blade.charge, 0.f, 1.f);
  int frameA = 0, frameB = 0;
  float blend = 0.f, jitter = 1.f;
  if (m.frames > 1 && tune.bladeHz > 0.f) {
    const double steps = std::fmod(now * double(tune.bladeHz), 1048576.0);
    const uint32_t n = uint32_t(steps);
    blend = float(steps - double(n));
    blend = blend * blend * (3.f - 2.f * blend);
    const uint32_t frames = uint32_t(m.frames);
    frameA = int((n + (Hash01(n / 4u, 5) < 0.3f ? 1u : 0u)) % frames);
    frameB = int((n + 1u + (Hash01((n + 1u) / 4u, 5) < 0.3f ? 1u : 0u)) % frames);
    const float j0 = Hash01(n, 21), j1 = Hash01(n + 1u, 21);
    jitter = 1.f + 0.05f * (2.f * (j0 + (j1 - j0) * blend) - 1.f);
  }
  const float settle = charging ? 0.f : 1.f - Smooth(0.f, 0.35f, blade.age);
  const float s = tune.bladeScale * (charging ? 0.12f + 0.2f * charge : 1.f);
  const float xz = s * jitter * (1.f + 0.35f * settle);
  const float rest = m.rest * s, from = m.from * s, to = m.to * s;
  const float span = to - from;
  const float lengthM = charging ? 1.2f * s : std::max(0.05f, blade.lengthM);
  const float extra = lengthM > rest ? lengthM - rest : 0.f;
  const float squash = lengthM < rest ? lengthM / rest : 1.f;
  const uint32_t frame30 = uint32_t(std::fmod(now * 30.0, 1048576.0));
  const float flick = charging ? 0.6f + 0.4f * Hash01(frame30, 33) : 1.f - 0.12f * Hash01(frame30, 34);
  const float level[2] = {tune.bladeBright * flick * (1.f + 0.6f * settle),
                          tune.bladeBright * tune.bladeGlow * flick * (1.f + 0.6f * settle)};
  const float power[2] = {tune.bladeCoreK, tune.bladeGlowK};
  float tint[2][3];
  for (int c = 0; c < 3; ++c) {
    tint[1][c] = std::clamp(tune.bladeTint[c], 0.f, 1.f);
    tint[0][c] = tint[1][c] + (1.f - tint[1][c]) * 0.7f;
  }
  float scroll[2];
  for (int part = 0; part < 2; ++part) {
    const double rate = double(tune.bladeFlow) * double(m.vPerM[part]) / double(s) * (part == 0 ? 1.0 : 0.7);
    scroll[part] = float(std::fmod(now * rate, 1.0));
    if (tune.bladeBoil) {
      scroll[part] += Hash01(uint32_t(std::fmod(now * 5.0, 1048576.0)), 9u + uint32_t(part));
    }
  }
  const float nearFrom = 0.3f * upm;
  const float nearTo = std::max(0.35f, tune.bladeNearM) * upm;
  const float nearMin = std::clamp(tune.bladeNear, 0.f, 1.f);

  static std::vector< float > sPos;
  static std::vector< float > sTexV;
  static std::vector< uint32_t > sColour;
  static std::vector< uint32_t > sSolid;
  sPos.resize(size_t(m.count) * 3);
  sTexV.resize(m.count);
  sColour.resize(m.count);
  sSolid.resize(m.count);
  const float opacity = std::clamp(tune.bladeOpacity, 0.f, 1.f) * (charging ? flick : 1.f);
  const auto byte = [](float t) { return uint32_t(std::clamp(t, 0.f, 1.f) * 255.f + 0.5f); };
  const uint32_t solidTint = (byte(tint[1][0]) << 24) | (byte(tint[1][1]) << 16) | (byte(tint[1][2]) << 8);
  const float* pa = m.pos[frameA].data();
  const float* pb = m.pos[frameB].data();
  const float* na = m.nrm[frameA].data();
  const float* nb = m.nrm[frameB].data();
  for (size_t i = 0; i < m.count; ++i) {
    const int part = m.part[i];
    const float px = pa[i * 3] + (pb[i * 3] - pa[i * 3]) * blend;
    const float py = pa[i * 3 + 1] + (pb[i * 3 + 1] - pa[i * 3 + 1]) * blend;
    const float pz = pa[i * 3 + 2] + (pb[i * 3 + 2] - pa[i * 3 + 2]) * blend;
    float y = py * s;
    float v = m.uv[i * 2 + 1];
    if (extra > 0.f) {
      if (y >= to - 1.e-4f) {
        y += extra;
        v += extra * m.vPerM[part] / s;
      } else if (y > from) {
        const float q = (y - from) / span;
        y += extra * q;
        v += extra * q * m.vPerM[part] / s;
      }
    } else {
      y *= squash;
    }
    const CVector3f p = start + (axisX * (px * xz) + axisY * y + axisZ * (pz * xz)) * upm;
    sPos[i * 3] = p.GetX();
    sPos[i * 3 + 1] = p.GetY();
    sPos[i * 3 + 2] = p.GetZ();
    sTexV[i] = v - scroll[part];
    const float nx = na[i * 3] + (nb[i * 3] - na[i * 3]) * blend;
    const float ny = na[i * 3 + 1] + (nb[i * 3 + 1] - na[i * 3 + 1]) * blend;
    const float nz = na[i * 3 + 2] + (nb[i * 3 + 2] - na[i * 3 + 2]) * blend;
    const CVector3f normal = axisX * nx + axisY * ny + axisZ * nz;
    const CVector3f toEye = eye - p;
    const float dist = toEye.Magnitude();
    float facing = 1.f;
    if (dist > 1.e-4f && normal.CanBeNormalized()) {
      facing = std::fabs(CVector3f::Dot(normal.AsNormalized(), toEye) / dist);
    }
    const float k = power[part];
    const float shade = k <= 0.f ? 1.f : (k == 1.f ? facing : std::pow(facing, k));
    const float nearK = nearMin + (1.f - nearMin) * Smooth(nearFrom, nearTo, dist);
    const float amount = level[part] * shade * nearK;
    const auto c = [amount](float t) { return uint32_t(std::clamp(t * amount, 0.f, 1.f) * 255.f + 0.5f); };
    sColour[i] = (c(tint[part][0]) << 24) | (c(tint[part][1]) << 16) | (c(tint[part][2]) << 8) | 0xFFu;
    sSolid[i] = solidTint | byte(opacity * nearK * (k <= 0.f ? 1.f : std::pow(facing, 0.5f * k)));
  }

  PortBeamColours::Scope noTint(PortBeamColours::kNoTint);
  const CTransform4f savedView = CGraphics::GetViewMatrix();
  const float depthNear = CGraphics::GetDepthNear(), depthFar = CGraphics::GetDepthFar();
  const ERglCullMode cullBefore = CGraphics::GetCullMode();
  CGraphics::SetViewPointMatrix(f.worldView);
  CGraphics::SetDepthRange(kDepthWorld, kDepthFar);
  CGraphics::SetCullMode(kCM_None);
  CGraphics::SetModelMatrix(CTransform4f::Identity());
  static const GXVtxDescList kVtx[] = {
      {GX_VA_POS, GX_DIRECT},
      {GX_VA_CLR0, GX_DIRECT},
      {GX_VA_TEX0, GX_DIRECT},
      {GX_VA_NULL, GX_NONE},
  };
  CGX::SetVtxDescv(kVtx);
  CGX::SetNumChans(1);
  CGX::SetNumTevStages(1);
  CGX::SetNumIndStages(0);
  CGX::SetChanCtrl(CGX::Channel0, false, GX_SRC_VTX, GX_SRC_VTX, GX_LIGHT_NULL, GX_DF_NONE, GX_AF_NONE);
  CGX::SetAlphaCompare(GX_ALWAYS, 0, GX_AOP_OR, GX_ALWAYS, 0);
  CGX::SetBlendMode(GX_BM_BLEND, GX_BL_ONE, GX_BL_ONE, GX_LO_CLEAR);
  CGX::SetZMode(true, GX_LEQUAL, false);
  CGX::SetNumTexGens(1);
  CGX::SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY, GX_FALSE, GX_PTIDENTITY);
  CGX::SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
  GXSetTevSwapMode(GX_TEVSTAGE0, GX_TEV_SWAP0, GX_TEV_SWAP0);
  CGX::SetTevDirect(GX_TEVSTAGE0);
  CGraphics::SetTevOp(kTS_Stage0, CGraphics::kEnvModulate);
  CGraphics::SetTevOp(kTS_Stage1, CGraphics::kEnvPassthru);
  const auto draw = [](int part, const std::vector< uint32_t >& colours) {
    const std::vector< uint32_t >& idx = m.index[part];
    CTexture::InvalidateTexmap(GX_TEXMAP0);
    GXLoadTexObj(&sBlade.tex[part].obj, GX_TEXMAP0);
    constexpr size_t kChunk = 60000;
    for (size_t first = 0; first < idx.size(); first += kChunk) {
      const size_t n = std::min(kChunk, idx.size() - first);
      CGX::Begin(GX_TRIANGLES, GX_VTXFMT0, ushort(n));
      for (size_t j = first; j < first + n; ++j) {
        const uint32_t i = idx[j];
        GXPosition3f32(sPos[i * 3], sPos[i * 3 + 1], sPos[i * 3 + 2]);
        GXColor1u32(colours[i]);
        GXTexCoord2f32(m.uv[i * 2], sTexV[i]);
      }
      CGX::End();
    }
  };
  if (opacity > 0.f && !m.index[0].empty() && sBlade.tex[0].ok) {
    CGX::SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
    CGraphics::SetTevOp(kTS_Stage0, CGraphics::kEnvPassthru);
    draw(0, sSolid);
    CGX::SetBlendMode(GX_BM_BLEND, GX_BL_ONE, GX_BL_ONE, GX_LO_CLEAR);
    CGraphics::SetTevOp(kTS_Stage0, CGraphics::kEnvModulate);
  }
  for (int part = 0; part < 2; ++part) {
    if (m.index[part].empty() || !sBlade.tex[part].ok) {
      continue;
    }
    draw(part, sColour);
  }
  CGraphics::SetCullMode(cullBefore);
  CGraphics::SetDepthRange(depthNear, depthFar);
  CGraphics::SetViewPointMatrix(savedView);
}

void Render(const CStateManager& mgr, const Frame& f) {
  const Tune& tune = sTune;
  const CPlayer* player = mgr.GetPlayer();
  Sword sword = SwordState();
  const Blade blade = BladeState();
  if (blade.on || blade.charge > 0.f) {
    if (!sLoaded || sLoadedReload != tune.reload) {
      LoadFiles();
    }
    if (sBlade.ok) {
      if (Allowed(mgr)) {
        RenderBlade(f, blade);
      }
      sShown = false;
      return;
    }
    if (blade.on) {
      sword.on = true;
      sword.lengthM = blade.lengthM;
      sword.widthM = 1.f;
    }
  }
  if (!(sword.on ? Allowed(mgr) : PointerWanted(mgr))) {
    sShown = false;
    return;
  }
  {
    static bool sHidLogged = false;
    const bool hide = !sword.on && tune.hideLocked && LockedOnTarget(mgr);
    if (hide != sHidLogged) {
      sHidLogged = hide;
      PortLog::Write(hide ? "[vr] laser: hidden, locked on object %04X (the tracking ring has the target)\n"
                          : "[vr] laser: back, nothing locked (last %04X)\n",
                     unsigned(player != nullptr ? player->GetOrbitTargetId().Value() : 0xFFFF));
    }
    if (hide) {
      sShown = false;
      return;
    }
  }
  if (!sLoaded || sLoadedReload != tune.reload) {
    LoadFiles();
  }
  const int beam = sword.on ? 3 : std::clamp(f.beam, 0, kBeams - 1);
  const float worldScale = PortVr::GetVrSettings().world_scale;
  const float upm = worldScale > 0.f ? worldScale : 1.53f;

  CVector3f wayGun = tune.assist && !sword.on ? f.shotDir : f.barrelDir;
  if (!wayGun.CanBeNormalized()) {
    wayGun = f.barrelDir;
  }
  if (!wayGun.CanBeNormalized()) {
    sShown = false;
    return;
  }
  const CVector3f start = f.toWorld * f.muzzle;
  const CVector3f dir = f.toWorld.Rotate(wayGun).AsNormalized();
  const float range = sword.on ? std::max(0.05f, sword.lengthM) * upm : std::max(0.5f, tune.range) * upm;
  static const CMaterialFilter kFilter = CMaterialFilter::MakeIncludeExclude(
      CMaterialList(kMT_Solid), CMaterialList(kMT_Player, kMT_ProjectilePassthrough));
  TEntityList nearList;
  if (!sword.on) {
    mgr.BuildNearList(nearList, start, dir, range, kFilter, player);
  }
  TUniqueId hitId = kInvalidUniqueId;
  const CRayCastResult hit = mgr.RayWorldIntersection(hitId, start, dir, range, kFilter, nearList);
  const bool hitSomething = hit.IsValid();
  const float length = hitSomething ? std::clamp(CVector3f::Dot(hit.GetPoint() - start, dir), 0.f, range) : range;
  const bool hitActor = hitSomething && hitId != kInvalidUniqueId;

  Beam& b = sBeam[beam];
  const bool useJson = tune.files && b.json;
  const bool useLaserPng = tune.files && b.fileLaser.ok;
  const bool useDotPng = tune.files && b.fileDot.ok;
  if (!useLaserPng || !useDotPng) {
    EnsureProcedural(beam);
  }
  const Look look = useJson ? b.jsonLook : Procedural(beam);
  Tex& beamTex = useLaserPng ? b.fileLaser : b.procLaser;
  Tex& dotTex = useDotPng ? b.fileDot : b.procDot;

  const double now = Now();
  const float t = float(std::fmod(now, 3600.0));
  const uint32_t frame30 = uint32_t(now * 30.0);
  const float pulse = look.pulseHz > 0.f && look.pulseAmount > 0.f
                          ? 1.f - std::clamp(look.pulseAmount, 0.f, 1.f) * 0.5f *
                                      (1.f - std::sin(2.f * kPi * float(std::fmod(now * look.pulseHz, 1.0))))
                          : 1.f;
  const float flicker = std::clamp(look.flicker, 0.f, 1.f);
  const float frameFlicker = 1.f - flicker * Hash01(frame30, 7);
  const float level = tune.bright * pulse * frameFlicker;

  const CVector3f eye = f.worldView.GetTranslation();
  const CVector3f camRight = f.worldView.GetColumn(kDX).AsNormalized();
  const CVector3f camUp = f.worldView.GetColumn(kDZ).AsNormalized();
  const float tanMin = std::tan(std::max(0.f, tune.minDeg) * (kPi / 180.f));
  const float baseHalf = sword.on ? 0.5f * sword.widthM * upm : 0.5f * look.width * upm * tune.widthScale;
  const auto pack = [&look](float k) {
    const auto c = [](float v) { return uint32_t(std::clamp(v, 0.f, 1.f) * 255.f + 0.5f); };
    return (c(look.tint[0] * k) << 24) | (c(look.tint[1] * k) << 16) | (c(look.tint[2] * k) << 8) | 0xFFu;
  };

  if (!sShown && !b.shownLogged) {
    b.shownLogged = true;
    std::string lookName;
    if (!useJson && !useLaserPng && !useDotPng) {
      lookName = "procedural";
    } else {
      char buf[200];
      std::snprintf(buf, sizeof(buf), "files (%s, %s, %s)", useLaserPng ? "laser PNG" : "procedural beam",
                    useDotPng ? "dot PNG" : "procedural dot", useJson ? "laser.json entry" : "procedural motion");
      lookName = buf;
    }
    PortLog::Write("[vr] laser: shown, %s beam, look %s; %s at %.1f m (range %.0f m), width %.3f m, dot %.3f m, "
                   "aim %s, %.2f units/m\n",
                   kName[beam], lookName.c_str(), hitActor ? "hits an actor" : hitSomething ? "hits the world" : "hits nothing",
                   length / upm, range / upm, look.width * tune.widthScale, look.dotSize * tune.dotScale,
                   tune.assist ? "the shot's (assist)" : "the barrel's", upm);
  }
  sShown = true;

  PortBeamColours::Scope noTint(PortBeamColours::kNoTint);
  const CTransform4f savedView = CGraphics::GetViewMatrix();
  const float depthNear = CGraphics::GetDepthNear(), depthFar = CGraphics::GetDepthFar();
  const ERglCullMode cullBefore = CGraphics::GetCullMode();
  CGraphics::SetViewPointMatrix(f.worldView);
  CGraphics::SetDepthRange(kDepthWorld, kDepthFar);
  CGraphics::SetCullMode(kCM_None);
  CGraphics::SetModelMatrix(CTransform4f::Identity());
  static const GXVtxDescList kVtx[] = {
      {GX_VA_POS, GX_DIRECT},
      {GX_VA_CLR0, GX_DIRECT},
      {GX_VA_TEX0, GX_DIRECT},
      {GX_VA_NULL, GX_NONE},
  };
  CGX::SetVtxDescv(kVtx);
  CGX::SetNumChans(1);
  CGX::SetNumTevStages(1);
  CGX::SetNumIndStages(0);
  CGX::SetChanCtrl(CGX::Channel0, false, GX_SRC_VTX, GX_SRC_VTX, GX_LIGHT_NULL, GX_DF_NONE, GX_AF_NONE);
  CGX::SetAlphaCompare(GX_ALWAYS, 0, GX_AOP_OR, GX_ALWAYS, 0);
  CGX::SetBlendMode(GX_BM_BLEND, GX_BL_ONE, GX_BL_ONE, GX_LO_CLEAR);
  CGX::SetZMode(true, GX_LEQUAL, false);
  CGX::SetNumTexGens(1);
  CGX::SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY, GX_FALSE, GX_PTIDENTITY);
  CGX::SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
  GXSetTevSwapMode(GX_TEVSTAGE0, GX_TEV_SWAP0, GX_TEV_SWAP0);
  CGX::SetTevDirect(GX_TEVSTAGE0);
  CGraphics::SetTevOp(kTS_Stage0, CGraphics::kEnvModulate);
  CGraphics::SetTevOp(kTS_Stage1, CGraphics::kEnvPassthru);
  const auto vertex = [](const CVector3f& p, uint32_t colour, float u, float v) {
    GXPosition3f32(p.GetX(), p.GetY(), p.GetZ());
    GXColor1u32(colour);
    GXTexCoord2f32(u, v);
  };

  static std::vector< float > sAlong;
  sAlong.clear();
  const bool wobbling = look.wobble > 0.f && look.wobbleWavelength > 0.f;
  const float nearLen = wobbling ? std::min(length, 6.f * upm) : 0.f;
  if (nearLen > 0.f) {
    const float step = std::clamp(look.wobbleWavelength * upm / 10.f, 0.005f * upm, 0.05f * upm);
    const int n = std::clamp(int(std::ceil(nearLen / step)), 4, 240);
    for (int i = 0; i <= n; ++i) {
      sAlong.push_back(nearLen * float(i) / float(n));
    }
  }
  if (length > nearLen + 1.e-4f) {
    const int n = 40;
    for (int i = nearLen > 0.f ? 1 : 0; i <= n; ++i) {
      const float q = float(i) / float(n);
      sAlong.push_back(nearLen + (length - nearLen) * q * q);
    }
  }
  if (sAlong.size() >= 2 && length > 0.01f * upm && beamTex.ok) {
    CTexture::InvalidateTexmap(GX_TEXMAP0);
    GXLoadTexObj(&beamTex.obj, GX_TEXMAP0);
    const float tile = std::max(0.01f, look.tile) * upm;
    const float scrollPhase = float(std::fmod(now * double(look.scroll) / double(std::max(0.01f, look.tile)), 1.0));
    const float wobbleK = wobbling ? 2.f * kPi / (look.wobbleWavelength * upm) : 0.f;
    const float wobblePhase = float(std::fmod(now * double(look.wobbleHz), 1.0)) * 2.f * kPi;
    static std::vector< CVector3f > sCentre;
    static std::vector< CVector3f > sSide;
    static std::vector< float > sFade;
    sCentre.resize(sAlong.size());
    sSide.resize(sAlong.size());
    sFade.resize(sAlong.size());
    for (size_t i = 0; i < sAlong.size(); ++i) {
      const float s = sAlong[i];
      const CVector3f axis = start + dir * s;
      CVector3f side = CVector3f::Cross(dir, axis - eye);
      side = side.CanBeNormalized() ? side.AsNormalized() : camRight;
      CVector3f centre = axis;
      if (wobbling) {
        const float ramp = Smooth(0.f, 0.25f * upm, s) * (1.f - Smooth(4.f * upm, 6.f * upm, s));
        centre = centre + side * (look.wobble * upm * ramp * std::sin(wobbleK * s - wobblePhase));
      }
      float fade = Smooth(0.f, 0.04f * upm, s);
      if (!hitSomething) {
        fade *= 1.f - Smooth(0.75f * length, length, s);
      }
      sCentre[i] = centre;
      sSide[i] = side * std::max(baseHalf, 0.5f * (axis - eye).Magnitude() * tanMin);
      sFade[i] = fade;
    }
    const float opacity = sword.on ? std::clamp(tune.swordOpacity, 0.f, 1.f) : 0.f;
    if (opacity > 0.f) {
      CGX::SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
      CGraphics::SetTevOp(kTS_Stage0, CGraphics::kEnvPassthru);
      const uint32_t solid = pack(1.f) & 0xFFFFFF00u;
      const float edge[4] = {-1.f, -0.45f, 0.45f, 1.f};
      const float cover[4] = {0.f, 1.f, 1.f, 0.f};
      for (int band = 0; band < 3; ++band) {
        CGX::Begin(GX_TRIANGLESTRIP, GX_VTXFMT0, ushort(2 * sAlong.size()));
        for (size_t i = 0; i < sAlong.size(); ++i) {
          for (int e = band; e <= band + 1; ++e) {
            const uint32_t alpha = uint32_t(std::clamp(opacity * sFade[i] * cover[e], 0.f, 1.f) * 255.f + 0.5f);
            vertex(sCentre[i] + sSide[i] * edge[e], solid | alpha, 0.f, 0.5f);
          }
        }
        CGX::End();
      }
      CGX::SetBlendMode(GX_BM_BLEND, GX_BL_ONE, GX_BL_ONE, GX_LO_CLEAR);
      CGraphics::SetTevOp(kTS_Stage0, CGraphics::kEnvModulate);
    }
    CGX::Begin(GX_TRIANGLESTRIP, GX_VTXFMT0, ushort(2 * sAlong.size()));
    for (size_t i = 0; i < sAlong.size(); ++i) {
      float k = level * sFade[i];
      if (flicker > 0.f) {
        k *= 1.f - 0.6f * flicker * Hash01(uint32_t(i), frame30 + 101u);
      }
      const uint32_t colour = pack(k);
      const float u = sAlong[i] / tile - scrollPhase;
      vertex(sCentre[i] - sSide[i], colour, u, 0.f);
      vertex(sCentre[i] + sSide[i], colour, u, 1.f);
    }
    CGX::End();
  }

  struct Sprite {
    CVector3f centre;
    float half;
    float k;
  };
  Sprite sprites[12];
  int count = 0;
  if (hitSomething) {
    const CVector3f at = start + dir * length;
    const float dist = (at - eye).Magnitude();
    float half = 0.5f * std::max(look.dotSize * upm * tune.dotScale,
                                 dist * std::tan(std::max(0.f, tune.dotDeg) * (kPi / 180.f)));
    if (hitActor) {
      half *= 1.25f;
    }
    const CVector3f toEye = dist > 1.e-3f ? (eye - at) * (1.f / dist) : CVector3f::Zero();
    sprites[count++] = {at + toEye * std::min(half, 0.3f * dist), half, level};
  }
  if (tune.muzzleGlow > 0.f) {
    const float half = 0.5f * tune.muzzleGlow * look.dotSize * upm;
    const CVector3f toEye = eye - start;
    const float dist = toEye.Magnitude();
    sprites[count++] = {dist > 1.e-3f ? start + toEye * (std::min(half, 0.3f * dist) / dist) : start, half, 0.8f * level};
  }
  if (look.glint > 0.f && look.glintHz > 0.f && look.glintMps > 0.f) {
    const double period = 1.0 / double(look.glintHz);
    const double speed = double(look.glintMps) * upm;
    const long long newest = (long long)std::floor(now / period);
    const float half = std::max(3.f * baseHalf, 1.5f * tanMin * 2.f * upm);
    for (long long n = newest; n > newest - 16 && count < 12; --n) {
      const double s = speed * (now - double(n) * period);
      if (s > double(length)) {
        break;
      }
      if (Hash01(uint32_t(n), 77) < 0.3f) {
        continue;
      }
      const float twinkle = 0.6f + 0.4f * std::sin(t * 40.f + float(n));
      sprites[count++] = {start + dir * float(s), half, level * look.glint * twinkle};
    }
  }
  if (count > 0 && dotTex.ok) {
    CTexture::InvalidateTexmap(GX_TEXMAP0);
    GXLoadTexObj(&dotTex.obj, GX_TEXMAP0);
    CGX::Begin(GX_TRIANGLES, GX_VTXFMT0, ushort(count * 6));
    for (int i = 0; i < count; ++i) {
      const Sprite& q = sprites[i];
      const uint32_t colour = pack(q.k);
      const CVector3f r = camRight * q.half, up = camUp * q.half;
      const CVector3f c0 = q.centre - r + up, c1 = q.centre + r + up, c2 = q.centre + r - up, c3 = q.centre - r - up;
      vertex(c0, colour, 0.f, 0.f);
      vertex(c1, colour, 1.f, 0.f);
      vertex(c2, colour, 1.f, 1.f);
      vertex(c0, colour, 0.f, 0.f);
      vertex(c2, colour, 1.f, 1.f);
      vertex(c3, colour, 0.f, 1.f);
    }
    CGX::End();
  }

  CGraphics::SetCullMode(cullBefore);
  CGraphics::SetDepthRange(depthNear, depthFar);
  CGraphics::SetViewPointMatrix(savedView);
}

}
