#pragma once

#include <cstdint>

class CActorLights;
class CCubeModel;
class CModelData;
class CStateManager;
class CTransform4f;

namespace PortCannonAnim {

void Shot(bool charged);
void Missile();
void Tick(int beam, float charge, bool missiles, bool autofire);
bool HideTipFx();

bool ThermalBodyCold();
uint64_t CannonMaterialMask(const CCubeModel& cube);
struct ThermalLook {
  float heat;
  float suitMul;
  float suitAdd;
  float grad;
  float glow;
  float gradStart;
  bool ice;
  float iceSuit;
  float iceCannon;
  float iceReverse;
};
ThermalLook ThermalBodyLook();

struct CombatRing {
  bool on;
  float alpha;
  float size;
  bool visorRings;
};
CombatRing CombatRingTune();
struct Flashlight {
  bool on;
  float halfAngleDeg;
  float rangeM;
  float bright;
  float rgb[3];
};
Flashlight FlashlightTune();
void SetFlatTest(bool on);
bool FlatTest();

void DrawFans(const CTransform4f& cannonToWorld, const CActorLights* lights, const CStateManager& mgr,
              int servedModel);

bool TuneKey(const char* key, float number);
void SetTipFxOrigin(float up, float along, float side);
void TuneDone();

void BeginBodyDraw(const CModelData& body, const CStateManager& mgr);
void EndBodyDraw();

}
