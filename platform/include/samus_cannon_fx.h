#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace SamusCannonFx {

enum Beam { kPower = 0, kWave = 1, kIce = 2, kPlasma = 3, kPhazon = 4 };
enum Shape { kRing = 0, kCone = 1, kFront = 2, kSleeve = 3 };
using C4 = std::array<float, 4>;

constexpr float kCannonScale = 1.0f;
constexpr float kTipToElbow = 0.5626f;
constexpr float kOutline[11][2] = {{0.0f, 0.0474f},    {0.0563f, 0.0610f}, {0.1125f, 0.0696f}, {0.1688f, 0.0849f},
                                   {0.2250f, 0.0878f}, {0.2813f, 0.1016f}, {0.3375f, 0.1115f}, {0.3938f, 0.1282f},
                                   {0.4501f, 0.1351f}, {0.5063f, 0.1334f}, {0.5626f, 0.1180f}};
constexpr float kSwapTime = 0.56f;
constexpr float kSwapSwitch = 0.28f;
constexpr float kShotLifeMax = 0.3f;
constexpr float kPi = 3.14159265358979f;

constexpr float kPal[5][3][3] = {
    {{1.00f, 0.92f, 0.62f}, {1.00f, 0.66f, 0.16f}, {0.92f, 0.36f, 0.05f}},
    {{0.95f, 0.82f, 1.00f}, {0.72f, 0.32f, 1.00f}, {0.45f, 0.10f, 0.82f}},
    {{0.90f, 1.00f, 1.00f}, {0.48f, 0.86f, 1.00f}, {0.20f, 0.52f, 0.96f}},
    {{1.00f, 0.95f, 0.76f}, {1.00f, 0.46f, 0.10f}, {0.86f, 0.13f, 0.04f}},
    {{0.82f, 1.00f, 0.95f}, {0.20f, 0.90f, 0.84f}, {0.04f, 0.36f, 0.46f}},
};

inline double Hash01(int a, long long b, int c) {
  uint32_t h = static_cast<uint32_t>(a) * 0x9E3779B1u + static_cast<uint32_t>(b) * 0x85EBCA77u +
               static_cast<uint32_t>(c) * 0xC2B2AE3Du + 0x27D4EB2Fu;
  h ^= h >> 15; h *= 0x2C1B3C6Du;
  h ^= h >> 12; h *= 0x297A2D39u;
  h ^= h >> 15;
  return h / 4294967295.0;
}
inline double Clamp01(double x) { return x < 0.0 ? 0.0 : (x > 1.0 ? 1.0 : x); }
inline double Smooth(double x) { x = Clamp01(x); return x * x * (3.0 - 2.0 * x); }
inline C4 Rgba(int beam, int slot, float a) { return {kPal[beam][slot][0], kPal[beam][slot][1], kPal[beam][slot][2], a}; }

inline double OutlineRadius(double dist) {
  const double d = std::fmax(0.0, std::fmin(kTipToElbow, dist));
  for (int i = 0; i < 10; ++i)
    if (d <= kOutline[i + 1][0]) {
      const double u = (d - kOutline[i][0]) / (kOutline[i + 1][0] - kOutline[i][0]);
      return kOutline[i][1] + (kOutline[i + 1][1] - kOutline[i][1]) * u;
    }
  return kOutline[10][1];
}

inline double SwapFront(double ts) {
  if (ts < 0.06) return 0.0;
  if (ts < 0.26) return Smooth((ts - 0.06) / 0.20);
  if (ts < 0.30) return 1.0;
  if (ts < 0.50) return 1.0 - Smooth((ts - 0.30) / 0.20);
  return 0.0;
}

struct Emitter {
  int id = 0; Shape shape = kRing;
  double y0 = 0, r0 = 0, rate = 0; int burst = 0; double t0 = 0;
  double life = 0.3, lifeJit = 0.3, vR = 0, vY = 0, speed = 0, cone = 0, omega = 0, aUp = 0, jitV = 0.2, conv = 0;
  double wobAmp = 0, wobLobes = 0, wobSpeed = 0, size0 = 0.005, size1 = 0.002;
  C4 col0{1, 1, 1, 1}, col1{1, 1, 1, 0};
  double flicker = 0, streak = 0, gain = 1, pulseHz = 0, swapT0 = 0; int oldBeam = 0, newBeam = 0;
  int atlas = 0, f0 = 0, nf = 1, fmode = 2; double fps = 0; int spinRand = 1; double spin = 0; int orient = 0;
};

