#pragma once

#include <cstddef>
#include <string>

class CStateManager;
class CSamusFaceReflection;
class CTexture;

namespace PortVrHelmet {

bool TuneKey(const char* key, float number);
void TuneDone();

void Draw(const CStateManager& mgr, const CSamusFaceReflection* face, float threat);
void NotDrawn();

bool Shown();
bool HudShown();
float ZoneHudAlpha();
void CombatHudColour(float rgb[3], bool metroidForm = false);
bool DrewFace();

void ShowMessage(const char* text, float seconds, bool append);
void ClearMessage();

std::string AtlasText(const wchar_t* text, size_t length);
bool FaceTest();
bool FaceNearest();

void SetGlassEffects(const CTexture* steamTexture, float steamAlpha, float staticAlpha);
bool DrewGlassSteam();
bool DrewGlassStatic();
bool GlassFx();
void PlayerHit(int weaponType, float damage);
bool VisorCutOn();
void VisorCutPass(int pass);
template <class F>
void DrawVisorCut(F&& draw) {
  if (!VisorCutOn()) {
    draw();
    return;
  }
  VisorCutPass(0);
  draw();
  VisorCutPass(1);
  draw();
  VisorCutPass(2);
}

}
