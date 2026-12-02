#include "port_env.h"
#include "port_strings.h"
#include "port_bytes.h"
#include "port_room_geo.h"
#include "port_room_geometry_handedness.h"
#include "port_maya_spline.h"
#include "port_room_sky.h"

#include "port_gci.h"
#include "port_log.h"
#include "port_mods.h"
#include "port_room_env.h"
#include "port_visor_mesh.h"

#include "Kyoto/Alloc/CMemory.hpp"
#include "Kyoto/CResFactory.hpp"
#include "Kyoto/CResLoader.hpp"
#include "Kyoto/CSimplePool.hpp"
#include "Kyoto/Graphics/CCubeMaterial.hpp"
#include "Kyoto/Graphics/CCubeModel.hpp"
#include "Kyoto/Graphics/CGraphics.hpp"
#include "Kyoto/Graphics/CModel.hpp"
#include "Kyoto/Graphics/CModelFlags.hpp"
#include "Kyoto/Math/CAABox.hpp"
#include "Kyoto/Math/CFrustumPlanes.hpp"
#include "MetroidPrime/CActor.hpp"
#include "MetroidPrime/CActorLights.hpp"
#include "MetroidPrime/Cameras/CCameraManager.hpp"
#include "MetroidPrime/Cameras/CGameCamera.hpp"
#include "MetroidPrime/CGameArea.hpp"
#include "MetroidPrime/CModelData.hpp"
#include "MetroidPrime/CScriptLayerManager.hpp"
#include "MetroidPrime/CStateManager.hpp"
#include "MetroidPrime/CWorld.hpp"
#include "MetroidPrime/Player/CGameState.hpp"
#include "MetroidPrime/ScriptObjects/CScriptActor.hpp"
#include "MetroidPrime/ScriptObjects/CScriptDamageableTrigger.hpp"
#include "MetroidPrime/TCastTo.hpp"
#include "MetaRender/CCubeRenderer.hpp"

#include <dolphin/gx/GXExtra.h>

#include <algorithm>
#include <chrono>
#include <thread>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <future>
#include <iterator>
#include <memory>
#include <string>
#include <unordered_map>

namespace PortRoomGeo {
namespace {

class ResidentKeep {
public:
  ResidentKeep() = default;
  ResidentKeep(const ResidentKeep&) = delete;
  ResidentKeep& operator=(const ResidentKeep&) = delete;
  ResidentKeep(ResidentKeep&& other) noexcept : mKept(std::move(other.mKept)) { other.mKept.clear(); }
  ResidentKeep& operator=(ResidentKeep&& other) noexcept {
    if (this != &other) {
      Release();
      mKept = std::move(other.mKept);
      other.mKept.clear();
    }
    return *this;
  }
  ~ResidentKeep() { Release(); }

