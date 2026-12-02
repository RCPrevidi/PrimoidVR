#pragma once

#include <cmath>
#include <cstdint>
#include "port_model_variant.h"

namespace PortDreadSamus {

inline constexpr const char* kModName = "dread-samus";
inline constexpr const char* kStampName = ".dread-samus-version";
inline constexpr int kVersion = 16;
inline constexpr const char* kSuitColoursName = "dread-suits.txt";

inline constexpr const char* kCannonFitName = "dread-cannon-fit.txt";
struct CannonFit {
  float tip[3] = {};
  float axis[3] = {};
  float scale = 0.f;
  float elbow[3] = {};
};
bool FirstPersonCannonFit(int suit, CannonFit& out);
inline void CannonFitBasis(const CannonFit& f, float up[3], float side[3]) {
  const float* a = f.axis;
  up[0] = -a[2] * a[0];
  up[1] = -a[2] * a[1];
  up[2] = 1.f - a[2] * a[2];
  float len = up[0] * up[0] + up[1] * up[1] + up[2] * up[2];
  len = len > 1e-12f ? 1.f / std::sqrt(len) : 0.f;
  up[0] *= len;
  up[1] *= len;
  up[2] *= len;
  side[0] = a[1] * up[2] - a[2] * up[1];
  side[1] = a[2] * up[0] - a[0] * up[2];
  side[2] = a[0] * up[1] - a[1] * up[0];
}
inline void CannonFitLocal(const CannonFit& f, const float p[3], float out[3]) {
  float up[3], side[3];
  CannonFitBasis(f, up, side);
  const float d[3] = {p[0] - f.tip[0], p[1] - f.tip[1], p[2] - f.tip[2]};
  out[0] = f.scale * (d[0] * up[0] + d[1] * up[1] + d[2] * up[2]);
  out[1] = f.scale * (d[0] * f.axis[0] + d[1] * f.axis[1] + d[2] * f.axis[2]);
  out[2] = -f.scale * (d[0] * side[0] + d[1] * side[1] + d[2] * side[2]);
}

inline constexpr uint32_t kSuitArms[4] = {0x07111AA7, 0x81856809, 0x4AD9BBAC, 0x57DC8B14};
inline uint32_t FirstPersonCannon(int suit) {
  return suit >= 0 && suit < 4 ? PortModelVariant::Id(kSuitArms[suit], suit) : 0;
}
bool ReplacesFirstPersonCannon(int suit);
void SetFirstPersonCannonShown(bool shown);
bool FirstPersonCannonShown();

enum class SuitOverride {
  Auto,
  AsImported,
  Power,
  Varia,
  Gravity,
  Metroid,
  PrimeRemastered,
  Fusion,
};
inline constexpr int kSuitOverrideCount = 8;
const char* SuitOverrideName(SuitOverride o);
bool ParseSuitOverride(const char* text, SuitOverride& out);
void SetSuitOverride(SuitOverride o);
SuitOverride GetSuitOverride();
inline bool SuitOverridePlaceholder(SuitOverride o) {
  return o == SuitOverride::PrimeRemastered || o == SuitOverride::Fusion;
}
inline int SuitModelFor(SuitOverride o, int suit) {
  if (suit < 0 || suit >= 4) return suit;
  switch (o) {
  case SuitOverride::AsImported:
    return suit;
  case SuitOverride::Power:
    return 0;
  case SuitOverride::Gravity:
    return 1;
  case SuitOverride::Varia:
    return 2;
  case SuitOverride::Metroid:
    return 3;
  default:
    return suit == 0 ? 2 : suit == 2 ? 0 : suit;
  }
}
int ServedSuitModel(int suit);

struct BallTarget {
  int suit;
  const char* source;
  bool spider;
  uint32_t ancs, cmdl, low;
};
inline constexpr BallTarget kBallTargets[] = {
    {0, "morphballpower", false, 0x9FE58F7A, 0x4E57CE08, 0x180418E0},
    {1, "morphballgravity", false, 0x9FE58F7A, 0x4E57CE08, 0x180418E0},
    {2, "morphballvaria", false, 0x9FE58F7A, 0x4E57CE08, 0x180418E0},
    {3, "morphballhyper", false, 0x9FE58F7A, 0x4E57CE08, 0x180418E0},
    {0, "morphballpower", true, 0xF37654A2, 0x223353FE, 0x0B57F9E8},
    {1, "morphballgravity", true, 0xF37654A2, 0x223353FE, 0x0B57F9E8},
    {2, "morphballvaria", true, 0xF37654A2, 0x223353FE, 0x0B57F9E8},
    {3, "morphballhyper", true, 0xD7F7C8EC, 0x1922EF7C, 0x0B57F9E8},
};

inline uint32_t BallModel(int suit, bool spider) {
  for (const auto& t : kBallTargets) {
    if (t.suit == suit && t.spider == spider) return PortModelVariant::Id(t.cmdl, suit);
  }
  return 0;
}
struct BallOwnership {
  bool main = false;
  bool low = false;
};
template <class Owns> BallOwnership ResolveBallOwnership(int suit, bool spider, const Owns& owns) {
  for (const auto& t : kBallTargets) {
    if (t.suit == suit && t.spider == spider) {
      return {owns(0x414E4353u, PortModelVariant::Id(t.ancs, suit)) &&
                  owns(0x434D444Cu, PortModelVariant::Id(t.cmdl, suit)),
              owns(0x434D444Cu, PortModelVariant::Id(t.low, suit))};
    }
  }
  return {};
}
bool ReplacesBall(int suit, bool spider);
bool ReplacesLowBall(int suit, bool spider);

inline uint32_t InGameBody(int suit) {
  switch (suit) {
  case 0:
    return 0x4A1A8FD3;
  case 1:
    return 0x57489AD3;
  case 2:
    return 0xE449874A;
  case 3:
    return 0x891E00FD;
  default:
    return 0;
  }
}

inline uint32_t CutsceneBody(int charIdx) {
  switch (charIdx) {
  case 0:
    return 0xF39476F2;
  case 1:
    return 0x57F5C930;
  case 2:
    return 0x776C1A96;
  case 3:
    return 0x2782648E;
  default:
    return 0;
  }
}

inline uint32_t DollBody(int suit) {
  switch (suit) {
  case 0:
    return 0xCC25E002;
  case 1:
    return 0x11A5BC8A;
  case 2:
    return 0xA602C954;
  case 3:
    return 0x5644E7A1;
  default:
    return 0;
  }
}

bool Replaces(uint32_t bodyCmdl);
bool ReplacesWithDread(uint32_t bodyCmdl);
bool HasOwnCannon(uint32_t bodyCmdl);

inline uint32_t CutsceneSkin(uint32_t bodyCmdl) {
  switch (bodyCmdl) {
  case 0xF39476F2:
    return 0x98BBD924;
  case 0x776C1A96:
    return 0x1C43B540;
  case 0x57F5C930:
    return 0x3CDA66E6;
  case 0x2782648E:
  case 0xB333E1D7:
    return 0x4CADCB58;
  default:
    return 0;
  }
}

inline uint32_t DreadCinf(uint32_t bodyCmdl) {
  switch (bodyCmdl) {
  case 0x4A1A8FD3:
    return 0xD7EAD001;
  case 0x57489AD3:
    return 0xD7EAD002;
  case 0xE449874A:
    return 0xD7EAD003;
  case 0xF39476F2:
    return 0xD7EAD004;
  case 0x57F5C930:
    return 0xD7EAD005;
  case 0x776C1A96:
    return 0xD7EAD006;
  case 0x2782648E:
  case 0xB333E1D7:
    return 0xD7EAD007;
  case 0x891E00FD:
    return 0xD7EAD008;
  case 0xCC25E002:
    return 0xD7EAD009;
  case 0x11A5BC8A:
    return 0xD7EAD00A;
  case 0xA602C954:
    return 0xD7EAD00B;
  case 0x5644E7A1:
    return 0xD7EAD00C;
  default:
    return 0;
  }
}

inline bool IsBody(uint32_t id) { return DreadCinf(id) != 0; }

uint32_t Skeleton(uint32_t bodyCmdl);

}
