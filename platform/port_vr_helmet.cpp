#include "port_vr_helmet.h"

#include "port_json.h"
#include "port_log.h"
#include "vr/vr_pad.h"
#include "vr/vr_settings.h"
#include "vr/vr_view.h"

#include "Kyoto/Graphics/CGX.hpp"
#include "Kyoto/Graphics/CGraphics.hpp"
#include "Kyoto/Graphics/CTexture.hpp"
#include "Kyoto/Math/CRelAngle.hpp"
#include "Kyoto/Math/CTransform4f.hpp"
#include "Kyoto/Math/CVector3f.hpp"
#include "MetroidPrime/CStateManager.hpp"
#include "MetroidPrime/Cameras/CCameraFilterPass.hpp"
#include "MetroidPrime/Cameras/CCameraManager.hpp"
#include "MetroidPrime/Cameras/CFirstPersonCamera.hpp"
#include "MetroidPrime/Player/CPlayer.hpp"
#include "MetroidPrime/Player/CPlayerState.hpp"
#include "MetroidPrime/Player/CSamusFaceReflection.hpp"
#include "Collision/CMaterialFilter.hpp"
#include "Kyoto/Math/CAABox.hpp"
#include "MetroidPrime/CActor.hpp"
#include "MetroidPrime/CObjectList.hpp"
#include "MetroidPrime/Enemies/CPatterned.hpp"
#include "MetroidPrime/TCastTo.hpp"
#include "MetroidPrime/Tweaks/CTweakGui.hpp"
#include "Kyoto/Text/CStringTable.hpp"
#include "MetroidPrime/CHealthInfo.hpp"
#include "MetroidPrime/Weapons/WeaponTypes.hpp"
#include <cwchar>

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_surface.h>
#include <SDL3/SDL_timer.h>
#include <aurora/gfx.h>
#include <dolphin/gx.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <typeinfo>
#include <vector>