struct State {
  int beam = kPower;
  double t = 0;
  double charge = 0;
  double chargedT = -1;
  double shotT = -1e9;
  bool shotCharged = false;
  double missileT = -1e9;
  double swapT = -1e9;
  int swapFrom = kPower, swapTo = kPower;
};

inline void IdleEmitters(int b, double c, double gain, int base, std::vector<Emitter>& out) {
  const double sp = 1.0 + 2.0 * c;
  Emitter e;
  e.id = base + 0; e.shape = kCone; e.y0 = 0.004; e.cone = 0.6; e.speed = 0.04; e.rate = 45.0 * (1.0 + 2.0 * c);
  e.life = 0.22; e.size0 = 0.018 * (1.0 + 1.0 * c); e.size1 = 0.006; e.col0 = Rgba(b, 0, 0.75f); e.col1 = Rgba(b, 1, 0.0f);
  e.flicker = 0.2; e.gain = gain; out.push_back(e);
  Emitter a, d;
  a.id = base + 1; d.id = base + 2; a.gain = gain; d.gain = gain;
  if (b == kPower) {
    a.shape = kRing; a.r0 = 0.042; a.rate = 20; a.life = 0.6; a.omega = 2.4 * sp; a.vY = 0.02; a.size0 = 0.006;
    a.size1 = 0.002; a.col0 = {1.0f, 0.78f, 0.30f, 1.0f}; a.col1 = {1.0f, 0.42f, 0.06f, 0.0f}; a.streak = 0.04; a.flicker = 0.1;
    d.shape = kCone; d.cone = 1.2; d.speed = 0.12; d.rate = 6; d.life = 0.35; d.size0 = 0.003; d.size1 = 0.002;
    d.col0 = Rgba(b, 0, 1.0f); d.col1 = Rgba(b, 1, 0.0f); d.streak = 0.06;
  } else if (b == kWave) {
    a.shape = kRing; a.r0 = 0.038; a.wobAmp = 0.3; a.wobLobes = 3; a.wobSpeed = 10; a.rate = 36; a.life = 0.4;
    a.omega = 4.0 * sp; a.size0 = 0.005; a.size1 = 0.002; a.col0 = {0.85f, 0.60f, 1.0f, 1.0f}; a.col1 = {0.50f, 0.12f, 0.95f, 0.0f};
    d.shape = kRing; d.r0 = 0.040; d.rate = 25; d.life = 0.05; d.omega = 40; d.size0 = 0.003; d.size1 = 0.003;
    d.col0 = Rgba(b, 0, 1.0f); d.col1 = Rgba(b, 1, 0.0f); d.streak = 0.012; d.flicker = 0.5;
  } else if (b == kIce) {
    a.shape = kRing; a.r0 = 0.034; a.rate = 30; a.life = 0.5; a.vY = 0.05; a.vR = 0.025; a.size0 = 0.005; a.size1 = 0.009;
    a.col0 = {0.90f, 1.0f, 1.0f, 0.9f}; a.col1 = {0.40f, 0.75f, 1.0f, 0.0f}; a.flicker = 0.45; a.omega = 0.6 * sp;
    d.shape = kRing; d.y0 = -0.01; d.r0 = 0.050; d.rate = 10; d.life = 1.2; d.vY = -0.06; d.aUp = -0.02; d.jitV = 0.5;
    d.size0 = 0.004; d.size1 = 0.003; d.col0 = {0.85f, 0.95f, 1.0f, 0.8f}; d.col1 = {0.60f, 0.85f, 1.0f, 0.0f}; d.flicker = 0.6;
  } else if (b == kPlasma) {
    a.shape = kRing; a.r0 = 0.020; a.rate = 70; a.life = 0.18; a.vY = 0.22; a.vR = 0.10; a.omega = 6.0 * sp; a.size0 = 0.012;
    a.size1 = 0.003; a.col0 = {1.0f, 0.90f, 0.60f, 1.0f}; a.col1 = {0.90f, 0.15f, 0.03f, 0.0f}; a.streak = 0.06;
    d.shape = kCone; d.cone = 0.9; d.speed = 0.05; d.rate = 12; d.life = 0.8; d.aUp = 0.15; d.jitV = 0.6; d.size0 = 0.004;
    d.size1 = 0.001; d.col0 = {1.0f, 0.60f, 0.20f, 1.0f}; d.col1 = {0.80f, 0.10f, 0.0f, 0.0f}; d.flicker = 0.5;
  } else {
    a.shape = kRing; a.r0 = 0.040; a.wobAmp = 0.4; a.wobLobes = 5; a.wobSpeed = 23; a.rate = 40; a.life = 0.3;
    a.omega = -5.0 * sp; a.size0 = 0.006; a.size1 = 0.002; a.col0 = {0.70f, 1.0f, 0.95f, 1.0f}; a.col1 = {0.05f, 0.40f, 0.50f, 0.0f};
    a.flicker = 0.7;
    d.shape = kCone; d.cone = 2.0; d.speed = 0.08; d.rate = 10; d.life = 0.5; d.aUp = -0.1; d.size0 = 0.004; d.size1 = 0.002;
    d.col0 = Rgba(b, 0, 1.0f); d.col1 = Rgba(b, 2, 0.0f);
  }
  out.push_back(a); out.push_back(d);
  if (b == kPower) {
    Emitter w;
    w.id = base + 3; w.shape = kRing; w.r0 = 0.030; w.rate = 8; w.life = 0.7; w.omega = 1.8 * sp; w.vY = 0.03;
    w.size0 = 0.014; w.size1 = 0.010; w.col0 = {1.0f, 1.0f, 1.0f, 0.7f}; w.col1 = {1.0f, 0.9f, 0.6f, 0.0f}; w.streak = 0.5;
    w.gain = gain; out.push_back(w);
  } else if (b == kWave) {
    Emitter w;
    w.id = base + 3; w.shape = kRing; w.r0 = 0.025; w.rate = 14; w.life = 0.08; w.vR = 0.35; w.size0 = 0.014;
    w.size1 = 0.012; w.col0 = {1.0f, 1.0f, 1.0f, 0.9f}; w.col1 = {1.0f, 1.0f, 1.0f, 0.0f}; w.streak = 0.12;
    w.gain = gain; out.push_back(w);
  }
}