  void Keep(const void* data, uint size) {
    if (data != nullptr && size != 0) {
      GXPortRetainResident(data, size);
      mKept.push_back(data);
    }
  }
  void Release() {
    for (const void* data : mKept) {
      GXPortReleaseResident(data);
    }
    mKept.clear();
  }

private:
  std::vector< const void* > mKept;
};

struct Level {
  uint32_t id = 0;
  float distanceSq = 0.f;
  CToken pending;
  std::unique_ptr< CModelData > data;
  ResidentKeep resident;
  bool loaded = false;
};

struct Model {
  uint32_t id = 0;
  CToken pending;
  std::unique_ptr< CModelData > data;
  ResidentKeep resident;
  bool loaded = false;
  bool hidden = false;
  int cutout = -1;
  CAABox bounds = CAABox::MakeMaxInvertedBox();
  std::vector< Level > levels;
};

CToken RequestModel(uint32_t id) {
  CToken token = gpSimplePool->GetObj(SObjectTag('CMDL', static_cast< CAssetId >(id)));
  token.Lock();
  return token;
}

bool HasData(std::unique_ptr< CModelData >& data, CToken& pending, uint32_t id) {
  if (data) {
    return true;
  }
  if (!pending.HasReference() || !pending.IsLoaded()) {
    return false;
  }
  data.reset(new CModelData(CStaticRes(static_cast< CAssetId >(id), CVector3f(1.f, 1.f, 1.f))));
  pending.Unlock();
  return true;
}

struct Area;

struct Placed {
  size_t model;
  Area* owner = nullptr;
  CTransform4f xf = CTransform4f::Identity();
  CAABox bounds = CAABox::MakeMaxInvertedBox();
  bool bounded = false;
  std::unique_ptr< CActorLights > lights;
  bool areaLit = false;
  uint32_t volume = 0;
  uint8_t layer = kEveryLayer;
  bool shown = true;
  bool active = true;
  uint32_t platform = 0;
  bool actorTransform = false;
  bool actorVisible = true;
  CTransform4f actorLocal = CTransform4f::Identity();
  CVector3f platformStart = CVector3f::Zero();
  CVector3f dragged = CVector3f::Zero();
  uint32_t follow = 0;
  bool following = false;
  float alpha = 1.f;
  bool modulated = false;
  CModelFlags modulation = CModelFlags::Normal();
  size_t cluster = SIZE_MAX;
  float scaleSq = 1.f;
  int level = -1;
  bool glows = false;
  float glow[3] = {};
  std::vector< Instance::AnimClip > anim;
  size_t clip = 0;
  double clipStart = 0.;
  bool animOnShow = false;
  bool wasShown = false;
  CTransform4f base = CTransform4f::Identity();
  bool sky = false;
  bool worldSky = false;
  float skyRadiance[3] = {};
  float lightmap[3] = {};
  bool driven = false;
  int driverSlot = 0;
  double startAt = 1e300;
  float driverValue = 0.f;
  PortMayaSpline driverSpline;
};

struct DriverStart {
  uint32_t sender;
  uint8_t state;
  size_t item;
  float delay;
};

struct Cluster {
  size_t model;
  std::vector< size_t > members;
  std::unique_ptr< CModel > merged;
  ResidentKeep resident;
  CAABox bounds = CAABox::MakeMaxInvertedBox();
  std::unique_ptr< CActorLights > lights;
  bool areaLit = false;
  bool split = false;
  struct MergedLevel {
    std::unique_ptr< CModel > merged;
    ResidentKeep resident;
    bool lightmapBaked = false;
  };
  std::vector< MergedLevel > levels;
  float scaleSq = 1.f;
  bool lightmapBaked = false;
};
const float kMergedLookup[3] = {0.f, 0.f, 1.f};

struct NodeState {
  struct TargetFlags {
    size_t item;
    bool modulated;
    float alpha;
    CModelFlags flags;
  };
  std::vector<TargetFlags> targetFlags;
  AlphaModulateState modulation;
  bool active = true;
  bool inside = false;
  uint32_t count = 0;
};

struct Trigger {
  uint32_t sender;
  uint8_t state;
  uint8_t action;
  size_t item;
  float delay;
};

struct Pending {
  double due;
  size_t trigger;
};

struct Area {
  bool hasFile = false;
  bool skyOnly = false;
  std::vector< size_t > skyModels;
  bool placed = false;
  std::vector< Instance > instances;
  std::vector< Model > models;
  std::vector< Placed > items;
  std::vector< const Placed* > sorted;
  std::vector< std::pair< const CModel*, const CTransform4f* > > hot;
  std::vector< size_t > drawOrder;
  std::vector< Cluster > clusters;
  bool clustered = false;
  size_t levels = 0;
  size_t levelsLoaded = 0;
  bool clusterLevels = false;
  std::vector< Trigger > triggers;
  std::vector< DriverStart > driverStarts;
  bool gated = false;
  size_t loaded = 0;
  Script script;
  std::vector< NodeState > nodes;
  std::vector< std::vector< size_t > > groups;
  std::vector< int8_t > groupShown;
  std::vector< std::vector< size_t > > edgesFrom;
  std::vector< std::pair< uint32_t, size_t > > hides;
  bool retailEdges = false;
  float camera[3] = {};
  double animTime = 0.;
  bool animated = false;
  double clock = 0.;
  std::vector< Pending > pending;
};

std::unordered_map< uint32_t, Area >& Areas() {
  static auto* const areas = new std::unordered_map< uint32_t, Area >();
  return *areas;
}

int sMode = -1;
int sAreaLights = -1;
float sMinPixels = -1.f;
bool sMergedDraws = true;
bool sFrontToBack = true;
bool sDepthPrepass = false;
#ifdef __ANDROID__
bool sOpaquePrepass = false;
#else
bool sOpaquePrepass = true;
#endif
bool sOffscreenCasters = true;
int sCasterFrame = -1;
uint32_t sCasterCount = 0;
uint32_t sLastCasterCount = 0;
float sLodDistance = -1.f;
bool sResident = false;
std::unordered_map< uint32_t, std::vector< LodLevel > > sLods;
bool sLodsRead = false;
int sDrawnCoarse = 0;
int sDrawnCoarseLast = 0;
uint32_t sGeneration = 0;
uint32_t sQueuedGeneration = 0;
bool sQueued = false;
bool sQueueStale = false;
bool sBuffersReady = false;
bool sWarned = false;
int sDrawn = 0;
int sDrawnLast = 0;
bool sTriggers = false;

struct MaterialValue {
  uint32_t id;
  int material;
  int field;
  float value;
};
std::vector< MaterialValue > sMaterialValues;

const CCubeModel* CubeModel(const Model& model) {
  return model.loaded ? (**model.data->PickStaticModel(CModelData::kWM_Normal)).GetCubeModel() : nullptr;
}

void KeepResident(ResidentKeep& resident, const CCubeModel* cube) {
  if (!sResident || cube == nullptr) {
    return;
  }
  const CCubeModel::ModelInstance& instance = cube->GetModelInstance();
  resident.Keep(instance.GetVertexPointer(), instance.GetVertexSize());
  resident.Keep(instance.GetNormalPointer(), instance.GetNormalSize());
  resident.Keep(instance.GetColorPointer(), instance.GetColorSize());
  resident.Keep(instance.GetTCPointer(), instance.GetTCSize());
  resident.Keep(instance.GetPackedTCPointer(), instance.GetPackedTCSize());
  for (const CCubeSurface* first : {&cube->GetNormalSurfaces(), &cube->GetAlphaSurfaces()}) {
    for (CCubeSurface surface = *first; surface.IsValid(); surface = surface.GetNextSurface()) {
      resident.Keep(surface.GetDisplayList(), surface.GetDisplayListSize());
    }
  }
}

void KeepResident(Model& model) { KeepResident(model.resident, CubeModel(model)); }

const size_t kMergeCopies = 4;
const size_t kMergeVertices = 4096;
const float kMergeCell = 64.f;

using port::ReadBEFloat;
using port::ReadBE32;
using port::WriteBE32;
using port::WriteBEFloat;

struct CmdlSections {
  uint32_t version = 0;
  uint32_t flags = 0;
  size_t matSets = 1;
  std::vector< std::pair< size_t, size_t > > sections;
  size_t positions = 0;
  size_t surfaces = 0;
  size_t surfaceCount = 0;
};

bool ReadCmdl(const std::vector< uint8_t >& data, CmdlSections& out) {
  if (data.size() < 0x2c || ReadBE32(data.data()) != 0xdeadbabe) {
    return false;
  }
  out.version = ReadBE32(&data[4]);
  out.flags = ReadBE32(&data[8]);
  const size_t count = ReadBE32(&data[0x24]);
  const size_t sizesAt = out.version == 1 ? 0x28 : 0x2c;
  out.matSets = out.version >= 2 ? ReadBE32(&data[0x28]) : 1;
  if (sizesAt + count * 4 > data.size()) {
    return false;
  }
  size_t at = (sizesAt + count * 4 + 31) & ~size_t(31);
  for (size_t i = 0; i < count; ++i) {
    const size_t size = ReadBE32(&data[sizesAt + i * 4]);
    if (at + size > data.size()) {
      return false;
    }
    out.sections.emplace_back(at, size);
    at += size;
  }
  out.positions = out.matSets;
  const size_t info = out.positions + 4 + ((out.flags >> 2) & 1);
  if (info >= count || out.sections[info].second < 4) {
    return false;
  }
  out.surfaces = info + 1;
  out.surfaceCount = ReadBE32(&data[out.sections[info].first]);
  return out.surfaces + out.surfaceCount <= count;
}

std::vector< uint8_t > MergeCmdl(const std::vector< uint8_t >& source, const CCubeModel& cube,
                                 const std::vector< const CTransform4f* >& places, const CAABox& bounds,
                                 const std::vector< const float* >& lookups, bool& lightmapBaked) {
  lightmapBaked = false;
  CmdlSections in;
  if (!ReadCmdl(source, in)) {
    return {};
  }
  const bool bakeLightmap = !lookups.empty();
  if (bakeLightmap && lookups.size() != places.size()) {
    return {};
  }
  const size_t copies = places.size();
  const auto [positionsAt, positionsSize] = in.sections[in.positions];
  const auto [normalsAt, normalsSize] = in.sections[in.positions + 1];
  const size_t positionCount = positionsSize / 12;

  struct Surface {
    size_t stride = 0;
    size_t normalAt = 0;
    size_t lightmapAt = SIZE_MAX;
    uint32_t bases[2] = {};
  };
  std::vector< Surface > surfaces(in.surfaceCount);
  int format = -1;
  for (size_t s = 0; s < in.surfaceCount; ++s) {
    const auto [at, size] = in.sections[in.surfaces + s];
    if (size < 0x40) {
      return {};
    }
    const uint8_t* const header = &source[at];
    const uint32_t extra = ReadBE32(header + 0x1c);
    if (extra > size) {
      return {};
    }
    const size_t headerSize = (0x4b + size_t(extra)) & ~size_t(31);
    const size_t listSize = ReadBE32(header + 0x10) & 0x7fffffff;
    if (headerSize + listSize > size) {
      return {};
    }
    const CCubeMaterial material = cube.GetMaterialByIndex(int(ReadBE32(header + 0xc)));
    if (material.PortNeedsModelMatrix()) {
      return {};
    }
    const uint desc = material.GetVertexDesc();
    Surface& surface = surfaces[s];
    surface.normalAt = SIZE_MAX;
    const int lightmapSlot = bakeLightmap ? cube.PortLightmapSlot(int(ReadBE32(header + 0xc))) : -1;
    for (int a = 0; a < 11; ++a) {
      const uint type = (desc >> (a * 2)) & 3;
      if (type == GX_DIRECT || (a < 2 && type == GX_INDEX8)) {
        return {};
      }
      if (a == 1 && type != GX_NONE) {
        surface.normalAt = surface.stride;
      }
      if (lightmapSlot >= 0 && a == 4 + lightmapSlot && type != GX_NONE) {
        if (type != GX_INDEX16 || (lightmapSlot == 0 && (in.flags & 4) != 0)) {
          return {};
        }
        surface.lightmapAt = surface.stride;
      }
      surface.stride += type == GX_INDEX16 ? 2 : type == GX_INDEX8 ? 1 : 0;
    }
    if (lightmapSlot > 6) {
      return {};
    }
    if ((desc & 3) != GX_INDEX16) {
      return {};
    }
    if (extra >= 0x40 && ReadBE32(header + 0x44) == 0x50424958) {
      surface.bases[0] = ReadBE32(header + 0x48);
      surface.bases[1] = ReadBE32(header + 0x4c);
    }
    const uint8_t* const list = header + headerSize;
    for (size_t i = 0; i < listSize;) {
      const uint8_t op = list[i];
      if (op == 0) {
        ++i;
        continue;
      }
      if ((op & 0x80) == 0 || i + 3 > listSize) {
        return {};
      }
      const int fmt = (op & 7) == 4 ? 3 : (op & 7);
      if (format >= 0 && format != fmt) {
        return {};
      }
      format = fmt;
      i += 3 + size_t(list[i + 1] << 8 | list[i + 2]) * surface.stride;
      if (i > listSize) {
        return {};
      }
    }
  }
  const bool nbt = format == 3;
  const size_t frames = nbt && (in.flags & 0x10) != 0 ? 2 : 1;
  const size_t normalSize = nbt ? 12 + 24 * frames : format > 0 ? 6 : 12;
  const size_t normalCount = normalsSize / normalSize;
  if (std::max(positionCount, normalCount) * copies > 0x10000) {
    return {};
  }

  const auto aligned = [](size_t n) { return (n + 31) & ~size_t(31); };
  std::vector< size_t > sizes(in.sections.size());
  for (size_t i = 0; i < sizes.size(); ++i) {
    sizes[i] = in.sections[i].second;
  }
  sizes[in.positions] = aligned(positionCount * 12 * copies);
  sizes[in.positions + 1] = aligned(normalCount * normalSize * copies);
  const size_t uvSection = in.positions + 3;
  const size_t uvCount = in.sections[uvSection].second / 8;
  bool anyLightmap = false;
  for (const Surface& surface : surfaces) {
    anyLightmap = anyLightmap || surface.lightmapAt != SIZE_MAX;
  }
  if (anyLightmap) {
    if (uvCount == 0 || uvCount * (copies + 1) > 0x10000) {
      return {};
    }
    for (const float* lookup : lookups) {
      if (lookup == nullptr || !HasLightmapLookup(lookup)) {
        return {};
      }
    }
    sizes[uvSection] = aligned(uvCount * 8 * (copies + 1));
  }
  std::vector< std::vector< uint8_t > > lists(in.surfaceCount);
  for (size_t s = 0; s < in.surfaceCount; ++s) {
    const uint8_t* const header = &source[in.sections[in.surfaces + s].first];
    const size_t headerSize = (0x4b + ReadBE32(header + 0x1c)) & ~31u;
    const size_t listSize = ReadBE32(header + 0x10) & 0x7fffffff;
    const uint8_t* const list = header + headerSize;
    const Surface& surface = surfaces[s];
    std::vector< uint8_t >& out = lists[s];
    for (size_t copy = 0; copy < copies; ++copy) {
      const bool mirrored = PortRoomGeometryHandedness::Mirrored(*places[copy]);
      const PortRoomGeometryHandedness::PrimitiveLayout layout{
          surface.stride, surface.normalAt,
          size_t(surface.bases[0]) + copy * positionCount,
          size_t(surface.bases[1]) + copy * normalCount,
          surface.lightmapAt, uvCount * (copy + 1)};
      for (size_t i = 0; i < listSize;) {
        if (list[i] == 0) {
          ++i;
          continue;
        }
        const size_t count = size_t(list[i + 1] << 8 | list[i + 2]);
        const uint8_t opcode = list[i];
        const std::span<const uint8_t> vertices(list + i + 3, count * surface.stride);
        if (!PortRoomGeometryHandedness::AppendPrimitive(opcode, count, vertices, layout, mirrored, out)) {
          return {};
        }
        i += 3 + count * surface.stride;
      }
    }
    out.resize(aligned(out.size()), 0);
    sizes[in.surfaces + s] = headerSize + out.size();
  }

  const size_t sizesAt = in.version == 1 ? 0x28 : 0x2c;
  size_t total = aligned(sizesAt + sizes.size() * 4);
  for (const size_t size : sizes) {
    total += size;
  }
  std::vector< uint8_t > out(total, 0);
  std::memcpy(out.data(), source.data(), sizesAt);
  const CVector3f lo = bounds.GetMinPoint();
  const CVector3f hi = bounds.GetMaxPoint();
  const float box[6] = {lo.GetX(), lo.GetY(), lo.GetZ(), hi.GetX(), hi.GetY(), hi.GetZ()};
  for (int i = 0; i < 6; ++i) {
    WriteBEFloat(&out[0xc + i * 4], box[i]);
  }
  size_t at = aligned(sizesAt + sizes.size() * 4);
  for (size_t i = 0; i < sizes.size(); ++i) {
    WriteBE32(&out[sizesAt + i * 4], uint32_t(sizes[i]));
    uint8_t* const dst = &out[at];
    const uint8_t* const src = &source[in.sections[i].first];
    if (i == in.positions) {
      for (size_t copy = 0; copy < copies; ++copy) {
        const CTransform4f& xf = *places[copy];
        for (size_t v = 0; v < positionCount; ++v) {
          const uint8_t* const p = src + v * 12;
          const CVector3f world = xf * CVector3f(ReadBEFloat(p), ReadBEFloat(p + 4), ReadBEFloat(p + 8));
          uint8_t* const q = dst + (copy * positionCount + v) * 12;
          WriteBEFloat(q, world.GetX());
          WriteBEFloat(q + 4, world.GetY());
          WriteBEFloat(q + 8, world.GetZ());
        }
      }
    } else if (i == in.positions + 1) {
      for (size_t copy = 0; copy < copies; ++copy) {
        const CTransform4f& m = *places[copy];
        const float c[9] = {
            m.Get11() * m.Get22() - m.Get12() * m.Get21(), m.Get12() * m.Get20() - m.Get10() * m.Get22(),
            m.Get10() * m.Get21() - m.Get11() * m.Get20(), m.Get02() * m.Get21() - m.Get01() * m.Get22(),
            m.Get00() * m.Get22() - m.Get02() * m.Get20(), m.Get01() * m.Get20() - m.Get00() * m.Get21(),
            m.Get01() * m.Get12() - m.Get02() * m.Get11(), m.Get02() * m.Get10() - m.Get00() * m.Get12(),
            m.Get00() * m.Get11() - m.Get01() * m.Get10()};
        const float sign = m.Get00() * c[0] + m.Get01() * c[1] + m.Get02() * c[2] < 0.f ? -1.f : 1.f;
        for (size_t v = 0; v < normalCount && nbt; ++v) {
          const uint8_t* const p = src + v * normalSize;
          uint8_t* const q = dst + (copy * normalCount + v) * normalSize;
          float n[3], wn[3];
          for (int k = 0; k < 3; ++k) {
            n[k] = ReadBEFloat(p + k * 4);
          }
          for (int r = 0; r < 3; ++r) {
            wn[r] = c[r * 3] * n[0] + c[r * 3 + 1] * n[1] + c[r * 3 + 2] * n[2];
          }
          const float nLength = std::sqrt(wn[0] * wn[0] + wn[1] * wn[1] + wn[2] * wn[2]);
          for (int k = 0; k < 3; ++k) {
            wn[k] = nLength > 0.f ? sign * wn[k] / nLength : 0.f;
            WriteBEFloat(q + k * 4, wn[k]);
          }
          for (size_t f = 0; f < frames; ++f) {
            const size_t bAt = 12 + 24 * f, tAt = 24 + 24 * f;
            float b[3], t[3];
            for (int k = 0; k < 3; ++k) {
              b[k] = ReadBEFloat(p + bAt + k * 4);
              t[k] = ReadBEFloat(p + tAt + k * 4);
            }
            const float handed = (n[1] * t[2] - n[2] * t[1]) * b[0] + (n[2] * t[0] - n[0] * t[2]) * b[1] +
                                         (n[0] * t[1] - n[1] * t[0]) * b[2] < 0.f ? -sign : sign;
            float wt[3];
            const CVector3f moved = *places[copy] * CVector3f(t[0], t[1], t[2]) -
                                    *places[copy] * CVector3f(0.f, 0.f, 0.f);
            wt[0] = moved.GetX();
            wt[1] = moved.GetY();
            wt[2] = moved.GetZ();
            const float tLength = std::sqrt(wt[0] * wt[0] + wt[1] * wt[1] + wt[2] * wt[2]);
            for (int k = 0; k < 3; ++k) {
              wt[k] = tLength > 0.f ? wt[k] / tLength : 0.f;
            }
            const float wb[3] = {(wn[1] * wt[2] - wn[2] * wt[1]) * handed, (wn[2] * wt[0] - wn[0] * wt[2]) * handed,
                                 (wn[0] * wt[1] - wn[1] * wt[0]) * handed};
            for (int k = 0; k < 3; ++k) {
              WriteBEFloat(q + bAt + k * 4, wb[k]);
              WriteBEFloat(q + tAt + k * 4, wt[k]);
            }
          }
        }
        for (size_t v = 0; v < normalCount && !nbt; ++v) {
          const uint8_t* const p = src + v * normalSize;
          float n[3];
          for (int k = 0; k < 3; ++k) {
            n[k] = format > 0 ? float(int16_t(p[k * 2] << 8 | p[k * 2 + 1])) / 16384.f : ReadBEFloat(p + k * 4);
          }
          float w[3];
          for (int r = 0; r < 3; ++r) {
            w[r] = c[r * 3] * n[0] + c[r * 3 + 1] * n[1] + c[r * 3 + 2] * n[2];
          }
          const float length = std::sqrt(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
          uint8_t* const q = dst + (copy * normalCount + v) * normalSize;
          for (int k = 0; k < 3; ++k) {
            const float value = length > 0.f ? sign * w[k] / length : 0.f;
            if (format > 0) {
              const int16_t s = int16_t(std::clamp(std::lround(value * 16384.f), -32768l, 32767l));
              q[k * 2] = uint8_t(uint16_t(s) >> 8);
              q[k * 2 + 1] = uint8_t(s);
            } else {
              WriteBEFloat(q + k * 4, value);
            }
          }
        }
      }
    } else if (anyLightmap && i == uvSection) {
      std::memcpy(dst, src, uvCount * 8);
      for (size_t copy = 0; copy < copies; ++copy) {
        const float* const lookup = lookups[copy];
        uint8_t* const q = dst + uvCount * 8 * (copy + 1);
        for (size_t v = 0; v < uvCount; ++v) {
          WriteBEFloat(q + v * 8, lookup[0] + ReadBEFloat(src + v * 8) * lookup[2]);
          WriteBEFloat(q + v * 8 + 4, lookup[1] + ReadBEFloat(src + v * 8 + 4) * lookup[2]);
        }
      }
    } else if (i >= in.surfaces && i < in.surfaces + in.surfaceCount) {
      const size_t s = i - in.surfaces;
      const uint32_t extra = ReadBE32(src + 0x1c);
      const size_t headerSize = (0x4b + size_t(extra)) & ~size_t(31);
      std::memcpy(dst, src, headerSize);
      const CVector3f centre = bounds.GetCenterPoint();
      WriteBEFloat(dst, centre.GetX());
      WriteBEFloat(dst + 4, centre.GetY());
      WriteBEFloat(dst + 8, centre.GetZ());
      WriteBE32(dst + 0x10, (ReadBE32(src + 0x10) & 0x80000000) | uint32_t(lists[s].size()));
      if (extra != 0) {
        for (int k = 0; k < 6; ++k) {
          WriteBEFloat(dst + 0x2c + k * 4, box[k]);
        }
      }
      if (surfaces[s].bases[0] != 0 || surfaces[s].bases[1] != 0) {
        WriteBE32(dst + 0x48, 0);
        WriteBE32(dst + 0x4c, 0);
      }
      std::memcpy(dst + headerSize, lists[s].data(), lists[s].size());
    } else {
      std::memcpy(dst, src, in.sections[i].second);
    }
    at += sizes[i];
  }
  lightmapBaked = anyLightmap;
  return out;
}

std::vector< uint8_t > ReadCmdlFile(uint32_t id) {
  std::vector< uint8_t > bytes;
  const SObjectTag tag('CMDL', static_cast< CAssetId >(id));
  CResLoader& loader = gpResourceFactory->GetResLoader();
  if (loader.ResourceExists(tag) &&
      loader.GetResourceCompression(tag) == CResLoader::kCompressionType_Uncompressed) {
    char* data = nullptr;
    int length = 0;
    loader.LoadMemResourceSync(tag, &data, &length);
    if (data != nullptr && length > 0) {
      bytes.assign(reinterpret_cast< uint8_t* >(data), reinterpret_cast< uint8_t* >(data) + length);
    }
    delete[] data;
  }
  return bytes;
}

void BuildClusters(Area& area) {
  area.clustered = true;
  if (!port::EnvFlag("MP_ROOM_GEO_MERGE", true)) {
    return;
  }
  std::vector< size_t > copies(area.models.size(), 0);
  const auto mergeable = [&](const Placed& item) {
    return item.layer == kEveryLayer && item.platform == 0 && item.follow == 0 && item.active && !item.glows &&
           item.anim.empty() && !item.sky && !item.driven;
  };
  std::vector< bool > linked(area.items.size(), false);
  for (const Trigger& trigger : area.triggers) {
    linked[trigger.item] = true;
  }
  for (const std::vector< size_t >& group : area.groups) {
    for (const size_t i : group) {
      linked[i] = true;
    }
  }
  for (size_t i = 0; i < area.items.size(); ++i) {
    if (!linked[i] && mergeable(area.items[i])) {
      ++copies[area.items[i].model];
    }
  }
  std::unordered_map< uint64_t, std::vector< size_t > > cells;
  std::vector< uint64_t > order;
  for (size_t i = 0; i < area.items.size(); ++i) {
    const Placed& item = area.items[i];
    const Model& model = area.models[item.model];
    if (linked[i] || !mergeable(item) || copies[item.model] < kMergeCopies || !model.loaded) {
      continue;
    }
    const CVector3f at = item.xf.GetTranslation();
    const auto cell = [](float v) {
      return uint64_t(uint16_t(int16_t(std::clamp(std::floor(v / kMergeCell), -32768.f, 32767.f))));
    };
    const uint64_t key = uint64_t(item.model) << 48 | cell(at.GetX()) << 32 | cell(at.GetY()) << 16 | cell(at.GetZ());
    std::vector< size_t >& members = cells[key];
    if (members.empty()) {
      order.push_back(key);
    }
    members.push_back(i);
  }
  std::unordered_map< size_t, std::vector< uint8_t > > sources;
  std::unordered_map< size_t, size_t > perCluster;
  size_t built = 0;
  size_t merged = 0;
  size_t baked = 0;
  for (const uint64_t key : order) {
   std::vector< size_t > groups[2];
   for (const size_t i : cells[key]) {
     groups[HasLightmapLookup(area.items[i].lightmap) ? 1 : 0].push_back(i);
   }
   for (int lit = 0; lit < 2; ++lit) {
    const std::vector< size_t >& members = groups[lit];
    if (members.size() < 2) {
      continue;
    }
    const size_t index = area.items[members.front()].model;
    const Model& model = area.models[index];
    const CModel& cmodel = **model.data->PickStaticModel(CModelData::kWM_Normal);
    const CCubeModel* const cube = cmodel.GetCubeModel();
    if (!perCluster.count(index)) {
      bool ok = cmodel.IsDefinitelyOpaque();
      if (ok) {
        sources[index] = ReadCmdlFile(model.id);
      }
      CmdlSections layout;
      ok = ok && ReadCmdl(sources[index], layout);
      const size_t vertices = ok ? std::max(layout.sections[layout.positions].second / 12,
                                            layout.sections[layout.positions + 1].second / 6) : 0;
      ok = ok && vertices <= kMergeVertices;
      perCluster[index] = ok ? 0x10000 / std::max< size_t >(vertices, 1) : 0;
      const size_t uvs = ok ? layout.sections[layout.positions + 3].second / 8 : 0;
      if (uvs != 0) {
        perCluster[index] = uvs < 0x10000 ? std::min(perCluster[index], 0x10000 / uvs - 1) : 0;
      }
    }
    if (perCluster[index] < 2) {
      continue;
    }
    for (size_t first = 0; first < members.size(); first += perCluster[index]) {
      const size_t last = std::min(members.size(), first + perCluster[index]);
      if (last - first < 2) {
        break;
      }
      Cluster cluster;
      cluster.model = index;
      std::vector< const CTransform4f* > places;
      std::vector< const float* > lookups;
      for (size_t m = first; m < last; ++m) {
        Placed& item = area.items[members[m]];
        cluster.members.push_back(members[m]);
        places.push_back(&item.xf);
        if (lit != 0) {
          lookups.push_back(item.lightmap);
        }
        item.bounds = model.bounds.GetTransformedAABox(item.xf);
        item.bounded = true;
        cluster.bounds.Include(item.bounds);
        cluster.scaleSq = std::max(cluster.scaleSq, item.scaleSq);
      }
      std::vector< uint8_t > bytes =
          MergeCmdl(sources[index], *cube, places, cluster.bounds, lookups, cluster.lightmapBaked);
      if (bytes.empty()) {
        perCluster[index] = 0;
        break;
      }
      rstl::auto_ptr< uchar[] > data(rs_new uchar[bytes.size()]);
      std::memcpy(data.get(), bytes.data(), bytes.size());
      cluster.merged.reset(rs_new CModel(data, int(bytes.size()), *gpSimplePool));
      const_cast< CCubeModel* >(cluster.merged->GetCubeModel())->PortSetAssetId(model.id);
      cluster.merged->Touch(0);
      KeepResident(cluster.resident, cluster.merged->GetCubeModel());
      for (const size_t i : cluster.members) {
        area.items[i].cluster = area.clusters.size();
      }
      merged += cluster.members.size();
      baked += cluster.lightmapBaked ? cluster.members.size() : 0;
      ++built;
      area.clusters.push_back(std::move(cluster));
    }
   }
  }
  if (built != 0) {
    PortLog::Write("room geo: %zu copies merged into %zu models (%zu with their lightmap lookups baked in)\n",
                   merged, built, baked);
  }
}

void BuildClusterLevels(Area& area) {
  area.clusterLevels = true;
  std::unordered_map< uint32_t, std::vector< uint8_t > > sources;
  size_t built = 0;
  for (Cluster& cluster : area.clusters) {
    const Model& model = area.models[cluster.model];
    std::vector< const CTransform4f* > places;
    std::vector< const float* > lookups;
    for (const size_t i : cluster.members) {
      places.push_back(&area.items[i].xf);
      if (HasLightmapLookup(area.items[i].lightmap)) {
        lookups.push_back(area.items[i].lightmap);
      }
    }
    if (lookups.size() != places.size()) {
      lookups.clear();
    }
    for (const Level& level : model.levels) {
      if (!level.loaded) {
        break;
      }
      const CModel& cmodel = **level.data->PickStaticModel(CModelData::kWM_Normal);
      if (!cmodel.IsDefinitelyOpaque()) {
        break;
      }
      if (!sources.count(level.id)) {
        sources[level.id] = ReadCmdlFile(level.id);
      }
      bool levelBaked = false;
      std::vector< uint8_t > bytes =
          MergeCmdl(sources[level.id], *cmodel.GetCubeModel(), places, cluster.bounds, lookups, levelBaked);
      if (bytes.empty()) {
        break;
      }
      rstl::auto_ptr< uchar[] > data(rs_new uchar[bytes.size()]);
      std::memcpy(data.get(), bytes.data(), bytes.size());
      Cluster::MergedLevel merged;
      merged.lightmapBaked = levelBaked;
      merged.merged.reset(rs_new CModel(data, int(bytes.size()), *gpSimplePool));
      const_cast< CCubeModel* >(merged.merged->GetCubeModel())->PortSetAssetId(level.id);
      merged.merged->Touch(0);
      KeepResident(merged.resident, merged.merged->GetCubeModel());
      cluster.levels.push_back(std::move(merged));
      ++built;
    }
  }
  if (built != 0) {
    PortLog::Write("room geo: %zu coarser merged models\n", built);
  }
}

void BindMaterialValues() {
  CCubeModel::PortClearPBROverrides();
  for (const MaterialValue& value : sMaterialValues) {
    bool area = false;
    for (const auto& [mrea, a] : Areas()) {
      for (const Model& model : a.models) {
        if (model.id == value.id) {
          CCubeModel::PortOverridePBR(CubeModel(model), value.material, value.field, value.value);
          area = true;
        }
      }
    }
    if (!area) {
      CCubeModel::PortOverridePBR(CCubeModel::PortFindModel(value.id), value.material, value.field, value.value);
    }
  }
}

using port::ReadAll;

float ClipLength(const Instance::AnimClip& clip) {
  return float(clip.keys.size() / 7 - 1) / clip.fps;
}

CTransform4f Pose(const Instance::AnimClip& clip, double seconds) {
  const size_t frames = clip.keys.size() / 7;
  const float length = ClipLength(clip);
  float t;
  if (clip.loop) {
    t = float(std::fmod(seconds, double(length)));
    t = (t < 0.f ? t + length : t) * clip.fps;
  } else {
    t = float(std::clamp(seconds, 0., double(length))) * clip.fps;
  }
  const size_t i = std::min(size_t(t), frames - 2);
  const float w = std::clamp(t - float(i), 0.f, 1.f);
  const float* const a = clip.keys.data() + 7 * i;
  const float* const b = a + 7;
  const float sign = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3] < 0.f ? -1.f : 1.f;
  float q[4];
  float n = 0.f;
  for (int k = 0; k < 4; ++k) {
    q[k] = a[k] + (sign * b[k] - a[k]) * w;
    n += q[k] * q[k];
  }
  n = n > 0.f ? 1.f / std::sqrt(n) : 0.f;
  const float x = q[0] * n, y = q[1] * n, z = q[2] * n, s = q[3] * n;
  float r[9] = {1.f - 2.f * (y * y + z * z), 2.f * (x * y - s * z), 2.f * (x * z + s * y),
                2.f * (x * y + s * z), 1.f - 2.f * (x * x + z * z), 2.f * (y * z - s * x),
                2.f * (x * z - s * y), 2.f * (y * z + s * x), 1.f - 2.f * (x * x + y * y)};
  if (clip.stretch.size() == frames * 9) {
    const float* const ua = clip.stretch.data() + 9 * i;
    float u[9], m[9];
    for (int k = 0; k < 9; ++k) {
      u[k] = ua[k] + (ua[k + 9] - ua[k]) * w;
    }
    for (int row = 0; row < 3; ++row) {
      for (int col = 0; col < 3; ++col) {
        m[3 * row + col] = r[3 * row] * u[col] + r[3 * row + 1] * u[3 + col] + r[3 * row + 2] * u[6 + col];
      }
    }
    std::copy(m, m + 9, r);
  }
  return CTransform4f(r[0], r[1], r[2], a[4] + (b[4] - a[4]) * w, r[3], r[4], r[5], a[5] + (b[5] - a[5]) * w, r[6],
                      r[7], r[8], a[6] + (b[6] - a[6]) * w);
}

void RegisterNodes(Area& area);

void ResetNodes(Area& area) {
  area.nodes.assign(area.script.nodes.size(), NodeState());
  area.groupShown.clear();
  for (size_t i = 0; i < area.nodes.size(); ++i) {
    area.nodes[i].active = area.script.nodes[i].active;
  }
  RegisterNodes(area);
  for (const ScriptEdge& edge : area.script.edges) {
    if (edge.retail || edge.action != kGroupModulate || edge.from >= area.nodes.size() ||
        edge.to >= area.groups.size()) continue;
    for (size_t i : area.groups[edge.to]) {
      const Placed& item = area.items[i];
      area.nodes[edge.from].targetFlags.push_back({i, item.modulated, item.alpha, item.modulation});
    }
  }
}

void ReadLods() {
  sLodsRead = true;
  sLods.clear();
  for (const std::string& path : PortMods::RoomLodPaths()) {
    std::ifstream in(PortGci::PathFromString(path), std::ios::binary);
    const std::vector< uint8_t > data = ReadAll(in);
    std::vector< Lods > table;
    std::string error;
    if (!in || !ParseLods(data, table, error)) {
      PortLog::Write("room geo: %s: %s\n", path.c_str(), error.empty() ? "cannot read" : error.c_str());
      continue;
    }
    for (Lods& lods : table) {
      sLods[lods.model] = std::move(lods.levels);
    }
  }
}

struct Parsed {
  bool ok = false;
  std::string error;
  std::vector< Instance > instances;
  Script script;
};

Parsed ReadAndParse(const std::string& path) {
  Parsed parsed;
  std::ifstream in(PortGci::PathFromString(path), std::ios::binary);
  const std::vector< uint8_t > data = ReadAll(in);
  parsed.ok = in && Parse(data, parsed.instances, parsed.error, &parsed.script);
  return parsed;
}

struct Prefetched {
  std::string path;
  std::future< Parsed > parsed;
};
std::unordered_map< uint32_t, Prefetched > sPrefetched;
constexpr size_t kMaxPrefetched = 16;

bool sTearingDown = false;

struct LoadTimer {
  uint32_t mrea;
  std::chrono::steady_clock::time_point from = std::chrono::steady_clock::now();
  ~LoadTimer() {
    const double ms = std::chrono::duration< double, std::milli >(std::chrono::steady_clock::now() - from).count();
    if (ms >= 10.0) {
      PortLog::Write("[load] room geo %08X: Load itself took %.0f ms\n", mrea, ms);
    }
  }
};

void Load(uint32_t mrea, Area& area) {
  const LoadTimer timer{mrea};
  if (sTearingDown) {
    return;
  }
  const std::string path = PortMods::RoomGeoPath(mrea);
  if (path.empty() || gpResourceFactory == nullptr) {
    return;
  }
  if (!sLodsRead) {
    ReadLods();
  }
  Parsed parsed;
  const auto prefetched = sPrefetched.find(mrea);
  if (prefetched != sPrefetched.end() && prefetched->second.path == path && prefetched->second.parsed.valid()) {
    parsed = prefetched->second.parsed.get();
  } else {
    parsed = ReadAndParse(path);
  }
  if (prefetched != sPrefetched.end()) {
    sPrefetched.erase(prefetched);
  }
  if (!parsed.ok) {
    PortLog::Write("room geo: %s: %s\n", path.c_str(), parsed.error.empty() ? "cannot read" : parsed.error.c_str());
    area.instances.clear();
    area.script = Script();
    return;
  }
  area.instances = std::move(parsed.instances);
  area.script = std::move(parsed.script);
  std::unordered_map< uint32_t, size_t > index;
  size_t missing = 0;
  std::vector< size_t > itemOf(area.instances.size(), size_t(-1));
  for (const Instance& instance : area.instances) {
    auto found = index.find(instance.model);
    if (found == index.end()) {
      size_t slot = size_t(-1);
      if (gpResourceFactory->GetResourceTypeById(static_cast< CAssetId >(instance.model)) == 'CMDL') {
        slot = area.models.size();
        Model& model = area.models.emplace_back();
        model.id = instance.model;
        model.pending = RequestModel(instance.model);
        const auto lods = sLods.find(instance.model);
        if (lods != sLods.end()) {
          for (const LodLevel& lod : lods->second) {
            if (gpResourceFactory->GetResourceTypeById(static_cast< CAssetId >(lod.model)) != 'CMDL') {
              break;
            }
            Level& level = model.levels.emplace_back();
            level.id = lod.model;
            level.distanceSq = lod.distanceSq;
            level.pending = RequestModel(lod.model);
          }
          area.levels += model.levels.size();
        }
      }
      found = index.emplace(instance.model, slot).first;
    }
    if (found->second == size_t(-1)) {
      ++missing;
      continue;
    }
    itemOf[size_t(&instance - area.instances.data())] = area.items.size();
    Placed& item = area.items.emplace_back();
    item.model = found->second;
    const float* const m = instance.transform;
    item.xf = CTransform4f(m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7], m[8], m[9], m[10], m[11]);
    for (int axis = 0; axis < 3; ++axis) {
      const float sq = m[axis] * m[axis] + m[4 + axis] * m[4 + axis] + m[8 + axis] * m[8 + axis];
      item.scaleSq = axis == 0 ? sq : std::max(item.scaleSq, sq);
    }
    item.scaleSq = std::max(item.scaleSq, 1e-6f);
    item.layer = instance.layer;
    item.shown = item.active = instance.active;
    item.glows = instance.glows;
    item.sky = instance.sky;
    item.worldSky = instance.sky && instance.worldSky;
    std::copy(instance.skyRadiance, instance.skyRadiance + 3, item.skyRadiance);
    std::copy(instance.glow, instance.glow + 3, item.glow);
    std::copy(instance.lightmap, instance.lightmap + 3, item.lightmap);
    item.wasShown = item.shown;
    if (!instance.anim.empty()) {
      item.anim = instance.anim;
      item.animOnShow = instance.animOnShow;
      area.animated = true;
    }
    item.platform = instance.platform;
    item.platformStart =
        CVector3f(instance.platformStart[0], instance.platformStart[1], instance.platformStart[2]);
    area.gated = area.gated || item.layer != kEveryLayer;
    if (instance.group != kNoGroup) {
      if (area.groups.size() <= instance.group) {
        area.groups.resize(size_t(instance.group) + 1);
      }
      area.groups[instance.group].push_back(area.items.size() - 1);
    }
    if (!instance.drivers.empty()) {
      const Instance::Driver& driver = instance.drivers[0];
      if (item.driverSpline.Load(driver.spline.data(), driver.spline.size())) {
        item.driven = true;
        item.driverSlot = driver.slot;
        item.driverValue = item.driverSpline.Eval(item.driverSpline.FirstTime());
        area.driverStarts.push_back({driver.sender & 0x3ffffff, driver.state, area.items.size() - 1, driver.delay});
      }
    }
    for (const Link& link : instance.links) {
      if (link.action == kActorTransform) {
        item.platform = link.sender;
        item.actorTransform = true;
        item.actorLocal = item.xf;
        continue;
      }
      if (link.action == kFollow) {
        item.follow = link.sender;
        continue;
      }
      area.triggers.push_back({link.sender & 0x3ffffff, link.state, link.action, area.items.size() - 1, link.delay});
    }
  }
  for (Placed& item : area.items) {
    item.owner = &area;
  }
  area.hides.clear();
  for (const Script::Hidden& hidden : area.script.hidden) {
    if (itemOf[hidden.instance] != size_t(-1)) {
      area.hides.emplace_back(hidden.editorId, itemOf[hidden.instance]);
    }
  }
  area.edgesFrom.assign(area.script.nodes.size(), {});
  for (size_t i = 0; i < area.script.edges.size(); ++i) {
    const ScriptEdge& edge = area.script.edges[i];
    if (edge.retail) {
      area.retailEdges = true;
    } else {
      area.edgesFrom[edge.from].push_back(i);
    }
  }
  ResetNodes(area);
  sTriggers = sTriggers || !area.triggers.empty() || !area.driverStarts.empty() || area.retailEdges;
  area.instances.clear();
  area.instances.shrink_to_fit();
  area.hasFile = !area.items.empty();
  area.skyOnly = std::all_of(area.items.begin(), area.items.end(), [](const Placed& item) { return item.sky; });
  for (const Placed& item : area.items) {
    if (item.sky && std::find(area.skyModels.begin(), area.skyModels.end(), item.model) == area.skyModels.end()) {
      area.skyModels.push_back(item.model);
    }
  }
  PortLog::Write("room geo: %08X: %zu instance(s) of %zu model(s), %zu without a model, %zu trigger(s), %zu script "
                 "node(s), %zu edge(s), %zu group(s)\n",
                 mrea, area.items.size(), area.models.size(), missing, area.triggers.size(),
                 area.script.nodes.size(), area.script.edges.size(), area.groups.size());
}

void Apply(Area& area, const ScriptEdge& edge, int depth);

void Act(uint32_t mrea, Area& area, const Trigger& trigger) {
  Placed& item = area.items[trigger.item];
  const bool shown = trigger.action == kShow ? true : trigger.action == kHide ? false : !item.shown;
  if (shown != item.shown) {
    char line[96];
    std::snprintf(line, sizeof(line), "room geo: %08X: instance %u %s by %08X\n", mrea, unsigned(trigger.item),
                  shown ? "shown" : "hidden", trigger.sender);
    PortLog::Write(line);
  }
  item.shown = shown;
}

constexpr int kApplyBudget = 4096;
int sApplyBudget = kApplyBudget;
bool sBudgetLogged = false;

void Send(Area& area, uint32_t node, uint8_t event, int depth) {
  if (depth > 32) {
    return;
  }
  if (sApplyBudget <= 0) {
    if (!sBudgetLogged) {
      PortLog::Write("room geo: script loop; stopped after %d edges\n", kApplyBudget);
      sBudgetLogged = true;
    }
    return;
  }
  for (const size_t i : area.edgesFrom[node]) {
    const ScriptEdge& edge = area.script.edges[i];
    if (edge.event == event) {
      Apply(area, edge, depth + 1);
    }
  }
}

void RegisterNodes(Area& area) {
  for (size_t i = 0; i < area.nodes.size(); ++i) {
    const ScriptNode& node = area.script.nodes[i];
    NodeState& state = area.nodes[i];
    if (node.kind == kAlphaModulate && state.modulation.Registered(node.AlphaConfig(), state.active)) {
      sApplyBudget = kApplyBudget;
      Send(area, uint32_t(i), 3, 0);
    }
  }
}

void Apply(Area& area, const ScriptEdge& edge, int depth) {
  --sApplyBudget;
  if (edge.action == kGroupModulate) {
    if (edge.to >= area.groups.size()) {
      return;
    }
    const auto& state = area.nodes[edge.from].modulation;
    const auto config = area.script.nodes[edge.from].AlphaConfig();
    for (size_t i : area.groups[edge.to]) {
      Placed& item = area.items[i];
      if (state.restore) {
        for (const auto& cached : area.nodes[edge.from].targetFlags) {
          if (cached.item != i) continue;
          item.modulated = cached.modulated;
          item.alpha = cached.alpha;
          item.modulation = cached.flags;
          break;
        }
        continue;
      }
      item.modulated = true;
      item.alpha = state.alpha;
      CModelFlags flags = item.alpha == 1.f ? CModelFlags::Normal() : CModelFlags::AlphaBlended(item.alpha);
      flags = flags.DepthCompareUpdate((config.flags & 4) != 0, (config.flags & 8) != 0);
      unsigned extra = flags.GetOtherFlags();
      if (config.flags & 16) extra |= CModelFlags::kF_DepthGreater;
      if ((config.flags & 512) && item.alpha != 1.f) extra |= CModelFlags::kF_DrawNormal;
      item.modulation = CModelFlags(flags, extra);
    }
    return;
  }
  if (edge.action == kGroupNextClip) {
    if (edge.to >= area.groups.size()) {
      return;
    }
    size_t moved = 0;
    for (const size_t i : area.groups[edge.to]) {
      Placed& item = area.items[i];
      if (!item.anim.empty()) {
        item.clip = std::min(item.clip + 1, item.anim.size() - 1);
        item.clipStart = area.animTime;
        ++moved;
      }
    }
    if (moved != 0) {
      PortLog::Write("room geo: group %u: %zu instance(s) on their next clip\n", unsigned(edge.to), moved);
    }
    return;
  }
  if (edge.action == kGroupShow || edge.action == kGroupHide || edge.action == kGroupToggle) {
    if (edge.to >= area.groupShown.size()) {
      area.groupShown.resize(size_t(edge.to) + 1, -1);
    }
    int8_t& group = area.groupShown[edge.to];
    group = edge.action == kGroupShow ? 1 : edge.action == kGroupHide ? 0 : group == 1 ? 0 : 1;
    if (edge.to >= area.groups.size()) {
      return;
    }
    size_t changed = 0;
    for (const size_t i : area.groups[edge.to]) {
      Placed& item = area.items[i];
      const bool shown = edge.action == kGroupShow ? true : edge.action == kGroupHide ? false : !item.shown;
      changed += shown != item.shown;
      item.shown = shown;
    }
    if (changed != 0) {
      PortLog::Write("room geo: group %u: %zu of %zu instance(s) %s\n", unsigned(edge.to), changed,
                     area.groups[edge.to].size(), edge.action == kGroupShow ? "shown" : edge.action == kGroupHide ? "hidden" : "toggled");
    }
    return;
  }
  NodeState& node = area.nodes[edge.to];
  const ScriptNode& kind = area.script.nodes[edge.to];
  switch (edge.action) {
  case kNodeActivate:
    node.active = true;
    return;
  case kNodeDeactivate:
    node.active = false;
    node.inside = false;
    return;
  default:
    break;
  }
  if (!node.active) {
    return;
  }
  if (kind.kind == kAlphaModulate && (edge.action == kIncrement || edge.action == kDecrement)) {
    if (node.modulation.Message(kind.AlphaConfig(), edge.action == kIncrement)) {
      Send(area, edge.to, 3, depth);
    }
    return;
  }
  if (edge.action == kFire && kind.kind == kRelay) {
    Send(area, edge.to, 0, depth);
  } else if (edge.action == kIncrement && kind.kind == kCounter) {
    if (kind.max != 0 && node.count >= kind.max) {
      return;
    }
    ++node.count;
    if (node.count == kind.max) {
      Send(area, edge.to, 2, depth);
    }
    Send(area, edge.to, 0, depth);
  } else if (edge.action == kDecrement && kind.kind == kCounter) {
    if (node.count == 0) {
      return;
    }
    --node.count;
    Send(area, edge.to, node.count == 0 ? 1 : 0, depth);
  }
}

}

