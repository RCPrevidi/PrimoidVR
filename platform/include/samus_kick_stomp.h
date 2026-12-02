#pragma once
#include <algorithm>
#include <cmath>

namespace SamusKickStomp {

struct V3 { float x, y, z; };
struct Pose { V3 ankle; float pitch; V3 pole; float fwd, drop, leanDeg, yawDeg, rollDeg; };

constexpr float kKick[8][15] = {
    {0.00f, 0, 0.00f, 0.000f, 0.000f, 0.00f, 0.20f, 1.00f, 0.40f, 0.00f, 0.000f, 0.0f, 0.0f, 0.0f, 0.0f},
    {0.12f, 2, -0.02f, 0.246f, 0.640f, 0.90f, 0.15f, 0.70f, 0.70f, 0.03f, 0.020f, 8.0f, 6.0f, -3.0f, 0.0f},
    {0.16f, 0, -0.02f, 0.250f, 0.630f, 1.10f, 0.15f, 0.70f, 0.70f, 0.02f, 0.030f, 12.0f, 4.0f, -4.0f, 0.0f},
    {0.24f, 1, 0.00f, 1.120f, 1.100f, 1.35f, 0.10f, 0.25f, 1.00f, 0.13f, 0.050f, 22.0f, 18.0f, -6.0f, 0.0f},
    {0.28f, 2, 0.00f, 1.150f, 1.090f, 1.35f, 0.10f, 0.25f, 1.00f, 0.15f, 0.055f, 24.0f, 20.0f, -6.0f, 0.0f},
    {0.34f, 3, 0.00f, 1.070f, 1.070f, 1.30f, 0.10f, 0.25f, 1.00f, 0.12f, 0.050f, 20.0f, 16.0f, -5.0f, 0.0f},
    {0.44f, 3, -0.02f, 0.260f, 0.640f, 0.80f, 0.15f, 0.70f, 0.70f, 0.04f, 0.030f, 8.0f, 5.0f, -3.0f, 0.0f},
    {0.62f, 3, 0.00f, 0.000f, 0.000f, 0.00f, 0.20f, 1.00f, 0.40f, 0.00f, 0.000f, 0.0f, 0.0f, 0.0f, 0.0f},
};
constexpr float kKickHitT = 0.24f;
constexpr float kKickTime = 0.62f;

constexpr float kStomp[8][15] = {
    {0.00f, 0, 0.00f, 0.000f, 0.000f, 0.00f, 0.20f, 1.00f, 0.40f, 0.00f, 0.000f, 0.0f, 0.0f, 0.0f, 0.0f},
    {0.14f, 2, 0.03f, 0.526f, 0.585f, 0.45f, 0.20f, 1.00f, 0.60f, 0.02f, -0.020f, 8.0f, 6.0f, -5.0f, 0.0f},
    {0.20f, 3, 0.03f, 0.510f, 0.620f, 0.50f, 0.20f, 1.00f, 0.60f, 0.02f, -0.025f, 10.0f, 6.0f, -5.0f, 0.0f},
    {0.26f, 1, 0.05f, 0.440f, 0.035f, 0.30f, 0.20f, 1.00f, 0.40f, -0.07f, 0.100f, -12.0f, 10.0f, 3.0f, 0.0f},
    {0.29f, 2, 0.05f, 0.440f, 0.000f, 0.00f, 0.20f, 1.00f, 0.40f, -0.10f, 0.170f, -18.0f, 10.0f, 4.0f, 0.0f},
    {0.40f, 2, 0.05f, 0.440f, 0.000f, 0.00f, 0.20f, 1.00f, 0.40f, -0.05f, 0.120f, -9.0f, 6.0f, 2.0f, 0.0f},
    {0.52f, 3, 0.05f, 0.440f, 0.000f, 0.00f, 0.20f, 1.00f, 0.40f, 0.00f, 0.090f, -4.0f, 3.0f, 1.0f, 0.0f},
    {0.74f, 3, 0.00f, 0.000f, 0.000f, 0.00f, 0.20f, 1.00f, 0.40f, 0.00f, 0.000f, 0.0f, 0.0f, 0.0f, 0.08f},
};
constexpr float kStompImpactT = 0.26f;
constexpr float kStompAirHoldT = 0.20f;
constexpr float kStompTime = 0.74f;

inline float Ease(int kind, float u) {
  u = std::max(0.0f, std::min(1.0f, u));
  if (kind == 1) return u * u * u;
  if (kind == 2) return 1.0f - (1.0f - u) * (1.0f - u);
  if (kind == 3) return u * u * (3.0f - 2.0f * u);
  return u;
}

inline Pose Sample(const float (*k)[15], int n, float t) {
  t = std::max(k[0][0], std::min(k[n - 1][0], t));
  int i = 0;
  while (i < n - 2 && t > k[i + 1][0]) ++i;
  const float* a = k[i];
  const float* b = k[i + 1];
  const float u = (t - a[0]) / (b[0] - a[0]);
  const float w = Ease(static_cast<int>(b[1]), u);
  float v[12];
  for (int c = 0; c < 12; ++c) v[c] = a[c + 2] + (b[c + 2] - a[c + 2]) * w;
  v[2] += b[14] * std::sin(3.14159265f * u);
  return {{v[0], v[1], v[2]}, v[3], {v[4], v[5], v[6]}, v[7], v[8], v[9], v[10], v[11]};
}

inline Pose KickAt(float t) { return Sample(kKick, 8, t); }
inline Pose StompAt(float t) { return Sample(kStomp, 8, t); }

}
