#include "port_cannon_anim.h"

#include "port_beam_colours.h"
#include "port_debug.h"
#include "port_dread_samus_mod.h"
#include "port_log.h"

#include "Kyoto/CResFactory.hpp"
#include "Kyoto/CSimplePool.hpp"
#include "Kyoto/Graphics/CCubeModel.hpp"
#include "Kyoto/Graphics/CModel.hpp"
#include "Kyoto/Math/CMatrix3f.hpp"
#include "Kyoto/Math/CTransform4f.hpp"
#include "Kyoto/Math/CVector3f.hpp"
#include "MetroidPrime/CActorLights.hpp"
#include "MetroidPrime/CModelData.hpp"
#include "MetroidPrime/CStateManager.hpp"
#include "MetroidPrime/Player/CPlayerState.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>

namespace PortCannonAnim {
namespace {

struct Tune {
  bool glow = true;
  bool body = false;
  bool powerNative = true;
  float dim = 0.3f;
  float hot = 1.5f;
  float heatShot = 0.12f;
  float heatCharged = 0.5f;
  float heatMissile = 0.35f;
  float heatCharging = 0.6f;
  float coolDelay = 0.4f;
  float coolTime = 2.0f;
  int material = -1;
  bool thermalCold = true;
  float thermalHot = 0.45f;
  float thermalSuit = 0.45f;
  float thermalSuitAdd = 0.2f;
  float thermalGrad = 0.35f;
  float thermalGlow = 0.5f;
  float thermalGradStart = 0.3f;
  bool thermalIce = true;
  float thermalIceSuit = 0.08f;
  float thermalIceCannon = 0.16f;
  float thermalIceReverse = 2.f;
  bool fans = true;
  float fanOpenDeg = 40.f;
  float fanOpenTime = 0.2f;
  float fanCloseTime = 0.25f;
  float fanClickTime = 0.25f;
  int fanSpinFrom = 3;
  float fanSpinKick = 2.f;
  float fanSpinMax = 6.f;
  float fanSpinCoast = 1.2f;
  float fanSpinBrake = 0.15f;
  bool fanHold = false;
  float fanAlong = 0.f;
  float fanUp = 0.f;
  float fanSide = 0.f;
  float fanRoll = 0.f;
  float fanSize = 1.f;
  float fanRadius = 1.f;
  bool fanHideTipFx = true;
  bool fanBloom = false;
  bool fanAtFx = true;
  float tipFx[3] = {0.015f, 0.045f, 0.015f};
  bool ring = true;
  float ringAlpha = 0.8f;
  float ringSize = 1.f;
  bool visorRings = true;
  bool light = true;
  float lightDeg = 22.f;
  float lightRange = 12.f;
  float lightBright = 1.5f;
  float lightRgb[3] = {0.78f, 0.92f, 1.f};
};
Tune sTune;
Tune sPending;

constexpr float kSpinCentre[3] = {1.025659f, 0.190691f, 1.474003f};
constexpr float kSpinAxis[3] = {0.955715f, 0.293784f, -0.017309f};
constexpr float kHingePivot[3] = {0.98242f, 0.17744f, 1.519212f};
constexpr float kHingeAxis[3] = {-0.293843f, 0.955853f, -0.000873f};
constexpr float kBloomPivot[3] = {0.887161f, 0.148175f, 1.54017f};
constexpr uint32_t kFanModel[4] = {0xD7EAF001, 0xD7EAF003, 0xD7EAF002, 0};

struct Fans {
  float open = 0.f;
  bool target = false;
  int missiles = 0;
  float spin = 0.f;
  float speed = 0.f;
  bool clicking = false;
  float clickFrom = 0.f;
  float clickTo = 0.f;
  float clickT = 0.f;
  double advancedAt = -1.0;
  bool heldByAutofire = false;
};
Fans sFans;
bool sAutofire = false;
struct FanModel {
  std::unique_ptr< TToken< CModel > > token;
  std::unique_ptr< CModelData > data;
  bool missingLogged = false;
};
FanModel* const sFanModels = new FanModel[4];
float sCannonRows[3][3];
bool sCannonRowsSet = false;

float sBase = 0.f;
double sStamp = -1e9;
int sBeam = 0;

int sLoggedBeam = -1;

const CCubeModel* sMaskModel = nullptr;
uint32_t sMaskAssetId = 0;
int sMaskMaterialKey = -2;
uint64_t sMasks[2] = {0, 0};

bool sDrawing = false;

double Now() {
  static const std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
  return std::chrono::duration< double >(std::chrono::steady_clock::now() - t0).count();
}

float HeatAt(double t) {
  const double idle = t - sStamp - sTune.coolDelay;
  if (idle <= 0.0) {
    return sBase;
  }
  return std::max(0.f, sBase - float(idle / std::max(0.05f, sTune.coolTime)));
}

void AddHeat(float amount) {
  const double t = Now();
  sBase = std::clamp(HeatAt(t) + amount, 0.f, 1.f);
  sStamp = t;
}

void PureColour(int beam, float out[3]) {
  const uint32_t rgb = PortBeamColours::Colour(beam).value_or(PortBeamColours::DefaultColour(beam));
  const float c[3] = {float((rgb >> 16) & 0xFF) / 255.f, float((rgb >> 8) & 0xFF) / 255.f, float(rgb & 0xFF) / 255.f};
  const float lo = std::min({c[0], c[1], c[2]});
  const float hi = std::max({c[0], c[1], c[2]});
  for (int i = 0; i < 3; ++i) {
    out[i] = hi > lo ? (c[i] - lo) / (hi - lo) : 1.f;
  }
}

void GreenTo(const float colour[3], float scale, float rows[3][3]) {
  for (int i = 0; i < 3; ++i) {
    rows[i][0] = 0.f;
    rows[i][1] = colour[i] * scale;
    rows[i][2] = 0.f;
  }
}

void Identity(float scale, float rows[3][3]) {
  for (int i = 0; i < 3; ++i) {
    for (int j = 0; j < 3; ++j) {
      rows[i][j] = i == j ? scale : 0.f;
    }
  }
}

void FindMasks(const CCubeModel& model) {
  sMasks[0] = sMasks[1] = 0;
  const uint count = std::min< uint >(model.PortMaterialCount(), 64);
  float emissive[64];
  bool glows[64] = {};
  for (uint i = 0; i < count; ++i) {
    float values[19];
    const int floats = model.PortReadPBRMaterial(int(i), values);
    emissive[i] = floats > 0 ? std::max({values[0], values[1], values[2]}) : 0.f;
    glows[i] = emissive[i] > 0.f;
    if (glows[i] && sTune.material < 0 && std::fabs(emissive[i] - 4.f) < 1e-3f) {
      sMasks[0] |= uint64_t(1) << i;
    }
  }
  const char* how = "its glow strength 4";
  if (sTune.material >= 0) {
    how = "cannon_glow_material";
    if (uint(sTune.material) < count) {
      sMasks[0] = uint64_t(1) << sTune.material;
    }
  } else if (sMasks[0] == 0 && count > 0 && glows[0]) {
    how = "material 0 (no material at glow strength 4)";
    sMasks[0] = 1;
  }
  for (uint i = 0; i < count; ++i) {
    if (glows[i] && ((sMasks[0] >> i) & 1) == 0) {
      sMasks[1] |= uint64_t(1) << i;
    }
  }
  char list[256] = {};
  size_t used = 0;
  for (uint i = 0; i < count && used + 16 < sizeof(list); ++i) {
    used += size_t(std::snprintf(list + used, sizeof(list) - used, "%s%u:%g", i != 0 ? " " : "", i, emissive[i]));
  }
  PortLog::Write("[vr] cannon glow: body model, %u materials (glow strength %s): cannon mask 0x%llx by %s, suit glow "
                 "mask 0x%llx\n",
                 count, list, (unsigned long long)sMasks[0], how, (unsigned long long)sMasks[1]);
}

const char* BeamName(int beam) {
  const char* name = PortBeamColours::Name(beam);
  return name != nullptr && name[0] != '\0' ? name : "?";
}

float Smooth(float x) {
  x = std::clamp(x, 0.f, 1.f);
  return x * x * (3.f - 2.f * x);
}

CTransform4f AboutAxis(const float p[3], const float u[3], float deg) {
  const float len = std::sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
  const float x = u[0] / len, y = u[1] / len, z = u[2] / len;
  const float a = deg * 3.14159265f / 180.f;
  const float c = std::cos(a), s = std::sin(a), k = 1.f - c;
  const CMatrix3f r(c + k * x * x, k * x * y - s * z, k * x * z + s * y,
                    k * y * x + s * z, c + k * y * y, k * y * z - s * x,
                    k * z * x - s * y, k * z * y + s * x, c + k * z * z);
  const CVector3f point(p[0], p[1], p[2]);
  return CTransform4f(r, point - r * point);
}

CVector3f TipFxShift(const CStateManager& mgr) {
  if (!sTune.fanAtFx) {
    return CVector3f::Zero();
  }
  PortDreadSamus::CannonFit fit;
  if (!PortDreadSamus::FirstPersonCannonFit(int(mgr.GetPlayerState()->GetCurrentSuitRaw()), fit) &&
      !PortDreadSamus::FirstPersonCannonFit(0, fit)) {
    return CVector3f::Zero();
  }
  float up[3], side[3];
  PortDreadSamus::CannonFitBasis(fit, up, side);
  const float* f = sTune.tipFx;
  float out[3];
  for (int i = 0; i < 3; ++i) {
    out[i] = fit.tip[i] + f[0] * up[i] + f[1] * fit.axis[i] - f[2] * side[i] - kSpinCentre[i];
  }
  return CVector3f(out[0], out[1], out[2]);
}

CTransform4f Placement(const CVector3f& toFx) {
  const float len = std::sqrt(kSpinAxis[0] * kSpinAxis[0] + kSpinAxis[1] * kSpinAxis[1] + kSpinAxis[2] * kSpinAxis[2]);
  const CVector3f u(kSpinAxis[0] / len, kSpinAxis[1] / len, kSpinAxis[2] / len);
  const CVector3f across = CVector3f::Cross(u, CVector3f(0.f, 0.f, 1.f));
  const CVector3f side = across.CanBeNormalized() ? across.AsNormalized() : CVector3f(1.f, 0.f, 0.f);
  const CVector3f up = CVector3f::Cross(side, u);
  const float s = sTune.fanSize, r = sTune.fanRadius, k = 1.f - r;
  const float x = u.GetX(), y = u.GetY(), z = u.GetZ();
  const CMatrix3f m(s * (r + k * x * x), s * k * x * y, s * k * x * z,
                    s * k * y * x, s * (r + k * y * y), s * k * y * z,
                    s * k * z * x, s * k * z * y, s * (r + k * z * z));
  const CVector3f centre(kSpinCentre[0], kSpinCentre[1], kSpinCentre[2]);
  const CTransform4f sized(m, centre - m * centre);
  const CVector3f shift = toFx + (u * sTune.fanAlong + up * sTune.fanUp + side * sTune.fanSide) * 0.01f;
  return CTransform4f::Translate(shift) * AboutAxis(kSpinCentre, kSpinAxis, sTune.fanRoll) * sized;
}

void AdvanceFans(double t) {
  Fans& f = sFans;
  const float dt = f.advancedAt < 0.0 ? 0.f : float(std::clamp(t - f.advancedAt, 0.0, 0.1));
  f.advancedAt = t;
  if (dt <= 0.f) {
    return;
  }
  f.open = f.target ? std::min(1.f, f.open + dt / std::max(0.01f, sTune.fanOpenTime))
                    : std::max(0.f, f.open - dt / std::max(0.01f, sTune.fanCloseTime));
  if (f.clicking) {
    f.clickT = std::min(1.f, f.clickT + dt / std::max(0.01f, sTune.fanClickTime));
    f.spin = f.clickFrom + (f.clickTo - f.clickFrom) * Smooth(f.clickT);
    f.clicking = f.clickT < 1.f;
  }
  if (f.speed > 0.f) {
    f.spin += f.speed * 360.f * dt;
    f.speed *= std::exp(-dt / std::max(0.02f, f.target ? sTune.fanSpinCoast : sTune.fanSpinBrake));
    if (f.speed < 0.05f) {
      f.speed = 0.f;
    }
  }
  if (!f.clicking) {
    f.spin = std::fmod(f.spin, 360.f);
  }
}

}

void Shot(bool charged) {
  AddHeat(charged ? sTune.heatCharged : sTune.heatShot);
  if (sFans.heldByAutofire && !sAutofire && !sTune.fanHold) {
    AdvanceFans(Now());
    PortLog::Write("[vr] cannon fans: closing after %d missile(s) (a %s shot after the autofire stopped); open %.2f\n",
                   sFans.missiles, charged ? "charged" : "beam", sFans.open);
    sFans.target = false;
    sFans.missiles = 0;
    sFans.heldByAutofire = false;
  }
}

void Missile() {
  AddHeat(sTune.heatMissile);
  const double t = Now();
  AdvanceFans(t);
  Fans& f = sFans;
  f.target = true;
  ++f.missiles;
  if (f.missiles >= 2) {
    if (sTune.fanSpinFrom > 0 && f.missiles >= sTune.fanSpinFrom) {
      f.clicking = false;
      f.speed = std::min(sTune.fanSpinMax, f.speed + sTune.fanSpinKick);
    } else {
      const float to = (f.clicking ? f.clickTo : f.spin) + 120.f;
      f.clickFrom = f.spin;
      f.clickTo = to;
      f.clickT = 0.f;
      f.clicking = true;
    }
  }
}

void Tick(int beam, float charge, bool missiles, bool autofire) {
  sBeam = std::clamp(beam, 0, PortBeamColours::kBeamCount - 1);
  sAutofire = autofire;
  const double t = Now();
  AdvanceFans(t);
  if (sTune.fanHold) {
    sFans.target = true;
  } else if (!missiles && sFans.target && (autofire || sFans.heldByAutofire)) {
    if (!sFans.heldByAutofire) {
      PortLog::Write("[vr] cannon fans: staying open through the autofire after %d missile(s) (they close on the first "
                     "shot after it stops); open %.2f\n",
                     sFans.missiles, sFans.open);
    }
    sFans.heldByAutofire = true;
  } else if (!missiles && sFans.target) {
    PortLog::Write("[vr] cannon fans: closing after %d missile(s) (the gun left missile mode: a beam shot or the 7 s "
                   "timeout); open %.2f\n",
                   sFans.missiles, sFans.open);
    sFans.target = false;
    sFans.missiles = 0;
  }
  if (charge > 0.f) {
    sBase = std::max(HeatAt(t), std::clamp(sTune.heatCharging * charge, 0.f, 1.f));
    sStamp = t;
  }
  if (sBeam != sLoggedBeam) {
    sLoggedBeam = sBeam;
    const uint32_t rgb = PortBeamColours::Colour(sBeam).value_or(PortBeamColours::DefaultColour(sBeam));
    PortLog::Write("[vr] cannon glow: beam %s, colour %06X%s\n", BeamName(sBeam), unsigned(rgb),
                   sBeam == 0 && sTune.powerNative ? " (kept the suit's green: cannon_glow_power_native)" : "");
  }
}

bool HideTipFx() {
  return sTune.fanHideTipFx && sFans.target;
}

bool ThermalBodyCold() {
  static int sLogged = -1;
  if (int(sTune.thermalCold) != sLogged) {
    sLogged = int(sTune.thermalCold);
    PortLog::Write("[vr] cannon thermal: the VR body drawn %s (cannon_thermal_cold=%d, cannon_thermal_hot=%.2f)\n",
                   sTune.thermalCold ? "in the cold pass, then warm in the hot pass (the suit; the cannon's glow areas "
                                       "and barrel gradient on top, the Ice Beam ultra cold)"
                                     : "after the cold pass, as before 2026-11-27",
                   sLogged, sTune.thermalHot);
  }
  return sTune.thermalCold;
}

ThermalLook ThermalBodyLook() {
  ThermalLook l;
  l.heat = std::clamp(HeatAt(Now()), 0.f, 1.f);
  l.suitMul = sTune.thermalSuit;
  l.suitAdd = sTune.thermalSuitAdd;
  l.grad = sTune.thermalGrad + l.heat * sTune.thermalHot;
  l.glow = sTune.thermalGlow + l.heat * sTune.thermalHot;
  l.gradStart = sTune.thermalGradStart;
  l.ice = sTune.thermalIce;
  l.iceSuit = sTune.thermalIceSuit;
  l.iceCannon = sTune.thermalIceCannon;
  l.iceReverse = sTune.thermalIceReverse;
  return l;
}

uint64_t CannonMaterialMask(const CCubeModel& cube) {
  if (&cube != sMaskModel || cube.PortAssetId() != sMaskAssetId || sMaskMaterialKey != sTune.material) {
    sMaskModel = &cube;
    sMaskAssetId = cube.PortAssetId();
    sMaskMaterialKey = sTune.material;
    FindMasks(cube);
  }
  return sMasks[0];
}

CombatRing CombatRingTune() {
  return CombatRing{sTune.ring, sTune.ringAlpha, sTune.ringSize, sTune.visorRings};
}

Flashlight FlashlightTune() {
  return Flashlight{sTune.light, sTune.lightDeg, sTune.lightRange, sTune.lightBright,
                    {sTune.lightRgb[0], sTune.lightRgb[1], sTune.lightRgb[2]}};
}

namespace {
bool sFlatTest = false;
}
void SetFlatTest(bool on) {
  if (on != sFlatTest) {
    PortLog::Write("[vr] cannon flat test: %s (vrik_fake: the combat ring and the flashlight work off the headset)\n",
                   on ? "on" : "off");
  }
  sFlatTest = on;
}
bool FlatTest() { return sFlatTest; }

void SetTipFxOrigin(float up, float along, float side) {
  sPending.tipFx[0] = up;
  sPending.tipFx[1] = along;
  sPending.tipFx[2] = side;
}

bool TuneKey(const char* key, float number) {
  Tune& t = sPending;
  if (std::strcmp(key, "cannon_glow") == 0) t.glow = number != 0.f;
  else if (std::strcmp(key, "cannon_glow_body") == 0) t.body = number != 0.f;
  else if (std::strcmp(key, "cannon_glow_power_native") == 0) t.powerNative = number != 0.f;
  else if (std::strcmp(key, "cannon_glow_dim") == 0 && number >= 0.f) t.dim = number;
  else if (std::strcmp(key, "cannon_glow_hot") == 0 && number >= 0.f) t.hot = number;
  else if (std::strcmp(key, "cannon_heat_shot") == 0 && number >= 0.f) t.heatShot = number;
  else if (std::strcmp(key, "cannon_heat_charged") == 0 && number >= 0.f) t.heatCharged = number;
  else if (std::strcmp(key, "cannon_heat_missile") == 0 && number >= 0.f) t.heatMissile = number;
  else if (std::strcmp(key, "cannon_heat_charging") == 0 && number >= 0.f) t.heatCharging = number;
  else if (std::strcmp(key, "cannon_cool_delay") == 0 && number >= 0.f) t.coolDelay = number;
  else if (std::strcmp(key, "cannon_cool_time") == 0 && number > 0.f) t.coolTime = number;
  else if (std::strcmp(key, "cannon_glow_material") == 0) t.material = int(std::lround(number));
  else if (std::strcmp(key, "cannon_thermal_cold") == 0) t.thermalCold = number != 0.f;
  else if (std::strcmp(key, "cannon_thermal_hot") == 0 && number >= 0.f) t.thermalHot = number;
  else if (std::strcmp(key, "cannon_thermal_suit") == 0 && number >= 0.f) t.thermalSuit = number;
  else if (std::strcmp(key, "cannon_thermal_suit_add") == 0 && number >= 0.f) t.thermalSuitAdd = number;
  else if (std::strcmp(key, "cannon_thermal_grad") == 0 && number >= 0.f) t.thermalGrad = number;
  else if (std::strcmp(key, "cannon_thermal_glow") == 0 && number >= 0.f) t.thermalGlow = number;
  else if (std::strcmp(key, "cannon_thermal_grad_start") == 0 && number >= 0.f && number < 0.95f)
    t.thermalGradStart = number;
  else if (std::strcmp(key, "cannon_thermal_ice") == 0) t.thermalIce = number != 0.f;
  else if (std::strcmp(key, "cannon_thermal_ice_suit") == 0 && number >= 0.f) t.thermalIceSuit = number;
  else if (std::strcmp(key, "cannon_thermal_ice_cannon") == 0 && number >= 0.f) t.thermalIceCannon = number;
  else if (std::strcmp(key, "cannon_thermal_ice_reverse") == 0 && number >= 0.f) t.thermalIceReverse = number;
  else if (std::strcmp(key, "fans") == 0) t.fans = number != 0.f;
  else if (std::strcmp(key, "fan_open_deg") == 0) t.fanOpenDeg = number;
  else if (std::strcmp(key, "fan_open_time") == 0 && number >= 0.f) t.fanOpenTime = number;
  else if (std::strcmp(key, "fan_close_time") == 0 && number >= 0.f) t.fanCloseTime = number;
  else if (std::strcmp(key, "fan_click_time") == 0 && number >= 0.f) t.fanClickTime = number;
  else if (std::strcmp(key, "fan_spin_from") == 0 && number >= 0.f) t.fanSpinFrom = int(std::lround(number));
  else if (std::strcmp(key, "fan_spin_kick") == 0 && number >= 0.f) t.fanSpinKick = number;
  else if (std::strcmp(key, "fan_spin_max") == 0 && number >= 0.f) t.fanSpinMax = number;
  else if (std::strcmp(key, "fan_spin_coast") == 0 && number > 0.f) t.fanSpinCoast = number;
  else if (std::strcmp(key, "fan_spin_brake") == 0 && number > 0.f) t.fanSpinBrake = number;
  else if (std::strcmp(key, "fan_hold") == 0) t.fanHold = number != 0.f;
  else if (std::strcmp(key, "fan_along") == 0) t.fanAlong = number;
  else if (std::strcmp(key, "fan_up") == 0) t.fanUp = number;
  else if (std::strcmp(key, "fan_side") == 0) t.fanSide = number;
  else if (std::strcmp(key, "fan_roll") == 0) t.fanRoll = number;
  else if (std::strcmp(key, "fan_size") == 0 && number > 0.f) t.fanSize = number;
  else if (std::strcmp(key, "fan_radius") == 0 && number > 0.f) t.fanRadius = number;
  else if (std::strcmp(key, "fan_hide_tip_fx") == 0) t.fanHideTipFx = number != 0.f;
  else if (std::strcmp(key, "fan_bloom") == 0) t.fanBloom = number != 0.f;
  else if (std::strcmp(key, "fan_at_fx") == 0) t.fanAtFx = number != 0.f;
  else if (std::strcmp(key, "combat_ring") == 0) t.ring = number != 0.f;
  else if (std::strcmp(key, "combat_ring_alpha") == 0 && number >= 0.f) t.ringAlpha = number;
  else if (std::strcmp(key, "combat_ring_size") == 0 && number > 0.f) t.ringSize = number;
  else if (std::strcmp(key, "visor_rings_toggle") == 0) t.visorRings = number != 0.f;
  else if (std::strcmp(key, "flashlight") == 0) t.light = number != 0.f;
  else if (std::strcmp(key, "flashlight_deg") == 0 && number > 0.f && number <= 90.f) t.lightDeg = number;
  else if (std::strcmp(key, "flashlight_range") == 0 && number > 0.f) t.lightRange = number;
  else if (std::strcmp(key, "flashlight_bright") == 0 && number > 0.f) t.lightBright = number;
  else if (std::strcmp(key, "flashlight_r") == 0 && number >= 0.f) t.lightRgb[0] = std::min(number, 1.f);
  else if (std::strcmp(key, "flashlight_g") == 0 && number >= 0.f) t.lightRgb[1] = std::min(number, 1.f);
  else if (std::strcmp(key, "flashlight_b") == 0 && number >= 0.f) t.lightRgb[2] = std::min(number, 1.f);
  else return false;
  return true;
}

void TuneDone() {
  if (sPending.material != sTune.material) {
    sMaskModel = nullptr;
  }
  const Tune& n = sPending;
  const Tune& o = sTune;
  if (n.fanHold != o.fanHold || n.fanAlong != o.fanAlong || n.fanUp != o.fanUp || n.fanSide != o.fanSide ||
      n.fanRoll != o.fanRoll || n.fanSize != o.fanSize || n.fanRadius != o.fanRadius || n.fanBloom != o.fanBloom ||
      n.fanAtFx != o.fanAtFx || n.tipFx[0] != o.tipFx[0] || n.tipFx[1] != o.tipFx[1] || n.tipFx[2] != o.tipFx[2]) {
    char pivot[128];
    if (n.fanAtFx) {
      std::snprintf(pivot, sizeof(pivot), "on the tip particles' origin (vrik_fx up %.3f, along %.3f, side %.3f m)",
                    n.tipFx[0], n.tipFx[1], n.tipFx[2]);
    } else {
      std::snprintf(pivot, sizeof(pivot), "on the fit's tip as modelled");
    }
    PortLog::Write("[vr] cannon fans: placement along %+.1f cm, up %+.1f cm, side %+.1f cm, roll %+.0f deg, size x%.2f, "
                   "radius x%.2f; held open %s; opening %s; pivot %s\n",
                   n.fanAlong, n.fanUp, n.fanSide, n.fanRoll, n.fanSize, n.fanRadius, n.fanHold ? "yes" : "no",
                   n.fanBloom ? "bloom (back-edge hinge, front edges out round the muzzle)"
                              : "cowl (front-edge hinge, back edges lift)",
                   pivot);
  }
  sTune = sPending;
  sPending = Tune{};
}

void BeginBodyDraw(const CModelData& body, const CStateManager& mgr) {
  sDrawing = false;
  sCannonRowsSet = false;
  if (!sTune.glow || PortDebug::OriginalExperience() || mgr.GetThermalDrawFlag() != kTD_Bypass) {
    return;
  }
  const CModelData::EWhichModel which = CModelData::GetRenderingModel(mgr);
  const CModel* model = body.HasAnimation() ? *body.PickAnimatedModel(which).GetModel()
                                            : (body.HasNormalModel() ? *body.PickStaticModel(which) : nullptr);
  const CCubeModel* cube = model != nullptr ? model->GetCubeModel() : nullptr;
  if (cube == nullptr) {
    return;
  }
  if (cube != sMaskModel || cube->PortAssetId() != sMaskAssetId || sMaskMaterialKey != sTune.material) {
    sMaskModel = cube;
    sMaskAssetId = cube->PortAssetId();
    sMaskMaterialKey = sTune.material;
    FindMasks(*cube);
  }
  const float heat = HeatAt(Now());
  const float brightness = sTune.dim + (sTune.hot - sTune.dim) * heat;
  const bool native = sBeam == 0 && sTune.powerNative;
  float colour[3];
  PureColour(sBeam, colour);
  float rows[2][3][3];
  if (native) {
    Identity(brightness, rows[0]);
    Identity(1.f, rows[1]);
  } else {
    GreenTo(colour, brightness, rows[0]);
    GreenTo(colour, 1.f, rows[1]);
  }
  const uint64_t masks[2] = {sMasks[0], sTune.body && !native ? sMasks[1] : uint64_t(0)};
  CCubeModel::PortSetGlowMatrices(cube, rows, masks);
  std::memcpy(sCannonRows, rows[0], sizeof(sCannonRows));
  sCannonRowsSet = true;
  sDrawing = true;
}

void EndBodyDraw() {
  if (!sDrawing) {
    return;
  }
  sDrawing = false;
  CCubeModel::PortSetGlowMatrices(nullptr, nullptr, nullptr);
  PortBeamColours::Reapply();
}

void DrawFans(const CTransform4f& cannonToWorld, const CActorLights* lights, const CStateManager& mgr,
              int servedModel) {
  AdvanceFans(Now());
  if (!sTune.fans || sFans.open <= 0.f || servedModel < 0 || servedModel > 3 || kFanModel[servedModel] == 0) {
    return;
  }
  const CModelData::EWhichModel which = CModelData::GetRenderingModel(mgr);
  if (which != CModelData::kWM_Normal) {
    return;
  }
  FanModel& fm = sFanModels[servedModel];
  const uint32_t id = kFanModel[servedModel];
  if (!fm.token) {
    const SObjectTag tag('CMDL', id);
    if (!gpSimplePool->HasObject(tag)) {
      if (!fm.missingLogged) {
        fm.missingLogged = true;
        PortLog::Write("[vr] cannon fans: no fan model %08X (user\\mods\\cannon-fans missing?), the flaps stay hidden\n",
                       unsigned(id));
      }
      return;
    }
    fm.token.reset(new TToken< CModel >(gpSimplePool->GetObj(tag)));
    fm.token->Lock();
  }
  if (!fm.data) {
    if (!fm.token->IsLoaded()) {
      return;
    }
    fm.data.reset(new CModelData(CStaticRes(id, CVector3f(1.f, 1.f, 1.f))));
    PortLog::Write("[vr] cannon fans: fan model %08X loaded (served Dread model %d)\n", unsigned(id), servedModel);
  }
  const CModel* model = fm.data->HasNormalModel() ? *fm.data->PickStaticModel(which) : nullptr;
  const CCubeModel* cube = model != nullptr ? model->GetCubeModel() : nullptr;
  const bool glow = cube != nullptr && sCannonRowsSet;
  if (glow) {
    float rows[2][3][3];
    std::memcpy(rows[0], sCannonRows, sizeof(sCannonRows));
    std::memcpy(rows[1], sCannonRows, sizeof(sCannonRows));
    const uint count = std::min< uint >(cube->PortMaterialCount(), 64);
    const uint64_t all = count >= 64 ? ~uint64_t(0) : (uint64_t(1) << count) - 1;
    const uint64_t masks[2] = {all, 0};
    CCubeModel::PortSetGlowMatrices(cube, rows, masks);
  }
  const float openDeg = sTune.fanOpenDeg * Smooth(sFans.open);
  const CTransform4f hinge =
      sTune.fanBloom ? AboutAxis(kBloomPivot, kHingeAxis, -openDeg) : AboutAxis(kHingePivot, kHingeAxis, openDeg);
  const CTransform4f place = Placement(TipFxShift(mgr));
  for (int k = 0; k < 3; ++k) {
    const CTransform4f xf =
        cannonToWorld * place * AboutAxis(kSpinCentre, kSpinAxis, sFans.spin + 120.f * float(k)) * hinge;
    fm.data->Render(which, xf, lights, CModelFlags::Normal());
  }
  if (glow) {
    CCubeModel::PortSetGlowMatrices(nullptr, nullptr, nullptr);
    PortBeamColours::Reapply();
  }
}

}
