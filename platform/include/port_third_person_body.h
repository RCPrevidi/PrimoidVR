#pragma once

#include <algorithm>
#include <cmath>
#include <string>

class CStateManager;
class CActorLights;
class CTransform4f;
class CPlayer;
class CVector3f;

namespace PortThirdPersonBody {

enum class Stance { Idle, Stop, Loco, Jump, Fall, Land, Count };

inline constexpr float kGunUpSeconds = 1.f;
inline constexpr float kBlendSeconds = 0.25f;
inline constexpr float kAimMaxRadians = 1.4f;
inline constexpr float kAimInSeconds = 0.08f;
inline constexpr float kAimOutSeconds = 0.3f;
inline constexpr float kReachInSeconds = 0.1f;
inline constexpr float kReachOutSeconds = 0.3f;
inline constexpr float kReachStraight = 0.98f;
inline constexpr float kReachElbowOut = 0.5f;
inline constexpr float kStandSpeed = 0.5f;
inline constexpr float kAimGridSpeed = 3.f;
inline constexpr float kAimGridAccel = 10.f;

inline constexpr float kLandAirSeconds = 0.5f;

inline constexpr float kFadeDistance = 0.6f;
inline constexpr float kFadeAlpha = 0.2f;

inline constexpr float kSettleSeconds = 0.1f;

inline constexpr float kBrakeDecel = 30.f;
inline constexpr float kBrakeSeconds = 0.05f;
inline constexpr float kBrakeSpeed = 6.f;
inline constexpr float kBrakeHold = 1.2f;

inline Stance ChooseStance(float fwd, float side, bool grounded, float rise, Stance current,
                           bool done, bool landing, bool settled = true, bool braking = false) {
  if (!grounded && (rise != 0.f || current == Stance::Jump || current == Stance::Fall)) {
    return rise > 0.f ? Stance::Jump : Stance::Fall;
  }
  if ((current == Stance::Jump || current == Stance::Fall) && landing) {
    return Stance::Land;
  }
  const float speed = std::sqrt(fwd * fwd + side * side);
  if (speed < kStandSpeed) {
    if (current == Stance::Loco && !settled && !braking) {
      return Stance::Loco;
    }
    if (current == Stance::Loco || (current == Stance::Stop && !done)) {
      return Stance::Stop;
    }
    if (current == Stance::Land && !done) {
      return Stance::Land;
    }
    return Stance::Idle;
  }
  if (braking && (current == Stance::Loco || (current == Stance::Stop && !done))) {
    return Stance::Stop;
  }
  return Stance::Loco;
}

inline constexpr float kLegFlip = 0.2f;
inline bool LegsBackward(float fwd, float side, bool backward) {
  const float speed = std::sqrt(fwd * fwd + side * side);
  return backward ? fwd < kLegFlip * speed : fwd < -kLegFlip * speed;
}
inline float LegYaw(float fwd, float side, bool backward) {
  return backward ? std::atan2(side, -fwd) : std::atan2(-side, fwd);
}

inline void LocoWeights(float speed, const float* speeds, int N, float* w) {
  for (int i = 0; i < N; ++i) {
    w[i] = 0.f;
  }
  if (N <= 0) {
    return;
  }
  if (speed <= speeds[0]) {
    w[0] = 1.f;
    return;
  }
  for (int i = 0; i + 1 < N; ++i) {
    if (speed <= speeds[i + 1]) {
      const float span = speeds[i + 1] - speeds[i];
      const float t = span > 1e-4f ? (speed - speeds[i]) / span : 1.f;
      w[i] = 1.f - t;
      w[i + 1] = t;
      return;
    }
  }
  w[N - 1] = 1.f;
}

template <int N>
inline void LocoWeights(float speed, const float (&speeds)[N], float (&w)[N]) {
  LocoWeights(speed, speeds, N, w);
}

inline float CurvePeak(const float* d, int n) {
  constexpr float kTwoPi = 6.2831853f;
  float c = 0.f;
  float sn = 0.f;
  for (int k = 0; k < n; ++k) {
    c += d[k] * std::cos(kTwoPi * k / n);
    sn += d[k] * std::sin(kTwoPi * k / n);
  }
  const float p = std::atan2(sn, c) / kTwoPi;
  return p - std::floor(p);
}

inline float StopStart(float lead, bool rising, const float* stop, int n) {
  float amp = 0.f;
  for (int k = 0; k < n; ++k) {
    amp = std::max(amp, std::fabs(stop[k]));
  }
  if (amp <= 0.f) {
    return 0.f;
  }
  int moving = 0;
  for (int k = 0; k + 1 < n; ++k) {
    if (std::fabs(stop[k + 1] - stop[k]) > 0.02f * amp) {
      moving = k + 1;
    }
  }
  float best = 0.f;
  float bestMiss = 1e9f;
  for (int k = 0; k < moving; ++k) {
    const float a = stop[k] / amp;
    const float b = stop[k + 1] / amp;
    if ((b > a) != rising || a == b) {
      continue;
    }
    const float t = std::clamp((lead - a) / (b - a), 0.f, 1.f);
    const float miss = std::fabs(a + (b - a) * t - lead);
    if (miss < bestMiss - 1e-4f) {
      bestMiss = miss;
      best = (k + t) / n;
    }
  }
  return best;
}

inline float TurnPhase(float turned, const float* yaw, int n) {
  const float whole = n > 0 ? yaw[n] : 0.f;
  if (std::fabs(whole) < 1e-3f) {
    return 0.f;
  }
  float t = turned / whole;
  t = (t - std::floor(t)) * whole;
  float reached = 0.f;
  for (int k = 0; k < n; ++k) {
    const float a = reached;
    const float b = whole > 0.f ? std::max(yaw[k + 1], a) : std::min(yaw[k + 1], a);
    if (whole > 0.f ? b >= t : b <= t) {
      return (k + (b != a ? (t - a) / (b - a) : 0.f)) / n;
    }
    reached = b;
  }
  return 1.f;
}

inline float Approach(float value, float target, float step) {
  return value < target ? std::min(value + step, target) : std::max(value - step, target);
}

inline void SmoothToward(float& x, float& v, float target, float dt) {
  const float d = target - x;
  const float brake = std::sqrt(2.f * kAimGridAccel * std::fabs(d));
  const float want = std::copysign(std::min(brake, kAimGridSpeed), d);
  v = Approach(v, want, kAimGridAccel * dt);
  const float next = x + v * dt;
  if ((next - target) * (x - target) <= 0.f) {
    x = target;
    v = 0.f;
  } else {
    x = next;
  }
}

inline void AimGridWeights(float u, float v, float (&w)[9]) {
  for (float& x : w) {
    x = 0.f;
  }
  u = std::clamp(u, -1.f, 1.f) + 1.f;
  v = std::clamp(v, -1.f, 1.f) + 1.f;
  const int c = std::min(int(u), 1);
  const int r = std::min(int(v), 1);
  const float fu = u - c;
  const float fv = v - r;
  w[r * 3 + c] += (1.f - fu) * (1.f - fv);
  w[r * 3 + c + 1] += fu * (1.f - fv);
  w[(r + 1) * 3 + c] += (1.f - fu) * fv;
  w[(r + 1) * 3 + c + 1] += fu * fv;
}

inline constexpr float kBackDuty = 0.6f;
inline constexpr float kBackToeDown = 0.35f;
inline constexpr float kBackToeUp = 0.2f;

struct BackFoot {
  float y;
  float lift;
  float pitch;
};
inline BackFoot BackpedalFoot(float phase, float duty = kBackDuty) {
  const float p = phase - std::floor(phase);
  const auto ease = [](float t) { return t * t * (3.f - 2.f * t); };
  if (p < duty) {
    const float t = p / duty;
    float pitch = 0.f;
    if (t < 0.2f) {
      pitch = -kBackToeDown * (1.f - ease(t / 0.2f));
    } else if (t > 0.85f) {
      pitch = kBackToeUp * ease((t - 0.85f) / 0.15f);
    }
    return {-1.f + 2.f * t, 0.f, pitch};
  }
  const float t = (p - duty) / (1.f - duty);
  return {1.f - 2.f * ease(t), std::sin(3.14159265f * t), kBackToeUp + (-kBackToeDown - kBackToeUp) * ease(t)};
}

inline float BackpedalBob(float phaseL, float duty = kBackDuty) {
  return 0.5f * (1.f - std::cos(4.f * 3.14159265f * (phaseL - duty * 0.5f)));
}

inline float KneeAngle(float a, float b, float d) {
  return std::acos(std::clamp((a * a + b * b - d * d) / (2.f * a * b), -1.f, 1.f));
}

inline constexpr float kStepAngle = 0.96f;
inline constexpr float kStepFlip = 0.09f;
inline bool Stepping(float fwd, float side, bool stepping) {
  const float a = std::atan2(std::fabs(side), fwd);
  return stepping ? a > kStepAngle - kStepFlip : a > kStepAngle + kStepFlip;
}

inline float StepWiden(float across, float half, float gap, float minGap) {
  return std::max(std::fabs(across) * half - 0.5f * (gap - minGap), 0.f);
}

void NoteShot(const CStateManager& mgr);
void Update(CStateManager& mgr, float dt);
bool Ready();
void PreRender(const CStateManager& mgr);
bool Render(const CStateManager& mgr, const CTransform4f& xf, const CActorLights* lights);
bool CannonPosition(const CPlayer& player, CVector3f& out);
bool TakeMuzzle(CTransform4f& out);
bool GrappleHand(const CPlayer& player, CVector3f& out);
inline constexpr float kStompLegAhead = 0.4f;
void SetStompLeg(bool load, bool show, float raise, float slam, float retract, float lift,
                 float footX, float footY, float footZ, float shiftX = 0.f, float shiftY = 0.f);
bool StompLegWanted();
void UpdateStompLeg(CStateManager& mgr);
bool StompLegShown();
void RenderStompLeg(const CStateManager& mgr);

struct VrBodyInputs {
  bool load = false;
  bool show = false;
  float eye[3] = {};
  float facing[3] = {0.f, 1.f, 0.f};
  bool haveCam = false;
  float cam[12] = {};
  float floorZ = 0.f;
  float unitsPerMeter = 1.55f;
  float samusHeight = 1.75f;
  float playerHeight = 1.75f;
  bool haveLeftWrist = false;
  float leftWrist[3] = {};
  bool haveRightElbow = false;
  float rightElbow[3] = {};
  float back = 0.f;
  float dt = 0.f;
  bool onGround = true;
  float vz = 0.f;
  bool terrain = true;
  bool cannonDepth = false;
  bool cannonHide = false;
  bool cannonBoth = false;
  bool neckCap = true;
  float neckR = 0.08f;
  float skirtR = 0.17f;
  float skirtD = 0.12f;
  bool phazonAura = false;

