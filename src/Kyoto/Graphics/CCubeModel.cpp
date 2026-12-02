#include "Kyoto/Graphics/CCubeModel.hpp"
#ifdef TARGET_PC
#include "port_pause_lighting.h"
#endif
#include "port_env.h"
#include "Kyoto/Basics/CBasics.hpp"
#include <cstring>
#include <stdexcept>
#include <string>

#include "Kyoto/Graphics/CCubeSurface.hpp"
#include "Kyoto/Graphics/CGX.hpp"
#include "Kyoto/Graphics/CGX_Impl.hpp"
#include "Kyoto/Graphics/CGraphics.hpp"
#include "MetaRender/CCubeRenderer.hpp"
#include "dolphin/gx/GXVert.h"
#ifdef TARGET_PC
#include <dolphin/gx/GXExtra.h>
#include "port_debug.h"
#include "port_icy_assets.h"
#include "port_beam_colours.h"
#include "port_pbr_record.h"
#include "port_room_env.h"
#include "port_visor_mesh.h"
#include <algorithm>
#include <aurora/pbr_kind.hpp>
#include <cassert>
#include <cmath>
#include <vector>
#endif

static bool sDrawingOccluders = false;
static bool sDrawingWireframe = false;
static bool sPortBindPose = false;
static float sPortProbePos[3];
static PortRoomEnv::Selection sPortCameraEnv;
static bool sPortCameraCube = false;
static struct {
  const CCubeModel* model = nullptr;
  int beam = -1;
  uint64_t mask = 0;
  bool own = false;
  float rows[2][3][3] = {};
  uint64_t masks[2] = {0, 0};
} sPortBeamGlow;
bool CCubeModel::sUsingPackedLightmaps = false;

inline uint GetMaterialOffset(const uchar* materialData, const int idx) {
  materialData += (idx * 4);
  return CBasics::SwapBytes(*reinterpret_cast< const uint* >(materialData - 4));
}

CCubeModel::CCubeModel(rstl::vector< void* >* surfaces,
                       rstl::vector< TCachedToken< CTexture > >* textures, const void* materialData,
                       const void* positions, const void* normals, const void* colors,
                       const void* uvs, const void* compressedUvs, const CAABox& bounds,
                       const uchar visorFlags, const bool texturesLoaded, const uint idx,
                       const uint positionsSize, const uint normalsSize, const uint colorsSize,
                       const uint texCoordsSize, const uint packedTexCoordsSize)
: x0_instance(*surfaces, materialData, positions, normals, colors, uvs, compressedUvs,
              positionsSize, normalsSize, colorsSize, texCoordsSize, packedTexCoordsSize)
, x1c_textures(textures)
, x20_bounds(bounds)
, x38_firstUnsorted(nullptr)
, x3c_firstSorted(nullptr)
, x40_24_loadTextures(static_cast< uchar >(!texturesLoaded))
, x40_25_visible(false)
, x41_visorFlags(visorFlags)
, x44_idx(idx) {
  rstl::vector< void* >& surf = x0_instance.Surfaces();
  for (AUTO(it, surf.begin()); it != surf.end(); ++it) {
    CCubeSurface::SSurfaceData* data = static_cast< CCubeSurface::SSurfaceData* >(*it);
    data->mParent = this;
  }

  for (int i = surf.size(); i > 0; i--) {
    void*& data = surf[i - 1];
    uint materialIndex = static_cast< CCubeSurface::SSurfaceData* >(data)->mMaterialIndex;
    if (GetMaterialByIndex(materialIndex).IsFlagSet(kStateFlag_DepthSorting)) {
      static_cast< CCubeSurface::SSurfaceData* >(data)->mNextSurface = x3c_firstSorted.x0_rawdata;
      x3c_firstSorted.x0_rawdata = static_cast< uchar* >(data);
    } else {
      static_cast< CCubeSurface::SSurfaceData* >(data)->mNextSurface = x38_firstUnsorted.x0_rawdata;
      x38_firstUnsorted.x0_rawdata = static_cast< uchar* >(data);
    }
  }
}

void CCubeModel::MakeTexturesFromMats(const void* data,
                                      rstl::vector< TCachedToken< CTexture > >& textures,
                                      IObjectStore& store, const bool cache) {
  const uint* textureIds = static_cast< const uint* >(data);
  const uint textureCount = CBasics::SwapBytes(*static_cast< const int* >(data));
  textureIds++;
  textures.reserve(textureCount);

  for (int i = 0; i < textureCount; i++) {
    textures.push_back(store.GetObj(SObjectTag('TXTR', CBasics::SwapBytes(*textureIds))));
    if (!cache) {
      textures.back().ForceCache();
    }
    ++textureIds;
  }
}

void CCubeModel::SetStaticArraysCurrent() const {
  CGX::SetArray(GX_VA_CLR0, x0_instance.GetColorPointer(), x0_instance.GetColorSize(),
                sizeof(CColor));
  const void* packed = x0_instance.GetPackedTCPointer();
  const void* unpacked = x0_instance.GetTCPointer();
  if (!packed) {
    sUsingPackedLightmaps = false;
  }

  if (sUsingPackedLightmaps) {
    CGX::SetArray(GX_VA_TEX0, packed, x0_instance.GetPackedTCSize(), sizeof(ushort) * 2);
  } else {
    CGX::SetArray(GX_VA_TEX0, unpacked, x0_instance.GetTCSize(), sizeof(CVector2f));
  }

  if (unpacked) {
    for (int i = 1; i <= GX_VA_TEX7 - GX_VA_TEX0; ++i) {
      CGX::SetArray(static_cast< GXAttr >(i + GX_VA_TEX0), unpacked, x0_instance.GetTCSize(),
                    sizeof(CVector2f));
    }
  }

  CCubeMaterial::KillCachedViewDepState();
}

void CCubeModel::SetArraysCurrent() const {
#ifdef TARGET_PC
  mPortOwnArrays = true;
#endif
  CGX::SetArray(GX_VA_POS, x0_instance.GetVertexPointer(), x0_instance.GetVertexSize(),
                sizeof(CVector3f));
  sPortBindPose = false;
  CGX::ClearArray(GX_VA_TEX7);
  const int stride = HasNbtNormals()          ? sizeof(float) * 3 * NormalVecs()
                     : (x41_visorFlags & 1) ? sizeof(short) * 3
                                            : sizeof(CVector3f);
  CGX::SetArray(GX_VA_NRM, x0_instance.GetNormalPointer(), x0_instance.GetNormalSize(), stride);
  SetStaticArraysCurrent();
}

void CCubeModel::SetSkinningArraysCurrent(const float* positions, const float* normals) const {
  if (positions == x0_instance.GetVertexPointer()) {
    SetArraysCurrent();
    return;
  }
#ifdef TARGET_PC
  mPortOwnArrays = false;
#endif
  CGX::ClearArray(GX_VA_POS);
  CGX::ClearArray(GX_VA_NRM);
  CGraphics::sRenderState.SetVtxState(positions, normals,
                                      static_cast< const uint* >(x0_instance.GetColorPointer()));
  SetStaticArraysCurrent();
  sPortBindPose = true;
  CGX::SetArray(GX_VA_TEX7, x0_instance.GetVertexPointer(), x0_instance.GetVertexSize(), sizeof(CVector3f));
}

void CCubeModel::SetUsingPackedLightmaps(const bool use) const {
  sUsingPackedLightmaps = use;
  if (sUsingPackedLightmaps) {
    CGX::SetArray(GX_VA_TEX0, x0_instance.GetPackedTCPointer(), x0_instance.GetPackedTCSize(),
                  sizeof(ushort) * 2);
  } else {
    CGX::SetArray(GX_VA_TEX0, x0_instance.GetTCPointer(), x0_instance.GetTCSize(),
                  sizeof(CVector2f));
  }
}

CCubeMaterial CCubeModel::GetMaterialByIndex(const int idx) const {
  uint materialCount = 0;
  uint materialOffset = 0;
  const uchar* materialData = static_cast< const uchar* >(x0_instance.GetMaterialPointer()) +
                              (x1c_textures->size() + 1) * 4;
  materialCount = *reinterpret_cast< const uint* >(materialData++);
  materialCount = CBasics::SwapBytes(materialCount);
  if (idx < 0 || static_cast<uint>(idx) >= materialCount) {
    throw std::runtime_error("Surface material index " + std::to_string(idx) +
                             " exceeds material count " + std::to_string(materialCount));
  }
  materialData++;
  materialData++;
  materialData++;
  if (idx != 0) {
    materialOffset = GetMaterialOffset(materialData, idx);
  }

  materialData += (materialCount * 4);
  materialData += materialOffset;
  return CCubeMaterial(materialData);
}

#ifdef TARGET_PC
int CCubeModel::PortReadPBRMaterial(const int idx, f32 values[19], uint* wrap,
                                    f32 lightScale[2], uint* cube, f32* shield) const {
  const uchar* table = static_cast< const uchar* >(x0_instance.GetMaterialPointer()) +
                       (x1c_textures->size() + 1) * 4;
  const uint count = CBasics::SwapBytes(*reinterpret_cast< const uint* >(table));
  table += 4;
  const uint begin = idx != 0 ? GetMaterialOffset(table, idx) : 0;
  const uint end = GetMaterialOffset(table, idx + 1);
  uint32_t wrapWord;
  uint32_t cubeId;
  const int floats = PortPbrRecord::Read(table + count * 4 + end, end - begin, values, &wrapWord,
                                         lightScale, &cubeId, shield);
  if (wrap != nullptr) {
    *wrap = wrapWord;
  }
  if (cube != nullptr) {
    *cube = cubeId;
  }
  return floats;
}

