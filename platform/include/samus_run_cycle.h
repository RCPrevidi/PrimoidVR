#pragma once
#include <algorithm>
#include <cmath>

namespace SamusRun {

struct V3 { float x, y, z; };

inline float Clamp(float x, float a, float b) { return std::max(a, std::min(b, x)); }
inline float Smooth(float x) { x = Clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }

inline float Hermite(const float (*k)[2], int n, float s) {
  int i = 0;
  while (i < n - 2 && s > k[i + 1][0]) ++i;
  auto tan = [&](int j) {
    if (j == 0) return (k[1][1] - k[0][1]) / (k[1][0] - k[0][0]);
    if (j == n - 1) return (k[n - 1][1] - k[n - 2][1]) / (k[n - 1][0] - k[n - 2][0]);
    return (k[j + 1][1] - k[j - 1][1]) / (k[j + 1][0] - k[j - 1][0]);
  };
  const float h = k[i + 1][0] - k[i][0], t = (s - k[i][0]) / h;
  const float m0 = tan(i) * h, m1 = tan(i + 1) * h, t2 = t * t, t3 = t2 * t;
  return (2 * t3 - 3 * t2 + 1) * k[i][1] + (t3 - 2 * t2 + t) * m0 + (-2 * t3 + 3 * t2) * k[i + 1][1] + (t3 - t2) * m1;
}

constexpr float kSwingAlong[8][2] = {{0.00f, -1.00f}, {0.15f, -0.92f}, {0.30f, -0.55f}, {0.45f, -0.18f},
                                     {0.60f, 0.45f},  {0.75f, 1.05f},  {0.88f, 1.15f},  {1.00f, 1.00f}};
constexpr float kSwingUp[8][2] = {{0.00f, 0.00f}, {0.15f, 0.40f}, {0.30f, 0.80f}, {0.45f, 1.00f},
                                  {0.60f, 0.85f}, {0.75f, 0.55f}, {0.88f, 0.20f}, {1.00f, 0.00f}};

struct Params {
  float cyclesPerS, duty, sweep, front, back, H, k, landPitch, toeOffPitch, widthScale;
};

inline Params FromSpeed(float v) {
  Params p{};
  p.cyclesPerS = Clamp(1.2f + 0.0125f * v * v, 1.2f, 2.4f);
  float duty = Clamp(0.45f - 0.025f * v, 0.22f, 0.42f);
  p.sweep = std::min(v * duty / p.cyclesPerS, 0.86f);
  p.duty = v > 0.0f ? p.sweep * p.cyclesPerS / v : duty;
  p.front = p.sweep * (0.42f - 0.008f * v);
  p.back = p.sweep - p.front;
  p.H = Clamp(0.06f + 0.065f * v, 0.15f, 0.62f);
  p.k = p.H / 0.62f;
  p.landPitch = Clamp(0.25f - 0.045f * v, -0.2f, 0.25f);
  p.toeOffPitch = -std::min(0.45f + 0.03f * v, 0.75f);
  p.widthScale = 0.75f + (0.35f - 0.75f) * Clamp(v / 4.0f, 0.0f, 1.0f);
  return p;
}

inline void PivotOffset(float pitch, V3 ankle, V3 ball, float& dy, float& dz) {
  const float py = pitch < 0 ? ball.y : ankle.y - 0.06f, pz = ball.z;
  const float y = ankle.y - py, z = ankle.z - pz, c = std::cos(pitch), s = std::sin(pitch);
  dy = (c * y - s * z) - y;
  dz = (s * y + c * z) - z;
}

struct Foot {
  V3 target;
  float pitch;
  bool stance;
  float u;
  bool toesFlat;
};

inline Foot FootAt(const Params& p, float phase, V3 ankle, V3 ball) {
  Foot f{};
  float along, up;
  if (phase < p.duty) {
    const float u = phase / p.duty;
    f.pitch = p.landPitch * (1 - Smooth(u / 0.2f)) + p.toeOffPitch * Smooth((u - 0.55f) / 0.45f);
    float dy, dz;
    PivotOffset(f.pitch, ankle, ball, dy, dz);
    along = p.front - p.sweep * u + dy;
    up = dz;
    f.stance = true; f.u = u; f.toesFlat = f.pitch < 0;
  } else {
    const float s = (phase - p.duty) / (1 - p.duty);
    const float n = Hermite(kSwingAlong, 8, s);
    along = n * (n < 0 ? p.back : p.front);
    up = std::max(Hermite(kSwingUp, 8, s) * p.H, 0.0f);
    const float pk[6][2] = {{0.0f, p.toeOffPitch}, {0.2f, p.toeOffPitch - 0.6f * p.k}, {0.4f, -0.5f * p.k - 0.1f},
                            {0.6f, 0.0f}, {0.8f, 0.15f}, {1.0f, p.landPitch}};
    f.pitch = Hermite(pk, 6, s);
    float dy0, dz0, dy1, dz1;
    PivotOffset(p.toeOffPitch, ankle, ball, dy0, dz0);
    PivotOffset(p.landPitch, ankle, ball, dy1, dz1);
    const float w0 = 1 - Smooth(s / 0.3f), w1 = Smooth((s - 0.85f) / 0.15f);
    along += dy0 * w0 + dy1 * w1;
    up += dz0 * w0 + dz1 * w1;
    f.stance = false; f.u = s; f.toesFlat = false;
  }
  f.target = {ankle.x * p.widthScale, ankle.y + along, ankle.z + up};
  return f;
}

struct Pelvis { float drop, yawDeg, rollDeg; };

inline Pelvis PelvisAt(float v, float pL, const Foot& left, const Foot& right) {
  const float bobL = left.stance ? std::sin(3.14159265f * left.u) : 0.0f;
  const float bobR = right.stance ? std::sin(3.14159265f * right.u) : 0.0f;
  const float yawAmp = std::min(3.0f + 0.7f * v, 9.0f), rollAmp = 4.0f * std::min(v / 5.0f, 1.0f);
  return {0.03f + 0.003f * v + 0.025f * std::max(bobL, bobR),
          -yawAmp * std::cos(2.0f * 3.14159265f * pL),
          rollAmp * (bobL - bobR)};
}

}