namespace PortVrHelmet {
namespace {

struct Tune {
  bool on = true;
  int model = 1;
  bool gpu = true;
  bool breather = true;
  bool breatherTubes = true;
  float breatherScale = 1.f;
  float breatherX = 0.f, breatherY = 0.f, breatherZ = 0.f;
  float breatherTilt = 0.f;
  bool flat = false;
  float scale = 1.f;
  float x = 0.f, y = 0.f, z = 0.f;
  float fit[10][4] = {};
  bool fitSet[10][4] = {};
  bool lightsFollowMode = false;
  float base = 1.f;
  float emit = 1.f;
  float glass = 1.f;
  bool face = true;
  float faceD = 0.154f;
  float faceZ = 0.f;
  float faceX = 0.f;
  float faceScale = 1.f;
  bool faceTest = false;
  bool faceNearest = true;
  bool hud = true;
  float hudDistance = 0.f;
  float hudBright = 1.f;
  int split = 1;
  float splitOverlap = 0.f;
  bool splitHud = true;
  bool splitGlass = true;
  bool splitFace = true;
  int splitTest = 0;
  bool radarZone = true;
  bool glassFx = true;
  float staticTest = 0.f;
  float glassRest = 0.5f;
  float glassHit = 0.1f;
  float glassAmbient = 0.01f;
  float glassAmbientEvery = 0.5f;
  float glassHitGap = 0.1f;
  float glassRise = 0.1f;
  float glassFall = 1.f;
  float glassPeak = 1.f;
  bool cracks = true;
  float cracksBright = 1.f;
  float cracksRgb[3] = {0.85f, 0.92f, 1.f};
  float cracksTest = -1.f;
  bool metroidHud = true;
  float metroidRgb[3] = {1.f, 0.03f, 0.02f};
  bool threatEnemies = true;
  float threatEnemyLevel = 0.6f;
};
Tune sPending;
Tune sTune;
bool sTuneRead = false;
bool sDrewFace = false;
bool sShown = false;
bool sHudShown = false;
float sZoneHudAlpha = 0.f;
std::string sMessage;
float sMessageUntil = 0.f;
std::vector<std::string> sMessageLines;
bool sMessageWrap = true;
constexpr size_t kMessageMax = 2048;
const CTexture* sGlassSteamTex = nullptr;
float sGlassSteamAlpha = 0.f;
float sGlassStaticAlpha = 0.f;
bool sDrewSteam = false;
bool sDrewStatic = false;
bool sGlassFx = false;
float sVisorFactor = -1.f;
struct VisorCut {
  bool on = false;
  int split = 1;
  float c = 0.f;
};
VisorCut sVisorCut;

struct GlassGlow {
  double riseStart = -100.0;
  float riseFrom = 0.f;
  float peak = 0.f;
  double lastHit = -100.0, lastAmbient = -100.0;
};
GlassGlow sGlow;

double GlowClock() { return double(SDL_GetTicks()) * 0.001; }

float GlassGlowLevel(const Tune& t, double now) {
  const double since = now - sGlow.riseStart;
  const double rise = std::max(0.001f, t.glassRise), fall = std::max(0.001f, t.glassFall);
  if (since < 0.0) return t.glassRest;
  if (since < rise) return sGlow.riseFrom + (sGlow.peak - sGlow.riseFrom) * float(since / rise);
  if (since < rise + fall) return sGlow.peak + (t.glassRest - sGlow.peak) * float((since - rise) / fall);
  return t.glassRest;
}

void AddGlassGlow(const Tune& t, float add, double now) {
  const float shown = GlassGlowLevel(t, now);
  const bool rising = now - sGlow.riseStart < double(t.glassRise);
  const float cap = std::max(t.glassPeak, t.glassRest);
  sGlow.peak = std::max(shown, std::min(cap, (rising ? sGlow.peak : shown) + add));
  sGlow.riseFrom = shown;
  sGlow.riseStart = now;
}

struct Texture {
  bool ok = false;
  GXTexObj tex{};
  std::vector<uint8_t> data;
  int w = 0, h = 0, levels = 1;
};

struct Material {
  std::string name;
  std::vector<uint32_t> indices;
  Texture base;
  Texture emit;
  bool glass = false;
  bool light = false;
  bool resOk = false;
  std::vector<float> resPos, resUv;
  std::vector<uint8_t> resRaw;
  const uint8_t* resDl = nullptr;
  uint32_t resDlSize = 0;
  uint32_t resSet = 0;
  std::vector<uint16_t> resIdx;
};

struct Vertex {
  float p[3];
  float n[3];
  float uv[2];
};

bool sLoaded = false;
std::vector<Vertex> sVertices;
std::vector<Material> sMaterials;
const Material* sGlass = nullptr;
void BuildGlassGrid();
size_t sTriangles = 0;
std::string sFolder;
std::vector<float> sGlassR;

bool IsPowerOfTwo(int v) { return v > 0 && (v & (v - 1)) == 0; }

bool LoadTexture(const std::string& path, Texture& t, bool dropHaze = false) {
  SDL_Surface* loaded = SDL_LoadPNG(path.c_str());
  if (loaded == nullptr) {
    return false;
  }
  SDL_Surface* rgba = SDL_ConvertSurface(loaded, SDL_PIXELFORMAT_RGBA32);
  SDL_DestroySurface(loaded);
  if (rgba == nullptr) {
    PortLog::Write("[helm] %s: no RGBA conversion (%s)\n", path.c_str(), SDL_GetError());
    return false;
  }
  const int w = rgba->w, h = rgba->h;
  if (w < 1 || h < 1 || w > 4096 || h > 4096) {
    PortLog::Write("[helm] %s is %dx%d: not used\n", path.c_str(), w, h);
    SDL_DestroySurface(rgba);
    return false;
  }
  int levels = 1;
  if (IsPowerOfTwo(w) && IsPowerOfTwo(h)) {
    for (int d = std::min(w, h) / 8; d > 1; d >>= 1) {
      ++levels;
    }
  }
  size_t total = 0;
  for (int l = 0; l < levels; ++l) {
    total += size_t(std::max(1, w >> l)) * size_t(std::max(1, h >> l)) * 4;
  }
  t.data.assign(total, 0);
  for (int y = 0; y < h; ++y) {
    std::memcpy(t.data.data() + size_t(y) * w * 4, static_cast<const uint8_t*>(rgba->pixels) + size_t(y) * rgba->pitch,
                size_t(w) * 4);
  }
  SDL_DestroySurface(rgba);
  if (dropHaze) {
    for (size_t i = 0, n = size_t(w) * size_t(h) * 4; i < n; i += 4) {
      if (t.data[i] <= 1 && t.data[i + 1] <= 1 && t.data[i + 2] <= 1) {
        t.data[i] = t.data[i + 1] = t.data[i + 2] = 0;
      }
    }
  }
  size_t from = 0;
  size_t to = size_t(w) * h * 4;
  for (int l = 1; l < levels; ++l) {
    const int sw = std::max(1, w >> (l - 1)), dw = std::max(1, w >> l), dh = std::max(1, h >> l);
    const uint8_t* q = t.data.data() + from;
    for (int y = 0; y < dh; ++y) {
      for (int x = 0; x < dw; ++x) {
        for (int c = 0; c < 4; ++c) {
          const int sum = q[((2 * y) * sw + 2 * x) * 4 + c] + q[((2 * y) * sw + 2 * x + 1) * 4 + c] +
                          q[((2 * y + 1) * sw + 2 * x) * 4 + c] + q[((2 * y + 1) * sw + 2 * x + 1) * 4 + c];
          t.data[to + (size_t(y) * dw + x) * 4 + c] = uint8_t((sum + 2) / 4);
        }
      }
    }
    from = to;
    to += size_t(dw) * dh * 4;
  }
  GXInitTexObj(&t.tex, t.data.data(), u16(w), u16(h), static_cast<GXTexFmt>(GX_TF_RGBA8_PC), GX_CLAMP, GX_CLAMP,
               levels > 1 ? GX_TRUE : GX_FALSE);
  GXInitTexObjLOD(&t.tex, levels > 1 ? GX_LIN_MIP_LIN : GX_LINEAR, GX_LINEAR, 0.f, float(levels - 1), 0.f, GX_FALSE,
                  GX_FALSE, GX_ANISO_1);
  t.w = w;
  t.h = h;
  t.levels = levels;
  t.ok = true;
  return true;
}

template <class T> bool ReadValue(std::ifstream& in, T& out) {
  in.read(reinterpret_cast<char*>(&out), sizeof(out));
  return bool(in);
}

constexpr size_t kMaxPerBegin = 65534 - 65534 % 3;
const GXVtxDescList kDirectVtx[] = {
    {GX_VA_POS, GX_DIRECT},
    {GX_VA_CLR0, GX_DIRECT},
    {GX_VA_TEX0, GX_DIRECT},
    {GX_VA_NULL, GX_NONE},
};
const GXVtxDescList kIndexedVtx[] = {
    {GX_VA_POS, GX_INDEX16},
    {GX_VA_TEX0, GX_INDEX16},
    {GX_VA_NULL, GX_NONE},
};

const uint8_t* RecordTriangles(const std::vector<uint16_t>& local, std::vector<uint8_t>& raw, uint32_t& outSize,
                               const char* name) {
  const size_t n = local.size();
  const size_t blocks = (n + kMaxPerBegin - 1) / kMaxPerBegin;
  const size_t cap = ((n * 4 + blocks * 4 + 64) + 31) & ~size_t(31);
  raw.assign(cap + 32, 0);
  uint8_t* dl = raw.data() + ((32 - (reinterpret_cast<uintptr_t>(raw.data()) & 31)) & 31);
  CGX::SetVtxDescv(kIndexedVtx);
  GXBeginDisplayList(dl, uint32_t(cap));
  for (size_t at = 0; at < n;) {
    const size_t count = std::min(n - at, kMaxPerBegin);
    GXBegin(GX_TRIANGLES, GX_VTXFMT0, u16(count));
    for (size_t i = at; i < at + count; ++i) {
      GXPosition1x16(local[i]);
      GXTexCoord1x16(local[i]);
    }
    GXEnd();
    at += count;
  }
  const uint32_t size = GXEndDisplayList();
  CGX::SetVtxDescv(kDirectVtx);
  size_t first = 0;
  while (first < size && dl[first] == 0) ++first;
  if (size == 0 || size > cap || first >= size || (dl[first] & 0xF8) != GX_TRIANGLES) {
    PortLog::Write("[helm] %s: display list not usable (%u bytes, first command %02X), drawn vertex by vertex\n",
                   name, size, first < size ? dl[first] : 0);
    return nullptr;
  }
  outSize = size;
  return dl;
}

void BuildResident(Material& mat, const std::vector<Vertex>& verts, uint32_t set) {
  std::vector<uint32_t> remap(verts.size(), UINT32_MAX);
  std::vector<uint16_t> local;
  local.reserve(mat.indices.size());
  for (uint32_t i : mat.indices) {
    uint32_t& r = remap[i];
    if (r == UINT32_MAX) {
      if (mat.resPos.size() / 3 >= 65535) {
        PortLog::Write("[helm] %s: over 65,535 vertices, drawn vertex by vertex\n", mat.name.c_str());
        mat.resPos.clear();
        mat.resUv.clear();
        return;
      }
      r = uint32_t(mat.resPos.size() / 3);
      const Vertex& v = verts[i];
      mat.resPos.insert(mat.resPos.end(), {v.p[0], v.p[1], v.p[2]});
      mat.resUv.insert(mat.resUv.end(), {v.uv[0], 1.f - v.uv[1]});
    }
    local.push_back(uint16_t(r));
  }
  const size_t n = local.size();
  if (n == 0) return;
  uint32_t size = 0;
  const uint8_t* dl = RecordTriangles(local, mat.resRaw, size, mat.name.c_str());
  if (dl == nullptr) return;
  mat.resDl = dl;
  mat.resDlSize = size;
  mat.resSet = set;
  GXPortRetainResident(mat.resPos.data(), uint32_t(mat.resPos.size() * sizeof(float)));
  GXPortRetainResident(mat.resUv.data(), uint32_t(mat.resUv.size() * sizeof(float)));
  GXPortRetainResident(dl, size);
  if (mat.glass) mat.resIdx.swap(local);
  mat.resOk = true;
}

bool LoadFrom(const std::string& folder, int model);

bool Load(int model) {
  const char* base = SDL_GetBasePath();
  sFolder = std::string(base != nullptr ? base : "") + "helmet/";
  return LoadFrom(model <= 1 ? sFolder : sFolder + "v" + std::to_string(model) + "/", model);
}

bool LoadFrom(const std::string& folder, int model) {
  std::ifstream in(folder + "helmet.bin", std::ios::binary);
  if (!in) {
    PortLog::Write("[helm] %shelmet.bin not found: no helmet\n", folder.c_str());
    return false;
  }
  char magic[4] = {};
  uint32_t vertexCount = 0, materialCount = 0;
  in.read(magic, 4);
  if (!in || std::memcmp(magic, "HLM1", 4) != 0 || !ReadValue(in, vertexCount) || !ReadValue(in, materialCount) ||
      vertexCount == 0 || vertexCount > 1000000 || materialCount == 0 || materialCount > 64) {
    PortLog::Write("[helm] helmet.bin: not an HLM1 file\n");
    return false;
  }
  sVertices.resize(vertexCount);
  in.read(reinterpret_cast<char*>(sVertices.data()), std::streamsize(sizeof(Vertex) * vertexCount));
  if (!in) {
    PortLog::Write("[helm] helmet.bin: short vertex data\n");
    return false;
  }
  sMaterials.clear();
  sMaterials.reserve(materialCount);
  sTriangles = 0;
  for (uint32_t m = 0; m < materialCount; ++m) {
    uint32_t nameLength = 0, indexCount = 0;
    if (!ReadValue(in, nameLength) || nameLength == 0 || nameLength > 256) {
      PortLog::Write("[helm] helmet.bin: bad material %u name\n", m);
      return false;
    }
    Material& mat = sMaterials.emplace_back();
    mat.name.resize(nameLength);
    in.read(mat.name.data(), nameLength);
    if (!in || !ReadValue(in, indexCount) || indexCount % 3 != 0 || indexCount > 3000000) {
      PortLog::Write("[helm] helmet.bin: bad material %u\n", m);
      return false;
    }
    mat.indices.resize(indexCount);
    in.read(reinterpret_cast<char*>(mat.indices.data()), std::streamsize(sizeof(uint32_t) * indexCount));
    if (!in) {
      PortLog::Write("[helm] helmet.bin: short indices in %s\n", mat.name.c_str());
      return false;
    }
    for (uint32_t i : mat.indices) {
      if (i >= vertexCount) {
        PortLog::Write("[helm] helmet.bin: %s indexes vertex %u of %u\n", mat.name.c_str(), i, vertexCount);
        return false;
      }
    }
    mat.glass = mat.name == "glass";
    mat.light = mat.name == "cyan" || mat.name == "lens";
    sTriangles += indexCount / 3;
  }
  sGlass = nullptr;
  for (const Material& mat : sMaterials) {
    if (mat.glass) sGlass = &mat;
  }
  BuildGlassGrid();
  int textures = 0;
  for (Material& mat : sMaterials) {
    if (!mat.glass && LoadTexture(folder + "helmet_" + mat.name + "_base.png", mat.base)) {
      ++textures;
    }
    if (LoadTexture(folder + "helmet_" + mat.name + "_emit.png", mat.emit)) {
      ++textures;
    }
    if (!mat.base.ok && !mat.emit.ok) {
      PortLog::Write("[helm] %s has no texture: not drawn\n", mat.name.c_str());
    }
  }
  static uint32_t sSets = 0;
  const uint32_t set = 0xF0000000u + ++sSets;
  int resident = 0;
  for (Material& mat : sMaterials) {
    if (mat.base.ok || mat.emit.ok) {
      BuildResident(mat, sVertices, set);
      resident += mat.resOk ? 1 : 0;
    }
  }
  PortLog::Write("[helm] %s: %d materials kept on the GPU (set %08X)\n", folder.c_str(), resident, set);
  PortLog::Write("[helm] loaded model %d from %s: %u vertices, %zu triangles, %u materials, %d textures\n", model,
                 folder.c_str(), vertexCount, sTriangles, materialCount, textures);
  return true;
}

struct ModelSlot {
  bool ok = false;
  std::vector<Vertex> vertices;
  std::vector<Material> materials;
  std::vector<float> glassR;
  size_t triangles = 0;
};
std::array<ModelSlot, 10> sModels;
int sModel = 0;
int sWanted = 0;

void Swap(ModelSlot& slot) {
  slot.vertices.swap(sVertices);
  slot.materials.swap(sMaterials);
  slot.glassR.swap(sGlassR);
  std::swap(slot.triangles, sTriangles);
  sGlass = nullptr;
  for (const Material& mat : sMaterials) {
    if (mat.glass) sGlass = &mat;
  }
}

bool SwitchModel(int model) {
  if (sModel > 0 && sLoaded) {
    Swap(sModels[size_t(sModel)]);
    sModels[size_t(sModel)].ok = true;
  }
  sModel = 0;
  for (int pick : {model, 1}) {
    sVertices.clear();
    sMaterials.clear();
    sGlassR.clear();
    ModelSlot& slot = sModels[size_t(pick)];
    if (slot.ok) {
      Swap(slot);
      slot.ok = false;
    } else if (!Load(pick)) {
      if (pick != 1) PortLog::Write("[helm] model %d not loaded: back to model 1\n", pick);
      continue;
    }
    sModel = pick;
    PortLog::Write("[helm] model %d drawn (%zu triangles)\n", pick, sTriangles);
    return true;
  }
  return false;
}

std::array<ModelSlot, 2> sBreather;
std::array<bool, 2> sBreatherTried = {false, false};

const ModelSlot* BreatherMesh(bool tubes) {
  const size_t i = tubes ? 1 : 0;
  if (!sBreatherTried[i]) {
    sBreatherTried[i] = true;
    ModelSlot parked;
    Swap(parked);
    const bool ok = LoadFrom(sFolder + (tubes ? "breather_tubes/" : "breather_notubes/"), 0);
    Swap(sBreather[i]);
    sBreather[i].ok = ok;
    sVertices.clear();
    sMaterials.clear();
    sGlassR.clear();
    Swap(parked);
  }
  return sBreather[i].ok ? &sBreather[i] : nullptr;
}

uint32_t Pack(float r, float g, float b, float a) {
  const auto c = [](float v) { return uint32_t(std::clamp(v, 0.f, 1.f) * 255.f + 0.5f); };
  return (c(r) << 24) | (c(g) << 16) | (c(b) << 8) | c(a);
}

struct Trim {
  bool tried = false;
  bool ok = false;
  std::vector<uint8_t> raw;
  const uint8_t* dl = nullptr;
  uint32_t dlSize = 0;
};

void DrawMaterial(const Material& mat, const Texture& tex, uint32_t colour,
                  const std::vector<Vertex>& verts = sVertices, const Trim* trim = nullptr) {
  if (trim != nullptr && trim->dlSize == 0 && mat.resOk && sTune.gpu) {
    return;
  }
  CTexture::InvalidateTexmap(GX_TEXMAP0);
  GXLoadTexObj(const_cast<GXTexObj*>(&tex.tex), GX_TEXMAP0);
  if (mat.resOk && sTune.gpu) {
    CGX::SetVtxDescv(kIndexedVtx);
    CGX::SetChanCtrl(CGX::Channel0, false, GX_SRC_REG, GX_SRC_REG, GX_LIGHT_NULL, GX_DF_NONE, GX_AF_NONE);
    CGX::SetChanMatColor(CGX::Channel0, GXColor{u8(colour >> 24), u8(colour >> 16), u8(colour >> 8), u8(colour)});
    GXSetArray(GX_VA_POS, mat.resPos.data(), uint32_t(mat.resPos.size() * sizeof(float)), 12, true);
    GXSetArray(GX_VA_TEX0, mat.resUv.data(), uint32_t(mat.resUv.size() * sizeof(float)), 8, true);
    if (trim != nullptr) {
      CGX::CallCachedDisplayList(mat.resSet, trim->dl, trim->dlSize);
    } else {
      CGX::CallCachedDisplayList(mat.resSet, mat.resDl, mat.resDlSize);
    }
    CGX::SetVtxDescv(kDirectVtx);
    CGX::SetChanCtrl(CGX::Channel0, false, GX_SRC_VTX, GX_SRC_VTX, GX_LIGHT_NULL, GX_DF_NONE, GX_AF_NONE);
    return;
  }
  const size_t n = mat.indices.size();
  for (size_t at = 0; at < n;) {
    const size_t count = std::min(n - at, kMaxPerBegin);
    CGX::Begin(GX_TRIANGLES, GX_VTXFMT0, ushort(count));
    for (size_t i = at; i < at + count; ++i) {
      const Vertex& v = verts[mat.indices[i]];
      GXPosition3f32(v.p[0], v.p[1], v.p[2]);
      GXColor1u32(colour);
      GXTexCoord2f32(v.uv[0], 1.f - v.uv[1]);
    }
    CGX::End();
    at += count;
  }
}

int sFlatHalf = 0;

struct Cut {
  bool on = false;
  int split = 1;
  float c = 0.f;
};
Cut sCut;

template <class F>
void DrawCut(bool want, F&& draw) {
  if (!want || !sCut.on) {
    draw();
    return;
  }
  const uint32_t leftEye = sCut.split > 0 ? 1u : 2u;
  const f32 left[4] = {-1.f, 0.f, 0.f, sCut.c};
  const f32 right[4] = {1.f, 0.f, 0.f, sCut.c};
  if (sFlatHalf != 0) {
    GXSetClipPlane(GX_TRUE, sFlatHalf == 1 ? left : right);
    draw();
    GXSetClipPlane(GX_FALSE, left);
    return;
  }
  AuroraSetStereoEyeMask(leftEye);
  GXSetClipPlane(GX_TRUE, left);
  draw();
  AuroraSetStereoEyeMask(3u ^ leftEye);
  GXSetClipPlane(GX_TRUE, right);
  draw();
  GXSetClipPlane(GX_FALSE, left);
  AuroraSetStereoEyeMask(3u);
}

constexpr float kBoxTheta0 = -60.f, kBoxTheta1 = 60.f, kBoxPhi0 = -45.f, kBoxPhi1 = 30.f;

struct Glyph {
  float u0 = 0.f, v0 = 0.f, u1 = 0.f, v1 = 0.f;
  float advance = 0.f;
  float origin = 0.f;
};
struct Slot {
  float cx = 0.f, cy = 0.f, w = 0.f, h = 0.f;
  std::string type;
  float cap = 0.f;
  int segments = 0;
  float within = 0.f;
  int align = 0;
  float alignAt = 0.f;
  bool fillUp = false;
  int columns = 0, rowsPerColumn = 0;
  float pipSize = 0.f;
  float tilt = 0.f;
  bool pipRows = false;
  bool pipsFromTop = true, pipsFromRight = true;
  float TextX() const { return align != 0 ? alignAt : cx; }
};

float NoteNumberAfter(const std::string& note, const char* key) {
  const size_t at = note.find(key);
  if (at == std::string::npos) return 0.f;
  return float(std::atof(note.c_str() + at + std::strlen(key)));
}
int NoteCountBefore(const std::string& note, const char* word) {
  const size_t at = note.find(word);
  if (at == std::string::npos) return 0;
  size_t start = at;
  while (start > 0 && std::isdigit(static_cast<unsigned char>(note[start - 1]))) --start;
  return start < at ? std::atoi(note.substr(start, at - start).c_str()) : 0;
}
int NoteSegments(const std::string& note) { return NoteCountBefore(note, " segments"); }
struct Hud {
  bool tried = false;
  bool ok = false;
  Texture base, atlas, white;
  Texture radar;
  Texture cracks;
  std::vector<std::pair<std::string, Glyph>> glyphs;
  std::vector<std::pair<std::string, Slot>> slots;
  float cellPx = 128.f, capPx = 68.1f, baselinePx = 97.3f;
  std::array<int16_t, 256> charGlyph{};
  const Slot* energyNumber = nullptr;
  const Slot* energyBar = nullptr;
  const Slot* bossBar = nullptr;
  const Slot* bossName = nullptr;
  const Slot* counter = nullptr;
  const Slot* energyTanks = nullptr;
  const Slot* threat = nullptr;
  const Slot* radarSlot = nullptr;
  const Slot* message = nullptr;
  const Slot* missiles = nullptr;
  int cracksMinAlpha = 0;
};
Hud sHud;

std::string sHudFolder;
int sHudSource = -1;
std::array<Hud, 10> sHudParked;

int HudSourceFor(int model) {
  static std::array<int, 10> known = {};
  if (model < 2 || model > 9) return 0;
  if (known[size_t(model)] == 0) {
    const std::string layout = sFolder + "v" + std::to_string(model) + "/hud_layout.json";
    known[size_t(model)] = std::ifstream(layout, std::ios::binary).good() ? 1 : 2;
  }
  return known[size_t(model)] == 1 ? model : 0;
}

void UseHud(int source) {
  if (source == sHudSource) return;
  if (sHudSource >= 0) std::swap(sHud, sHudParked[size_t(sHudSource)]);
  std::swap(sHud, sHudParked[size_t(source)]);
  sHudSource = source;
  sMessageWrap = true;
  sHudFolder = source == 0 ? sFolder : sFolder + "v" + std::to_string(source) + "/";
  if (sHud.tried) PortLog::Write("[helm] HUD from %s\n", sHudFolder.c_str());
}

const Glyph* FindGlyph(const std::string& name) {
  for (const auto& [key, g] : sHud.glyphs) {
    if (key == name) return &g;
  }
  return nullptr;
}
const Glyph* FindGlyph(char ch) {
  const int16_t i = sHud.charGlyph[static_cast<unsigned char>(ch)];
  return i > 0 ? &sHud.glyphs[size_t(i) - 1].second : nullptr;
}
const Slot* FindSlot(const char* name) {
  for (const auto& [key, s] : sHud.slots) {
    if (key == name) return &s;
  }
  return nullptr;
}

bool ReadJson(const std::string& path, PortJson::Value& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    PortLog::Write("[helm] %s not found\n", path.c_str());
    return false;
  }
  const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  size_t at = 0;
  const char* why = nullptr;
  if (!PortJson::Parse(text, out, at, &why)) {
    PortLog::Write("[helm] %s: JSON error at %zu (%s)\n", path.c_str(), at, why ? why : "?");
    return false;
  }
  return true;
}

double Num(const PortJson::Value* v, size_t i, double fallback = 0.0) {
  return v != nullptr && v->IsArray() && i < v->AsArray().size() ? v->AsArray()[i].AsNumber(fallback) : fallback;
}

bool LoadHud() {
  Hud& h = sHud;
  const std::string& dir = sHudFolder.empty() ? sFolder : sHudFolder;
  const std::string atlasDir = std::ifstream(dir + "hud_atlas.json", std::ios::binary).good() ? dir : sFolder;
  PortLog::Write("[helm] HUD from %s (font atlas from %s)\n", dir.c_str(), atlasDir.c_str());
  if (!LoadTexture(dir + "hud_base.png", h.base, true) || !LoadTexture(atlasDir + "hud_atlas.png", h.atlas)) {
    PortLog::Write("[helm] hud_base.png / hud_atlas.png not loaded: no helmet HUD\n");
    return false;
  }
  if (std::ifstream(dir + "hud_radar.png", std::ios::binary).good()) {
    LoadTexture(dir + "hud_radar.png", h.radar, true);
  }
  PortLog::Write("[helm] radar art: %s\n", h.radar.ok ? "hud_radar.png (fades with the visor zone)" : "in hud_base.png");
  {
    const std::string own = dir + "visor_cracks.png", shared = sFolder + "visor_cracks.png";
    const std::string& path = std::ifstream(own, std::ios::binary).good() ? own : shared;
    if (std::ifstream(path, std::ios::binary).good() && LoadTexture(path, h.cracks)) {
      PortLog::Write("[helm] visor cracks: %s\n", path.c_str());
      int lowest = 255;
      const size_t texels = size_t(h.cracks.w) * size_t(h.cracks.h);
      for (size_t i = 0; i < texels; ++i) {
        lowest = std::min(lowest, int(h.cracks.data[i * 4 + 3]));
      }
      h.cracksMinAlpha = lowest;
    } else {
      PortLog::Write("[helm] visor cracks: no visor_cracks.png in %s or %s\n", dir.c_str(), sFolder.c_str());
    }
  }
  h.white.data.assign(8 * 8 * 4, 255);
  GXInitTexObj(&h.white.tex, h.white.data.data(), 8, 8, static_cast<GXTexFmt>(GX_TF_RGBA8_PC), GX_CLAMP, GX_CLAMP,
               GX_FALSE);
  GXInitTexObjLOD(&h.white.tex, GX_LINEAR, GX_LINEAR, 0.f, 0.f, 0.f, GX_FALSE, GX_FALSE, GX_ANISO_1);
  h.white.ok = true;
  PortJson::Value layout, atlas;
  if (!ReadJson(dir + "hud_layout.json", layout) || !ReadJson(atlasDir + "hud_atlas.json", atlas)) {
    return false;
  }
  if (const PortJson::Value* elements = layout.Find("elements"); elements != nullptr && elements->IsArray()) {
    for (const PortJson::Value& e : elements->AsArray()) {
      Slot s;
      const PortJson::Value* c = e.Find("centre_deg");
      const PortJson::Value* z = e.Find("size_deg");
      s.cx = float(Num(c, 0)), s.cy = float(Num(c, 1)), s.w = float(Num(z, 0)), s.h = float(Num(z, 1));
      s.type = e.StringOr("type");
      const std::string note = e.StringOr("note");
      s.cap = NoteNumberAfter(note, "height ");
      s.segments = NoteSegments(note);
      s.within = NoteNumberAfter(note, "within ");
      s.fillUp = note.find("fills bottom to top") != std::string::npos;
      s.columns = NoteCountBefore(note, " columns of ");
      s.rowsPerColumn = s.columns > 0 ? int(NoteNumberAfter(note, " columns of ")) : 0;
      if (const int rows = NoteCountBefore(note, " rows of "); s.columns == 0 && rows > 0) {
        s.pipRows = true;
        s.rowsPerColumn = rows;
        s.columns = int(NoteNumberAfter(note, " rows of "));
      }
      s.pipsFromTop = note.find("bottom to top") != std::string::npos   ? false
                      : note.find("top to bottom") != std::string::npos ? true
                                                                        : !s.pipRows;
      s.pipsFromRight = note.find("left to right") == std::string::npos;
      s.pipSize = NoteNumberAfter(note, ", pip ");
      s.tilt = NoteNumberAfter(note, "tilted ");
      if (note.find("left-aligned at theta ") != std::string::npos) {
        s.align = -1, s.alignAt = NoteNumberAfter(note, "left-aligned at theta ");
      } else if (note.find("right-aligned at theta ") != std::string::npos) {
        s.align = 1, s.alignAt = NoteNumberAfter(note, "right-aligned at theta ");
      }
      h.slots.emplace_back(e.StringOr("name"), s);
    }
  }
  if (const PortJson::Value* v = atlas.Find("cell_px")) h.cellPx = float(v->AsNumber(128.0));
  if (const PortJson::Value* v = atlas.Find("cap_height_px")) h.capPx = float(v->AsNumber(68.1));
  if (const PortJson::Value* v = atlas.Find("baseline_from_cell_top_px")) h.baselinePx = float(v->AsNumber(97.3));
  if (const PortJson::Value* entries = atlas.Find("entries"); entries != nullptr && entries->IsObject()) {
    for (const auto& [name, e] : entries->AsObject()) {
      Glyph g;
      const PortJson::Value* uv = e.Find("uv");
      g.u0 = float(Num(uv, 0)), g.v0 = float(Num(uv, 1)), g.u1 = float(Num(uv, 2)), g.v1 = float(Num(uv, 3));
      const PortJson::Value* adv = e.Find("advance_px");
      const PortJson::Value* ink = e.Find("ink_left_px");
      const PortJson::Value* bearing = e.Find("left_bearing_px");
      g.advance = adv ? float(adv->AsNumber()) : h.cellPx;
      g.origin = ink && bearing ? float(ink->AsNumber() - bearing->AsNumber()) : 0.f;
      h.glyphs.emplace_back(name, g);
    }
  }
  PortLog::Write("[helm] HUD: %zu slots, %zu atlas entries (cap %.1f px, baseline %.1f px)\n", h.slots.size(),
                 h.glyphs.size(), h.capPx, h.baselinePx);
  h.charGlyph.fill(0);
  for (size_t i = 0; i < h.glyphs.size() && i < 32767; ++i) {
    const std::string& key = h.glyphs[i].first;
    if (key.size() == 1 && h.charGlyph[static_cast<unsigned char>(key[0])] == 0) {
      h.charGlyph[static_cast<unsigned char>(key[0])] = int16_t(i + 1);
    }
  }
  h.energyNumber = FindSlot("energy_number");
  h.energyBar = FindSlot("energy_bar");
  h.bossBar = FindSlot("boss_bar");
  h.bossName = FindSlot("boss_name");
  h.counter = FindSlot("counter");
  h.energyTanks = FindSlot("energy_tanks");
  h.threat = FindSlot("threat");
  h.radarSlot = FindSlot("radar");
  h.message = FindSlot("message");
  h.missiles = FindSlot("missiles");
  sMessageWrap = true;
  return !h.slots.empty() && !h.glyphs.empty();
}

constexpr int kGridW = 121, kGridH = 76;

void BuildGlassGrid() {
  sGlassR.assign(size_t(kGridW) * kGridH, 0.f);
  if (sGlass == nullptr) return;
  std::vector<float> sum(sGlassR.size(), 0.f);
  std::vector<int> count(sGlassR.size(), 0);
  for (uint32_t i : sGlass->indices) {
    const Vertex& v = sVertices[i];
    const int cx = std::clamp(int(std::lround(v.uv[0] * (kGridW - 1))), 0, kGridW - 1);
    const int cy = std::clamp(int(std::lround(v.uv[1] * (kGridH - 1))), 0, kGridH - 1);
    sum[size_t(cy) * kGridW + cx] += std::sqrt(v.p[0] * v.p[0] + v.p[1] * v.p[1] + v.p[2] * v.p[2]);
    ++count[size_t(cy) * kGridW + cx];
  }
  for (size_t c = 0; c < sGlassR.size(); ++c) {
    if (count[c] > 0) sGlassR[c] = sum[c] / float(count[c]);
  }
  for (int pass = 0; pass < kGridW + kGridH; ++pass) {
    std::vector<float> next = sGlassR;
    bool filled = true;
    for (int y = 0; y < kGridH; ++y) {
      for (int x = 0; x < kGridW; ++x) {
        if (sGlassR[size_t(y) * kGridW + x] > 0.f) continue;
        filled = false;
        float s = 0.f;
        int n = 0;
        const int nx[4] = {x - 1, x + 1, x, x}, ny[4] = {y, y, y - 1, y + 1};
        for (int k = 0; k < 4; ++k) {
          if (nx[k] < 0 || nx[k] >= kGridW || ny[k] < 0 || ny[k] >= kGridH) continue;
          const float r = sGlassR[size_t(ny[k]) * kGridW + nx[k]];
          if (r > 0.f) s += r, ++n;
        }
        if (n > 0) next[size_t(y) * kGridW + x] = s / float(n);
      }
    }
    sGlassR.swap(next);
    if (filled) break;
  }
}

float GlassRadius(float thetaDeg, float phiDeg) {
  if (sGlassR.empty()) return 0.08f;
  const float fx = std::clamp(thetaDeg - kBoxTheta0, 0.f, float(kGridW - 1));
  const float fy = std::clamp(phiDeg - kBoxPhi0, 0.f, float(kGridH - 1));
  const int x0 = std::min(int(fx), kGridW - 2), y0 = std::min(int(fy), kGridH - 2);
  const float ax = fx - float(x0), ay = fy - float(y0);
  const auto at = [](int x, int y) { return sGlassR[size_t(y) * kGridW + x]; };
  const float r = (at(x0, y0) * (1.f - ax) + at(x0 + 1, y0) * ax) * (1.f - ay) +
                  (at(x0, y0 + 1) * (1.f - ax) + at(x0 + 1, y0 + 1) * ax) * ay;
  return r > 0.f ? r : 0.08f;
}

struct HudVertex {
  float p[3];
  uint32_t colour;
  float uv[2];
};
struct HudBatch {
  float sphere = 0.f;
  std::vector<HudVertex> v;
  CVector3f At(float thetaDeg, float phiDeg) const {
    const float th = thetaDeg * (3.14159265f / 180.f), ph = phiDeg * (3.14159265f / 180.f);
    const float r = sphere > 0.f ? sphere : GlassRadius(thetaDeg, phiDeg) * 0.99f;
    return CVector3f(std::cos(ph) * std::sin(th), std::cos(ph) * std::cos(th), std::sin(ph)) * r;
  }
  void Quad(float t0, float p0, float t1, float p1, float u0, float v0, float u1, float v1, uint32_t colour) {
    const CVector3f c[4] = {At(t0, p0), At(t1, p0), At(t1, p1), At(t0, p1)};
    const float uu[4] = {u0, u1, u1, u0}, vv[4] = {v0, v0, v1, v1};
    static const int kTri[6] = {0, 1, 2, 0, 2, 3};
    for (int i : kTri) {
      v.push_back({{c[i].GetX(), c[i].GetY(), c[i].GetZ()}, colour, {uu[i], 1.f - vv[i]}});
    }
  }
  void Solid(float t0, float p0, float t1, float p1, uint32_t colour) { Quad(t0, p0, t1, p1, 0.f, 0.f, 1.f, 1.f, colour); }
  void Solid4(const float (&c)[4][2], uint32_t colour) {
    static const int kTri[6] = {0, 1, 2, 0, 2, 3};
    for (int i : kTri) {
      const CVector3f p = At(c[i][0], c[i][1]);
      v.push_back({{p.GetX(), p.GetY(), p.GetZ()}, colour, {0.5f, 0.5f}});
    }
  }
};

void DrawBatch(const HudBatch& b, const Texture& tex) {
  if (b.v.empty() || !tex.ok) return;
  CTexture::InvalidateTexmap(GX_TEXMAP0);
  GXLoadTexObj(const_cast<GXTexObj*>(&tex.tex), GX_TEXMAP0);
  DrawCut(sTune.splitHud, [&] {
    for (size_t at = 0; at < b.v.size();) {
      const size_t count = std::min(b.v.size() - at, kMaxPerBegin);
      CGX::Begin(GX_TRIANGLES, GX_VTXFMT0, ushort(count));
      for (size_t i = at; i < at + count; ++i) {
        const HudVertex& q = b.v[i];
        GXPosition3f32(q.p[0], q.p[1], q.p[2]);
        GXColor1u32(q.colour);
        GXTexCoord2f32(q.uv[0], q.uv[1]);
      }
      CGX::End();
      at += count;
    }
  });
}

template <class F>
void GlassGrid(std::vector<HudVertex>& out, uint32_t colour, F&& uv) {
  constexpr int kCols = 40, kRows = 25;
  const auto at = [](float th, float ph) {
    const float a = th * (3.14159265f / 180.f), b = ph * (3.14159265f / 180.f);
    return CVector3f(std::cos(b) * std::sin(a), std::cos(b) * std::cos(a), std::sin(b)) * (GlassRadius(th, ph) * 0.995f);
  };
  static const int kTri[6] = {0, 1, 2, 0, 2, 3};
  out.clear();
  out.reserve(size_t(kCols) * kRows * 6);
  for (int j = 0; j < kRows; ++j) {
    const float p0 = kBoxPhi0 + (kBoxPhi1 - kBoxPhi0) * float(j) / kRows;
    const float p1 = kBoxPhi0 + (kBoxPhi1 - kBoxPhi0) * float(j + 1) / kRows;
    for (int i = 0; i < kCols; ++i) {
      const float t0 = kBoxTheta0 + (kBoxTheta1 - kBoxTheta0) * float(i) / kCols;
      const float t1 = kBoxTheta0 + (kBoxTheta1 - kBoxTheta0) * float(i + 1) / kCols;
      const float c[4][2] = {{t0, p0}, {t1, p0}, {t1, p1}, {t0, p1}};
      for (int k : kTri) {
        const CVector3f p = at(c[k][0], c[k][1]);
        float u = 0.f, v = 0.f;
        uv(c[k][0], c[k][1], u, v);
        out.push_back({{p.GetX(), p.GetY(), p.GetZ()}, colour, {u, v}});
      }
    }
  }
}

void DrawGlassGrid(const std::vector<HudVertex>& v, uint32_t colour) {
  if (v.empty()) return;
  DrawCut(sTune.splitGlass, [&] {
    CGX::Begin(GX_TRIANGLES, GX_VTXFMT0, ushort(v.size()));
    for (const HudVertex& q : v) {
      GXPosition3f32(q.p[0], q.p[1], q.p[2]);
      GXColor1u32(colour);
      GXTexCoord2f32(q.uv[0], q.uv[1]);
    }
    CGX::End();
  });
}

bool DrawGlassEffects() {
  bool drew = false;
  static std::vector<HudVertex> steamGrid, staticGrid;
  static int gridModel = -1;
  static const float* gridKey = nullptr;
  const bool steam = sGlassSteamTex != nullptr && sGlassSteamAlpha > 0.001f;
  const bool noise = sGlassStaticAlpha > 0.001f;
  if ((steam || noise) && (gridModel != sModel || gridKey != sGlassR.data())) {
    GlassGrid(steamGrid, 0u, [](float th, float ph, float& u, float& v) {
      u = std::min(1.f, std::fabs(th) / kBoxTheta1);
      v = std::min(1.f, ph < 0.f ? ph / kBoxPhi0 : ph / kBoxPhi1);
    });
    GlassGrid(staticGrid, 0u, [](float th, float ph, float& u, float& v) {
      u = (th - kBoxTheta0) / (kBoxTheta1 - kBoxTheta0);
      v = (kBoxPhi1 - ph) / (kBoxPhi1 - kBoxPhi0);
    });
    gridModel = sModel;
    gridKey = sGlassR.data();
  }
  CGX::SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
  CGX::SetZMode(true, GX_LEQUAL, false);
  if (steam) {
    CTexture::InvalidateTexmap(GX_TEXMAP0);
    sGlassSteamTex->Load(GX_TEXMAP0, CTexture::kCM_Clamp);
    DrawGlassGrid(steamGrid, Pack(1.f, 1.f, 1.f, std::min(sGlassSteamAlpha, 1.f)));
    sDrewSteam = true;
    drew = true;
  }
  if (noise) {
    CTexture::InvalidateTexmap(GX_TEXMAP0);
    CCameraFilterPass::PortLoadRandomStatic();
    CGraphics::SetTevOp(kTS_Stage0, CGraphics::kEnvModulateColor);
    DrawGlassGrid(staticGrid, Pack(1.f, 1.f, 1.f, std::min(sGlassStaticAlpha, 1.f)));
    CGraphics::SetTevOp(kTS_Stage0, CGraphics::kEnvModulate);
    sDrewStatic = true;
    drew = true;
  }
  CTexture::InvalidateTexmap(GX_TEXMAP0);
  CGX::SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR);
  CGX::SetZMode(true, GX_LEQUAL, true);
  return drew;
}