int CCubeModel::PortLightmapSlot(const int idx) const {
  const uchar* table = static_cast< const uchar* >(x0_instance.GetMaterialPointer()) +
                       (x1c_textures->size() + 1) * 4;
  const uint count = CBasics::SwapBytes(*reinterpret_cast< const uint* >(table));
  table += 4;
  const uint begin = idx != 0 ? GetMaterialOffset(table, idx) : 0;
  const uint end = GetMaterialOffset(table, idx + 1);
  return PortPbrRecord::LightmapSlot(table + count * 4 + end, end - begin);
}

uint CCubeModel::PortMaterialCount() const {
  const uchar* table = static_cast< const uchar* >(x0_instance.GetMaterialPointer()) +
                       (x1c_textures->size() + 1) * 4;
  return CBasics::SwapBytes(*reinterpret_cast< const uint* >(table));
}

namespace {
struct SPortPBROverride {
  const CCubeModel* model;
  int material;
  int field;
  f32 value;
};
std::vector< SPortPBROverride > sPortPBROverrides;
bool sPortGlows = false;
f32 sPortGlow[3];
int sPortKindSlot = -1;
f32 sPortKindValue = 0.f;
bool sPortSky = false;
f32 sPortSkyGain[3];
f32 sPortChargeShell = 0.f;
f32 sPortGunHeat = 0.f;
bool sPortGunHeatOn = false;
struct SPortIcy {
  bool active;
  f32 dir[3];
  f32 t;
  f32 darkening;
};
SPortIcy sPortIcy = {false, {0.f, 0.f, 0.f}, 0.f, 1.f};
bool sPortIcyTexInit = false;
GXTexObj sPortIcyTex[PortIcy::kCount];

bool PortIcyTextures() {
  const PortIcy::Assets* assets = PortIcy::Get();
  if (assets == nullptr) {
    return false;
  }
  if (!sPortIcyTexInit) {
    for (int i = 0; i < PortIcy::kCount; ++i) {
      const PortIcy::Image& img = assets->image[i];
      if (img.width == 0 || img.height == 0 || img.mips == 0 || img.rgba.empty()) {
        return false;
      }
      GXInitTexObj(&sPortIcyTex[i], const_cast< uint8_t* >(img.rgba.data()), u16(img.width), u16(img.height),
                   static_cast< GXTexFmt >(GX_TF_RGBA8_PC), GX_REPEAT, GX_REPEAT, img.mips > 1 ? GX_TRUE : GX_FALSE);
      GXInitTexObjLOD(&sPortIcyTex[i], img.mips > 1 ? GX_LIN_MIP_LIN : GX_LINEAR, GX_LINEAR, 0.f,
                      float(img.mips - 1), 0.f, GX_FALSE, GX_FALSE, GX_ANISO_1);
    }
    sPortIcyTexInit = true;
  }
  return true;
}

void PortSetIcyMaterial(const f32 viewToWorld[3][3], const CTransform4f& view) {
  const PortIcy::Assets* assets = PortIcy::Get();
  f32 shield[8][4] = {};
  const f32 k = std::min(1.f, sPortIcy.t / 0.15f);
  shield[0][0] = 0.1f * k;
  shield[0][1] = 0.2f * k;
  shield[0][2] = 2.f;
  const f32 len = std::sqrt(sPortIcy.dir[0] * sPortIcy.dir[0] + sPortIcy.dir[1] * sPortIcy.dir[1] +
                            sPortIcy.dir[2] * sPortIcy.dir[2]);
  if (len > 1.1920929e-7f) {
    shield[1][0] = -sPortIcy.dir[0] / len;
    shield[1][1] = sPortIcy.dir[2] / len;
    shield[1][2] = sPortIcy.dir[1] / len;
  }
  for (int i = 0; i < 4; ++i) {
    shield[2][i] = assets->vector[PortIcy::kCch0][i];
    shield[3][i] = assets->vector[PortIcy::kCch1][i];
  }
  const f32 eye[3] = {view.Get03(), view.Get13(), view.Get23()};
  for (int row = 0; row < 3; ++row) {
    for (int col = 0; col < 3; ++col) {
      shield[4 + row][col] = viewToWorld[row][col];
    }
    shield[4 + row][3] = eye[row];
  }
  shield[7][0] = assets->image[PortIcy::kColor].srgb ? 1.f : 0.f;
  shield[7][1] = sPortIcy.darkening;
  GXSetPBRShield(shield);
  f32 values[19] = {};
  values[13] = 47.f;
  const f32 up[3] = {view.Get20(), view.Get22(), -view.Get21()};
  GXSetPBRMaterial(values, values + 3, values[6], values[7], values + 8, values + 13, up,
                   PortRoomEnv::GlowGain(false));
  GXSetPBRLightScale(1.f, 1.f, 1.f, GX_FALSE);
}
struct SPortThermalOverride {
  bool on;
  f32 x;
  f32 y;
};
SPortThermalOverride sPortThermalOverride = {false, 0.f, 0.f};
f32 sPortIceShellIint = 10.f;
f32 sPortDisintegration = 0.f;
int sPortActiveVisor = 0;
int sPortThermalPass = PortVisorMesh::kTP_None;
unsigned sPortThermalSkipped = 0;
unsigned sPortThermalHotDropped = 0;
unsigned sPortVisorSkipped = 0;
unsigned sPortShadowSkipped = 0;

struct SPortVisorGuard {
  bool restore = false;
  bool Skip(const CCubeSurface& surface) {
    const uint word = surface.PortVisorWord();
    if (PortVisorMesh::SkipsThermal(word, sPortThermalPass)) {
      if (sPortThermalPass == PortVisorMesh::kTP_Cold) {
        ++sPortThermalSkipped;
      }
      return true;
    }
    if (word == 0) {
      return false;
    }
    if (PortVisorMesh::SkipsVisor(word, sPortActiveVisor)) {
      ++sPortVisorSkipped;
      return true;
    }
    if (PortVisorMesh::SkipsShadow(word)) {
      const u8 mode = GXPortGetShadowCasterMode();
      if (mode == 2) {
        ++sPortShadowSkipped;
        return true;
      }
      if (mode == 1) {
        ++sPortShadowSkipped;
        GXPortSetShadowCaster(false);
        restore = true;
      }
    }
    return false;
  }
  ~SPortVisorGuard() {
    if (restore) {
      GXPortSetShadowCaster(true);
    }
  }
};
}

void CCubeModel::PortSetActiveVisor(const int visor) { sPortActiveVisor = visor; }

void CCubeModel::PortSetThermalPass(const int pass) { sPortThermalPass = pass; }

void CCubeModel::PortTakeVisorSkipCounts(unsigned& visor, unsigned& shadow) {
  visor = sPortVisorSkipped;
  shadow = sPortShadowSkipped;
  sPortVisorSkipped = 0;
  sPortShadowSkipped = 0;
}

void CCubeModel::PortTakeThermalSkipCounts(unsigned& cold, unsigned& hotDropped) {
  cold = sPortThermalSkipped;
  hotDropped = sPortThermalHotDropped;
  sPortThermalSkipped = 0;
  sPortThermalHotDropped = 0;
}

void CCubeModel::PortSetChargeShell(const f32 amount) { sPortChargeShell = amount; }

void CCubeModel::PortSetGunHeat(const f32 level) { sPortGunHeat = level; }

void CCubeModel::PortApplyGunHeat(const bool on) { sPortGunHeatOn = on; }

void CCubeModel::PortSetIcy(const bool active, const f32 dirGC[3], const f32 t, const f32 darkening) {
  sPortIcy.active = active;
  if (active) {
    sPortIcy.dir[0] = dirGC[0];
    sPortIcy.dir[1] = dirGC[1];
    sPortIcy.dir[2] = dirGC[2];
    sPortIcy.t = t;
    sPortIcy.darkening = darkening;
  }
}

void CCubeModel::PortSetIceShellIint(const f32 iint) { sPortIceShellIint = iint; }

void CCubeModel::PortSetDisintegration(const f32 amount) { sPortDisintegration = amount; }

void CCubeModel::PortSetSky(const f32* rgb) {
  sPortSky = rgb != nullptr;
  if (rgb != nullptr) {
    std::copy(rgb, rgb + 3, sPortSkyGain);
  }
}

void CCubeModel::PortSetGlow(const f32* rgb) {
  sPortGlows = rgb != nullptr;
  if (rgb == nullptr) {
    return;
  }
  for (int i = 0; i < 3; ++i) {
    sPortGlow[i] = rgb[i];
  }
}

void CCubeModel::PortSetKindParam(const int slot, const f32 value) {
  sPortKindSlot = slot >= 0 && slot < 4 ? slot : -1;
  sPortKindValue = value;
}

void CCubeModel::PortOverridePBR(const CCubeModel* model, const int material, const int field,
                                 const f32 value) {
  if (model == nullptr || field < 0 || field >= 19) {
    return;
  }
  for (SPortPBROverride& entry : sPortPBROverrides) {
    if (entry.model == model && entry.material == material && entry.field == field) {
      entry.value = value;
      return;
    }
  }
  const SPortPBROverride entry = {model, material, field, value};
  sPortPBROverrides.push_back(entry);
}

void CCubeModel::PortClearPBROverrides() { sPortPBROverrides.clear(); }

namespace {
constexpr size_t kPortDrawHistory = 8;
bool sPortDrawLog = false;
bool sPortDrawIds = false;
bool sPortDrawNumbering = false;
uint sPortDrawSerial = 0;
uint sPortDrawFrame = 0;
std::vector< CCubeModel::PortDraw > sPortDraws;
std::vector< std::vector< CCubeModel::PortDraw > > sPortHistory;
}

void CCubeModel::PortSetDrawLog(const bool on) {
  sPortDrawLog = on;
  sPortDrawNumbering = sPortDrawLog || sPortDrawIds;
  GXPortDrawLog(on ? GX_TRUE : GX_FALSE);
  if (!on) {
    sPortDraws.clear();
    sPortHistory.clear();
  }
}

void CCubeModel::PortSetDrawIds(const bool on) {
  sPortDrawIds = on;
  sPortDrawNumbering = sPortDrawLog || sPortDrawIds;
  GXPortDrawLog(sPortDrawNumbering ? GX_TRUE : GX_FALSE);
}