inline void ChargeEmitters(int b, double c, double chargedT, int base, std::vector<Emitter>& out) {
  if (c > 0.0) {
    Emitter e;
    e.id = base + 0; e.shape = kRing; e.y0 = 0.03; e.r0 = 0.08 + 0.03 * c; e.conv = -1.0; e.rate = 30.0 + 150.0 * c;
    e.life = 0.22; e.omega = 3.0; e.size0 = 0.003; e.size1 = 0.006; e.col0 = Rgba(b, 1, 0.25f); e.col1 = Rgba(b, 0, 0.8f);
    e.streak = 0.06; out.push_back(e);
  }
  if (chargedT >= 0.0) {
    Emitter e;
    e.id = base + 1; e.shape = kRing; e.y0 = 0.01; e.r0 = 0.065; e.rate = 70; e.life = 0.14; e.omega = 9.0;
    e.size0 = 0.007; e.size1 = 0.003; e.col0 = Rgba(b, 0, 0.9f); e.col1 = Rgba(b, 2, 0.0f); e.pulseHz = 6.0; out.push_back(e);
  }
}

inline void ShotEmitters(int b, double tShot, bool charged, int base, std::vector<Emitter>& out) {
  const int k = charged ? 2 : 1;
  const double s = charged ? 1.6 : 1.0;
  Emitter f;
  f.id = base + 0; f.shape = kCone; f.burst = 6; f.t0 = tShot; f.life = 0.08; f.size0 = 0.05 * s; f.size1 = 0.14 * s;
  f.col0 = Rgba(b, 0, 0.6f); f.col1 = Rgba(b, 1, 0.0f); out.push_back(f);
  Emitter p;
  p.id = base + 1; p.shape = kCone; p.burst = 24 * k; p.t0 = tShot; p.cone = 0.6; p.speed = 1.6; p.jitV = 0.4; p.life = 0.12;
  p.size0 = 0.006; p.size1 = 0.002; p.col0 = Rgba(b, 0, 1.0f); p.col1 = Rgba(b, 1, 0.0f); p.streak = 0.03; out.push_back(p);
  Emitter x;
  x.id = base + 2; x.t0 = tShot;
  if (b == kPower) {
    x.shape = kRing; x.burst = 20 * k; x.r0 = 0.03; x.vR = 1.0; x.life = 0.12; x.size0 = 0.005; x.size1 = 0.003;
    x.col0 = Rgba(b, 1, 1.0f); x.col1 = Rgba(b, 2, 0.0f); out.push_back(x);
  } else if (b == kWave) {
    x.shape = kRing; x.burst = 24 * k; x.r0 = 0.03; x.vR = 0.7; x.wobAmp = 0.35; x.wobLobes = 3; x.life = 0.14;
    x.size0 = 0.005; x.size1 = 0.002; x.col0 = Rgba(b, 1, 1.0f); x.col1 = Rgba(b, 2, 0.0f); out.push_back(x);
  } else if (b == kIce) {
    x.shape = kCone; x.burst = 10 * k; x.cone = 1.3; x.speed = 0.8; x.life = 0.25; x.size0 = 0.007; x.size1 = 0.004;
    x.col0 = Rgba(b, 0, 1.0f); x.col1 = Rgba(b, 2, 0.0f); x.streak = 0.03; out.push_back(x);
  } else if (b == kPlasma) {
    x.shape = kCone; x.burst = 30 * k; x.cone = 0.9; x.speed = 1.1; x.life = 0.16; x.size0 = 0.012; x.size1 = 0.003;
    x.col0 = {1.0f, 0.85f, 0.5f, 1.0f}; x.col1 = {0.9f, 0.2f, 0.05f, 0.0f}; x.streak = 0.04; out.push_back(x);
  }
}