void Prefetch(uint32_t mrea) {
  if (GetMode() == Mode::Off || Areas().count(mrea) != 0 || sPrefetched.count(mrea) != 0) {
    return;
  }
  std::string path = PortMods::RoomGeoPath(mrea);
  if (path.empty()) {
    return;
  }
  for (auto it = sPrefetched.begin(); sPrefetched.size() >= kMaxPrefetched && it != sPrefetched.end();) {
    if (it->second.parsed.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
      it = sPrefetched.erase(it);
    } else {
      ++it;
    }
  }
  if (sPrefetched.size() >= kMaxPrefetched) {
    return;
  }
  try {
    std::future< Parsed > parsed = std::async(std::launch::async, ReadAndParse, path);
    sPrefetched.emplace(mrea, Prefetched{std::move(path), std::move(parsed)});
  } catch (...) {
  }
}

void SetLoadedAreas(const uint32_t* mreas, size_t count) {
  auto& areas = Areas();
  if (!sBuffersReady && !sWarned) {
    for (size_t i = 0; i < count; ++i) {
      if (!PortMods::RoomGeoPath(mreas[i]).empty()) {
        PortLog::Write("room geo: not drawn; the game started without room geometry installed. Restart it.\n");
        sWarned = true;
        break;
      }
    }
  }
  if (GetMode() == Mode::Off) {
    CCubeModel::PortClearPBROverrides();
    areas.clear();
    ++sGeneration;
    return;
  }
  sTriggers = false;
  for (auto it = areas.begin(); it != areas.end();) {
    if (std::find(mreas, mreas + count, it->first) == mreas + count) {
      it = areas.erase(it);
      ++sGeneration;
    } else {
      sTriggers = sTriggers || !it->second.triggers.empty() || it->second.retailEdges;
      ++it;
    }
  }
  for (size_t i = 0; i < count; ++i) {
    if (areas.find(mreas[i]) == areas.end()) {
      Load(mreas[i], areas[mreas[i]]);
    }
  }
  for (auto& [mrea, area] : areas) {
    for (const size_t index : area.skyModels) {
      Model& model = area.models[index];
      if (!model.hidden && HasData(model.data, model.pending, model.id) && !model.data->IsLoaded(0)) {
        model.data->Touch(CModelData::kWM_Normal, 0);
      }
    }
  }
  for (auto& [mrea, area] : areas) {
    area.sorted.clear();
  }
  sQueued = false;
  sQueueStale = false;
  sDrawnLast = sDrawn;
  sDrawn = 0;
  sDrawnCoarseLast = sDrawnCoarse;
  sDrawnCoarse = 0;
  if (!sMaterialValues.empty()) {
    BindMaterialValues();
  }
}