bool CCubeModel::PortDrawLogOn() { return sPortDrawNumbering; }

bool CCubeModel::PortFindDraw(const uint serial, PortDraw& out) {
  const auto find = [serial, &out](const std::vector< PortDraw >& frame) {
    const auto it = std::lower_bound(frame.begin(), frame.end(), serial,
                                     [](const PortDraw& draw, const uint s) { return draw.serial < s; });
    if (it != frame.end() && it->serial == serial) {
      out = *it;
      return true;
    }
    return false;
  };
  if (find(sPortDraws)) {
    return true;
  }
  for (auto frame = sPortHistory.rbegin(); frame != sPortHistory.rend(); ++frame) {
    if (find(*frame)) {
      return true;
    }
  }
  return false;
}

void CCubeModel::PortLastFrameDraws(std::vector< PortDraw >& out) {
  out = sPortHistory.empty() ? std::vector< PortDraw >() : sPortHistory.back();
}

const CCubeModel* CCubeModel::PortFindModel(const uint asset) {
  for (const PortDraw& draw : sPortDraws) {
    if (draw.asset == asset) {
      return draw.model;
    }
  }
  if (!sPortHistory.empty()) {
    for (const PortDraw& draw : sPortHistory.back()) {
      if (draw.asset == asset) {
        return draw.model;
      }
    }
  }
  return nullptr;
}

const char* CCubeModel::PortRecordTag(const int floats, const uint wrap, const bool scaled, const uint cube) {
  const bool wraps = wrap != 0x55555555;
  return cube != 0                ? "PBR7"
         : scaled                 ? "PBR6"
         : wraps && floats == 0   ? "WRAP"
         : wraps                  ? "PBR5"
         : floats == 19           ? "PBR4"
         : floats == 13           ? "PBR3"
         : floats == 8            ? "PBR2"
         : floats == 6            ? "PBRM"
                                  : "none";
}

uint CCubeModel::PortBeginDraw(const CCubeSurface& surface, const bool pbr) const {
  const uint frame = CGraphics::GetFrameCounter();
  if (frame != sPortDrawFrame) {
    sPortDrawFrame = frame;
    sPortHistory.push_back(std::move(sPortDraws));
    sPortDraws.clear();
    if (sPortHistory.size() > kPortDrawHistory) {
      sPortHistory.erase(sPortHistory.begin());
    }
  }
  sPortDrawSerial = sPortDrawSerial >= 0xFFFFFF ? 1 : sPortDrawSerial + 1;
  PortDraw draw{};
  draw.serial = sPortDrawSerial;
  draw.model = this;
  draw.asset = PortAssetId();
  draw.modelIndex = static_cast< uint >(x44_idx);
  draw.material = surface.GetMaterialIndex();
  uint place = 0;
  for (const CCubeSurface* list : {&x38_firstUnsorted, &x3c_firstSorted}) {
    for (CCubeSurface at = *list; at.IsValid(); at = at.GetNextSurface(), ++place) {
      if (at.x0_rawdata == surface.x0_rawdata) {
        draw.surface = place;
        goto found;
      }
    }
  }
found:
  draw.flags = GetMaterialByIndex(draw.material).GetFlags();
  uint cube = 0;
  float lightScale[2];
  draw.floats = PortReadPBRMaterial(static_cast< int >(draw.material), draw.values, &draw.wrap, lightScale, &cube);
  draw.scaled = lightScale[0] != 1.f || lightScale[1] != 1.f;
  draw.cube = cube;
  draw.mode = static_cast< uint >(draw.values[7] + 0.5f);
  draw.kind = draw.values[13];
  draw.pbr = pbr;
  sPortDraws.push_back(draw);
  GXPortSetDrawSerial(draw.serial);
  return draw.serial;
}

void CCubeModel::PortSetFallbackGlow(const CCubeMaterial& material, const int idx,
                                     const bool frameExposed) const {
  f32 values[19];
  PortReadPBRMaterial(idx, values);
  const int mode = int(values[7] + 0.5f);
  const uint want = (mode & 8) != 0 ? 2 : 1;
  if ((mode & 32) == 0 || material.PortKonstCount() != want) {
    return;
  }
  const f32 gain = PortRoomEnv::GlowGain(frameExposed) * (frameExposed ? 1.f : PortRoomEnv::GlowScale());
  GXColor color{0, 0, 0, 255};
  u8* channels[3] = {&color.r, &color.g, &color.b};
  for (int i = 0; i < 3; ++i) {
    const f32 linear = std::clamp(values[i] * gain, 0.f, 1.f);
    *channels[i] = static_cast< u8 >(std::pow(linear, 1.f / 2.2f) * 255.f + 0.5f);
  }
  CGX::SetTevKColor(static_cast< GXTevKColorID >(want - 1), color);
}

f32 CCubeModel::PortSetPBRMaterial(const int idx, const f32 fade, const bool fadeReplaces,
                                   const bool frameExposed, uint* cube, const CModelFlags* drawFlags) const {
  f32 values[19];
  f32 lightScale[2];
  f32 shield[32];
  PortReadPBRMaterial(idx, values, nullptr, lightScale, cube, shield);
  const f32 kind = values[13];
  const aurora::PbrKind pk = aurora::PbrKindOf(kind);
  if (pk == aurora::PbrKind::RouteHologram && drawFlags) {
    const auto trans = drawFlags->GetTrans();
    if (trans == CModelFlags::kT_One || trans == CModelFlags::kT_Blend || trans == CModelFlags::kT_Additive) {
      const CColor& color = drawFlags->GetColorRef();
      shield[28] = color.GetRed();
      shield[29] = color.GetGreen();
      shield[30] = color.GetBlue();
      shield[31] = color.GetAlpha();
    }
  }
  if (sPortGlows) {
    values[0] = sPortGlow[0];
    values[1] = sPortGlow[1];
    values[2] = sPortGlow[2];
  }
  const int mode = int(values[7] + 0.5f);
  if ((mode & (32 | 64)) != 0) {
    const f32 gain = PortRoomEnv::GlowGain(frameExposed);
    if ((mode & 32) != 0) {
      for (int i = 0; i < 3; ++i) {
        values[i] *= gain;
      }
    }
    if ((mode & 64) != 0) {
      values[14] *= gain;
    }
    values[7] = f32(mode & ~(32 | 64));
  }
  if ((mode & 131072) != 0) {
    const f32 gain = PortRoomEnv::UnlitGain(frameExposed);
    values[3] = values[4] = values[5] = gain;
  }
  if (sPortSky) {
    values[3] = sPortSkyGain[0];
    values[4] = sPortSkyGain[1];
    values[5] = sPortSkyGain[2];
    values[7] = f32((int(values[7] + 0.5f) & 15) | 17);
  }
  if (pk == aurora::PbrKind::FrozenShell) {
    values[15] = sPortChargeShell;
    const f32 pulse = sPortIceShellIint / 10.f;
    values[0] *= pulse;
    values[1] *= pulse;
    values[2] *= pulse;
  }
  if (pk == aurora::PbrKind::ThermalHeatMask && sPortGunHeatOn) {
    shield[5] = sPortGunHeat;
  }
  for (const SPortPBROverride& entry : sPortPBROverrides) {
    if (entry.model == this && entry.material == idx) {
      values[entry.field] = entry.value;
    }
  }
  PortApplyKindParam(sPortKindSlot, sPortKindValue, values);
  if ((values[13] > 4.5f && values[13] < 7.5f) || (values[13] > 8.5f && values[13] < 9.5f) ||
      (values[13] > 10.5f && values[13] < 11.5f) || (values[13] > 13.5f && values[13] < 15.5f) || (values[13] > 17.5f && values[13] < 18.5f) ||
      (values[13] > 20.5f && values[13] < 22.5f) || (values[13] > 28.5f && values[13] < 29.5f) ||
       (values[13] > 31.5f && values[13] < 32.5f) || (values[13] > 42.5f && values[13] < 46.5f) ||
      (values[13] > 47.5f && values[13] < 49.5f)) {
    values[15] *= ((values[13] > 20.5f && values[13] < 22.5f) || (values[13] > 31.5f && values[13] < 32.5f))
                      ? CGraphics::GetSimTime()
                      : CGraphics::GetSecondsMod900();
  }
  const CTransform4f& view = CGraphics::GetViewMatrix();
  if (pk == aurora::PbrKind::Pickup || pk == aurora::PbrKind::Hologram) {
    shield[16] = view.Get00();
    shield[17] = view.Get02();
    shield[18] = -view.Get01();
    shield[19] = view.Get03();
    shield[20] = view.Get10();
    shield[21] = view.Get12();
    shield[22] = -view.Get11();
    shield[23] = view.Get13();
  }
  if (pk == aurora::PbrKind::SkyFlow) {
    const f32 k = values[16];
    const f32 sa = -std::sin(values[17]);
    const f32 ca = std::cos(values[17]);
    values[16] = k * (sa * view.Get00() + ca * view.Get10());
    values[17] = k * (sa * view.Get02() + ca * view.Get12());
    values[18] = -k * (sa * view.Get01() + ca * view.Get11());
  }
  if (pk == aurora::PbrKind::EnergyField || pk == aurora::PbrKind::RouteHologram) {
    shield[16] = -view.Get00();
    shield[17] = -view.Get02();
    shield[18] = view.Get01();
    shield[19] = -view.Get03();
    shield[20] = view.Get20();
    shield[21] = view.Get22();
    shield[22] = -view.Get21();
    shield[23] = view.Get23();
  }
  if (pk == aurora::PbrKind::PhazonVeins) {
    shield[31] = sPortDisintegration;
  }
  sPortCameraCube = false;
  if (pk == aurora::PbrKind::HoloGlassB || pk == aurora::PbrKind::SimpleGlass) {
    const CTransform4f& model = CGraphics::GetModelMatrix();
    const f32 sum = model.Get03() + model.Get13() + model.Get23();
    if (pk == aurora::PbrKind::HoloGlassB && shield[21] > 0.5f) {
      shield[16] = (sum * shield[19]) * 0.33f;
      shield[17] = CGraphics::GetProjectionState().GetNear();
      sPortCameraCube = CCubeMaterial::sPortPBRProbeMode != 0 && !CCubeMaterial::sPortCapturingProbe &&
                        PortRoomEnv::CameraProbe(sPortProbePos, sPortCameraEnv) == PortRoomEnv::CameraCube::Probe &&
                        sPortCameraEnv.cube != 0;
      shield[27] = sPortCameraCube ? 1.f : 0.f;
    } else {
      shield[16] = sum * 0.33f;
    }
  }
  bool wind = false;
  if ((int(values[7] + 0.5f) & 32768) != 0) {
    wind = true;
    const CTransform4f& m = CGraphics::GetModelMatrix();
    const f32 a00 = m.Get00(), a01 = m.Get01(), a02 = m.Get02();
    const f32 a10 = m.Get10(), a11 = m.Get11(), a12 = m.Get12();
    const f32 a20 = m.Get20(), a21 = m.Get21(), a22 = m.Get22();
    const f32 c00 = a11 * a22 - a12 * a21, c01 = a12 * a20 - a10 * a22, c02 = a10 * a21 - a11 * a20;
    const f32 det = a00 * c00 + a01 * c01 + a02 * c02;
    const f32 id = std::fabs(det) > 1e-12f ? 1.f / det : 0.f;
    const f32 v1[3] = {shield[0], shield[1], shield[2]};
    const f32 v2[3] = {shield[3], shield[4], shield[5]};
    const f32 rate = shield[6], b = shield[7], c = shield[8];
    constexpr f32 kStrength = 0.3f;
    constexpr f32 kDir[3] = {0.f, 0.f, -1.f};
    f32 rows[32] = {};
    for (int i = 0; i < 3; ++i) {
      rows[i] = kDir[i] * ((1.f - b) * kStrength);
      rows[4 + i] = v1[i];
      rows[8 + i] = v2[i];
      rows[12 + i] = b + (1.f - b) * (std::fabs(kDir[i]) * 0.75f + 0.25f);
    }
    rows[3] = 0.5f * kStrength + b * (c - 0.5f * kStrength);
    rows[7] = rate * CGraphics::GetSimTime();
    rows[16] = c00 * id;
    rows[17] = (a02 * a21 - a01 * a22) * id;
    rows[18] = (a01 * a12 - a02 * a11) * id;
    rows[19] = m.Get03();
    rows[20] = c01 * id;
    rows[21] = (a00 * a22 - a02 * a20) * id;
    rows[22] = (a02 * a10 - a00 * a12) * id;
    rows[23] = m.Get13();
    rows[24] = c02 * id;
    rows[25] = (a01 * a20 - a00 * a21) * id;
    rows[26] = (a00 * a11 - a01 * a10) * id;
    rows[27] = m.Get23();
    std::memcpy(shield, rows, sizeof(shield));
  }
  GXSetPBRShield(wind || aurora::IsShieldKind(pk) ? reinterpret_cast< const f32(*)[4] >(shield) : nullptr);
  const f32 up[3] = {view.Get20(), view.Get22(), -view.Get21()};
  GXSetPBRMaterial(values, values + 3, values[6], values[7], values + 8, values + 13, up,
                   PortRoomEnv::GlowGain(frameExposed));
  GXSetPBRLightScale(lightScale[0], lightScale[1], pk == aurora::PbrKind::RouteHologram ? 1.f : fade,
                     pk == aurora::PbrKind::RouteHologram ? GX_FALSE : fadeReplaces ? GX_TRUE : GX_FALSE);
  return kind;
}