void HudText(HudBatch& b, const std::string& text, float cx, float cy, float cap, uint32_t colour, int align = 0) {
  const Hud& h = sHud;
  const float s = cap / h.capPx;
  float width = 0.f;
  for (char ch : text) {
    if (const Glyph* g = FindGlyph(ch)) width += g->advance * s;
  }
  float pen = align < 0 ? cx : align > 0 ? cx - width : cx - width * 0.5f;
  const float top = cy + (h.baselinePx - h.capPx * 0.5f) * s;
  for (char ch : text) {
    const Glyph* g = FindGlyph(ch);
    if (g == nullptr) continue;
    const float left = pen - g->origin * s;
    b.Quad(left, top - h.cellPx * s, left + h.cellPx * s, top, g->u0, g->v0, g->u1, g->v1, colour);
    pen += g->advance * s;
  }
}

void HudIcon(HudBatch& b, const char* name, float cx, float cy, float size, uint32_t colour) {
  if (const Glyph* g = FindGlyph(name)) {
    b.Quad(cx - size * 0.5f, cy - size * 0.5f, cx + size * 0.5f, cy + size * 0.5f, g->u0, g->v0, g->u1, g->v1, colour);
  }
}

constexpr int kTrimBlackMax = 0;
Trim sTrims[10][10][3];
const Trim* sTrim[3] = {nullptr, nullptr, nullptr};