inline void MissileEmitters(double tM, int base, std::vector<Emitter>& out) {
  Emitter a, r, s;
  a.id = base + 0; a.shape = kCone; a.burst = 5; a.t0 = tM; a.life = 0.07; a.size0 = 0.06; a.size1 = 0.16;
  a.col0 = {1.0f, 0.95f, 0.85f, 0.9f}; a.col1 = {1.0f, 0.55f, 0.2f, 0.0f};
  r.id = base + 1; r.shape = kRing; r.burst = 28; r.t0 = tM; r.r0 = 0.03; r.vR = 0.9; r.life = 0.15; r.size0 = 0.006;
  r.size1 = 0.004; r.col0 = {1.0f, 0.85f, 0.6f, 1.0f}; r.col1 = {1.0f, 0.4f, 0.1f, 0.0f};
  s.id = base + 2; s.shape = kCone; s.burst = 16; s.t0 = tM; s.cone = 0.35; s.speed = 2.0; s.life = 0.1; s.size0 = 0.005;
  s.size1 = 0.002; s.col0 = {1.0f, 1.0f, 1.0f, 1.0f}; s.col1 = {1.0f, 0.7f, 0.4f, 0.0f}; s.streak = 0.025;
  out.push_back(a); out.push_back(r); out.push_back(s);
}

inline void SwapEmitters(int ob, int nb, double tSwap, int base, std::vector<Emitter>& out) {
  Emitter f;
  f.id = base + 0; f.shape = kFront; f.rate = 600; f.life = 0.15; f.lifeJit = 0.3; f.omega = 6.0; f.size0 = 0.014;
  f.size1 = 0.006; f.col0 = Rgba(ob, 1, 1.0f); f.col1 = Rgba(ob, 2, 0.0f); f.swapT0 = tSwap; f.oldBeam = ob; f.newBeam = nb;
  Emitter g = f;
  g.id = base + 4; g.rate = 120; g.life = 0.08; g.lifeJit = 0.2; g.omega = 2.0; g.size0 = 0.05; g.size1 = 0.03;
  g.col0 = Rgba(ob, 1, 0.35f); g.col1 = Rgba(ob, 2, 0.0f);
  Emitter v;
  v.id = base + 1; v.shape = kSleeve; v.rate = 200; v.life = 0.20; v.size0 = 0.006; v.size1 = 0.003;
  v.col0 = Rgba(ob, 2, 0.7f); v.col1 = Rgba(ob, 2, 0.0f); v.flicker = 0.5; v.swapT0 = tSwap; v.oldBeam = ob; v.newBeam = nb;
  Emitter in;
  in.id = base + 2; in.shape = kRing; in.burst = 16; in.t0 = tSwap; in.y0 = 0.01; in.r0 = 0.07; in.conv = -1.0;
  in.life = 0.10; in.size0 = 0.006; in.size1 = 0.004; in.col0 = Rgba(ob, 1, 1.0f); in.col1 = Rgba(ob, 0, 0.0f); in.streak = 0.06;
  Emitter bl;
  bl.id = base + 3; bl.shape = kCone; bl.burst = 24; bl.t0 = tSwap + 0.50; bl.cone = 1.4; bl.speed = 0.7; bl.life = 0.15;
  bl.size0 = 0.007; bl.size1 = 0.002; bl.col0 = Rgba(nb, 0, 1.0f); bl.col1 = Rgba(nb, 1, 0.0f); bl.streak = 0.03;
  out.push_back(f); out.push_back(g); out.push_back(v); out.push_back(in); out.push_back(bl);
}