namespace {
struct SPortGlassCopy {
  bool valid;
  u32 serial;
  int frame;
  int left, top, width, height;
  bool mips;
};
SPortGlassCopy sPortGlassCopy = {false, 0, 0, 0, 0, 0, 0, false};
SPortGlassCopy sPortGlassPerfCopy = {false, 0, 0, 0, 0, 0, 0, false};
u8 sPortGlassPerfDest;
bool sPortInventoryActive = false;
CCubeModel::PortInventoryPass sPortInventoryPass = {false, {1.f, 1.f, 1.f, 1.f}, 0.f, 1.f};
bool sPortParticleDiffuseSet = false;
f32 sPortParticleDiffuse[3] = {1.f, 1.f, 1.f};
}

void CCubeModel::PortSetParticleDiffuse(const float* rgb) {
  sPortParticleDiffuseSet = rgb != nullptr;
  if (rgb != nullptr) {
    sPortParticleDiffuse[0] = rgb[0];
    sPortParticleDiffuse[1] = rgb[1];
    sPortParticleDiffuse[2] = rgb[2];
  }
}

CCubeModel::PortInventoryScope::PortInventoryScope(const PortInventoryPass& pass) {
  assert(!sPortInventoryActive && "PortInventoryScope does not nest");
  sPortInventoryActive = true;
  sPortInventoryPass = pass;
}

CCubeModel::PortInventoryScope::~PortInventoryScope() {
  sPortInventoryActive = false;
  GXSetPBRModelModulation(nullptr, nullptr, 1.f);
}
#endif