namespace {
struct ShadowReceiver {
  const CModel* model;
  const CTransform4f* xf;
  CAABox bounds;
};
std::vector< ShadowReceiver > sShadowReceivers;
}

void ClearShadowReceivers() { sShadowReceivers.clear(); }

void DrawShadowReceivers(const float lo[3], const float hi[3]) {
  CGraphics::DisableAllLights();
  for (const ShadowReceiver& r : sShadowReceivers) {
    const CVector3f& a = r.bounds.GetMinPoint();
    const CVector3f& b = r.bounds.GetMaxPoint();
    if (b.GetX() < lo[0] || a.GetX() > hi[0] || b.GetY() < lo[1] || a.GetY() > hi[1] ||
        b.GetZ() < lo[2] || a.GetZ() > hi[2]) {
      continue;
    }
    const PortRoomGeometryHandedness::CullScope cull(PortRoomGeometryHandedness::Mirrored(*r.xf));
    gpRender->SetModelMatrix(*r.xf);
    r.model->DrawUnsortedParts(CModelFlags::Normal());
  }
}

void ForEachShadowReceiver(const float lo[3], const float hi[3],
                           void (*fn)(void* ctx, const CModel& model, const CTransform4f& xf), void* ctx) {
  for (const ShadowReceiver& r : sShadowReceivers) {
    const CVector3f& a = r.bounds.GetMinPoint();
    const CVector3f& b = r.bounds.GetMaxPoint();
    if (b.GetX() < lo[0] || a.GetX() > hi[0] || b.GetY() < lo[1] || a.GetY() > hi[1] ||
        b.GetZ() < lo[2] || a.GetZ() > hi[2]) {
      continue;
    }
    fn(ctx, *r.model, *r.xf);
  }
}