enum Role { kCore, kSig1, kSig2, kSig3, kInflow, kHalo, kRoleFront, kRoleSleeve, kSwapIn, kSwapOut, kGlow, kFlash, kSpray,
            kExtra, kMFlash, kMRing, kMSpray };

struct Spr {
  int atlas = 0, f0 = 0, nf = 1, fmode = 2;
  double fps = 0; int spinRand = 1; double spin = 0; int orient = 0; double sizeScale = 1;
  bool setStreak = false; double streak = 0; bool setCol = false; C4 col0{}, col1{};
};

inline Spr S(int atlas, int f0, int nf, int fmode) { Spr s; s.atlas = atlas; s.f0 = f0; s.nf = nf; s.fmode = fmode; return s; }
inline Spr& Col(Spr& s, C4 a, C4 b) { s.setCol = true; s.col0 = a; s.col1 = b; return s; }

inline Role RoleOf(int id) {
  const int g = id / 100;
  if (g == 1) return static_cast<Role>(kCore + id % 10);
  if (g == 2) return id % 100 == 0 ? kInflow : kHalo;
  if (g == 3) { const Role r[5] = {kRoleFront, kRoleSleeve, kSwapIn, kSwapOut, kGlow}; return r[id % 100]; }
  if (g == 4) { const Role r[3] = {kFlash, kSpray, kExtra}; return r[id % 100]; }
  const Role r[3] = {kMFlash, kMRing, kMSpray}; return r[id % 100];
}