void BuildTrim(Trim& out, const Material& glass, const Texture& tex, const char* what) {
  const size_t all = glass.resIdx.size();
  if (!tex.ok || tex.w < 1 || tex.h < 1 || all < 3 || tex.data.size() < size_t(tex.w) * size_t(tex.h) * 4) return;
  const int cell = tex.levels > 1 ? 64 : 16;
  const int cw = (tex.w + cell - 1) / cell, ch = (tex.h + cell - 1) / cell;
  std::vector<uint8_t> marked(size_t(cw) * size_t(ch), 0);
  for (int y = 0; y < tex.h; ++y) {
    const uint8_t* row = tex.data.data() + size_t(y) * size_t(tex.w) * 4;
    uint8_t* line = marked.data() + size_t(y / cell) * size_t(cw);
    for (int x = 0; x < tex.w; ++x) {
      const uint8_t* p = row + size_t(x) * 4;
      if (p[0] > kTrimBlackMax || p[1] > kTrimBlackMax || p[2] > kTrimBlackMax) line[x / cell] = 1;
    }
  }
  std::vector<uint16_t> kept;
  kept.reserve(all);
  for (size_t i = 0; i + 2 < all; i += 3) {
    float lo[2] = {0.f, 0.f}, hi[2] = {0.f, 0.f};
    bool keep = false;
    for (int k = 0; k < 3; ++k) {
      const float* uv = glass.resUv.data() + size_t(glass.resIdx[i + size_t(k)]) * 2;
      for (int a = 0; a < 2; ++a) {
        if (!std::isfinite(uv[a])) keep = true;
        lo[a] = k == 0 ? uv[a] : std::min(lo[a], uv[a]);
        hi[a] = k == 0 ? uv[a] : std::max(hi[a], uv[a]);
      }
    }
    if (!keep) {
      const auto first = [cell](float v, int size, int cells) {
        return std::clamp(int(std::clamp(std::floor(v * float(size) / float(cell)), -1.f, float(cells))) - 1, 0,
                          cells - 1);
      };
      const auto last = [cell](float v, int size, int cells) {
        return std::clamp(int(std::clamp(std::floor(v * float(size) / float(cell)), -1.f, float(cells))) + 1, 0,
                          cells - 1);
      };
      const int x0 = first(lo[0], tex.w, cw), x1 = last(hi[0], tex.w, cw);
      const int y0 = first(lo[1], tex.h, ch), y1 = last(hi[1], tex.h, ch);
      for (int y = y0; y <= y1 && !keep; ++y) {
        for (int x = x0; x <= x1; ++x) {
          if (marked[size_t(y) * size_t(cw) + size_t(x)] != 0) {
            keep = true;
            break;
          }
        }
      }
    }
    if (keep) kept.insert(kept.end(), {glass.resIdx[i], glass.resIdx[i + 1], glass.resIdx[i + 2]});
  }
  if (kept.size() == all) {
    PortLog::Write("[helm] glass trim, %s: every one of the %zu triangles can show the texture, the whole glass drawn\n",
                   what, all / 3);
    return;
  }
  if (!kept.empty()) {
    uint32_t size = 0;
    const uint8_t* dl = RecordTriangles(kept, out.raw, size, what);
    if (dl == nullptr) return;
    GXPortRetainResident(dl, size);
    out.dl = dl;
    out.dlSize = size;
  }
  out.ok = true;
  PortLog::Write("[helm] glass trim, %s: %zu of %zu triangles drawn (%d px cells)\n", what, kept.size() / 3, all / 3,
                 cell);
}