bool Draw(const CStateManager& mgr, const CGameArea& gameArea, const CFrustumPlanes& frustum) {
  if (GetMode() == Mode::Off) {
    return false;
  }
  auto& areas = Areas();
  const auto found = areas.find(gameArea.GetAreaAssetId());
  if (found == areas.end() || !found->second.hasFile || found->second.skyOnly) {
    return false;
  }
  Area& area = found->second;
  area.sorted.clear();
  area.hot.clear();
  if (!area.placed) {
    for (Placed& item : area.items) {
      item.xf = gameArea.GetTM() * item.xf;
      item.base = item.xf;
    }
    area.placed = true;
  }
  for (Placed& item : area.items) {
    if (item.platform == 0) {
      continue;
    }
    const CActor* const platform =
        TCastToConstPtr< CActor >(mgr.GetObjectById(mgr.GetIdForScript(TEditorId(item.platform))));
    if (item.actorTransform) {
      item.actorVisible = platform != nullptr && platform->GetActive();
      if (platform != nullptr) {
        item.xf = item.base = platform->GetTransform() * item.actorLocal;
        item.bounded = false;
      }
      continue;
    }
    if (platform == nullptr) {
      continue;
    }
    const CVector3f dragged = platform->GetTranslation() - item.platformStart;
    if (dragged != item.dragged) {
      item.xf.AddTranslation(dragged - item.dragged);
      item.base.AddTranslation(dragged - item.dragged);
      item.dragged = dragged;
      item.bounded = false;
    }
  }
  if (area.animated) {
    for (Placed& item : area.items) {
      if (item.anim.empty()) {
        continue;
      }
      if (item.shown && !item.wasShown && item.animOnShow) {
        item.clip = 0;
        item.clipStart = area.animTime;
      }
      item.wasShown = item.shown;
      if (!item.shown) {
        continue;
      }
      while (item.clip + 1 < item.anim.size() && !item.anim[item.clip].loop &&
             area.animTime - item.clipStart >= double(ClipLength(item.anim[item.clip]))) {
        item.clipStart += double(ClipLength(item.anim[item.clip]));
        ++item.clip;
      }
      item.xf = item.base * Pose(item.anim[item.clip], area.animTime - item.clipStart);
      item.bounded = false;
    }
  }
  if (area.loaded != area.models.size()) {
    area.loaded = 0;
    for (Model& model : area.models) {
      if (!model.loaded) {
        if (!HasData(model.data, model.pending, model.id)) {
          continue;
        }
        if (!model.data->IsLoaded(0)) {
          model.data->Touch(CModelData::kWM_Normal, 0);
          continue;
        }
        model.bounds = model.data->GetBounds();
        model.loaded = true;
        KeepResident(model);
      }
      ++area.loaded;
    }
    if (area.loaded != area.models.size() && GetMode() == Mode::Replace) {
      return false;
    }
  }
  if (!area.clustered && area.loaded == area.models.size()) {
    BuildClusters(area);
  }
  if (area.loaded == area.models.size() && area.levelsLoaded != area.levels && LodDistance() > 0.f) {
    area.levelsLoaded = 0;
    for (Model& model : area.models) {
      for (Level& level : model.levels) {
        if (!level.loaded) {
          if (!HasData(level.data, level.pending, level.id)) {
            continue;
          }
          if (!level.data->IsLoaded(0)) {
            level.data->Touch(CModelData::kWM_Normal, 0);
            continue;
          }
          level.loaded = true;
          KeepResident(level.resident, (**level.data->PickStaticModel(CModelData::kWM_Normal)).GetCubeModel());
        }
        ++area.levelsLoaded;
      }
    }
  }
  if (area.clustered && !area.clusterLevels && area.levelsLoaded == area.levels && LodDistance() > 0.f) {
    BuildClusterLevels(area);
  }
  for (Placed& item : area.items) {
    if (item.follow == 0) {
      continue;
    }
    const CScriptDamageableTrigger* const trigger = dynamic_cast< const CScriptDamageableTrigger* >(
        mgr.GetObjectById(mgr.GetIdForScript(TEditorId(item.follow))));
    if (trigger != nullptr && trigger->GetActive()) {
      item.shown = true;
      item.following = true;
      item.alpha = trigger->PortLinkedAlpha();
    } else if (item.following) {
      item.shown = false;
      item.following = false;
    }
  }
  const bool volumes = !AreaLights() && PortRoomEnv::HasVolume(gameArea.GetAreaAssetId());
  const bool lightmapOnly = !AreaLights() && !volumes && PortRoomEnv::HasLightmapOnly(gameArea.GetAreaAssetId());
  const auto bakes = [&](const float* lookup) {
    return volumes || (lightmapOnly && lookup != nullptr && HasLightmapLookup(lookup));
  };
  CScriptLayerManager* const layers =
      area.gated ? const_cast< CStateManager& >(mgr).WorldLayerState().GetPtr() : nullptr;
  if (area.drawOrder.size() != area.items.size()) {
    area.drawOrder.resize(area.items.size());
    for (size_t i = 0; i < area.drawOrder.size(); ++i) {
      area.drawOrder[i] = i;
    }
    std::stable_sort(area.drawOrder.begin(), area.drawOrder.end(),
                     [&](size_t a, size_t b) { return area.items[a].model < area.items[b].model; });
  }
  float minSpan = 0.f;
  const CGraphics::CProjectionState& projection = CGraphics::GetProjectionState();
  if (MinPixels() > 0.f && projection.IsPerspective() && projection.GetNear() > 0.f &&
      CGraphics::GetViewportHeight() > 0) {
    minSpan = MinPixels() * std::fabs(projection.GetTop() - projection.GetBottom()) /
              (projection.GetNear() * float(CGraphics::GetViewportHeight()));
  }
  const CVector3f eye = CGraphics::GetViewPoint();
  const auto distanceSq = [&](const CAABox& bounds) {
    const CVector3f& lo = bounds.GetMinPoint();
    const CVector3f& hi = bounds.GetMaxPoint();
    const float dx = std::max(std::max(lo.GetX() - eye.GetX(), eye.GetX() - hi.GetX()), 0.f);
    const float dy = std::max(std::max(lo.GetY() - eye.GetY(), eye.GetY() - hi.GetY()), 0.f);
    const float dz = std::max(std::max(lo.GetZ() - eye.GetZ(), eye.GetZ() - hi.GetZ()), 0.f);
    return dx * dx + dy * dy + dz * dz;
  };
  const auto tooSmall = [&](const CAABox& bounds) {
    if (minSpan <= 0.f) {
      return false;
    }
    return (bounds.GetMaxPoint() - bounds.GetMinPoint()).Magnitude() < minSpan * std::sqrt(distanceSq(bounds));
  };
  const float lodScale =
      LodDistance() * ((GXPortGetPerformance() & GX_PORT_PERF_COARSE_LOD) != 0 ? 0.5f : 1.f);
  const float lodScaleSq = lodScale * lodScale;
  const auto pickLevel = [&](const Model& model, size_t usable, const CAABox& bounds, float scaleSq) {
    int picked = -1;
    if (usable == 0 || lodScaleSq <= 0.f) {
      return picked;
    }
    const float d = distanceSq(bounds) / scaleSq;
    for (size_t i = 0; i < usable && model.levels[i].distanceSq * lodScaleSq <= d; ++i) {
      if (model.levels[i].loaded) {
        picked = int(i);
      }
    }
    return picked;
  };
  const auto light = [&](std::unique_ptr< CActorLights >& lights, bool& areaLit, const CAABox& bounds, bool baked) {
    if (lights == nullptr || areaLit == baked) {
      lights.reset(new CActorLights(8, CVector3f(0.f, 0.f, 0.f), 4, baked ? 0 : 4));
      if (baked) {
        lights->SetAmbientColor(CColor::White());
      }
      areaLit = !baked;
    }
    if (!baked) {
      lights->BuildAreaLightList(mgr, gameArea, bounds);
    }
    lights->BuildDynamicLightList(mgr, bounds);
  };
  const auto cutout = [](Model& model) {
    const CCubeModel* const cube = model.cutout < 0 ? CubeModel(model) : nullptr;
    if (cube != nullptr) {
      model.cutout = 0;
      for (int i = 0, count = int(cube->PortMaterialCount()); i < count; ++i) {
        if ((cube->GetMaterialByIndex(i).GetFlags() & kStateFlag_AlphaTest) != 0) {
          model.cutout = 1;
          break;
        }
      }
    }
    return model.cutout == 1;
  };
  struct Visible {
    bool cutout;
    float distanceSq;
    const CModel* model;
    const CTransform4f* xf;
    CActorLights* lights;
    const CAABox* bounds;
    const float* glow;
    const float* lightmap;
    const Placed* driven;
    const CModelFlags* flags;
  };
  static std::vector< Visible > visible;
  visible.clear();
  static std::vector< Visible > casters;
  casters.clear();
  static const CTransform4f kIdentity = CTransform4f::Identity();
  const auto add = [&](Model& model, const CModel& drawn, const CTransform4f& xf, CActorLights* lights,
                       const CAABox& bounds, const float* glow = nullptr, const float* lightmap = nullptr,
                        bool inView = true, const Placed* driven = nullptr, const CModelFlags* flags = nullptr) {
    (inView ? visible : casters)
        .push_back({cutout(model), distanceSq(bounds), &drawn, &xf, lights, &bounds, glow, lightmap, driven, flags});
    if (inView && !visible.back().cutout) {
      sShadowReceivers.push_back({&drawn, &xf, bounds});
    }
  };
  const auto inView = [&](Model& model, const CAABox& bounds, bool& casts) {
    if (frustum.BoxInFrustumPlanes(bounds)) {
      return true;
    }
    const float lo[3] = {bounds.GetMinPoint().GetX(), bounds.GetMinPoint().GetY(), bounds.GetMinPoint().GetZ()};
    const float hi[3] = {bounds.GetMaxPoint().GetX(), bounds.GetMaxPoint().GetY(), bounds.GetMaxPoint().GetZ()};
    casts = sOffscreenCasters && GXPortShadowBoxCasts(lo, hi);
    return false;
  };
  for (Cluster& cluster : area.clusters) {
    cluster.split = !sMergedDraws;
    for (const size_t i : cluster.members) {
      cluster.split = cluster.split || !area.items[i].shown;
    }
    bool casts = false;
    if (cluster.split || area.models[cluster.model].hidden || tooSmall(cluster.bounds) ||
        (!inView(area.models[cluster.model], cluster.bounds, casts) && !casts)) {
      continue;
    }
    const int level = pickLevel(area.models[cluster.model], cluster.levels.size(), cluster.bounds, cluster.scaleSq);
    const bool baked = level < 0 ? cluster.lightmapBaked : cluster.levels[level].lightmapBaked;
    const float* const lookup = baked ? kMergedLookup : nullptr;
    light(cluster.lights, cluster.areaLit, cluster.bounds, bakes(lookup));
    add(area.models[cluster.model], level < 0 ? *cluster.merged : *cluster.levels[level].merged, kIdentity,
        cluster.lights.get(), cluster.bounds, nullptr, lookup, !casts);
    if (casts) {
      continue;
    }
    sDrawn += int(cluster.members.size());
    if (level >= 0) {
      sDrawnCoarse += int(cluster.members.size());
    }
  }
  for (const size_t index : area.drawOrder) {
    Placed& item = area.items[index];
    Model& model = area.models[item.model];
    if (item.sky || !model.loaded || model.hidden || !item.shown || !item.actorVisible || item.alpha <= 0.f ||
        (item.cluster != SIZE_MAX && !area.clusters[item.cluster].split)) {
      continue;
    }
    if (item.layer != kEveryLayer && layers != nullptr &&
        !layers->IsLayerActive(gameArea.GetAreaId(), item.layer)) {
      continue;
    }
    if (!item.bounded) {
      item.bounds = model.bounds.GetTransformedAABox(item.xf);
      item.bounded = true;
    }
    bool casts = false;
    if (tooSmall(item.bounds) || (!inView(model, item.bounds, casts) && (!casts || item.alpha < 1.f))) {
      continue;
    }
    const bool baked = bakes(item.lightmap);
    light(item.lights, item.areaLit, item.bounds, baked);
    item.volume = baked ? gameArea.GetAreaAssetId() : 0;
    item.level = pickLevel(model, model.levels.size(), item.bounds, item.scaleSq);
    const CModelData& data = item.level < 0 ? *model.data : *model.levels[item.level].data;
    const CModel& cmodel = **data.PickStaticModel(CModelData::kWM_Normal);
    if (casts) {
      add(model, cmodel, item.xf, item.lights.get(), item.bounds, nullptr, nullptr, false, item.driven ? &item : nullptr);
      continue;
    }
    if (item.level >= 0) {
      ++sDrawnCoarse;
    }
    if (item.modulated) {
      const auto plan = PlanAlphaRender(item.alpha, (item.modulation.GetOtherFlags() & CModelFlags::kF_DrawNormal) != 0);
      if (plan.unsorted) {
        add(model, cmodel, item.xf, item.lights.get(), item.bounds, item.glows ? item.glow : nullptr,
            item.lightmap, true, item.driven ? &item : nullptr, &item.modulation);
      }
      if (plan.sortedOpaque || !cmodel.IsDefinitelyOpaque()) area.sorted.push_back(&item);
      ++sDrawn;
      continue;
    }
    if (item.alpha < 1.f) {
      area.sorted.push_back(&item);
      ++sDrawn;
      continue;
    }
    add(model, cmodel, item.xf, item.lights.get(), item.bounds, item.glows ? item.glow : nullptr, item.lightmap, true,
        item.driven ? &item : nullptr);
    if (!cmodel.IsDefinitelyOpaque()) {
      area.sorted.push_back(&item);
    }
    ++sDrawn;
  }
  if (sFrontToBack) {
    std::stable_sort(visible.begin(), visible.end(), [](const Visible& a, const Visible& b) {
      return a.cutout != b.cutout ? b.cutout : a.distanceSq < b.distanceSq;
    });
  }
  for (const Visible& draw : visible) {
    area.hot.emplace_back(draw.model, draw.xf);
  }
  const auto drawOne = [&](const Visible& draw) {
    const PortRoomGeometryHandedness::CullScope cull(PortRoomGeometryHandedness::Mirrored(*draw.xf));
    if (bakes(draw.lightmap)) {
      const CVector3f centre = draw.bounds->GetCenterPoint();
      const float at[3] = {centre.GetX(), centre.GetY(), centre.GetZ()};
      PortRoomEnv::SetVolumeHint(gameArea.GetAreaAssetId(), at);
      static const float kNone[3] = {};
      PortRoomEnv::SetLightmapHint(draw.lightmap != nullptr ? draw.lightmap : kNone);
    }
    gpRender->SetModelMatrix(*draw.xf);
    draw.lights->ActivateLights();
    if (draw.glow != nullptr) {
      CCubeModel::PortSetGlow(draw.glow);
    }
    if (draw.driven != nullptr) {
      CCubeModel::PortSetKindParam(draw.driven->driverSlot, draw.driven->driverValue);
    }
    draw.model->DrawUnsortedParts(draw.flags != nullptr ? *draw.flags : CModelFlags::Normal());
    if (draw.driven != nullptr) {
      CCubeModel::PortSetKindParam(-1, 0.f);
    }
    if (draw.glow != nullptr) {
      CCubeModel::PortSetGlow(nullptr);
    }
  };
  auto firstPrepass = visible.end();
  if (sOpaquePrepass) {
    firstPrepass = visible.begin();
  } else if (sFrontToBack && sDepthPrepass) {
    firstPrepass = std::find_if(visible.begin(), visible.end(), [](const Visible& v) { return v.cutout; });
  }
  std::for_each(visible.begin(), firstPrepass, drawOne);
  if (firstPrepass != visible.end()) {
    GXPortSetDepthPrepass(1);
    std::for_each(firstPrepass, visible.end(), drawOne);
    GXPortSetDepthPrepass(2);
    std::for_each(firstPrepass, visible.end(), drawOne);
    GXPortSetDepthPrepass(0);
  }
  if (sCasterFrame != CGraphics::GetFrameCounter()) {
    sCasterFrame = CGraphics::GetFrameCounter();
    sLastCasterCount = sCasterCount;
    sCasterCount = 0;
  }
  sCasterCount += static_cast< uint32_t >(casters.size());
  if (!casters.empty()) {
    GXPortSetShadowCasterOnly(GX_TRUE);
    std::for_each(casters.begin(), casters.end(), drawOne);
    GXPortSetShadowCasterOnly(GX_FALSE);
  }
  gpRender->SetAmbientColor(CColor::White());
  CGraphics::DisableAllLights();
  if (volumes || lightmapOnly) {
    PortRoomEnv::ClearVolumeHint();
  }
  return GetMode() == Mode::Replace;
}

