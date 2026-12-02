#pragma once

#include "port_clustered_lights.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "port_maya_spline.h"
#include "port_room_env_tiles.h"

namespace PortRoomEnv {

constexpr uint32_t kProbeNoCube = 0xFFFFFFFFu;

struct Probe {
  float worldToBox[12];
  float worldToCube[9];
  int32_t layer = -1;
  uint32_t cube;
  float scale;
  float padding = 1.f;
  int32_t priority = 0;
  float intensityMin = 0.f;
  float intensityMax = 1.f;
  float half[3];
  float volume;
};

struct Cube {
  uint32_t size = 0;
  uint32_t mipCount = 0;
  bool isSigned = false;
  size_t offset = 0;
  size_t length = 0;
};

struct Lightmap {
  uint32_t width = 0;
  uint32_t height = 0;
  uint32_t layers = 0;
  bool isSigned = false;
  size_t offset = 0;
  size_t length = 0;
};

struct Grid {
  float worldToGrid[12];
  uint32_t size[3] = {};
  size_t offset = 0;
  float average = 0.f;
  std::shared_ptr<const std::vector<uint8_t>> points;
};

constexpr uint32_t kGradeLutSize = 33;
constexpr size_t kGradeLutBytes = size_t(kGradeLutSize) * kGradeLutSize * kGradeLutSize * 4;

constexpr uint32_t kSenderPlayerFluid = 0xfffffff0;
constexpr uint32_t kSenderCameraWater = 0xfffffff1;
constexpr uint32_t kSenderWorldVolume = 0xfff00000;
constexpr uint32_t kMaxWorldVolumes = 0x10000;
constexpr uint32_t kSenderRoomVolume = kSenderWorldVolume + kMaxWorldVolumes;
constexpr uint32_t kMaxRoomVolumes = 0x10000;
constexpr uint32_t kSenderEnvQuery = kSenderRoomVolume + kMaxRoomVolumes;
constexpr uint32_t kMaxEnvBranches = 0x10000;
constexpr uint32_t kSenderCameraWaterItem = 0xffff0000;
constexpr uint32_t kCameraWaterItems = 64;
inline bool PseudoSender(uint32_t sender) { return sender >= kSenderWorldVolume; }
static_assert(kSenderRoomVolume + kMaxRoomVolumes <= kSenderCameraWaterItem, "room volumes overlap the item senders");
static_assert(kSenderEnvQuery + kMaxEnvBranches <= kSenderCameraWaterItem, "env branches overlap the item senders");

struct GradeLink {
  uint32_t sender = 0;
  uint8_t state = 0;
  uint8_t action = 0;
};

struct Grade {
  int32_t layer = -1;
  float fadeIn = 0.f;
  float fadeOut = 0.f;
  bool on = true;
  bool master = false;
  int32_t priority = 0;
  std::vector<GradeLink> links;
  size_t offset = 0;
  uint32_t id = 0;
};

struct BacklightHint {
  int32_t layer = -1;
  float fadeIn = 1.f;
  float fadeOut = 1.f;
  bool on = false;
  bool master = false;
  int32_t priority = 50;
  float top = 1.f;
  float back = 1.f;
  std::vector<GradeLink> links;
};

struct FogHint {
  int32_t layer = -1;
  float fadeIn = 0.f;
  float fadeOut = 0.f;
  bool hasFadeInSpline = false;
  bool hasFadeOutSpline = false;
  bool linearFade = false;
  PortMayaSpline fadeInSpline;
  PortMayaSpline fadeOutSpline;
  bool on = false;
  bool master = false;
  int32_t priority = 50;
  float range = 0.f;
  float scatter = 0.f;
  float absorb = 0.f;
  float m1z = 0.f;
  float decay = 0.f;
  float attenSlope = 0.f;
  float attenBias = 1.f;
  float noiseFreq = 0.f;
  float noiseStrength = 0.f;
  float lightCap = 65535.f;
  float wind[3] = {};
  bool useScriptWind = false;
  bool noProbe = false;
  float worldShift[3] = {};
  float colorB[4] = {1.f, 1.f, 1.f, 1.f};
  float colorA[4] = {};
  float lut[64] = {};
  std::vector<GradeLink> links;
};

template <class Hint>
bool HintOutranks(const Hint& hint, uint64_t order, const Hint* pick, uint64_t pickOrder) {
  if (pick == nullptr) {
    return true;
  }
  if (hint.master != pick->master) {
    return pick->master;
  }
  return hint.priority > pick->priority || (hint.priority == pick->priority && order >= pickOrder);
}

struct FogRegion {
  int32_t layer = -1;
  bool on = false;
  uint8_t fluid = 0;
  bool hasColor = false;
  bool hasCap = false;
  float m[12] = {};
  float edgeScale[3] = {};
  float mult = 1.f;
  float edgeBias[3] = {};
  float cap = 0.f;
  float color[4] = {};
  float density = 0.f;
  float box[6] = {};
  std::vector<GradeLink> links;
  float distance = 250.f;
  float transmittance = 0.01f;
  bool subtract = false;
};

constexpr uint8_t kTransitionStart = 16;
constexpr uint8_t kTransitionRestart = 17;
constexpr uint8_t kTransitionStop = 18;
constexpr uint8_t kTransitionDelete = 19;
constexpr uint32_t kNoFogRegion = ~uint32_t(0);
struct FogTransition {
  uint32_t region = kNoFogRegion;
  int32_t layer = -1;
  bool on = true;
  bool autoStart = false;
  bool loop = false;
  uint8_t select = 0;
  float distance = 250.f;
  float transmittance = 0.01f;
  float color[4] = {1.f, 1.f, 1.f, 1.f};
  float cap = 0.f;
  PortMayaSpline phase;
  std::vector<GradeLink> links;
};

constexpr uint8_t kLightStart = 20;
constexpr uint8_t kLightStop = 21;
constexpr uint8_t kLightReset = 22;
constexpr uint8_t kLightForward = 23;
constexpr uint8_t kLightBackward = 24;
constexpr uint8_t kLightReverse = 25;
enum LightSpline : uint8_t {
  kLightSplineIntensity,
  kLightSplineNear,
  kLightSplineFar,
  kLightSplineInner,
  kLightSplineOuter,
  kLightSplineColor,
  kLightSplineGradient,
  kLightSplines = kLightSplineGradient + 4,
};
struct LightTimeline {
  std::vector<GradeLink> links;
  bool animated = false;
  bool playing = false;
  bool loop = false;
  bool offAtStart = false;
  uint8_t animFalloff = 3;
  float length = 0.f;
  float scale[2] = {1.f, 1.f};
  float intensity = 0.f;
  float rgb[3] = {};
  PortMayaSpline splines[kLightSplines];
  bool hasSpline[kLightSplines] = {};
};
struct PointLight : LightTimeline {
  int32_t layer = -1;
  bool on = true;
  bool spot = false;
  uint8_t falloff = 3;
  float pos[3] = {};
  float toLight[3] = {};
  float color[3] = {};
  float nearFar[2] = {};
  float cone[2] = {};
  uint32_t group = 0xffffffff;
};
struct SunLight : LightTimeline {
  int32_t layer = -1;
  bool on = true;
  float toSun[3] = {};
  float color[3] = {};
  uint32_t group = 0xffffffff;
  bool casts = false;
};

struct FluidHint {
  uint8_t mode = 1;
  int32_t priority = 0;
  bool on = true;
  uint8_t role = 0;
  uint8_t pair = 0;
  float exposure[2] = {};
  float bias = 0.f;
  float sigma = 32.f;
  float staticLerp = 0.5f;
  std::vector<GradeLink> links;
};

constexpr uint8_t kRoomVolumePlayer = 1;
constexpr uint8_t kRoomVolumeCamera = 2;

struct WorldVolume {
  float centre[3] = {};
  float half[3] = {};
  float axes[9] = {1.f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 1.f};
  uint8_t detect = kRoomVolumeCamera;
  uint8_t pad[3] = {};
};
bool InsideWorldVolume(const WorldVolume& volume, const float pos[3]);
bool SameWorldVolumes(const std::vector<WorldVolume>& a, const std::vector<WorldVolume>& b);

constexpr uint32_t kEnvVarMin = 1;
constexpr uint32_t kEnvVarMax = 2;
struct EnvVar {
  std::array<uint8_t, 16> guid{};
  std::string name;
  int32_t value = 0;
  uint32_t flags = 0;
  int32_t min = 0;
  int32_t max = 0;
};
constexpr uint8_t kEnvSet = 0;
constexpr uint8_t kEnvAdd = 1;
constexpr uint8_t kEnvSub = 2;
struct EnvOp {
  uint32_t sender = 0;
  uint8_t state = 0;
  uint8_t op = kEnvSet;
  int32_t value = 0;
  std::array<uint8_t, 16> var{};
};
constexpr uint8_t kEnvOnLoad = 1;
constexpr uint8_t kEnvOnChange = 2;
constexpr uint8_t kEnvSkipUnchanged = 4;
struct EnvBranch {
  std::array<uint8_t, 16> var{};
  uint8_t relop = 0;
  uint8_t flags = 0;
  int32_t value = 0;
  uint32_t query = 0;
};
bool EnvBranchHolds(const EnvBranch& branch, int32_t value);
int32_t ApplyEnvOp(const EnvVar& var, int32_t current, uint8_t op, int32_t value);
struct RoomVolume {
  float centre[3] = {};
  float half[3] = {};
  float axes[9] = {1.f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 1.f};
  uint8_t detect = 0;
  bool on = true;
  std::vector<GradeLink> links;
};
bool InsideRoomVolume(const RoomVolume& volume, const float camera[3], const float playerMin[3],
                      const float playerMax[3], bool hasPlayer);

struct WorldVolumeState {
  struct Event {
    uint32_t volume;
    int state;
  };
  std::vector<uint8_t> inside;
  std::vector<uint64_t> entered, exited;
  uint64_t seq = 0;
  void Clear();
  void Update(const std::vector<WorldVolume>& volumes, const float pos[3], std::vector<Event>& out);
  void Update(const std::vector<WorldVolume>& volumes, const float pos[3], const float playerMin[3],
              const float playerMax[3], bool hasPlayer, std::vector<Event>& out);
  void Replay(std::vector<Event>& out) const;
};

struct IceDarkener {
  float factor = 1.f;
  float delay = 0.f;
};

struct LightHint {
  int32_t layer = -1;
  bool on = true;
  float dir[3] = {0.f, 0.f, -1.f};
};

struct File {
  uint32_t version = 0;
  float tonemap[4] = {};
  float exposure[2] = {};
  float exposureBias = 0.f;
  float exposureSigma = 32.f;
  float staticLerp = 0.5f;
  std::vector<FluidHint> fluidHints;
  std::vector<WorldVolume> worldVolumes;
  float worldShift[3] = {};
  float envFxIntensity = 1.f;
  std::vector<RoomVolume> roomVolumes;
  std::vector<EnvVar> envVars;
  std::vector<EnvOp> envOps;
  std::vector<EnvBranch> envBranches;
  std::vector<IceDarkener> iceDarkeners;
  std::vector<LightHint> lightHints;
  float contrast = 0.f;
  float bloomThreshold = 0.9f;
  std::vector<float> bloomTints;
  std::vector<Grade> grades;
  std::vector<BacklightHint> backlights;
  std::vector<FogHint> fogs;
  std::vector<FogRegion> regions;
  std::vector<FogTransition> transitions;
  std::vector<SunLight> suns;
  std::vector<PointLight> lights;
  std::vector<Probe> probes;
  std::vector<Cube> cubes;
  std::vector<Grid> grids;
  std::shared_ptr<const PortRoomEnvTiles::TileSet> tiles;
  Lightmap lightmap;
  std::vector<uint8_t> data;
};

bool ParseFileName(const std::string& fileName, uint32_t& id);
bool Parse(std::vector<uint8_t>&& data, File& out, std::string& error);
bool ParseTileSet(const std::vector<uint8_t>& data, size_t& at, PortRoomEnvTiles::TileSet& set, std::string& error);
constexpr size_t kBrdfLutSize = 16 * 8 * 2;
bool ValidBrdfLut(const std::vector<uint8_t>& data, std::string& error);
void PowerBombBakedLight(float seconds, float rgb[3]);
size_t CubeBytes(uint32_t size, uint32_t mipCount);

struct Pick {
  int probe = -1;
  bool inside = false;
  float score = 0.f;
  bool Better(const Pick& other) const {
    return probe >= 0 && (other.probe < 0 || (inside != other.inside ? inside : score < other.score));
  }
};
bool ProbeOn(const Probe& probe, uint64_t activeLayers);

Pick PickProbe(const File& file, const float pos[3], uint64_t activeLayers = ~uint64_t(0));
void SetExtents(Probe& probe);

float ProbeFade(const Probe& probe, const float pos[3], bool& inside);

struct BlendCandidate {
  uint64_t key = 0;
  const Probe* probe = nullptr;
};
struct BlendEntry {
  uint64_t key = 0;
  const Probe* probe = nullptr;
  float weight = 0.f;
};
struct Blend {
  std::vector<BlendEntry> entries;
  float intensity = 1.f;
  float min = 0.f;
  float max = 1.f;
};
constexpr size_t kMaxBlend = 4;
void UpdateBlend(const BlendCandidate* candidates, size_t count, const float pos[3], Blend& blend);

enum class CameraCube { Black, NoOverride, Probe };
inline CameraCube CameraCubeState(const Blend& blend) {
  if (blend.entries.empty()) {
    return CameraCube::Black;
  }
  if (blend.entries.size() == 1 && (blend.entries[0].probe == nullptr || blend.entries[0].probe->cube == kProbeNoCube)) {
    return CameraCube::NoOverride;
  }
  return CameraCube::Probe;
}

struct Ambient {
  float mean[3];
  float lobe[3];
  float sharpness[3];
  float direction[3][3];
};
bool SampleGrid(const File& file, const Grid& grid, const float pos[3], Ambient& out);

struct Convergence {
  float value = 0.f;
  double history[3] = {};
  double coeff[4] = {1.0, 0.0, 0.0, 0.0};
  void SetSigma(float sigma);
  void SetValue(float v);
  void Step(float target);
};

struct ExposureAverage {
  float L = -1.f;
  float rgb[3] = {};
  bool created = false;
  Convergence ev;
  float sigma = -1.f;
  uint32_t serial = 0;
  void Reset();
  void Take(const float rgb[3]);
  float Update(bool hint, float tonemapEv, float lo, float hi, float bias, float sigma, bool snap, int steps,
               float* target);
};

void SetLoadedAreas(const uint32_t* mreas, size_t count);
void SetAreaLayers(uint32_t mrea, uint64_t active);
void SetAreaVisible(uint32_t mrea, bool visible);

struct Selection {
  uint32_t cube = 0;
  float params[4] = {};
  float worldToCube[9] = {};
  float cubeIntensity = 1.f;
  float occlusionMin = 0.f;
  float occlusionInvMax = 0.f;
  bool hasAmbient = false;
  float ambient[6][3] = {};
  bool ambientAbsolute = false;
  uint32_t volume = 0;
  float worldToVolume[12] = {};
  float worldToAxes[9] = {};
  float volumeLevel = 0.f;
  float volumeBias = 0.f;
  float volumeDiagnostic = 0.f;
  uint32_t lightmap = 0;
  float lightmapRect[4] = {};
  float worldToLightmap[9] = {};
};
bool Select(const float pos[3], Selection& out);
CameraCube CameraProbe(const float pos[3], Selection& out);
bool AmbientAt(const float pos[3], Ambient& out);
void SetVolumeHint(uint32_t mrea, const float centre[3]);
void SetLightmapHint(const float lookup[3]);
void ClearVolumeHint();
void SetProbeOverride(const float pos[3]);
void ClearProbeOverride();
bool ProbeOverride(float pos[3]);
struct ProbeOverrideScope {
  explicit ProbeOverrideScope(const float pos[3]) : mHadPrev(ProbeOverride(mPrev)) { SetProbeOverride(pos); }
  ~ProbeOverrideScope() {
    if (mHadPrev) {
      SetProbeOverride(mPrev);
    } else {
      ClearProbeOverride();
    }
  }
  ProbeOverrideScope(const ProbeOverrideScope&) = delete;
  ProbeOverrideScope& operator=(const ProbeOverrideScope&) = delete;

private:
  float mPrev[3] = {};
  bool mHadPrev;
};
bool HasVolume(uint32_t mrea);
bool HasLightmapOnly(uint32_t mrea);
void SetVolumesEnabled(bool on);
bool VolumesEnabled();
void SetAmbientScale(float scale);
float AmbientScale();
void SetVolumeView(int view);
int VolumeView();
uint32_t MaterialCube(uint32_t fileId, float params[4]);
void Reset();
void SetEnabled(bool enabled);
bool Enabled();
bool Bloom(float& threshold, float tints[5][3]);
void SetBloomEnabled(bool on);
bool BloomEnabled();
using LayerActive = bool (*)(int32_t layer, void* context);
bool ColorGrade(LayerActive layerActive, void* context, uint32_t& a, uint32_t& b, float& weight);
void UpdateBacklight(LayerActive layerActive, void* context);
bool Backlight(float& top, float& back);
bool Sun(LayerActive layerActive, void* context, bool cinematic, float toSun[3], float color[3]);
bool SunOwnsLighting();
void SunLights(LayerActive layerActive, void* context, bool cinematic, const float worldToView[3][4],
               std::vector<float>& out);
std::string SunInfo();
void RoomLights(const float worldToView[3][4], std::vector<float>& out);
void RoomLights(std::vector< PortClusteredLights::LightSource >& out);
std::string RoomLightInfo();
struct Fog {
  float range, scatter, absorb, density;
  float attenSlope, attenBias;
  float noiseFreq, noiseStrength, lightCap;
  float noiseOffset[3];
  bool noProbe;
  float colorB[4], colorA[3];
  float lut[64];
};
void UpdateFog(LayerActive layerActive, void* context, float dt);
bool VolumetricFog(Fog& out);
void FogRegions(std::vector<const FogRegion*>& out);
void SetVolFogEnabled(bool on);
bool VolFogEnabled();
bool FogOwnsRoom();
void SetFogRegionsEnabled(bool on);
void SetFogRegionEnabled(uint32_t index, bool on);
std::string FogInfo();
void OnScriptState(uint32_t mrea, uint32_t sender, int state);
void SendScriptState(uint32_t sender, int state);
void SetFluid(bool player, bool camera, uint64_t items);
void SetCameraPoint(const float pos[3], const float playerMin[3], const float playerMax[3], bool hasPlayer);
inline void SetCameraPoint(const float pos[3]) {
  const float none[3] = {};
  SetCameraPoint(pos, none, none, false);
}
void SetAreaPoints(uint32_t mrea, const float camera[3], const float playerMin[3], const float playerMax[3],
                   bool hasPlayer);
void SetExposureState(bool unmorphed, bool thermal, bool cinematic);

struct ExposureHints {
  bool inside = false;
  bool seen = false;
  uint8_t pairState = 1;
  std::vector<uint8_t> active;
  std::vector<uint8_t> disabled;
  std::vector<uint64_t> order;
  std::vector<int32_t> priority;
  std::vector<uint8_t> on;
  uint64_t next = 1;
  bool Load(const std::vector<FluidHint>& hints, bool cameraInside, uint8_t pairState = 1);
  bool Set(const std::vector<FluidHint>& hints, bool cameraInside);
  bool SetPair(const std::vector<FluidHint>& hints, uint8_t state);
  bool Drive(const std::vector<FluidHint>& hints, uint32_t sender, int state);
  static uint8_t SwapState(bool unmorphed, bool thermal, bool cinematic) {
    return (unmorphed && thermal) ? (cinematic ? 1 : 0) : 1;
  }
  bool Update(const std::vector<FluidHint>& hints, bool snapMode0);
  int Pick(size_t count) const;
};

struct ParamTransition {
  float from[6] = {};
  float to[6] = {};
  float shown[6] = {};
  float progress = 0.f;
  bool moving = false;
  void Snap(const float target[6]);
  void Step(const float target[6], float dt, float time = 1.f);
};
void ResetGrades();
void ResetExposure();
std::string GradeInfo();
void SetViewGradesOn(bool on);
void SetColorGradeEnabled(bool on);
bool ColorGradeEnabled();
void SetViewArea(uint32_t mrea);
float EnvFxIntensity();
const std::vector<IceDarkener>* IceDarkeners(uint32_t mrea);
void UpdateLightHints();
void DominantLight(float out[3]);
void UpdateFrame();
void SetPowerBombTime(float seconds);
void BakedLightModulation(float rgb[3]);
float MeasureExposure();
float FrameExposure();
float ParticleInverseExposure(bool blended);
void SetAutoExposure(bool on);
bool AutoExposure();
float GlowScale();
float SkyGain();
float GlowGain(bool frameExposed);
float ParticleLightGain(bool inverseExposed);
float UnlitGain(bool frameExposed);
void SetStaticExposure(bool on);
bool StaticExposure();
void SetAreaLights(bool on);
bool AreaLights();
void SetProbeBlend(bool on);
bool ProbeBlend();
void SetViewPoint(const float pos[3]);
bool XRayPass(bool distortion);
void XRayTick(float dt, bool xrayActive);
bool ThermalPass(bool hot, float areaHeat);
void ThermalTick(float dt, bool thermalActive);
bool VrThermalTuneKey(const char* key, float number);
void VrThermalTuneDone();
bool VrThermalClean();

bool Tone(float rows[3][4]);
void BuildTone(float mid, float contrast, float toe, float shoulder, float rows[3][4]);
void Stats(int& areas, int& probes, int& cubes, int& grids);
std::string Info(const float pos[3]);

}