void UseTrims() {
  sTrim[0] = sTrim[1] = sTrim[2] = nullptr;
  if (sGlass == nullptr || !sGlass->resOk || !sGlass->emit.ok || sModel < 1 || sModel > 9 || sHudSource < 0 ||
      sHudSource > 9) {
    return;
  }
  const Texture* const tex[3] = {&sHud.base, &sHud.radar, &sHud.cracks};
  static const char* const kWhat[3] = {"hud_base", "hud_radar", "visor_cracks"};
  for (int k = 0; k < 3; ++k) {
    Trim& trim = sTrims[sModel][sHudSource][k];
    if (!trim.tried) {
      trim.tried = true;
      BuildTrim(trim, *sGlass, *tex[k], kWhat[k]);
    }
    if (trim.ok) sTrim[k] = &trim;
  }
}

void DrawCracks(const Tune& t, float damage) {
  if (!(damage > 0.f) || !sHud.cracks.ok || sGlass == nullptr) return;
  const int damageAlpha = int(std::lround(std::clamp(damage, 0.f, 1.f) * 255.f));
  if (damageAlpha < sHud.cracksMinAlpha && sGlass->emit.ok) return;
  GXSetTevColor(GX_TEVREG0, GXColor{0, 0, 0, u8(damageAlpha)});
  CGX::SetNumTevStages(3);
  CGX::SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
  CGX::SetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_ZERO);
  CGX::SetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
  CGX::SetTevAlphaIn(GX_TEVSTAGE0, GX_CA_TEXA, GX_CA_ZERO, GX_CA_ZERO, GX_CA_A0);
  CGX::SetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_SUB, GX_TB_ZERO, GX_CS_SCALE_4, GX_TRUE, GX_TEVPREV);
  for (GXTevStageID stage : {GX_TEVSTAGE1, GX_TEVSTAGE2}) {
    CGX::SetTevOrder(stage, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR_NULL);
    CGX::SetTevDirect(stage);
    GXSetTevSwapMode(stage, GX_TEV_SWAP0, GX_TEV_SWAP0);
  }
  CGX::SetTevColorIn(GX_TEVSTAGE1, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_CPREV);
  CGX::SetTevColorOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
  CGX::SetTevAlphaIn(GX_TEVSTAGE1, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_APREV);
  CGX::SetTevAlphaOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_4, GX_TRUE, GX_TEVPREV);
  CGX::SetTevColorIn(GX_TEVSTAGE2, GX_CC_ZERO, GX_CC_CPREV, GX_CC_APREV, GX_CC_ZERO);
  CGX::SetTevColorOp(GX_TEVSTAGE2, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
  CGX::SetTevAlphaIn(GX_TEVSTAGE2, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_APREV);
  CGX::SetTevAlphaOp(GX_TEVSTAGE2, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
  CGX::SetBlendMode(GX_BM_BLEND, GX_BL_ONE, GX_BL_INVSRCCLR, GX_LO_CLEAR);
  CGX::SetZMode(true, GX_LEQUAL, false);
  const float k = t.cracksBright;
  const uint32_t tint = Pack(t.cracksRgb[0] * k, t.cracksRgb[1] * k, t.cracksRgb[2] * k, 1.f);
  DrawCut(t.splitGlass, [&] { DrawMaterial(*sGlass, sHud.cracks, tint, sVertices, sTrim[2]); });
  CGX::SetNumTevStages(1);
  CGX::SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
  CGraphics::SetTevOp(kTS_Stage0, CGraphics::kEnvModulate);
  CGraphics::SetTevOp(kTS_Stage1, CGraphics::kEnvPassthru);
}

int RoomEnemyState(const CStateManager& mgr, const CPatterned& ai, TAreaId area) {
  if (!ai.GetActive() || !ai.IsAlive() || ai.GetCurrentAreaId() != area) return 0;
  const CHealthInfo* health = ai.GetHealthInfo(mgr);
  if (health != nullptr && health->GetHP() <= 0.f) return 0;
  const CPatterned::EPatternedAI kind = ai.GetCharacterType();
  if (kind == CPatterned::kC_Ripper || kind == CPatterned::kC_FlaahgraTentacle ||
      kind == CPatterned::kC_ThardusRockProjectile) {
    return 2;
  }
  return 1;
}

int RoomEnemies(const CStateManager& mgr) {
  const TAreaId area = mgr.GetNextAreaId();
  const CObjectList& list = mgr.GetObjectListById(kOL_PhysicsActor);
  int alive = 0;
  for (int idx = list.GetFirstObjectIndex(); idx != -1; idx = list.GetNextObjectIndex(idx)) {
    if (const CPatterned* ai = TCastToConstPtr<CPatterned>(list[idx])) {
      if (RoomEnemyState(mgr, *ai, area) == 1) ++alive;
    }
  }
  static TAreaId sArea = kInvalidAreaId;
  static int sAlive = -1;
  static int sLines = 0;
  const bool newRoom = area != sArea;
  if (!newRoom && alive == sAlive) return alive;
  if (newRoom) {
    sArea = area;
    sLines = 0;
  }
  const int was = sAlive;
  sAlive = alive;
  if (++sLines > 60) {
    if (sLines == 61) PortLog::Write("[helm] threat enemies: further changes in room %d not logged\n", area.Value());
    return alive;
  }
  std::vector<std::pair<std::string, int>> kinds;
  for (int idx = list.GetFirstObjectIndex(); idx != -1; idx = list.GetNextObjectIndex(idx)) {
    const CPatterned* ai = TCastToConstPtr<CPatterned>(list[idx]);
    const int state = ai != nullptr ? RoomEnemyState(mgr, *ai, area) : 0;
    if (state == 0) continue;
    std::string name = typeid(*ai).name();
    if (name.rfind("class ", 0) == 0) name.erase(0, 6);
    if (state == 2) name += " (not counted)";
    auto it = std::find_if(kinds.begin(), kinds.end(), [&](const auto& k) { return k.first == name; });
    if (it == kinds.end()) {
      kinds.emplace_back(name, 1);
    } else {
      ++it->second;
    }
  }
  std::string listText;
  for (const auto& k : kinds) {
    if (listText.size() > 400) break;
    listText += (listText.empty() ? "" : ", ") + std::to_string(k.second) + " " + k.first;
  }
  if (newRoom) {
    PortLog::Write("[helm] threat enemies: room %d, %d alive: %s\n", area.Value(), alive,
                   listText.empty() ? "none" : listText.c_str());
  } else {
    PortLog::Write("[helm] threat enemies: room %d, %d alive (was %d): %s\n", area.Value(), alive, was,
                   listText.empty() ? "none" : listText.c_str());
  }
  return alive;
}

void DrawHud(const CStateManager& mgr, const Tune& t, const float mode[3], float threat) {
  const CPlayerState& ps = *mgr.GetPlayerState();
  const auto col = [&](float level) {
    const float k = t.hudBright * level;
    return Pack(mode[0] * k, mode[1] * k, mode[2] * k, 1.f);
  };
  if (t.cracks) {
    const float full = 99.f + 100.f * float(ps.GetItemCapacity(CPlayerState::kIT_EnergyTanks));
    const float hp = ps.GetHealthInfo().GetHP();
    const float health = t.cracksTest >= 0.f ? std::min(t.cracksTest, 1.f) : std::clamp(hp / full, 0.f, 1.f);
    const float damage = 1.f - health;
    DrawCracks(t, damage);
  }
  CGX::SetBlendMode(GX_BM_BLEND, GX_BL_ONE, GX_BL_ONE, GX_LO_CLEAR);
  CGX::SetZMode(true, GX_LEQUAL, false);

  static float sRadarFade = 0.f;
  static uint64_t sRadarTicks = 0;
  const uint64_t nowTicks = SDL_GetTicks();
  const float radarDt = sRadarTicks != 0 ? std::min(0.1f, float(nowTicks - sRadarTicks) * 0.001f) : 0.f;
  sRadarTicks = nowTicks;
  static bool sRadarPinned = false;
  static bool sRadarGripWas = false;
  static float sRadarBlink = 0.f;
  const PortVr::VrPadState radarPad = PortVr::GetVrPadState();
  if (radarPad.visor_grip && !sRadarGripWas && t.radarZone) {
    sRadarPinned = !sRadarPinned;
    sRadarBlink = 1.5f;
    PortLog::Write("[vr] helmet radar + minimap %s (visor-hand grip in the visor zone)\n",
                   sRadarPinned ? "pinned on" : "unpinned");
  }
  sRadarGripWas = radarPad.visor_grip;
  sRadarBlink = std::max(0.f, sRadarBlink - radarDt);
  sRadarFade = std::clamp(sRadarFade + ((radarPad.visor_zone || sRadarPinned) ? 6.f : -6.f) * radarDt, 0.f, 1.f);
  float radarAlpha = t.radarZone ? sRadarFade : 1.f;
  if (sRadarBlink > 0.f) {
    radarAlpha = std::fmod(1.5f - sRadarBlink, 0.375f) < 0.1875f ? 0.f : 1.f;
  }
  sZoneHudAlpha = radarAlpha;

  const auto drawArt = [&](const Texture& tex, float level, const Trim* trim, int layer) {
    if (t.hudDistance <= 0.f && sGlass != nullptr) {
      DrawMaterial(*sGlass, tex, col(level), sVertices, trim);
      return;
    }
    static HudBatch sArt[2];
    static uint32_t sArtColour[2] = {0u, 0u};
    HudBatch& art = sArt[layer];
    const float sphere = t.hudDistance > 0.f ? t.hudDistance : 0.8f;
    const uint32_t colour = col(level);
    if (art.v.empty() || art.sphere != sphere) {
      art.v.clear();
      art.sphere = sphere;
      constexpr int kCols = 48, kRows = 30;
      for (int j = 0; j < kRows; ++j) {
        for (int i = 0; i < kCols; ++i) {
          const float u0 = float(i) / kCols, u1 = float(i + 1) / kCols, v0 = float(j) / kRows, v1 = float(j + 1) / kRows;
          art.Quad(kBoxTheta0 + (kBoxTheta1 - kBoxTheta0) * u0, kBoxPhi0 + (kBoxPhi1 - kBoxPhi0) * v0,
                   kBoxTheta0 + (kBoxTheta1 - kBoxTheta0) * u1, kBoxPhi0 + (kBoxPhi1 - kBoxPhi0) * v1, u0, v0, u1, v1,
                   colour);
        }
      }
      sArtColour[layer] = colour;
    } else if (sArtColour[layer] != colour) {
      for (HudVertex& q : art.v) q.colour = colour;
      sArtColour[layer] = colour;
    }
    DrawBatch(art, tex);
  };
  drawArt(sHud.base, 1.f, sTrim[0], 0);
  if (sHud.radar.ok && radarAlpha > 0.f) {
    drawArt(sHud.radar, radarAlpha, sTrim[1], 1);
  }

  static HudBatch solid, glyphs;
  solid.v.clear();
  glyphs.v.clear();
  solid.sphere = glyphs.sphere = t.hudDistance;
  const auto barSegment = [&](const Slot& s, int segments, int i, uint32_t c) {
    float dx = 1.f, dy = 0.f, length = s.w, thick = s.h;
    if (s.tilt != 0.f) {
      dx = std::cos(s.tilt * (3.14159265f / 180.f)), dy = std::sin(s.tilt * (3.14159265f / 180.f));
      if (s.fillUp ? dy < -1e-4f : dx < -1e-4f) dx = -dx, dy = -dy;
    } else if (s.fillUp) {
      dx = 0.f, dy = 1.f, length = s.h, thick = s.w;
    }
    const float seg = length / float(std::max(1, segments));
    const float a0 = -length * 0.5f + (float(i) + 0.1f) * seg, a1 = a0 + seg * 0.8f;
    const float nx = -dy * thick * 0.5f, ny = dx * thick * 0.5f;
    const float q[4][2] = {{s.cx + dx * a0 - nx, s.cy + dy * a0 - ny}, {s.cx + dx * a1 - nx, s.cy + dy * a1 - ny},
                           {s.cx + dx * a1 + nx, s.cy + dy * a1 + ny}, {s.cx + dx * a0 + nx, s.cy + dy * a0 + ny}};
    solid.Solid4(q, c);
  };
  float energy = std::max(0.f, std::ceil(ps.GetHealthInfo().GetHP()));
  int filled = 0;
  while (energy > 99.f) {
    ++filled;
    energy -= 100.f;
  }
  const int tanks = ps.GetItemCapacity(CPlayerState::kIT_EnergyTanks);
  if (const Slot* s = sHud.energyNumber) {
    char text[8];
    std::snprintf(text, sizeof(text), "%02d", int(energy));
    HudText(glyphs, text, s->cx, s->cy, s->cap > 0.f ? s->cap : 4.0f, col(1.f));
  }
  const float pulse = 0.5f + 0.5f * std::sin(float(SDL_GetTicks()) * 0.001f * 2.f * 6.2831853f);
  if (const Slot* s = sHud.energyBar) {
    const int kSegments = s->segments > 0 ? s->segments : 30;
    const float meter = std::clamp(CPlayerState::PortMetroidMeter(), 0.f, 1.f);
    const bool form = ps.PortMetroidForm();
    const int lit = int(std::lround(meter * kSegments));
    const uint32_t teal = Pack(t.hudBright * 0.25f, t.hudBright, t.hudBright * 0.8f, 1.f);
    const float ready = 0.6f + 0.4f * pulse;
    const uint32_t c = form ? (t.metroidHud ? col(1.f) : teal) : (meter >= 0.999f ? col(ready) : col(1.f));
    for (int i = 0; i < lit; ++i) barSegment(*s, kSegments, i, c);
  }
  if (const CActor* boss = TCastToConstPtr<CActor>(mgr.GetObjectById(mgr.GetBossId()))) {
    const CHealthInfo* health = boss->GetHealthInfo(mgr);
    const float maxEnergy = mgr.GetTotalBossEnergy();
    if (health != nullptr && maxEnergy > 0.f) {
      static const Slot kBar{0.f, 12.8f, 40.f, 0.9f, "bar"}, kName{0.f, 14.6f, 30.f, 1.3f, "text"};
      const Slot& bar = sHud.bossBar != nullptr ? *sHud.bossBar : kBar;
      const Slot& name = sHud.bossName != nullptr ? *sHud.bossName : kName;
      const int kSegments = bar.segments > 0 ? bar.segments : 40;
      const float fill = std::clamp(std::ceil(health->GetHP()) / maxEnergy, 0.f, 1.f);
      const int lit = int(std::lround(fill * kSegments));
      for (int i = 0; i < kSegments; ++i) barSegment(bar, kSegments, i, col(i < lit ? 1.f : 0.15f));
      if (gpStringTable != nullptr) {
        const wchar_t* text = gpStringTable->GetString(int(mgr.GetBossStringIdx()));
        static std::wstring sBossText;
        static std::string sBossName;
        static bool sBossSet = false;
        if (text == nullptr) text = L"";
        if (!sBossSet || sBossText != text) {
          sBossText = text;
          sBossName = AtlasText(sBossText.c_str(), sBossText.size());
          sBossSet = true;
        }
        HudText(glyphs, sBossName, name.TextX(), name.cy,
                name.cap > 0.f ? name.cap : 1.2f, col(1.f), name.align);
      }
    }
  }
  if (const float escape = mgr.GetEscapeSequenceTimer(); escape > 0.f) {
    static const Slot kCounter{0.f, 9.8f, 14.f, 2.4f, "number"};
    const Slot& counter = sHud.counter != nullptr ? *sHud.counter : kCounter;
    const int seconds = int(escape), hundredths = int(100.f * escape);
    char text[16];
    std::snprintf(text, sizeof(text), "%02d:%02d:%02d", seconds / 60, seconds % 60, hundredths % 100);
    HudText(glyphs, text, counter.TextX(), counter.cy, counter.cap > 0.f ? counter.cap : 2.2f,
            Pack(t.hudBright, t.hudBright * 0.45f, t.hudBright * 0.2f, 1.f), counter.align);
  }
  if (const Slot* s = sHud.energyTanks; s != nullptr && s->columns > 0 && s->rowsPerColumn > 0) {
    const int cols = s->columns, rows = s->rowsPerColumn;
    const bool pip = s->pipSize > 0.f;
    const float size = pip ? s->pipSize : std::min(s->w / float(cols), s->h / float(rows)) * 0.7f;
    const float stepX = pip ? (cols > 1 ? (s->w - size) / float(cols - 1) : 0.f) : s->w / float(cols);
    const float stepY = pip ? (rows > 1 ? (s->h - size) / float(rows - 1) : 0.f) : s->h / float(rows);
    const float edgeX = s->w * 0.5f - (pip ? size * 0.5f : stepX * 0.5f);
    const float edgeY = s->h * 0.5f - (pip ? size * 0.5f : stepY * 0.5f);
    for (int i = 0; i < std::min(tanks, cols * rows); ++i) {
      const int c = s->pipRows ? i % cols : i / rows;
      const int r = s->pipRows ? i / cols : i % rows;
      const float x = s->pipsFromRight ? s->cx + edgeX - float(c) * stepX : s->cx - edgeX + float(c) * stepX;
      const float y = s->pipsFromTop ? s->cy + edgeY - float(r) * stepY : s->cy - edgeY + float(r) * stepY;
      solid.Solid(x - size * 0.5f, y - size * 0.5f, x + size * 0.5f, y + size * 0.5f, col(i < filled ? 1.f : 0.25f));
    }
  } else if (const Slot* s = sHud.energyTanks) {
    const float pitch = s->w / 7.f, size = std::min(pitch, s->h * 0.5f) * 0.7f;
    for (int i = 0; i < std::min(tanks, 14); ++i) {
      const float x = s->cx - s->w * 0.5f + (float(i % 7) + 0.5f) * pitch;
      const float y = s->cy + (i < 7 ? 0.25f : -0.25f) * s->h;
      solid.Solid(x - size * 0.5f, y - size * 0.5f, x + size * 0.5f, y + size * 0.5f, col(i < filled ? 1.f : 0.25f));
    }
  }
  const Slot* threatSlot = sHud.threat;
  const int enemies = t.threatEnemies && threatSlot != nullptr && threatSlot->type == "bar" ? RoomEnemies(mgr) : 0;
  if (threatSlot != nullptr && threatSlot->type == "bar" && (threat > 0.f || enemies > 0)) {
    const Slot* s = threatSlot;
    const int kSegments = s->segments > 0 ? s->segments : 12;
    const int danger = threat > 0.f ? std::max(1, int(std::ceil(std::clamp(threat, 0.f, 1.f) * kSegments))) : 0;
    const int lit = std::max(danger, std::min(enemies, kSegments));
    const uint32_t c = col(0.6f + 0.4f * threat);
    const uint32_t enemyColour = col(t.threatEnemyLevel);
    const bool topOff = enemies > kSegments && SDL_GetTicks() % 500 >= 250;
    for (int i = 0; i < lit; ++i) {
      if (topOff && i == kSegments - 1) continue;
      barSegment(*s, kSegments, i, i < danger ? c : enemyColour);
    }
  }
  if (const Slot* s = threatSlot; s != nullptr && s->type != "bar" && threat > 0.f) {
    constexpr int kSteps = 48;
    const int steps = std::max(1, int(std::ceil(std::clamp(threat, 0.f, 1.f) * kSteps)));
    const float r0 = 4.9f, r1 = 5.9f, d2r = 3.14159265f / 180.f;
    const uint32_t c = col(0.6f + 0.4f * threat);
    for (int i = 0; i < steps; ++i) {
      const float a0 = (210.f - 240.f * float(i) / kSteps) * d2r, a1 = (210.f - 240.f * float(i + 1) / kSteps) * d2r;
      const CVector3f q[4] = {solid.At(s->cx + r0 * std::cos(a0), s->cy + r0 * std::sin(a0)),
                              solid.At(s->cx + r1 * std::cos(a0), s->cy + r1 * std::sin(a0)),
                              solid.At(s->cx + r1 * std::cos(a1), s->cy + r1 * std::sin(a1)),
                              solid.At(s->cx + r0 * std::cos(a1), s->cy + r0 * std::sin(a1))};
      static const int kTri[6] = {0, 1, 2, 0, 2, 3};
      for (int k : kTri) {
        solid.v.push_back({{q[k].GetX(), q[k].GetY(), q[k].GetZ()}, c, {0.5f, 0.5f}});
      }
    }
  }
  if (const Slot* s = sHud.radarSlot; s != nullptr && radarAlpha > 0.f) {
    const CPlayer& player = *mgr.GetPlayer();
    const float xyRadius =
        player.IsOverrideRadarRadius() ? player.GetRadarXYRadiusOverride() : gpTweakGui->GetRadarXYRadius();
    const float zRadius =
        player.IsOverrideRadarRadius() ? player.GetRadarZRadiusOverride() : gpTweakGui->GetRadarZRadius();
    const float zClose = player.IsOverrideRadarRadius() ? 0.667f * zRadius : gpTweakGui->GetRadarZCloseRadius();
    const float scope = s->within > 0.f ? s->within : std::min(s->w, s->h) * 0.5f - 0.4f;
    const CTransform4f camXf = mgr.GetCameraManager()->GetCurrentCameraTransform(mgr);
    CVector3f fwd = camXf.GetColumn(kDY);
    fwd.SetZ(0.f);
    if (fwd.CanBeNormalized()) {
      fwd = fwd.AsNormalized();
      const CVector3f right(fwd.GetY(), -fwd.GetX(), 0.f);
      const CVector3f playerPos = player.GetTranslation();
      const float dot = std::max(0.2f, 0.07f * scope);

      const CMaterialFilter filter(CMaterialList(kMT_Target, kMT_RadarObject), CMaterialList(kMT_ExcludeFromRadar),
                                   CMaterialFilter::kFT_IncludeExclude);
      CAABox bounds(CAABox::MakeMaxInvertedBox());
      const CVector3f extent(xyRadius, xyRadius, zRadius);
      bounds.AccumulateBounds(playerPos - extent);
      bounds.AccumulateBounds(playerPos + extent);
      rstl::reserved_vector<TUniqueId, kMaxObjects> nearList;
      mgr.BuildNearList(nearList, bounds, filter, nullptr);
      int count = 0;
      for (auto it = nearList.begin(); it != nearList.end() && count < 128; ++it) {
        const CActor* actor = TCastToConstPtr<CActor>(mgr.GetObjectById(*it));
        if (actor == nullptr || !actor->GetActive()) continue;
        const CVector3f d = actor->GetTranslation() - playerPos;
        const float flat = std::sqrt(d.GetX() * d.GetX() + d.GetY() * d.GetY()), dz = std::fabs(d.GetZ());
        if (flat > xyRadius || dz > zRadius) continue;
        float alpha = 1.f;
        if (dz > zClose && zRadius > zClose) alpha = 1.f - (dz - zClose) / (zRadius - zClose);
        const float x = CVector3f::Dot(d, right) / xyRadius * scope, y = CVector3f::Dot(d, fwd) / xyRadius * scope;
        solid.Solid(s->cx + x - dot, s->cy + y - dot, s->cx + x + dot, s->cy + y + dot, col(alpha * radarAlpha));
        ++count;
      }
    }
  }
  if (const Slot* s = sHud.message; s != nullptr && !sMessage.empty()) {
    const float left = sMessageUntil - float(SDL_GetTicks()) * 0.001f;
    if (left <= 0.f) {
      sMessage.clear();
      sMessageLines.clear();
    } else {
      const float fade = std::min(1.f, left);
      const float kCap = s->cap > 0.f ? s->cap : 1.3f;
      std::vector<std::string>& lines = sMessageLines;
      if (sMessageWrap) {
        sMessageWrap = false;
        const float maxWidth = std::max(s->w, 20.f);
        lines.assign(1, std::string());
        std::string word;
        const auto width = [kCap](const std::string& text) {
          float w = 0.f;
          for (char ch : text) {
            if (const Glyph* g = FindGlyph(ch)) w += g->advance;
          }
          return w * (kCap / sHud.capPx);
        };
        const auto flush = [&] {
          if (word.empty()) return;
          const std::string joined = lines.back().empty() ? word : lines.back() + " " + word;
          if (!lines.back().empty() && width(joined) > maxWidth) {
            lines.push_back(word);
          } else {
            lines.back() = joined;
          }
          word.clear();
        };
        for (char ch : sMessage) {
          if (ch == ' ') {
            flush();
          } else {
            word.push_back(ch);
          }
        }
        flush();
        if (lines.size() > 3) {
          lines.erase(lines.begin(), lines.end() - 3);
          if (sMessage.size() > kMessageMax) sMessage = lines[0] + " " + lines[1] + " " + lines[2];
        }
      }
      for (size_t i = 0; i < lines.size(); ++i) {
        HudText(glyphs, lines[i], s->cx, s->cy + float(lines.size() - 1 - i) * kCap * 1.6f, kCap, col(fade));
      }
    }
  }
  if (const Slot* s = sHud.missiles; s != nullptr && ps.GetItemCapacity(CPlayerState::kIT_Missiles) > 0) {
    const int count = ps.GetItemAmount(CPlayerState::kIT_Missiles);
    char text[8];
    std::snprintf(text, sizeof(text), "%d", count);
    const float k = t.hudBright;
    HudText(glyphs, text, s->cx, s->cy, s->cap > 0.f ? s->cap : 2.2f,
            count == 0 ? Pack(1.f * k, 0.2f * k, 0.2f * k, 1.f) : col(1.f));
  }
  DrawBatch(solid, sHud.white);
  DrawBatch(glyphs, sHud.atlas);
}

}