void CCubeModel::DrawSurface(const CCubeSurface& surface, const CModelFlags& modelFlags) const {
#ifdef TARGET_PC
  SPortVisorGuard visorGuard;
  if (!sPortInventoryActive && visorGuard.Skip(surface)) {
    return;
  }
#endif
  const CCubeMaterial material = GetMaterialByIndex(surface.GetMaterialIndex());
  if (material.IsFlagSet(kStateFlag_ShadowOccluderMesh) && !sDrawingOccluders) {
    return;
  }

#ifdef TARGET_PC
  const CModelFlags opaqueFlags(CModelFlags::kT_Opaque, static_cast< uchar >(modelFlags.GetShaderSet()),
                                static_cast< CModelFlags::EFlags >(modelFlags.GetOtherFlags()),
                                modelFlags.GetColorRef());
  f32 portKind = -1.f;
  if (material.IsFlagSet(kStateFlag_PortPBR)) {
    f32 values[19];
    PortReadPBRMaterial(static_cast< int >(surface.GetMaterialIndex()), values, nullptr, nullptr, nullptr);
    portKind = values[13];
  }
  const EPortInventoryDraw inventoryDraw =
      PortInventoryDraw(sPortInventoryActive, sPortInventoryPass, portKind, modelFlags.GetTrans(),
                        CCubeMaterial::PortPBRAllowed(opaqueFlags), CCubeMaterial::PortScreenCopyUsed());
  const bool outside = inventoryDraw == kPID_Outside;
  const bool inventory = inventoryDraw == kPID_Pbr;
  const CColor& tint = modelFlags.GetColorRef();
  const CModelFlags::ETrans trans = modelFlags.GetTrans();
  const bool tintWhite = tint.GetRedu8() == 0xFF && tint.GetGreenu8() == 0xFF && tint.GetBlueu8() == 0xFF;
  const bool pbrOutside = outside && material.IsFlagSet(kStateFlag_PortPBR) && CCubeMaterial::PortPBRAllowed(opaqueFlags);
  const bool tintKind = (portKind > -0.5f && portKind < 0.5f) || (portKind > 2.5f && portKind < 3.5f) ||
                        (portKind > 7.5f && portKind < 8.5f) ||
                        (portKind == 45.f && (trans == CModelFlags::kT_One || trans == CModelFlags::kT_Blend ||
                                              trans == CModelFlags::kT_Additive));
  const bool tintable = pbrOutside && tintKind &&
                        (!CCubeRenderer::That()->GetThermal() || CCubeMaterial::sPortPBRThermal == CCubeMaterial::kPT_Scene);
  const bool tintOpaque =
      tintable && (trans == CModelFlags::kT_One || trans == CModelFlags::kT_Two || trans == CModelFlags::kT_Three);
  const bool pbrBlend = (pbrOutside && trans == CModelFlags::kT_Blend && tintWhite) ||
                        (tintable && (trans == CModelFlags::kT_Blend || trans == CModelFlags::kT_Additive));
  const bool solidBlend = pbrBlend && trans == CModelFlags::kT_Blend && tint.GetAlphau8() == 0xFF;
  const bool fadeBlend = pbrBlend && !solidBlend;
  f32 inventoryDiffuse[4];
  f32 inventoryIncan[4];
  f32 inventoryCoverage = 1.f;
  if (inventory &&
      !PortInventoryModulation(sPortInventoryPass, inventoryDiffuse, inventoryIncan, inventoryCoverage)) {
    return;
  }
  const CModelFlags drawFlags = PortDrawFlags(inventory, solidBlend || tintOpaque, opaqueFlags, modelFlags);
  if (material.IsFlagSet(kStateFlag_PortPBR)) {
    const int idx = static_cast< int >(surface.GetMaterialIndex());
    if (portKind > 11.5f && portKind < 12.5f) {
      f32 amount = sPortChargeShell;
      for (const SPortPBROverride& entry : sPortPBROverrides) {
        if (entry.model == this && entry.material == idx && entry.field == 15) {
          amount = entry.value;
        }
      }
      if (amount <= 0.f || !(fadeBlend || CCubeMaterial::PortPBRAllowed(drawFlags))) {
        return;
      }
    }
  }
  if (!inventory && !sPortUnbaked && material.IsFlagSet(kStateFlag_PortPBR) && CCubeMaterial::sPortAreaLights != 0 &&
      !PortRoomEnv::AreaLights() && !(outside && (fadeBlend || CCubeMaterial::PortPBRAllowed(drawFlags)))) {
    const CTransform4f& tevXf = CGraphics::GetModelMatrix();
    const CVector3f tevOrigin = x20_bounds.Invalid() ? tevXf.GetTranslation() : tevXf * x20_bounds.GetCenterPoint();
    float pos[3] = {tevOrigin.GetX(), tevOrigin.GetY(), tevOrigin.GetZ()};
    PortRoomEnv::ProbeOverride(pos);
    PortRoomEnv::Selection env;
    const bool found = PortRoomEnv::Select(pos, env);
    const bool lightmap =
        found && env.lightmap != 0 && PortLightmapSlot(static_cast< int >(surface.GetMaterialIndex())) >= 0;
    if (found && ((env.hasAmbient && env.ambientAbsolute) || env.volume != 0 || lightmap)) {
      CCubeMaterial::sPortTevLightSkip = CCubeMaterial::sPortAreaLights;
    }
  }
  material.SetCurrent(drawFlags, surface, *this);
  CCubeMaterial::sPortTevLightSkip = 0;
  if (material.IsFlagSet(kStateFlag_PortHudGlow) && !material.IsFlagSet(kStateFlag_PortPBR)) {
    CGX::SetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_TEXC);
  }
  const bool icy = sPortIcy.active && outside && !CCubeRenderer::That()->GetThermal() && PortIcyTextures();
  const ERglCullMode icyCull = CGraphics::GetCullMode();
  if (icy) {
    CGX::SetNumIndStages(0);
    CGX::SetNumTexGens(1);
    CGX::SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY, GX_FALSE, GX_PTIDENTITY);
    CGX::SetNumTevStages(3);
    static const int kIcyMaps[3] = {PortIcy::kColor, PortIcy::kMetal, PortIcy::kNormal};
    for (int i = 0; i < 3; ++i) {
      const GXTevStageID stage = static_cast< GXTevStageID >(GX_TEVSTAGE0 + i);
      const GXTexMapID map = static_cast< GXTexMapID >(GX_TEXMAP0 + i);
      CGX::SetTevOrder(stage, GX_TEXCOORD0, map, GX_COLOR0A0);
      CGX::SetTevDirect(stage);
      if (i == 0) {
        CGX::SetTevColorIn(stage, GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_ZERO);
        CGX::SetTevAlphaIn(stage, GX_CA_ZERO, GX_CA_TEXA, GX_CA_RASA, GX_CA_ZERO);
      } else {
        CGX::SetTevColorIn(stage, GX_CC_CPREV, GX_CC_TEXC, GX_CC_ZERO, GX_CC_ZERO);
        CGX::SetTevAlphaIn(stage, GX_CA_APREV, GX_CA_TEXA, GX_CA_ZERO, GX_CA_ZERO);
      }
      CGX::SetTevColorOp(stage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
      CGX::SetTevAlphaOp(stage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
      GXLoadTexObj(&sPortIcyTex[kIcyMaps[i]], map);
      CTexture::InvalidateTexmap(map);
    }
    CGX::SetAlphaCompare(GX_ALWAYS, 0, GX_AOP_OR, GX_ALWAYS, 0);
    CGX::SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR);
    CGX::SetZMode(true, GX_LEQUAL, true);
    CGraphics::SetCullMode(kCM_None);
  }
  const bool pbr = icy || inventory || (outside && (fadeBlend || (material.IsFlagSet(kStateFlag_PortPBR) &&
                                                                  CCubeMaterial::PortPBRAllowed(drawFlags))));
  if (sPortBeamGlow.model == this && sPortBeamGlow.own) {
    const uint idx = surface.GetMaterialIndex();
    const int k = idx >= 64                                 ? -1
                  : ((sPortBeamGlow.masks[0] >> idx) & 1) != 0 ? 0
                  : ((sPortBeamGlow.masks[1] >> idx) & 1) != 0 ? 1
                                                               : -1;
    if (!icy && !inventory && pbr && k >= 0) {
      GXSetColorMatrix(sPortBeamGlow.rows[k], GX_TRUE);
    } else {
      GXSetColorMatrix(nullptr, GX_FALSE);
    }
  } else if (sPortBeamGlow.model == this) {
    const uint idx = surface.GetMaterialIndex();
    float rows[3][3];
    if (!icy && !inventory && (pbr || (idx < 64 && ((sPortBeamGlow.mask >> idx) & 1) != 0)) &&
        PortBeamColours::Matrix(sPortBeamGlow.beam, rows)) {
      GXSetColorMatrix(rows, pbr ? GX_TRUE : GX_FALSE);
    } else {
      GXSetColorMatrix(nullptr, GX_FALSE);
    }
  }
  const CModelFlags& lookFlags = fadeBlend ? opaqueFlags : drawFlags;
  const bool sortedDraw = !icy && ((inventory ? modelFlags : lookFlags).GetTrans() >= CModelFlags::kT_Blend ||
                                   material.IsFlagSet(kStateFlag_DepthSorting));
  if (!pbr && material.IsFlagSet(kStateFlag_PortPBR)) {
    PortSetFallbackGlow(material, static_cast< int >(surface.GetMaterialIndex()),
                        sortedDraw && !sPortSky);
  }
  if (!sortedDraw) {
    sPortGlassCopy.valid = false;
  }
#else
  material.SetCurrent(modelFlags, surface, *this);
