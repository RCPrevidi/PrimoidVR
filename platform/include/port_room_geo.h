#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include "port_room_color_modulate.h"

class CActor;
class CCubeModel;
class CFrustumPlanes;
class CGameArea;
class CModel;
class CStateManager;
class CTransform4f;
class CVector3f;

namespace PortRoomGeo {

inline bool HasLightmapLookup(const float lookup[3]) {
  return std::isfinite(lookup[0]) && std::isfinite(lookup[1]) && std::isfinite(lookup[2]) && lookup[2] >= 0.f &&
         (lookup[0] != 0.f || lookup[1] != 0.f || lookup[2] != 0.f);
}

enum : uint8_t { kEveryLayer = 0xff };
enum : uint32_t { kNoGroup = 0xffffffff };
enum LinkAction : uint8_t { kShow = 1, kHide = 2, kToggle = 3, kFollow = 4, kActorTransform = 5, kGenerate = 6 };

struct Link {
  uint32_t sender;
  uint8_t state;
  uint8_t action;
  float delay = 0.f;
  bool relayed = false;
};

struct Instance {
  uint32_t model = 0;
  float transform[12] = {};
  uint8_t layer = kEveryLayer;
  bool active = true;
  std::vector<Link> links;
  uint32_t platform = 0;
  float platformStart[3] = {};
  uint32_t group = kNoGroup;
  bool glows = false;
  float glow[3] = {};
  struct AnimClip {
    float fps = 0.f;
    bool loop = true;
    std::vector<float> keys;
    std::vector<float> stretch;
  };
  std::vector<AnimClip> anim;
  bool animOnShow = false;
  bool sky = false;
  bool worldSky = false;
  float skyRadiance[3] = {};
  float lightmap[3] = {};
  struct Driver {
    uint8_t slot = 0;
    uint32_t sender = 0;
    uint8_t state = 0;
    float delay = 0.f;
    std::vector<uint8_t> spline;
  };
  std::vector<Driver> drivers;
};

enum NodeKind : uint8_t {
  kCameraVolume = 1,
  kCounter = 2,
  kRelay = 3,
  kAlphaModulate = 4,
};
enum ScriptAction : uint8_t {
  kIncrement = 1,
  kDecrement = 2,
  kFire = 3,
  kGroupShow = 4,
  kGroupHide = 5,
  kGroupToggle = 6,
  kNodeActivate = 7,
  kNodeDeactivate = 8,
  kGroupNextClip = 9,
  kGroupModulate = 10,
};

struct ScriptNode {
  uint8_t kind = 0;
  bool active = true;
  uint32_t max = 0;
  float centre[3] = {};
  float half[3] = {};
  float axes[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
  AlphaModulateConfig AlphaConfig() const { return {centre[0], centre[1], half[0], half[1], max}; }
};

struct ScriptEdge {
  bool retail = false;
  uint8_t event = 0;
  uint8_t action = 0;
  uint32_t from = 0;
  uint32_t to = 0;
};

struct Script {
  std::vector<ScriptNode> nodes;
  std::vector<ScriptEdge> edges;
  struct Hidden {
    uint32_t editorId;
    uint32_t instance;
    bool operator==(const Hidden& o) const { return editorId == o.editorId && instance == o.instance; }
    bool operator<(const Hidden& o) const {
      return editorId != o.editorId ? editorId < o.editorId : instance < o.instance;
    }
  };
  std::vector<Hidden> hidden;
  bool Empty() const { return nodes.empty() && edges.empty(); }
};

bool ParseFileName(const std::string& fileName, uint32_t& id);
bool Parse(const std::vector<uint8_t>& data, std::vector<Instance>& out, std::string& error,
           Script* script = nullptr);
std::vector<uint8_t> Write(const std::vector<Instance>& instances, const Script* script = nullptr);

constexpr const char* kLodFileName = "lods.bin";
constexpr int kLodLevels = 5;
struct LodLevel {
  float distanceSq = 0.f;
  uint32_t model = 0;
};
struct Lods {
  uint32_t model = 0;
  std::vector<LodLevel> levels;
};
bool ParseLods(const std::vector<uint8_t>& data, std::vector<Lods>& out, std::string& error);
std::vector<uint8_t> WriteLods(const std::vector<Lods>& models);

void SetLoadedAreas(const uint32_t* mreas, size_t count);
void Prefetch(uint32_t mrea);
bool Draw(const CStateManager& mgr, const CGameArea& area, const CFrustumPlanes& frustum);
void DrawThermalHot(const CStateManager& mgr, const CGameArea& area, const CFrustumPlanes& frustum);
enum { kDrawableType = 3 };
void AddSorted(const CGameArea& area);
void DrawSorted(const void* drawable);
void ClearShadowReceivers();
void DrawShadowReceivers(const float lo[3], const float hi[3]);
void ForEachShadowReceiver(const float lo[3], const float hi[3],
                           void (*fn)(void* ctx, const CModel& model, const CTransform4f& xf), void* ctx);
extern bool sReplacingArea;
bool HasSky(const CGameArea& area);
extern uint32_t sSkyDrawnFor;
bool HidesSky(const CGameArea& area, const CActor& actor);
bool Hides(const CGameArea& area, uint32_t editorId);
void Reset();
void PrepareShutdown();
void OnScriptState(CStateManager& mgr, uint32_t editorId, int state);
void Think(CStateManager& mgr, float dt);
std::string ScriptInfo();
int SetGroupShown(uint32_t group, bool shown);
int GroupShown(uint32_t mrea, uint32_t group);
constexpr float kMaxDriverDelay = 655.35f;
inline double DriverStartAt(bool shown, double startAt, double clock) {
  return startAt < 1e200 || !shown ? startAt : clock;
}

void ResetScriptState();

void SetBuffersReady(bool ready);
bool BuffersReady();
void SetResident(bool resident);
bool Resident();

enum class Mode {
  Off,
  Replace,
  Overlay,
};
void SetMode(Mode mode);
Mode GetMode();
void SetAreaLights(bool on);
bool AreaLights();
void SetMinPixels(float pixels);
float MinPixels();
void SetMergedDraws(bool on);
bool MergedDraws();
void SetFrontToBack(bool on);
bool FrontToBack();
void SetOffscreenCasters(bool on);
bool OffscreenCasters();
uint32_t OffscreenCasterCount();
void SetDepthPrepass(bool on);
bool DepthPrepass();
void SetOpaquePrepass(bool on);
bool OpaquePrepass();
void SetLodDistance(float scale);
float LodDistance();
void LodStats(int& levels, int& loaded, int& drawnCoarse);
void Stats(int& areas, int& instances, int& models, int& loaded, int& drawn);


std::string At(const CVector3f& point, float margin);
int SetHidden(uint32_t id, bool hidden);
uint32_t Pick(const CVector3f& origin, const CVector3f& direction, std::string& out);
std::string Materials(uint32_t id);
std::string MaterialLine(const CCubeModel* cube, uint32_t id, int material);
std::string Owner(const CCubeModel* cube);
bool SetMaterialValue(uint32_t id, int material, int field, float value);
int ClearMaterialValues();

}