void NotDrawn() {
  sShown = false;
  sHudShown = false;
  sDrewFace = false;
  if (!sGlassFx && sVisorFactor >= 0.f) {
    aurora_set_stereo_visor(PortVr::VrVisorEyeOffsetScaleSetting());
    sVisorFactor = -1.f;
    sVisorCut.on = false;
  }
  sGlassFx = false;
  sDrewSteam = false;
  sDrewStatic = false;
  sGlassSteamTex = nullptr;
  sGlassSteamAlpha = 0.f;
  sGlassStaticAlpha = 0.f;
}

void SetGlassEffects(const CTexture* steamTexture, float steamAlpha, float staticAlpha) {
  sGlassSteamTex = steamTexture;
  sGlassSteamAlpha = steamAlpha;
  sGlassStaticAlpha = staticAlpha;
}
bool DrewGlassSteam() { return sDrewSteam; }
bool DrewGlassStatic() { return sDrewStatic; }
bool GlassFx() { return sGlassFx; }

void PlayerHit(int weaponType, float damage) {
  if (!(damage > 0.f)) return;
  const Tune& t = sTune;
  const double now = GlowClock();
  const EWeaponType type = EWeaponType(weaponType);
  const bool ambient = type == kWT_Heat || type == kWT_Lava || type == kWT_PoisonWater || type == kWT_Phazon ||
                       type == kWT_OrangePhazon;
  if (ambient) {
    if (now - sGlow.lastAmbient < double(t.glassAmbientEvery)) return;
    sGlow.lastAmbient = now;
    AddGlassGlow(t, t.glassAmbient, now);
    return;
  }
  if (now - sGlow.lastHit < double(t.glassHitGap)) return;
  sGlow.lastHit = now;
  AddGlassGlow(t, t.glassHit, now);
}