#endif
#ifdef TARGET_PC
  if (pbr) {
    const CTransform4f& view = CGraphics::GetViewMatrix();
    const f32 viewToWorld[3][3] = {
        {view.Get00(), view.Get02(), -view.Get01()},
        {view.Get10(), view.Get12(), -view.Get11()},
        {view.Get20(), view.Get22(), -view.Get21()},
    };
    const CTransform4f& modelXf = CGraphics::GetModelMatrix();
    const CVector3f origin = x20_bounds.Invalid() ? modelXf.GetTranslation()
                                                  : modelXf * x20_bounds.GetCenterPoint();
    float pos[3] = {origin.GetX(), origin.GetY(), origin.GetZ()};
    PortRoomEnv::ProbeOverride(pos);
    std::memcpy(sPortProbePos, pos, sizeof(sPortProbePos));
    PortRoomEnv::Selection env;
    const int mode = CCubeMaterial::sPortPBRProbeMode;
    const bool found = PortRoomEnv::Select(pos, env);
    if (!PortPauseLighting::doll && mode != 0 && found && env.cube != 0) {
      f32 viewToCube[3][3];
      for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) {
          viewToCube[row][col] = env.worldToCube[row * 3] * viewToWorld[0][col] +
                                 env.worldToCube[row * 3 + 1] * viewToWorld[1][col] +
                                 env.worldToCube[row * 3 + 2] * viewToWorld[2][col];
        }
      }
      GXSetPBRProbeEx(viewToCube, mode > 1 ? static_cast< float >(mode) : 1.f, env.occlusionMin,
                      env.occlusionInvMax);
      GXSetPBRCube(env.cube, env.params);
    } else {
      const f32 viewToProbe[3][3] = {
          {viewToWorld[0][0], viewToWorld[0][1], viewToWorld[0][2]},
          {viewToWorld[2][0], viewToWorld[2][1], viewToWorld[2][2]},
          {viewToWorld[1][0], viewToWorld[1][1], viewToWorld[1][2]},
      };
      static const f32 kNoCube[4] = {0.f, 0.f, 0.f, 0.f};
      GXSetPBRProbe(viewToProbe, PortPauseLighting::doll ? 0.f : CCubeMaterial::sPortPBRProbeWeight);
      GXSetPBRCube(0, kNoCube);
      if (!CCubeMaterial::sPortCapturingProbe) {
        ++CCubeMaterial::sPortPBRProbeDraws;
      }
    }
    if (sPortUnbaked) {
      static const f32 kNoAmbient[6][3] = {};
      GXSetPBRAmbient(kNoAmbient, 2.f);
    } else if (found && env.hasAmbient) {
      f32 rows[6][3];
      memcpy(rows, env.ambient, sizeof(rows));
      for (int row = 3; row < 6; ++row) {
        for (int col = 0; col < 3; ++col) {
          rows[row][col] = env.ambient[row][0] * viewToWorld[0][col] + env.ambient[row][1] * viewToWorld[1][col] +
                           env.ambient[row][2] * viewToWorld[2][col];
        }
      }
      GXSetPBRAmbient(rows, env.ambientAbsolute ? 2.f : 1.f);
    } else {
      GXSetPBRAmbient(nullptr, 0.f);
    }
    if (!sPortUnbaked && found && env.volume != 0) {
      const CVector3f eye = view.GetTranslation();
      const f32 at[3] = {eye.GetX(), eye.GetY(), eye.GetZ()};
      f32 rows[6][4];
      for (int row = 0; row < 3; ++row) {
        const f32* w = env.worldToVolume + row * 4;
        const f32* a = env.worldToAxes + row * 3;
        for (int col = 0; col < 3; ++col) {
          rows[row][col] = w[0] * viewToWorld[0][col] + w[1] * viewToWorld[1][col] + w[2] * viewToWorld[2][col];
          rows[3 + row][col] = a[0] * viewToWorld[0][col] + a[1] * viewToWorld[1][col] + a[2] * viewToWorld[2][col];
        }
        rows[row][3] = w[0] * at[0] + w[1] * at[1] + w[2] * at[2] + w[3];
      }
      rows[3][3] = env.volumeLevel;
      rows[4][3] = env.volumeBias;
      rows[5][3] = env.volumeDiagnostic;
      GXSetPBRVolume(env.volume, rows);
    } else {
      GXSetPBRVolume(0, nullptr);
    }
    const int lightmapSlot =
        !icy && !sPortUnbaked && found && env.lightmap != 0 ? PortLightmapSlot(static_cast< int >(surface.GetMaterialIndex())) : -1;
    if (lightmapSlot >= 0) {
      f32 axes[3][3];
      for (int row = 0; row < 3; ++row) {
        const f32* a = env.worldToLightmap + row * 3;
        for (int col = 0; col < 3; ++col) {
          axes[row][col] = a[0] * viewToWorld[0][col] + a[1] * viewToWorld[1][col] + a[2] * viewToWorld[2][col];
        }
      }
      GXSetPBRLightmapAttr(static_cast< GXAttr >(GX_VA_TEX0 + lightmapSlot));
      GXSetPBRLightmap(env.lightmap, env.lightmapRect, axes);
    } else {
      GXSetPBRLightmapAttr(GX_VA_NULL);
      GXSetPBRLightmap(0, nullptr, nullptr);
    }
    const bool baked = !sPortUnbaked && found &&
                       ((env.hasAmbient && env.ambientAbsolute) || env.volume != 0 || lightmapSlot >= 0);
    GXSetPBRLightSkip(PortPauseLighting::doll ? 0xffu :
                     baked && !PortRoomEnv::AreaLights() ? CCubeMaterial::sPortAreaLights : 0u);
    f32 tone[3][4];
    const bool hasTone = PortRoomEnv::Tone(tone);
    if (hasTone) {
      tone[0][3] = sortedDraw && !sPortSky ? 1.f : PortRoomEnv::GlowScale();
    }
    GXSetPBRTone(hasTone ? tone : nullptr);
    static const bool sBacklightOff =
        !port::EnvFlag("MP_REMASTERED_BACKLIGHT", true) && *port::EnvString("MP_REMASTERED_BACKLIGHT") != '\0';
    if (sBacklightOff || sPortUnbaked) {
      GXSetPBRBacklight(nullptr, nullptr, 0.f, 0.f, 0.f, 0.f);
    } else {
      const CAABox& box = GetBoundingBox();
      const f32 bottom = box.GetMinPoint().GetY();
      const f32 extent = box.GetMaxPoint().GetY() - bottom;
      const f32 scale = extent > 1.1920929e-7f ? 1.f / extent : 1.f;
      const CTransform4f toModel = CGraphics::GetModelMatrix().GetInverse();
      const CVector3f eye = view.GetTranslation();
      const f32 k = 0.57735f;
      f32 plane[4];
      f32 backDir[3];
      for (int col = 0; col < 3; ++col) {
        plane[col] = (toModel.Get10() * viewToWorld[0][col] + toModel.Get11() * viewToWorld[1][col] +
                      toModel.Get12() * viewToWorld[2][col]) *
                     scale;
        backDir[col] = k * (viewToWorld[0][col] + viewToWorld[1][col] - viewToWorld[2][col]);
      }
      plane[3] = (toModel.Get10() * eye.GetX() + toModel.Get11() * eye.GetY() + toModel.Get12() * eye.GetZ() +
                  toModel.Get13() - bottom) *
                 scale;
      float top = 2.f;
      float back = 4.f;
      PortRoomEnv::Backlight(top, back);
      const f32 bindScale = sPortBindPose ? scale : 0.f;
      GXSetPBRBacklight(plane, backDir, back, top, bindScale, -bottom * bindScale);
    }
    uint materialCube = 0;
    f32 kind = static_cast< f32 >(aurora::PbrKind::Icy);
    if (icy) {
      PortSetIcyMaterial(viewToWorld, view);
    } else {
      kind = PortSetPBRMaterial(surface.GetMaterialIndex(), fadeBlend ? tint.GetAlpha() : 1.f,
                                fadeBlend && (material.GetCompressedBlend() >> 16) == GX_BL_ZERO,
                                sortedDraw && !sPortSky, &materialCube, &modelFlags);
    }
    f32 materialCubeParams[4];
    const uint materialCubeId =
        materialCube != 0 && mode != 0 && !CCubeMaterial::sPortCapturingProbe ? PortRoomEnv::MaterialCube(materialCube, materialCubeParams) : 0u;
    if (materialCubeId != 0) {
      f32 viewToCube[3][3] = {
          {-viewToWorld[0][0], -viewToWorld[0][1], -viewToWorld[0][2]},
          {viewToWorld[2][0], viewToWorld[2][1], viewToWorld[2][2]},
          {viewToWorld[1][0], viewToWorld[1][1], viewToWorld[1][2]},
      };
      const bool occluded = found && aurora::PbrKindOf(kind) == aurora::PbrKind::Ice;
      GXSetPBRProbeEx(viewToCube, 1.f, occluded ? env.occlusionMin : 1.f, occluded ? env.occlusionInvMax : 1.f);
      GXSetPBRCube(materialCubeId, materialCubeParams);
    } else if (sPortCameraCube) {
      const PortRoomEnv::Selection& camera = sPortCameraEnv;
      f32 viewToCube[3][3];
      for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) {
          viewToCube[row][col] = camera.worldToCube[row * 3] * viewToWorld[0][col] +
                                 camera.worldToCube[row * 3 + 1] * viewToWorld[1][col] +
                                 camera.worldToCube[row * 3 + 2] * viewToWorld[2][col];
        }
      }
      GXSetPBRProbeEx(viewToCube, mode > 1 ? static_cast< float >(mode) : 1.f, camera.occlusionMin,
                      camera.occlusionInvMax);
      GXSetPBRCube(camera.cube, camera.params);
    } else if (inventory) {
      static const f32 kNoVisorCube[4] = {0.f, 0.f, 0.f, 0.f};
      GXSetPBRProbe(viewToWorld, 0.f);
      GXSetPBRCube(0, kNoVisorCube);
    }
    const aurora::PbrKind pk = aurora::PbrKindOf(kind);
    if (aurora::IsScreenCopyKind(pk) && CCubeMaterial::PortScreenCopyUsed()) {
      int portLeft, portTop, portWidth, portHeight;
      CGraphics::GetViewport(portLeft, portTop, portWidth, portHeight);
      const bool visorGlass = pk == aurora::PbrKind::InventoryGlass;
      const bool halfRate = !visorGlass && (GXPortGetPerformance() & GX_PORT_PERF_GLASS_HALF_RATE) != 0;
      SPortGlassCopy& copy = halfRate ? sPortGlassPerfCopy : sPortGlassCopy;
      void* const copyDest = halfRate ? static_cast< void* >(&sPortGlassPerfDest) : CGraphics::GetDolphinSpareBuffer();
      const bool wantMips = aurora::IsScreenMipsKind(pk);
      const int frame = CGraphics::GetFrameCounter();
      const bool sameView = copy.valid && copy.left == portLeft && copy.top == portTop && copy.width == portWidth &&
                            copy.height == portHeight && (copy.mips || !wantMips);
      const bool current =
          halfRate ? sameView && u32(frame - copy.frame) < 2u
                   : !visorGlass && sameView && copy.serial == GXPortCopySerial() && copy.frame == frame;
      if (!current) {
        GXSetTexCopySrc(static_cast< u16 >(portLeft), static_cast< u16 >(portTop), static_cast< u16 >(portWidth),
                        static_cast< u16 >(portHeight));
        GXSetTexCopyDst(static_cast< u16 >(portWidth), static_cast< u16 >(portHeight), GX_TF_RGB565,
                         wantMips ? GX_TRUE : GX_FALSE);
        const bool useVideoFilter = CGraphics::GetUseVideoFilter();
        CGraphics::SetUseVideoFilter(false);
        GXPortCopyScene(copyDest, GX_FALSE);
        CGraphics::SetUseVideoFilter(useVideoFilter);
        GXPixModeSync();
        copy.valid = true;
        copy.serial = GXPortCopySerial();
        copy.frame = frame;
        copy.left = portLeft;
        copy.top = portTop;
        copy.width = portWidth;
        copy.height = portHeight;
        copy.mips = wantMips;
      }
      CGraphics::LoadDolphinSpareTexture(portWidth, portHeight, GX_TF_RGB565, halfRate ? copyDest : nullptr,
                                         CGraphics::kSpareBufferTexMapID);
      if (wantMips) {
        GXTexObj mipObj;
        GXInitTexObj(&mipObj, copyDest, static_cast< u16 >(portWidth),
                     static_cast< u16 >(portHeight), GX_TF_RGB565, GX_CLAMP, GX_CLAMP, GX_TRUE);
        GXInitTexObjLOD(&mipObj, GX_LIN_MIP_LIN, GX_LINEAR, 0.f, 16.f, 0.f, GX_DISABLE, GX_DISABLE,
                        GX_ANISO_1);
        GXLoadTexObj(&mipObj, CGraphics::kSpareBufferTexMapID);
        CTexture::InvalidateTexmap(CGraphics::kSpareBufferTexMapID);
      }
    }
    if (inventory) {
      GXSetPBRModelModulation(inventoryDiffuse, inventoryIncan, inventoryCoverage);
    } else {
      f32 diffuse[4] = {1.f, 1.f, 1.f, 1.f};
      f32 incan[4] = {0.f, 0.f, 0.f, 1.f};
      if (!icy && (tintOpaque || pbrBlend)) {
        if (trans == CModelFlags::kT_Two || trans == CModelFlags::kT_Three) {
          if (tint.GetRed() > 0.f || tint.GetGreen() > 0.f || tint.GetBlue() > 0.f) {
            incan[0] = tint.GetRed();
            incan[1] = tint.GetGreen();
            incan[2] = tint.GetBlue();
          }
        } else {
          diffuse[0] = tint.GetRed();
          diffuse[1] = tint.GetGreen();
          diffuse[2] = tint.GetBlue();
          diffuse[3] = trans == CModelFlags::kT_One ? tint.GetAlpha() : 1.f;
        }
      }
      if (!icy && sPortParticleDiffuseSet && tintable) {
        diffuse[0] = sPortParticleDiffuse[0];
        diffuse[1] = sPortParticleDiffuse[1];
        diffuse[2] = sPortParticleDiffuse[2];
      }
      GXSetPBRModelModulation(diffuse, incan, 1.f);
    }
    GXSetPBR(GX_TRUE);
    ++CCubeMaterial::sPortPBRDraws;
  }
  if (CCubeMaterial::sPortPBRThermal == CCubeMaterial::kPT_Override && pbr) {
    const bool blended = (material.GetCompressedBlend() >> 16) != GX_BL_ZERO &&
                         !material.IsFlagSet(kStateFlag_AlphaTest);
    GXSetPBRThermal(GX_TRUE, sPortThermalOverride.x, sPortThermalOverride.y,
                    blended ? GX_TRUE : GX_FALSE);
  }
  if (CCubeMaterial::sPortPBRThermal == CCubeMaterial::kPT_Additive) {
    CGX::SetBlendMode(GX_BM_BLEND, GX_BL_ONE, GX_BL_ONE, GX_LO_CLEAR);
    CGX::SetZMode(true, GX_LEQUAL, false);
  }
  const bool portDrawTag = PortDebug::DrawTags();
  if (portDrawTag) {
    GXSetDrawTag(PortAssetId(), static_cast< u32 >(x44_idx), surface.GetMaterialIndex());
  }
  if (sPortDrawNumbering) {
    PortBeginDraw(surface, pbr);
  }