  float stepDistance = 0.18f;
  float stepTime = 0.22f;
  float stepLift = 0.08f;
  float kickT = -1.f;
  float kickPitch = 0.f;
  float stompT = -1.f;
  float kickHitAt = 0.2f;
  float kickTime = 0.5f;
  float kickReach = 0.7f;
  float kickHeight = 0.7f;
  bool handPose = false;
  float gripRight[3] = {1.f, 0.f, 0.f};
  float gripForward[3] = {0.f, 1.f, 0.f};
  float gripUp[3] = {0.f, 0.f, 1.f};
  float hand[6] = {};
  int handSuit = 0;
  bool leftOnCannon = false;
  int leftOnCannonGrab = 0;
  float gripPos[3] = {};
  bool gripFingers = true;
  bool gripSnap = true;
  float gripPalm = 0.f;
  float gripSnapMax = 0.25f;

  bool rainArms = true;
  bool rainBody = true;

  bool collideHandCannon = true;
  bool collideHandLegs = true;
  bool collideFingers = true;
  float handRadius = 0.04f;
  float legRadius[2] = {0.08f, 0.06f};
  float fingerCurlMax = 70.f;
  bool wallValid = false;
  float wallPoint[3] = {};
  float wallNormal[3] = {0.f, 0.f, 1.f};
};
void SetVrBody(const VrBodyInputs& in, const CStateManager* mgr = nullptr);
bool VrBodyShown();
bool VrBodyHandAnchorGap(float& metres);
bool VrBodyElbowBind(float out[3]);
bool VrKickPoint(CVector3f& out);
bool VrBodyLegCapsules(CVector3f a[2][2], CVector3f b[2][2], float radius[2][2]);
void RenderVrBody(const CStateManager& mgr);
void RenderVrBodyHeat(const CStateManager& mgr);

void Release();
void Suspend();

std::string DescribeClips();
std::string DescribeFeet();
bool PinClip(const char* name, float phase, float yaw = 0.f);
enum class BackWalk { Struggle, Reverse, Procedural };
void SetBackWalk(BackWalk mode);
BackWalk GetBackWalk();

}