inline bool BeamSprite(int beam, Role role, Spr& s) {
  const C4 W1{1, 1, 1, 1}, W0{1, 1, 1, 0}, W09{1, 1, 1, 0.9f}, W085{1, 1, 1, 0.85f}, W03{1, 1, 1, 0.3f};
  if (beam == kPower) {
    switch (role) {
      case kCore: s = S(1, 40, 8, 2); s.spin = 0.8; s.sizeScale = 1.7; Col(s, W085, {1, 0.9f, 0.7f, 0}); return true;
      case kSig1: s = S(1, 0, 8, 1); s.fps = 14; s.spin = 1.2; s.sizeScale = 4.0; s.setStreak = true; s.streak = 0;
        Col(s, W1, {1, 0.85f, 0.6f, 0}); return true;
      case kSig2: s = S(1, 8, 8, 2); s.sizeScale = 5.0; s.setStreak = true; s.streak = 0; Col(s, W1, {1, 0.9f, 0.6f, 0}); return true;
      case kSig3: s = S(1, 16, 8, 0); s.orient = 1; s.spinRand = 0; return true;
      case kInflow: s = S(1, 0, 8, 1); s.fps = 16; s.spin = 1.0; s.sizeScale = 3.0; s.setStreak = true; s.streak = 0;
        Col(s, W03, W09); return true;
      case kHalo: s = S(1, 0, 8, 1); s.fps = 20; s.spin = 2.0; s.sizeScale = 2.6; Col(s, W09, {1, 0.85f, 0.6f, 0}); return true;
      case kFlash: s = S(1, 24, 16, 0); s.spinRand = 0; s.sizeScale = 1.2; Col(s, W09, W0); return true;
      case kSpray: s = S(1, 8, 8, 2); s.sizeScale = 2.0; s.setStreak = true; s.streak = 0; Col(s, W1, {1, 0.9f, 0.6f, 0}); return true;
      case kExtra: s = S(1, 0, 8, 1); s.fps = 20; s.sizeScale = 2.6; Col(s, W1, {1, 0.85f, 0.6f, 0}); return true;
      default: return false;
    }
  }
  if (beam == kWave) {
    switch (role) {
      case kCore: s = S(2, 32, 8, 1); s.fps = 24; s.sizeScale = 1.7; Col(s, W085, W0); return true;
      case kSig1: s = S(2, 24, 8, 1); s.fps = 30; s.sizeScale = 3.2; Col(s, W1, {0.85f, 0.7f, 1, 0}); return true;
      case kSig2: s = S(2, 0, 16, 1); s.fps = 40; s.orient = 1; s.sizeScale = 4.0; Col(s, W1, W0); return true;
      case kSig3: s = S(2, 0, 16, 2); s.orient = 1; return true;
      case kInflow: s = S(2, 24, 8, 1); s.fps = 30; s.orient = 1; s.setStreak = true; s.streak = 0.08; s.sizeScale = 2.0;
        Col(s, W03, W09); return true;
      case kHalo: s = S(2, 0, 16, 1); s.fps = 40; s.orient = 1; s.setStreak = true; s.streak = 0.04; s.sizeScale = 1.8;
        Col(s, W09, W0); return true;
      case kFlash: s = S(2, 16, 8, 0); s.sizeScale = 1.1; Col(s, W09, W0); return true;
      case kSpray: s = S(2, 0, 16, 2); s.orient = 1; s.sizeScale = 1.8; Col(s, W1, W0); return true;
      case kExtra: s = S(2, 24, 8, 1); s.fps = 30; s.sizeScale = 3.0; Col(s, W1, W0); return true;
      default: return false;
    }
  }
  if (beam == kPlasma) {
    switch (role) {
      case kCore: s = S(3, 40, 8, 1); s.fps = 12; s.spin = 1.5; s.sizeScale = 1.8; Col(s, W09, {1, 0.8f, 0.6f, 0}); return true;
      case kSig1: s = S(3, 0, 16, 0); s.orient = 2; s.sizeScale = 4.0; Col(s, W1, {1, 0.85f, 0.7f, 0}); return true;
      case kSig2: s = S(3, 16, 8, 2); s.sizeScale = 2.5; Col(s, W1, {1, 0.6f, 0.4f, 0}); return true;
      case kInflow: s = S(3, 16, 8, 2); s.orient = 1; s.sizeScale = 1.8; Col(s, W03, W09); return true;
      case kHalo: s = S(3, 0, 16, 0); s.orient = 2; s.setStreak = true; s.streak = 0.05; s.sizeScale = 3.0;
        Col(s, W09, {1, 0.8f, 0.6f, 0}); return true;
      case kFlash: s = S(3, 24, 16, 0); s.sizeScale = 0.9; Col(s, W09, W0); return true;
      case kSpray: s = S(3, 16, 8, 2); s.orient = 1; s.sizeScale = 1.6; Col(s, W1, {1, 0.6f, 0.4f, 0}); return true;
      case kExtra: s = S(3, 0, 16, 0); s.orient = 2; s.sizeScale = 2.5; Col(s, W1, {1, 0.8f, 0.6f, 0}); return true;
      default: return false;
    }
  }
  return false;
}

inline Spr SharedSprite(Role role) {
  Spr s;
  switch (role) {
    case kCore: s = S(0, 0, 4, 2); s.sizeScale = 1.5; break;
    case kSig1: s = S(0, 0, 4, 2); s.sizeScale = 2.0; break;
    case kSig2: s = S(0, 24, 8, 2); s.sizeScale = 2.5; break;
    case kSig3: s = S(0, 8, 8, 2); s.orient = 1; break;
    case kInflow: s = S(0, 8, 8, 2); s.orient = 1; break;
    case kHalo: s = S(0, 0, 4, 2); s.sizeScale = 1.5; break;
    case kFlash: s = S(0, 32, 8, 2); break;
    case kSpray: s = S(0, 8, 8, 2); s.orient = 1; break;
    case kExtra: s = S(0, 24, 8, 2); s.orient = 1; s.sizeScale = 1.5; break;
    case kMFlash: s = S(0, 32, 8, 2); break;
    case kMRing: s = S(0, 0, 3, 2); s.sizeScale = 1.6; break;
    case kMSpray: s = S(0, 8, 8, 2); s.orient = 1; break;
    case kRoleFront: s = S(0, 0, 3, 2); s.sizeScale = 2.0; break;
    case kGlow: s = S(0, 5, 3, 2); s.sizeScale = 1.4; break;
    case kRoleSleeve: s = S(0, 24, 8, 1); s.fps = 15; s.spin = 1.5; s.sizeScale = 2.0; break;
    case kSwapIn: s = S(0, 8, 8, 2); s.orient = 1; break;
    case kSwapOut: s = S(0, 24, 8, 2); s.sizeScale = 2.0; break;
  }
  return s;
}