#endif
#ifdef TARGET_PC
  u8 hudSample = 0;
  if (material.IsFlagSet(kStateFlag_PortHudInterference)) {
    hudSample = static_cast< u8 >(
        2 + ((material.GetFlags() >> kStateFlag_PortHudInterferenceShift) & 7));
    GXSetHudSample(hudSample, CCubeMaterial::sPortHudDyin[0], CCubeMaterial::sPortHudDyin[1]);
  } else if (material.IsFlagSet(kStateFlag_PortHudSquare)) {
    hudSample = 1;
    GXSetHudSample(hudSample, 0.f, 0.f);
  }
#endif
  surface.CallDisplayList();
#ifdef TARGET_PC
  if (hudSample != 0) {
    GXSetHudSample(0, 0.f, 0.f);
  }
  if (portDrawTag) {
    GXSetDrawTag(0, 0xFFFFFFFF, 0);
  }
  if (sPortDrawNumbering) {
    GXPortSetDrawSerial(0);
  }
  if (pbr) {
    GXSetPBR(GX_FALSE);
  }
  if (icy) {
    CGraphics::SetCullMode(icyCull);
  }
#endif
}

static inline const ushort ReadWireframeIndex(const uchar* data) {
  uchar bytes[2];
  bytes[0] = data[0];
  bytes[1] = data[1];
#ifdef __MWERKS__
  return CBasics::SwapBytes(*reinterpret_cast< const ushort* >(bytes));
#else
  ushort value;
  memcpy(&value, bytes, sizeof(value));
  return CBasics::SwapBytes(value);
#endif
}

void CCubeModel::DrawSurfaceWireframe(const CCubeSurface& surface) const {
  const CCubeMaterial material = GetMaterialByIndex(surface.GetMaterialIndex());

  static uint sLastDesc = 0;
  static uint sAttrCount = 0;
  uint vertexAttributes = material.GetVertexDesc();

  if (vertexAttributes != sLastDesc) {
    sAttrCount = 0;
    for (int i = 0; i < 16; ++i, sLastDesc = vertexAttributes) {
      if ((vertexAttributes >> (i * 2)) & 3) {
        sAttrCount++;
      }
    }
  }

  const int attrCountTimes2 = sAttrCount * 2;
  static const GXVtxDescList sDesc[] = {
      {GX_VA_POS, GX_INDEX16},
      {GX_VA_NULL, GX_NONE},
  };
  CGX::SetVtxDescv(sDesc);
  CGX::SetTevDirect(GX_TEVSTAGE0);
  CGX::SetNumIndStages(0);
  CGX::SetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ONE);
  CGX::SetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
  CGX::SetNumChans(0);
  CGX::SetNumTexGens(1);
  CGX::SetBlendMode(GX_BM_BLEND, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR);

  const int displayListSize = surface.GetDisplayListSize();
  const uchar* dispList = static_cast< const uchar* >(surface.GetDisplayList());
  for (int bytesRead = 0; bytesRead < displayListSize;) {
    const uchar pType = *dispList & 0xf8;
    if (!pType) {
      break;
    }
    bytesRead += 3;
    ushort elementCount = ReadWireframeIndex(dispList + 1);
    dispList += 3;
    if (elementCount < 3U) {
      break;
    }

    CGX::Begin(GX_LINESTRIP, GX_VTXFMT0, 4);
    GXPosition1x16(ReadWireframeIndex(dispList));
    GXPosition1x16(ReadWireframeIndex(dispList + attrCountTimes2));
    GXPosition1x16(ReadWireframeIndex(dispList + attrCountTimes2 * 2));
    GXPosition1x16(ReadWireframeIndex(dispList));
    bytesRead += elementCount * attrCountTimes2;
    dispList += attrCountTimes2 * 3;
    CGX::End();
    if (pType == GX_TRIANGLES) {
      elementCount -= 3;
      for (int j = 0; j < elementCount; j += 3) {
        CGX::Begin(GX_LINESTRIP, GX_VTXFMT0, 4);
        GXPosition1x16(ReadWireframeIndex(dispList));
        GXPosition1x16(ReadWireframeIndex(dispList + attrCountTimes2));
        GXPosition1x16(ReadWireframeIndex(dispList + attrCountTimes2 * 2));
        GXPosition1x16(ReadWireframeIndex(dispList));
        dispList += attrCountTimes2 * 3;
        CGX::End();
      }
    } else if (pType == GX_TRIANGLESTRIP) {
      elementCount -= 3;
      uint winding = 1;
      for (int j = 0; j < elementCount; ++j) {
        CGX::Begin(GX_LINESTRIP, GX_VTXFMT0, 3);
        const uchar* last = dispList - attrCountTimes2 * ((winding ^ 1) + 1);
        const uchar* first = dispList - attrCountTimes2 * (winding + 1);
        winding ^= 1;
        GXPosition1x16(ReadWireframeIndex(first));
        GXPosition1x16(ReadWireframeIndex(dispList));
        dispList += attrCountTimes2;
        GXPosition1x16(ReadWireframeIndex(last));
        CGX::End();
      }
    } else {
      if (pType != GX_TRIANGLEFAN) {
        return;
      }
      elementCount -= 3;
      const uchar* indices = dispList - attrCountTimes2 * 3;

      for (int j = 0; j < elementCount; ++j) {
        const uchar* previous = dispList - attrCountTimes2;
        CGX::Begin(GX_LINESTRIP, GX_VTXFMT0, 3);
        GXPosition1x16(ReadWireframeIndex(previous));
        GXPosition1x16(ReadWireframeIndex(dispList));
        dispList += attrCountTimes2;
        GXPosition1x16(ReadWireframeIndex(indices));
        CGX::End();
      }
    }
  }
}

bool CCubeModel::TryLockTextures() const {
  if (!x40_24_loadTextures) {
    bool texturesLoading = false;
    for (int i = 0; i < GetTextures().size(); ++i) {
      GetTextures()[i].Lock();
      if (!GetTextures()[i].TryCache()) {
        texturesLoading = true;
      } else if (!GetTextures()[i].GetObject()->LoadToMRAM()) {
        texturesLoading = true;
      }
    }

    if (!texturesLoading) {
      x40_24_loadTextures = true;
    }
  }

  return !!x40_24_loadTextures;
}

void CCubeModel::DrawSurfaces(const CModelFlags& flags) const {
  if (sDrawingWireframe) {
    for (CCubeSurface surface = GetNormalSurfaces(); surface.IsValid();
         surface = surface.GetNextSurface()) {
      DrawSurfaceWireframe(surface);
    }
    for (CCubeSurface surface = GetAlphaSurfaces(); surface.IsValid();
         surface = surface.GetNextSurface()) {
      DrawSurfaceWireframe(surface);
    }
  } else if ((flags.GetOtherFlags() & CModelFlags::kF_NoTextureLock) || TryLockTextures()) {
    for (CCubeSurface surface = GetNormalSurfaces(); surface.IsValid();
         surface = surface.GetNextSurface()) {
      DrawSurface(surface, flags);
    }
    for (CCubeSurface surface = GetAlphaSurfaces(); surface.IsValid();
         surface = surface.GetNextSurface()) {
      DrawSurface(surface, flags);
    }
  }
}

void CCubeModel::DrawNormalSurfaces(const CModelFlags& flags) const {
  if (sDrawingWireframe) {
    for (CCubeSurface surface = GetNormalSurfaces(); surface.IsValid();
         surface = surface.GetNextSurface()) {
      DrawSurfaceWireframe(surface);
    }
  } else if (TryLockTextures()) {
    for (CCubeSurface surface = GetNormalSurfaces(); surface.IsValid();
         surface = surface.GetNextSurface()) {
      DrawSurface(surface, flags);
    }
  }
}

void CCubeModel::DrawAlphaSurfaces(const CModelFlags& flags) const {
  if (sDrawingWireframe) {
    for (CCubeSurface surface = GetAlphaSurfaces(); surface.IsValid();
         surface = surface.GetNextSurface()) {
      DrawSurfaceWireframe(surface);
    }
  } else if (TryLockTextures()) {
    for (CCubeSurface surface = GetAlphaSurfaces(); surface.IsValid();
         surface = surface.GetNextSurface()) {
      DrawSurface(surface, flags);
    }
  }
}

void CCubeModel::DrawFlat(const float* positions, const float* normals,
                          ESurfaceSelection which) const {
  if (positions != nullptr) {
    SetSkinningArraysCurrent(positions, normals);
  } else {
    SetArraysCurrent();
  }

  if (which != kSS_Sorted) {
    for (CCubeSurface surface = x38_firstUnsorted; surface.IsValid();
         surface = surface.GetNextSurface()) {
#ifdef TARGET_PC
      SPortVisorGuard visorGuard;
      if (visorGuard.Skip(surface) || (sPortThermalSplit && PortThermalOverrideSurface(surface))) {
        continue;
      }
#endif
      CCubeMaterial material = GetMaterialByIndex(surface.GetMaterialIndex());
      CGX::SetVtxDescv_Compressed(material.GetVertexDescLwzx());
      surface.CallDisplayList();
    }
  }

  if (which != kSS_Unsorted) {
    for (CCubeSurface surface = x3c_firstSorted; surface.IsValid();
         surface = surface.GetNextSurface()) {
#ifdef TARGET_PC
      SPortVisorGuard visorGuard;
      if (visorGuard.Skip(surface) || (sPortThermalSplit && PortThermalOverrideSurface(surface))) {
        continue;
      }
#endif
      CCubeMaterial material = GetMaterialByIndex(surface.GetMaterialIndex());
      CGX::SetVtxDescv_Compressed(material.GetVertexDescLwzx());
      surface.CallDisplayList();
    }
  }
}