void DrawThermalHot(const CStateManager&, const CGameArea& gameArea, const CFrustumPlanes&) {
  const auto found = Areas().find(gameArea.GetAreaAssetId());
  if (found == Areas().end()) {
    return;
  }
  CCubeModel::PortSetThermalPass(PortVisorMesh::kTP_Hot);
  CCubeModel::PortSetThermalOverrideConstants(1.f, 0.2509804f);
  CGraphics::DisableAllLights();
  for (const auto& [model, xf] : found->second.hot) {
    const CCubeModel* const cube = model->GetCubeModel();
    if (cube == nullptr || !cube->TryLockTextures()) {
      continue;
    }
    gpRender->SetModelMatrix(*xf);
    cube->PortDrawThermalOverride(nullptr, nullptr, CModelFlags::Normal(), kSS_All);
  }
  CCubeModel::PortClearThermalOverride();
  CCubeModel::PortSetThermalPass(PortVisorMesh::kTP_None);
}

void AddSorted(const CGameArea& gameArea) {
  const auto found = Areas().find(gameArea.GetAreaAssetId());
  if (found == Areas().end()) {
    return;
  }
  if (sQueued && sQueuedGeneration != sGeneration) {
    sQueueStale = true;
  }
  sQueued = true;
  sQueuedGeneration = sGeneration;
  const CVector3f forward = CGraphics::GetViewMatrix().GetForward();
  for (const Placed* item : found->second.sorted) {
    gpRender->AddDrawable(item, item->bounds.ClosestPointAlongVector(forward), item->bounds, kDrawableType,
                          IRenderer::kDS_SortedCallback);
  }
}

void DrawSorted(const void* drawable) {
  if (sQueueStale || sQueuedGeneration != sGeneration) {
    return;
  }
  const Placed& item = *static_cast< const Placed* >(drawable);
  if (item.owner == nullptr) {
    return;
  }
  const Model& model = item.owner->models[item.model];
  if (!model.loaded) {
    return;
  }
  if (item.volume != 0) {
    const CVector3f centre = item.bounds.GetCenterPoint();
    const float at[3] = {centre.GetX(), centre.GetY(), centre.GetZ()};
    PortRoomEnv::SetVolumeHint(item.volume, at);
    PortRoomEnv::SetLightmapHint(item.lightmap);
  }
  const PortRoomGeometryHandedness::CullScope cull(PortRoomGeometryHandedness::Mirrored(item.xf));
  gpRender->SetModelMatrix(item.xf);
  item.lights->ActivateLights();
  const CModelData& data =
      item.level >= 0 && size_t(item.level) < model.levels.size() ? *model.levels[item.level].data : *model.data;
  const CModel& cmodel = **data.PickStaticModel(CModelData::kWM_Normal);
  if (item.glows) {
    CCubeModel::PortSetGlow(item.glow);
  }
  if (item.driven) {
    CCubeModel::PortSetKindParam(item.driverSlot, item.driverValue);
  }
  if (item.modulated) {
    const auto plan = PlanAlphaRender(item.alpha, (item.modulation.GetOtherFlags() & CModelFlags::kF_DrawNormal) != 0);
    const CModelFlags flags(item.modulation, item.modulation.GetOtherFlags() & ~CModelFlags::kF_DrawNormal);
    if (plan.depthOpaque) {
      GXPortSetDepthPrepass(1);
      cmodel.DrawUnsortedParts(flags.DepthCompareUpdate((flags.GetOtherFlags() & CModelFlags::kF_DepthCompare) != 0, true));
      GXPortSetDepthPrepass(0);
    }
    if (plan.sortedOpaque) cmodel.DrawUnsortedParts(flags);
    if (plan.visible) cmodel.DrawSortedParts(flags);
  } else if (item.alpha < 1.f) {
    cmodel.Draw(CModelFlags(CModelFlags::kT_Blend, item.alpha));
  } else {
    cmodel.DrawSortedParts(CModelFlags::Normal());
  }
  if (item.driven) {
    CCubeModel::PortSetKindParam(-1, 0.f);
  }
  if (item.glows) {
    CCubeModel::PortSetGlow(nullptr);
  }
  gpRender->SetAmbientColor(CColor::White());
  CGraphics::DisableAllLights();
  if (item.volume != 0) {
    PortRoomEnv::ClearVolumeHint();
  }
}

bool sReplacingArea = false;

bool Hides(const CGameArea& gameArea, uint32_t editorId) {
  if (GetMode() == Mode::Off) {
    return false;
  }
  auto& areas = Areas();
  const auto found = areas.find(gameArea.GetAreaAssetId());
  if (found == areas.end() || !found->second.hasFile || found->second.hides.empty()) {
    return false;
  }
  const CScriptLayerManager* const layers =
      gpGameState != nullptr ? gpGameState->CurrentWorldState().GetLayerState().GetPtr() : nullptr;
  for (const auto& [id, at] : found->second.hides) {
    const Placed& item = found->second.items[at];
    if (id == editorId && item.shown && item.actorVisible &&
        (item.layer == kEveryLayer || layers == nullptr ||
         layers->IsLayerActive(gameArea.GetAreaId(), item.layer))) {
      return true;
    }
  }
  return false;
}