bool VisorCutOn() { return sGlassFx && sVisorCut.on && PortVr::VrImmersive(); }
void VisorCutPass(int pass) {
  const uint32_t leftEye = sVisorCut.split > 0 ? 1u : 2u;
  const f32 left[4] = {-1.f, 0.f, 0.f, sVisorCut.c};
  const f32 right[4] = {1.f, 0.f, 0.f, sVisorCut.c};
  if (pass == 0) {
    AuroraSetStereoEyeMask(leftEye);
    GXSetClipPlane(GX_TRUE, left);
  } else if (pass == 1) {
    AuroraSetStereoEyeMask(3u ^ leftEye);
    GXSetClipPlane(GX_TRUE, right);
  } else {
    GXSetClipPlane(GX_FALSE, left);
    AuroraSetStereoEyeMask(3u);
  }
}
bool Shown() { return sShown; }
bool HudShown() { return sHudShown; }
float ZoneHudAlpha() { return sZoneHudAlpha; }
void CombatHudColour(float rgb[3], bool metroidForm) {
  const bool red = metroidForm && sTune.metroidHud;
  rgb[0] = (red ? sTune.metroidRgb[0] : 0.2f) * sTune.hudBright;
  rgb[1] = (red ? sTune.metroidRgb[1] : 1.f) * sTune.hudBright;
  rgb[2] = (red ? sTune.metroidRgb[2] : 0.7f) * sTune.hudBright;
}