#ifdef TARGET_PC
bool CCubeModel::sPortThermalSplit = false;
bool CCubeModel::sPortUnbaked = false;

void CCubeModel::PortSetThermalOverride(const float a, const float b) {
  sPortThermalOverride.on = true;
  sPortThermalOverride.x = 0.4f * a;
  sPortThermalOverride.y = 0.4f * b + 0.6f;
}

void CCubeModel::PortSetThermalOverrideConstants(const float x, const float y) {
  sPortThermalOverride.on = true;
  sPortThermalOverride.x = x;
  sPortThermalOverride.y = y;
}

void CCubeModel::PortClearThermalOverride() { sPortThermalOverride.on = false; }

void CCubeModel::PortSetBeamGlow(const CCubeModel* model, const int beam, const uint64_t mask) {
  sPortBeamGlow.model = model;
  sPortBeamGlow.beam = beam;
  sPortBeamGlow.mask = mask;
  sPortBeamGlow.own = false;
}

void CCubeModel::PortDrawFlatSplit(const float* positions, const float* normals, const uint64_t mask, const bool inMask,
                                   const GXTexMapID glowMap, const CTexture* fallback,
                                   void (*glowSet)(bool has, void* ctx), void* ctx) const {
  if (positions != nullptr) {
    SetSkinningArraysCurrent(positions, normals);
  } else {
    SetArraysCurrent();
  }
  const bool textures = glowSet != nullptr && TryLockTextures();
  for (int pass = 0; pass < 2; ++pass) {
    for (CCubeSurface surface = pass == 0 ? x38_firstUnsorted : x3c_firstSorted; surface.IsValid();
         surface = surface.GetNextSurface()) {
      SPortVisorGuard visorGuard;
      if (visorGuard.Skip(surface)) {
        continue;
      }
      const uint idx = surface.GetMaterialIndex();
      const bool in = idx < 64 && ((mask >> idx) & 1) != 0;
      if (in != inMask) {
        continue;
      }
      CCubeMaterial material = GetMaterialByIndex(idx);
      if (glowSet != nullptr) {
        const CTexture* glow = nullptr;
        if (textures && material.IsFlagSet(kStateFlag_PortPBR) && material.GetTextureCount() > 3) {
          const uint* words = reinterpret_cast< const uint* >(material.GetData());
          const uint texIdx = CBasics::SwapBytes(words[2 + 3]);
          if (texIdx < uint(GetTextures().size())) {
            glow = GetTextures()[texIdx].GetObject();
          }
        }
        const CTexture* bind = glow != nullptr ? glow : fallback;
        if (bind != nullptr) {
          bind->PortLoad(glowMap, CTexture::kCM_Repeat, CTexture::kCM_Repeat);
        }
        glowSet(glow != nullptr, ctx);
      }
      CGX::SetVtxDescv_Compressed(material.GetVertexDescLwzx());
      surface.CallDisplayList();
    }
  }
}

void CCubeModel::PortSetGlowMatrices(const CCubeModel* model, const float rows[2][3][3], const uint64_t masks[2]) {
  sPortBeamGlow.model = model;
  sPortBeamGlow.beam = -1;
  sPortBeamGlow.mask = 0;
  sPortBeamGlow.own = model != nullptr && rows != nullptr && masks != nullptr;
  if (sPortBeamGlow.own) {
    std::memcpy(sPortBeamGlow.rows, rows, sizeof(sPortBeamGlow.rows));
    sPortBeamGlow.masks[0] = masks[0];
    sPortBeamGlow.masks[1] = masks[1];
  }
}

void CCubeModel::PortGetThermalOverride(bool& on, float& x, float& y) {
  on = sPortThermalOverride.on;
  x = sPortThermalOverride.x;
  y = sPortThermalOverride.y;
}

void CCubeModel::PortRestoreThermalOverride(const bool on, const float x, const float y) {
  sPortThermalOverride.on = on;
  sPortThermalOverride.x = x;
  sPortThermalOverride.y = y;
}

void CCubeModel::PortDrawThermalHotNode(const CModelFlags& flags, const ESurfaceSelection which) const {
  if (!TryLockTextures()) {
    return;
  }
  const SPortThermalOverride outer = sPortThermalOverride;
  const int outerPass = sPortThermalPass;
  sPortThermalPass = PortVisorMesh::kTP_Hot;
  PortSetThermalOverrideConstants(1.f, 0.2509804f);
  PortDrawThermalOverride(nullptr, nullptr, flags, which);
  sPortThermalOverride = outer;
  sPortThermalPass = outerPass;
}

bool CCubeModel::PortThermalOverrideActive() {
  return sPortThermalOverride.on && CCubeMaterial::sPortSceneHdr && CCubeRenderer::That()->GetThermal();
}

bool CCubeModel::PortThermalOverrideSurface(const CCubeSurface& surface) const {
  const CCubeMaterial material = GetMaterialByIndex(surface.GetMaterialIndex());
  if (!material.IsFlagSet(kStateFlag_PortPBR) || material.GetTextureCount() > 4) {
    return false;
  }
  f32 values[19];
  PortReadPBRMaterial(static_cast< int >(surface.GetMaterialIndex()), values, nullptr, nullptr, nullptr);
  return !aurora::KeepsRetailHotPass(aurora::PbrKindOf(values[13])) && (int(values[7] + 0.5f) & 8) == 0;
}

void CCubeModel::PortDrawThermalOverride(const float* positions, const float* normals,
                                         const CModelFlags& flags, ESurfaceSelection which) const {
  CCubeMaterial::KillCachedViewDepState();
  CCubeMaterial::ResetCachedMaterials();
  if (positions != nullptr) {
    SetSkinningArraysCurrent(positions, normals);
  } else {
    SetArraysCurrent();
  }
  const CModelFlags opaque(CModelFlags::kT_Opaque, static_cast< uchar >(flags.GetShaderSet()),
                           static_cast< CModelFlags::EFlags >(flags.GetOtherFlags()), CColor::White());
  const CCubeMaterial::EPortPBRThermal outerThermal = CCubeMaterial::sPortPBRThermal;
  CCubeMaterial::sPortPBRThermal = CCubeMaterial::kPT_Override;
  for (int pass = 0; pass < 2; ++pass) {
    if ((pass == 0 && which == kSS_Sorted) || (pass == 1 && which == kSS_Unsorted)) {
      continue;
    }
    for (CCubeSurface surface = pass == 0 ? x38_firstUnsorted : x3c_firstSorted; surface.IsValid();
         surface = surface.GetNextSurface()) {
      if (PortThermalOverrideSurface(surface)) {
        DrawSurface(surface, opaque);
      } else if (sPortThermalPass == PortVisorMesh::kTP_Hot &&
                 !PortVisorMesh::SkipsThermal(surface.PortVisorWord(), PortVisorMesh::kTP_Hot)) {
        ++sPortThermalHotDropped;
      }
    }
  }
  CCubeMaterial::sPortPBRThermal = outerThermal;
  GXSetPBRThermal(GX_FALSE, 0.f, 0.f, GX_FALSE);
  CCubeMaterial::ResetCachedMaterials();
}
#endif

void CCubeModel::Draw(const CModelFlags& flags) const {
  CCubeMaterial::KillCachedViewDepState();
  SetArraysCurrent();
  DrawSurfaces(flags);
}

void CCubeModel::Draw(const float* positions, const float* normals,
                      const CModelFlags& flags) const {
  CCubeMaterial::KillCachedViewDepState();
  SetSkinningArraysCurrent(positions, normals);
  DrawSurfaces(flags);
}

void CCubeModel::DrawNormal(const CModelFlags& flags) const {
  CCubeMaterial::KillCachedViewDepState();
  SetArraysCurrent();
  DrawNormalSurfaces(flags);
}

void CCubeModel::DrawAlpha(const CModelFlags& flags) const {
  CCubeMaterial::KillCachedViewDepState();
  SetArraysCurrent();
  DrawAlphaSurfaces(flags);
}

void CCubeModel::SetDrawingOccluders(const bool drawOccluders) {
  sDrawingOccluders = drawOccluders;
}

void CCubeModel::SetModelWireframe(const bool drawWireframe) { sDrawingWireframe = drawWireframe; }

void CCubeModel::UnlockTextures() const {
  for (AUTO(texture, x1c_textures->begin()); texture != x1c_textures->end(); ++texture) {
    texture->Unlock();
  }

  x40_24_loadTextures = false;
}

void CCubeModel::RemapMaterialData(const void* data,
                                   rstl::vector< TCachedToken< CTexture > >* texture) {

  x0_instance.SetMaterialPointer(data);
  x1c_textures = texture;
  x40_24_loadTextures = false;
}

void CCubeModel::DrawNormal(const float* positions, const float* normals,
                            ESurfaceSelection which) const {
  CGX::SetNumIndStages(0);
  CGX::SetNumTevStages(1);
  CGX::SetNumTexGens(1);
  CGX::SetZMode(true, GX_LEQUAL, true);
  CGX::SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR_NULL);
  CGX::SetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO);
  CGX::SetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO);
  CGX::SetStandardTevColorAlphaOp(GX_TEVSTAGE0);
  CGX::SetBlendMode(GX_BM_BLEND, GX_BL_ZERO, GX_BL_ONE, GX_LO_CLEAR);
  DrawFlat(positions, normals, which);
}