inline void ApplySprites(Emitter& e, int beam ) {
  const Role role = RoleOf(e.id);
  Spr s;
  if (beam < 0 || !BeamSprite(beam, role, s)) s = SharedSprite(role);
  e.atlas = s.atlas; e.f0 = s.f0; e.nf = s.nf; e.fmode = s.fmode; e.fps = s.fps; e.spinRand = s.spinRand;
  e.spin = s.spin; e.orient = s.orient;
  e.size0 *= s.sizeScale; e.size1 *= s.sizeScale;
  if (s.setStreak) e.streak = s.streak;
  if (s.setCol) { e.col0 = s.col0; e.col1 = s.col1; }
}

inline void BuildEmitters(const State& st, std::vector<Emitter>& out) {
  out.clear();
  const double t = st.t, ts = t - st.swapT;
  const bool swapping = ts >= 0.0 && ts < kSwapTime + 0.10;
  if (swapping) {
    const double gOld = 1.0 - Smooth(ts / 0.08), gNew = Smooth((ts - 0.50) / 0.10);
    if (gOld > 0.0) IdleEmitters(st.swapFrom, 0.0, gOld, 100, out);
    if (gNew > 0.0) IdleEmitters(st.swapTo, 0.0, gNew, 110, out);
    SwapEmitters(st.swapFrom, st.swapTo, st.swapT, 300, out);
  } else {
    IdleEmitters(st.beam, st.charge, 1.0, 100, out);
    ChargeEmitters(st.beam, st.charge, st.chargedT, 200, out);
  }
  if (t - st.shotT >= 0.0 && t - st.shotT < kShotLifeMax) ShotEmitters(st.beam, st.shotT, st.shotCharged, 400, out);
  if (t - st.missileT >= 0.0 && t - st.missileT < kShotLifeMax) MissileEmitters(st.missileT, 500, out);
  for (Emitter& e : out) {
    const int g = e.id / 100;
    int b = -1;
    if (g == 1) b = swapping ? (e.id < 110 ? st.swapFrom : st.swapTo) : st.beam;
    else if (g == 2 || g == 4) b = st.beam;
    ApplySprites(e, b);
  }
}

struct Particle {
  int emitter; long long k;
  float pos[3];
  float size;
  float rgba[4];
  float streak[3];
  int atlas;
  int frame;
  float angle;
  int orient;
};