std::string AtlasText(const wchar_t* text, size_t length) {
  std::string line;
  for (size_t i = 0; text != nullptr && i < length && text[i] != 0; ++i) {
    wchar_t c = text[i];
    if (c == L'&') {
      if (i + 1 < length && text[i + 1] == L'&') {
        ++i;
        continue;
      }
      while (i + 1 < length && text[i + 1] != 0 && text[i] != L';') ++i;
      continue;
    }
    if (c >= L'a' && c <= L'z') c = wchar_t(c - L'a' + L'A');
    if (c == L'\n' || c == L'\r' || c == L'\t') c = L' ';
    if (c == 0x2019 || c == 0x2018) c = L'\'';
    const bool known = (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L' ' || c == L'-' || c == L'!' ||
                       c == L'?' || c == L':' || c == L'\'' || c == L'%' || c == L'/' || c == L'.';
    if (known && !(c == L' ' && (line.empty() || line.back() == ' '))) {
      line.push_back(char(c));
    }
  }
  while (!line.empty() && line.back() == ' ') line.pop_back();
  return line;
}

void ShowMessage(const char* text, float seconds, bool append) {
  const float now = float(SDL_GetTicks()) * 0.001f;
  if (text == nullptr) {
    sMessageUntil = std::min(sMessageUntil, now + 1.f);
    return;
  }
  if (*text == '\0') return;
  sMessage = append && !sMessage.empty() && sMessageUntil > now ? sMessage + " " + text : std::string(text);
  sMessageUntil = now + (seconds > 0.f ? seconds : 3.f) + 1.f;
  sMessageWrap = true;
}

void ClearMessage() {
  sMessage.clear();
  sMessageLines.clear();
  sMessageUntil = 0.f;
  sMessageWrap = true;
}

bool TuneKey(const char* key, float number) {
  Tune& t = sPending;
  if (std::strcmp(key, "helm") == 0) {
    t.on = number != 0.f;
  } else if (std::strcmp(key, "helm_model") == 0 && number >= 1.f && number <= 9.f) {
    t.model = int(number + 0.5f);
  } else if (std::strcmp(key, "helm_face_nearest") == 0) {
    t.faceNearest = number != 0.f;
  } else if (std::strcmp(key, "helm_gpu") == 0) {
    t.gpu = number != 0.f;
  } else if (std::strcmp(key, "breather") == 0) {
    t.breather = number != 0.f;
  } else if (std::strcmp(key, "breather_tubes") == 0) {
    t.breatherTubes = number != 0.f;
  } else if (std::strcmp(key, "breather_scale") == 0 && number > 0.f) {
    t.breatherScale = number;
  } else if (std::strcmp(key, "breather_x") == 0) {
    t.breatherX = number;
  } else if (std::strcmp(key, "breather_y") == 0) {
    t.breatherY = number;
  } else if (std::strcmp(key, "breather_z") == 0) {
    t.breatherZ = number;
  } else if (std::strcmp(key, "breather_tilt") == 0) {
    t.breatherTilt = number;
  } else if (std::strcmp(key, "helm_flat") == 0) {
    t.flat = number != 0.f;
  } else if (std::strcmp(key, "helm_glass_fx") == 0) {
    t.glassFx = number != 0.f;
  } else if (std::strcmp(key, "helm_static_test") == 0) {
    t.staticTest = std::clamp(number, 0.f, 1.f);
  } else if (std::strcmp(key, "helm_scale") == 0 && number > 0.f) {
    t.scale = number;
  } else if (std::strcmp(key, "helm_x") == 0) {
    t.x = number;
  } else if (std::strcmp(key, "helm_y") == 0) {
    t.y = number;
  } else if (std::strcmp(key, "helm_z") == 0) {
    t.z = number;
  } else if (std::strncmp(key, "helm", 4) == 0 && key[4] >= '1' && key[4] <= '9' && key[5] == '_') {
    const char* field = key + 6;
    const int i = std::strcmp(field, "scale") == 0 ? 0
                  : std::strcmp(field, "x") == 0   ? 1
                  : std::strcmp(field, "y") == 0   ? 2
                  : std::strcmp(field, "z") == 0   ? 3
                                                   : -1;
    if (i < 0 || (i == 0 && !(number > 0.f))) return false;
    t.fit[key[4] - '0'][i] = number;
    t.fitSet[key[4] - '0'][i] = true;
  } else if (std::strcmp(key, "helm_lights_follow_mode") == 0) {
    t.lightsFollowMode = number != 0.f;
  } else if (std::strcmp(key, "helm_base") == 0 && number >= 0.f) {
    t.base = number;
  } else if (std::strcmp(key, "helm_emit") == 0 && number >= 0.f) {
    t.emit = number;
  } else if (std::strcmp(key, "helm_glass") == 0 && number >= 0.f) {
    t.glass = number;
  } else if (std::strcmp(key, "helm_face") == 0) {
    t.face = number != 0.f;
  } else if (std::strcmp(key, "helm_face_d") == 0 && number > 0.f) {
    t.faceD = number;
  } else if (std::strcmp(key, "helm_face_z") == 0) {
    t.faceZ = number;
  } else if (std::strcmp(key, "helm_face_x") == 0) {
    t.faceX = number;
  } else if (std::strcmp(key, "helm_face_scale") == 0 && number > 0.f) {
    t.faceScale = number;
  } else if (std::strcmp(key, "helm_face_test") == 0) {
    t.faceTest = number != 0.f;
  } else if (std::strcmp(key, "helm_hud") == 0) {
    t.hud = number != 0.f;
  } else if (std::strcmp(key, "helm_hud_distance") == 0 && number >= 0.f) {
    t.hudDistance = number;
  } else if (std::strcmp(key, "helm_hud_bright") == 0 && number >= 0.f) {
    t.hudBright = number;
  } else if (std::strcmp(key, "helm_split") == 0) {
    t.split = number > 0.5f ? 1 : (number < -0.5f ? -1 : 0);
  } else if (std::strcmp(key, "helm_split_overlap") == 0 && number >= 0.f) {
    t.splitOverlap = number;
  } else if (std::strcmp(key, "helm_split_hud") == 0) {
    t.splitHud = number != 0.f;
  } else if (std::strcmp(key, "helm_split_glass") == 0) {
    t.splitGlass = number != 0.f;
  } else if (std::strcmp(key, "helm_split_face") == 0) {
    t.splitFace = number != 0.f;
  } else if (std::strcmp(key, "helm_radar_zone") == 0) {
    t.radarZone = number != 0.f;
  } else if (std::strcmp(key, "helm_split_test") == 0) {
    t.splitTest = number > 1.5f ? 2 : (number > 0.5f ? 1 : 0);
  } else if (std::strcmp(key, "helm_glass_rest") == 0 && number >= 0.f) {
    t.glassRest = number;
  } else if (std::strcmp(key, "helm_glass_hit") == 0 && number >= 0.f) {
    t.glassHit = number;
  } else if (std::strcmp(key, "helm_glass_ambient") == 0 && number >= 0.f) {
    t.glassAmbient = number;
  } else if (std::strcmp(key, "helm_glass_ambient_every") == 0 && number >= 0.f) {
    t.glassAmbientEvery = number;
  } else if (std::strcmp(key, "helm_glass_hit_gap") == 0 && number >= 0.f) {
    t.glassHitGap = number;
  } else if (std::strcmp(key, "helm_glass_rise") == 0 && number >= 0.f) {
    t.glassRise = number;
  } else if (std::strcmp(key, "helm_glass_fall") == 0 && number >= 0.f) {
    t.glassFall = number;
  } else if (std::strcmp(key, "helm_glass_peak") == 0 && number >= 0.f) {
    t.glassPeak = number;
  } else if (std::strcmp(key, "helm_cracks") == 0) {
    t.cracks = number != 0.f;
  } else if (std::strcmp(key, "helm_cracks_bright") == 0 && number >= 0.f) {
    t.cracksBright = number;
  } else if (std::strcmp(key, "helm_cracks_r") == 0 && number >= 0.f) {
    t.cracksRgb[0] = number;
  } else if (std::strcmp(key, "helm_cracks_g") == 0 && number >= 0.f) {
    t.cracksRgb[1] = number;
  } else if (std::strcmp(key, "helm_cracks_b") == 0 && number >= 0.f) {
    t.cracksRgb[2] = number;
  } else if (std::strcmp(key, "helm_cracks_test") == 0) {
    t.cracksTest = number;
  } else if (std::strcmp(key, "helm_metroid_hud") == 0) {
    t.metroidHud = number != 0.f;
  } else if (std::strcmp(key, "helm_threat_enemies") == 0) {
    t.threatEnemies = number != 0.f;
  } else if (std::strcmp(key, "helm_threat_enemy_level") == 0 && number >= 0.f) {
    t.threatEnemyLevel = number;
  } else if (std::strcmp(key, "helm_metroid_r") == 0 && number >= 0.f) {
    t.metroidRgb[0] = number;
  } else if (std::strcmp(key, "helm_metroid_g") == 0 && number >= 0.f) {
    t.metroidRgb[1] = number;
  } else if (std::strcmp(key, "helm_metroid_b") == 0 && number >= 0.f) {
    t.metroidRgb[2] = number;
  } else {
    return false;
  }
  return true;
}

void TuneDone() {
  sTune = sPending;
  sPending = Tune();
  sTuneRead = true;
}

bool DrewFace() { return sDrewFace; }
bool FaceTest() { return sTune.on && sTune.face && sTune.faceTest; }
bool FaceNearest() { return sTune.faceNearest; }

void Draw(const CStateManager& mgr, const CSamusFaceReflection* face, float threat) {
  sDrewFace = false;
  sShown = false;
  sHudShown = false;
  if (!sTuneRead) {
    return;
  }
  Tune t = sTune;
  if (!t.on) {
    return;
  }
  const bool immersive = PortVr::VrImmersive();
  if (!immersive && !t.flat) {
    return;
  }
  const CCameraManager& cams = *mgr.GetCameraManager();
  const CPlayer& player = *mgr.GetPlayer();
  const CFirstPersonCamera* fp = cams.GetFirstPersonCamera();
  if (fp == nullptr || !cams.IsInFPCamera() || cams.IsInCinematicCamera() || cams.IsInterpolationCameraActive() ||
      player.GetCameraState() != CPlayer::kCS_FirstPerson ||
      player.GetMorphballTransitionState() != CPlayer::kMS_Unmorphed) {
    return;
  }
  if (t.model != sWanted) {
    sWanted = t.model;
    sLoaded = SwitchModel(t.model);
  }
  if (!sLoaded) {
    return;
  }
  if (sModel >= 1 && sModel <= 9) {
    float* const placed[4] = {&t.scale, &t.x, &t.y, &t.z};
    for (int i = 0; i < 4; ++i) {
      if (t.fitSet[sModel][i]) *placed[i] = t.fit[sModel][i];
    }
  }

  float mode[3] = {0.2f, 1.f, 0.7f};
  switch (mgr.GetPlayerState()->GetActiveVisor(mgr)) {
  case CPlayerState::kPV_Scan:
    mode[0] = 1.f, mode[1] = 0.65f, mode[2] = 0.15f;
    break;
  case CPlayerState::kPV_Thermal:
    mode[0] = 1.f, mode[1] = 1.f, mode[2] = 1.f;
    break;
  case CPlayerState::kPV_XRay:
    mode[0] = 0.75f, mode[1] = 0.95f, mode[2] = 1.f;
    break;
  default:
    break;
  }
  const bool metroidRed = t.metroidHud && mgr.GetPlayerState()->PortMetroidForm();
  if (metroidRed) {
    mode[0] = t.metroidRgb[0], mode[1] = t.metroidRgb[1], mode[2] = t.metroidRgb[2];
  }
  static int sMetroidRedWas = -1;
  if (int(metroidRed) != sMetroidRedWas) {
    if (sMetroidRedWas >= 0 || metroidRed) {
      PortLog::Write("[helm] metroid hud: %s\n", metroidRed ? "ON (the Metroid form: the HUD in helm_metroid_r/g/b)"
                                                            : "off (the visor's own colour)");
    }
    sMetroidRedWas = int(metroidRed);
  }
  static const float kCyan[3] = {0.25f, 0.95f, 1.f};

  const CGraphics::CProjectionState savedProjection = CGraphics::GetProjectionState();
  const CTransform4f savedView = CGraphics::GetViewMatrix();
  const float depthNear = CGraphics::GetDepthNear(), depthFar = CGraphics::GetDepthFar();
  const ERglCullMode savedCull = CGraphics::GetCullMode();
  const PortVr::PortVrSettings vrSettings = PortVr::GetVrSettings();
  float headScaleXY = 1.f, headScaleDepth = 1.f;
  if (immersive) {
    AuroraSetStereoDrawRoute(AURORA_STEREO_ROUTE_HEAD_LOCKED);
    headScaleDepth = vrSettings.metroid_hud_distance;
    headScaleXY = vrSettings.metroid_hud_size * vrSettings.metroid_hud_distance;
    if (!(headScaleXY > 1e-4f)) headScaleXY = 1.f;
    if (!(headScaleDepth > 1e-4f)) headScaleDepth = 1.f;
  }
  const CTransform4f camXf = cams.GetCurrentCameraTransform(mgr);
  CGraphics::SetViewPointMatrix(camXf);
  CGraphics::SetPerspective(fp->GetRenderFov(), fp->GetAspectRatio(), 0.005f, 20.f);
  CGraphics::SetDepthRange(1.f / 64.f, 1.f / 32.f);
  CGraphics::SetCullMode(kCM_None);
  const float worldScale = vrSettings.world_scale;
  const float upm = worldScale > 0.f ? worldScale : 1.5f;
  const CTransform4f helmetXf = camXf * CTransform4f::Scale(1.f / headScaleXY, 1.f / headScaleDepth, 1.f / headScaleXY) *
                                CTransform4f::Translate(CVector3f(t.x, t.y, t.z) * upm) *
                                CTransform4f::Scale(upm * t.scale);
  const auto setup = [&helmetXf] {
    CGraphics::SetModelMatrix(helmetXf);
    CGraphics::SetCullMode(kCM_None);
    CGX::SetVtxDescv(kDirectVtx);
    CGX::SetNumChans(1);
    CGX::SetNumIndStages(0);
    CGX::SetChanCtrl(CGX::Channel0, false, GX_SRC_VTX, GX_SRC_VTX, GX_LIGHT_NULL, GX_DF_NONE, GX_AF_NONE);
    CGX::SetAlphaCompare(GX_ALWAYS, 0, GX_AOP_OR, GX_ALWAYS, 0);
    CGX::SetNumTexGens(1);
    CGX::SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY, GX_FALSE, GX_PTIDENTITY);
    CGX::SetNumTevStages(1);
    CGX::SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
    GXSetTevSwapMode(GX_TEVSTAGE0, GX_TEV_SWAP0, GX_TEV_SWAP0);
    CGX::SetTevDirect(GX_TEVSTAGE0);
    CGraphics::SetTevOp(kTS_Stage0, CGraphics::kEnvModulate);
    CGraphics::SetTevOp(kTS_Stage1, CGraphics::kEnvPassthru);
  };
  setup();

  sFlatHalf = immersive ? 0 : t.splitTest;
  const bool split = (immersive ? t.split != 0 : sFlatHalf != 0) && !sMaterials.empty();
  sCut.on = split;
  sCut.split = t.split;
  sCut.c = t.splitOverlap * upm * t.scale / headScaleXY;
  CGX::SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR);
  CGX::SetZMode(true, GX_LEQUAL, true);
  const uint32_t baseColour = Pack(t.base, t.base, t.base, 1.f);
  if (split) {
    GXSetColorUpdate(GX_FALSE);
    for (const Material& mat : sMaterials) {
      if (mat.base.ok) {
        DrawMaterial(mat, mat.base, baseColour);
      }
    }
    GXSetColorUpdate(GX_TRUE);
    for (const Material& mat : sMaterials) {
      if (mat.base.ok) {
        DrawCut(true, [&] { DrawMaterial(mat, mat.base, baseColour); });
      }
    }
  } else {
    for (const Material& mat : sMaterials) {
      if (mat.base.ok) {
        DrawMaterial(mat, mat.base, baseColour);
      }
    }
  }
  sShown = true;
  if (t.breather) {
    if (const ModelSlot* b = BreatherMesh(t.breatherTubes)) {
      const CTransform4f breatherXf =
          camXf * CTransform4f::Scale(1.f / headScaleXY, 1.f / headScaleDepth, 1.f / headScaleXY) *
          CTransform4f::Translate(CVector3f(t.breatherX, 0.022f + t.breatherY, -0.030f + t.breatherZ) * upm) *
          CTransform4f::RotateX(CRelAngle::FromDegrees(t.breatherTilt)) * CTransform4f::Scale(upm * t.breatherScale);
      CGraphics::SetModelMatrix(breatherXf);
      for (const Material& mat : b->materials) {
        if (mat.base.ok) DrawMaterial(mat, mat.base, baseColour, b->vertices);
      }
      CGX::SetBlendMode(GX_BM_BLEND, GX_BL_ONE, GX_BL_ONE, GX_LO_CLEAR);
      CGX::SetZMode(true, GX_LEQUAL, false);
      for (const Material& mat : b->materials) {
        if (!mat.emit.ok) continue;
        const float* tint = mat.light && !t.lightsFollowMode && !metroidRed ? kCyan : mode;
        DrawMaterial(mat, mat.emit, Pack(tint[0] * t.emit, tint[1] * t.emit, tint[2] * t.emit, 1.f), b->vertices);
      }
      CGX::SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR);
      CGX::SetZMode(true, GX_LEQUAL, true);
      CGraphics::SetModelMatrix(helmetXf);
      static bool sBreatherLogged = false;
      if (!sBreatherLogged) {
        sBreatherLogged = true;
        PortLog::Write("[helm] breather drawn (%s, %zu triangles), scale %.2f, offset (%.3f, %.3f, %.3f) m, tilt %.1f\n",
                       t.breatherTubes ? "tubes" : "no tubes", b->triangles, t.breatherScale, t.breatherX,
                       t.breatherY, t.breatherZ, t.breatherTilt);
      }
    }
  }
  if (t.glassFx) {
    if (sGlassR.empty()) BuildGlassGrid();
    const float glassDepth = upm * (t.y + t.scale * GlassRadius(0.f, 0.f));
    const float drawDepth = fp->GetNearClipDistance() + 0.01f;
    if (immersive && glassDepth > 1e-4f) {
      sVisorFactor = std::clamp(drawDepth / glassDepth, 0.01f, 1.f);
      aurora_set_stereo_visor(sVisorFactor);
      sVisorCut.on = split && t.splitGlass;
      sVisorCut.split = t.split;
      sVisorCut.c = t.splitOverlap * upm * t.scale;
    }
    sGlassStaticAlpha = std::max(sGlassStaticAlpha, t.staticTest);
    if (DrawGlassEffects()) {
      setup();
    }
    sGlassFx = true;
    static bool sGlassLogged = false;
    if (!sGlassLogged) {
      sGlassLogged = true;
      PortLog::Write("[helm] visor effects on the glass: glass %.3f units ahead (%.1f cm), effects drawn at %.3f units, "
                     "eye-offset factor %.3f%s\n",
                     glassDepth, glassDepth / upm * 100.f, drawDepth, immersive ? sVisorFactor : 0.f,
                     immersive ? (sVisorCut.on ? ", cut like the glass" : "") : " (flat window: no stereo)");
    }
  }
  if (t.hud) {
    UseHud(HudSourceFor(sModel));
    if (!sHud.tried) {
      sHud.tried = true;
      sHud.ok = LoadHud();
    }
    if (sHud.ok) {
      UseTrims();
      DrawHud(mgr, t, mode, threat);
      sHudShown = true;
      setup();
    }
  }
  if (face != nullptr && t.face) {
    const float kh = 1.587f * t.faceD * t.faceScale, kv = 1.735f * t.faceD * t.faceScale;
    const CTransform4f place =
        helmetXf * CTransform4f::Translate(CVector3f(t.faceX / (t.scale > 0.f ? t.scale : 1.f), t.faceD, t.faceZ));
    const CTransform4f shape =
        CTransform4f::Scale(kh, kv, kv) * CTransform4f::Translate(CVector3f(0.f, 1.060f, -0.0167f));
    DrawCut(t.splitFace, [&] { face->PortDrawInHelmet(mgr, place, shape, t.faceTest); });
    sDrewFace = true;
    setup();
  }
  CGX::SetBlendMode(GX_BM_BLEND, GX_BL_ONE, GX_BL_ONE, GX_LO_CLEAR);
  CGX::SetZMode(true, GX_LEQUAL, false);
  const float glassLevel = t.glass * GlassGlowLevel(t, GlowClock());
  for (size_t m = 0; m < sMaterials.size(); ++m) {
    const Material& mat = sMaterials[m];
    if (!mat.emit.ok) {
      continue;
    }
    const float* tint = mat.light && !t.lightsFollowMode && !metroidRed ? kCyan : mode;
    const float k = mat.glass ? glassLevel : t.emit;
    const uint32_t colour = Pack(tint[0] * k, tint[1] * k, tint[2] * k, 1.f);
    DrawCut(!mat.glass || t.splitGlass, [&] { DrawMaterial(mat, mat.emit, colour); });
  }
  sCut.on = false;

  static bool sLogged = false;
  if (!sLogged) {
    sLogged = true;
    PortLog::Write("[helm] drawn: %zu triangles, scale %.2f, offset (%.3f, %.3f, %.3f) m, %.2f units/m, %s (head-locked "
                   "scales undone: xy %.3f, depth %.3f); HUD %s\n",
                   sTriangles, t.scale, t.x, t.y, t.z, upm, immersive ? "headset" : "flat window", headScaleXY,
                   headScaleDepth, t.hudDistance > 0.f ? "on a sphere" : "on the glass");
  }
  CGraphics::SetModelMatrix(CTransform4f::Identity());
  CGraphics::SetCullMode(savedCull);
  CGraphics::SetDepthRange(depthNear, depthFar);
  CGraphics::SetProjectionState(savedProjection);
  CGraphics::SetViewPointMatrix(savedView);
}

}