template < typename Fn >
void ForEachSky(const CGameArea& gameArea, bool world, Fn&& fn) {
  if (GetMode() == Mode::Off || gpGameState == nullptr) {
    return;
  }
  auto& areas = Areas();
  const auto found = areas.find(gameArea.GetAreaAssetId());
  if (found == areas.end() || !found->second.hasFile) {
    return;
  }
  const Area& area = found->second;
  const CScriptLayerManager* const layers = gpGameState->CurrentWorldState().GetLayerState().GetPtr();
  for (const Placed& item : area.items) {
    if (!item.sky || item.worldSky != world || !item.shown || area.models[item.model].hidden ||
        (item.layer != kEveryLayer && layers != nullptr && !layers->IsLayerActive(gameArea.GetAreaId(), item.layer))) {
      continue;
    }
    if (!fn(area, item)) {
      return;
    }
  }
}

int Skies(const CGameArea& gameArea, SkyLayer (&out)[kMaxSkyLayers], bool world) {
  int count = 0;
  bool loading = false;
  float corners[kMaxSkyLayers];
  float largest = 0.f;
  ForEachSky(gameArea, world, [&](const Area& area, const Placed& item) {
    Model& model = const_cast< Model& >(area.models[item.model]);
    if (!HasData(model.data, model.pending, model.id)) {
      loading = true;
      return true;
    }
    if (!model.data->IsLoaded(0)) {
      model.data->Touch(CModelData::kWM_Normal, 0);
      loading = true;
      return true;
    }
    if (count == kMaxSkyLayers) {
      return false;
    }
    SkyLayer& layer = out[count];
    layer.model = &**model.data->PickStaticModel(CModelData::kWM_Normal);
    layer.orient = area.placed ? item.xf : gameArea.GetTM() * item.xf;
    layer.orient.SetTranslation(CVector3f::Zero());
    std::copy(item.skyRadiance, item.skyRadiance + 3, layer.radiance);
    const CAABox& box = layer.model->GetBoundingBox();
    corners[count] = std::max(box.GetMinPoint().Magnitude(), box.GetMaxPoint().Magnitude()) *
                     std::max({layer.orient.GetColumn(kDX).Magnitude(), layer.orient.GetColumn(kDY).Magnitude(),
                               layer.orient.GetColumn(kDZ).Magnitude()});
    largest = std::max(largest, corners[count]);
    ++count;
    return true;
  });
  if (loading) {
    return 0;
  }
  for (int i = 0; i < count; ++i) {
    for (int j = i; j > 0 && corners[j] > corners[j - 1]; --j) {
      std::swap(corners[j], corners[j - 1]);
      std::swap(out[j], out[j - 1]);
    }
  }
  if (largest > 0.f) {
    const CTransform4f fit = CTransform4f::Scale(0.5f * CGraphics::GetProjectionState().GetFar() / largest);
    for (int i = 0; i < count; ++i) {
      out[i].orient = out[i].orient * fit;
    }
  }
  return count;
}

bool HasSky(const CGameArea& gameArea) {
  bool has = false;
  ForEachSky(gameArea, false, [&](const Area&, const Placed&) {
    has = true;
    return false;
  });
  return has;
}

uint32_t sSkyDrawnFor = 0;

bool HidesSky(const CGameArea& gameArea, const CActor& actor) {
  constexpr float kDomeSize = 250.f;
  if (sSkyDrawnFor == 0 || TCastToConstPtr< CScriptActor >(&actor) == nullptr || !actor.HasModelData()) {
    return false;
  }
  const CAABox box = actor.GetModelData()->GetBounds();
  const CVector3f size = box.GetMaxPoint() - box.GetMinPoint();
  float extents[3] = {std::fabs(size.GetX()), std::fabs(size.GetY()), std::fabs(size.GetZ())};
  std::sort(extents, extents + 3);
  return extents[1] > kDomeSize && HasSky(gameArea);
}

void OnScriptState(CStateManager& mgr, uint32_t editorId, int state) {
  const TAreaId areaId(int((editorId >> 16) & 0x3ff));
  const CWorld* const world = mgr.GetWorld();
  if (world == nullptr || areaId.Value() >= world->GetNumAreas() || !world->GetArea(areaId)->IsLoaded()) {
    return;
  }
  const uint32_t mrea = world->GetArea(areaId)->GetAreaAssetId();
  PortRoomEnv::OnScriptState(mrea, editorId & 0x3ffffff, state);
  if (GetMode() == Mode::Off) {
    return;
  }
  auto& areas = Areas();
  auto found = areas.find(mrea);
  if (found == areas.end()) {
    found = areas.emplace(mrea, Area()).first;
    Load(mrea, found->second);
  }
  if (!sTriggers) {
    return;
  }
  Area& area = found->second;
  const uint32_t sender = editorId & 0x3ffffff;
  for (size_t i = 0; i < area.triggers.size(); ++i) {
    const Trigger& trigger = area.triggers[i];
    if (trigger.sender != sender || trigger.state != state) {
      continue;
    }
    if (trigger.delay > 0.f) {
      std::erase_if(area.pending, [&](const Pending& p) { return p.trigger == i; });
      area.pending.push_back({area.clock + trigger.delay, i});
      continue;
    }
    Act(mrea, area, trigger);
  }
  for (const DriverStart& start : area.driverStarts) {
    if (start.sender == sender && start.state == state) {
      area.items[start.item].startAt = area.clock + start.delay;
    }
  }
  if (area.retailEdges) {
    for (const ScriptEdge& edge : area.script.edges) {
      if (edge.retail && (edge.from & 0x3ffffff) == sender && edge.event == state) {
        sApplyBudget = kApplyBudget;
        Apply(area, edge, 0);
      }
    }
  }
}

void Think(CStateManager& mgr, float dt) {
  const CWorld* const world = mgr.GetWorld();
  if (GetMode() == Mode::Off || world == nullptr) {
    return;
  }
  auto& areas = Areas();
  bool any = false;
  for (auto& [mrea, area] : areas) {
    any = any || !area.script.nodes.empty();
    if (area.animated) {
      area.animTime += dt;
    }
    area.clock += dt;
    while (!area.pending.empty()) {
      const auto next = std::min_element(area.pending.begin(), area.pending.end(),
                                         [](const Pending& a, const Pending& b) { return a.due < b.due; });
      if (next->due > area.clock) {
        break;
      }
      const size_t trigger = next->trigger;
      area.pending.erase(next);
      Act(mrea, area, area.triggers[trigger]);
    }
    for (const DriverStart& start : area.driverStarts) {
      Placed& item = area.items[start.item];
      item.startAt = DriverStartAt(item.shown, item.startAt, area.clock);
      item.driverValue = item.driverSpline.Eval(
          item.driverSpline.FirstTime() + float(std::max(0., area.clock - item.startAt)));
    }
  }
  if (!any) {
    return;
  }
  const CVector3f camera = mgr.CameraManager()->CurrentCamera(mgr).GetTranslation();
  for (int i = 0; i < world->GetNumAreas(); ++i) {
    const CGameArea* const gameArea = world->GetArea(TAreaId(i));
    if (!gameArea->IsLoaded()) {
      continue;
    }
    const auto found = areas.find(gameArea->GetAreaAssetId());
    if (found == areas.end() || found->second.script.nodes.empty()) {
      continue;
    }
    Area& area = found->second;
    const CVector3f local = gameArea->GetInverseTransform() * camera;
    const float at[3] = {local.GetX(), local.GetY(), local.GetZ()};
    std::memcpy(area.camera, at, sizeof(at));
    for (size_t n = 0; n < area.nodes.size(); ++n) {
      const ScriptNode& node = area.script.nodes[n];
      NodeState& state = area.nodes[n];
      if (node.kind == kAlphaModulate && state.active && state.modulation.enabled) {
        const bool ended = state.modulation.Tick(node.AlphaConfig(), dt);
        sApplyBudget = kApplyBudget;
        Send(area, uint32_t(n), 3, 0);
        if (ended) Send(area, uint32_t(n), 2, 0);
      }
      if (node.kind != kCameraVolume || !state.active) {
        continue;
      }
      const float d[3] = {at[0] - node.centre[0], at[1] - node.centre[1], at[2] - node.centre[2]};
      bool inside = true;
      for (int axis = 0; axis < 3 && inside; ++axis) {
        const float* const a = node.axes + 3 * axis;
        inside = std::fabs(d[0] * a[0] + d[1] * a[1] + d[2] * a[2]) <= node.half[axis];
      }
      if (inside != state.inside) {
        state.inside = inside;
        sApplyBudget = kApplyBudget;
        Send(area, uint32_t(n), inside ? 0 : 1, 0);
      }
    }
  }
}

std::string ScriptInfo() {
  std::string out;
  char line[200];
  for (const auto& [mrea, area] : Areas()) {
    if (area.script.nodes.empty()) {
      continue;
    }
    std::snprintf(line, sizeof(line), "%08X: camera %.1f %.1f %.1f, %zu node(s), %zu group(s)\n", mrea,
                  area.camera[0], area.camera[1], area.camera[2], area.nodes.size(), area.groups.size());
    out += line;
    for (size_t n = 0; n < area.nodes.size(); ++n) {
      const ScriptNode& node = area.script.nodes[n];
      const NodeState& state = area.nodes[n];
      if (node.kind == kCameraVolume) {
        std::snprintf(line, sizeof(line), "  %zu volume%s%s at %.1f %.1f %.1f, half %.1f %.1f %.1f\n", n,
                      state.active ? "" : " (off)", state.inside ? " CAMERA IN" : "", node.centre[0],
                      node.centre[1], node.centre[2], node.half[0], node.half[1], node.half[2]);
      } else {
        std::snprintf(line, sizeof(line), "  %zu %s%s %u/%u\n", n, node.kind == kCounter ? "counter" : "relay",
                      state.active ? "" : " (off)", state.count, node.max);
      }
      out += line;
    }
    for (const ScriptEdge& edge : area.script.edges) {
      std::snprintf(line, sizeof(line), "  edge %s%u event %u -> %s %u action %u\n", edge.retail ? "retail " : "",
                    edge.from, edge.event, (edge.action >= kGroupShow && edge.action <= kGroupToggle) || edge.action == kGroupNextClip ? "group" : "node", edge.to, edge.action);
      out += line;
    }
    for (size_t g = 0; g < std::max(area.groups.size(), area.groupShown.size()); ++g) {
      size_t shown = 0, size = 0;
      if (g < area.groups.size()) {
        for (const size_t i : area.groups[g]) {
          shown += area.items[i].shown;
        }
        size = area.groups[g].size();
      }
      const int set = g < area.groupShown.size() ? area.groupShown[g] : -1;
      std::snprintf(line, sizeof(line), "  group %zu: %zu of %zu shown%s\n", g, shown, size,
                    set < 0 ? "" : set ? " (script: show)" : " (script: hide)");
      out += line;
    }
  }
  return out;
}

int SetGroupShown(uint32_t group, bool shown) {
  int count = 0;
  for (auto& [mrea, area] : Areas()) {
    if (group < area.groupShown.size()) {
      area.groupShown[group] = shown ? 1 : 0;
    }
    if (group < area.groups.size()) {
      for (const size_t i : area.groups[group]) {
        area.items[i].shown = shown;
        ++count;
      }
    }
  }
  return count;
}

int GroupShown(uint32_t mrea, uint32_t group) {
  const auto area = Areas().find(mrea);
  return area == Areas().end() || group >= area->second.groupShown.size() ? -1 : area->second.groupShown[group];
}

void ResetScriptState() {
  for (auto& [mrea, area] : Areas()) {
    area.animTime = 0.;
    area.clock = 0.;
    area.pending.clear();
    for (Placed& item : area.items) {
      item.shown = item.active;
      item.wasShown = item.shown;
      item.clip = 0;
      item.clipStart = 0.;
      item.following = false;
      item.alpha = 1.f;
      item.modulated = false;
      item.modulation = CModelFlags::Normal();
      if (item.driven) {
        item.startAt = 1e300;
        item.driverValue = item.driverSpline.Eval(item.driverSpline.FirstTime());
      }
    }
    ResetNodes(area);
  }
}

std::string At(const CVector3f& point, float margin) {
  std::string out;
  char line[160];
  for (const auto& [mrea, area] : Areas()) {
    for (const Placed& item : area.items) {
      const Model& model = area.models[item.model];
      if (!item.bounded && (!area.placed || !model.loaded)) {
        continue;
      }
      const CAABox bounds = item.bounded ? item.bounds : model.bounds.GetTransformedAABox(item.xf);
      const CVector3f lo = bounds.GetMinPoint();
      const CVector3f hi = bounds.GetMaxPoint();
      if (point.GetX() < lo.GetX() - margin || point.GetX() > hi.GetX() + margin ||
          point.GetY() < lo.GetY() - margin || point.GetY() > hi.GetY() + margin ||
          point.GetZ() < lo.GetZ() - margin || point.GetZ() > hi.GetZ() + margin) {
        continue;
      }
      std::snprintf(line, sizeof(line), "%08X in %08X: (%.1f, %.1f, %.1f) to (%.1f, %.1f, %.1f)%s\n", model.id,
                    mrea, lo.GetX(), lo.GetY(), lo.GetZ(), hi.GetX(), hi.GetY(), hi.GetZ(),
                    model.hidden ? " hidden" : "");
      out += line;
    }
  }
  return out;
}