inline bool ParticleAt(const Emitter& e, long long k, double tK, double age, Particle& p) {
  double h[5];
  for (int j = 0; j < 5; ++j) h[j] = Hash01(e.id, k, j);
  const double life = e.life * (1.0 + e.lifeJit * (2.0 * h[0] - 1.0));
  if (age < 0.0 || age >= life) return false;
  const double u = age / life;
  const double ang = 2.0 * kPi * h[1] + e.omega * age;
  const double jr = 1.0 + e.jitV * (2.0 * h[2] - 1.0), jy = 1.0 + e.jitV * (2.0 * h[3] - 1.0);
  C4 col0 = e.col0, col1 = e.col1;
  double x, y, z, vx, vy, vz;
  if (e.shape == kFront || e.shape == kSleeve) {
    const double ts = tK - e.swapT0, f = SwapFront(ts);
    const bool oldSide = ts < kSwapSwitch;
    double s;
    if (e.shape == kFront) {
      s = f;
      col0 = oldSide ? Rgba(e.oldBeam, 1, e.col0[3]) : Rgba(e.newBeam, 1, e.col0[3]);
      col1 = oldSide ? Rgba(e.oldBeam, 2, 0.0f) : Rgba(e.newBeam, 0, 0.0f);
    } else {
      s = oldSide ? f * h[2] : f + (1.0 - f) * h[2];
      col0 = oldSide ? Rgba(e.oldBeam, 2, 0.7f) : Rgba(e.newBeam, 1, 0.7f);
      col1 = oldSide ? Rgba(e.oldBeam, 2, 0.0f) : Rgba(e.newBeam, 1, 0.0f);
    }
    const double dist = s * kTipToElbow + (h[3] - 0.5) * 0.02;
    const double r = OutlineRadius(dist) + (e.shape == kFront ? 0.012 : 0.006);
    x = r * std::cos(ang); y = -dist; z = r * std::sin(ang);
    vx = -r * e.omega * std::sin(ang); vy = 0.0; vz = r * e.omega * std::cos(ang);
  } else if (e.shape == kRing) {
    double r = e.r0 * (1.0 + e.conv * u);
    if (e.wobAmp != 0.0) r *= 1.0 + e.wobAmp * std::sin(e.wobLobes * ang + e.wobSpeed * age);
    r += e.vR * age * jr;
    y = e.y0 + e.vY * age * jy;
    x = r * std::cos(ang) + 0.5 * e.aUp * age * age;
    z = r * std::sin(ang);
    const double vr = e.r0 * e.conv / life + e.vR * jr;
    vx = vr * std::cos(ang) - r * e.omega * std::sin(ang) + e.aUp * age;
    vy = e.vY * jy;
    vz = vr * std::sin(ang) + r * e.omega * std::cos(ang);
  } else {
    const double phi = e.cone * std::sqrt(h[2]);
    const double dx = std::sin(phi) * std::cos(ang), dy = std::cos(phi), dz = std::sin(phi) * std::sin(ang);
    const double spd = e.speed * jy;
    x = dx * spd * age + 0.5 * e.aUp * age * age; y = e.y0 + dy * spd * age; z = dz * spd * age;
    vx = dx * spd + e.aUp * age; vy = dy * spd; vz = dz * spd;
  }
  const double size = e.size0 + (e.size1 - e.size0) * u;
  double c[4];
  for (int i = 0; i < 4; ++i) c[i] = col0[i] + (col1[i] - col0[i]) * u;
  double a = c[3] * e.gain;
  if (e.flicker > 0.0) a *= 1.0 - e.flicker * 0.5 * (1.0 + std::sin(2.0 * kPi * (7.0 + 5.0 * h[4]) * age + 6.2832 * h[4]));
  if (e.pulseHz > 0.0) a *= 0.6 + 0.4 * std::sin(2.0 * kPi * e.pulseHz * (tK + age));
  const double sc = kCannonScale;
  p.emitter = e.id; p.k = k;
  p.pos[0] = float(x * sc); p.pos[1] = float(y * sc); p.pos[2] = float(z * sc);
  p.size = float(size * sc);
  p.rgba[0] = float(c[0]); p.rgba[1] = float(c[1]); p.rgba[2] = float(c[2]); p.rgba[3] = float(a > 0.0 ? a : 0.0);
  p.streak[0] = float(vx * e.streak * sc); p.streak[1] = float(vy * e.streak * sc); p.streak[2] = float(vz * e.streak * sc);
  const double h6 = Hash01(e.id, k, 5), h7 = Hash01(e.id, k, 6), h8 = Hash01(e.id, k, 7);
  int fr;
  if (e.fmode == 0) fr = e.f0 + std::min(e.nf - 1, static_cast<int>(u * e.nf));
  else if (e.fmode == 1) fr = e.f0 + static_cast<int>(static_cast<long long>(std::floor(age * e.fps + h6 * e.nf)) % e.nf);
  else fr = e.f0 + std::min(e.nf - 1, static_cast<int>(h6 * e.nf));
  p.atlas = e.atlas; p.frame = fr; p.orient = e.orient;
  p.angle = float((e.spinRand ? 2.0 * kPi * h7 : 0.0) + e.spin * age * (h8 < 0.5 ? -1.0 : 1.0));
  return true;
}

inline void Particles(const State& st, std::vector<Emitter>& emitters, std::vector<Particle>& out) {
  out.clear();
  const double t = st.t;
  BuildEmitters(st, emitters);
  for (const Emitter& e : emitters) {
    Particle p;
    if (e.burst > 0) {
      for (int k = 0; k < e.burst; ++k)
        if (ParticleAt(e, k, e.t0, t - e.t0, p)) out.push_back(p);
    } else {
      if (e.rate <= 0.0) continue;
      const double lmax = e.life * (1.0 + e.lifeJit);
      const long long k1 = (long long)std::floor(t * e.rate), k0 = (long long)std::floor((t - lmax) * e.rate);
      for (long long k = k0; k <= k1; ++k) {
        const double tK = double(k) / e.rate;
        if ((e.shape == kFront || e.shape == kSleeve) && !(tK - e.swapT0 >= 0.0 && tK - e.swapT0 < kSwapTime)) continue;
        if (ParticleAt(e, k, tK, t - tK, p)) out.push_back(p);
      }
    }
  }
}

}