int SetHidden(uint32_t id, bool hidden) {
  int count = 0;
  for (auto& [mrea, area] : Areas()) {
    for (Model& model : area.models) {
      if (id == 0 || model.id == id) {
        model.hidden = hidden;
        ++count;
      }
    }
  }
  return count;
}

uint32_t Pick(const CVector3f& origin, const CVector3f& direction, std::string& out) {
  struct Hit {
    float key;
    bool inside;
    uint32_t mrea;
    const Placed* item;
  };
  std::vector< Hit > hits;
  const float o[3] = {origin.GetX(), origin.GetY(), origin.GetZ()};
  const float d[3] = {direction.GetX(), direction.GetY(), direction.GetZ()};
  for (const auto& [mrea, area] : Areas()) {
    for (const Placed& item : area.items) {
      if (!item.bounded || area.models[item.model].hidden || !item.shown) {
        continue;
      }
      const CVector3f lo = item.bounds.GetMinPoint();
      const CVector3f hi = item.bounds.GetMaxPoint();
      const float l[3] = {lo.GetX(), lo.GetY(), lo.GetZ()};
      const float h[3] = {hi.GetX(), hi.GetY(), hi.GetZ()};
      float enter = -3.4e38f;
      float leave = 3.4e38f;
      bool miss = false;
      for (int axis = 0; axis < 3 && !miss; ++axis) {
        if (std::fabs(d[axis]) < 1e-8f) {
          miss = o[axis] < l[axis] || o[axis] > h[axis];
          continue;
        }
        float t0 = (l[axis] - o[axis]) / d[axis];
        float t1 = (h[axis] - o[axis]) / d[axis];
        if (t0 > t1) {
          std::swap(t0, t1);
        }
        enter = std::max(enter, t0);
        leave = std::min(leave, t1);
      }
      if (miss || enter > leave || leave < 0.f) {
        continue;
      }
      const bool inside = enter <= 0.f;
      hits.push_back({inside ? (h[0] - l[0]) * (h[1] - l[1]) * (h[2] - l[2]) : enter, inside, mrea, &item});
    }
  }
  std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) {
    return a.inside != b.inside ? !a.inside : a.key < b.key;
  });
  constexpr size_t kLines = 12;
  char line[200];
  for (size_t i = 0; i < hits.size() && i < kLines; ++i) {
    const Hit& hit = hits[i];
    const CVector3f lo = hit.item->bounds.GetMinPoint();
    const CVector3f hi = hit.item->bounds.GetMaxPoint();
    const uint32_t id = Areas()[hit.mrea].models[hit.item->model].id;
    if (hit.inside) {
      std::snprintf(line, sizeof(line), "%08X in %08X: around the camera, (%.1f, %.1f, %.1f) to (%.1f, %.1f, %.1f)\n",
                    id, hit.mrea, lo.GetX(), lo.GetY(), lo.GetZ(), hi.GetX(), hi.GetY(), hi.GetZ());
    } else {
      std::snprintf(line, sizeof(line), "%08X in %08X: %.1f m, (%.1f, %.1f, %.1f) to (%.1f, %.1f, %.1f)\n", id,
                    hit.mrea, hit.key, lo.GetX(), lo.GetY(), lo.GetZ(), hi.GetX(), hi.GetY(), hi.GetZ());
    }
    out += line;
    if (hit.item->glows) {
      out.pop_back();
      std::snprintf(line, sizeof(line), ", glow %g %g %g\n", hit.item->glow[0], hit.item->glow[1], hit.item->glow[2]);
      out += line;
    }
  }
  if (hits.size() > kLines) {
    std::snprintf(line, sizeof(line), "and %zu more\n", hits.size() - kLines);
    out += line;
  }
  return hits.empty() ? 0 : Areas()[hits[0].mrea].models[hits[0].item->model].id;
}

std::string MaterialLine(const CCubeModel* cube, uint32_t id, int i) {
  char line[320];
  const uint flags = cube->GetMaterialByIndex(i).GetFlags();
  float v[19];
  uint wrap = 0;
  float lightScale[2];
  uint cubeMap = 0;
  const int floats = cube->PortReadPBRMaterial(i, v, &wrap, lightScale, &cubeMap);
  const bool wraps = wrap != 0x55555555;
  const bool scaled = lightScale[0] != 1.f || lightScale[1] != 1.f;
  const char* const tag = CCubeModel::PortRecordTag(floats, wrap, scaled, cubeMap);
  int shown = floats;
  bool overridden = false;
  for (const MaterialValue& value : sMaterialValues) {
    if (value.id == id && value.material == i) {
      v[value.field] = value.value;
      overridden = true;
      shown = std::max(shown, value.field < 6 ? 6 : value.field < 8 ? 8 : 19);
    }
  }
  int used = std::snprintf(line, sizeof(line), "%d: flags %08X %s%s%s, record %s", i, flags,
                           (flags & kStateFlag_PortPBR) != 0 ? "PBR" : "TEV",
                           (flags & kStateFlag_DepthSorting) != 0 ? " blended" : "",
                           (flags & kStateFlag_AlphaTest) != 0 ? " cutout" : "", tag);
  if (shown > 0 && used < int(sizeof(line))) {
    used += std::snprintf(line + used, sizeof(line) - used, ", emissive %g %g %g, backlight %g %g %g", v[0], v[1],
                          v[2], v[3], v[4], v[5]);
  }
  if (shown >= 8 && used < int(sizeof(line))) {
    used += std::snprintf(line + used, sizeof(line) - used, ", height %g, mode %g", v[6], v[7]);
  }
  if (shown >= 19 && used < int(sizeof(line))) {
    used += std::snprintf(line + used, sizeof(line) - used, ", kind %g, strength %g, params %g %g %g %g", v[13],
                          v[14], v[15], v[16], v[17], v[18]);
  }
  if (wraps && used < int(sizeof(line))) {
    used += std::snprintf(line + used, sizeof(line) - used, ", wrap");
    for (int m = 0; m < 8 && used < int(sizeof(line)); ++m) {
      used += std::snprintf(line + used, sizeof(line) - used, " %u%u", (wrap >> (m * 4)) & 3,
                            (wrap >> (m * 4 + 2)) & 3);
    }
  }
  if (cubeMap != 0 && used < int(sizeof(line))) {
    used += std::snprintf(line + used, sizeof(line) - used, ", cube %08X", cubeMap);
  }
  if (overridden && used < int(sizeof(line))) {
    std::snprintf(line + used, sizeof(line) - used, " (overridden)");
  }
  return line;
}

namespace {

const CCubeModel* FindCube(uint32_t id) {
  for (const auto& [mrea, area] : Areas()) {
    for (const Model& model : area.models) {
      const CCubeModel* const cube = model.id == id ? CubeModel(model) : nullptr;
      if (cube != nullptr) {
        return cube;
      }
    }
  }
  return CCubeModel::PortFindModel(id);
}

}

std::string Owner(const CCubeModel* cube) {
  for (const auto& [mrea, area] : Areas()) {
    for (const Model& model : area.models) {
      if (cube != nullptr && CubeModel(model) == cube) {
        char text[40];
        std::snprintf(text, sizeof(text), "roomgeo %08X", mrea);
        return text;
      }
    }
  }
  return {};
}

std::string Materials(uint32_t id) {
  const CCubeModel* const cube = FindCube(id);
  if (cube == nullptr) {
    return {};
  }
  std::string out;
  const int count = int(cube->PortMaterialCount());
  for (int i = 0; i < count; ++i) {
    out += MaterialLine(cube, id, i);
    out += '\n';
  }
  return out;
}

bool SetMaterialValue(uint32_t id, int material, int field, float value) {
  if (material < 0 || field < 0 || field >= 19) {
    return false;
  }
  const CCubeModel* const found = FindCube(id);
  if (found == nullptr || uint(material) >= found->PortMaterialCount()) {
    return false;
  }
  for (MaterialValue& entry : sMaterialValues) {
    if (entry.id == id && entry.material == material && entry.field == field) {
      entry.value = value;
      BindMaterialValues();
      return true;
    }
  }
  sMaterialValues.push_back({id, material, field, value});
  BindMaterialValues();
  return true;
}

int ClearMaterialValues() {
  const int count = int(sMaterialValues.size());
  sMaterialValues.clear();
  CCubeModel::PortClearPBROverrides();
  return count;
}

void Reset() {
  CCubeModel::PortClearPBROverrides();
  sPrefetched.clear();
  Areas().clear();
  sLods.clear();
  sLodsRead = false;
  ++sGeneration;
}

void PrepareShutdown() {
  sTearingDown = true;
  if (gpResourceFactory == nullptr) {
    return;
  }
  const auto pendingAny = [] {
    const auto pending = [](CToken& token) { return token.HasReference() && token.IsLocked() && !token.IsLoaded(); };
    for (auto& [mrea, area] : Areas()) {
      for (Model& model : area.models) {
        if (!model.data && pending(model.pending)) {
          return true;
        }
        for (Level& level : model.levels) {
          if (!level.data && pending(level.pending)) {
            return true;
          }
        }
      }
    }
    return false;
  };
  const auto start = std::chrono::steady_clock::now();
  bool waited = false;
  while (pendingAny()) {
    if (std::chrono::steady_clock::now() - start > std::chrono::seconds(3)) {
      PortLog::Write("room geo: quit: model reads still pending after 3 s\n");
      return;
    }
    waited = true;
    gpResourceFactory->AsyncIdle(2000);
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  if (waited) {
    PortLog::Write("room geo: quit: waited %.0f ms for model reads\n",
                   std::chrono::duration< double, std::milli >(std::chrono::steady_clock::now() - start).count());
  }
}

bool AreaLights() {
  if (sAreaLights < 0) {
    sAreaLights = port::EnvFlag("MP_ROOM_GEO_AREA_LIGHTS") ? 1 : 0;
  }
  return sAreaLights != 0;
}

void SetAreaLights(bool on) { sAreaLights = on ? 1 : 0; }

float MinPixels() {
  if (sMinPixels < 0.f) {
    sMinPixels = std::max(0.f, port::EnvFloat("MP_ROOM_GEO_MIN_PX", 0.f));
  }
  return sMinPixels;
}

void SetMinPixels(float pixels) { sMinPixels = std::max(0.f, pixels); }

float LodDistance() {
  if (sLodDistance < 0.f) {
    sLodDistance = std::max(0.f, port::EnvFloat("MP_ROOM_GEO_LOD", 1.f));
  }
  return sLodDistance;
}

void SetLodDistance(float scale) { sLodDistance = std::max(0.f, scale); }

void LodStats(int& levels, int& loaded, int& drawnCoarse) {
  levels = loaded = 0;
  for (const auto& [mrea, area] : Areas()) {
    levels += int(area.levels);
    loaded += int(area.levelsLoaded);
  }
  drawnCoarse = sDrawnCoarseLast;
}

void SetMergedDraws(bool on) { sMergedDraws = on; }

bool MergedDraws() { return sMergedDraws; }

void SetFrontToBack(bool on) { sFrontToBack = on; }
void SetOffscreenCasters(bool on) { sOffscreenCasters = on; }
bool OffscreenCasters() { return sOffscreenCasters; }
uint32_t OffscreenCasterCount() { return sLastCasterCount; }

bool FrontToBack() { return sFrontToBack; }

void SetDepthPrepass(bool on) { sDepthPrepass = on; }

bool DepthPrepass() { return sDepthPrepass; }

void SetOpaquePrepass(bool on) { sOpaquePrepass = on; }

bool OpaquePrepass() { return sOpaquePrepass; }

void SetMode(Mode mode) {
  sMode = int(mode);
  if (mode == Mode::Off) {
    Reset();
  }
}

void SetBuffersReady(bool ready) { sBuffersReady = ready; }
bool BuffersReady() { return sBuffersReady; }

void SetResident(bool resident) { sResident = resident; }

bool Resident() { return sResident; }

Mode GetMode() {
  if (!sBuffersReady) {
    return Mode::Off;
  }
  if (sMode < 0) {
    const char* const env = port::EnvString("MP_ROOM_GEO");
    sMode = int(env == nullptr || env[0] == '\0' ? Mode::Replace
                : env[0] == '0'                  ? Mode::Off
                : env[0] == 'o'                  ? Mode::Overlay
                                                 : Mode::Replace);
  }
  return Mode(sMode);
}

void Stats(int& areaCount, int& instances, int& models, int& loaded, int& drawn) {
  areaCount = instances = models = loaded = 0;
  for (const auto& [mrea, area] : Areas()) {
    if (!area.hasFile) {
      continue;
    }
    ++areaCount;
    instances += int(area.items.size());
    models += int(area.models.size());
    for (const Model& model : area.models) {
      loaded += model.loaded ? 1 : 0;
    }
  }
  drawn = sDrawnLast;
}

}
