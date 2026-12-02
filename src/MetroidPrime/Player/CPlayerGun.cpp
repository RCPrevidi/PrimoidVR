#include "MetroidPrime/Player/CPlayerGun.hpp"
#include "port_beam_colours.h"
#include "port_debug.h"
#include "port_power_charge_release.h"
#include "port_room_env.h"
#include "port_shot_aim.h"
#include "port_synthetic_effect.h"
#ifdef TARGET_PC
#include "vr/vr_view.h"
#include "vr/vr_model_mirror.h"
#include "vr/vr_pad.h"
#include "vr/vr_settings.h"
#include "vr/openxr_controller_snapshot.h"
#include "port_dread_samus.h"
#include "port_env.h"
#include "port_vr_helmet.h"
#include "port_cannon_anim.h"
#include "port_log.h"
#include "port_paths.h"
#include "Collision/CCollidableSphere.hpp"
#include "Collision/CMaterialFilter.hpp"
#include "Collision/CMaterialList.hpp"
#include "Collision/CRayCastResult.hpp"
#include "MetroidPrime/CGameCollision.hpp"

#ifdef TARGET_PC
static void PortVrResetStatics();
static void PortVrPreloadFx();
namespace {
void PortVrReloadHandTune();
}
bool PortSpawnPodKaboom(CStateManager& mgr, const CVector3f& pos, TUniqueId owner, float damageScale,
                        bool bombLook);
bool PortSpawnShroomBurst(CStateManager& mgr, const CVector3f& pos, TUniqueId owner, float damageScale,
                          float size, bool bombLook);
float PortShroomBurstDamage();
void PortApplyKnownBlastDamage(CStateManager& mgr, bool pod, const CVector3f& pos, TUniqueId owner,
                               float damageScale, float size);
void PortTickBlasts(CStateManager& mgr);
extern bool gPortVrCannonMirror;
extern float gPortVrCannonMeshRoll;
extern float gPortVrRecoilScale;
static float gPortVrMuzzleFxAhead = 0.f;
static float gPortChargeSpeed = 2.f;
static void PortVrTuneDreadCannon(bool on) {
  static int sLast = -1;
  if (sLast == int(on)) {
    return;
  }
  sLast = int(on);
  PortDreadSamus::SetFirstPersonCannonShown(on);
  PortLog::Write("[vr] tune: Dread cannon %s\n", on ? "on" : "off");
}
extern float gPortVrRainSplashAlpha;
extern float gPortVrRainSplashWidth;
void PortRenderVrShield(const CStateManager& mgr);
static void PortVrShieldTick(CStateManager& mgr, CGrappleArm& arm, bool wanted, float upm, float dt);
static bool PortVrShieldByPose();
static float PortVrCannonCut();
static bool PortVrCannonDepth();
static bool PortVrCannonHide();
static CTransform4f PortVrCannonAlign(int suit);
static CVector3f PortVrFxOffset();
static void PortCannonFxShot(bool charged);
static void PortCannonFxMissile();
#endif
#include "MetroidPrime/BodyState/CBodyController.hpp"
#include "MetroidPrime/CDamageInfo.hpp"
#include "MetroidPrime/Cameras/CCameraManager.hpp"
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <typeinfo>
#include <fstream>
#include <sstream>
#include <string>
#endif
#include "port_third_person.h"
#include "port_third_person_body.h"
#include "samus_kick_stomp.h"
#include "samus_cannon_fx.h"
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_surface.h>
#include <chrono>
#include <cstring>
#include "port_freecam.h"
#include "port_samus_hand.h"
#ifdef MP_ENABLE_SMOKE_DRIVER
#include "port_smoke.h"
#endif

#include "Kyoto/Math/CTransform4f.hpp"
#include "MetroidPrime/CExplosion.hpp"
#include "Kyoto/CResFactory.hpp"
#include "Kyoto/Math/CVector3f.hpp"
#include "MetroidPrime/CAnimData.hpp"
#include "MetroidPrime/CAnimRes.hpp"
#include "MetroidPrime/CControlMapper.hpp"
#include "MetroidPrime/CFluidPlaneCPU.hpp"
#include "MetroidPrime/CGameLight.hpp"
#include "MetroidPrime/CRainSplashGenerator.hpp"
#include "MetroidPrime/CRumbleManager.hpp"
#include "MetroidPrime/CStateManager.hpp"
#include "MetroidPrime/CWorld.hpp"
#include "MetroidPrime/CWorldShadow.hpp"
#include "MetroidPrime/Cameras/CCameraManager.hpp"
#include "MetroidPrime/Cameras/CGameCamera.hpp"
#include "MetroidPrime/Enemies/CBouncyGrenade.hpp"
#include "MetroidPrime/Enemies/CMetroid.hpp"
#include "MetroidPrime/Enemies/CMetroidBeta.hpp"
#include "MetroidPrime/Enemies/CPatterned.hpp"
#include "MetroidPrime/Enemies/CFlyingPirate.hpp"
#include "MetroidPrime/Enemies/CFlyingPirateRagDoll.hpp"
#include "MetroidPrime/Enemies/CSpacePirate.hpp"
#include "MetroidPrime/HUD/CSamusHud.hpp"
#include "MetroidPrime/Player/CGrappleArm.hpp"
#include "MetroidPrime/Cameras/CFirstPersonCamera.hpp"
#include "MetroidPrime/Player/CMorphBall.hpp"
#include "MetroidPrime/Player/CPlayer.hpp"
#include "MetroidPrime/SFX/PhazonGun.h"
#include "MetroidPrime/SFX/Weapons.h"
#include "MetroidPrime/ScriptObjects/CScriptDoor.hpp"
#include "MetroidPrime/ScriptObjects/CScriptPlatform.hpp"
#include "MetroidPrime/ScriptObjects/CScriptWater.hpp"
#include "MetroidPrime/TCastTo.hpp"
#include "MetroidPrime/TGameTypes.hpp"
#include "MetroidPrime/Tweaks/CTweakGunRes.hpp"
#include "MetroidPrime/Tweaks/CTweakPlayer.hpp"
#include "MetroidPrime/Tweaks/CTweakPlayerGun.hpp"
#include "MetroidPrime/Weapons/CAuxWeapon.hpp"
#include "MetroidPrime/Weapons/CBomb.hpp"
#include "MetroidPrime/Weapons/CEnergyProjectile.hpp"
#include "MetroidPrime/Weapons/CIceBeam.hpp"
#include "MetroidPrime/Weapons/CPhazonBeam.hpp"
#include "MetroidPrime/Weapons/CPlasmaBeam.hpp"
#include "MetroidPrime/Weapons/CPowerBeam.hpp"
#include "MetroidPrime/Weapons/CPowerBomb.hpp"
#include "MetroidPrime/Weapons/CWaveBeam.hpp"
#include "MetroidPrime/Weapons/GunController/CGunMotion.hpp"
#include "MetroidPrime/Weapons/WeaponTypes.hpp"
#include "MetroidPrime/Weapons/CWaveBuster.hpp"

#include "Kyoto/Animation/CPrimitive.hpp"
#include "Kyoto/Audio/CAudioSys.hpp"
#include "Kyoto/Audio/CSfxManager.hpp"
#include "Kyoto/Basics/CCast.hpp"
#include "Kyoto/Graphics/CCubeModel.hpp"
#include "Kyoto/Graphics/CGX.hpp"
#include "Kyoto/Graphics/CModelFlags.hpp"
#include "Kyoto/Math/CAbsAngle.hpp"
#include "Kyoto/Math/CMath.hpp"
#include "Kyoto/Math/CRelAngle.hpp"
#include "Kyoto/Particles/CElementGen.hpp"
#include "Kyoto/Particles/CGenDescription.hpp"
#include "Kyoto/SObjectTag.hpp"
#include "Kyoto/Text/CStringTable.hpp"

#include "Collision/CMaterialFilter.hpp"
#include "Collision/CMaterialList.hpp"

#include "MetaRender/CCubeRenderer.hpp"

#include "Weapons/IWeaponRenderer.hpp"

#include "rstl/set.hpp"

#include "dolphin/gx/GXFrameBuffer.h"
#include "dolphin/gx/GXManage.h"
#ifdef TARGET_PC
#include "dolphin/gx/GXExtra.h"
#endif

#include "math.h"

static const char* const kGunLocator = "GBSE_SDK";
const float CPlayerGun::kGunScale = 2.f;

static float kVerticalAngleTable[3] = {-30.f, 0.f, 30.f};
static float kHorizontalAngleTable[3] = {30.f, 30.f, 30.f};
static float kVerticalVarianceTable[3] = {30.f, 30.f, 30.f};

static const float chargeShakeTbl[3] = {
    -0.001f,
    0.f,
    0.001f,
};

const uint CPlayerGun::mHandAnimId[4] = {
    0,
    1,
    2,
    1,
};

static const CPlayerState::EItemType mBeamArr[4] = {
    CPlayerState::kIT_PowerBeam,
    CPlayerState::kIT_IceBeam,
    CPlayerState::kIT_WaveBeam,
    CPlayerState::kIT_PlasmaBeam,
};

static const CPlayerState::EItemType mBeamComboArr[4] = {
    CPlayerState::kIT_SuperMissile,
    CPlayerState::kIT_IceSpreader,
    CPlayerState::kIT_Wavebuster,
    CPlayerState::kIT_Flamethrower,
};

static const ControlMapper::ECommands mBeamCtrlCmd[4] = {
    ControlMapper::kC_PowerBeam,
    ControlMapper::kC_IceBeam,
    ControlMapper::kC_WaveBeam,
    ControlMapper::kC_PlasmaBeam,
};

static const ushort mToMissileSound[4] = {
    SFXsam_b_misswitch_00,
    SFXsam_b_misswitch_10,
    SFXsam_b_misswitch_20,
    SFXsam_b_misswitch_30,
};

static const ushort mFromMissileSound[4] = {
    SFXsam_b_misswitch_01,
    SFXsam_b_misswitch_11,
    SFXsam_b_misswitch_21,
    SFXsam_b_misswitch_31,
};

float CPlayerGun::kTractorBeamFactor = 0.25f / CPlayerState::GetMissileComboChargeFactor();
CVector3f CPlayerGun::kScaleVector(2.f, 2.f, 2.f);
float CPlayerGun::CMotionState::gGunExtendDistance = 0.125f;

static CColor kArmColor = CColor(0.75f, 0.5f, 0.f, 1.f);
static CMaterialFilter sAimFilter = CMaterialFilter::MakeIncludeExclude(
    CMaterialList(kMT_Solid), CMaterialList(kMT_ProjectilePassthrough));
static const float kChargeSpeed = 1.f / CPlayerState::GetMissileComboChargeFactor();
static const float kChargeStart = 0.025f / CPlayerState::GetMissileComboChargeFactor();
static const float kChargeFxStart = 1.f / CPlayerState::GetMissileComboChargeFactor();
#ifdef TARGET_PC
struct SPortRapidCharge {
  int shots;
  int shotFrames[3];
  int triggered;
  int warmUp;
  int full;
};
static const SPortRapidCharge skPortRapidCharge[4] = {
    {2, {10, 10, 0}, 22, 22, 82},
    {0, {0, 0, 0}, 15, 60, 108},
    {1, {30, 0, 0}, 32, 32, 82},
    {1, {22, 0, 0}, 38, 38, 82},
};
static const SPortRapidCharge* PortRapidChargeFor(CPlayerState::EBeamId beam) {
  return beam >= CPlayerState::kBI_Power && beam <= CPlayerState::kBI_Plasma
             ? &skPortRapidCharge[int(beam)]
             : nullptr;
}

static bool sPortRemasteredGun = false;
#endif

static const CPlayerState::EItemType skItemArr[2] = {
    CPlayerState::kIT_Invalid,
    CPlayerState::kIT_Missiles,
};

static const CPlayerState::EBeamId mCurrentBeamId[5] = {
    CPlayerState::kBI_Power,  CPlayerState::kBI_Ice,   CPlayerState::kBI_Wave,
    CPlayerState::kBI_Plasma, CPlayerState::kBI_Power,
};

static const CModelFlags kThermalFlags[4] = {
    CModelFlags::Normal(),
    CModelFlags::AlphaBlended(CColor(u8(0), u8(0), u8(0), u8(128))),
    CModelFlags::Normal(),
    CModelFlags::Normal(),
};

static const CModelFlags kHandThermalFlag = CModelFlags::Additive(CColor::White());
static const CModelFlags kHandHoloFlag = CModelFlags::ColorModulate(kArmColor);

static const ushort mItemEmptySound[2] = {
    CSfxManager::kInternalInvalidSfxId,
    SFXsam_a_mislemp_00,
};

static const ushort mIntoBeamSound[4] = {
    CSfxManager::kInternalInvalidSfxId,
    SFXsam_b_iceswitch_00,
    SFXsam_b_wavswitch_00,
    SFXsam_b_plaswitch_00,
};

static const ushort mFromBeamSound[4] = {
    CSfxManager::kInternalInvalidSfxId,
    SFXsam_b_iceswitch_01,
    SFXsam_b_wavswitch_01,
    SFXsam_b_plaswitch_01,
};

static ushort sBeamChargeUpSound[4] = {
    SFXsam_a_cbmcharge_lp_00,
    SFXsam_a_icecharge_lp_00,
    SFXsam_a_wavcharge_lp_00,
    SFXsam_a_placharge_lp_00,
};

static const float kDepthFar = 1.f;
static const float kDepthWorld = 1.f / 8.f;
static const float kDepthGun = 1.f / 32.f;

extern void DrawClipCube(const CAABox& aabb);

CPlayerGun::CPlayerGun(TUniqueId playerId)
: x0_lights(8, CVector3f::Zero(), 4, 4, CActorLights::kDefaultPositionUpdateThreshold, false, false,
            false)
, x2ec_lastFireButtonStates(0)
, x2f0_pressedFireButtonStates(0)
, x2f4_fireButtonStates(0)
, x2f8_stateFlags(0x1)
, x2fc_fidgetAnimBits(0)
, x300_remainingMissiles(0)
, x304_(0)
, x308_bombCount(3)
, x30c_rapidFireShots(0)
, x310_currentBeam(CPlayerState::kBI_Power)
, x314_nextBeam(CPlayerState::kBI_Power)
, x318_comboAmmoIdx(0)
, x31c_missileMode(EMissileMode(x318_comboAmmoIdx))
, x320_currentAuxBeam(x310_currentBeam)
, x324_idleState(kIS_Four)
, x328_animSfxPitch(0x2000)
, x32c_chargePhase(kCP_NotCharging)
, x330_chargeState(kCS_Normal)
, x334_(0)
, x338_nextState(kNS_StatusQuo)
, x33c_phazonBeamState(kPBS_Inactive)
, x340_chargeBeamFactor(0.f)
, x344_comboXferTimer(0.f)
, x348_chargeCooldownTimer(0.f)
, x34c_shakeX(0.f)
, x350_shakeZ(0.f)
, x354_bombFuseTime(gpTweakPlayerGun->GetBombFuseTime())
, x358_bombDropDelayTime(gpTweakPlayerGun->GetBombDropDelayTime())
, x35c_bombTime(0.f)
, x360_(0.f)
, x364_gunStrikeCoolTimer(0.f)
, x368_idleWanderDelayTimer(0.f)
, x36c_(1.f)
, x370_gunMotionSpeedMult(1.f)
, x374_(0.f)
, x378_shotSmokeStartTimer(0.f)
, x37c_rapidFireShotsDecayTimer(0.f)
, x380_shotSmokeTimer(0.f)
, x384_gunStrikeDelayTimer(0.f)
, x388_enterFreeLookDelayTimer(0.f)
, x38c_muzzleEffectVisTimer(0.f)
, x390_cooldown(0.f)
, x394_damageTimer(0.f)
, x398_damageAmt(0.f)
, x39c_phazonMorphT(0.f)
, x3a0_missileExitTimer(0.f)
, x3dc_damageLocation(CVector3f::Zero())
, x3e8_xf(CTransform4f::Identity())
, x418_beamLocalXf(CTransform4f::Identity())
, x448_elbowWorldXf(CTransform4f::Identity())
, x478_assistAimXf(CTransform4f::Identity())
, x4a8_gunWorldXf(CTransform4f::Identity())
, x4d8_gunLocalXf(CTransform4f::Identity())
, x508_elbowLocalXf(CTransform4f::Identity())
, x538_playerId(playerId)
, x53a_powerBomb(kInvalidUniqueId)
, x53c_lightId(kInvalidUniqueId)
, x550_camBob(CPlayerCameraBob::kCBT_One,
              CVector2f(CPlayerCameraBob::kCameraBobExtentX, CPlayerCameraBob::kCameraBobExtentY),
              CPlayerCameraBob::kCameraBobPeriod)
, x658_(1)
, x65c_(0.f)
, x660_(0.f)
, x664_(0.f)
, x668_aimVerticalSpeed(gpTweakPlayerGun->GetAimVerticalSpeed())
, x66c_aimHorizontalSpeed(gpTweakPlayerGun->GetAimHorizontalSpeed())
, x670_animSfx(static_cast< TSfxId >(0xffff), CSfxHandle())
, x678_morph(gpTweakPlayerGun->GetGunTransformTime(), gpTweakPlayerGun->GetHoloHoldTime())
, x6a0_motionState()
, x6c8_hologramClipCube(CVector3f(-0.29329199f, 0.f, -0.2481945f),
                        CVector3f(0.29329199f, 1.292392f, 0.2481945f))
, x6e0_rightHandModel(CAnimRes(gpTweakGunRes->xc_rightHand, CAnimRes::kDefaultCharIdx,
                               CVector3f(3.f, 3.f, 3.f), 0, true))
, x72c_currentBeam(nullptr)
, x730_outgoingBeam(nullptr)
, x734_loadingBeam(nullptr)
, x738_nextBeam(nullptr)
, x73c_gunMotion(rs_new CGunMotion(gpTweakGunRes->x4_gunMotion, kScaleVector))
, x740_grappleArm(rs_new CGrappleArm(kScaleVector))
, x744_auxWeapon(rs_new CAuxWeapon(playerId))
, x748_rainSplashGenerator(rs_new CRainSplashGenerator(kScaleVector, 20, 2, 0.f, 0.125f))
, x74c_powerBeam(rs_new CPowerBeam(gpTweakGunRes->x10_powerBeam, kWT_Power, playerId, kMT_Player,
                                   kScaleVector))
, x750_iceBeam(
      rs_new CIceBeam(gpTweakGunRes->x14_iceBeam, kWT_Ice, playerId, kMT_Player, kScaleVector))
, x754_waveBeam(
      rs_new CWaveBeam(gpTweakGunRes->x18_waveBeam, kWT_Wave, playerId, kMT_Player, kScaleVector))
, x758_plasmaBeam(rs_new CPlasmaBeam(gpTweakGunRes->x1c_plasmaBeam, kWT_Plasma, playerId,
                                     kMT_Player, kScaleVector))
, x75c_phazonBeam(rs_new CPhazonBeam(gpTweakGunRes->x20_phazonBeam, kWT_Phazon, playerId,
                                     kMT_Player, kScaleVector))
, x760_selectableBeams(nullptr)
, x774_holoTransitionGen(rs_new CElementGen(
      gpSimplePool->GetObj(SObjectTag('PART', gpTweakGunRes->x24_holoTransition))))
, x82c_shadow(rs_new CWorldShadow(32, 32, true))
, x830_chargeRumbleHandle(-1)
, x832_24_coolingCharge(false)
, x832_25_chargeEffectVisible(false)
, x832_26_comboFiring(false)
, x832_27_chargeAnimStarted(false)
, x832_28_readyForShot(false)
, x832_29_lockedOn(false)
, x832_30_requestReturnToDefault(false)
, x832_31_inRestPose(true)
, x833_24_notFidgeting(true)
, x833_25_(false)
, x833_26_(false)
, x833_27_(false)
, x833_28_phazonBeamActive(false)
, x833_29_pointBlankWorldSurface(false)
, x833_30_canShowAuxMuzzleEffect(true)
, x833_31_inFreeLook(false)
, x834_24_charging(false)
, x834_25_gunMotionFidgeting(false)
, x834_26_animPlaying(false)
, x834_27_underwater(false)
, x834_28_requestImmediateRecharge(false)
, x834_29_frozen(false)
, x834_30_inBigStrike(false)
, x834_31_gunMotionInFidgetBasePosition(false)
, x835_24_canFirePhazon(false)
, x835_25_inPhazonBeam(false)
, x835_26_phazonBeamMorphing(false)
, x835_27_intoPhazonBeam(false)
, x835_28_bombReady(false)
, x835_29_powerBombReady(false)
, x835_30_inPhazonPool(false)
, x835_31_actorAttached(false)
#ifdef TARGET_PC
, mPortRapidCharge(false)
, mPortRapidShots(0)
, mPortRapidTimer(0.f)
, mPortPointerAimValid(false)
, mPortPointerAimPoint(CVector3f::Zero())
, mPortBubbleXf(CTransform4f::Identity())
, mPortBubbleTimer(0.f)
#endif
{
#ifdef TARGET_PC
  PortVrResetStatics();
  PortVrReloadHandTune();
  PortVrPreloadFx();
#endif

  x6e0_rightHandModel.SetSortThermal(true);
  kVerticalAngleTable[2] = gpTweakPlayerGun->GetUpLookAngle();
  kVerticalAngleTable[0] = gpTweakPlayerGun->GetDownLookAngle();
  kHorizontalAngleTable[1] = gpTweakPlayerGun->GetHorizontalSpread();
  kHorizontalAngleTable[2] = gpTweakPlayerGun->GetHighHorizontalSpread();
  kHorizontalAngleTable[0] = gpTweakPlayerGun->GetLowHorizontalSpread();
  kVerticalVarianceTable[1] = gpTweakPlayerGun->GetVerticalSpread();
  kVerticalVarianceTable[2] = gpTweakPlayerGun->GetHighVerticalSpread();
  kVerticalVarianceTable[0] = gpTweakPlayerGun->GetLowVerticalSpread();
  CMotionState::SetExtendDistance(gpTweakPlayerGun->GetGunExtendDistance());

  InitBeamData();
  InitBombData();
  InitMuzzleData();
  InitCTData();
  LoadHandAnimTokens();
  x550_camBob.SetPlayerVelocity(CVector3f::Zero());
  x550_camBob.SetBobMagnitude(0.f);
  x550_camBob.SetBobTimeScale(0.f);
}

CPlayerGun::~CPlayerGun() {}

void CPlayerGun::AddToRenderer(const CFrustumPlanes& frustum, const CStateManager&) const {
  rstl::optional_object< CModelData >& model = x72c_currentBeam->SolidModelData();
  if (model) {
    model->RenderParticles(frustum);
  }
}

void CPlayerGun::PreRender(CStateManager& mgr, const CFrustumPlanes& frustum,
                           const CVector3f& camPos) {
  const CPlayerState& playerState = *mgr.GetPlayerState();
#ifdef TARGET_PC
  const bool scanShoot = PortDebug::ScanShoot();
#else
  const bool scanShoot = false;
#endif
  if (playerState.GetCurrentVisor() == CPlayerState::kPV_Scan && !scanShoot) {
    return;
  }

  CPlayerState::EPlayerVisor activeVisor = playerState.GetActiveVisor(mgr);
  if (activeVisor == CPlayerState::kPV_Scan && scanShoot) {
    activeVisor = CPlayerState::kPV_Combat;
  }
  switch (activeVisor) {
  case CPlayerState::kPV_Thermal: {
    float rgb =
        CMath::Clamp(0.6f, 0.5f * x380_shotSmokeTimer + 0.6f - x378_shotSmokeStartTimer, 1.f);
    x0_lights.BuildConstantAmbientLighting(CColor(rgb, rgb, rgb, 1.f));
    break;
  }
  case CPlayerState::kPV_Combat: {
    CTransform4f offsetXf = CTransform4f::Translate(camPos) * GetGunMotionTransform();
    CAABox aabb = x72c_currentBeam->GetBounds(offsetXf);
    if (mgr.GetNextAreaId() != kInvalidAreaId) {
      x0_lights.SetFindShadowLight(true);
      x0_lights.SetShadowDynamicRangeThreshold(0.25f);
      x0_lights.BuildAreaLightList(mgr, mgr.GetWorld()->GetAreaAlways(mgr.GetNextAreaId()), aabb);
    }
    x0_lights.BuildDynamicLightList(mgr, aabb);
    if (x0_lights.HasShadowLight()) {
      if (x72c_currentBeam->IsLoaded()) {
        x82c_shadow->BuildLightShadowTexture(mgr, mgr.GetNextAreaId(),
                                             x0_lights.GetShadowLightIndex(), aabb, true, false);
      }
    } else {
      x82c_shadow->ResetBlur();
    }
    break;
  }
  default:
    break;
  }

  if (x740_grappleArm->GetActive()) {
    x740_grappleArm->PreRender(mgr, frustum, camPos);
  }

#ifdef TARGET_PC
  if (sPortRemasteredGun) {
    if (activeVisor == CPlayerState::kPV_XRay) {
      x6e0_rightHandModel.AnimationData()->PreRender();
    }
  } else
#endif
  if (x678_morph.GetGunState() != CGunMorph::kGS_OutWipeDone ||
      activeVisor == CPlayerState::kPV_XRay) {
    x6e0_rightHandModel.AnimationData()->PreRender();
  }

  if (x833_28_phazonBeamActive) {
    gpRender->AllocatePhazonSuitMaskTexture();
  }
}

static void CopyScreenTex() {
  int left, top, width, height;
  CGraphics::GetViewport(left, top, width, height);
  GXSetTexCopySrc(left + width / 2, top + height / 2, width / 2, height / 2);
  GXSetTexCopyDst(width / 2, height / 2, GX_TF_RGBA8, false);
  GXCopyTex(CGraphics::GetDolphinSpareBuffer(), false);
  GXPixModeSync();
}

void DrawScreenTex(float z) {
#ifdef TARGET_PC
  const PortVr::ModelMirrorScope screenScope(false);
#endif
  const CTransform4f backupViewMtx(CGraphics::GetViewMatrix());
  const CGraphics::CProjectionState backupProjectionState(CGraphics::GetProjectionState());
  int left, top, width, height;
  CGraphics::GetViewport(left, top, width, height);
  CGraphics::SetOrtho(CCast::ToReal32(left), left + width, top + height, top, -1.f, 1.f);
  CGraphics::SetViewPointMatrix(CTransform4f::Identity());
  gpRender->SetModelMatrix(CTransform4f::Identity());
  gpRender->SetBlendMode_AlphaBlended();
  CGraphics::SetDepthWriteMode(true, kE_GEqual, true);

  CGraphics::LoadDolphinSpareTexture(width / 2, height / 2, GX_TF_RGBA8, NULL,
                                     CGraphics::kSpareBufferTexMapID);

  const GXVtxDescList vtxDesc[3] = {
      {GX_VA_POS, GX_DIRECT},
      {GX_VA_TEX0, GX_DIRECT},
      {GX_VA_NULL, GX_NONE},
  };
  CGX::SetVtxDescv(vtxDesc);
  CGX::SetNumChans(0);
  CGX::SetNumTexGens(1);
  CGX::SetNumTevStages(1);
  CGX::SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, CGraphics::kSpareBufferTexMapID, GX_COLOR_NULL);
  CGX::SetChanCtrl(CGX::Channel0, false, GX_SRC_REG, GX_SRC_REG, GX_LIGHT_NULL, GX_DF_NONE,
                   GX_AF_NONE);

  const float quadLeft = static_cast< float >(left + width / 2);
  const float quadRight = static_cast< float >(left + width);
  const float quadBottom = static_cast< float >(top);
  const float quadTop = static_cast< float >(top + height / 2);
  CGX::Begin(GX_TRIANGLESTRIP, GX_VTXFMT0, 4);
  RSPosition3f32(quadLeft, z, quadBottom);
  GXTexCoord2f32(0.f, 1.f);
  RSPosition3f32(quadRight, z, quadBottom);
  GXTexCoord2f32(1.f, 1.f);
  RSPosition3f32(quadLeft, z, quadTop);
  GXTexCoord2f32(0.f, 0.f);
  RSPosition3f32(quadRight, z, quadTop);
  GXTexCoord2f32(1.f, 0.f);
  CGX::End();

  CGraphics::SetDepthWriteMode(true, kE_LEqual, true);
  CGraphics::SetViewPointMatrix(backupViewMtx);
  CGraphics::SetProjectionState(backupProjectionState);
}

void CPlayerGun::TouchModel(const CStateManager& mgr) const {
  if (mgr.GetPlayer()->GetMorphballTransitionState() != CPlayer::kMS_Morphed) {
    x73c_gunMotion->GetModelData().Touch(mgr, 0);

    switch (x33c_phazonBeamState) {
    case kPBS_Entering:
      if (x75c_phazonBeam.get()) {
        x75c_phazonBeam->Touch(mgr);
      }
      break;
    case kPBS_Exiting:
      if (x738_nextBeam != nullptr) {
        x738_nextBeam->Touch(mgr);
      }
      break;
    default:
      if (!x833_28_phazonBeamActive) {
        x72c_currentBeam->Touch(mgr);
      } else {
        x75c_phazonBeam->Touch(mgr);
      }
      break;
    }

    x72c_currentBeam->TouchHolo(mgr);
    x740_grappleArm->TouchModel(mgr);
    x6e0_rightHandModel.Touch(mgr, 0);
  }

  if (x734_loadingBeam != nullptr) {
    x734_loadingBeam->Touch(mgr);
    x734_loadingBeam->TouchHolo(mgr);
  }
}

CVector3f CPlayerGun::ConvertToScreenSpace(const CVector3f& pos, const CGameCamera& cam) const {
  CVector3f viewPos = cam.GetTransform().TransposeRotate(
      CVector3f(pos.GetX() - cam.GetTransform().Get03(), pos.GetY() - cam.GetTransform().Get13(),
                pos.GetZ() - cam.GetTransform().Get23()));
  CVector3f screenPos(viewPos);

  if (screenPos.IsNonZero()) {
    return CGraphics::GetPerspectiveProjectionMatrix().MultiplyOneOverW(screenPos);
  }

  return CVector3f(-1.f, -1.f, 1.f);
}

inline void CPlayerGun::DrawArm(const CStateManager& mgr, const CVector3f& pos,
                                const CModelFlags& flags) const {
  if (!x740_grappleArm->GetActive()) {
    return;
  }
  if (x740_grappleArm->GetAnimState() == CGrappleArm::kAS_Done) {
    return;
  }

  const float dot = CVector3f::Dot(x740_grappleArm->GetTransform().GetForward(),
                                   mgr.GetPlayer()->GetTransform().GetForward());
#ifdef TARGET_PC
  if (mPortVrBodyHand && PortThirdPersonBody::VrBodyShown()) {
    return;
  }
  const bool vrPlaced = mPortVrArmOnCannon || mPortVrFloat;
  const CVector3f armPos = mPortVrArmOnCannon ? pos + PortVr::VrCannonModelOffsetWorld() : pos;
#else
  const bool vrPlaced = false;
  const CVector3f& armPos = pos;
#endif
  if (vrPlaced || mgr.GetPlayer()->GetGrappleState() != CPlayer::kGS_None ||
      (mgr.GetPlayer()->GetGrappleState() == CPlayer::kGS_None && dot > 0.1f)) {
    x740_grappleArm->Render(
        mgr, armPos, x740_grappleArm->IsArmMoving() ? flags : CModelFlags::Normal(), &x0_lights);
  }
}

#ifdef TARGET_PC
namespace {
CTransform4f sPortGunPrevRel = CTransform4f::Identity();
uint sPortGunPrevGeneration = 0;

CTransform4f PortGunRelativePose(const CStateManager& mgr, const CTransform4f& gunWorldXf) {
  const CCameraManager* cameraManager = mgr.GetCameraManager();
  return PortVr::VrRoomScaleCameraTransform(cameraManager->GetSimulationCameraTransform(mgr)).GetQuickInverse() *
         CTransform4f::Translate(cameraManager->GetGlobalCameraTranslation(mgr)) * gunWorldXf;
}
}

void CPlayerGun::PortSnapshotPresentedPose(const CStateManager& mgr) const {
  sPortGunPrevRel = PortGunRelativePose(mgr, GetGunMotionTransform());
  sPortGunPrevGeneration = CActor::PortTickGeneration();
}

void CPlayerGun::PortShotFromDrawnMuzzle(const CStateManager& mgr, CTransform4f& xf, bool aim) const {
  if (PortVr::VrImmersive()) {
    CTransform4f cannon = CTransform4f::Identity();
    CVector3f elbow = CVector3f::Zero();
    if (PortVrBodyCannonElbow(mgr, true, cannon, elbow)) {
      PortDreadSamus::CannonFit fit;
      CVector3f muzzle = cannon.GetTranslation();
      if (PortDreadSamus::FirstPersonCannonFit(NWeaponTypes::get_current_suit(mgr), fit)) {
        muzzle = cannon * (PortVrFxOffset() * fit.scale);
      }
      xf.SetTranslation(muzzle - mgr.GetCameraManager()->GetGlobalCameraTranslation(mgr));
    }
    return;
  }
  if (PortThirdPerson::Active()) {
    PortShotFromThirdPersonCannon(mgr, xf, aim);
    return;
  }
  const CCameraManager* camMgr = mgr.GetCameraManager();
  if (!camMgr->IsInFPCamera()) {
    return;
  }
  const CGameCamera& cam = camMgr->GetCurrentCamera(mgr);
  if (!PortDebug::GunOwnFov(cam.GetFov())) {
    return;
  }
  const float gunTan = tanf(CGameCamera::VertPlusFov(PortDebug::GunDrawFov(cam.GetFov()), cam.GetAspectRatio()) *
                            0.5f * (M_PIF / 180.f));
  const float viewTan = tanf(cam.GetRenderFov() * 0.5f * (M_PIF / 180.f));
  if (gunTan <= 0.f || viewTan <= 0.f) {
    return;
  }
  const float scale = viewTan / gunTan;
  const CTransform4f viewXf = cam.GetTransform();
  const CVector3f eye = viewXf.GetTranslation();
  const CVector3f p = viewXf.TransposeRotate(xf.GetTranslation() - eye);
  const CVector3f pos =
      eye + viewXf.Rotate(CVector3f(p.GetX() * scale, p.GetY(), p.GetZ() * scale));
  if (!aim) {
    xf.SetTranslation(pos);
    return;
  }
  CVector3f aimPoint;
  if (mPortPointerAimValid) {
    aimPoint = mPortPointerAimPoint;
  } else {
    aimPoint = PortShotAimPoint(mgr, xf.GetTranslation(), xf.GetForward());
  }
  const CVector3f toAim = aimPoint - pos;
  if (toAim.CanBeNormalized()) {
    xf = CTransform4f::LookAt(CVector3f::Zero(), toAim);
  }
  xf.SetTranslation(pos);
}

void CPlayerGun::PortShotFromThirdPersonCannon(const CStateManager& mgr, CTransform4f& xf,
                                               bool aim) const {
  const CPlayer& player = *mgr.GetPlayer();
  if (aim) {
    PortThirdPersonBody::NoteShot(mgr);
  }
  CVector3f origin = xf.GetTranslation();
  PortThirdPersonBody::CannonPosition(player, origin);
  if (!aim) {
    xf.SetTranslation(origin);
    return;
  }
  CVector3f aimPoint;
  const CVector3f camFwd = mgr.GetCameraManager()->GetFirstPersonCamera()->GetTransform().GetForward();
  bool have = false;
  if (player.GetOrbitTargetId() != kInvalidUniqueId &&
      TCastToConstPtr< CActor >(mgr.GetObjectById(player.GetOrbitTargetId())) != nullptr) {
    aimPoint = player.GetAssistedTargetAim();
    have = true;
  } else {
    have = PortThirdPerson::AimPoint(aimPoint);
  }
  if (have && camFwd.CanBeNormalized()) {
    const PortThirdPerson::Vec3 d = PortThirdPerson::AimDirection(
        {origin.GetX(), origin.GetY(), origin.GetZ()},
        {aimPoint.GetX(), aimPoint.GetY(), aimPoint.GetZ()},
        {camFwd.AsNormalized().GetX(), camFwd.AsNormalized().GetY(), camFwd.AsNormalized().GetZ()});
    xf = CTransform4f::LookAt(CVector3f::Zero(), CVector3f(d.x, d.y, d.z));
  }
  xf.SetTranslation(origin);
}

CVector3f CPlayerGun::PortShotAimPoint(const CStateManager& mgr, const CVector3f& from,
                                       const CVector3f& dir) const {
  const float kMinDepth = 2.f;
  const float kRange = 100.f;
  if (!dir.CanBeNormalized()) {
    return from;
  }
  const CVector3f forward = dir.AsNormalized();
  const CPlayer& player = *mgr.GetPlayer();
  if (TCastToConstPtr< CActor >(mgr.GetObjectById(player.GetAimTargetId())) != nullptr &&
      x478_assistAimXf.GetForward().CanBeNormalized()) {
    const CVector3f assistDir = x478_assistAimXf.GetForward().AsNormalized();
    const CVector3f gun = GetTransform().GetTranslation();
    const CVector3f& aim = player.GetAssistedTargetAim();
    const float dirXyz[3] = {forward.GetX(), forward.GetY(), forward.GetZ()};
    const float assistXyz[3] = {assistDir.GetX(), assistDir.GetY(), assistDir.GetZ()};
    const float gunXyz[3] = {gun.GetX(), gun.GetY(), gun.GetZ()};
    const float aimXyz[3] = {aim.GetX(), aim.GetY(), aim.GetZ()};
    const float fromXyz[3] = {from.GetX(), from.GetY(), from.GetZ()};
    if (PortShotAim::SameDirection(dirXyz, assistXyz) &&
        PortShotAim::PointsAt(gunXyz, assistXyz, aimXyz, kMinDepth)) {
      const float depth = PortShotAim::DepthAlong(fromXyz, dirXyz, aimXyz);
      if (depth >= kMinDepth) {
        return from + forward * depth;
      }
    }
  }
  static const CMaterialFilter filter = CMaterialFilter::MakeIncludeExclude(
      CMaterialList(kMT_Solid), CMaterialList(kMT_Player, kMT_ProjectilePassthrough));
  TEntityList nearList;
  mgr.BuildNearList(nearList, from, forward, kRange, filter, mgr.GetPlayer());
  TUniqueId hitId = kInvalidUniqueId;
  const CRayCastResult hit = mgr.RayWorldIntersection(hitId, from, forward, kRange, filter, nearList);
  float depth = kRange;
  if (hit.IsValid()) {
    depth = CMath::Max(CVector3f::Dot(hit.GetPoint() - from, forward), kMinDepth);
  }
  return from + forward * depth;
}

CTransform4f CPlayerGun::PortGunView(const CStateManager& mgr,
                                     const CTransform4f& worldView) const {
  if (!mgr.GetCameraManager()->IsInFPCamera() ||
      mgr.GetPlayer()->GetCameraState() != CPlayer::kCS_FirstPerson ||
      mgr.GetPlayer()->GetMorphballTransitionState() != CPlayer::kMS_Unmorphed) {
    return worldView;
  }
  const CTransform4f simView = PortVr::VrRoomScaleCameraTransform(
      mgr.GetCameraManager()->GetSimulationCameraTransform(mgr));
  const float t = CCameraManager::GetPresentationInterpolation();
  if (t >= 0.f && t < 1.f && PortDebug::ActorInterpolation() &&
      sPortGunPrevGeneration == CActor::PortTickGeneration()) {
    CTransform4f blend = CTransform4f::Identity();
    CTransform4f cur = CTransform4f::Identity();
    if (CActor::PortBlendRigid(sPortGunPrevRel, PortGunRelativePose(mgr, GetGunMotionTransform()),
                               t, blend, cur)) {
      return simView * cur * blend.GetQuickInverse();
    }
  }
  return simView;
}
#endif

#ifdef TARGET_PC
bool CPlayerGun::PortTriRadialReady() const {
  const EGunState state = x73c_gunMotion->GunController().GetGunState();
  return x678_morph.GetGunState() == CGunMorph::kGS_OutWipeDone && (x2f8_stateFlags & 0x8) == 0 &&
         !(x394_damageTimer > 0.f) && state != kGS_Strike && state != kGS_BigStrike;
}

bool CPlayerGun::PortRenderDepth(const CStateManager& mgr, const CVector3f& pos) const {
  if (PortVr::VrImmersive()) return false;
  if (x678_morph.GetGunState() != CGunMorph::kGS_OutWipeDone || x835_26_phazonBeamMorphing ||
      x310_currentBeam == CPlayerState::kBI_Phazon || x740_grappleArm->GetActive()) {
    return false;
  }
  const CTransform4f worldView = CGraphics::GetViewMatrix();
  CGraphics::SetViewPointMatrix(PortGunView(mgr, worldView));
  CGraphics::SetDepthRange(kDepthGun, kDepthWorld);
  CTransform4f offsetWorldXf(CTransform4f::Translate(pos) * GetGunMotionTransform());
  if (x32c_chargePhase != kCP_NotCharging && !IsWeaponStateSet(0x10)) {
    offsetWorldXf.AddTranslation(CVector3f(x34c_shakeX, 0.f, x350_shakeZ));
  }
  const bool drawSuitArm = !x740_grappleArm->IsGrappling() &&
                           mgr.GetPlayer()->GetGunHolsterState() == CPlayer::kGH_Drawn;
  GXPortSetDepthPrepass(3);
  x72c_currentBeam->PortDrawDepth(drawSuitArm, mgr, offsetWorldXf);
  GXPortSetDepthPrepass(0);
  CGraphics::SetViewPointMatrix(worldView);
  CGraphics::SetDepthRange(kDepthWorld, kDepthFar);
  return true;
}
#endif

#ifdef TARGET_PC
#include "CPlayerGun_VrLaser.inc"

bool CPlayerGun::PortVrFlashlight(const CStateManager& mgr, CLight& out) const {
  const PortCannonAnim::Flashlight tune = PortCannonAnim::FlashlightTune();
  static bool sWasOn = false;
  const CPlayer* flatPlayer = mgr.GetPlayer();
  const bool flatWanted = PortCannonAnim::FlatTest() && !PortVr::VrImmersive() && flatPlayer != nullptr &&
                          flatPlayer->GetMorphballTransitionState() == CPlayer::kMS_Unmorphed &&
                          flatPlayer->GetCameraState() == CPlayer::kCS_FirstPerson &&
                          ControlMapper::GetDigitalInput(ControlMapper::kC_OrbitObject, mgr.GetFinalInput());
  const bool wanted = tune.on && (PortVrLaser::PointerWanted(mgr) || flatWanted);
  CTransform4f cannon = CTransform4f::Identity();
  CVector3f elbow = CVector3f::Zero();
  bool placed = wanted && PortVrBodyCannonElbow(mgr, true, cannon, elbow);
  if (placed) {
    const CTransform4f worldView = mgr.GetCameraManager()->GetCurrentCameraTransform(mgr);
    const CTransform4f toWorld = worldView * PortGunView(mgr, worldView).GetQuickInverse();
    cannon = toWorld * cannon;
    elbow = toWorld * elbow;
    placed = cannon.GetColumn(kDY).CanBeNormalized();
  }
  static bool sPlaceLogged = false;
  if (placed != sWasOn) {
    sWasOn = placed;
    sPlaceLogged = false;
    PortLog::Write("[vr] flashlight: %s (cone %.0f deg half-angle, range %.1f m, bright %.2f, colour %.2f %.2f %.2f)\n",
                   placed ? (flatWanted ? "on (flat test, Lock held)" : "on with the laser pointer") : "off",
                   tune.halfAngleDeg, tune.rangeM, tune.bright,
                   tune.rgb[0], tune.rgb[1], tune.rgb[2]);
  }
  if (!placed) {
    return false;
  }
  CVector3f tip = cannon.GetTranslation();
  PortDreadSamus::CannonFit fit;
  if (PortDreadSamus::FirstPersonCannonFit(NWeaponTypes::get_current_suit(mgr), fit)) {
    tip = cannon * (PortVrFxOffset() * fit.scale);
  }
  CVector3f dir = cannon.GetColumn(kDY).AsNormalized();
  if (CVector3f::Dot(dir, tip - elbow) < 0.f) {
    dir = dir * -1.f;
  }
  const float upm = mPortVrUnitsPerMeter > 0.f ? mPortVrUnitsPerMeter : 1.55f;
  const float range = std::max(0.5f, tune.rangeM) * upm;
  out = CLight::BuildSpot(tip + dir * (0.03f * upm), dir, CColor(tune.rgb[0], tune.rgb[1], tune.rgb[2], 1.f),
                          tune.halfAngleDeg);
  out.SetAttenuation(1.f / std::max(0.05f, tune.bright), 0.f, 1.f / (0.05882353f * range * range));
  out.SetId(kPortFlashlightLightId);
  out.SetPriority(100);
  if (!sPlaceLogged) {
    sPlaceLogged = true;
    const CVector3f p = out.GetPosition();
    const CVector3f eye = mgr.GetCameraManager()->GetCurrentCameraTransform(mgr).GetTranslation();
    PortLog::Write("[vr] flashlight: at (%.2f, %.2f, %.2f), %.2f units from the eye, pointing (%.2f, %.2f, %.2f), "
                   "radius %.1f units\n",
                   p.GetX(), p.GetY(), p.GetZ(), (p - eye).Magnitude(), dir.GetX(), dir.GetY(), dir.GetZ(),
                   out.GetRadius());
  }
  return true;
}
#endif

void CPlayerGun::Render(const CStateManager& mgr, const CVector3f& pos,
                        const CModelFlags& flags) const {
#ifdef TARGET_PC
  const CVector3f probePos = mgr.GetPlayer()->GetTranslation();
  const float probeXyz[3] = {probePos.GetX(), probePos.GetY(), probePos.GetZ()};
  const PortRoomEnv::ProbeOverrideScope probeScope(probeXyz);
  gpRender->SetModelMatrix(CTransform4f::Identity());
  mPortBubbleGens.Render();
#endif
  const CTransform4f worldView = CGraphics::GetViewMatrix();
#ifdef TARGET_PC
  CGraphics::SetViewPointMatrix(PortGunView(mgr, worldView));
#else
  if (mgr.GetCameraManager()->IsInFPCamera() &&
      mgr.GetPlayer()->GetCameraState() == CPlayer::kCS_FirstPerson &&
      mgr.GetPlayer()->GetMorphballTransitionState() == CPlayer::kMS_Unmorphed) {
    CGraphics::SetViewPointMatrix(mgr.GetCameraManager()->GetSimulationCameraTransform(mgr));
  }
#endif
  const CGraphics::CProjectionState projState = CGraphics::GetProjectionState();
#ifdef MP_ENABLE_SMOKE_DRIVER
  PortSmokeMouseGunView(mgr, *this, worldView);
#endif
  const CPlayerState::EPlayerVisor visor = mgr.GetPlayerState()->GetCurrentVisor();
  const bool thermalVisor = visor == CPlayerState::kPV_Thermal;
  const CModelFlags& beamFlags =
      thermalVisor ? kThermalFlags[x310_currentBeam]
      : x835_26_phazonBeamMorphing
          ? static_cast< const CModelFlags& >(CModelFlags::ColorModulate(
                CColor(CColor::Lerp(0xffffffff, 0x000000ff, x39c_phazonMorphT))))
          : flags;

  const CGameCamera& cam = mgr.GetCameraManager()->GetCurrentCamera(mgr);
  CGraphics::SetDepthRange(kDepthGun, kDepthWorld);
#ifdef TARGET_PC
  if (PortVrCannonDepth() && PortVr::VrImmersive() && PortThirdPersonBody::VrBodyShown()) {
    CGraphics::SetDepthRange(kDepthWorld, kDepthFar);
  }
#endif
#ifdef TARGET_PC
  CTransform4f offsetWorldXf(CTransform4f::Translate(pos + PortVr::VrCannonModelOffsetWorld()) *
                             GetGunMotionTransform());
#else
  CTransform4f offsetWorldXf(CTransform4f::Translate(pos) * GetGunMotionTransform());
#endif
#ifdef TARGET_PC
  CTransform4f modelWorldXf = PortVr::VrWeaponModelTransform(offsetWorldXf);
#else
  const CTransform4f& modelWorldXf = offsetWorldXf;
#endif
  CTransform4f elbowOffsetXf(modelWorldXf * x508_elbowLocalXf);
  if (x32c_chargePhase != kCP_NotCharging && !IsWeaponStateSet(0x10)) {
    offsetWorldXf.AddTranslation(CVector3f(x34c_shakeX, 0.f, x350_shakeZ));
#ifdef TARGET_PC
    modelWorldXf.AddTranslation(CVector3f(x34c_shakeX, 0.f, x350_shakeZ));
#endif
  }
#ifdef TARGET_PC
  struct PortCutReset {
    ~PortCutReset() {
      CGunWeapon::PortSetBodyCut(false, CVector3f(0.f, 0.f, 1.f), 0.f);
      CGunWeapon::PortSetBodyCannonHidden(false);
      CGunWeapon::PortSetCannonAlign(CTransform4f::Identity());
    }
  } portCutReset;
  CTransform4f portBodyCannon = CTransform4f::Identity();
  CVector3f portBodyElbow = CVector3f::Zero();
  const bool portBodyCannonPlaced = PortVrBodyCannonElbow(mgr, true, portBodyCannon, portBodyElbow);
  {
    const CTransform4f& cannon = portBodyCannon;
    const CVector3f& elbow = portBodyElbow;
    if (portBodyCannonPlaced && cannon.GetColumn(kDY).CanBeNormalized()) {
      const float upm = mPortVrUnitsPerMeter > 0.f ? mPortVrUnitsPerMeter : 1.55f;
      const CVector3f bore = cannon.GetColumn(kDY).AsNormalized();
      CGunWeapon::PortSetBodyCut(true, bore, CVector3f::Dot(bore, elbow) + PortVrCannonCut() * upm);
      CGunWeapon::PortSetBodyCannonHidden(PortVrCannonHide());
      CGunWeapon::PortSetCannonAlign(PortVrCannonAlign(NWeaponTypes::get_current_suit(mgr)));
    }
  }
#endif

  const CGunMorph::EGunState gunState = x678_morph.GetGunState();
  CTransform4f oldViewMtx(CGraphics::GetViewMatrix());
#ifdef TARGET_PC
  CTransform4f fxWorldXf =
      gPortVrMuzzleFxAhead != 0.f ? offsetWorldXf * CTransform4f::Translate(0.f, gPortVrMuzzleFxAhead, 0.f)
                                  : offsetWorldXf;
  {
    const CTransform4f& cannon = portBodyCannon;
    PortDreadSamus::CannonFit fit;
    if (portBodyCannonPlaced &&
        PortDreadSamus::FirstPersonCannonFit(NWeaponTypes::get_current_suit(mgr), fit)) {
      const CVector3f tip = cannon * (PortVrFxOffset() * fit.scale);
      fxWorldXf.AddTranslation(tip - fxWorldXf * x418_beamLocalXf.GetTranslation());
    }
  }
  CGraphics::SetViewPointMatrix(fxWorldXf.GetInverse() * oldViewMtx);
#else
  CGraphics::SetViewPointMatrix(offsetWorldXf.GetInverse() * oldViewMtx);
#endif
  gpRender->SetModelMatrix(CTransform4f::Identity());
  if (x32c_chargePhase >= kCP_FxGrown && x32c_chargePhase < kCP_ComboXfer) {
    x800_auxMuzzleGenerators[x320_currentAuxBeam]->Render();
  }

  if (x832_25_chargeEffectVisible &&
      (x38c_muzzleEffectVisTimer > 0.f || x32c_chargePhase > kCP_AnimAndSfx)) {
#ifdef TARGET_PC
    PortBeamColours::Scope beamScope(x72c_currentBeam->PortBeamId());
#endif
    x72c_currentBeam->DrawMuzzleFx(mgr);
  }

#ifdef TARGET_PC
  PortRenderFlashes(0, kPortFirstChargeFlash);
#endif

  if (gunState == CGunMorph::kGS_InWipe || gunState == CGunMorph::kGS_OutWipe) {
    x774_holoTransitionGen->Render();
  }

  CGraphics::SetViewPointMatrix(oldViewMtx);
#ifdef TARGET_PC
  PortDrawCannonFx(mgr, portBodyCannonPlaced, portBodyCannon);
  {
    PortVrLaser::Frame laser;
    laser.toWorld = worldView * oldViewMtx.GetQuickInverse();
    laser.worldView = worldView;
    laser.muzzle = fxWorldXf * x418_beamLocalXf.GetTranslation();
    laser.barrelDir = (GetGunMotionTransform() * x418_beamLocalXf).GetColumn(kDY);
    laser.shotDir = !x833_29_pointBlankWorldSurface && x364_gunStrikeCoolTimer <= 0.f ? x478_assistAimXf.GetColumn(kDY)
                                                                                    : laser.barrelDir;
    laser.beam = x833_28_phazonBeamActive ? int(CPlayerState::kBI_Phazon) : int(x310_currentBeam);
    PortVrLaser::Render(mgr, laser);
  }
#endif
  if (IsWeaponStateSet(0x10)) {
    x744_auxWeapon->RenderMuzzleFx();
  }
  {
#ifdef TARGET_PC
    PortBeamColours::Scope beamScope(x72c_currentBeam->PortBeamId());
    x72c_currentBeam->PreRenderGunFx(mgr, fxWorldXf);
#else
    x72c_currentBeam->PreRenderGunFx(mgr, offsetWorldXf);
#endif
  }
  const bool drawSuitArm = !x740_grappleArm->IsGrappling() &&
                           mgr.GetPlayer()->GetGunHolsterState() == CPlayer::kGH_Drawn;
  {
#ifdef TARGET_PC
  const PortVr::ModelMirrorScope mirrorScope;
#endif
  x73c_gunMotion->Draw(mgr, modelWorldXf);

  switch (gunState) {
  case CGunMorph::kGS_OutWipeDone:
    if (x0_lights.HasShadowLight()) {
      x82c_shadow->EnableModelProjectedShadow(modelWorldXf, x0_lights.GetShadowLightArrIndex(),
                                              2.15f);
    }
    if (visor == CPlayerState::kPV_XRay) {
      CTransform4f handXf(elbowOffsetXf * CTransform4f::Translate(0.f, -0.2f, 0.02f));
      x6e0_rightHandModel.Render(mgr, handXf, &x0_lights,
                                 thermalVisor ? kHandThermalFlag : kHandHoloFlag);
    }
    DrawArm(mgr, pos, flags);
    x72c_currentBeam->Draw(drawSuitArm, mgr, modelWorldXf, beamFlags, &x0_lights);
    x82c_shadow->DisableModelProjectedShadow();
    break;
  case CGunMorph::kGS_InWipeDone:
  case CGunMorph::kGS_InWipe:
  case CGunMorph::kGS_OutWipe: {
    CTransform4f handXf(elbowOffsetXf * CTransform4f::Translate(0.f, -0.2f, 0.02f));
    bool drawHoloHand = true;
#ifdef TARGET_PC
    drawHoloHand = !sPortRemasteredGun || visor == CPlayerState::kPV_XRay;
    if (sPortRemasteredGun || PortVr::VrImmersive()) {
      static CVector3f sHoloClipPoint(CVector3f::Zero());
      static float sHoloClipLocalY = 0.f;
      if (gunState != CGunMorph::kGS_InWipeDone) {
        sHoloClipLocalY = x678_morph.GetYLerp() -
                            0.4f * (1.f - x678_morph.GetTransitionFactor());
        sHoloClipPoint =
            modelWorldXf * CVector3f(0.f,
                                      x678_morph.GetYLerp() -
                                          0.4f * (1.f - x678_morph.GetTransitionFactor()),
                                      0.f);
      }
      if (drawHoloHand) {
        x6e0_rightHandModel.Render(mgr, handXf, &x0_lights,
                                   thermalVisor ? kHandThermalFlag : kHandHoloFlag);
      }
      if (x0_lights.HasShadowLight()) {
        x82c_shadow->EnableModelProjectedShadow(modelWorldXf, x0_lights.GetShadowLightArrIndex(),
                                                2.15f);
      }
      x72c_currentBeam->PortDrawHologramTransition(mgr, modelWorldXf,
                                                   modelWorldXf.GetColumn(kDY),
                                                   PortVr::VrImmersive()
                                                       ? modelWorldXf * CVector3f(0.f, sHoloClipLocalY, 0.f)
                                                       : sHoloClipPoint,
                                                   beamFlags, &x0_lights);
      DrawArm(mgr, pos, flags);
      x82c_shadow->DisableModelProjectedShadow();
      break;
    }
#endif
    if (gunState != CGunMorph::kGS_InWipeDone) {
      CTransform4f morphXf(elbowOffsetXf *
                           CTransform4f::Translate(0.f, x678_morph.GetYLerp(), 0.f));
      CopyScreenTex();
      if (drawHoloHand) {
        x6e0_rightHandModel.Render(mgr, handXf, &x0_lights,
                                   thermalVisor ? kHandThermalFlag : kHandHoloFlag);
      }
      x72c_currentBeam->DrawHologram(mgr, modelWorldXf, CModelFlags::Normal());
      DrawScreenTex(ConvertToScreenSpace(morphXf.GetTranslation(), cam).GetZ());
      if (x0_lights.HasShadowLight()) {
        x82c_shadow->EnableModelProjectedShadow(modelWorldXf, x0_lights.GetShadowLightArrIndex(),
                                                2.15f);
      }
      gpRender->SetModelMatrix(morphXf);
      DrawClipCube(x6c8_hologramClipCube);
      x72c_currentBeam->Draw(drawSuitArm, mgr, modelWorldXf, beamFlags, &x0_lights);
      DrawArm(mgr, pos, flags);
      x82c_shadow->DisableModelProjectedShadow();
    } else {
      if (drawHoloHand) {
        x6e0_rightHandModel.Render(mgr, handXf, &x0_lights,
                                   thermalVisor ? kHandThermalFlag : kHandHoloFlag);
      }
      x72c_currentBeam->DrawHologram(mgr, modelWorldXf, CModelFlags::Normal());
      if (x0_lights.HasShadowLight()) {
        x82c_shadow->EnableModelProjectedShadow(modelWorldXf, x0_lights.GetShadowLightArrIndex(),
                                                2.15f);
      }
      DrawArm(mgr, pos, flags);
      x82c_shadow->DisableModelProjectedShadow();
    }
    break;
  }
  }

  }
  CTransform4f oldViewMtx2(CGraphics::GetViewMatrix());
#ifdef TARGET_PC
  CGraphics::SetViewPointMatrix(fxWorldXf.GetInverse() * oldViewMtx2);
#else
  CGraphics::SetViewPointMatrix(offsetWorldXf.GetInverse() * oldViewMtx2);
#endif
  gpRender->SetModelMatrix(CTransform4f::Identity());
#ifdef TARGET_PC
  {
    PortBeamColours::Scope beamScope(x72c_currentBeam->PortBeamId());
    x72c_currentBeam->PostRenderGunFx(mgr, fxWorldXf);
  }
#else
  x72c_currentBeam->PostRenderGunFx(mgr, offsetWorldXf);
#endif
#ifdef TARGET_PC
  PortRenderFlashes(kPortFirstChargeFlash, kPortFlashCount);
#endif
  if (x832_26_comboFiring && x77c_comboXferGen.get()) {
    x77c_comboXferGen->Render();
  }
  CGraphics::SetViewPointMatrix(oldViewMtx2);

  CGraphics::SetViewPointMatrix(worldView);
  RenderEnergyDrainEffects(mgr);

  CGraphics::SetDepthRange(kDepthWorld, kDepthFar);
  CGraphics::SetProjectionState(projState);
}

void CPlayerGun::GetLctrWithShake(CTransform4f& xfOut, const CModelData& modelData,
                                  const rstl::string& locatorName, bool shake, bool dynamic) {
  xfOut = dynamic ? modelData.GetScaledLocatorTransformDynamic(locatorName, NULL)
                  : modelData.GetScaledLocatorTransform(locatorName);

  if (x834_24_charging && shake) {
    xfOut.AddTranslation(CVector3f(x34c_shakeX, 0.f, x350_shakeZ));
  }
}

void CPlayerGun::PlayAnim(NWeaponTypes::EGunAnimType type, bool loop) {
  if (x338_nextState != kNS_ChangeWeapon)
    x72c_currentBeam->PlayAnim(type, loop);

  ushort sfx = CSfxManager::kInternalInvalidSfxId;
  switch (type) {
  case NWeaponTypes::kGAT_FromMissile:
    DisableWeaponState(0x4);
    sfx = mFromMissileSound[x310_currentBeam];
    break;
  case NWeaponTypes::kGAT_MissileReload:
    sfx = SFXsam_a_mislload_00;
    break;
  case NWeaponTypes::kGAT_FromBeam:
    sfx = mFromBeamSound[x310_currentBeam];
    break;
  case NWeaponTypes::kGAT_ToMissile:
    DisableWeaponState(0x1);
    sfx = mToMissileSound[x310_currentBeam];
    break;
  default:
    break;
  }

  if (sfx != CSfxManager::kInternalInvalidSfxId)
    NWeaponTypes::play_sfx(sfx, x834_27_underwater, false, 0x4a);
}

inline bool just_thawed(bool frozen, bool playerFrozen) {
  return (frozen ^ playerFrozen) & frozen;
}

inline bool just_froze(bool frozen, bool playerFrozen) {
  return (frozen ^ playerFrozen) & playerFrozen;
}

void CPlayerGun::Update(float grappleSwingT, float cameraBobT, float dt, CStateManager& mgr) {
#ifdef TARGET_PC
  if (!PortDebug::StackBeams()) {
    PortReleaseStackedBeams();
  }
#endif
  CPlayer& player = *mgr.Player();
  const CGunMorph::EGunState gunState = x678_morph.GetGunState();
  CPlayerState& playerState = *mgr.PlayerState();
  const bool isUnmorphed = player.GetMorphballTransitionState() == CPlayer::kMS_Unmorphed;

  const bool justFroze = isUnmorphed ? just_froze(x834_29_frozen, player.GetFrozenState()) : false;
  const bool justThawed =
      isUnmorphed ? just_thawed(x834_29_frozen, player.GetFrozenState()) : false;
  x834_29_frozen = isUnmorphed ? player.GetFrozenState() : false;
  const float advDt = x834_29_frozen ? 0.f : dt;
#ifdef TARGET_PC
  const float switchDt = advDt * PortBeamSwitchScale();
#else
  const float switchDt = advDt;
#endif

  const bool inMorph = gunState != CGunMorph::kGS_OutWipeDone;
  if (mgr.GetPlayerState()->GetCurrentVisor() == CPlayerState::kPV_XRay || inMorph) {
    x6e0_rightHandModel.AdvanceAnimation(switchDt, mgr, kInvalidAreaId, true);
  }
  if (inMorph && x734_loadingBeam != NULL && x734_loadingBeam != x72c_currentBeam) {
    x744_auxWeapon->LoadIdle();
    x734_loadingBeam->Update(switchDt, mgr);
  }
  if (!x744_auxWeapon->IsLoaded()) {
    x744_auxWeapon->LoadIdle();
  }

  if (justFroze) {
    x72c_currentBeam->EnableSecondaryFx(CGunWeapon::kSFT_None);
    x72c_currentBeam->EnableFrozenEffect(kFFT_Frozen);
  } else if (justThawed) {
    x72c_currentBeam->EnableFrozenEffect(kFFT_Thawed);
  }

  if (justFroze || justThawed) {
    x2f4_fireButtonStates = 0;
    x2ec_lastFireButtonStates = 0;
    CancelFiring(mgr);
  }

  x72c_currentBeam->Update(switchDt, mgr);
  x73c_gunMotion->Update(advDt * x370_gunMotionSpeedMult, mgr);
  x740_grappleArm->Update(grappleSwingT, advDt, mgr);

#ifdef TARGET_PC
  {
    static float sStuck = 0.f;
    static float sNextLog = 2.f;
    if (IsWeaponStateSet(0x8) && advDt > 0.f) {
      sStuck += advDt;
      if (sStuck >= sNextLog) {
        sNextLog += 2.f;
        const CAnimData& anim = *x72c_currentBeam->GetSolidModelData().GetAnimationData();
        PortLog::Write("[vr] beam change: still at it after %.1f s: next state %d, gun morph %d, beam %d -> %d, "
                       "whole-body anim %s, charge phase %d, fire bits %u, return-to-default %d, holster %d, "
                       "loading beam %s (0x%04x), combo %s, visor %d\n",
                       sStuck, int(x338_nextState), int(gunState), int(x310_currentBeam), int(x314_nextBeam),
                       anim.IsAnimTimeRemaining(0.001f, rstl::string_l("Whole Body")) ? "RUNNING" : "done",
                       int(x32c_chargePhase), unsigned(x2ec_lastFireButtonStates), int(x832_30_requestReturnToDefault),
                       int(player.GetGunHolsterState()),
                       x734_loadingBeam == NULL ? "none" : (x734_loadingBeam->IsLoaded() ? "loaded" : "LOADING"),
                       x734_loadingBeam == NULL ? 0u : x734_loadingBeam->PortLoadState(),
                       x744_auxWeapon->IsLoaded() ? "loaded" : "LOADING", int(mgr.GetPlayerState()->GetCurrentVisor()));
      }
      if (sStuck >= 3.f && !x832_30_requestReturnToDefault &&
          (x338_nextState == kNS_ChangeWeapon || x338_nextState == kNS_SetupBeam)) {
        x832_30_requestReturnToDefault = true;
        PortLog::Write("[vr] beam change: stuck %.1f s, taking the return-to-default way out\n", sStuck);
      }
    } else {
      sStuck = 0.f;
      sNextLog = 2.f;
    }
  }
#endif

  if (x338_nextState != kNS_StatusQuo) {
    const CAnimData& animData = *x72c_currentBeam->GetSolidModelData().GetAnimationData();
    if (gunState == CGunMorph::kGS_InWipeDone) {
      if (x338_nextState == kNS_ChangeWeapon) {
        ChangeWeapon(playerState, mgr);
        x338_nextState = kNS_StatusQuo;
      }
    } else if (!animData.IsAnimTimeRemaining(0.001f, rstl::string_l("Whole Body")) ||
               x832_30_requestReturnToDefault) {
      bool statusQuo = true;
      switch (x338_nextState) {
      case kNS_EnterMissile:
        ResetToMissile();
        break;
      case kNS_ExitMissile:
        ResetToBeam();
        x390_cooldown = x72c_currentBeam->GetWeaponInfo().x0_coolDown;
        break;
      case kNS_MissileReload:
        PlayAnim(NWeaponTypes::kGAT_MissileReload, false);
        x338_nextState = kNS_MissileShotDone;
        statusQuo = false;
        break;
      case kNS_MissileShotDone:
        EnableWeaponState(0x4);
        break;
      case kNS_ChangeWeapon:
        ChangeWeapon(playerState, mgr);
        break;
      case kNS_SetupBeam:
        x390_cooldown = x72c_currentBeam->GetWeaponInfo().x0_coolDown;
        DisableWeaponState(0x8);
        ResetToBeam();
        break;
      case kNS_EnterPhazonBeam:
        if (x75c_phazonBeam->IsLoaded()) {
          break;
        }
        x72c_currentBeam->x218_29_drawHologram = true;
        x75c_phazonBeam->Load(mgr, false);
        x33c_phazonBeamState = kPBS_Entering;
        break;
      case kNS_ExitPhazonBeam:
        if (x738_nextBeam->IsLoaded()) {
          break;
        }
        x72c_currentBeam->x218_29_drawHologram = true;
        x738_nextBeam->Load(mgr, false);
        x33c_phazonBeamState = kPBS_Exiting;
        break;
      default:
        break;
      }

      if (statusQuo) {
        x338_nextState = kNS_StatusQuo;
      }
    }
  }

  if (x37c_rapidFireShotsDecayTimer < 0.2f) {
    x37c_rapidFireShotsDecayTimer += advDt;
  } else {
    x37c_rapidFireShotsDecayTimer = 0.f;
    if (x30c_rapidFireShots > 0) {
      x30c_rapidFireShots -= 1;
    }
  }

  if (x32c_chargePhase != kCP_NotCharging && !player.GetFrozenState()) {
    const float shakeFactor = (sPortRemasteredGun && !x834_24_charging) ? 0.f : x340_chargeBeamFactor;
    x34c_shakeX = chargeShakeTbl[static_cast< int >(mgr.Random()->Next()) % 3] * shakeFactor;
    x350_shakeZ = chargeShakeTbl[static_cast< int >(mgr.Random()->Next()) % 3] * shakeFactor;
  }

#ifdef TARGET_PC
  if (!x72c_currentBeam->IsLoaded()
      && player.GetMorphballTransitionState() == CPlayer::kMS_Morphed) {
    x72c_currentBeam->Touch(mgr);
  }
#endif
  if (!x72c_currentBeam->IsLoaded()) {
#ifdef TARGET_PC
    PortVrShieldTick(mgr, *x740_grappleArm, false, mPortVrUnitsPerMeter > 0.f ? mPortVrUnitsPerMeter : 1.5f, advDt);
#endif
    return;
  }

  CModelData& beamModel = *x72c_currentBeam->SolidModelData();
  const CModelData& motionModel = x73c_gunMotion->GetModelData();
#ifdef TARGET_PC
  PortVrUpdateGrab(mgr, advDt);
#endif
  GetLctrWithShake(x4d8_gunLocalXf, motionModel, rstl::string_l(kGunLocator), true, true);
  GetLctrWithShake(x418_beamLocalXf, beamModel, rstl::string_l(CGunWeapon::skMuzzleLocator), false,
                   true);
#ifdef TARGET_PC
  x418_beamLocalXf.AddTranslation(x72c_currentBeam->PortDreadMuzzleShift());
#endif
  GetLctrWithShake(x508_elbowLocalXf, beamModel, rstl::string_l("elbow"), false, false);
#ifdef TARGET_PC
  x4a8_gunWorldXf = PortVr::VrCannonTracked()
                        ? x3e8_xf * (mPortVrPin ? mPortVrPinGunLocal : x4d8_gunLocalXf)
                        : x3e8_xf * x4d8_gunLocalXf * x550_camBob.GetCameraBobTransformation();
#else
  x4a8_gunWorldXf = x3e8_xf * x4d8_gunLocalXf * x550_camBob.GetCameraBobTransformation();
#endif

  if (x740_grappleArm->GetActive() && !x740_grappleArm->IsGrappling()) {
    UpdateLeftArmTransform(beamModel, mgr);
  }

#ifdef TARGET_PC
  sPortRemasteredGun = x774_holoTransitionGen->PortIsRemastered();
#endif
  x6a0_motionState.Update((x2f0_pressedFireButtonStates & 1) != 0 && x832_28_readyForShot &&
                              x32c_chargePhase < kCP_AnimAndSfx && !player.IsInFreeLook()
#ifdef TARGET_PC
                              && !mPortHandOnCannon && !mPortVrGrab
#endif
                              ,
                          advDt, x4a8_gunWorldXf, mgr);
#ifdef TARGET_PC
  PortVrUpdateFloatingHand(mgr);
  PortVrUpdateRoll(advDt);
  mPortVrArmOnCannon = false;
  if (x740_grappleArm->GetActive() && !x740_grappleArm->IsGrappling()) {
    if (mPortVrPin && (mPortVrGrab || !mPortVrFloat)) {
      x740_grappleArm->SetTransform(x4a8_gunWorldXf * x4d8_gunLocalXf.GetInverse());
      mPortVrArmOnCannon = true;
    } else if (mPortVrFloat) {
      x740_grappleArm->AuxTransform() = CTransform4f::Identity();
      x740_grappleArm->SetTransform(mPortVrFloatXf);
    }
  }
  PortVrUpdateLasso(mgr, advDt);
  PortVrUpdateMace(mgr, advDt);
  PortVrUpdateSmash(mgr, advDt);
  PortVrUpdateDash(mgr, advDt);
  PortVrUpdateStomp(mgr, advDt);
  PortVrUpdateShieldPose(mgr, advDt);
  PortVrUpdateClimb(mgr, advDt);
  PortVrUpdateDrain(mgr, advDt);
  PortVrUpdateMetroid(mgr, advDt);
  PortVrUpdatePunch(mgr, advDt);
  PortVrUpdateBody(mgr, advDt);
  PortVrShieldTick(mgr, *x740_grappleArm,
                   PortVrShieldByPose()
                       ? mPortShieldUp
                       : PortVr::VrCannonTracked() && mPortVrFloatWanted && PortVr::VrGrabHeld() && !mPortVrOffTrigger &&
                             !mPortVrNearCannon && !mPortVrGrab && mPortStompPhase == 0 && mPortClimbMode == 0 &&
                             player.GetMorphballTransitionState() == CPlayer::kMS_Unmorphed &&
                             mgr.GetCameraManager()->IsInFPCamera() && !x740_grappleArm->IsGrappling(),
                   mPortVrUnitsPerMeter > 0.f ? mPortVrUnitsPerMeter : 1.5f, advDt);
#endif

  beamModel.AdvanceParticles(GetGunMotionTransform(), advDt, mgr);
#ifdef TARGET_PC
  {
    static bool sPortShotSmokeWas = false;
    const bool smoke = x380_shotSmokeTimer > 2.f && x378_shotSmokeStartTimer > 0.15f;
    if (smoke && !sPortShotSmokeWas) {
      PortLog::Write("[vr] shot fx: the gun's shot smoke starts (beam %d)\n", int(x310_currentBeam));
    }
    sPortShotSmokeWas = smoke;
  }
#endif
  x72c_currentBeam->UpdateGunFx(x380_shotSmokeTimer > 2.f && x378_shotSmokeStartTimer > 0.15f, dt,
                                mgr, x508_elbowLocalXf);

  CTransform4f beamWorldXf = GetGunMotionTransform() * x418_beamLocalXf;

  if (player.GetMorphballTransitionState() == CPlayer::kMS_Unmorphed &&
      !mgr.GetCameraManager()->IsInCinematicCamera()) {
    TEntityList nearList;
    mgr.BuildNearList(nearList,
                      x72c_currentBeam->GetBounds().GetTransformedAABox(GetGunMotionTransform()),
                      sAimFilter, &player);
    TUniqueId bestId = kInvalidUniqueId;
    const CVector3f dir = x4a8_gunWorldXf.GetForward().AsNormalized();
    const CVector3f offset = -(dir * 0.5f);
    const CVector3f pos = x4a8_gunWorldXf.GetTranslation() + offset;
    const CRayCastResult result = mgr.RayWorldIntersection(
        bestId, pos, dir, 3.5f,
        CMaterialFilter::MakeIncludeExclude(CMaterialList(kMT_Solid),
                                            CMaterialList(kMT_ProjectilePassthrough)),
        nearList);
    x833_29_pointBlankWorldSurface = result.IsValid();
    if (result.IsValid()) {
      x448_elbowWorldXf = GetGunMotionTransform() * x508_elbowLocalXf;
      x448_elbowWorldXf.AddTranslation(offset);
      beamWorldXf.SetTranslation(result.GetPoint());
    }
  } else {
    x833_29_pointBlankWorldSurface = false;
  }

  CTransform4f beamTargetXf = x833_29_pointBlankWorldSurface ? x448_elbowWorldXf : beamWorldXf;

  const CVector3f camTrans = mgr.GetCameraManager()->GetGlobalCameraTranslation(mgr);
  beamWorldXf.AddTranslation(camTrans);
  beamTargetXf.AddTranslation(camTrans);
#ifdef TARGET_PC
  if (sPortRemasteredGun) {
    beamTargetXf = GetGunMotionTransform() * x418_beamLocalXf;
    beamTargetXf.AddTranslation(camTrans);
  }
  if ((sPortRemasteredGun || !x833_29_pointBlankWorldSurface) &&
      x744_auxWeapon->IsComboFxActive(mgr)) {
    PortShotFromDrawnMuzzle(mgr, beamTargetXf);
  }
#endif

  const bool emitting = x833_30_canShowAuxMuzzleEffect ? x344_comboXferTimer < 1.f : false;
#ifdef TARGET_PC
  const float scaleFactor =
      ((emitting && x832_26_comboFiring) ? (1.f - x344_comboXferTimer) * 2.f : 2.f) *
      x72c_currentBeam->PortTwoHandFactor();
#else
  const float scaleFactor =
      (emitting && x832_26_comboFiring) ? (1.f - x344_comboXferTimer) * 2.f : 2.f;
#endif
  const CVector3f scale(scaleFactor, scaleFactor, scaleFactor);
  if (x832_25_chargeEffectVisible) {
#ifdef TARGET_PC
    x72c_currentBeam->UpdateMuzzleFx(x834_24_charging ? advDt * gPortChargeSpeed : advDt, scale,
                                     x418_beamLocalXf, emitting);
#else
    x72c_currentBeam->UpdateMuzzleFx(advDt, scale, x418_beamLocalXf.GetTranslation(), emitting);
#endif
    x800_auxMuzzleGenerators[x320_currentAuxBeam]->SetGlobalOrientAndTrans(x418_beamLocalXf);
    x800_auxMuzzleGenerators[x320_currentAuxBeam]->SetGlobalScale(scale);
    x800_auxMuzzleGenerators[x320_currentAuxBeam]->SetParticleEmission(emitting);
    x800_auxMuzzleGenerators[x320_currentAuxBeam]->Update(advDt);
  }

#ifdef TARGET_PC
  x72c_currentBeam->PortUpdateMuzzleFlash(advDt, scale, x418_beamLocalXf);
  PortUpdateFlashes(advDt, scale);
#endif

  if (x748_rainSplashGenerator.get()) {
    x748_rainSplashGenerator->Update(advDt, mgr);
#ifdef TARGET_PC
    static int sPortRainLogged = -1;
    const int raining = x748_rainSplashGenerator->IsRaining() ? 1 : 0;
    if (raining != sPortRainLogged) {
      sPortRainLogged = raining;
      const CEnvFxManager& envFx = *mgr.GetEnvFxManager();
      PortLog::Write("[vr] rain splashes: %s (world weather %d, rain %.2f, open sky over Samus %s)\n",
                     raining ? "ON" : "off", int(mgr.GetWorld()->GetNeededEnvFx()), envFx.GetRainMagnitude(),
                     envFx.IsSplashActive() ? "yes" : "no");
    }
#endif
  }

  UpdateGunLight(beamWorldXf, mgr);
#ifdef TARGET_PC
  {
    static float sHeatLevel = 0.f;
    float level = CMath::Clamp(0.f, x380_shotSmokeTimer * 0.5f, 1.f);
    if (x834_24_charging && x340_chargeBeamFactor > level) {
      level = x340_chargeBeamFactor;
    }
    if (CMath::AbsF(level) < 1e-5f) {
      level = rstl::max_val(sHeatLevel - dt * 0.5f, 0.f);
    }
    sHeatLevel = level;
    CCubeModel::PortSetGunHeat(sHeatLevel);
  }
#endif
  ProcessGunMorph(switchDt, mgr);
  if (x835_26_phazonBeamMorphing) {
    ProcessPhazonGunMorph(advDt, mgr);
  }

  if (x832_26_comboFiring && !x77c_comboXferGen.null()) {
    x77c_comboXferGen->SetGlobalTranslation(x418_beamLocalXf.GetTranslation());
    x77c_comboXferGen->SetGlobalOrientation(x418_beamLocalXf.GetRotation());
    x77c_comboXferGen->Update(advDt);
    x344_comboXferTimer += advDt * 4.f;
  }

  if (x35c_bombTime > 0.f) {
    x35c_bombTime -= advDt;
    if (x35c_bombTime <= 0.f) {
      x308_bombCount = 3;
    }
  }

  if (playerState.ItemEnabled(CPlayerState::kIT_ChargeBeam) &&
      x32c_chargePhase != kCP_NotCharging) {
    UpdateChargeState(advDt, mgr);
  } else {
    x340_chargeBeamFactor -= advDt;
    if (x340_chargeBeamFactor < 0.f) {
      x340_chargeBeamFactor = 0.f;
    }
  }
#ifdef TARGET_PC
  {
    static float sShellFactor = 0.f;
    const bool charging =
        x32c_chargePhase >= kCP_ChargeRequested && x32c_chargePhase <= kCP_ComboFireDone;
    if (charging && x340_chargeBeamFactor >= kChargeFxStart) {
      sShellFactor += advDt / 1.45f;
      if (sShellFactor > 1.f) {
        sShellFactor = 1.f;
      }
    } else {
      sShellFactor -= advDt;
      if (sShellFactor < 0.f) {
        sShellFactor = 0.f;
      }
    }
    CCubeModel::PortSetChargeShell(sShellFactor);
  }
#endif

  UpdateAuxWeapons(advDt, beamTargetXf, mgr);
  DoUserAnimEvents(advDt, mgr);

  if (player.GetOrbitState() == CPlayer::kOS_OrbitObject && GetTargetId(mgr) != kInvalidUniqueId) {
    if (!x832_29_lockedOn && !x832_26_comboFiring && !IsWeaponStateSet(0x10)) {
      x832_29_lockedOn = true;
      x6a0_motionState.SetState(CMotionState::kMS_LockOn);
#ifdef TARGET_PC
      if (!mPortVrGrab)
#endif
      ReturnArmAndGunToDefault(mgr, true);
    }
  } else {
    CancelLockOn();
  }

  UpdateWeaponFire(advDt, playerState, mgr);
  UpdateGunIdle(x364_gunStrikeCoolTimer > 0.f, cameraBobT, advDt, mgr);
#ifdef TARGET_PC
  PortUpdateUnderWaterBubbles(advDt, mgr);
#endif

  if ((x2ec_lastFireButtonStates & 0x1) != 0) {
    x378_shotSmokeStartTimer = 0.f;
  } else if (x378_shotSmokeStartTimer < 2.f) {
    x378_shotSmokeStartTimer += advDt;
    if (x378_shotSmokeStartTimer > 1.f) {
      x30c_rapidFireShots = 0;
      x380_shotSmokeTimer = 0.f;
    }
  }

  if (x38c_muzzleEffectVisTimer > 0.f) {
    x38c_muzzleEffectVisTimer -= advDt;
  }

  if (x30c_rapidFireShots > 5 && x380_shotSmokeTimer < 2.f) {
    x380_shotSmokeTimer += advDt;
  }

  if (x384_gunStrikeDelayTimer > 0.f) {
    x384_gunStrikeDelayTimer -= advDt;
  }

  if (x364_gunStrikeCoolTimer > 0.f) {
    x2f4_fireButtonStates = 0;
    x364_gunStrikeCoolTimer -= advDt;
  }

  if (isUnmorphed && IsWeaponStateSet(0x4)) {
    x3a0_missileExitTimer -= advDt;
    if (x3a0_missileExitTimer < 0.f) {
      x3a0_missileExitTimer = 0.f;
      ExitMissile();
    }
  }
}

void CPlayerGun::CancelMouseInput(CStateManager& mgr) {
  if (x2ec_lastFireButtonStates != 0 || x2f4_fireButtonStates != 0 ||
      x32c_chargePhase != kCP_NotCharging) {
    CancelFiring(mgr);
  }
  x2ec_lastFireButtonStates = x2f4_fireButtonStates = x2f0_pressedFireButtonStates = 0;
}

#ifdef TARGET_PC
namespace {
bool sPortAxisMask = false;
bool sPortAxisRawHeld = false;
}
#endif

void CPlayerGun::ProcessInput(const CFinalInput& input, CStateManager& mgr) {
  if (PortDebug::MouseAim() && PortDebug::MouseGameplayActive() &&
      (!PortDebug::MouseCaptured() || PortDebug::Visible() || !mgr.GetPlayer()->MouseControlsAllowed(mgr))) {
    CancelMouseInput(mgr);
    return;
  }
  const CPlayer* player = mgr.GetPlayer();
  const CPlayerState* cPlayerState = mgr.GetPlayerState();
  CPlayerState* playerState = const_cast< CPlayerState* >(cPlayerState);
  bool damageNotMorphed = false;
  if (x834_30_inBigStrike && player->GetMorphballTransitionState() != CPlayer::kMS_Morphed) {
    damageNotMorphed = true;
  }

  if (x832_24_coolingCharge || damageNotMorphed || IsWeaponStateSet(0x8)) {
#if VERSION >= VERSION_GM8P_00
    if (IsWeaponStateSet(0x8)) {
      x2f4_fireButtonStates = 0;
    }
#endif
    return;
  }

  if (cPlayerState->HasPowerUp(CPlayerState::kIT_ChargeBeam)) {
    if (!cPlayerState->ItemEnabled(CPlayerState::kIT_ChargeBeam)) {
      playerState->EnableItem(CPlayerState::kIT_ChargeBeam);
    }
  } else if (cPlayerState->ItemEnabled(CPlayerState::kIT_ChargeBeam)) {
    playerState->DisableItem(CPlayerState::kIT_ChargeBeam);
    ResetCharge(mgr, false);
  }

  switch (player->GetMorphballTransitionState()) {
  case CPlayer::kMS_Morphing:
  case CPlayer::kMS_Unmorphing:
    x2f4_fireButtonStates = 0;
    break;
  case CPlayer::kMS_Unmorphed:
    if (!IsWeaponStateSet(0x10)) {
      HandleWeaponChange(input, mgr);
    }
#ifdef TARGET_PC
    if (!x835_25_inPhazonBeam && !cPlayerState->HasPowerUp(mBeamArr[x310_currentBeam])) {
      if (!IsWeaponStateSet(0x8) && !IsWeaponStateSet(0x10)) {
        PortSwitchToOwnedBeam(mgr);
      }
      x2f4_fireButtonStates =
          ControlMapper::GetDigitalInput(ControlMapper::kC_MissileOrPowerBomb, input) ? 2 : 0;
      break;
    }
#endif
  case CPlayer::kMS_Morphed:
    x2f4_fireButtonStates =
        ControlMapper::GetDigitalInput(ControlMapper::kC_FireOrBomb, input) ? 1 : 0;
    x2f4_fireButtonStates |=
        ControlMapper::GetDigitalInput(ControlMapper::kC_MissileOrPowerBomb, input) ? 2 : 0;
    break;
  }
#ifdef TARGET_PC
  if (mPortShieldUp && player->GetMorphballTransitionState() == CPlayer::kMS_Unmorphed) {
    if (mPortShieldKeepCharge && (x2f4_fireButtonStates & 0x1) != 0) {
      x2f4_fireButtonStates = 0x1;
    } else {
      mPortShieldKeepCharge = false;
      x2f4_fireButtonStates = 0;
    }
  }
  sPortAxisRawHeld = (x2f4_fireButtonStates & 0x1) != 0;
  if (sPortAxisMask) {
    x2f4_fireButtonStates &= ~0x1u;
  }
#endif
}

#ifdef TARGET_PC
float CPlayerGun::PortBeamSwitchScale() const {
  return IsWeaponStateSet(0x8) ? float(PortDebug::BeamSwitchSpeed()) / 100.f : 1.f;
}

void CPlayerGun::PortSwitchToOwnedBeam(CStateManager& mgr) {
  const CPlayerState& playerState = *mgr.GetPlayerState();
  int beam = -1;
  for (int i = 0; i < 4 && beam < 0; ++i) {
    if (playerState.HasPowerUp(mBeamArr[i])) {
      beam = i;
    }
  }
  if (beam < 0 || beam == x310_currentBeam) {
    return;
  }
  x314_nextBeam = static_cast< CPlayerState::EBeamId >(beam);
  SetStateFlags(0);
  EnableWeaponState(0x8);
  PlayAnim(NWeaponTypes::kGAT_FromBeam, false);
  if (x833_31_inFreeLook || x744_auxWeapon->IsComboFxActive(mgr) || x832_26_comboFiring) {
    x832_30_requestReturnToDefault = true;
    x740_grappleArm->EnterIdle(mgr);
  }
  x72c_currentBeam->EnableSecondaryFx(CGunWeapon::kSFT_None);
  x338_nextState = kNS_ChangeWeapon;
  x2e4_invalidSfx.Clear();
}
#endif

void CPlayerGun::ProcessChargeState(int releasedStates, int pressedStates, CStateManager& mgr,
                                    float dt) {
  if ((releasedStates & 0x1) != 0) {
    ResetCharged(dt, mgr);
    return;
  }
  if ((pressedStates & 0x1) != 0) {
    if (x32c_chargePhase == kCP_NotCharging && (pressedStates & 0x1) != 0 &&
        x348_chargeCooldownTimer == 0.f && x832_28_readyForShot == 1) {
      UpdateNormalShotCycle(dt, mgr);
      x32c_chargePhase = kCP_ChargeRequested;
#ifdef TARGET_PC
      PortStartRapidCharge();
#endif
    }
  } else {
    const CPlayerState* state = mgr.GetPlayerState();
    if (state->HasPowerUp(CPlayerState::kIT_Missiles) && (pressedStates & 0x2) != 0) {
      if (x32c_chargePhase >= kCP_FxGrown) {
        if (state->HasPowerUp(mBeamComboArr[size_t(x310_currentBeam)]))
          ActivateCombo(mgr);
#ifdef TARGET_PC
        else if (x32c_chargePhase == kCP_FxGrown && PortVr::VrAutofireBound())
          PortMissileOverCharge(dt, mgr);
#endif
      } else if (x32c_chargePhase == kCP_NotCharging) {
        FireSecondary(dt, mgr);
      }
#ifdef TARGET_PC
      else if (PortVr::VrAutofireBound()) {
        PortMissileOverCharge(dt, mgr);
      }
#endif
    }
  }
}

#ifdef TARGET_PC
void CPlayerGun::PortMissileOverCharge(float dt, CStateManager& mgr) {
  CancelCharge(mgr, false);
  StopChargeSound(mgr);
  x32c_chargePhase = kCP_NotCharging;
  x340_chargeBeamFactor = 0.f;
  mPortChargeLatch = true;
  FireSecondary(dt, mgr);
  PortLog::Write("[vr] missile over the charge\n");
}
#endif

void CPlayerGun::ResetNormal(CStateManager& mgr) {
  Reset(mgr, false);
  x832_28_readyForShot = false;
}

void CPlayerGun::ResetCharged(float dt, CStateManager& mgr) {
  if (x832_26_comboFiring == true) {
    return;
  }

#ifdef TARGET_PC
  const bool powerRapidCharge = NPortPowerChargeRelease::IsScopedRapidCharge(
      mPortRapidCharge, x310_currentBeam == CPlayerState::kBI_Power);
#else
  const bool powerRapidCharge = false;
#endif
  if (NPortPowerChargeRelease::IsChargedRelease(
          x32c_chargePhase, kCP_FxGrowing, kCP_AnimAndSfx, x832_27_chargeAnimStarted,
          powerRapidCharge)) {
    x833_30_canShowAuxMuzzleEffect = false;
    UpdateNormalShotCycle(dt, mgr);
    x832_24_coolingCharge = true;
    CancelCharge(mgr, true);
  } else if (x32c_chargePhase != kCP_NotCharging) {
    x320_currentAuxBeam = x310_currentBeam;
    x833_30_canShowAuxMuzzleEffect = true;
    x32c_chargePhase = kCP_ChargeDone;
  }
  StopChargeSound(mgr);
}

void CPlayerGun::ProcessNormalState(int releasedStates, int pressedStates, CStateManager& mgr,
                                    float dt) {
  if ((releasedStates & 0x1) != 0) {
#ifdef TARGET_PC
    mPortRapidCharge = false;
#endif
    ResetNormal(mgr);
    return;
  }

  if ((pressedStates & 0x1) != 0 && x348_chargeCooldownTimer == 0.f &&
      x832_28_readyForShot == true) {
    UpdateNormalShotCycle(dt, mgr);
#ifdef TARGET_PC
    PortStartRapidCharge();
#endif
    return;
  }
#ifdef TARGET_PC
  if ((x2ec_lastFireButtonStates & 0x1) != 0 && mPortRapidCharge &&
      !PortRapidChargeShot(dt, mgr))
    mPortRapidCharge = false;
#endif
  if ((pressedStates & 0x2) != 0) {
    FireSecondary(dt, mgr);
  }
}

bool CPlayerGun::ExitMissile() {
  if (!IsWeaponStateSet(0x1)) {
    if (!IsWeaponStateSet(0x10) && x338_nextState != kNS_ExitMissile) {
      x338_nextState = kNS_ExitMissile;
      PlayAnim(NWeaponTypes::kGAT_FromMissile, false);
    }
    return false;
  }
  return true;
}

#ifdef TARGET_PC
void CPlayerGun::PortFireStackedBeams(float dt, CStateManager& mgr, const CTransform4f& xf,
                                      uint targetHoming) {
  const bool enabled = PortDebug::StackBeams() && !x833_28_phazonBeamActive;
  if (!enabled) {
    PortReleaseStackedBeams();
    return;
  }
  const CPlayerState& playerState = *mgr.GetPlayerState();
  for (int i = 0; i < 4; ++i) {
    CGunWeapon* beam = x760_selectableBeams[i];
    if (i == x310_currentBeam || beam == nullptr || beam == x72c_currentBeam ||
        !playerState.HasPowerUp(mBeamArr[i])) {
      continue;
    }
    if (mgr.GetObjectListById(kOL_All).size() > kMaxObjects - 48) {
      break;
    }
    beam->PortLockStackTokens();
    beam->PortFireStackedProjectile(
        x834_27_underwater, dt, CPlayerState::EChargeStage(x330_chargeState), xf, mgr,
        static_cast< const TUniqueId& >(targetHoming ? PortHomingTargetId(mgr) : kInvalidUniqueId),
        x340_chargeBeamFactor, x340_chargeBeamFactor);
  }
}

void CPlayerGun::PortReleaseStackedBeams() {
  for (int i = 0; i < 4; ++i) {
    if (x760_selectableBeams[i] != nullptr) {
      x760_selectableBeams[i]->PortUnlockStackTokens();
    }
  }
}
#endif

#ifdef TARGET_PC
namespace {
struct PortMetroidShotTune {
  bool on;
  float tapSize, holdMax, twoHand, gap, twoHandGap, tapCharge;
};
PortMetroidShotTune PortMetroidShotTuneNow();
bool sPortMetroidPhazon = false;
struct PortTapAutofireTune {
  bool on;
  int taps;
  float gap;
  float start;
  float ramp;
};
PortTapAutofireTune PortTapAutofireTuneNow();
int sPortTapCount = 0;
float sPortTapClock = 0.f;
float sPortTapLastPress = -10.f;
bool sPortTapAuto = false;
float sPortTapAutoTime = 0.f;
int sPortTapAutoShots = 0;
struct PortTriggerAxisTune {
  bool on;
  float press, autoFrom, autoFull, slow, chargeAt, chargeRelease, rearm, twoHand, swordBigAt;
};
PortTriggerAxisTune PortTriggerAxisTuneNow();
int sPortAxisZone = -1;
bool sPortAxisSword = false;
bool sPortAxisNormal = false;
float sPortAxisSpent = 0.f;
float sPortAxisTime = 0.f;
float sPortAxisPeak = 0.f;
int sPortAxisShots = 0;
}
#endif

void CPlayerGun::UpdateNormalShotCycle(float dt, CStateManager& mgr) {
  if (!ExitMissile() || mgr.GetCameraManager()->IsInCinematicCamera()) {
    return;
  }
#ifdef TARGET_PC
  const PortMetroidShotTune tune = PortMetroidShotTuneNow();
  const bool portMetroid = tune.on && mgr.GetPlayerState()->PortMetroidForm() && !x833_28_phazonBeamActive;
  const bool portBigShots = mPortVrGrab || (sPortAxisSword && sPortAxisZone == 2);
  CPlayerState::EChargeStage portStage = CPlayerState::EChargeStage(x330_chargeState);
  float portCharge = x340_chargeBeamFactor;
  const float portFactorWas = x72c_currentBeam->PortTwoHandFactor();
  if (portMetroid) {
    const bool release = x330_chargeState != kCS_Normal;
    if (!release) {
      const float gap = portBigShots ? tune.twoHandGap : tune.gap;
      if (mPortMaceClock >= mPortMetroidShotAt && mPortMaceClock - mPortMetroidShotAt < gap) {
        return;
      }
    }
    mPortMetroidShotAt = mPortMaceClock;
    portStage = CPlayerState::kCS_Charged;
    float factor = 1.f;
    if (portBigShots) {
      portCharge = 1.f;
      factor = tune.twoHand;
    } else if (release) {
      const float c = portCharge < 0.f ? 0.f : (portCharge > 1.f ? 1.f : portCharge);
      factor = 1.f + (tune.holdMax - 1.f) * c;
    } else {
      portCharge = tune.tapCharge;
      factor = tune.tapSize;
    }
    x72c_currentBeam->PortSetTwoHandFactor(factor);
  }
#endif
  bool showChargeFx = x833_28_phazonBeamActive;
  if (!x833_28_phazonBeamActive && x310_currentBeam == CPlayerState::kBI_Plasma) {
    showChargeFx = true;
  }
  const uchar hideChargeEffect = showChargeFx && x32c_chargePhase == kCP_NotCharging;
  x832_25_chargeEffectVisible = !hideChargeEffect;
  x30c_rapidFireShots += 1;

#ifdef TARGET_PC
  const uint targetHoming = x72c_currentBeam->GetVelocityInfo().GetTargetHoming(int(portStage));
#else
  const uint targetHoming =
      x72c_currentBeam->GetVelocityInfo().GetTargetHoming(int(x330_chargeState));
#endif

  CTransform4f xf(x833_29_pointBlankWorldSurface ? x448_elbowWorldXf
                                                 : GetGunMotionTransform() * x418_beamLocalXf);
  if (!x833_29_pointBlankWorldSurface && x364_gunStrikeCoolTimer <= 0.f) {
    const CVector3f pos = xf.GetTranslation();
    xf = x478_assistAimXf;
    xf.SetTranslation(pos);
  }
#ifdef TARGET_PC
  if (!x833_29_pointBlankWorldSurface || PortThirdPerson::Active()) {
    PortShotFromDrawnMuzzle(mgr, xf);
  }
#endif

  xf.AddTranslation(mgr.GetCameraManager()->GetGlobalCameraTranslation(mgr));
  x38c_muzzleEffectVisTimer = 0.0625f;

#ifdef MP_ENABLE_SMOKE_DRIVER
  PortSmokeMouseShot(x330_chargeState == kCS_Charged, false);
#endif
#ifdef TARGET_PC
  if (portStage != CPlayerState::kCS_Normal) {
    PortStartFlash(3 + int(x310_currentBeam));
  }
  x72c_currentBeam->Fire(x834_27_underwater, dt, portStage, xf, mgr,
                         static_cast< const TUniqueId& >(targetHoming ? PortHomingTargetId(mgr) : kInvalidUniqueId),
                         portCharge, portCharge);
  if (portMetroid) {
    x72c_currentBeam->PortSetTwoHandFactor(portFactorWas);
  }
#else
  x72c_currentBeam->Fire(
      x834_27_underwater, dt, CPlayerState::EChargeStage(x330_chargeState), xf, mgr,
      static_cast< const TUniqueId& >(targetHoming ? GetTargetId(mgr) : kInvalidUniqueId),
      x340_chargeBeamFactor, x340_chargeBeamFactor);
#endif
#ifdef TARGET_PC
  PortFireStackedBeams(dt, mgr, xf, targetHoming);
  PortCannonFxShot(portStage == CPlayerState::kCS_Charged);
#endif

  mgr.InformListeners(GetGunMotionTransform().GetTranslation(), kLNT_PlayerFire);
}

void CPlayerGun::FireSecondary(float dt, CStateManager& mgr) {
  if (mgr.GetCameraManager()->IsInCinematicCamera()) {
    return;
  }

  CPlayerState* playerState = mgr.PlayerState();
#ifdef TARGET_PC
  const bool phazonBlocks = x835_25_inPhazonBeam && !(mPortPhazonCheat && int(x318_comboAmmoIdx) == 1 &&
                                                      !x832_26_comboFiring);
#else
  const bool phazonBlocks = x835_25_inPhazonBeam;
#endif
  if (phazonBlocks || int(x318_comboAmmoIdx) == 0 ||
      playerState->HasPowerUp(skItemArr[x318_comboAmmoIdx]) != true || !IsWeaponStateSet(0x4)) {
    NWeaponTypes::play_sfx(SFXsam_b_malfxn_00, x834_27_underwater, false, 0x4a);
    return;
  }

  bool fired = false;
  switch (x318_comboAmmoIdx) {
  case 1: {
#ifdef TARGET_PC
    x300_remainingMissiles = playerState->PortUsableAmount(CPlayerState::kIT_Missiles);
#else
    x300_remainingMissiles = playerState->GetItemAmount(CPlayerState::kIT_Missiles);
#endif
    if (mgr.GetWeaponIdCount(x538_playerId, kWT_Missile) < 3 && int(x300_remainingMissiles) != 0) {
      playerState->DecrPickUp(CPlayerState::kIT_Missiles,
                              x832_26_comboFiring ? playerState->GetMissileCostForAltAttack() : 1);
      fired = true;
    }

    if (int(x300_remainingMissiles) > 5) {
      x300_remainingMissiles = 5;
    } else {
      x300_remainingMissiles -= 1;
    }
    break;
  }
  default:
    break;
  }

  if (fired) {
#ifdef TARGET_PC
    PortCannonFxMissile();
    TUniqueId targetId = PortHomingTargetId(mgr);
#else
    TUniqueId targetId = GetTargetId(mgr);
#endif
    if (x832_26_comboFiring && targetId == kInvalidUniqueId &&
#ifdef TARGET_PC
        !PortShotOffLock(mgr) &&
#endif
        x310_currentBeam == CPlayerState::kBI_Wave) {
      targetId = mgr.GetPlayer()->GetAimTargetId();
    }

    CTransform4f xf(x833_29_pointBlankWorldSurface ? x448_elbowWorldXf
                                                   : GetGunMotionTransform() * x418_beamLocalXf);
    if (!x833_29_pointBlankWorldSurface && x364_gunStrikeCoolTimer <= 0.f) {
      const CVector3f pos = xf.GetTranslation();
      xf = x478_assistAimXf;
      xf.SetTranslation(pos);
    }
#ifdef TARGET_PC
    if (!x833_29_pointBlankWorldSurface || PortThirdPerson::Active()) {
      PortShotFromDrawnMuzzle(mgr, xf);
    }
#endif

    xf.AddTranslation(mgr.GetCameraManager()->GetGlobalCameraTranslation(mgr));
#ifdef MP_ENABLE_SMOKE_DRIVER
    PortSmokeMouseShot(x330_chargeState == kCS_Charged, true);
#endif
#ifdef TARGET_PC
    if (x330_chargeState != kCS_Charged) {
      PortStartFlash(0);
    } else if (x310_currentBeam == CPlayerState::kBI_Power) {
      PortStartFlash(1);
    } else if (x310_currentBeam == CPlayerState::kBI_Ice) {
      PortStartFlash(2);
    }
#endif
    x744_auxWeapon->Fire(dt, x834_27_underwater, CPlayerState::EBeamId(x310_currentBeam),
                         CPlayerState::EChargeStage(x330_chargeState), xf, mgr,
                         x72c_currentBeam->GetType(), targetId);

    mgr.InformListeners(GetGunMotionTransform().GetTranslation(), kLNT_PlayerFire);

    x3a0_missileExitTimer = 7.f;
    if (x832_26_comboFiring != true) {
      PlayAnim(NWeaponTypes::kGAT_MissileShoot, false);
      x338_nextState = int(x300_remainingMissiles) > 0 ? kNS_MissileReload : kNS_MissileShotDone;
      DisableWeaponState(0x4);
    }
  } else {
    NWeaponTypes::play_sfx(mItemEmptySound[x318_comboAmmoIdx], x834_27_underwater, false, 0x4a);
  }
}

void CPlayerGun::DropBomb(CPlayerGun::EBWeapon weapon, CStateManager& mgr) {
  const float ballHalfExtent = gpTweakPlayer->GetPlayerBallHalfExtent();

  switch (weapon) {
  case kBW_Bomb: {
    if (x32c_chargePhase != kCP_NotCharging) {
      x32c_chargePhase = kCP_ChargeDone;
      break;
    }

    if (x308_bombCount <= 0) {
      break;
    }

    CBomb* const bomb = rs_new CBomb(x784_bombEffects[weapon][0], x784_bombEffects[weapon][1],
                                     mgr.AllocateUniqueId(), mgr.GetPlayer()->GetCurrentAreaId(),
                                     x538_playerId, x354_bombFuseTime,
                                     CTransform4f::Translate(mgr.GetPlayer()->GetTranslation() +
                                                             CVector3f(0.f, 0.f, ballHalfExtent)),
                                     gpTweakPlayerGun->GetBombInfo());
    if (x784_bombEffects[weapon].size() > 2) {
      bomb->SetAttractEffect(x784_bombEffects[weapon][2]);
    }
    mgr.AddObject(*bomb);

    if (x308_bombCount == 3) {
      x35c_bombTime = x358_bombDropDelayTime;
    }

    --x308_bombCount;

    const TUniqueId platformId = mgr.GetPlayer()->GetRidingPlatformId();
    if (CEntity* ent = mgr.ObjectById(platformId)) {
      if (CScriptPlatform* plat = TCastToPtr< CScriptPlatform >(ent)) {
        plat->AddSlave(bomb->GetUniqueId(), mgr);
      }
    }
    break;
  }
  case kBW_PowerBomb:
    mgr.PlayerState()->DecrPickUp(CPlayerState::kIT_PowerBombs, 1);
    x53a_powerBomb = DropPowerBomb(mgr);
    break;
  default:
    break;
  }
}

void CPlayerGun::ActivateCombo(CStateManager& mgr) {
  if (x832_26_comboFiring == true) {
    return;
  }

  CPlayerState& playerState = *mgr.PlayerState();
  const int altCost = playerState.GetMissileCostForAltAttack();
#ifdef TARGET_PC
  if (playerState.PortUsableAmount(skItemArr[x318_comboAmmoIdx]) >= altCost) {
#else
  if (playerState.GetItemAmount(skItemArr[x318_comboAmmoIdx]) >= altCost) {
#endif
    bool canFire = true;
    if (x310_currentBeam == CPlayerState::kBI_Plasma) {
      canFire = !x834_27_underwater;
    }

    if (canFire) {
      x832_26_comboFiring = true;

      TCachedToken< CGenDescription >& cachedXferEffect = x72c_currentBeam->x160_xferEffect;
      if (cachedXferEffect.TryCache()) {
        x77c_comboXferGen = rs_new CElementGen(cachedXferEffect);
#ifdef TARGET_PC
        x77c_comboXferGen->PortSetBeamTint(x72c_currentBeam->PortBeamId());
#endif
        x77c_comboXferGen->SetGlobalScale(kScaleVector);
      }

      x72c_currentBeam->x218_25_enableCharge = true;
      StopChargeSound(mgr);
      NWeaponTypes::play_sfx(SFXsam_a_combochg_00, x834_27_underwater, false, 0x4a);
      x32c_chargePhase = kCP_ComboXfer;
    }
  } else {
    NWeaponTypes::play_sfx(SFXsam_b_malfxn_00, x834_27_underwater, false, 0x4a);
  }
}

void CPlayerGun::EnableChargeFx(CPlayerState::EChargeStage, CStateManager& mgr) {
  x72c_currentBeam->ActivateCharge(true, false);
  SetGunLightActive(true, mgr);
  x72c_currentBeam->EnableSecondaryFx(CGunWeapon::kSFT_Charge);
  StopContinuousBeam(mgr, false);

  switch (x310_currentBeam) {
  case CPlayerState::kBI_Power:
  case CPlayerState::kBI_Plasma:
    x832_25_chargeEffectVisible = true;
    break;
  default:
    break;
  }

  EnableWeaponState(0x7);
  x318_comboAmmoIdx = 1;
  x338_nextState = kNS_StatusQuo;
  x833_30_canShowAuxMuzzleEffect = true;

  x800_auxMuzzleGenerators[x320_currentAuxBeam] =
      rs_new CElementGen(x7c0_auxMuzzleEffects[x320_currentAuxBeam]);
  x800_auxMuzzleGenerators[x320_currentAuxBeam]->SetParticleEmission(true);
#ifdef TARGET_PC
  x800_auxMuzzleGenerators[x320_currentAuxBeam]->PortSetBeamTint(x320_currentAuxBeam);
#endif
}

#ifdef TARGET_PC
void CPlayerGun::PortStartRapidCharge() {
  mPortRapidCharge = PortDebug::RapidCharge();
  mPortRapidShots = 0;
  mPortRapidTimer = 0.f;
}

bool CPlayerGun::PortRapidChargeShot(float dt, CStateManager& mgr) {
  const SPortRapidCharge* beam = mPortRapidCharge ? PortRapidChargeFor(x310_currentBeam) : nullptr;
  if (beam == nullptr || mPortRapidShots >= beam->shots) {
    return false;
  }
  if (IsWeaponStateSet(0x8)) {
    return true;
  }
  mPortRapidTimer += dt;
  if (mPortRapidTimer < float(beam->shotFrames[mPortRapidShots]) / 60.f) {
    return true;
  }
  mPortRapidTimer = 0.f;
  ++mPortRapidShots;
  UpdateNormalShotCycle(dt, mgr);
  return mPortRapidShots < beam->shots;
}
#endif

void CPlayerGun::UpdateChargeState(float dt, CStateManager& mgr) {
  float animStart = kTractorBeamFactor;
  float fxStart = kChargeFxStart;
  float chargeSpeed = kChargeSpeed;
#ifdef TARGET_PC
  const bool powerRapidCharge = NPortPowerChargeRelease::IsScopedRapidCharge(
      mPortRapidCharge, x310_currentBeam == CPlayerState::kBI_Power);
  if (const SPortRapidCharge* beam = mPortRapidCharge ? PortRapidChargeFor(x310_currentBeam) : nullptr) {
    animStart = float(beam->triggered) / float(beam->full);
    fxStart = float(beam->warmUp) / float(beam->full);
    chargeSpeed = 60.f / float(beam->full);
  }
#else
  const bool powerRapidCharge = false;
#endif
#ifdef TARGET_PC
  chargeSpeed *= gPortChargeSpeed;
  if (sPortRemasteredGun && x834_24_charging && x830_chargeRumbleHandle == -1 &&
      x340_chargeBeamFactor > fxStart) {
    x830_chargeRumbleHandle = mgr.GetRumbleManager()->Rumble(mgr, kRFX_PlayerGunCharge, 1.f, kRP_Three);
  }
#endif
  switch (x32c_chargePhase) {
  case kCP_ChargeRequested:
#ifdef TARGET_PC
    if (!mPortBigChargePending && !mPortBigCharge && PortRapidChargeShot(dt, mgr)) {
      x340_chargeBeamFactor = 0.f;
      PortGenerateUnderWaterBubbles(mgr);
      return;
    }
#endif
    x340_chargeBeamFactor = 0.f;
    x330_chargeState = kCS_Normal;
    x832_27_chargeAnimStarted = false;
    x834_24_charging = true;
    x32c_chargePhase = kCP_AnimAndSfx;
    break;
  case kCP_AnimAndSfx:
    if (x832_27_chargeAnimStarted != true) {
      if (x340_chargeBeamFactor > kChargeStart && x832_25_chargeEffectVisible) {
        x832_25_chargeEffectVisible = false;
      }
      if (x340_chargeBeamFactor > animStart) {
        PlayAnim(NWeaponTypes::kGAT_ChargeUp, false);
        if (!x2e0_chargeSfx) {
          x2e0_chargeSfx = NWeaponTypes::play_sfx(sBeamChargeUpSound[x310_currentBeam],
                                                  x834_27_underwater, true, 0x4a);
        }
        if (x830_chargeRumbleHandle == -1 && !sPortRemasteredGun) {
          x830_chargeRumbleHandle =
              mgr.GetRumbleManager()->Rumble(mgr, kRFX_PlayerGunCharge, 1.f, kRP_Three);
        }
        x832_27_chargeAnimStarted = true;
        x330_chargeState = NPortPowerChargeRelease::ChargeStageAtAnimationStart(
            x330_chargeState, kCS_Charged, powerRapidCharge, x832_27_chargeAnimStarted);
      }
    } else if (x340_chargeBeamFactor >= fxStart && !IsWeaponStateSet(0x8)) {
      x832_25_chargeEffectVisible = true;
      x832_27_chargeAnimStarted = false;
      x32c_chargePhase = kCP_FxGrowing;
      x330_chargeState = kCS_Charged;
      EnableChargeFx(CPlayerState::kCS_Charged, mgr);
      PlayAnim(NWeaponTypes::kGAT_ChargeLoop, true);
    }
    break;
  case kCP_FxGrowing:
    if (x340_chargeBeamFactor >= 1.f) {
      x32c_chargePhase = kCP_FxGrown;
    }
    break;
  case kCP_ComboXfer:
    if (x344_comboXferTimer >= 1.f) {
      x32c_chargePhase = kCP_ComboXferDone;
      x832_25_chargeEffectVisible = false;
    }
    break;
  case kCP_ComboXferDone:
    x32c_chargePhase = kCP_ComboFire;
    x348_chargeCooldownTimer = 0.f;
    break;
  case kCP_ComboFire:
    x740_grappleArm->EnterComboFire(int(x310_currentBeam), mgr);
    x73c_gunMotion->PlayPasAnim(SamusGun::kAS_ComboFire, mgr, 0.f, false);
    x72c_currentBeam->PlayPasAnim(SamusGun::kAS_ComboFire, mgr, 0.f);
    x833_31_inFreeLook = false;
    x32c_chargePhase = kCP_ComboFireDone;
    break;
  case kCP_ChargeCooldown:
    if (!IsWeaponStateSet(0x10)) {
      x348_chargeCooldownTimer += dt;
      if (x348_chargeCooldownTimer >= 0.3f && x72c_currentBeam->IsChargeAnimOver()) {
        x32c_chargePhase = kCP_ChargeDone;
      }
    } else {
      x832_24_coolingCharge = false;
    }
    break;
  case kCP_ChargeDone:
    ResetCharge(mgr, false);
    Reset(mgr, false);
    break;
  default:
    break;
  }

  if (x2e0_chargeSfx) {
    CSfxManager::PitchBend(x2e0_chargeSfx, x834_27_underwater ? 0 : 0x2000);
  }

  if (x32c_chargePhase > kCP_NotCharging && x32c_chargePhase < kCP_FxGrown) {
    x340_chargeBeamFactor += chargeSpeed * dt;
    if (x340_chargeBeamFactor > 1.f) {
      x340_chargeBeamFactor = 1.f;
    }
  }
#ifdef TARGET_PC
  if (x834_24_charging) {
    PortGenerateUnderWaterBubbles(mgr);
  }
#endif
}

void CPlayerGun::Reset(CStateManager& mgr, bool b1) {
  x72c_currentBeam->Reset(mgr);
  x832_25_chargeEffectVisible = false;
  x832_24_coolingCharge = false;
  x833_26_ = false;
  x348_chargeCooldownTimer = 0.f;
  SetGunLightActive(false, mgr);
  if (!IsWeaponStateSet(0x10)) {
    if (!b1 && !IsWeaponStateSet(0x2)) {
      ResetToBeam();
    }
  } else {
    DisableWeaponState(0x7);
  }
}

void CPlayerGun::ResetCharge(CStateManager& mgr, bool resetBeam) {
  if (x32c_chargePhase != kCP_NotCharging) {
#if VERSION >= VERSION_GM8P_00
    x72c_currentBeam->ActivateCharge(false, false);
    SetGunLightActive(false, mgr);
#endif
    StopChargeSound(mgr);
  }

  if (!IsWeaponStateSet(0x8) && !IsWeaponStateSet(0x10)) {
    bool doResetBeam =
        mgr.GetPlayer()->GetMorphballTransitionState() == CPlayer::kMS_Morphed || resetBeam;
    if (x832_27_chargeAnimStarted || doResetBeam)
      PlayAnim(NWeaponTypes::kGAT_BasePosition, false);
    if (doResetBeam)
      x72c_currentBeam->EnableSecondaryFx(CGunWeapon::kSFT_None);
    if (!IsWeaponStateSet(0x2) || x330_chargeState != kCS_Normal) {
      ResetToBeam();
    }
  }

  x32c_chargePhase = kCP_NotCharging;
  x330_chargeState = kCS_Normal;
  x320_currentAuxBeam = x310_currentBeam;
  x833_30_canShowAuxMuzzleEffect = true;
  x832_27_chargeAnimStarted = false;
  x832_26_comboFiring = false;
  x344_comboXferTimer = 0.f;
}

#define SFXwpn_morph_out_wipe 1774
#define SFXwpn_morph_in_wipe_done 1775

void CPlayerGun::ResetBeamParams(CStateManager& mgr, const CPlayerState& playerState,
                                 bool playSelectionSfx) {
  StopContinuousBeam(mgr, true);
  if (playerState.ItemEnabled(CPlayerState::kIT_ChargeBeam)) {
    ResetCharge(mgr, false);
  }
  const CAnimPlaybackParms parms(mHandAnimId[size_t(x314_nextBeam)], -1, 1.f, true);
  x6e0_rightHandModel.AnimationData()->SetAnimation(parms, false);
  Reset(mgr, false);
  if (playSelectionSfx) {
    CSfxManager::SfxStart(SFXwpn_morph_out_wipe, 0x7f, 0x40, true, CSfxManager::kMaxPriority, false,
                          CSfxManager::kAllAreas);
  }
  x2ec_lastFireButtonStates &= ~0x1;
  x320_currentAuxBeam = x310_currentBeam;
  x833_30_canShowAuxMuzzleEffect = true;
}

void CPlayerGun::ChangeWeapon(const CPlayerState& playerState, CStateManager& mgr) {
  if (x730_outgoingBeam != nullptr && x730_outgoingBeam != x72c_currentBeam)
    x730_outgoingBeam->Unload(mgr);

  x734_loadingBeam = x760_selectableBeams[x314_nextBeam];
  if (x734_loadingBeam != nullptr && x734_loadingBeam != x72c_currentBeam) {
    x734_loadingBeam->Load(mgr, false);
    x744_auxWeapon->Load(x314_nextBeam, mgr);
  }

  x72c_currentBeam->EnableFx(false);
  x834_28_requestImmediateRecharge = x32c_chargePhase != kCP_NotCharging;
  ResetBeamParams(mgr, playerState, true);
  x678_morph.StartWipe(CGunMorph::kD_In);
}

void CPlayerGun::PortForcePhazonBeam(const bool on) {
  x835_24_canFirePhazon = on;
  if (on) {
    x835_25_inPhazonBeam = true;
  }
}

#ifdef TARGET_PC
void CPlayerGun::PortApplyPhazonCheat(const CFinalInput& input, CStateManager& mgr) {
  if (!PortDebug::PhazonBeamCheat() && !sPortMetroidPhazon) {
    if (mPortPhazonCheat) {
      mPortPhazonCheat = false;
      mPortPhazonPendingBeam = -1;
      if (!x835_30_inPhazonPool) {
        x835_24_canFirePhazon = false;
      }
    }
    return;
  }
  mPortPhazonCheat = true;
  if (IsWeaponStateSet(0x8) || x835_30_inPhazonPool) {
    return;
  }

  if (x835_25_inPhazonBeam && x33c_phazonBeamState == kPBS_Active && mPortPhazonPendingBeam < 0) {
    const CPlayerState& playerState = *mgr.GetPlayerState();
    float maxInput = 0.f;
    for (int i = 1; i < 4; ++i) {
      if (playerState.HasPowerUp(mBeamArr[i])) {
        const float inputVal = ControlMapper::GetAnalogInput(mBeamCtrlCmd[i], input);
        if (inputVal > 0.65f && inputVal > maxInput) {
          maxInput = inputVal;
          mPortPhazonPendingBeam = i;
        }
      }
    }
  }

  const bool phazon = mPortPhazonPendingBeam < 0 && x310_currentBeam == CPlayerState::kBI_Power;
  x835_24_canFirePhazon = phazon;
  if (phazon) {
    x835_25_inPhazonBeam = true;
  }
}
#endif

void CPlayerGun::StartPhazonBeamTransition(bool active, CStateManager& mgr,
                                           CPlayerState& playerState) {
  if (x833_28_phazonBeamActive == active) {
    return;
  }

  x760_selectableBeams[x310_currentBeam]->Unload(mgr);
  x760_selectableBeams[x310_currentBeam] = active ? x75c_phazonBeam.get() : x738_nextBeam;
  ResetBeamParams(mgr, playerState, false);
  x72c_currentBeam = x760_selectableBeams[x310_currentBeam];
  x833_28_phazonBeamActive = active;
  SetPhazonBeamFeedback(active);
  x72c_currentBeam->x1bc_rainSplashGenerator = x748_rainSplashGenerator.get();
  x72c_currentBeam->EnableFx(true);
  x72c_currentBeam->x218_29_drawHologram = false;
  PlayAnim(NWeaponTypes::kGAT_ToBeam, false);
  if (x833_31_inFreeLook) {
    EnterFreeLook(mgr);
  } else if (x832_30_requestReturnToDefault) {
    ReturnArmAndGunToDefault(mgr, false);
  }
  x832_30_requestReturnToDefault = false;
}

void CPlayerGun::HandleWeaponChange(const CFinalInput& input, CStateManager& mgr) {
  x833_25_ = false;
  if (ControlMapper::GetPressInput(ControlMapper::kC_Morph, input)) {
    StopContinuousBeam(mgr, true);
  }
#ifdef TARGET_PC
  PortApplyPhazonCheat(input, mgr);
#endif
  if (!IsWeaponStateSet(0x8)) {
    if (!x835_25_inPhazonBeam) {
      HandleBeamChange(input, mgr);
    } else {
      HandlePhazonBeamChange(mgr);
    }
  }
}

void CPlayerGun::HandleBeamChange(const CFinalInput& input, CStateManager& mgr) {
  const CPlayerState& playerState = *mgr.GetPlayerState();
  float maxInput = 0.f;
  int beam = -1;

  for (int i = 0; i < 4; ++i) {
    if (playerState.HasPowerUp(mBeamArr[i])) {
      const float inputVal = ControlMapper::GetAnalogInput(mBeamCtrlCmd[i], input);
      if (inputVal > 0.65f && inputVal > maxInput) {
        maxInput = inputVal;
        beam = i;
      }
    }
  }

#ifdef TARGET_PC
  if (mPortPhazonPendingBeam >= 0) {
    beam = mPortPhazonPendingBeam;
    mPortPhazonPendingBeam = -1;
  }
#endif
  if (beam > -1) {
    x833_25_ = true;
    if (x310_currentBeam != beam && playerState.HasPowerUp(mBeamArr[beam])) {
      x314_nextBeam = static_cast< CPlayerState::EBeamId >(beam);

      uint stateFlags = 0;
      if (IsWeaponStateSet(0x10)) {
        stateFlags = 0x10;
      }
      SetStateFlags(0);
      EnableWeaponState(stateFlags | 0x8);
      PlayAnim(NWeaponTypes::kGAT_FromBeam, false);

      if (x833_31_inFreeLook || x744_auxWeapon->IsComboFxActive(mgr) || x832_26_comboFiring) {
        x832_30_requestReturnToDefault = true;
        x740_grappleArm->EnterIdle(mgr);
      }

      x72c_currentBeam->EnableSecondaryFx(CGunWeapon::kSFT_None);
      x338_nextState = kNS_ChangeWeapon;
      x2e4_invalidSfx.Clear();
    } else if (playerState.HasPowerUp(mBeamArr[beam])) {
      if (ExitMissile()) {
        if (!CSfxManager::IsPlaying(x2e4_invalidSfx)) {
          x2e4_invalidSfx =
              NWeaponTypes::play_sfx(SFXsam_a_mislemp_00, x834_27_underwater, false, 0x4a);
        }
      } else {
        x2e4_invalidSfx.Clear();
      }
    }
  }
}

void CPlayerGun::SetPhazonBeamMorph(bool intoPhazonBeam) {
  x39c_phazonMorphT = intoPhazonBeam ? 0.f : 1.f;
  const bool into = intoPhazonBeam;
  const int morphing = true;
  x835_27_intoPhazonBeam = into;
  x835_26_phazonBeamMorphing = morphing;
}

void CPlayerGun::HandlePhazonBeamChange(CStateManager& mgr) {
  bool inMorph = false;
  switch (x33c_phazonBeamState) {
  case kPBS_Inactive:
    SetPhazonBeamMorph(true);
    x338_nextState = kNS_EnterPhazonBeam;
    inMorph = true;
    break;
  case kPBS_Active:
    if (!x835_24_canFirePhazon) {
      SetPhazonBeamMorph(true);
      x338_nextState = kNS_ExitPhazonBeam;
      inMorph = true;
      CPhazonBeam* beam = x75c_phazonBeam.get();
      if (beam) {
        beam->mClipWipeActive = false;
        beam->mVeinsAlphaActive = true;
      }
    }
    break;
  default:
    break;
  }

  if (inMorph) {
    ResetBeamParams(mgr, *mgr.GetPlayerState(), true);
    SetStateFlags(0);
    EnableWeaponState(0x8);
    PlayAnim(NWeaponTypes::kGAT_FromBeam, false);
    if (x833_31_inFreeLook) {
      x832_30_requestReturnToDefault = true;
      x740_grappleArm->EnterIdle(mgr);
    }
    CancelCharge(mgr, false);
  }
}

void CPlayerGun::InitBeamData() {
  x760_selectableBeams[0] = x74c_powerBeam.get();
  x760_selectableBeams[1] = x750_iceBeam.get();
  x760_selectableBeams[2] = x754_waveBeam.get();
  x760_selectableBeams[3] = x758_plasmaBeam.get();
  x72c_currentBeam = x760_selectableBeams[0];
  x738_nextBeam = x72c_currentBeam;
  x774_holoTransitionGen->SetParticleEmission(true);
}

void CPlayerGun::InitBombData() {
  for (int i = 0; i < 2; ++i)
    x784_bombEffects.push_back(rstl::reserved_vector< TLockedToken< CGenDescription >, 3 >());

  TToken< CGenDescription > obj1 =
      gpSimplePool->GetObj(SObjectTag('PART', gpTweakGunRes->x28_bombSet));
  TToken< CGenDescription > obj2 =
      gpSimplePool->GetObj(SObjectTag('PART', gpTweakGunRes->x2c_bombExplode));
  TToken< CGenDescription > obj3 =
      gpSimplePool->GetObj(SObjectTag('PART', gpTweakGunRes->x30_powerBombExplode));

  x784_bombEffects[0].push_back(obj1);
  x784_bombEffects[0].push_back(obj2);
  x784_bombEffects[1].push_back(obj3);
  x784_bombEffects[1].push_back(obj3);

  const SObjectTag attractTag('PART', PortRemastered::SyntheticEffectId("bombattract"));
  const SObjectTag secondaryTag('PART', PortRemastered::SyntheticEffectId("powerbombsecondary"));
  if (gpResourceFactory->CanBuild(attractTag) && gpResourceFactory->CanBuild(secondaryTag)) {
    x784_bombEffects[0].push_back(gpSimplePool->GetObj(attractTag));
    x784_bombEffects[1].push_back(gpSimplePool->GetObj(secondaryTag));
  }
}

#ifdef TARGET_PC
void CPlayerGun::PortInitFlashes() {
  static const uint kIds[kPortFlashCount] = {
      PortRemastered::SyntheticEffectId("missilemuzzleflash"),
      PortRemastered::SyntheticEffectId("supermissilemuzzleflash"),
      PortRemastered::SyntheticEffectId("icecombomuzzleflash"),
      PortRemastered::SyntheticEffectId("powerchargemuzzleflash"),
      PortRemastered::SyntheticEffectId("icechargemuzzleflash"),
      PortRemastered::SyntheticEffectId("wavechargemuzzleflash"),
      PortRemastered::SyntheticEffectId("plasmachargemuzzleflash"),
      PortRemastered::SyntheticEffectId("phazonchargemuzzleflash"),
  };
  mPortBubbleGens.Clear();
  mPortBubbleToken = rstl::optional_object_null();
  const SObjectTag bubbleTag('PART', PortRemastered::SyntheticEffectId("underwaterbubblesweaponfire"));
  if (gpResourceFactory->CanBuild(bubbleTag)) {
    mPortBubbleToken = TLockedToken< CGenDescription >(gpSimplePool->GetObj(bubbleTag));
  }
  mPortFlashTokens = rstl::reserved_vector< TLockedToken< CGenDescription >, kPortFlashCount >();
  for (int i = 0; i < kPortFlashCount; ++i) {
    mPortFlashToken[i] = -1;
    const SObjectTag tag('PART', kIds[i]);
    if (gpResourceFactory->CanBuild(tag)) {
      mPortFlashToken[i] = int(mPortFlashTokens.size());
      mPortFlashTokens.push_back(gpSimplePool->GetObj(tag));
    }
  }
}

void CPlayerGun::PortStartFlash(int slot) {
  if (slot < 0 || slot >= kPortFlashCount || mPortFlashToken[slot] < 0) {
    return;
  }
  mPortFlashGens[slot].Start(mPortFlashTokens[mPortFlashToken[slot]], 2);
}

void CPlayerGun::PortUpdateFlashes(float dt, const CVector3f& scale) {
  for (int i = 0; i < kPortFlashCount; ++i) {
    mPortFlashGens[i].Update(dt, x418_beamLocalXf, scale);
  }
}

void CPlayerGun::PortRenderFlashes(int first, int end) const {
  static const int kBeam[kPortFlashCount] = {
      PortBeamColours::kNoTint, CPlayerState::kBI_Power, CPlayerState::kBI_Ice,
      CPlayerState::kBI_Power,  CPlayerState::kBI_Ice,   CPlayerState::kBI_Wave,
      CPlayerState::kBI_Plasma, CPlayerState::kBI_Phazon,
  };
  for (int i = first; i < end; ++i) {
    PortBeamColours::Scope beamScope(kBeam[i]);
    mPortFlashGens[i].Render();
  }
}

void CPlayerGun::PortRenderMuzzleFxAt(const CStateManager& mgr, const CTransform4f& muzzleXf) const {
  const CTransform4f gunXf = muzzleXf * x418_beamLocalXf.GetInverse();
  const CTransform4f oldViewMtx(CGraphics::GetViewMatrix());
  CGraphics::SetViewPointMatrix(gunXf.GetInverse() * oldViewMtx);
  gpRender->SetModelMatrix(CTransform4f::Identity());
  if (x32c_chargePhase >= kCP_FxGrown && x32c_chargePhase < kCP_ComboXfer) {
    x800_auxMuzzleGenerators[x320_currentAuxBeam]->Render();
  }
  if (x832_25_chargeEffectVisible &&
      (x38c_muzzleEffectVisTimer > 0.f || x32c_chargePhase > kCP_AnimAndSfx)) {
#ifdef TARGET_PC
    PortBeamColours::Scope beamScope(x72c_currentBeam->PortBeamId());
#endif
    x72c_currentBeam->DrawMuzzleFx(mgr);
  }
  PortRenderFlashes(0, kPortFirstChargeFlash);
  CGraphics::SetViewPointMatrix(oldViewMtx);
}

static bool PortShouldGenerateUnderWaterBubbles(const CPlayer& player, const CStateManager& mgr) {
  if (!player.IsInFluid()) {
    return false;
  }
  const CScriptWater* water = TCastToConstPtr< CScriptWater >(mgr.GetObjectById(player.InFluidId()));
  if (water == nullptr || water->GetFluidPlane().GetFluidType() != CFluidPlane::kFT_NormalWater) {
    return false;
  }
  const float surfaceZ = water->GetTriggerBoundsWR().GetMaxPoint().GetZ();
  float depth;
  if (player.GetMorphballTransitionState() == CPlayer::kMS_Morphed) {
    depth = surfaceZ - (player.GetBallPosition().GetZ() + player.GetMorphBall()->GetBallRadius());
  } else {
    depth = surfaceZ - mgr.GetCameraManager()->GetCurrentCameraTransform(mgr).GetTranslation().GetZ();
  }
  return depth >= 0.9f;
}

void CPlayerGun::PortGenerateUnderWaterBubbles(CStateManager& mgr) {
  if (!mPortBubbleToken || !PortShouldGenerateUnderWaterBubbles(*mgr.GetPlayer(), mgr)) {
    return;
  }
  mPortBubbleGens.StartOrResume(*mPortBubbleToken);
  const CTransform4f muzzleXf = x4a8_gunWorldXf * x418_beamLocalXf;
  mPortBubbleXf =
      CTransform4f::Translate(muzzleXf.GetTranslation() + muzzleXf.GetForward() * 0.55f);
  mPortBubbleTimer = 0.25f;
}

void CPlayerGun::PortUpdateUnderWaterBubbles(float dt, CStateManager& mgr) {
  mPortBubbleTimer = rstl::max_val(mPortBubbleTimer - dt, 0.f);
  if (!PortShouldGenerateUnderWaterBubbles(*mgr.GetPlayer(), mgr) || mPortBubbleTimer <= 0.f) {
    mPortBubbleGens.FadeActive();
  }
  mPortBubbleGens.Update(dt, mPortBubbleXf, CVector3f(1.f, 1.f, 1.f));
}
#endif

void CPlayerGun::InitMuzzleData() {
#ifdef TARGET_PC
  PortInitFlashes();
#endif
  for (int i = 0; i < 5; ++i) {
    x7c0_auxMuzzleEffects.push_back(gpSimplePool->GetObj(SObjectTag(
        'PART', gpTweakGunRes->GetAuxMuzzleResId(static_cast< CPlayerState::EBeamId >(i)))));
    CElementGen* gen = rs_new CElementGen(x7c0_auxMuzzleEffects[i]);
    gen->SetParticleEmission(false);
#ifdef TARGET_PC
    gen->PortSetBeamTint(i);
#endif
    x800_auxMuzzleGenerators.push_back(gen);
  }
}

void CPlayerGun::InitCTData() { x77c_comboXferGen = rstl::auto_ptr< CElementGen >(); }

float CPlayerGun::GetBeamVelocity() const {
  if (x72c_currentBeam->IsLoaded())
    return x72c_currentBeam->GetVelocityInfo().GetVelocity(int(x330_chargeState)).GetY();
  return 10.f;
}

TUniqueId CPlayerGun::GetTargetId(CStateManager& mgr) {
  TUniqueId ret = mgr.GetPlayer()->GetOrbitTargetId();
  if (x832_26_comboFiring && ret == kInvalidUniqueId && x310_currentBeam == CPlayerState::kBI_Wave)
    ret = mgr.GetPlayer()->GetOrbitNextTargetId();

  if (ret != kInvalidUniqueId) {
    CActor* act = TCastToPtr< CActor >(const_cast< CEntity* >(mgr.GetObjectById(ret)));
    if (act != nullptr) {
      const uchar hasTarget = act->GetMaterialList().HasMaterial(kMT_Target) ? 1 : 0;
      if (hasTarget != 1) {
        ret = kInvalidUniqueId;
      }
    }
  }

  return ret;
}

bool CPlayerGun::PortShotOffLock(CStateManager& mgr) const {
  return mPortPointerAimValid && mgr.GetPlayer()->GetOrbitTargetId() != kInvalidUniqueId;
}

TUniqueId CPlayerGun::PortHomingTargetId(CStateManager& mgr) {
  return PortShotOffLock(mgr) ? kInvalidUniqueId : GetTargetId(mgr);
}

CPlayerGun::CGunMorph::CGunMorph(float gunTransformTime, float holoHoldTime)
: x0_yLerp(0.f)
, x4_gunTransformTime(CMath::FastFSel(-gunTransformTime, 1.f, gunTransformTime))
, x8_remTime(0.f)
, xc_speed(0.1f)
, x10_holoHoldTime(fabs(holoHoldTime))
, x14_remHoldTime(2.f)
, x18_transitionFactor(1.f)
, x1c_dir(kD_Done)
, x20_gunState(kGS_OutWipeDone)
, x24_24_morphing(false)
, x24_25_weaponChanged(false) {}

void CPlayerGun::CGunMorph::StartWipe(CPlayerGun::CGunMorph::EDir dir) {
  x14_remHoldTime = x10_holoHoldTime;
  if (dir == kD_In && x20_gunState == kGS_InWipeDone)
    return;

  if (x1c_dir != dir && x20_gunState != kGS_OutWipe) {
    x8_remTime = x4_gunTransformTime;
    xc_speed = 1.f / x4_gunTransformTime;
  } else if (x20_gunState != kGS_InWipe) {
    x8_remTime = x4_gunTransformTime - x8_remTime;
  }

  x1c_dir = dir;
  x20_gunState = x1c_dir == kD_In ? kGS_InWipe : kGS_OutWipe;
  x24_24_morphing = true;
}

CPlayerGun::CGunMorph::EMorphEvent CPlayerGun::CGunMorph::Update(float inY, float outY, float dt) {
  EMorphEvent ret = kME_None;

  switch (x20_gunState) {
  case kGS_InWipeDone:
    x14_remHoldTime -= dt;
    if (x14_remHoldTime <= 0.f && x24_25_weaponChanged) {
      StartWipe(kD_Out);
      x24_25_weaponChanged = false;
      x14_remHoldTime = 0.f;
      ret = kME_InWipeDone;
    }

  case kGS_OutWipeDone:
  case kGS_InWipe:
  case kGS_OutWipe:
  default:
    if (x24_24_morphing) {
      float omt = x8_remTime * xc_speed;
      float t = 1.f - omt;
      if (x1c_dir == kD_In) {
        x0_yLerp = inY * t + outY * omt;
        x18_transitionFactor = omt;
      } else {
        x0_yLerp = outY * t + inY * omt;
        x18_transitionFactor = t;
      }

      if (x8_remTime <= 0.f) {
        x24_24_morphing = false;
        x8_remTime = 0.f;
        if (x1c_dir == kD_In) {
          x20_gunState = kGS_InWipeDone;
          x18_transitionFactor = 0.f;
        } else {
          x18_transitionFactor = 1.f;
          x20_gunState = kGS_OutWipeDone;
          x1c_dir = kD_Done;
          ret = kME_OutWipeDone;
        }
      } else {
        x8_remTime -= dt;
      }
    }
  }

  return ret;
}

void CPlayerGun::UpdateWeaponFire(float dt, CPlayerState& playerState, CStateManager& mgr) {
#ifdef TARGET_PC
  const PortTriggerAxisTune axisTune = PortTriggerAxisTuneNow();
  const float axisValue = PortVr::VrShootAxis();
  bool axisSword = false;
  {
    const bool axisBeamOk = mgr.GetPlayer()->GetMorphballTransitionState() == CPlayer::kMS_Unmorphed &&
                            !x833_28_phazonBeamActive && !x835_25_inPhazonBeam;
    PortVr::VrSetShootAxisMode(axisTune.on && axisBeamOk ? axisTune.press : 0.f);
    const int zoneWas = sPortAxisZone;
    int zone = -1;
    if (axisTune.on && axisBeamOk && axisValue >= 0.f) {
      axisSword = axisTune.swordBigAt > 0.f && playerState.PortMetroidForm() &&
                  x310_currentBeam == CPlayerState::kBI_Plasma;
      const bool held =
          sPortAxisRawHeld && axisValue > std::max(axisTune.press * 0.5f, axisTune.press - 0.05f);
      zone = zoneWas;
      if (!held) {
        zone = 0;
      } else if (axisSword) {
        zone = axisValue >= axisTune.swordBigAt - (zoneWas == 2 ? 0.05f : 0.f) ? 2 : 1;
      } else if (zone == 3) {
        if (axisValue < axisTune.chargeRelease) {
          zone = 4;
          sPortAxisSpent = 0.f;
        }
      } else if (zone == 4) {
        sPortAxisSpent += dt;
        if (sPortAxisSpent >= axisTune.rearm) {
          zone = 1;
        }
      }
      if (held && !axisSword && zone != 3 && zone != 4) {
        zone = playerState.ItemEnabled(CPlayerState::kIT_ChargeBeam) && axisValue >= axisTune.chargeAt ? 3
               : axisValue > axisTune.autoFrom - (zone == 2 ? 0.02f : 0.f) ? 2
                                                                           : 1;
      }
    }
    sPortAxisZone = zone;
    sPortAxisSword = axisSword;
    sPortAxisNormal = zone == 1 || zone == 2 || ((zoneWas == 1 || zoneWas == 2) && zone <= 0);
    sPortAxisMask = zone == 4;
    if (sPortAxisMask) {
      x2f4_fireButtonStates &= ~0x1u;
    }
    if (zone == 2) {
      if (zoneWas != 2) {
        sPortAxisTime = 0.f;
        sPortAxisPeak = 0.f;
        sPortAxisShots = 0;
      }
      sPortAxisTime += dt;
      sPortAxisPeak = std::max(sPortAxisPeak, axisValue);
    } else if (zoneWas == 2) {
      static const char* const skBeam[4] = {"Power", "Ice", "Wave", "Plasma"};
      PortLog::Write("[vr] trigger autofire: %d shots in %.1f s (%s Beam, %s, trigger up to %.0f %%), then %s\n",
                     sPortAxisShots, sPortAxisTime, skBeam[int(x310_currentBeam) & 3],
                     mPortVrGrab ? "two-handed" : "one-handed", sPortAxisPeak * 100.f,
                     zone == 3 ? "a full pull" : zone == 1 ? "eased back under the autofire line"
                                                           : zone == 0 ? "let go" : "the trigger mode went off");
    }
    if (zone == 3 && zoneWas != 3) {
      PortLog::Write("[vr] trigger: full pull (%.0f %%), charging instead of firing\n", axisValue * 100.f);
    } else if (zoneWas == 3 && zone != 3) {
      PortLog::Write("[vr] trigger: charge let go at %.0f %% of the pull, charge %.2f\n", axisValue * 100.f,
                     x340_chargeBeamFactor);
    }
  }
#endif
  uint oldFiring = x2ec_lastFireButtonStates;
  uint fireButtonStates = x2f4_fireButtonStates;
#ifdef TARGET_PC
  if ((fireButtonStates & 0x1) == 0) {
    mPortChargeLatch = false;
  }
#endif
  x2ec_lastFireButtonStates = fireButtonStates;
  uint releasedStates = oldFiring & (oldFiring ^ fireButtonStates);
  uint pressedStates = fireButtonStates & (oldFiring ^ fireButtonStates);
  x2f0_pressedFireButtonStates = pressedStates;
  const CPlayer::EPlayerMorphBallState morphState = mgr.GetPlayer()->GetMorphballTransitionState();
  bool chargeRequested = x32c_chargePhase != kCP_NotCharging;

  x832_28_readyForShot = false;
  CPlayer& player = *mgr.Player();
#ifdef TARGET_PC
  const PortTapAutofireTune tapTune = PortTapAutofireTuneNow();
  const bool tapShootHeld = (fireButtonStates & 0x1) != 0;
  if ((pressedStates & 0x1) != 0) {
    sPortTapCount = sPortTapClock - sPortTapLastPress <= tapTune.gap ? sPortTapCount + 1 : 1;
    sPortTapLastPress = sPortTapClock;
  }
  sPortTapClock += dt;
  const bool tapAllowed = tapTune.on && sPortAxisZone < 0 && x310_currentBeam == CPlayerState::kBI_Power &&
                          !x833_28_phazonBeamActive &&
                          !mPortVrGrab && morphState == CPlayer::kMS_Unmorphed;
  if (!sPortTapAuto && tapAllowed && tapShootHeld && (pressedStates & 0x1) != 0 && sPortTapCount >= tapTune.taps &&
      x32c_chargePhase < kCP_FxGrown) {
    if (x32c_chargePhase != kCP_NotCharging) {
      CancelCharge(mgr, false);
      StopChargeSound(mgr);
      x32c_chargePhase = kCP_NotCharging;
      x340_chargeBeamFactor = 0.f;
    }
    sPortTapAuto = true;
    sPortTapAutoTime = 0.f;
    sPortTapAutoShots = 0;
    mPortAutofireTimer = 0.f;
    PortLog::Write("[vr] tap autofire: ON after %d quick presses (Power, one-handed): %.0f %% of the mash rate, full "
                   "in %.1f s\n",
                   sPortTapCount, tapTune.start * 100.f, tapTune.ramp);
  } else if (sPortTapAuto && (!tapShootHeld || !tapAllowed)) {
    PortLog::Write("[vr] tap autofire: off (%s) after %d shots in %.1f s\n",
                   !tapShootHeld ? "Shoot let go" : "not the one-handed Power Beam any more", sPortTapAutoShots,
                   sPortTapAutoTime);
    sPortTapAuto = false;
    sPortTapCount = 0;
  }
  if (sPortTapAuto) {
    sPortTapAutoTime += dt;
  }
  chargeRequested = x32c_chargePhase != kCP_NotCharging;
#endif

  if (!x832_24_coolingCharge && !x834_30_inBigStrike) {
    float coolDown = x72c_currentBeam->GetWeaponInfo().x0_coolDown;
#ifdef TARGET_PC
    const bool axisCanFire =
        sPortAxisZone >= 2 && morphState == CPlayer::kMS_Unmorphed && !mPortShieldUp &&
        player.GetGunHolsterState() == CPlayer::kGH_Drawn &&
        (PortDebug::ScanShoot() || (mgr.GetPlayerState()->GetTransitioningVisor() != CPlayerState::kPV_Scan &&
                                    mgr.GetPlayerState()->GetCurrentVisor() != CPlayerState::kPV_Scan));
    float axisInterval = coolDown;
    if (sPortAxisZone == 2) {
      const float span = axisTune.autoFull - axisTune.autoFrom;
      const float along = axisSword || span <= 0.001f
                              ? 1.f
                              : std::min(1.f, std::max(0.f, (axisValue - axisTune.autoFrom) / span));
      const float rate = (axisTune.slow + (1.f - axisTune.slow) * along) * (mPortVrGrab ? axisTune.twoHand : 1.f);
      axisInterval = coolDown / std::max(0.05f, rate);
    }
    if ((pressedStates & 0x1) == 0 && sPortAxisZone == 2 && axisCanFire && !chargeRequested &&
        mPortAutofireTimer >= axisInterval && x390_cooldown >= std::min(coolDown, axisInterval)) {
      x832_28_readyForShot = true;
      pressedStates |= 0x1;
      x390_cooldown = 0.f;
      mPortAutofireTimer = 0.f;
      ++sPortAxisShots;
    } else if ((pressedStates & 0x1) == 0 && sPortAxisZone == 3 && axisCanFire && !chargeRequested &&
               !mPortChargeLatch && x348_chargeCooldownTimer == 0.f &&
               (player.GetGrappleState() == CPlayer::kGS_None || PortDebug::GrappleShoot())) {
      x32c_chargePhase = kCP_ChargeRequested;
      PortStartRapidCharge();
      chargeRequested = true;
    } else
#endif
    if ((pressedStates & 0x1) == 0) {
      if (x390_cooldown >= coolDown) {
        x390_cooldown = coolDown;
        if (morphState == CPlayer::kMS_Unmorphed &&
            playerState.ItemEnabled(CPlayerState::kIT_ChargeBeam) &&
            player.GetGunHolsterState() == CPlayer::kGH_Drawn &&
#ifdef TARGET_PC
            (player.GetGrappleState() == CPlayer::kGS_None || PortDebug::GrappleShoot()) &&
#else
            player.GetGrappleState() == CPlayer::kGS_None &&
#endif
#ifdef TARGET_PC
            (PortDebug::ScanShoot() ||
             (mgr.GetPlayerState()->GetTransitioningVisor() != CPlayerState::kPV_Scan &&
              mgr.GetPlayerState()->GetCurrentVisor() != CPlayerState::kPV_Scan)) &&
#else
            mgr.GetPlayerState()->GetTransitioningVisor() != CPlayerState::kPV_Scan &&
            mgr.GetPlayerState()->GetCurrentVisor() != CPlayerState::kPV_Scan &&
#endif
            (x2ec_lastFireButtonStates & 0x1) != 0 && !chargeRequested
#ifdef TARGET_PC
            && !mPortChargeLatch
            && !sPortTapAuto
            && sPortAxisZone < 0
#endif
        ) {
          x832_28_readyForShot = true;
          pressedStates |= 0x1;
          x390_cooldown = 0.f;
        }
#ifdef TARGET_PC
        else if (sPortTapAuto && !chargeRequested && player.GetGunHolsterState() == CPlayer::kGH_Drawn &&
                 (PortDebug::ScanShoot() ||
                  (mgr.GetPlayerState()->GetTransitioningVisor() != CPlayerState::kPV_Scan &&
                   mgr.GetPlayerState()->GetCurrentVisor() != CPlayerState::kPV_Scan)) &&
                 mPortAutofireTimer >=
                     coolDown / (tapTune.start + (1.f - tapTune.start) *
                                                     (tapTune.ramp > 0.f ? std::min(1.f, sPortTapAutoTime / tapTune.ramp)
                                                                         : 1.f))) {
          x832_28_readyForShot = true;
          pressedStates |= 0x1;
          x390_cooldown = 0.f;
          mPortAutofireTimer = 0.f;
          ++sPortTapAutoShots;
        }
        else if (PortVr::VrAutofireHeld() && !mPortShieldUp && morphState == CPlayer::kMS_Unmorphed &&
                 player.GetGunHolsterState() == CPlayer::kGH_Drawn &&
                 (PortDebug::ScanShoot() ||
                  (mgr.GetPlayerState()->GetTransitioningVisor() != CPlayerState::kPV_Scan &&
                   mgr.GetPlayerState()->GetCurrentVisor() != CPlayerState::kPV_Scan)) &&
                 !chargeRequested &&
                 mPortAutofireTimer >= coolDown * (mPortVrGrab ? 1.f : 1.25f)) {
          x832_28_readyForShot = true;
          pressedStates |= 0x1;
          x390_cooldown = 0.f;
          mPortAutofireTimer = 0.f;
        }
        else if (sPortAxisZone < 0 && !PortVr::VrAutofireBound() && mPortVrGrab &&
                 morphState == CPlayer::kMS_Unmorphed &&
                 !playerState.ItemEnabled(CPlayerState::kIT_ChargeBeam) &&
                 player.GetGunHolsterState() == CPlayer::kGH_Drawn &&
                 (PortDebug::ScanShoot() ||
                  (mgr.GetPlayerState()->GetTransitioningVisor() != CPlayerState::kPV_Scan &&
                   mgr.GetPlayerState()->GetCurrentVisor() != CPlayerState::kPV_Scan)) &&
                 (x2ec_lastFireButtonStates & 0x1) != 0 && !chargeRequested) {
          x832_28_readyForShot = true;
          pressedStates |= 0x1;
          x390_cooldown = 0.f;
        }
#endif
      }
    } else if (x390_cooldown >= coolDown) {
      x832_28_readyForShot = true;
      x390_cooldown = 0.f;
#ifdef TARGET_PC
      if (sPortAxisZone >= 0) {
        mPortAutofireTimer = 0.f;
      }
#endif
    }
    x390_cooldown += dt;
#ifdef TARGET_PC
    mPortAutofireTimer = mPortAutofireTimer < 10.f ? mPortAutofireTimer + dt : 10.f;
#endif
  }

  if (x834_28_requestImmediateRecharge)
    x834_28_requestImmediateRecharge = (x2ec_lastFireButtonStates & 0x1) != 0;

  if (morphState == CPlayer::kMS_Morphed) {
    x835_28_bombReady = false;
    x835_29_powerBombReady = false;
    if (!x835_31_actorAttached) {
      x835_28_bombReady = true;
      if (x53a_powerBomb != kInvalidUniqueId &&
          !mgr.CanCreateProjectile(x538_playerId, kWT_PowerBomb, 1)) {
        const CPowerBomb* pb = static_cast< const CPowerBomb* >(mgr.GetObjectById(x53a_powerBomb));
        if (pb != NULL && !(pb->GetCurTime() > CPowerBomb::EndingTime())) {
          x835_28_bombReady = false;
        } else {
          x53a_powerBomb = kInvalidUniqueId;
        }
      }
      if (((pressedStates & 0x1) != 0 || chargeRequested) &&
          playerState.HasPowerUp(CPlayerState::kIT_MorphBallBombs)) {
        if (x835_28_bombReady)
          DropBomb(kBW_Bomb, mgr);
      } else {
        x835_29_powerBombReady = playerState.HasPowerUp(CPlayerState::kIT_PowerBombs) &&
#ifdef TARGET_PC
                                 playerState.PortUsableAmount(CPlayerState::kIT_PowerBombs) > 0 &&
#else
                                 playerState.GetItemAmount(CPlayerState::kIT_PowerBombs) > 0 &&
#endif
                                 mgr.CanCreateProjectile(x538_playerId, kWT_PowerBomb, 1) &&
                                 mgr.CanCreateProjectile(x538_playerId, kWT_Bomb, 1);
        if ((pressedStates & 0x2) != 0 && x835_29_powerBombReady)
          DropBomb(kBW_PowerBomb, mgr);
      }
    }
  } else {
    if (IsWeaponStateSet(0x8) || morphState != CPlayer::kMS_Unmorphed) {
      return;
    }
    if ((pressedStates & 0x2) != 0 && static_cast< int >(x318_comboAmmoIdx) == 0 &&
        !IsWeaponStateSet(0x2) && x32c_chargePhase == kCP_NotCharging) {
#ifdef TARGET_PC
      int missileCount = playerState.PortUsableAmount(CPlayerState::kIT_Missiles);
#else
      int missileCount = playerState.GetItemAmount(CPlayerState::kIT_Missiles);
#endif
      if (x338_nextState != kNS_EnterMissile && x338_nextState != kNS_ExitMissile) {
        if (playerState.HasPowerUp(CPlayerState::kIT_Missiles) && missileCount > 0) {
          x300_remainingMissiles = missileCount;
          if (static_cast< int >(x300_remainingMissiles) > 5)
            x300_remainingMissiles = 5;
          if (!x835_25_inPhazonBeam
#ifdef TARGET_PC
              || mPortPhazonCheat
#endif
          ) {
            ResetToMissile();
          }
          FireSecondary(dt, mgr);
        } else {
          if (!CSfxManager::IsPlaying(x2e4_invalidSfx)) {
            x2e4_invalidSfx =
                NWeaponTypes::play_sfx(SFXsam_b_malfxn_00, x834_27_underwater, false, 0x4a);
          } else {
            x2e4_invalidSfx.Clear();
          }
        }
      }
    } else {
      if (x3a4_fidget.GetState() == CFidget::kS_NoFidget) {
        if (IsWeaponStateSet(0x10) && x744_auxWeapon->IsComboFxActive(mgr)) {
          bool stopCombo = false;
          if (x310_currentBeam == CPlayerState::kBI_Wave && x833_29_pointBlankWorldSurface) {
            stopCombo = true;
          }
          if (GetFiring() == 0 || stopCombo) {
            StopContinuousBeam(mgr, IsWeaponStateSet(0x8));
          }
        } else {
          if (playerState.ItemEnabled(CPlayerState::kIT_ChargeBeam) &&
              x33c_phazonBeamState == kPBS_Inactive
#ifdef TARGET_PC
              && !((PortVr::VrAutofireBound() ? PortVr::VrAutofireHeld() : mPortVrGrab) &&
                   x32c_chargePhase == kCP_NotCharging)
              && !(sPortTapAuto && x32c_chargePhase == kCP_NotCharging)
              && !(sPortAxisNormal && x32c_chargePhase == kCP_NotCharging)
#endif
          )
            ProcessChargeState(releasedStates, pressedStates, mgr, dt);
          else
            ProcessNormalState(releasedStates, pressedStates, mgr, dt);
        }
      }
    }
  }
}

void CPlayerGun::ResetIdle(CStateManager& mgr) {
  CFidget::EState fidgetState = x3a4_fidget.GetState();
  x370_gunMotionSpeedMult = 1.f;
  x550_camBob.SetState(CPlayerCameraBob::kCBS_GunFireNoBob, mgr);
  if (fidgetState != CFidget::kS_NoFidget) {
    if (fidgetState == CFidget::kS_Loading) {
      UnLoadFidget();
    }
    ReturnArmAndGunToDefault(mgr, true);
  }
  x3a4_fidget.ResetAll();
  ReturnToRestPose();
  if (x324_idleState != kIS_NotIdle)
    x324_idleState = kIS_NotIdle;
  if (!x740_grappleArm->GetActive())
    x834_26_animPlaying = false;
}

void CPlayerGun::UpdateGunIdle(bool inStrikeCooldown, float camBobT, float dt, CStateManager& mgr) {
  CPlayer& player = *mgr.Player();

  bool freeLook = player.IsInFreeLook();
  bool lockBlocksFreeLook = x832_29_lockedOn;
  float enterFreeLookDelay = 0.25f;
#ifdef TARGET_PC
  const bool still = PortDebug::HandOnCannon() && player.MouseControlsAllowed(mgr) &&
                     player.GetPlayerMovementState() == NPlayer::kMS_OnGround && camBobT <= 0.01f;
  mPortStillTime = still ? mPortStillTime + dt : 0.f;
  mPortHandOnCannon = mPortStillTime >= 1.f;
  freeLook = freeLook || mPortHandOnCannon;
  if (mPortVrGrab) {
    freeLook = true;
    lockBlocksFreeLook = false;
    enterFreeLookDelay = 0.f;
  }
#endif

  if (freeLook && !lockBlocksFreeLook && !x740_grappleArm->IsGrappling() &&
      x3a4_fidget.GetState() != CFidget::kS_HolsterBeam &&
      player.GetGunHolsterState() == CPlayer::kGH_Drawn && !x834_30_inBigStrike) {
    if (!IsWeaponStateSet(0x8)) {
      if (x833_31_inFreeLook != true && !x834_26_animPlaying) {
        if (x388_enterFreeLookDelayTimer < enterFreeLookDelay)
          x388_enterFreeLookDelayTimer += dt;
        if (x388_enterFreeLookDelayTimer >= enterFreeLookDelay && !x740_grappleArm->IsSuitLoading()) {
          EnterFreeLook(mgr);
          x833_31_inFreeLook = true;
        }
      } else {
        x388_enterFreeLookDelayTimer = 0.f;
        if (x834_26_animPlaying)
          ResetIdle(mgr);
      }
    }
  } else {
    if (x833_31_inFreeLook) {
      if (!IsWeaponStateSet(0x10)) {
        x73c_gunMotion->ReturnToDefault(mgr, x834_30_inBigStrike);
#ifdef TARGET_PC
        if (!mPortVrFloatWanted)
#endif
        x740_grappleArm->ReturnToDefault(mgr, 0.f, false);
      }
      x833_31_inFreeLook = false;
    }
    x388_enterFreeLookDelayTimer = 0.f;
    const CPlayerState& playerState = *mgr.GetPlayerState();
    const bool moving = camBobT > 0.01f;
    const bool firing = (x2f4_fireButtonStates & 0x3) ? true : false;
    x833_24_notFidgeting = player.GetMorphballTransitionState() == CPlayer::kMS_Morphed ||
                           player.GetSurfaceRestraint() == CPlayer::kSR_Water ||
                           playerState.GetCurrentVisor() == CPlayerState::kPV_Scan || firing ||
                           x32c_chargePhase != kCP_NotCharging || x832_29_lockedOn ||
                           IsWeaponStateSet(0x8) || x364_gunStrikeCoolTimer > 0.f ||
                           player.GetPlayerMovementState() != NPlayer::kMS_OnGround ||
                           player.IsInFreeLook() || player.GetFreeLookStickState() ||
                           player.GetOrbitState() != CPlayer::kOS_NoOrbit ||
                           CMath::AbsF(player.GetAngularVelocityOR().GetAngle()) > 0.1f || moving ||
                           mgr.GetCameraManager()->IsInCinematicCamera() ||
                           player.GetGunHolsterState() != CPlayer::kGH_Drawn ||
                           player.GetGrappleState() != CPlayer::kGS_None || x834_30_inBigStrike ||
                           x835_25_inPhazonBeam;
    if (x833_24_notFidgeting) {
      if (!x834_30_inBigStrike) {
        bool doWander = moving && !firing;
        if (doWander) {
          x370_gunMotionSpeedMult = 1.f;
          x374_ = 0.f;
          if (x364_gunStrikeCoolTimer <= 0.f && x368_idleWanderDelayTimer <= 0.f) {
            x368_idleWanderDelayTimer = 8.f;
            x73c_gunMotion->PlayPasAnim(SamusGun::kAS_Wander, mgr, 0.f, false);
            x324_idleState = kIS_Wander;
            x550_camBob.SetState(CPlayerCameraBob::kCBS_Walk, mgr);
          }
          x368_idleWanderDelayTimer -= dt;
          x360_ += dt;
        }
        if (!doWander || x834_26_animPlaying)
          ResetIdle(mgr);
      } else if (x394_damageTimer > 0.f) {
        x394_damageTimer -= dt;
      } else if (x834_31_gunMotionInFidgetBasePosition != true) {
        x394_damageTimer = 0.f;
        x834_31_gunMotionInFidgetBasePosition = true;
        x73c_gunMotion->BasePosition(true);
      } else if (!x73c_gunMotion->GetModelData().GetAnimationData()->IsAnimTimeRemaining(
                     0.001f, rstl::string_l("Whole Body"))) {
        x834_30_inBigStrike = false;
        x834_31_gunMotionInFidgetBasePosition = false;
      }
    } else {
      switch (x3a4_fidget.Update(x2ec_lastFireButtonStates, camBobT > 0.01f, inStrikeCooldown, dt,
                                 mgr)) {
      case CFidget::kS_NoFidget:
        if (x324_idleState != kIS_Idle) {
          x73c_gunMotion->PlayPasAnim(SamusGun::kAS_Idle, mgr, 0.f, false);
          x324_idleState = kIS_Idle;
        }
        x550_camBob.SetState(CPlayerCameraBob::kCBS_WalkNoBob, mgr);
        break;
      case CFidget::kS_MinorFidget:
      case CFidget::kS_MajorFidget:
      case CFidget::kS_HolsterBeam:
        if (x324_idleState != kIS_NotIdle) {
          x73c_gunMotion->BasePosition(false);
          x324_idleState = kIS_NotIdle;
        }
        AsyncLoadFidget(mgr);
        break;
      case CFidget::kS_Loading:
#ifdef TARGET_PC
        if (IsFidgetLoaded() && !PortVr::VrNoArmCannonFidget())
#else
        if (IsFidgetLoaded())
#endif
          EnterFidget(mgr);
        break;
      case CFidget::kS_StillMinorFidget:
      case CFidget::kS_StillMajorFidget: {
        x550_camBob.SetState(CPlayerCameraBob::kCBS_Walk, mgr);
        x833_24_notFidgeting = false;
        x834_26_animPlaying =
            x834_25_gunMotionFidgeting
                ? x73c_gunMotion->IsAnimPlaying()
                : x72c_currentBeam->GetSolidModelData().GetAnimationData()->IsAnimTimeRemaining(
                      0.001f, rstl::string_l("Whole Body"));
        if (!x834_26_animPlaying) {
          x3a4_fidget.ResetMinor();
          ReturnToRestPose();
        }
        break;
      }
      default:
        break;
      }
    }
    x550_camBob.Update(dt, mgr);
  }
}

#ifdef TARGET_PC
namespace {
constexpr float kPortVrGrabRadius = 0.144f;
constexpr float kPortVrGrabRelease = 1.4f;
float sPortVrGrabRadiusTune = kPortVrGrabRadius;
bool sPortVrGrabBoxTune = true;
float sPortVrGrabMarginTune = 0.03f;
bool sPortVrGrabAnchorTune = true;
float sPortVrGrabReleaseTune = 0.195f;
float sPortVrGrabKickHoldTune = 0.8f;
float sPortVrKickGrace = 0.f;
bool sPortVrKickKeptLogged = false;
float sPortVrGrabHoldTune = 0.1f;
float sPortMissileScaleTune = 2.f;
float sPortMissileScaleTwoHandTune = 3.5f;

constexpr float kPortVrTwoHandFactor = 3.f;

float PortVrTwoHandFactor() {
  static const float sFactor = [] {
    const float value = port::EnvFloat("MP_VR_TWOHAND_FACTOR", 0.f);
    if (value > 0.f) {
      PortLog::Write("[vr] two-handed charge: factor %.2f (MP_VR_TWOHAND_FACTOR)\n", value);
      return value;
    }
    return kPortVrTwoHandFactor;
  }();
  return sFactor;
}

float PortVrGrabRadius() {
  static const float sEnvRadius = [] {
    const float value = port::EnvFloat("MP_VR_GRAB_RADIUS", 0.f);
    if (value > 0.f) {
      PortLog::Write("[vr] grab: radius %.3f m (MP_VR_GRAB_RADIUS)\n", value);
    }
    return value;
  }();
  return sEnvRadius > 0.f ? sEnvRadius : sPortVrGrabRadiusTune;
}
}
static bool PortVrFlatFakeGrab();

void CPlayerGun::PortVrUpdateGrab(CStateManager& mgr, float dt) {
  const bool wasGrab = mPortVrGrab;
  const CPlayer& player = *mgr.GetPlayer();
  bool grab = false;
  bool trigger = false;
  bool near = false;
  float distance = 0.f;
  float along = 0.f;
  bool anchored = false;
  float anchorGap = 0.f;
  CVector3f local = CVector3f::Zero();
  CTransform4f grip = CTransform4f::Identity();
  float unitsPerMeter = 1.f;
  const bool handTracked =
      PortVr::VrOffHandGrip(player, mgr.GetCameraManager()->GetCurrentCameraTransform(mgr), grip,
                            trigger, unitsPerMeter) &&
      unitsPerMeter > 0.f;
  const bool squeeze = handTracked && PortVr::VrGrabHeld();
  sPortVrKickGrace = sPortVrKickGrace > dt ? sPortVrKickGrace - dt : 0.f;
  if (handTracked) {
    mPortVrUnitsPerMeter = unitsPerMeter;
  }
  const char* why = nullptr;
  if (!PortVr::VrCannonTracked()) {
    why = "cannon not tracked";
  } else if (player.GetGunHolsterState() != CPlayer::kGH_Drawn) {
    why = "gun not drawn";
  } else if (player.GetMorphballTransitionState() != CPlayer::kMS_Unmorphed) {
    why = "not unmorphed";
  } else if (x740_grappleArm->IsGrappling()) {
    why = "grappling";
  } else if (mPortLassoState != 0) {
    why = "lasso out";
  } else if (!handTracked) {
    why = "off hand not tracked";
  } else {
    const CVector3f offset = PortVr::VrCannonModelOffsetWorld();
    const CVector3f back = x4a8_gunWorldXf.GetTranslation() + offset;
    const CVector3f muzzle = x4a8_gunWorldXf * x418_beamLocalXf.GetTranslation() + offset;
    const CVector3f axis = muzzle - back;
    const CVector3f toGrip = grip.GetTranslation() - back;
    const float axisSq = CVector3f::Dot(axis, axis);
    if (axisSq > 1.e-6f) {
      along = CVector3f::Dot(toGrip, axis) / axisSq;
      along = along < 0.f ? 0.f : (along > 1.f ? 1.f : along);
    }
    distance = (toGrip - axis * along).Magnitude() / unitsPerMeter;
    local = x4a8_gunWorldXf.TransposeRotate(toGrip) * (1.f / unitsPerMeter);
    near = distance <= PortVrGrabRadius() * (wasGrab ? kPortVrGrabRelease : 1.f);
    const CAABox box = x72c_currentBeam->PortDrawnCannonBounds();
    const CVector3f size = box.GetMaxPoint() - box.GetMinPoint();
    if (sPortVrGrabBoxTune && size.GetX() > 1.e-3f && size.GetY() > 1.e-3f && size.GetZ() > 1.e-3f) {
      CVector3f p = x4a8_gunWorldXf.TransposeRotate(toGrip);
      if (PortVr::VrMirrorWeaponModels()) {
        p = CVector3f(-p.GetX(), p.GetY(), p.GetZ());
      }
      const auto outside = [](float v, float lo, float hi) {
        return v < lo ? lo - v : (v > hi ? v - hi : 0.f);
      };
      const CVector3f out(outside(p.GetX(), box.GetMinPoint().GetX(), box.GetMaxPoint().GetX()),
                          outside(p.GetY(), box.GetMinPoint().GetY(), box.GetMaxPoint().GetY()),
                          outside(p.GetZ(), box.GetMinPoint().GetZ(), box.GetMaxPoint().GetZ()));
      distance = out.Magnitude() / unitsPerMeter;
      near = distance <= sPortVrGrabMarginTune + (wasGrab ? 0.05f : 0.f);
      const int beam = int(x310_currentBeam);
      if (beam != mPortVrGrabBoxBeam) {
        mPortVrGrabBoxBeam = beam;
        PortLog::Write("[vr] grab: zone = beam %d's cannon box %.2f x %.2f x %.2f m (x right, y "
                       "forward, z up) + %.2f m\n",
                       beam, size.GetX() / unitsPerMeter, size.GetY() / unitsPerMeter,
                       size.GetZ() / unitsPerMeter, sPortVrGrabMarginTune);
      }
    }
    if (wasGrab && sPortVrGrabAnchorTune && PortThirdPersonBody::VrBodyHandAnchorGap(anchorGap)) {
      anchored = true;
      near = anchorGap <= sPortVrGrabReleaseTune;
      if (!near && squeeze && sPortVrKickGrace > 0.f) {
        near = true;
        if (!sPortVrKickKeptLogged) {
          sPortVrKickKeptLogged = true;
          PortLog::Write("[vr] grab: kept through the cannon's kick (the controller %.3f m from the held hand, "
                         "grab_release %.2f, %.2f s of grab_kick_hold left)\n",
                         anchorGap, sPortVrGrabReleaseTune, sPortVrKickGrace);
        }
      }
    }
    if (!near) {
      why = anchored ? "the controller left the held hand" : "too far";
    }
  }
  if (!squeeze) {
    mPortVrGrabNeedsRelease = false;
  }
  mPortVrGripHold = (near && squeeze) ? mPortVrGripHold + dt : 0.f;
  grab = near && squeeze && !mPortVrGrabNeedsRelease && (wasGrab || mPortVrGripHold >= sPortVrGrabHoldTune);
  if (wasGrab && !grab && anchored && squeeze) {
    mPortVrGrabNeedsRelease = true;
  }
  mPortVrNearCannon = near;
  mPortVrGripPos = grip.GetTranslation();
  mPortVrGrab = grab;
  if (grab != wasGrab) {
    if (grab) {
      ++mPortVrGrabSerial;
    }
    if (!grab && anchored) {
      PortLog::Write("[vr] grab: off (grip %d, %s, the controller %.3f m from the held hand, grab_release %.2f)\n",
                     squeeze ? 1 : 0, why != nullptr ? why : "released", anchorGap, sPortVrGrabReleaseTune);
    } else if (grab) {
      PortLog::Write("[vr] grab: on, off hand %.3f m from the cannon at %.2f of its length "
                     "(0 back, 1 muzzle), at (%.3f, %.3f, %.3f) m from its back (x right, "
                     "y forward, z up)\n",
                     distance, along, local.GetX(), local.GetY(), local.GetZ());
    } else {
      PortLog::Write("[vr] grab: off (grip %d, %s, %.3f m from the cannon)\n", squeeze ? 1 : 0,
                     why != nullptr ? why : "released", distance);
    }
  } else if (!grab && squeeze && !mPortVrOffSqueeze && !near && why != nullptr &&
             distance > 0.f && distance < 2.f * PortVrGrabRadius()) {
    PortLog::Write("[vr] grab: squeeze just outside the zone (%.3f m from the cannon, radius %.3f "
                   "m)\n",
                   distance, PortVrGrabRadius());
  }
  mPortVrOffTrigger = trigger;
  mPortVrOffSqueeze = squeeze;

  const bool fireHeld = (x2f4_fireButtonStates & 0x1) != 0;
  const bool autofireLayout = PortVr::VrAutofireBound();
  if (!autofireLayout && wasGrab && !grab && fireHeld &&
      mgr.GetPlayerState()->ItemEnabled(CPlayerState::kIT_ChargeBeam)) {
    mPortBigChargePending = true;
    PortLog::Write("[vr] big charge: armed (off hand let go, trigger held)\n");
  }
  if (mPortBigChargePending) {
    if (x32c_chargePhase != kCP_NotCharging) {
      mPortBigChargePending = false;
      mPortBigCharge = true;
      PortLog::Write("[vr] big charge: charging\n");
    } else if (!fireHeld || grab) {
      mPortBigChargePending = false;
      PortLog::Write("[vr] big charge: dropped before charging (%s)\n",
                     grab ? "grabbed again" : "trigger released");
    }
  } else if (mPortBigCharge && x32c_chargePhase == kCP_NotCharging) {
    mPortBigCharge = false;
    PortLog::Write("[vr] big charge: over\n");
  }
  const bool chargeGrab = grab || PortVrFlatFakeGrab();
  if (x32c_chargePhase == kCP_NotCharging) {
    mPortBigChargeKept = false;
  } else if (chargeGrab && !mPortBigChargeKept) {
    mPortBigChargeKept = true;
    if (x834_24_charging) {
      PortLog::Write("[vr] big charge: two-handed, kept big until it is over%s\n",
                     grab ? "" : " (flat test: the fake hand's grab)");
    }
  }
  const bool bigNow =
      autofireLayout ? (chargeGrab || mPortBigChargeKept) : (mPortBigChargeKept && x834_24_charging);
  float handFactor = bigNow ? PortVrTwoHandFactor() : 1.f;
  if (mgr.GetPlayerState()->PortMetroidForm()) {
    const PortMetroidShotTune metroid = PortMetroidShotTuneNow();
    if (metroid.on) {
      const float c = x340_chargeBeamFactor < 0.f ? 0.f : (x340_chargeBeamFactor > 1.f ? 1.f : x340_chargeBeamFactor);
      handFactor = grab || (sPortAxisSword && sPortAxisZone == 2) ? metroid.twoHand
                                                                  : 1.f + (metroid.holdMax - 1.f) * c;
    }
  }
  x72c_currentBeam->PortSetTwoHandFactor(handFactor);
  x744_auxWeapon->PortSetMissileScale(grab ? sPortMissileScaleTwoHandTune : sPortMissileScaleTune);
  if (grab) {
    if (!mPortVrPin) {
      mPortVrPin = true;
      mPortVrPinGunLocal = x4d8_gunLocalXf;
    }
    mPortVrPinHold = 0.6f;
  } else if (mPortVrPin) {
    mPortVrPinHold -= dt;
    if (!x740_grappleArm->GetActive() || x740_grappleArm->IsGrappling() ||
        !PortVr::VrCannonTracked() || (mPortVrFloatWanted && mPortVrPinHold <= 0.f)) {
      mPortVrPin = false;
    }
  }
}
namespace {
struct PortVrHandTune {
  bool enabled = true;
  bool orientModel = true;
  std::string bone = "L_wrist";
  float yaw = 0.f, pitch = 0.f, roll = 0.f;
  float x = 0.f, y = 0.f, z = 0.f;
  float cut = 0.03f;
  bool frameAim = true;
  bool lasso = true;
  float lassoRange = 30.f;
  float lassoPull = 15.f;
  float lassoShock = 2.5f;
  float lassoCone = 15.f;
  float lassoSpeed = 80.f;
  float lassoDragSpeed = 25.f;
  float lassoMin = 1.2f;
  bool lassoToGrab = true;
  float grabRadius = kPortVrGrabRadius;
  float missileScale = 2.f;
  float missileScaleTwoHand = 3.5f;
  bool tapAutofire = true;
  int tapAutofireTaps = 3;
  float tapAutofireGap = 0.35f;
  float tapAutofireStart = 0.7f;
  float tapAutofireRamp = 2.f;
  bool triggerAutofire = true;
  float triggerPress = 0.2f;
  float triggerAutoFrom = 0.35f;
  float triggerAutoFull = 0.9f;
  float triggerAutoSlow = 0.4f;
  float triggerChargeAt = 0.97f;
  float triggerChargeRelease = 0.6f;
  float triggerRearm = 0.25f;
  float triggerTwoHand = 1.3f;
  bool mace = true;
  float maceRadius = 0.6f;
  float maceSpeed = 0.f;
  float maceCooldown = 0.5f;
  bool maceBosses = true;
  bool grabBox = true;
  float grabMargin = 0.03f;
  bool grabAnchor = true;
  float grabRelease = 0.195f;
  float grabKickHold = 0.8f;
  bool grabFingers = true;
  bool grabAllFingers = true;
  bool grabSnap = true;
  float grabPalm = 0.f;
  float grabSnapMax = 0.25f;
  float grabHold = 0.1f;
  float maceSize = 1.f;
  float maceKnockback = 3.f;
  float maceDelay = 0.25f;
  bool maceBeamExtras = true;
  bool maceBomb = false;
  bool stompBomb = false;
  bool maceScenery = true;
  bool maceBoxes = true;
  float maceSceneryCooldown = 1.f;
  float maceSceneryRadius = 0.25f;
  bool maceFling = true;
  float maceFlingPirateM = 5.f;
  float maceFlingSmallM = 4.f;
  float maceFlingLargeM = 1.f;
  float maceFlingSmallSize = 1.f;
  float maceFlingLargeSize = 4.f;
  float maceFlingBossM = 0.f;
  float maceFlingLift = 20.f;
  float maceFlingGravity = 33.f;
  bool flingFreeze = true;
  bool grabFreeze = true;
  bool hangFreeze = true;
  float flingSpin = 0.f;
  float flingFreezeAfter = 0.5f;
  bool flingRagdoll = true;
  float flingRagdollMinM = 0.5f;
  bool maceUltraExplodes = false;
  bool smash = true;
  float smashSize = 3.f;
  float smashSizeTwoHand = 5.f;
  float smashDamage = 3.f;
  float smashAngle = 60.f;
  float smashAir = 0.25f;
  bool swingSound = true;
  float swingStart = 3.f;
  float swingFull = 12.f;
  float swingPitch = 0.5f;
  float shotRumble = 0.45f;
  float autofireRumble = 0.75f;
  bool visorSteamUpright = true;
  float ballGlowScale = 0.6f;
  float rollMax = 180.f;
  float rollFrom = -5.f;
  float rollTo = 185.f;
  int rollSide = 0;
  bool rollRelative = true;
  float rollRelativeMax = 45.f;
  float rollSpeed = 180.f;
  float rollSmooth = 0.12f;
  float rollDeadband = 5.f;
  float rollMinRadius = 0.05f;
  bool rollLive = true;
  bool dash = true;
  float dashDistance = 20.f;
  float dashTime = 0.25f;
  float dashCooldown = 2.f;
  float dashImmuneAfter = 0.15f;
  float dashFollowSpeed = 1.f;
  bool dashOrbit = true;
  float dashOrbitDeg = 180.f;
  float dashExitSpeed = 6.f;
  float dashGlowXY = 0.65f;
  float dashGlowZ = 1.5f;
  float dashGlowHeight = 0.15f;
  float dashGlowFade = 0.5f;
  float dashGlowR = 0.2f;
  float dashGlowG = 0.9f;
  float dashGlowB = 1.f;
  bool stomp = true;
  bool stompWave = true;
  float stompWaveFrom = 2.f;
  float stompWavePerMetre = 0.25f;
  float stompWaveMaxAt = 10.f;
  float stompSize = 1.f;
  float stompDamage = 1.f;
  float stompBurstSize = 1.f;
  float stompBurstDamage = 1.f;
  float stompCooldown = 0.6f;
  bool stompDropsBomb = true;
  float stompGroundBombSize = 0.3f;
  float stompGroundBombDamage = 0.5f;
  bool kick = true;
  float kickStick = 0.5f;
  float kickSpeed = 1.f;
  float kickHitAt = SamusKickStomp::kKickHitT;
  float kickTime = SamusKickStomp::kKickTime;
  float kickReach = 0.7f;
  float kickHeight = 0.7f;
  float kickDamage = 1.f;
  float kickSize = 1.4f;
  float kickPitchMin = -35.f;
  float kickPitchMax = 30.f;
  float kickPush = 40.f;
  bool kickTest = false;
  bool kickWave = true;
  float kickWaveSize = 1.f;
  float kickWaveDamage = 1.f;
  bool kickDash = true;
  float kickDashSpeed = 1.f;
  float kickDashHold = 0.16f;
  float kickDashMaxTime = 1.5f;
  float kickDashMaxM = 10.f;
  bool kickDashImmune = true;
  float kickDashFlingPerM = 0.5f;
  float kickDashFlingMax = 8.f;
  float stompRaise = SamusKickStomp::kStompImpactT;
  float stompDropSpeed = 45.f;
  float stompAccel = 1.f;
  float stompDropMax = 100.f;
  float stompForward = 0.6f;
  float stompSide = 0.25f;
  bool stompLeg = true;
  float stompLift = 0.6f;
  float stompSlam = 0.05f;
  float stompHold = 0.2f;
  float stompRetract = 0.15f;
  float stompLegBack = 0.8f;
  float stompLegLeft = 0.2f;
  bool shield = true;
  float shieldWidth = 1.8f;
  float shieldHeight = 0.9f;
  float shieldTop = 0.7f;
  float shieldWing = 0.45f;
  float shieldWingAngle = 35.f;
  int shieldLines = 6;
  float shieldForward = 0.12f;
  float shieldPush = 12.f;
  float shieldPushCooldown = 0.6f;
  float shieldAlpha = 0.1f;
  float shieldFlash = 0.7f;
  float shieldFlashTime = 0.3f;
  float wallRicochet = 0.20f;
  bool wallRicochetConcussive = false;
  bool shieldPose = true;
  float shieldChestRadius = 0.3f;
  float shieldChestDrop = 0.3f;
  float shieldPalmDeg = 60.f;
  float shieldBack = 0.5f;
  float shieldSpeed = 0.5f;
  bool shieldBubble = true;
  float shieldBubbleRadius = 2.5f;
  float shieldBubbleCenter = 0.f;
  float shieldFloorHeight = 0.5f;
  float shieldBubbleFace = 0.35f;
  bool climb = true;
  float climbReach = 0.4f;
  float climbRange = 1.f;
  bool climbBeam = true;
  float climbMaxSpeed = 25.f;
  float climbFling = 4.5f;
  float climbFlingMax = 90.f;
  float climbFlingMin = 3.f;
  float climbCooldown = 1.5f;
  float climbCarry = 1.f;
  bool wallKick = true;
  float wallKickPower = 2.f;
  float wallKickAngle = 45.f;
  float wallKickCooldown = 0.3f;
  float climbSmallSize = 1.6f;
  float climbThrow = 4.5f;
  float climbThrowMax = 120.f;
  float climbThrowDamage = 20.f;
  float climbBurstSize = 0.35f;
  bool climbBurstGrab = true;
  bool climbBurstThrow = true;
  float climbRumble = 0.6f;
  bool drain = true;
  float drainHeal = 5.f;
  float drainInterval = 0.3f;
  float drainDamage = 0.1f;
  bool drainBeam = true;
  float drainCurve = 10.f;
  float drainRumble = 0.35f;
  bool metroid = true;
  bool metroidFree = false;
  bool skillLocks = true;
  bool metroidPhazon = true;
  bool metroidAura = true;
  int metroidBind = 5;
  float metroidFill = 0.01f;
  float metroidFillEnemy = 0.25f;
  float metroidTime = 120.f;
  bool metroidRefill = true;
  float metroidBurst = 3.f;
  float metroidTapSize = 1.f;
  float metroidTapCharge = 0.25f;
  float metroidHoldMax = 5.f;
  float metroidTwoHand = 3.f;
  float metroidShotGap = 0.2f;
  float metroidTwoHandGap = 0.3f;
  bool sword = true;
  float swordDelay = 0.3f;
  float swordLength = 40.f;
  float swordRadius = 0.4f;
  float swordWidth = 0.6f;
  float swordDps = 300.f;
  float swordTick = 0.1f;
  float swordDrain = 2.f;
  float swordPushM = 0.05f;
  float swordPushEvery = 1.f;
  bool sword2 = true;
  float sword2Pull = 0.7f;
  float sword2Delay = 0.6f;
  float sword2Length = 150.f;
  float sword2Radius = 0.5f;
  float sword2Dps = 600.f;
  float sword2Fling = 0.5f;
  bool stagger = true;
  float staggerTime = 0.11f;
  bool punch = true;
  float punchMinSpeed = 1.f;
  float punchDamageSpeed = 2.5f;
  float punchFullSpeed = 5.f;
  float punchMaxSpeed = 15.f;
  float punchPush = 12.f;
  float punchCooldown = 0.4f;
  float punchHandRadius = 0.13f;
  float punchCannonRadius = 0.12f;
  float punchCannonLength = 0.5f;
  bool vrik = false;
  bool vrikFake = false;
  float vrikBack = 0.15f;
  float vrikScale = 1.f;
  float vrikWristBack = 0.08f;
  float vrikElbowBack = 0.55f;
  bool vrikCannon = true;
  float vrikCannonCut = -0.037f;
  float vrikFakeLeftX = -0.25f, vrikFakeLeftY = 0.35f, vrikFakeLeftZ = -0.45f;
  float vrikFakeCrouch = 0.f;
  float vrikStepDistance = 0.18f;
  float vrikStepTime = 0.22f;
  float vrikStepLift = 0.08f;
  float vrikTurnDeadzone = 20.f;
  float vrikTurnSpeed = 180.f;
  bool vrikHand = true;
  bool vrikTerrain = true;
  bool vrikCannonDepth = true;
  bool vrikCannonHide = true;
  bool vrikCannonFx = true;
  bool vrikFxMarker = false;
  bool vrikCannonBoth = false;
  bool collideCannon = true;
  bool collideHand = true;
  float collideCannonRadius = 0.05f;
  float collideHandRadius = 0.05f;
  float collideRelease = 1.5f;
  bool collideBall = true;
  float collideBallRadius = 0.12f;
  float collideBounce = 0.5f;
  float collideBounceMin = 0.3f;
  float collideBounceMax = 4.f;
  float collideBounceReturn = 9.f;
  float collideBounceRumble = 0.5f;
  bool collideHandCannon = true;
  bool collideHandLegs = true;
  bool collideCannonLegs = true;
  bool collideFingers = true;
  float collideHandSize = 0.04f;
  float collideThigh = 0.08f;
  float collideShin = 0.06f;
  float fingerCurlMax = 70.f;
  bool vrikCannonPhazonBody = true;
  float vrikAlignX = 0.016f, vrikAlignY = 0.037f, vrikAlignZ = 0.014f;
  float vrikAlignYaw = 0.f, vrikAlignPitch = 0.f, vrikAlignRoll = 0.f, vrikAlignScale = 1.f;
  float vrikFxScale = 1.5f;
  float vrikFxX = 0.015f;
  float vrikFxY = 0.045f;
  float vrikFxZ = 0.015f;
  float vrikFxBodyX = 0.f;
  float vrikFxBodyY = 0.02f;
  float vrikFxBodyZ = 0.f;
  bool vrikFollowHead = true;
  float vrikHeight = 175.f;
  float vrikPlayerHeight = 0.f;
  bool vrikNeckCap = true;
  bool rainSplashArms = true;
  bool rainSplashBody = true;
  float nearClip = 0.05f;
  float vrikNeckR = 0.08f;
  float vrikNeckSkirtR = 0.17f;
  float vrikNeckSkirtD = 0.12f;
  float vrikHandBack = 0.f;
  float vrikHandIn = 0.f;
  float vrikFakeSqueeze = 0.f, vrikFakeTrigger = 0.f, vrikFakeTrigTouch = 1.f, vrikFakeThumbTouch = 1.f;
  float vrikFakeGrab = -1.f;
  bool vrikFakeCycle = false;
};
PortVrHandTune sPortVrHandTune;
enum EPortSkill { kPS_Dash, kPS_Grapple, kPS_StompBomb, kPS_KickWave, kPS_WallKick, kPS_Mace, kPS_Count };
static bool PortSkillOpen(const CStateManager& mgr, EPortSkill skill) {
  static const CPlayerState::EItemType kItem[kPS_Count] = {
      CPlayerState::kIT_BoostBall,      CPlayerState::kIT_GrappleBeam, CPlayerState::kIT_MorphBallBombs,
      CPlayerState::kIT_WaveBeam,       CPlayerState::kIT_SpaceJumpBoots, CPlayerState::kIT_ChargeBeam};
  static const char* const kName[kPS_Count] = {"dash",      "grapple drag", "stomp bomb",
                                               "kick Wave blast", "wall kick", "mace"};
  static const char* const kItemName[kPS_Count] = {"Boost Ball", "Grapple Beam",    "Morph Ball Bombs",
                                                   "Wave Beam",  "Space Jump Boots", "Charge Beam"};
  static signed char sLast[kPS_Count] = {-1, -1, -1, -1, -1, -1};
  const CPlayerState* const state = mgr.GetPlayerState();
  const bool open = !sPortVrHandTune.skillLocks || (state != nullptr && state->HasPowerUp(kItem[skill]));
  if (sLast[skill] != (open ? 1 : 0)) {
    sLast[skill] = open ? 1 : 0;
    PortLog::Write("[vr] skill: %s %s (%s%s)\n", kName[skill], open ? "unlocked" : "locked", kItemName[skill],
                   sPortVrHandTune.skillLocks ? "" : ", skill_locks=0");
  }
  return open;
}
PortMetroidShotTune PortMetroidShotTuneNow() {
  const PortVrHandTune& t = sPortVrHandTune;
  return {t.metroid,        t.metroidTapSize,    t.metroidHoldMax,  t.metroidTwoHand,
          t.metroidShotGap, t.metroidTwoHandGap, t.metroidTapCharge};
}
PortTapAutofireTune PortTapAutofireTuneNow() {
  const PortVrHandTune& t = sPortVrHandTune;
  return {t.tapAutofire, t.tapAutofireTaps, t.tapAutofireGap, t.tapAutofireStart, t.tapAutofireRamp};
}
PortTriggerAxisTune PortTriggerAxisTuneNow() {
  const PortVrHandTune& t = sPortVrHandTune;
  return {t.triggerAutofire,  t.triggerPress,         t.triggerAutoFrom, t.triggerAutoFull, t.triggerAutoSlow,
          t.triggerChargeAt, t.triggerChargeRelease, t.triggerRearm,    t.triggerTwoHand,
          t.metroid && t.sword && t.sword2Pull > 0.f ? (t.sword2 ? t.sword2Pull : 2.f) : 0.f};
}
}
static bool PortVrShieldByPose() { return sPortVrHandTune.shieldPose || sPortVrHandTune.shieldBubble; }
float PortWallRicochetChance(bool concussive) {
  const PortVrHandTune& tune = sPortVrHandTune;
  return concussive && !tune.wallRicochetConcussive ? 0.f : tune.wallRicochet;
}
static float PortVrCannonCut() { return sPortVrHandTune.vrikCannonCut; }
static bool PortVrCannonDepth() { return sPortVrHandTune.vrikCannonDepth; }
static bool sPortVrPhazonSuit = false;
static bool PortVrPhazonBody() { return sPortVrHandTune.vrikCannonPhazonBody && sPortVrPhazonSuit; }
static bool PortVrCannonHide() {
  return PortVrPhazonBody() || (sPortVrHandTune.vrikCannonHide && !sPortVrHandTune.vrikCannonBoth);
}
static CTransform4f PortVrCannonAlign(int suit) {
  const PortVrHandTune& t = sPortVrHandTune;
  PortDreadSamus::CannonFit fit;
  const float toModel = PortDreadSamus::FirstPersonCannonFit(suit, fit) ? fit.scale : 1.f;
  return CTransform4f::Translate(CVector3f(t.vrikAlignX, t.vrikAlignY, t.vrikAlignZ) * toModel) *
         CTransform4f::RotateX(CRelAngle::FromDegrees(t.vrikAlignYaw)) *
         CTransform4f::RotateZ(CRelAngle::FromDegrees(t.vrikAlignPitch)) *
         CTransform4f::RotateY(CRelAngle::FromDegrees(t.vrikAlignRoll)) *
         CTransform4f::Scale(std::clamp(t.vrikAlignScale, 0.2f, 5.f));
}
static CVector3f PortVrFxOffset() {
  const PortVrHandTune& t = sPortVrHandTune;
  return PortVrCannonHide() ? CVector3f(t.vrikFxBodyX, t.vrikFxBodyY, t.vrikFxBodyZ)
                            : CVector3f(t.vrikFxX, t.vrikFxY, t.vrikFxZ);
}

static SamusCannonFx::State sPortCannonFx;
static bool sPortCannonFxSeen = false;
static double sPortCannonFxChargedAt = -1.0;
static double PortCannonFxNow() {
  static const std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
  return std::chrono::duration< double >(std::chrono::steady_clock::now() - t0).count();
}
static int PortCannonFxBeam(int beam, bool phazon) {
  if (phazon) {
    return SamusCannonFx::kPhazon;
  }
  switch (beam) {
  case CPlayerState::kBI_Ice:
    return SamusCannonFx::kIce;
  case CPlayerState::kBI_Wave:
    return SamusCannonFx::kWave;
  case CPlayerState::kBI_Plasma:
    return SamusCannonFx::kPlasma;
  case CPlayerState::kBI_Phazon:
    return SamusCannonFx::kPhazon;
  default:
    return SamusCannonFx::kPower;
  }
}
static void PortCannonFxTrack(int beam, float charge, bool charged) {
  SamusCannonFx::State& st = sPortCannonFx;
  const double now = PortCannonFxNow();
  if (!sPortCannonFxSeen) {
    sPortCannonFxSeen = true;
    st.beam = beam;
  }
  if (beam != st.beam) {
    st.swapFrom = st.beam;
    st.swapTo = beam;
    st.swapT = now;
    st.beam = beam;
    sPortCannonFxChargedAt = -1.0;
    PortLog::Write("[vr] cannon fx: swap %d -> %d\n", st.swapFrom, st.swapTo);
  }
  static bool sHidden = false;
  const bool hidden = PortCannonAnim::HideTipFx();
  if (sHidden && !hidden) {
    st.swapFrom = st.swapTo = st.beam;
    st.swapT = now;
    PortLog::Write("[vr] cannon fx: the flaps closed, the tip effect summoned back (beam %d)\n", st.beam);
  }
  sHidden = hidden;
  st.charge = std::clamp(double(charge), 0.0, 1.0);
  if (!charged) {
    sPortCannonFxChargedAt = -1.0;
  } else if (sPortCannonFxChargedAt < 0.0) {
    sPortCannonFxChargedAt = now;
  }
}
static void PortCannonFxShot(bool charged) {
  sPortCannonFx.shotT = PortCannonFxNow();
  sPortCannonFx.shotCharged = charged;
  PortCannonAnim::Shot(charged);
  if (charged) {
    sPortVrKickGrace = sPortVrGrabKickHoldTune;
    sPortVrKickKeptLogged = false;
  }
}
static void PortCannonFxMissile() {
  sPortCannonFx.missileT = PortCannonFxNow();
  PortCannonAnim::Missile();
  sPortVrKickGrace = sPortVrGrabKickHoldTune;
  sPortVrKickKeptLogged = false;
}
namespace {
std::filesystem::file_time_type sPortVrHandTuneStamp{};
bool sPortVrHandTuneSeen = false;
int sPortVrHandTuneTick = 0;
bool sPortVrHandBoneMissingLogged = false;

bool PortVrMaceFlingTuneKey(PortVrHandTune& tune, const std::string& key, const std::string& value,
                            float number) {
  if (key == "mace_fling") tune.maceFling = value != "0";
  else if (key == "mace_fling_pirate_m" && number >= 0.f) tune.maceFlingPirateM = number;
  else if (key == "mace_fling_small_m" && number >= 0.f) tune.maceFlingSmallM = number;
  else if (key == "mace_fling_large_m" && number >= 0.f) tune.maceFlingLargeM = number;
  else if (key == "mace_fling_small_size" && number >= 0.f) tune.maceFlingSmallSize = number;
  else if (key == "mace_fling_large_size" && number > 0.f) tune.maceFlingLargeSize = number;
  else if (key == "mace_fling_boss_m" && number >= 0.f) tune.maceFlingBossM = number;
  else if (key == "mace_fling_lift" && number >= 0.f) tune.maceFlingLift = number;
  else if (key == "mace_fling_gravity" && number > 0.f) tune.maceFlingGravity = number;
  else if (key == "mace_ultra_explodes") tune.maceUltraExplodes = value != "0";
  else if (key == "fling_freeze") tune.flingFreeze = value != "0";
  else if (key == "grab_freeze") tune.grabFreeze = value != "0";
  else if (key == "hang_freeze") tune.hangFreeze = value != "0";
  else if (key == "fling_spin") tune.flingSpin = number;
  else if (key == "fling_freeze_after" && number >= 0.f) tune.flingFreezeAfter = number;
  else if (key == "fling_ragdoll") tune.flingRagdoll = value != "0";
  else if (key == "fling_ragdoll_min_m" && number >= 0.f) tune.flingRagdollMinM = number;
  else return false;
  return true;
}

bool PortVrKickStompTuneKey(PortVrHandTune& tune, const std::string& key, const std::string& value, float number) {
  if (key == "stomp_drops_bomb") tune.stompDropsBomb = value != "0";
  else if (key == "stomp_ground_bomb_size" && number > 0.f) tune.stompGroundBombSize = number;
  else if (key == "stomp_ground_bomb_damage" && number >= 0.f) tune.stompGroundBombDamage = number;
  else if (key == "kick_wave") tune.kickWave = value != "0";
  else if (key == "kick_wave_size" && number > 0.f) tune.kickWaveSize = number;
  else if (key == "kick_wave_damage" && number >= 0.f) tune.kickWaveDamage = number;
  else if (key == "kick_dash") tune.kickDash = value != "0";
  else if (key == "kick_dash_speed" && number > 0.f) tune.kickDashSpeed = number;
  else if (key == "kick_dash_hold" && number >= 0.f) tune.kickDashHold = number;
  else if (key == "kick_dash_max_time" && number > 0.f) tune.kickDashMaxTime = number;
  else if (key == "kick_dash_max_m" && number >= 0.f) tune.kickDashMaxM = number;
  else if (key == "kick_dash_immune") tune.kickDashImmune = value != "0";
  else if (key == "kick_dash_fling_per_m" && number >= 0.f) tune.kickDashFlingPerM = number;
  else if (key == "kick_dash_fling_max" && number >= 0.f) tune.kickDashFlingMax = number;
  else return false;
  return true;
}

#include "port_vr_tune_baseline.inc"
bool sPortVrHandTuneApplied = false;

void PortVrHandTuneLines(PortVrHandTune& tune, int& dreadCannon, std::istream& in) {
  std::string line;
  while (std::getline(in, line)) {
    const std::string::size_type eq = line.find('=');
    if (line.empty() || line[0] == '#' || eq == std::string::npos) {
      continue;
    }
    std::string key = line.substr(0, eq);
    std::string value = line.substr(eq + 1);
    while (!key.empty() && (key.back() == ' ' || key.back() == '\t')) key.pop_back();
    while (!value.empty() && (value.front() == ' ' || value.front() == '\t')) value.erase(0, 1);
    while (!value.empty() && (value.back() == ' ' || value.back() == '\r' || value.back() == '\t'))
      value.pop_back();
    const float number = static_cast< float >(std::atof(value.c_str()));
    if (key == "enabled") tune.enabled = value != "0";
    else if (key == "orient") tune.orientModel = value != "bone";
    else if (key == "bone") tune.bone = value;
    else if (key == "yaw") tune.yaw = number;
    else if (key == "pitch") tune.pitch = number;
    else if (key == "roll") tune.roll = number;
    else if (key == "x") tune.x = number;
    else if (key == "y") tune.y = number;
    else if (key == "z") tune.z = number;
    else if (key == "cut") tune.cut = number;
    else if (key == "frame") tune.frameAim = value != "grip";
    else if (key == "lasso") tune.lasso = value != "0";
    else if (key == "lasso_range") tune.lassoRange = number;
    else if (key == "lasso_pull") tune.lassoPull = number;
    else if (key == "lasso_shock") tune.lassoShock = number;
    else if (key == "lasso_cone") tune.lassoCone = number;
    else if (key == "grab_radius" && number > 0.f) tune.grabRadius = number;
    else if (key == "lasso_speed" && number > 0.f) tune.lassoSpeed = number;
    else if (key == "lasso_drag_speed" && number > 0.f) tune.lassoDragSpeed = number;
    else if (key == "lasso_min") tune.lassoMin = number;
    else if (key == "lasso_to_grab") tune.lassoToGrab = value != "0";
    else if (key == "missile_scale" && number > 0.f) tune.missileScale = number;
    else if (key == "missile_scale_twohand" && number > 0.f) tune.missileScaleTwoHand = number;
    else if (key == "mace") tune.mace = value != "0";
    else if (key == "mace_radius" && number > 0.f) tune.maceRadius = number;
    else if (key == "mace_speed") tune.maceSpeed = number;
    else if (key == "mace_cooldown") tune.maceCooldown = number;
    else if (key == "mace_bosses") tune.maceBosses = value != "0";
    else if (key == "mace_size" && number > 0.f) tune.maceSize = number;
    else if (key == "mace_knockback" && number > 0.f) tune.maceKnockback = number;
    else if (key == "mace_delay" && number >= 0.f) tune.maceDelay = number;
    else if (PortVrMaceFlingTuneKey(tune, key, value, number)) {}
    else if (key == "cannon_mirror") gPortVrCannonMirror = value != "0";
    else if (key == "cannon_mesh_roll") gPortVrCannonMeshRoll = std::strtof(value.c_str(), nullptr);
    else if (key == "recoil_scale") gPortVrRecoilScale = std::max(0.f, std::strtof(value.c_str(), nullptr));
    else if (key == "muzzle_fx_ahead") gPortVrMuzzleFxAhead = std::strtof(value.c_str(), nullptr);
    else if (key == "charge_speed" && number > 0.f) gPortChargeSpeed = number;
    else if (key == "missile_expansion" && number >= 1.f) CPlayerState::PortSetMissileExpansion(int(number));
    else if (key == "dread_cannon") dreadCannon = value != "0" ? 1 : 0;
    else if (key == "rain_splash_alpha" && number >= 0.f) gPortVrRainSplashAlpha = number;
    else if (key == "rain_splash_width" && number > 0.f) gPortVrRainSplashWidth = number;
    else if (key == "mace_beam_extras") tune.maceBeamExtras = value != "0";
    else if (key == "mace_bomb") tune.maceBomb = value != "0";
    else if (key == "stomp_bomb") tune.stompBomb = value != "0";
    else if (key == "smash_size_twohand" && number > 0.f) tune.smashSizeTwoHand = number;
    else if (key == "grab_box") tune.grabBox = value != "0";
    else if (key == "grab_margin" && number >= 0.f) tune.grabMargin = number;
    else if (key == "grab_anchor") tune.grabAnchor = value != "0";
    else if (key == "grab_release" && number > 0.f) tune.grabRelease = number;
    else if (key == "grab_kick_hold" && number >= 0.f) tune.grabKickHold = number;
    else if (key == "grab_fingers") tune.grabFingers = value != "0";
    else if (key == "grab_all_fingers") tune.grabAllFingers = value != "0";
    else if (key == "grab_snap") tune.grabSnap = value != "0";
    else if (key == "grab_palm" && number >= 0.f) tune.grabPalm = number;
    else if (key == "grab_snap_max" && number >= 0.f) tune.grabSnapMax = number;
    else if (key == "grab_hold" && number >= 0.f) tune.grabHold = number;
    else if (key == "mace_scenery") tune.maceScenery = value != "0";
    else if (key == "mace_boxes") tune.maceBoxes = value != "0";
    else if (key == "tap_autofire") tune.tapAutofire = value != "0";
    else if (key == "tap_autofire_taps" && number >= 2.f) tune.tapAutofireTaps = static_cast< int >(number);
    else if (key == "tap_autofire_gap" && number > 0.f) tune.tapAutofireGap = number;
    else if (key == "tap_autofire_start" && number > 0.f && number <= 1.f) tune.tapAutofireStart = number;
    else if (key == "tap_autofire_ramp" && number >= 0.f) tune.tapAutofireRamp = number;
    else if (key == "trigger_autofire") tune.triggerAutofire = value != "0";
    else if (key == "trigger_press" && number > 0.f && number < 1.f) tune.triggerPress = number;
    else if (key == "trigger_auto_from" && number > 0.f && number < 1.f) tune.triggerAutoFrom = number;
    else if (key == "trigger_auto_full" && number > 0.f && number <= 1.f) tune.triggerAutoFull = number;
    else if (key == "trigger_auto_slow" && number > 0.f && number <= 1.f) tune.triggerAutoSlow = number;
    else if (key == "trigger_charge_at" && number > 0.f && number <= 1.f) tune.triggerChargeAt = number;
    else if (key == "trigger_charge_release" && number > 0.f && number < 1.f) tune.triggerChargeRelease = number;
    else if (key == "trigger_rearm" && number >= 0.f) tune.triggerRearm = number;
    else if (key == "trigger_two_hand" && number > 0.f) tune.triggerTwoHand = number;
    else if (key == "mace_scenery_cooldown") tune.maceSceneryCooldown = number;
    else if (key == "mace_scenery_radius" && number > 0.f) tune.maceSceneryRadius = number;
    else if (key == "smash") tune.smash = value != "0";
    else if (key == "smash_size" && number > 0.f) tune.smashSize = number;
    else if (key == "smash_damage" && number > 0.f) tune.smashDamage = number;
    else if (key == "smash_angle" && number > 0.f) tune.smashAngle = number;
    else if (key == "smash_air") tune.smashAir = number;
    else if (key == "swing_sound") tune.swingSound = value != "0";
    else if (key == "swing_start") tune.swingStart = number;
    else if (key == "swing_full" && number > 0.f) tune.swingFull = number;
    else if (key == "swing_pitch") tune.swingPitch = number < 0.f ? 0.f : (number > 1.f ? 1.f : number);
    else if (key == "shot_rumble") tune.shotRumble = number;
    else if (key == "ball_glow_scale" && number > 0.f) tune.ballGlowScale = number;
    else if (key == "roll_max" && number >= 0.f) tune.rollMax = number;
    else if (key == "roll_from") tune.rollFrom = number;
    else if (key == "roll_to") tune.rollTo = number;
    else if (key == "roll_side") tune.rollSide = number > 0.5f ? 1 : (number < -0.5f ? -1 : 0);
    else if (key == "roll_relative") tune.rollRelative = value != "0";
    else if (key == "roll_relative_max" && number >= 0.f) tune.rollRelativeMax = number;
    else if (key == "roll_speed" && number > 0.f) tune.rollSpeed = number;
    else if (key == "roll_smooth" && number >= 0.f) tune.rollSmooth = number;
    else if (key == "roll_deadband" && number >= 0.f) tune.rollDeadband = number;
    else if (key == "roll_min_radius" && number >= 0.f) tune.rollMinRadius = number;
    else if (key == "roll_live") tune.rollLive = value != "0";
    else if (key == "dash") tune.dash = value != "0";
    else if (key == "dash_distance" && number > 0.f) tune.dashDistance = number;
    else if (key == "dash_time" && number > 0.f) tune.dashTime = number;
    else if (key == "dash_cooldown" && number >= 0.f) tune.dashCooldown = number;
    else if (key == "dash_exit_speed" && number >= 0.f) tune.dashExitSpeed = number;
    else if (key == "dash_glow_xy" && number > 0.f) tune.dashGlowXY = number;
    else if (key == "dash_glow_z" && number > 0.f) tune.dashGlowZ = number;
    else if (key == "dash_glow_height") tune.dashGlowHeight = number;
    else if (key == "dash_glow_fade" && number >= 0.f) tune.dashGlowFade = number;
    else if (key == "dash_glow_r" && number >= 0.f) tune.dashGlowR = number;
    else if (key == "dash_glow_g" && number >= 0.f) tune.dashGlowG = number;
    else if (key == "dash_glow_b" && number >= 0.f) tune.dashGlowB = number;
    else if (key == "stomp") tune.stomp = value != "0";
    else if (key == "stomp_size" && number > 0.f) tune.stompSize = number;
    else if (key == "stomp_damage" && number >= 0.f) tune.stompDamage = number;
    else if (key == "stomp_cooldown" && number >= 0.f) tune.stompCooldown = number;
    else if (key == "kick") tune.kick = number != 0.f;
    else if (key == "kick_stick" && number >= 0.f) tune.kickStick = number;
    else if (key == "kick_speed" && number >= 0.f) tune.kickSpeed = number;
    else if (key == "kick_hit_at" && number >= 0.f) tune.kickHitAt = number;
    else if (key == "kick_time" && number > 0.05f) tune.kickTime = number;
    else if (key == "kick_reach" && number >= 0.f) tune.kickReach = number;
    else if (key == "kick_height" && number >= 0.f) tune.kickHeight = number;
    else if (key == "kick_damage" && number >= 0.f) tune.kickDamage = number;
    else if (key == "kick_size" && number > 0.f) tune.kickSize = number;
    else if (key == "kick_push" && number >= 0.f) tune.kickPush = number;
    else if (key == "kick_test") tune.kickTest = number != 0.f;
    else if (PortVrKickStompTuneKey(tune, key, value, number)) {}
    else if (key == "stomp_raise" && number >= 0.f) tune.stompRaise = number;
    else if (key == "stomp_drop_speed" && number > 0.f) tune.stompDropSpeed = number;
    else if (key == "stomp_accel" && number >= 0.f) tune.stompAccel = number;
    else if (key == "stomp_drop_max" && number > 0.f) tune.stompDropMax = number;
    else if (key == "stomp_wave") tune.stompWave = value != "0";
    else if (key == "stomp_wave_from" && number >= 0.f) tune.stompWaveFrom = number;
    else if (key == "stomp_wave_per_metre" && number >= 0.f) tune.stompWavePerMetre = number;
    else if (key == "stomp_wave_max_at" && number >= 0.f) tune.stompWaveMaxAt = number;
    else if (key == "stomp_burst_size" && number > 0.f) tune.stompBurstSize = number;
    else if (key == "stomp_burst_damage" && number >= 0.f) tune.stompBurstDamage = number;
    else if (key == "kick_pitch_min") tune.kickPitchMin = number;
    else if (key == "kick_pitch_max") tune.kickPitchMax = number;
    else if (key == "stomp_forward") tune.stompForward = number;
    else if (key == "stomp_side") tune.stompSide = number;
    else if (key == "stomp_leg") tune.stompLeg = value != "0";
    else if (key == "stomp_lift") tune.stompLift = number;
    else if (key == "stomp_slam" && number >= 0.f) tune.stompSlam = number;
    else if (key == "stomp_hold" && number >= 0.f) tune.stompHold = number;
    else if (key == "stomp_retract" && number >= 0.f) tune.stompRetract = number;
    else if (key == "shield") tune.shield = value != "0";
    else if (key == "shield_width" && number > 0.f) tune.shieldWidth = number;
    else if (key == "shield_height" && number > 0.f) tune.shieldHeight = number;
    else if (key == "shield_top" && number >= 0.f) tune.shieldTop = number;
    else if (key == "shield_wing" && number >= 0.f) tune.shieldWing = number;
    else if (key == "shield_wing_angle") tune.shieldWingAngle = number;
    else if (key == "shield_lines" && number >= 0.f) tune.shieldLines = static_cast< int >(number);
    else if (key == "shield_pose") tune.shieldPose = value != "0";
    else if (key == "shield_chest_radius" && number > 0.f) tune.shieldChestRadius = number;
    else if (key == "shield_chest_drop") tune.shieldChestDrop = number;
    else if (key == "shield_palm_deg" && number > 0.f) tune.shieldPalmDeg = number;
    else if (key == "shield_back") tune.shieldBack = number;
    else if (key == "shield_speed" && number >= 0.f) tune.shieldSpeed = number;
    else if (key == "shield_bubble") tune.shieldBubble = value != "0";
    else if (key == "shield_bubble_radius" && number > 0.f) tune.shieldBubbleRadius = number;
    else if (key == "shield_bubble_center") tune.shieldBubbleCenter = number;
    else if (key == "shield_floor_height" && number >= 0.f) tune.shieldFloorHeight = number;
    else if (key == "shield_bubble_face" && number >= 0.f) tune.shieldBubbleFace = number;
    else if (key == "climb") tune.climb = value != "0";
    else if (key == "climb_reach" && number > 0.f) tune.climbReach = number;
    else if (key == "climb_range" && number >= 0.f) tune.climbRange = number;
    else if (key == "climb_beam") tune.climbBeam = value != "0";
    else if (key == "climb_max_speed" && number > 0.f) tune.climbMaxSpeed = number;
    else if (key == "climb_fling" && number >= 0.f) tune.climbFling = number;
    else if (key == "climb_fling_max" && number >= 0.f) tune.climbFlingMax = number;
    else if (key == "climb_fling_min" && number >= 0.f) tune.climbFlingMin = number;
    else if (key == "climb_cooldown" && number >= 0.f) tune.climbCooldown = number;
    else if (key == "climb_carry" && number >= 0.f) tune.climbCarry = number;
    else if (key == "wallkick") tune.wallKick = value != "0";
    else if (key == "wallkick_power" && number > 0.f) tune.wallKickPower = number;
    else if (key == "wallkick_angle" && number > 0.f) tune.wallKickAngle = number;
    else if (key == "wallkick_cooldown" && number >= 0.f) tune.wallKickCooldown = number;
    else if (key == "climb_small_size" && number >= 0.f) tune.climbSmallSize = number;
    else if (key == "climb_throw" && number >= 0.f) tune.climbThrow = number;
    else if (key == "climb_throw_max" && number >= 0.f) tune.climbThrowMax = number;
    else if (key == "climb_throw_damage" && number >= 0.f) tune.climbThrowDamage = number;
    else if (key == "climb_burst_size" && number >= 0.f) tune.climbBurstSize = number;
    else if (key == "climb_burst_grab") tune.climbBurstGrab = value != "0";
    else if (key == "climb_burst_throw") tune.climbBurstThrow = value != "0";
    else if (key == "climb_rumble" && number >= 0.f) tune.climbRumble = number;
    else if (key == "drain") tune.drain = value != "0";
    else if (key == "drain_heal" && number >= 0.f) tune.drainHeal = number;
    else if (key == "drain_interval" && number >= 0.02f) tune.drainInterval = number;
    else if (key == "drain_damage" && number >= 0.f) tune.drainDamage = number;
    else if (key == "drain_beam") tune.drainBeam = value != "0";
    else if (key == "drain_curve" && number >= 0.f) tune.drainCurve = number;
    else if (key == "drain_rumble" && number >= 0.f) tune.drainRumble = number;
    else if (key == "metroid") tune.metroid = value != "0";
    else if (key == "metroid_bind" && number >= 0.f) tune.metroidBind = static_cast< int >(number);
    else if (key == "metroid_free") tune.metroidFree = value != "0";
    else if (key == "skill_locks") tune.skillLocks = value != "0";
    else if (key == "metroid_phazon") tune.metroidPhazon = value != "0";
    else if (key == "metroid_aura") tune.metroidAura = value != "0";
    else if (key == "metroid_fill" && number >= 0.f) tune.metroidFill = number;
    else if (key == "metroid_fill_enemy" && number >= 0.f) tune.metroidFillEnemy = number;
    else if (key == "metroid_time" && number >= 1.f) tune.metroidTime = number;
    else if (key == "metroid_refill") tune.metroidRefill = value != "0";
    else if (key == "metroid_burst" && number >= 0.f) tune.metroidBurst = number;
    else if (key == "metroid_tap_size" && number > 0.f) tune.metroidTapSize = number;
    else if (key == "metroid_tap_charge" && number > 0.f && number <= 1.f) tune.metroidTapCharge = number;
    else if (key == "metroid_hold_max" && number > 0.f) tune.metroidHoldMax = number;
    else if (key == "metroid_twohand" && number > 0.f) tune.metroidTwoHand = number;
    else if (key == "metroid_shot_gap" && number >= 0.f) tune.metroidShotGap = number;
    else if (key == "metroid_twohand_gap" && number >= 0.f) tune.metroidTwoHandGap = number;
    else if (key == "sword") tune.sword = value != "0";
    else if (key == "sword_delay" && number >= 0.f) tune.swordDelay = number;
    else if (key == "sword_length" && number > 0.f) tune.swordLength = number;
    else if (key == "sword_radius" && number >= 0.f) tune.swordRadius = number;
    else if (key == "sword_width" && number > 0.f) tune.swordWidth = number;
    else if (key == "sword_dps" && number >= 0.f) tune.swordDps = number;
    else if (key == "sword_tick" && number >= 0.02f) tune.swordTick = number;
    else if (key == "sword_drain" && number >= 0.f) tune.swordDrain = number;
    else if (key == "sword_push_m" && number >= 0.f) tune.swordPushM = number;
    else if (key == "sword_push_every" && number >= 0.f) tune.swordPushEvery = number;
    else if (key == "sword2_pull" && number >= 0.f && number < 1.f) tune.sword2Pull = number;
    else if (key == "sword2_fling" && number >= 0.f) tune.sword2Fling = number;
    else if (key == "sword2") tune.sword2 = value != "0";
    else if (key == "sword2_delay" && number >= 0.f) tune.sword2Delay = number;
    else if (key == "sword2_length" && number > 0.f) tune.sword2Length = number;
    else if (key == "sword2_radius" && number >= 0.f) tune.sword2Radius = number;
    else if (key == "sword2_dps" && number >= 0.f) tune.sword2Dps = number;
    else if (key == "stagger") tune.stagger = value != "0";
    else if (key == "stagger_time" && number >= 0.f) tune.staggerTime = number;
    else if (key == "punch") tune.punch = value != "0";
    else if (key == "punch_min_speed" && number >= 0.f) tune.punchMinSpeed = number;
    else if (key == "punch_damage_speed" && number >= 0.f) tune.punchDamageSpeed = number;
    else if (key == "punch_full_speed" && number > 0.f) tune.punchFullSpeed = number;
    else if (key == "punch_max_speed" && number > 0.f) tune.punchMaxSpeed = number;
    else if (key == "punch_push" && number >= 0.f) tune.punchPush = number;
    else if (key == "punch_cooldown" && number >= 0.f) tune.punchCooldown = number;
    else if (key == "punch_hand_radius" && number >= 0.f) tune.punchHandRadius = number;
    else if (key == "punch_cannon_radius" && number >= 0.f) tune.punchCannonRadius = number;
    else if (key == "punch_cannon_length" && number >= 0.f) tune.punchCannonLength = number;
    else if (key == "vrik") tune.vrik = number != 0.f;
    else if (key == "vrik_fake") tune.vrikFake = number != 0.f;
    else if (key == "vrik_back") tune.vrikBack = number;
    else if (key == "vrik_scale" && number > 0.1f) tune.vrikScale = number;
    else if (key == "vrik_wrist_back") tune.vrikWristBack = number;
    else if (key == "vrik_elbow_back") tune.vrikElbowBack = number;
    else if (key == "vrik_cannon") tune.vrikCannon = number != 0.f;
    else if (key == "vrik_cannon_cut") tune.vrikCannonCut = number;
    else if (key == "vrik_fake_left_x") tune.vrikFakeLeftX = number;
    else if (key == "vrik_fake_left_y") tune.vrikFakeLeftY = number;
    else if (key == "vrik_fake_left_z") tune.vrikFakeLeftZ = number;
    else if (key == "vrik_fake_crouch") tune.vrikFakeCrouch = number;
    else if (key == "vrik_step_distance" && number > 0.02f) tune.vrikStepDistance = number;
    else if (key == "vrik_step_time" && number > 0.05f) tune.vrikStepTime = number;
    else if (key == "vrik_step_lift" && number >= 0.f) tune.vrikStepLift = number;
    else if (key == "vrik_turn_deadzone" && number >= 0.f) tune.vrikTurnDeadzone = number;
    else if (key == "vrik_turn_speed" && number >= 0.f) tune.vrikTurnSpeed = number;
    else if (key == "vrik_hand") tune.vrikHand = number != 0.f;
    else if (key == "vrik_terrain") tune.vrikTerrain = number != 0.f;
    else if (key == "vrik_cannon_depth") tune.vrikCannonDepth = number != 0.f;
    else if (key == "vrik_cannon_hide") tune.vrikCannonHide = number != 0.f;
    else if (key == "vrik_cannon_fx") tune.vrikCannonFx = number != 0.f;
    else if (key == "vrik_fx_marker") tune.vrikFxMarker = number != 0.f;
    else if (key == "vrik_cannon_both") tune.vrikCannonBoth = number != 0.f;
    else if (key == "collide_cannon") tune.collideCannon = number != 0.f;
    else if (key == "collide_hand") tune.collideHand = number != 0.f;
    else if (key == "collide_cannon_radius") tune.collideCannonRadius = number;
    else if (key == "collide_hand_radius") tune.collideHandRadius = number;
    else if (key == "collide_release") tune.collideRelease = number;
    else if (key == "collide_ball") tune.collideBall = value != "0";
    else if (key == "collide_ball_radius" && number >= 0.f) tune.collideBallRadius = number;
    else if (key == "collide_bounce" && number >= 0.f) tune.collideBounce = number;
    else if (key == "collide_bounce_min" && number >= 0.f) tune.collideBounceMin = number;
    else if (key == "collide_bounce_max" && number >= 0.f) tune.collideBounceMax = number;
    else if (key == "collide_bounce_return" && number > 0.f) tune.collideBounceReturn = number;
    else if (key == "collide_bounce_rumble" && number >= 0.f) tune.collideBounceRumble = number;
    else if (key == "collide_hand_cannon") tune.collideHandCannon = value != "0";
    else if (key == "collide_hand_legs") tune.collideHandLegs = value != "0";
    else if (key == "collide_cannon_legs") tune.collideCannonLegs = value != "0";
    else if (key == "collide_fingers") tune.collideFingers = value != "0";
    else if (key == "collide_hand_size" && number >= 0.f) tune.collideHandSize = number;
    else if (key == "collide_thigh" && number >= 0.f) tune.collideThigh = number;
    else if (key == "collide_shin" && number >= 0.f) tune.collideShin = number;
    else if (key == "finger_curl_max" && number >= 0.f) tune.fingerCurlMax = number;
    else if (key == "vrik_cannon_phazon_body") tune.vrikCannonPhazonBody = number != 0.f;
    else if (key == "vrik_align_x") tune.vrikAlignX = number;
    else if (key == "vrik_align_y") tune.vrikAlignY = number;
    else if (key == "vrik_align_z") tune.vrikAlignZ = number;
    else if (key == "vrik_align_yaw") tune.vrikAlignYaw = number;
    else if (key == "vrik_align_pitch") tune.vrikAlignPitch = number;
    else if (key == "vrik_align_roll") tune.vrikAlignRoll = number;
    else if (key == "vrik_align_scale") tune.vrikAlignScale = number;
    else if (key == "vrik_fx_scale") tune.vrikFxScale = number;
    else if (key == "vrik_fx_x") tune.vrikFxX = number;
    else if (key == "vrik_fx_y") tune.vrikFxY = number;
    else if (key == "vrik_fx_z") tune.vrikFxZ = number;
    else if (key == "vrik_fx_body_x") tune.vrikFxBodyX = number;
    else if (key == "vrik_fx_body_y") tune.vrikFxBodyY = number;
    else if (key == "vrik_fx_body_z") tune.vrikFxBodyZ = number;
    else if (key == "vrik_follow_head") tune.vrikFollowHead = number != 0.f;
    else if (key == "vrik_height" && number >= 100.f && number <= 250.f) tune.vrikHeight = number;
    else if (key == "vrik_player_height" && (number == 0.f || (number >= 100.f && number <= 250.f)))
      tune.vrikPlayerHeight = number;
    else if (key == "vrik_neck_cap") tune.vrikNeckCap = number != 0.f;
    else if (key == "rain_splash_arms") tune.rainSplashArms = number != 0.f;
    else if (key == "rain_splash_body") tune.rainSplashBody = number != 0.f;
    else if (key == "near_clip" && number >= 0.f) tune.nearClip = number;
    else if (key == "vrik_neck_r" && number > 0.f) tune.vrikNeckR = number;
    else if (key == "vrik_neck_skirt_r" && number > 0.f) tune.vrikNeckSkirtR = number;
    else if (key == "vrik_neck_skirt_d" && number >= 0.f) tune.vrikNeckSkirtD = number;
    else if (key == "vrik_hand_back") tune.vrikHandBack = number;
    else if (key == "vrik_hand_in") tune.vrikHandIn = number;
    else if (key == "vrik_fake_squeeze") tune.vrikFakeSqueeze = number;
    else if (key == "vrik_fake_grab") tune.vrikFakeGrab = number;
    else if (key == "vrik_fake_trigger") tune.vrikFakeTrigger = number;
    else if (key == "vrik_fake_trig_touch") tune.vrikFakeTrigTouch = number;
    else if (key == "vrik_fake_thumb_touch") tune.vrikFakeThumbTouch = number;
    else if (key == "vrik_fake_cycle") tune.vrikFakeCycle = number != 0.f;
    else if (key == "shield_forward") tune.shieldForward = number;
    else if (key == "shield_push" && number >= 0.f) tune.shieldPush = number;
    else if (key == "wall_ricochet" && number >= 0.f) tune.wallRicochet = number;
    else if (key == "wall_ricochet_concussive") tune.wallRicochetConcussive = value != "0";
    else if (key == "shield_push_cooldown" && number >= 0.f) tune.shieldPushCooldown = number;
    else if (key == "shield_alpha" && number >= 0.f) tune.shieldAlpha = number;
    else if (key == "shield_flash" && number >= 0.f) tune.shieldFlash = number;
    else if (key == "shield_flash_time" && number > 0.f) tune.shieldFlashTime = number;
    else if (key == "stomp_leg_back") tune.stompLegBack = number;
    else if (key == "stomp_leg_left") tune.stompLegLeft = number;
    else if (key == "dash_immune_after" && number >= 0.f) tune.dashImmuneAfter = number;
    else if (key == "dash_follow_speed" && number >= 0.f) tune.dashFollowSpeed = number;
    else if (key == "dash_orbit") tune.dashOrbit = value != "0";
    else if (key == "dash_orbit_deg" && number > 0.f) tune.dashOrbitDeg = number;
    else if (key == "autofire_rumble") tune.autofireRumble = number;
    else if (key == "visor_steam_upright") tune.visorSteamUpright = value != "0";
    else if (PortVrHelmet::TuneKey(key.c_str(), number)) {}
    else if (PortVrLaser::TuneKey(key, value, number)) {}
    else if (PortCannonAnim::TuneKey(key.c_str(), number)) {}
    else if (PortRoomEnv::VrThermalTuneKey(key.c_str(), number)) {}
  }
}

void PortVrReloadHandTune() {
  if (sPortVrHandTuneApplied && ++sPortVrHandTuneTick < 30) {
    return;
  }
  sPortVrHandTuneTick = 0;
  static const std::filesystem::path path = [] {
    const std::string utf8 = PortPaths::UserFolder() + "vr_hand_tune.txt";
    return std::filesystem::path(reinterpret_cast< const char8_t* >(utf8.c_str()));
  }();
  std::error_code error;
  const std::filesystem::file_time_type stamp = std::filesystem::last_write_time(path, error);
  std::ifstream in;
  if (!error && !(sPortVrHandTuneSeen && stamp == sPortVrHandTuneStamp)) {
    in.open(path);
  }
  const bool opened = in.is_open();
  if (!opened && sPortVrHandTuneApplied) {
    return;
  }
  sPortVrHandTuneApplied = true;
  if (opened) {
    sPortVrHandTuneSeen = true;
    sPortVrHandTuneStamp = stamp;
  }
  PortVrHandTune tune;
  int dreadCannon = -1;
  static const int sBuiltInMissileExpansion = CPlayerState::PortMissileExpansion();
  CPlayerState::PortSetMissileExpansion(sBuiltInMissileExpansion);
  std::istringstream baseline(kPortVrTuneBaseline);
  PortVrHandTuneLines(tune, dreadCannon, baseline);
  if (opened) {
    PortVrHandTuneLines(tune, dreadCannon, in);
  }
  if (dreadCannon >= 0) {
    PortVrTuneDreadCannon(dreadCannon != 0);
  }
  PortRoomEnv::VrThermalTuneDone();
  PortVrHelmet::TuneDone();
  PortVrLaser::TuneDone();
  PortCannonAnim::SetTipFxOrigin(tune.vrikFxX, tune.vrikFxY, tune.vrikFxZ);
  PortCannonAnim::TuneDone();
  PortCannonAnim::SetFlatTest(tune.vrik && tune.vrikFake);
  CElementGen::PortSetHudMeshUpright(tune.visorSteamUpright);
  CGameCamera::PortSetNearClip(tune.nearClip);
  sPortVrHandTune = tune;
  sPortVrGrabRadiusTune = tune.grabRadius;
  sPortVrGrabBoxTune = tune.grabBox;
  sPortVrGrabMarginTune = tune.grabMargin;
  sPortVrGrabAnchorTune = tune.grabAnchor;
  sPortVrGrabReleaseTune = tune.grabRelease;
  sPortVrGrabKickHoldTune = tune.grabKickHold;
  sPortVrGrabHoldTune = tune.grabHold;
  sPortMissileScaleTune = tune.missileScale;
  sPortMissileScaleTwoHandTune = tune.missileScaleTwoHand;
  sPortVrHandBoneMissingLogged = false;
  PortLog::Write("[vr] hand tune: enabled %d, frame %s, orient %s, bone %s, rotation (%.1f, %.1f, "
                 "%.1f) deg, offset (%.3f, %.3f, %.3f) m, cut %.3f m; lasso %d, reach %.1f, pull %.1f, "
                 "shock %.1f s, cone %.0f deg, speed %.0f, drag speed %.0f, ends %.1f from Samus; grab "
                 "radius %.3f m; missiles x%.2f, two-handed x%.2f\n",
                 tune.enabled ? 1 : 0, tune.frameAim ? "aim" : "grip",
                 tune.orientModel ? "model" : "bone", tune.bone.c_str(), tune.yaw, tune.pitch,
                 tune.roll, tune.x, tune.y, tune.z, tune.cut, tune.lasso ? 1 : 0, tune.lassoRange,
                 tune.lassoPull, tune.lassoShock, tune.lassoCone, tune.lassoSpeed,
                 tune.lassoDragSpeed, tune.lassoMin, tune.grabRadius, tune.missileScale,
                 tune.missileScaleTwoHand);
}
}

float PortVrBallGlowScale() {
  return PortVr::VrImmersive() ? sPortVrHandTune.ballGlowScale : 1.f;
}

void CPlayerGun::PortVrUpdateFloatingHand(CStateManager& mgr) {
  PortVrReloadHandTune();
  const bool wasFloat = mPortVrFloatWanted;
  const CPlayer& player = *mgr.GetPlayer();
  CTransform4f grip = CTransform4f::Identity();
  CTransform4f aim = CTransform4f::Identity();
  bool trigger = false;
  float unitsPerMeter = 1.f;
  const bool wanted =
      sPortVrHandTune.enabled && PortVr::VrCannonTracked() &&
      player.GetGunHolsterState() == CPlayer::kGH_Drawn &&
      player.GetMorphballTransitionState() == CPlayer::kMS_Unmorphed &&
      !x740_grappleArm->IsGrappling() && !x740_grappleArm->IsSuitLoading() &&
      PortVr::VrOffHandGrip(player, mgr.GetCameraManager()->GetCurrentCameraTransform(mgr), grip,
                            trigger, unitsPerMeter, &aim) &&
      unitsPerMeter > 0.f;
  if (wanted && sPortVrHandTune.frameAim) {
    const CVector3f gripPosition = grip.GetTranslation();
    grip = aim;
    grip.SetTranslation(gripPosition);
  }
  mPortVrFloatWanted = wanted;
  mPortVrFloat = false;
  x740_grappleArm->PortSetWristClip(false, 0.f);
  if (!wanted) {
    if (wasFloat && !mPortVrGrab && x740_grappleArm->GetActive() &&
        !x740_grappleArm->IsGrappling()) {
      x740_grappleArm->ReturnToDefault(mgr, 0.f, false);
    }
    return;
  }
  if (!x740_grappleArm->GetActive()) {
    x740_grappleArm->EnterFreeLook(x835_25_inPhazonBeam ? 1 : x310_currentBeam,
                                   x73c_gunMotion->GetFreeLookSetId(), mgr);
  }
  if (mPortVrGrab) {
    x740_grappleArm->PortSetWristClip(true, sPortVrHandTune.cut * unitsPerMeter);
    return;
  }
  CTransform4f bone = CTransform4f::Identity();
  if (!x740_grappleArm->PortLocator(sPortVrHandTune.bone.c_str(), bone)) {
    if (!sPortVrHandBoneMissingLogged) {
      sPortVrHandBoneMissingLogged = true;
      PortLog::Write("[vr] hand tune: arm bone \"%s\" not found\n",
                     sPortVrHandTune.bone.c_str());
    }
    return;
  }
  if (sPortVrHandTune.orientModel) {
    bone = CTransform4f::Translate(bone.GetTranslation());
  }
  CTransform4f tune = CTransform4f::RotateZ(CRelAngle::FromDegrees(sPortVrHandTune.yaw)) *
                      CTransform4f::RotateX(CRelAngle::FromDegrees(sPortVrHandTune.pitch)) *
                      CTransform4f::RotateY(CRelAngle::FromDegrees(sPortVrHandTune.roll));
  tune.SetTranslation(CVector3f(sPortVrHandTune.x, sPortVrHandTune.y, sPortVrHandTune.z) *
                      unitsPerMeter);
  const CTransform4f mirror = PortVr::VrMirrorWeaponModels() ? CTransform4f::Scale(-1.f, 1.f, 1.f)
                                                             : CTransform4f::Identity();
  mPortVrFloatXf = grip * tune * bone.GetInverse() * mirror;
  mPortVrFloat = true;
  x740_grappleArm->PortSetWristClip(true, sPortVrHandTune.cut * unitsPerMeter);
}

namespace {
constexpr float kPortLassoSqueeze = 0.f;
constexpr float kPortLassoMaxTime = 3.f;
constexpr float kPortLassoKnockBack = 5.f;
const CMaterialFilter kPortLassoWallFilter = CMaterialFilter::MakeIncludeExclude(
    CMaterialList(kMT_Solid), CMaterialList(kMT_ProjectilePassthrough, kMT_Player));
}

namespace {
const float kPortHoldLease = 0.25f;
void PortHoldEnemy(CStateManager& mgr, TUniqueId id, bool on, const char* why, float spin) {
  if (on) {
    if (CPatterned* enemy = TCastToPtr< CPatterned >(mgr.ObjectById(id))) {
      enemy->PortHold(mgr, why, kPortHoldLease, spin);
    }
  }
}
void PortReleaseEnemy(CStateManager& mgr, TUniqueId id, const char* why) {
  if (CPatterned* enemy = TCastToPtr< CPatterned >(mgr.ObjectById(id))) {
    enemy->PortReleaseHold(why);
  }
}
void PortHoldAfterFlight(CStateManager& mgr, TUniqueId id, const char* why) {
  const PortVrHandTune& tune = sPortVrHandTune;
  if (tune.flingFreeze && tune.flingFreezeAfter > 0.f) {
    if (CPatterned* enemy = TCastToPtr< CPatterned >(mgr.ObjectById(id))) {
      enemy->PortHold(mgr, why, tune.flingFreezeAfter, 0.f);
    }
  }
}
}

void CPlayerGun::PortVrUpdateLasso(CStateManager& mgr, float dt) {
  CPlayer& player = *mgr.Player();
  const bool lasso = sPortVrHandTune.lasso && PortSkillOpen(mgr, kPS_Grapple);
  const bool enabled = lasso && mPortVrFloatWanted && !mPortVrGrab;
  PortVr::VrSetOffGripClaimed((lasso && mPortVrFloatWanted && mPortVrOffTrigger) ||
                              mPortVrGrab || mPortVrNearCannon || mPortClimbMode != 0);
  const bool squeeze = PortVr::VrGrabHeld();
  if (!squeeze) {
    mPortLassoLatched = false;
  }

  CVector3f origin = CVector3f::Zero();
  CVector3f palmNormal(0.f, 1.f, 0.f);
  const bool haveOrigin =
      !(mPortLassoState == 0 && (!enabled || !mPortVrOffTrigger || !squeeze || mPortLassoLatched || mPortVrNearCannon)) &&
      x740_grappleArm->PortPalm(origin, palmNormal);
  const auto flatFromSamus = [&](const CVector3f& position) {
    const CVector3f delta = player.GetTranslation() - position;
    return CVector3f(delta.GetX(), delta.GetY(), 0.f).Magnitude();
  };
  const auto finish = [&](const char* why, const bool canHand = true) {
    x740_grappleArm->PortLassoBeam(mgr, false, origin, origin, 0.f, false, dt);
    const bool handoff = canHand && sPortVrHandTune.lassoToGrab && squeeze && mPortLassoState == 2;
    if (handoff) {
      mPortLassoHandoff = mPortLassoTarget;
    }
    if (const CPatterned* caught = TCastToConstPtr< CPatterned >(mgr.GetObjectById(mPortLassoTarget))) {
      const CVector3f moved = caught->GetTranslation() - mPortLassoCatchPos;
      PortLog::Write("[vr] lasso: over (%s), dragged %.1f units; it really moved %.1f, now %.1f from "
                     "Samus\n",
                     why, mPortLassoDragged, CVector3f(moved.GetX(), moved.GetY(), 0.f).Magnitude(),
                     flatFromSamus(caught->GetTranslation()));
    } else {
      PortLog::Write("[vr] lasso: over (%s), dragged %.1f units\n", why, mPortLassoDragged);
    }
    if (!handoff) {
      PortReleaseEnemy(mgr, mPortLassoTarget, why);
    }
    mPortLassoState = 0;
    mPortLassoTarget = kInvalidUniqueId;
  };

  if (mPortLassoState == 0) {
    if (!enabled || !mPortVrOffTrigger || !squeeze || mPortLassoLatched || mPortVrNearCannon) {
      mPortLassoSqueeze = 0.f;
      return;
    }
    mPortLassoSqueeze += dt;
    if (mPortLassoSqueeze < kPortLassoSqueeze) {
      return;
    }
    mPortLassoSqueeze = 0.f;
    mPortLassoLatched = true;
    if (!haveOrigin) {
      PortLog::Write("[vr] lasso: no shot (no hand bones)\n");
      return;
    }
    const float range = sPortVrHandTune.lassoRange;
    const float coneCos = std::cos(sPortVrHandTune.lassoCone * (3.14159265f / 180.f));
    const TUniqueId locked = player.GetOrbitState() == CPlayer::kOS_OrbitObject
                                 ? player.GetOrbitTargetId()
                                 : kInvalidUniqueId;
    TEntityList nearList;
    const CVector3f reach(range, range, range);
    mgr.BuildNearList(nearList, CAABox(origin - reach, origin + reach),
                      CMaterialFilter::skPassEverything, &player);
    TUniqueId best = kInvalidUniqueId;
    float bestCos = coneCos;
    float distance = 0.f;
    int inCone = 0;
    for (TEntityList::iterator it = nearList.begin(); it != nearList.end(); ++it) {
      CPatterned* candidate = TCastToPtr< CPatterned >(mgr.ObjectById(*it));
      if (candidate == nullptr || !candidate->IsAlive() ||
          candidate->GetUniqueId() == mgr.GetBossId()) {
        continue;
      }
      const CVector3f toCandidate = candidate->GetAimPosition(mgr, 0.f) - origin;
      const float length = toCandidate.Magnitude();
      if (length > range || length < 0.01f) {
        continue;
      }
      const CVector3f dirToCandidate = toCandidate * (1.f / length);
      const float cosine = CVector3f::Dot(dirToCandidate, palmNormal);
      if (cosine < coneCos) {
        continue;
      }
      if (mgr.RayStaticIntersection(origin, dirToCandidate, length, kPortLassoWallFilter)
              .IsValid()) {
        continue;
      }
      ++inCone;
      const bool isLocked = candidate->GetUniqueId() == locked;
      if (isLocked || cosine > bestCos) {
        best = candidate->GetUniqueId();
        bestCos = cosine;
        distance = length;
        if (isLocked) {
          break;
        }
      }
    }
    if (best == kInvalidUniqueId) {
      PortLog::Write("[vr] lasso: no shot (no enemy within %.0f deg of the palm and %.0f units; "
                     "palm facing (%.2f, %.2f, %.2f))\n",
                     sPortVrHandTune.lassoCone, range, palmNormal.GetX(), palmNormal.GetY(),
                     palmNormal.GetZ());
      return;
    }
    mPortLassoState = 1;
    mPortLassoTarget = best;
    PortLog::Write("[vr] lasso: %d enemies in the cone, aiming %.1f deg off the palm\n", inCone,
                   std::acos(bestCos > 1.f ? 1.f : bestCos) * (180.f / 3.14159265f));
    mPortLassoExtend = 0.f;
    mPortLassoDragged = 0.f;
    mPortLassoTime = 0.f;
    mPortLassoReelLogged = false;
    PortLog::Write("[vr] lasso: fired at %.1f units\n", distance);
  }

  CPatterned* enemy = TCastToPtr< CPatterned >(mgr.ObjectById(mPortLassoTarget));
  mPortLassoTime += dt;
  if (enemy == nullptr || !enemy->IsAlive()) {
    finish("target gone", false);
    return;
  }
  if (!haveOrigin || !mPortVrFloatWanted || mPortVrGrab) {
    finish("hand not floating", false);
    return;
  }
  if (mPortLassoTime > kPortLassoMaxTime) {
    finish("time", false);
    return;
  }
  const CVector3f to = enemy->GetAimPosition(mgr, 0.f);

  if (mPortLassoState == 1) {
    const float length = (to - origin).Magnitude();
    mPortLassoExtend += dt * sPortVrHandTune.lassoSpeed / (length > 0.1f ? length : 0.1f);
    const bool hit = mPortLassoExtend >= 1.f;
    x740_grappleArm->PortLassoBeam(mgr, true, origin, to, mPortLassoExtend, hit, dt);
    if (!hit) {
      return;
    }
    if (CBodyController* body = enemy->BodyCtrl()) {
      body->SetElectrocuting(sPortVrHandTune.lassoShock);
    }
    CVector3f away = to - origin;
    away = away.CanBeNormalized() ? away.AsNormalized() : CVector3f(0.f, 1.f, 0.f);
    enemy->KnockBack(away, mgr, CDamageInfo(CWeaponMode::Power(), 0.f, 0.f, kPortLassoKnockBack),
                     kPortLassoKnockBack, true, false);
    mPortLassoState = 2;
    mPortLassoCatchPos = enemy->GetTranslation();
    mPortLassoPrevFlat = -1.f;
    mPortLassoStall = 0.f;
    PortLog::Write("[vr] lasso: caught \"%s\", %.1f from Samus\n", enemy->GetDebugName().c_str(),
                   flatFromSamus(mPortLassoCatchPos));
    return;
  }

  PortHoldEnemy(mgr, mPortLassoTarget, sPortVrHandTune.grabFreeze, "lasso", 0.f);
  const CVector3f position = enemy->GetTranslation();
  const CVector3f toPlayer = player.GetTranslation() - position;
  const CVector3f flat(toPlayer.GetX(), toPlayer.GetY(), 0.f);
  const float flatDistance = flat.Magnitude();
  const bool reel = sPortVrHandTune.lassoToGrab && squeeze;
  if (reel && mPortLassoDragged > sPortVrHandTune.lassoPull && !mPortLassoReelLogged) {
    mPortLassoReelLogged = true;
    PortLog::Write("[vr] lasso: still squeezed, reeling past lasso_pull (%.1f), %.1f from Samus\n",
                   sPortVrHandTune.lassoPull, flatDistance);
  }
  float step = sPortVrHandTune.lassoDragSpeed * dt;
  if (!reel && step > sPortVrHandTune.lassoPull - mPortLassoDragged) {
    step = sPortVrHandTune.lassoPull - mPortLassoDragged;
  }
  if (step > flatDistance - sPortVrHandTune.lassoMin) {
    step = flatDistance - sPortVrHandTune.lassoMin;
  }
  if (step <= 0.f || flatDistance < 1.e-3f) {
    finish(!reel && mPortLassoDragged >= sPortVrHandTune.lassoPull - 1.e-3f ? "dragged all the way"
                                                                            : "close to Samus");
    return;
  }
  if (mPortLassoPrevFlat >= 0.f && mPortLassoPrevFlat - flatDistance < 0.3f * mPortLassoPrevStep) {
    mPortLassoStall += dt;
    if (mPortLassoStall >= 0.15f) {
      float gap = flatDistance;
      if (const rstl::optional_object< CAABox > box = enemy->GetTouchBounds()) {
        const CVector3f p = player.GetTranslation();
        const CVector3f& lo = box->GetMinPoint();
        const CVector3f& hi = box->GetMaxPoint();
        const float dx = std::max(lo.GetX() - p.GetX(), std::max(0.f, p.GetX() - hi.GetX()));
        const float dy = std::max(lo.GetY() - p.GetY(), std::max(0.f, p.GetY() - hi.GetY()));
        gap = std::sqrt(dx * dx + dy * dy);
      }
      const bool against = gap <= 2.5f;
      finish(against ? "stopped getting closer, against Samus" : "stopped getting closer, snagged short of Samus",
             against);
      return;
    }
  } else {
    mPortLassoStall = 0.f;
  }
  const CVector3f dir = flat * (1.f / flatDistance);
  const CRayCastResult wall = mgr.RayStaticIntersection(enemy->GetAimPosition(mgr, 0.f), dir,
                                                        step + 0.5f, kPortLassoWallFilter);
  if (wall.IsValid() && wall.GetPlane().GetNormal().GetZ() < 0.7f) {
    finish("wall", false);
    return;
  }
  enemy->SetTranslation(position + dir * step);
  enemy->SetVelocityWR(CVector3f::Zero());
  enemy->SetLastNonCollidingState(enemy->GetMotionState());
  mPortLassoDragged += step;
  mPortLassoPrevFlat = flatDistance;
  mPortLassoPrevStep = step;
  x740_grappleArm->PortLassoBeam(mgr, true, origin, enemy->GetAimPosition(mgr, 0.f), 1.f, true, dt);
}

namespace {
struct SPortMaceStrike {
  bool live = false;
  float at = 0.f;
  TUniqueId enemy = kInvalidUniqueId;
  CVector3f pos = CVector3f::Zero();
  CVector3f push = CVector3f::Zero();
  CDamageInfo direct;
  CDamageInfo splash;
  int extra = 0;
  float extraScale = 1.f;
  float hpAtHit = 0.f;
};
SPortMaceStrike sPortMaceStrikes[8];

void PortDealMaceStrike(CStateManager& mgr, const SPortMaceStrike& strike) {
  const CPlayer& player = *mgr.GetPlayer();
  const TUniqueId playerId = player.GetUniqueId();
  const CMaterialFilter filter =
      CMaterialFilter::MakeIncludeExclude(CMaterialList(kMT_Solid), CMaterialList(0));
  CActor* const enemy = TCastToPtr< CActor >(mgr.ObjectById(strike.enemy));
  float hp = -1.f;
  if (enemy != nullptr) {
    mgr.ApplyDamage(playerId, strike.enemy, playerId, strike.direct, filter, strike.push);
    if (const CHealthInfo* health = enemy->HealthInfo(mgr)) {
      hp = health->GetHP();
    }
  }
  const float radius = strike.splash.GetRadius();
  int splashed = 0;
  if (radius > 0.f && strike.splash.GetDamage() > 0.f) {
    TEntityList nearList;
    const CVector3f r(radius, radius, radius);
    mgr.BuildNearList(nearList, CAABox(strike.pos - r, strike.pos + r), filter, &player);
    for (TEntityList::iterator it = nearList.begin(); it != nearList.end(); ++it) {
      CActor* const actor = TCastToPtr< CActor >(mgr.ObjectById(*it));
      if (actor == nullptr || *it == strike.enemy || actor->HealthInfo(mgr) == nullptr) {
        continue;
      }
      if ((actor->GetTranslation() - strike.pos).Magnitude() > radius) {
        continue;
      }
      const CDamageInfo hit(strike.splash.GetWeaponMode(), strike.splash.GetDamage(), 0.f, 0.f);
      mgr.ApplyDamage(playerId, *it, playerId, hit, filter, CVector3f::Zero());
      ++splashed;
    }
  }
  if (strike.extra != 0) {
    PortApplyKnownBlastDamage(mgr, strike.extra == 2, strike.pos, playerId, strike.extraScale, 1.f);
  }
  PortLog::Write("[vr] mace: strike %.1f damage (hp %.1f -> %.1f%s), knockback %.1f, splash %.1f on %d more, %s\n",
                 strike.direct.GetDamage(), strike.hpAtHit, hp,
                 enemy == nullptr ? ", the enemy is gone" : (hp <= 0.f ? ", KILLED" : ""),
                 strike.direct.GetKnockBackPower(), strike.splash.GetDamage(), splashed,
                 strike.extra == 2 ? "pod blast" : strike.extra == 1 ? "shroom blast" : "no beam extra");
}

struct SPortMaceFling {
  bool live = false;
  TUniqueId enemy = kInvalidUniqueId;
  CVector3f start = CVector3f::Zero();
  CVector3f vel = CVector3f::Zero();
  CVector3f mid = CVector3f::Zero();
  float foot = 0.f;
  float side = 0.5f;
  float gravity = 50.f;
  float flight = 0.f;
  float t = 0.f;
  float wait = 0.f;
  bool pirate = false;
  bool ragdoll = false;
};
SPortMaceFling sPortMaceFlings[8];
const CMaterialFilter kPortMaceFlingFilter = CMaterialFilter::MakeIncludeExclude(
    CMaterialList(kMT_Solid, kMT_AIBlock), CMaterialList(kMT_ProjectilePassthrough, kMT_Player, kMT_Character));

bool PortMaceFlingIsPirate(CPatterned& enemy) {
  return dynamic_cast< CSpacePirate* >(&enemy) != nullptr || dynamic_cast< CFlyingPirate* >(&enemy) != nullptr;
}

CRagDoll* PortMaceFlingRagDoll(CPatterned& enemy) {
  if (CSpacePirate* pirate = dynamic_cast< CSpacePirate* >(&enemy)) {
    return pirate->PortRagDoll();
  }
  if (CFlyingPirate* pirate = dynamic_cast< CFlyingPirate* >(&enemy)) {
    return pirate->PortRagDoll();
  }
  return nullptr;
}

CVector3f PortMaceFlingAway(CStateManager& mgr, CPatterned& enemy, const CVector3f& ball, const CVector3f& swing) {
  const rstl::optional_object< CAABox > bounds = enemy.GetTouchBounds();
  const CVector3f middle =
      bounds ? (bounds->GetMinPoint() + bounds->GetMaxPoint()) * 0.5f : enemy.GetTranslation();
  CVector3f away(middle.GetX() - ball.GetX(), middle.GetY() - ball.GetY(), 0.f);
  if (!away.CanBeNormalized()) {
    away = CVector3f(swing.GetX(), swing.GetY(), 0.f);
  }
  if (!away.CanBeNormalized()) {
    const CVector3f out = enemy.GetTranslation() - mgr.GetPlayer()->GetTranslation();
    away = CVector3f(out.GetX(), out.GetY(), 0.f);
  }
  return away.CanBeNormalized() ? away.AsNormalized() : CVector3f(0.f, 1.f, 0.f);
}

void PortEndMaceFling(SPortMaceFling& f, CPatterned* enemy, const char* why) {
  f.live = false;
  if (enemy != nullptr) {
    enemy->PortReleaseHold(why);
  }
}

void PortStartMaceFling(CStateManager& mgr, CPatterned& enemy, const CVector3f& away, float upm,
                        float metresOverride = -1.f) {
  const PortVrHandTune& tune = sPortVrHandTune;
  const rstl::optional_object< CAABox > bounds = enemy.GetTouchBounds();
  if ((!tune.maceFling && metresOverride < 0.f) || !bounds || upm <= 0.f) {
    return;
  }
  const CVector3f lo = bounds->GetMinPoint();
  const CVector3f hi = bounds->GetMaxPoint();
  const CVector3f extent = hi - lo;
  const float size = std::max(extent.GetX(), std::max(extent.GetY(), extent.GetZ())) / upm;
  const TUniqueId id = enemy.GetUniqueId();
  const bool pirate = PortMaceFlingIsPirate(enemy);
  float metres = 0.f;
  if (id == mgr.GetBossId()) {
    metres = tune.maceFlingBossM;
  } else if (enemy.GetMaterialList().HasMaterial(kMT_Immovable)) {
  } else if (metresOverride >= 0.f) {
    metres = metresOverride;
  } else if (pirate) {
    metres = tune.maceFlingPirateM;
  } else {
    const float span = tune.maceFlingLargeSize - tune.maceFlingSmallSize;
    float k = span > 1.e-3f ? (size - tune.maceFlingSmallSize) / span : (size > tune.maceFlingSmallSize ? 1.f : 0.f);
    k = k < 0.f ? 0.f : (k > 1.f ? 1.f : k);
    metres = tune.maceFlingSmallM + (tune.maceFlingLargeM - tune.maceFlingSmallM) * k;
  }
  if (metres < 0.01f) {
    return;
  }
  const float liftDeg = tune.maceFlingLift < 5.f ? 5.f : (tune.maceFlingLift > 80.f ? 80.f : tune.maceFlingLift);
  const float lift = liftDeg * (3.14159265f / 180.f);
  const float g = tune.maceFlingGravity * upm;
  const float range = metres * upm;
  const float speed = std::sqrt(range * g / std::sin(2.f * lift));
  SPortMaceFling* slot = nullptr;
  for (SPortMaceFling& f : sPortMaceFlings) {
    if (f.live && f.enemy == id) {
      slot = &f;
    }
  }
  for (SPortMaceFling& f : sPortMaceFlings) {
    if (slot == nullptr && !f.live) {
      slot = &f;
    }
  }
  if (slot == nullptr) {
    slot = &sPortMaceFlings[0];
    for (SPortMaceFling& f : sPortMaceFlings) {
      if (f.t > slot->t) {
        slot = &f;
      }
    }
  }
  const CVector3f at = enemy.GetTranslation();
  SPortMaceFling f;
  f.live = true;
  f.enemy = id;
  f.start = at;
  f.vel = away * (speed * std::cos(lift)) + CVector3f(0.f, 0.f, speed * std::sin(lift));
  f.mid = (lo + hi) * 0.5f - at;
  f.foot = lo.GetZ() < at.GetZ() ? lo.GetZ() - at.GetZ() : 0.f;
  const float half = 0.5f * std::min(extent.GetX(), extent.GetY());
  f.side = half < 0.2f ? 0.2f : (half > 1.5f ? 1.5f : half);
  f.gravity = g;
  f.flight = 2.f * speed * std::sin(lift) / g;
  f.pirate = pirate;
  f.ragdoll = tune.flingRagdoll && metres >= tune.flingRagdollMinM;
  *slot = f;
  PortHoldEnemy(mgr, id, tune.flingFreeze, "mace fling", tune.flingSpin);
}

bool PortFlingRagDoll(CStateManager& mgr, CPatterned& enemy, const CVector3f* thrown, const char* how) {
  const PortVrHandTune& tune = sPortVrHandTune;
  if (!tune.flingRagdoll || enemy.PortRagDollActive() ||
      (PortMaceFlingIsPirate(enemy) && !enemy.PortBurning())) {
    return false;
  }
  const CHealthInfo* const health = enemy.HealthInfo(mgr);
  if (health == nullptr || health->GetHP() > 0.f) {
    return false;
  }
  SPortMaceFling* flight = nullptr;
  for (SPortMaceFling& f : sPortMaceFlings) {
    if (f.live && f.enemy == enemy.GetUniqueId()) {
      flight = &f;
    }
  }
  if (thrown == nullptr && (flight == nullptr || !flight->ragdoll)) {
    return false;
  }
  CVector3f velocity = thrown != nullptr ? *thrown : CVector3f::Zero();
  if (thrown == nullptr) {
    const float now = flight->t < flight->flight ? flight->t : flight->flight;
    velocity = flight->vel - CVector3f(0.f, 0.f, flight->gravity * now);
  }
  if (!enemy.PortStartRagDoll(mgr, velocity)) {
    PortLog::Write("[vr] ragdoll: \"%s\" died %s but cannot go limp (boss, frozen or no skeleton)\n",
                   enemy.GetDebugName().c_str(), how);
    if (flight != nullptr) {
      flight->ragdoll = false;
    }
    return false;
  }
  if (flight != nullptr) {
    flight->live = false;
  }
  PortLog::Write("[vr] ragdoll: \"%s\" died %s and goes limp: %d points, %.1f units a second\n",
                 enemy.GetDebugName().c_str(), how, enemy.PortRagDollPoints(), velocity.Magnitude());
  return true;
}

bool PortMaceFlingLive(TUniqueId id) {
  for (const SPortMaceFling& f : sPortMaceFlings) {
    if (f.live && f.enemy == id) {
      return true;
    }
  }
  return false;
}

float PortMaceFlingSizeMetres(CPatterned& enemy, float upm) {
  const PortVrHandTune& tune = sPortVrHandTune;
  const rstl::optional_object< CAABox > bounds = enemy.GetTouchBounds();
  if (!bounds || upm <= 0.f) {
    return 0.f;
  }
  if (PortMaceFlingIsPirate(enemy)) {
    return tune.maceFlingPirateM;
  }
  const CVector3f extent = bounds->GetMaxPoint() - bounds->GetMinPoint();
  const float size = std::max(extent.GetX(), std::max(extent.GetY(), extent.GetZ())) / upm;
  const float span = tune.maceFlingLargeSize - tune.maceFlingSmallSize;
  float k = span > 1.e-3f ? (size - tune.maceFlingSmallSize) / span : (size > tune.maceFlingSmallSize ? 1.f : 0.f);
  k = k < 0.f ? 0.f : (k > 1.f ? 1.f : k);
  return tune.maceFlingSmallM + (tune.maceFlingLargeM - tune.maceFlingSmallM) * k;
}

void PortTickMaceFlings(CStateManager& mgr, float dt) {
  if (dt <= 0.f) {
    return;
  }
  for (SPortMaceFling& f : sPortMaceFlings) {
    if (!f.live) {
      continue;
    }
    CPatterned* const enemy = TCastToPtr< CPatterned >(mgr.ObjectById(f.enemy));
    if (enemy == nullptr) {
      PortEndMaceFling(f, nullptr, "it is gone");
      continue;
    }
    if (PortFlingRagDoll(mgr, *enemy, nullptr, "in a fling")) {
      continue;
    }
    if (f.pirate) {
      if (CRagDoll* const ragDoll = PortMaceFlingRagDoll(*enemy)) {
        if (!ragDoll->IsPrimed()) {
          enemy->SetVelocityWR(CVector3f::Zero());
          f.wait += dt;
          if (f.wait > 0.5f) {
            PortEndMaceFling(f, enemy, "its ragdoll never started");
          }
          continue;
        }
        const float now = f.t < f.flight ? f.t : f.flight;
        const CVector3f v = f.vel - CVector3f(0.f, 0.f, f.gravity * now);
        ragDoll->PortAddVelocity(v, dt);
        PortEndMaceFling(f, enemy, "its ragdoll flies on");
        continue;
      }
    }
    PortHoldEnemy(mgr, f.enemy, sPortVrHandTune.flingFreeze, "mace fling", sPortVrHandTune.flingSpin);
    f.t += dt;
    bool over = f.t >= f.flight;
    const float t = over ? f.flight : f.t;
    CVector3f target = f.start + f.vel * t - CVector3f(0.f, 0.f, 0.5f * f.gravity * t * t);
    const CVector3f now = enemy->GetTranslation();
    const char* why = "the arc is done";
    bool blocked = false;
    const CVector3f move = target - now;
    const float length = move.Magnitude();
    if (length > 1.e-4f) {
      const CVector3f dir = move * (1.f / length);
      const CVector3f from = now + f.mid;
      TEntityList nearList;
      mgr.BuildNearList(nearList, from, dir, length + f.side, kPortMaceFlingFilter, enemy);
      TUniqueId hitId = kInvalidUniqueId;
      const CRayCastResult hit =
          mgr.RayWorldIntersection(hitId, from, dir, length + f.side, kPortMaceFlingFilter, nearList);
      if (hit.IsValid()) {
        const float reach = (hit.GetPoint() - from).Magnitude() - f.side;
        target = now + dir * (reach > 0.f ? reach : 0.f);
        blocked = true;
        over = true;
        why = hit.GetPlane().GetNormal().GetZ() > 0.7f ? "met rising ground" : "hit a wall";
      }
    }
    if (blocked || f.vel.GetZ() - f.gravity * t < 0.f) {
      const float depth = f.mid.GetZ() - f.foot;
      if (depth > 0.f) {
        const CVector3f from = target + f.mid;
        const CVector3f down(0.f, 0.f, -1.f);
        TEntityList nearList;
        mgr.BuildNearList(nearList, from, down, depth + 0.1f, kPortMaceFlingFilter, enemy);
        TUniqueId hitId = kInvalidUniqueId;
        const CRayCastResult ground =
            mgr.RayWorldIntersection(hitId, from, down, depth + 0.1f, kPortMaceFlingFilter, nearList);
        if (ground.IsValid()) {
          const float floorZ = ground.GetPoint().GetZ();
          if (floorZ > target.GetZ() + f.foot && floorZ > f.start.GetZ() + f.foot + 0.05f) {
            target = CVector3f(target.GetX(), target.GetY(), floorZ - f.foot);
            if (!blocked) {
              why = "landed on higher ground";
            }
            over = true;
          }
        }
      }
    }
    enemy->SetTranslation(target);
    enemy->SetVelocityWR(CVector3f::Zero());
    enemy->SetLastNonCollidingState(enemy->GetMotionState());
    if (over) {
      PortEndMaceFling(f, enemy, why);
      PortHoldAfterFlight(mgr, f.enemy, "landed");
    }
  }
}
}

void CPlayerGun::PortVrUpdateMace(CStateManager& mgr, float dt) {
  mPortMaceClock += dt;
  for (SPortMaceStrike& strike : sPortMaceStrikes) {
    if (strike.live && mPortMaceClock >= strike.at) {
      strike.live = false;
      PortDealMaceStrike(mgr, strike);
    }
  }
  PortTickMaceFlings(mgr, dt);
  x72c_currentBeam->PortSetShotRumble(PortVr::VrAutofireHeld() || sPortAxisZone == 2 ? sPortVrHandTune.autofireRumble
                                                               : sPortVrHandTune.shotRumble);
  const CPlayer& player = *mgr.GetPlayer();
  const CVector3f ball =
      x4a8_gunWorldXf * x418_beamLocalXf.GetTranslation() + PortVr::VrCannonModelOffsetWorld();
  const bool armed = sPortVrHandTune.mace && PortSkillOpen(mgr, kPS_Mace) && PortVr::VrCannonTracked() &&
                     x32c_chargePhase == kCP_FxGrown && x72c_currentBeam->IsLoaded() &&
                     player.GetMorphballTransitionState() == CPlayer::kMS_Unmorphed &&
                     player.GetGunHolsterState() == CPlayer::kGH_Drawn && dt > 0.f;
  if (!armed) {
    mPortMacePrevValid = false;
    PortVrUpdateSwingSound(mgr, false, 0.f, dt);
    return;
  }
  const CVector3f around = ball - player.GetTranslation();
  if (!mPortMacePrevValid) {
    mPortMacePrevValid = true;
    mPortMacePrev = ball;
    mPortMacePrevAround = around;
    PortVrUpdateSwingSound(mgr, true, 0.f, dt);
    return;
  }
  const CVector3f from = mPortMacePrev;
  const CVector3f sweep = ball - from;
  mPortMacePrev = ball;
  const float length = sweep.Magnitude();
  const float speed = length / dt;
  PortVrUpdateSwingSound(mgr, true, (around - mPortMacePrevAround).Magnitude() / dt, dt);
  mPortMacePrevAround = around;
  if (speed < sPortVrHandTune.maceSpeed) {
    return;
  }
  const float radius = sPortVrHandTune.maceRadius * x72c_currentBeam->PortTwoHandFactor();
  const CVector3f lo(std::min(from.GetX(), ball.GetX()) - radius,
                     std::min(from.GetY(), ball.GetY()) - radius,
                     std::min(from.GetZ(), ball.GetZ()) - radius);
  const CVector3f hi(std::max(from.GetX(), ball.GetX()) + radius,
                     std::max(from.GetY(), ball.GetY()) + radius,
                     std::max(from.GetZ(), ball.GetZ()) + radius);
  TEntityList nearList;
  mgr.BuildNearList(nearList, CAABox(lo, hi), CMaterialFilter::skPassEverything, &player);
  const int steps = 1 + static_cast< int >(length / (0.5f * radius));
  const bool ultra = sPortVrHandTune.maceUltraExplodes && x72c_currentBeam->PortTwoHandFactor() > 1.f;
  bool ultraHit = false;
  const auto spendUltra = [&](const char* what) {
    const float big = x72c_currentBeam->PortTwoHandFactor();
    CancelCharge(mgr, false);
    StopChargeSound(mgr);
    x32c_chargePhase = kCP_NotCharging;
    x340_chargeBeamFactor = 0.f;
    mPortChargeLatch = true;
    mPortMacePrevValid = false;
    PortLog::Write("[vr] mace: the two-handed ball (x%.1f) burst on %s and is spent\n", big, what);
  };
  for (TEntityList::iterator it = nearList.begin(); it != nearList.end(); ++it) {
    CPatterned* enemy = TCastToPtr< CPatterned >(mgr.ObjectById(*it));
    if (enemy == nullptr || !enemy->IsAlive()) {
      continue;
    }
    const TUniqueId id = enemy->GetUniqueId();
    if (!sPortVrHandTune.maceBosses && id == mgr.GetBossId()) {
      continue;
    }
    int slot = -1;
    int oldest = 0;
    bool cooling = false;
    for (int i = 0; i < 8; ++i) {
      if (mPortMaceHitIds[i] == id) {
        slot = i;
        cooling = mPortMaceClock - mPortMaceHitTimes[i] < sPortVrHandTune.maceCooldown;
      }
      if (mPortMaceHitTimes[i] < mPortMaceHitTimes[oldest]) {
        oldest = i;
      }
    }
    if (cooling) {
      continue;
    }
    const rstl::optional_object< CAABox > bounds = enemy->GetTouchBounds();
    if (!bounds) {
      continue;
    }
    bool hit = false;
    CVector3f hitPoint = ball;
    for (int i = 0; i <= steps && !hit; ++i) {
      const CVector3f point = from + sweep * (float(i) / float(steps));
      if (CCollidableSphere::Sphere_AABox_Bool(CSphere(point, radius), *bounds)) {
        hit = true;
        hitPoint = point;
      }
    }
    if (!hit) {
      continue;
    }
    const CVector3f target = enemy->GetAimPosition(mgr, 0.f);
    CVector3f dir = target - hitPoint;
    dir = dir.CanBeNormalized()  ? dir.AsNormalized()
          : length > 1.e-4f      ? sweep * (1.f / length)
                                 : CVector3f(0.f, 1.f, 0.f);
    const CVector3f start = hitPoint - dir * (radius + 0.5f);
    const float charge = x340_chargeBeamFactor > 1.f ? 1.f : x340_chargeBeamFactor;
    const float factor = x72c_currentBeam->PortTwoHandFactor();
    const float shotCharge = charge > 0.f ? charge : 1.f;
    const bool beats = sPortVrHandTune.maceDelay > 0.f;
    x72c_currentBeam->PortSpawnMaceShot(CTransform4f::LookAt(start, target), mgr, id, shotCharge,
                                        x834_27_underwater, dt, sPortVrHandTune.maceSize * factor,
                                        beats ? 0.f : factor,
                                        beats ? 0.f : sPortVrHandTune.maceKnockback * factor);
    if (beats) {
      const CDamageInfo full = x72c_currentBeam->GetDamageInfo(mgr, CPlayerState::kCS_Charged, shotCharge);
      const float damage = full.GetDamage() * factor;
      const float knock = full.GetKnockBackPower() * sPortVrHandTune.maceKnockback * factor;
      CVector3f push = PortMaceFlingAway(mgr, *enemy, hitPoint, sweep);
      if (!push.CanBeNormalized()) {
        push = CVector3f(dir.GetX(), dir.GetY(), 0.f);
      }
      const CHealthInfo* health = enemy->HealthInfo(mgr);
      const float hp = health != nullptr ? health->GetHP() : 0.f;
      mgr.ApplyDamage(player.GetUniqueId(), id, player.GetUniqueId(), CDamageInfo(CWeaponMode::Power(), 0.f, 0.f, knock),
                      CMaterialFilter::MakeIncludeExclude(CMaterialList(kMT_Solid), CMaterialList(0)), push);
      SPortMaceStrike strike;
      strike.live = true;
      strike.at = mPortMaceClock + sPortVrHandTune.maceDelay;
      strike.enemy = id;
      strike.pos = target;
      strike.push = push;
      strike.direct = CDamageInfo(full.GetWeaponMode(), damage, 0.f, damage >= hp ? knock : 0.f);
      const float radius = (full.GetRadius() > 1.f ? full.GetRadius() : 1.f) * sPortVrHandTune.maceSize * factor;
      const float splash = full.GetRadiusDamage() * factor > damage * 0.5f ? full.GetRadiusDamage() * factor
                                                                           : damage * 0.5f;
      strike.splash = CDamageInfo(full.GetWeaponMode(), splash, radius, 0.f);
      strike.hpAtHit = hp;
      if (sPortVrHandTune.maceBeamExtras &&
          (x310_currentBeam == CPlayerState::kBI_Power || x310_currentBeam == CPlayerState::kBI_Plasma)) {
        strike.extra = x310_currentBeam == CPlayerState::kBI_Plasma ? 2 : 1;
        strike.extraScale = factor;
      }
      SPortMaceStrike* slot = nullptr;
      for (SPortMaceStrike& s : sPortMaceStrikes) {
        if (!s.live) {
          slot = &s;
          break;
        }
      }
      if (slot != nullptr) {
        *slot = strike;
      } else {
        PortDealMaceStrike(mgr, strike);
      }
      PortLog::Write("[vr] mace: pushed \"%s\" (knockback %.1f, hp %.1f), %.1f damage in %.2f s\n",
                     enemy->GetDebugName().c_str(), knock, hp, damage, sPortVrHandTune.maceDelay);
    }
    mgr.GetRumbleManager()->Rumble(mgr, kRFX_PlayerMissileFire, 1.f, kRP_Three);
    if (id != mPortLassoTarget && id != mPortClimbActor && id != mPortClimbThrown) {
      PortStartMaceFling(mgr, *enemy, PortMaceFlingAway(mgr, *enemy, hitPoint, sweep),
                         mPortVrUnitsPerMeter > 0.f ? mPortVrUnitsPerMeter : 1.5f);
    }
    ultraHit = ultraHit || ultra;
    if (sPortVrHandTune.maceBeamExtras &&
        (x310_currentBeam == CPlayerState::kBI_Power || x310_currentBeam == CPlayerState::kBI_Plasma)) {
      const bool plasma = x310_currentBeam == CPlayerState::kBI_Plasma;
      const bool bomb = sPortVrHandTune.maceBomb;
      const float extraDamage = sPortVrHandTune.maceDelay > 0.f ? 0.f : factor;
      const bool done = plasma ? PortSpawnPodKaboom(mgr, target, player.GetUniqueId(), extraDamage, bomb)
                               : PortSpawnShroomBurst(mgr, target, player.GetUniqueId(), extraDamage, 1.f, bomb);
      if (done) {
        PortLog::Write("[vr] mace: %s on the hit\n", plasma ? "pod kaboom" : "shroom burst");
      } else if (!mPortPufferGasLogged[plasma ? 1 : 0]) {
        mPortPufferGasLogged[plasma ? 1 : 0] = true;
        PortLog::Write("[vr] mace: %s skipped: its effect is not in the loaded world\n",
                       plasma ? "pod kaboom" : "shroom burst");
      }
    }
    const int use = slot >= 0 ? slot : oldest;
    mPortMaceHitIds[use] = id;
    mPortMaceHitTimes[use] = mPortMaceClock;
    PortLog::Write("[vr] mace: hit \"%s\" at %.1f units a second (charge %.2f, reach %.2f)\n",
                   enemy->GetDebugName().c_str(), speed, charge, radius);
  }
  if (sPortVrHandTune.maceBoxes) {
    for (TEntityList::iterator it = nearList.begin(); it != nearList.end(); ++it) {
      CActor* actor = TCastToPtr< CActor >(mgr.ObjectById(*it));
      if (actor == nullptr || TCastToPtr< CPatterned >(actor) || !actor->GetActive() ||
          actor->GetUniqueId() == mPortClimbActor) {
        continue;
      }
      const CHealthInfo* health = actor->HealthInfo(mgr);
      if (health == nullptr || health->GetHP() <= 0.f) {
        continue;
      }
      const TUniqueId id = actor->GetUniqueId();
      int slot = -1;
      int oldest = 0;
      bool cooling = false;
      for (int i = 0; i < 8; ++i) {
        if (mPortMaceHitIds[i] == id) {
          slot = i;
          cooling = mPortMaceClock - mPortMaceHitTimes[i] < sPortVrHandTune.maceCooldown;
        }
        if (mPortMaceHitTimes[i] < mPortMaceHitTimes[oldest]) {
          oldest = i;
        }
      }
      const rstl::optional_object< CAABox > bounds = actor->GetTouchBounds();
      if (cooling || !bounds) {
        continue;
      }
      bool hit = false;
      CVector3f hitPoint = ball;
      for (int i = 0; i <= steps && !hit; ++i) {
        const CVector3f point = from + sweep * (float(i) / float(steps));
        if (CCollidableSphere::Sphere_AABox_Bool(CSphere(point, radius), *bounds)) {
          hit = true;
          hitPoint = point;
        }
      }
      if (!hit) {
        continue;
      }
      const float factor = x72c_currentBeam->PortTwoHandFactor();
      const float c = x340_chargeBeamFactor > 1.f ? 1.f : x340_chargeBeamFactor;
      const float shotCharge = c > 0.f ? c : 1.f;
      const CDamageInfo full = x72c_currentBeam->GetDamageInfo(mgr, CPlayerState::kCS_Charged, shotCharge);
      const CDamageVulnerability* vuln = actor->GetDamageVulnerability();
      if (vuln == nullptr || !vuln->WeaponHurts(full.GetWeaponMode(), CDamageVulnerability::kRD_No)) {
        continue;
      }
      const CVector3f target = bounds->GetCenterPoint();
      CVector3f dir = target - hitPoint;
      dir = dir.CanBeNormalized() ? dir.AsNormalized()
            : length > 1.e-4f     ? sweep * (1.f / length)
                                  : CVector3f(0.f, 1.f, 0.f);
      x72c_currentBeam->PortSpawnMaceShot(CTransform4f::LookAt(hitPoint - dir * (radius + 0.5f), target), mgr, id,
                                          shotCharge, x834_27_underwater, dt, sPortVrHandTune.maceSize * factor, 0.f,
                                          0.f);
      const float before = health->GetHP();
      mgr.ApplyDamage(player.GetUniqueId(), id, player.GetUniqueId(),
                      CDamageInfo(full.GetWeaponMode(), full.GetDamage() * factor, 0.f, 0.f),
                      CMaterialFilter::MakeIncludeExclude(CMaterialList(kMT_Solid), CMaterialList(0)), dir);
      const CHealthInfo* after = actor->HealthInfo(mgr);
      mgr.GetRumbleManager()->Rumble(mgr, kRFX_PlayerMissileFire, 1.f, kRP_Three);
      const int use = slot >= 0 ? slot : oldest;
      mPortMaceHitIds[use] = id;
      mPortMaceHitTimes[use] = mPortMaceClock;
      PortLog::Write("[vr] mace: struck scenery \"%s\": %.1f damage, HP %.1f -> %.1f\n", actor->GetDebugName().c_str(),
                     full.GetDamage() * factor, before, after != nullptr ? after->GetHP() : 0.f);
      ultraHit = ultraHit || ultra;
    }
  }
  if (ultraHit) {
    spendUltra("an enemy");
    return;
  }

  if (!sPortVrHandTune.maceScenery ||
      mPortMaceClock - mPortMaceSceneryTime < sPortVrHandTune.maceSceneryCooldown) {
    return;
  }
  const float factor = x72c_currentBeam->PortTwoHandFactor();
  const float reach = sPortVrHandTune.maceSceneryRadius * factor;
  const CCollidableSphere touch(CSphere(CVector3f::Zero(), reach), CMaterialList(kMT_Solid));
  if (!CGameCollision::DetectStaticCollisionBoolean(mgr, touch, CTransform4f::Translate(ball),
                                                    kPortLassoWallFilter)) {
    return;
  }
  const CVector3f eye = mgr.GetCameraManager()->GetCurrentCamera(mgr).GetTranslation();
  CVector3f tries[3] = {length > 1.e-3f ? sweep * (1.f / length) : CVector3f::Zero(), ball - eye,
                        CVector3f(0.f, 0.f, -1.f)};
  for (int i = 0; i < 3; ++i) {
    if (!tries[i].CanBeNormalized()) {
      continue;
    }
    const CVector3f d = tries[i].AsNormalized();
    const CVector3f start = ball - d * (reach + 0.5f);
    const CRayCastResult surface =
        mgr.RayStaticIntersection(start, d, 2.f * reach + 1.f, kPortLassoWallFilter);
    if (!surface.IsValid()) {
      continue;
    }
    const float charge = x340_chargeBeamFactor > 0.f && x340_chargeBeamFactor < 1.f
                             ? x340_chargeBeamFactor : 1.f;
    x72c_currentBeam->PortSpawnChargedShotScaled(CTransform4f::LookAt(start, surface.GetPoint()),
                                                 mgr, kInvalidUniqueId, charge,
                                                 x834_27_underwater, dt,
                                                 sPortVrHandTune.maceSize * factor, factor);
    mgr.GetRumbleManager()->Rumble(mgr, kRFX_PlayerMissileFire, 0.7f, kRP_Three);
    mPortMaceSceneryTime = mPortMaceClock;
    PortLog::Write("[vr] mace: scenery hit (%s) at %.1f units a second\n",
                   i == 0 ? "along the swing" : (i == 1 ? "seen from the camera" : "below"), speed);
    if (ultra) {
      spendUltra("scenery");
    }
    return;
  }
}

namespace {
bool sPortDashActive = false;
bool sPortDashExit = false;
CVector3f sPortDashVelocity = CVector3f::Zero();
float sPortDashImmune = 0.f;
bool sPortStompDrop = false;
CVector3f sPortStompVelocity = CVector3f::Zero();
float sPortStompStartZ = 0.f;
float sPortStompAfter = -1.f;
float sPortStompSlamAtLand = 0.f;
float sPortKickT = -1.f;
bool sPortKickHit = false;
bool sPortKickWasHeld = false;
float sPortKickPitch = 0.f;
float sPortStompVis = -1.f;
bool sPortStompVisAir = false;
bool sPortKickDashing = false;
TUniqueId sPortKickDashTarget = kInvalidUniqueId;
CVector3f sPortKickDashStart = CVector3f::Zero();
float sPortKickDashTime = 0.f;
float sPortKickDashGap = 0.f;
int sPortKickDashStuck = 0;
float sPortKickDashMetres = 0.f;
CVector3f sPortKickAim = CVector3f::Zero();
bool sPortKickAimSet = false;
bool sPortWallKickArmed = false;
CVector3f sPortWallKickAway = CVector3f::Zero();
const char* sPortWallKickFrom = "";
bool sPortWallKickAsk = false;
CVector3f sPortWallKickVelocity = CVector3f::Zero();
float sPortWallKickBurn = 0.f;
float sPortWallKickAge = 0.f;
float sPortWallKickFlight = 0.f;
bool sPortWallKickAir = false;
int sPortSwordFlung = 0;
struct SPortSwordPush {
  TUniqueId id = kInvalidUniqueId;
  float at = 0.f;
};
SPortSwordPush sPortSwordPushes[8];
int sPortSwordPushNext = 0;
CVector3f PortBoxNearest(const CAABox& box, const CVector3f& p);
bool PortRayBox(const CVector3f& o, const CVector3f& d, const CAABox& box, float& t);

void PortSpawnDashGlow(CStateManager& mgr, TUniqueId& glowId) {
  const PortVrHandTune& tune = sPortVrHandTune;
  const CPlayer& player = *mgr.GetPlayer();
  if (glowId != kInvalidUniqueId) {
    mgr.DeleteObjectRequest(glowId);
    glowId = kInvalidUniqueId;
  }
  const TUniqueId id = mgr.AllocateUniqueId();
  if (CExplosion* glow = rs_new CExplosion(
          TLockedToken< CGenDescription >(gpSimplePool->GetObj("BoostBallGlow")), id, true,
          CEntityInfo(player.GetCurrentAreaId(), CEntity::NullConnectionList), rstl::string_l("PortVr dash glow"),
          CTransform4f::Translate(player.GetTranslation() + CVector3f(0.f, 0.f, tune.dashGlowHeight)), 0,
          CVector3f(tune.dashGlowXY, tune.dashGlowXY, tune.dashGlowZ),
          CColor(tune.dashGlowR, tune.dashGlowG, tune.dashGlowB, 1.f))) {
    mgr.AddObject(glow);
    glowId = id;
  }
}
}

bool PortVrDashInvulnerable() { return sPortDashImmune > 0.f; }

bool PortVrDashVelocity(CVector3f& velocity) {
  if (sPortDashActive || sPortDashExit) {
    velocity = sPortDashVelocity;
    sPortDashExit = false;
    return true;
  }
  if (sPortStompDrop) {
    velocity = sPortStompVelocity;
    return true;
  }
  return false;
}

void CPlayerGun::PortVrUpdateDash(CStateManager& mgr, float dt) {
  const PortVrHandTune& tune = sPortVrHandTune;
  CPlayer& player = *mgr.Player();
  sPortDashExit = false;
  PortVr::VrSetOffHandAnchored(mPortClimbMode == 1);
  const bool held = PortVr::VrDashHeld();
  const bool pressed = held && !mPortDashWasHeld;
  mPortDashWasHeld = held;
  mPortDashCooldown = mPortDashCooldown > dt ? mPortDashCooldown - dt : 0.f;
  sPortDashImmune = sPortDashImmune > dt ? sPortDashImmune - dt : 0.f;
  const bool dashOpen = tune.dash && PortSkillOpen(mgr, kPS_Dash);
  PortVr::VrSetDashEnabled(dashOpen);
  const bool canDash = dashOpen && dt > 0.f &&
                       player.GetMorphballTransitionState() == CPlayer::kMS_Unmorphed &&
                       player.GetGrappleState() == CPlayer::kGS_None &&
                       mgr.GetCameraManager()->IsInFPCamera() && !player.GetDisableInput();
  if (mPortDashTime <= 0.f && pressed && canDash && mPortDashCooldown <= 0.f && tune.dashTime > 0.f &&
      !sPortKickDashing) {
    float sx = 0.f;
    float sy = 0.f;
    PortVr::VrDashStick(sx, sy);
    const CTransform4f cam = mgr.GetCameraManager()->GetCurrentCameraTransform(mgr);
    CVector3f forward(cam.GetForward().GetX(), cam.GetForward().GetY(), 0.f);
    CVector3f right(cam.GetRight().GetX(), cam.GetRight().GetY(), 0.f);
    forward = forward.CanBeNormalized() ? forward.AsNormalized() : CVector3f(0.f, 1.f, 0.f);
    right = right.CanBeNormalized() ? right.AsNormalized() : CVector3f(1.f, 0.f, 0.f);
    const CVector3f vel = player.GetVelocityWR();
    const CVector3f flatVel(vel.GetX(), vel.GetY(), 0.f);
    const bool moving = flatVel.Magnitude() > tune.dashFollowSpeed;
    CVector3f dir = moving                                  ? flatVel
                    : std::sqrt(sx * sx + sy * sy) > 0.3f ? right * sx + forward * sy
                                                            : forward;
    dir = dir.CanBeNormalized() ? dir.AsNormalized() : forward;
    mPortDashDir = dir;
    mPortDashTime = tune.dashTime;
    sPortDashImmune = tune.dashTime + tune.dashImmuneAfter;
    mPortDashOrbitTarget = kInvalidUniqueId;
    if (tune.dashOrbit && player.GetOrbitState() == CPlayer::kOS_OrbitObject) {
      if (const CActor* target = TCastToConstPtr< CActor >(mgr.GetObjectById(player.GetOrbitTargetId()))) {
        const CVector3f out = player.GetTranslation() - target->GetOrbitPosition(mgr);
        const CVector3f flatOut(out.GetX(), out.GetY(), 0.f);
        if (flatOut.Magnitude() > 0.5f) {
          const CVector3f radial = flatOut.AsNormalized();
          const CVector3f tangent = CVector3f::Cross(CVector3f(0.f, 0.f, 1.f), radial);
          const float side = CVector3f::Dot(dir, tangent);
          if (std::fabs(side) > std::fabs(CVector3f::Dot(dir, radial))) {
            mPortDashOrbitTarget = target->GetUniqueId();
            mPortDashOrbitSign = side > 0.f ? 1.f : -1.f;
            mPortDashOrbitRadius = flatOut.Magnitude();
            mPortDashOrbitArc = mPortDashOrbitRadius * tune.dashOrbitDeg * (3.14159265f / 180.f);
          }
        }
      }
    }
    mPortDashStart = player.GetTranslation();
    mPortDashCooldown = tune.dashCooldown + tune.dashTime;
    PortSpawnDashGlow(mgr, mPortDashGlowId);
    CSfxManager::AddEmitter(0x5c4, player.GetTranslation(), CVector3f::Zero(), true, false, 0xb4,
                            CSfxManager::kAllAreas);
    mgr.GetRumbleManager()->Rumble(mgr, kRFX_PlayerBump, 0.6f, kRP_Two);
    PortLog::Write("[vr] dash: stick (%.2f, %.2f) -> (%.2f, %.2f) by %s%s%s\n", sx, sy, dir.GetX(),
                   dir.GetY(), moving ? "her motion" : "the stick / view",
                   player.GetPlayerMovementState() == NPlayer::kMS_OnGround ? "" : ", in the air",
                   mPortDashOrbitTarget != kInvalidUniqueId ? ", orbiting the locked target" : "");
    if (mPortDashOrbitTarget != kInvalidUniqueId) {
      PortLog::Write("[vr] dash: orbit %.1f units out, arc %.1f units (%.0f deg)\n", mPortDashOrbitRadius,
                     mPortDashOrbitArc, mPortDashOrbitArc / mPortDashOrbitRadius * (180.f / 3.14159265f));
    }
  }
  if (mPortDashTime > 0.f && dt <= 0.f) {
    mPortDashTime = 0.f;
    sPortDashActive = false;
    mPortDashGlowFade = tune.dashGlowFade;
    PortLog::Write("[vr] dash: cut short (frozen)\n");
  }
  if (mPortDashTime > 0.f) {
    sPortDashActive = true;
    sPortDashVelocity = mPortDashDir * (tune.dashDistance / tune.dashTime);
    if (mPortDashOrbitTarget != kInvalidUniqueId) {
      const CActor* target = TCastToConstPtr< CActor >(mgr.GetObjectById(mPortDashOrbitTarget));
      const CVector3f out = target != nullptr ? player.GetTranslation() - target->GetOrbitPosition(mgr)
                                              : CVector3f::Zero();
      const CVector3f flatOut(out.GetX(), out.GetY(), 0.f);
      if (target != nullptr && flatOut.Magnitude() > 0.5f) {
        const CVector3f radial = flatOut.AsNormalized();
        const CVector3f tangent =
            CVector3f::Cross(CVector3f(0.f, 0.f, 1.f), radial) * mPortDashOrbitSign;
        const float correction = (mPortDashOrbitRadius - flatOut.Magnitude()) / (dt > 0.f ? dt : 1.f);
        sPortDashVelocity = tangent * (mPortDashOrbitArc / tune.dashTime) + radial * (0.5f * correction);
        mPortDashDir = tangent;
      } else {
        mPortDashOrbitTarget = kInvalidUniqueId;
      }
    }
    player.SetVelocityWR(sPortDashVelocity);
    mPortDashTime -= dt;
    if (mPortDashTime <= 0.f) {
      sPortDashActive = false;
      sPortDashExit = true;
      sPortDashVelocity = mPortDashDir * tune.dashExitSpeed + CVector3f(0.f, 0.f, player.GetVelocityWR().GetZ());
      player.SetVelocityWR(sPortDashVelocity);
      const CVector3f moved = player.GetTranslation() - mPortDashStart;
      const float movedFlat = CVector3f(moved.GetX(), moved.GetY(), 0.f).Magnitude();
      const CActor* orbited = nullptr;
      if (mPortDashOrbitTarget != kInvalidUniqueId) {
        orbited = TCastToConstPtr< CActor >(mgr.GetObjectById(mPortDashOrbitTarget));
      }
      if (orbited != nullptr) {
        const CVector3f pivot = orbited->GetOrbitPosition(mgr);
        const CVector3f a(mPortDashStart.GetX() - pivot.GetX(), mPortDashStart.GetY() - pivot.GetY(), 0.f);
        const CVector3f b(player.GetTranslation().GetX() - pivot.GetX(),
                          player.GetTranslation().GetY() - pivot.GetY(), 0.f);
        const float swept = std::atan2(std::fabs(CVector3f::Cross(a, b).GetZ()), CVector3f::Dot(a, b));
        PortLog::Write("[vr] dash: over, orbited %.0f of %.0f deg round the target (moved %.1f, now %.1f "
                       "units out)\n",
                       swept * (180.f / 3.14159265f), tune.dashOrbitDeg, movedFlat, b.Magnitude());
      } else {
        PortLog::Write("[vr] dash: over, moved %.1f of %.1f units\n", movedFlat, tune.dashDistance);
      }
      mPortDashGlowFade = tune.dashGlowFade;
    }
  }
  if (mPortDashGlowId != kInvalidUniqueId) {
    if (CActor* glow = TCastToPtr< CActor >(mgr.ObjectById(mPortDashGlowId))) {
      glow->SetTranslation(player.GetTranslation() + CVector3f(0.f, 0.f, tune.dashGlowHeight));
    }
    if (mPortDashTime <= 0.f) {
      mPortDashGlowFade -= dt;
      if (mPortDashGlowFade <= 0.f) {
        mgr.DeleteObjectRequest(mPortDashGlowId);
        mPortDashGlowId = kInvalidUniqueId;
      }
    }
  }
}

namespace {
float sPortRollStart = 0.f;
bool sPortRollStartSet = false;
}

void CPlayerGun::PortVrUpdateRoll(float dt) {
  const PortVrHandTune& tune = sPortVrHandTune;
  const float kPi = 3.14159265f;
  const auto wrap = [kPi](float a) {
    while (a > kPi) a -= 2.f * kPi;
    while (a < -kPi) a += 2.f * kPi;
    return a;
  };
  const float maxRoll = tune.rollMax * (kPi / 180.f);
  if (mPortVrGrab && x740_grappleArm->GetActive() && !x740_grappleArm->IsGrappling()) {
    mPortVrRollGrabTime += dt;
    CVector3f palmLocal = CVector3f::Zero();
    const bool frozen = !tune.rollLive && mPortVrRollGrabTime > 0.25f;
    if (!frozen && x740_grappleArm->PortPalmLocal(palmLocal)) {
      const CTransform4f mirror = PortVr::VrMirrorWeaponModels() ? CTransform4f::Scale(-1.f, 1.f, 1.f)
                                                                 : CTransform4f::Identity();
      const CVector3f hand =
          x4d8_gunLocalXf.GetInverse() * mirror * x740_grappleArm->AuxTransform() * palmLocal;
      const CVector3f real = x4a8_gunWorldXf.GetInverse() * mPortVrGripPos;
      const float handAround = std::sqrt(hand.GetX() * hand.GetX() + hand.GetZ() * hand.GetZ());
      const float realAround = std::sqrt(real.GetX() * real.GetX() + real.GetZ() * real.GetZ());
      const float minAround = tune.rollMinRadius * (mPortVrUnitsPerMeter > 0.f ? mPortVrUnitsPerMeter : 1.f);
      if (handAround > 1.e-3f && realAround >= minAround) {
        const float side = tune.rollSide != 0 ? float(tune.rollSide) : (PortVr::VrMirrorWeaponModels() ? 1.f : -1.f);
        const float handAngle = std::atan2(hand.GetX(), hand.GetZ());
        float realAngle = std::atan2(real.GetX(), real.GetZ());
        const float deg = kPi / 180.f;
        const float sideAngle = side * realAngle;
        float heldAngle = sideAngle;
        if (tune.rollTo > tune.rollFrom) {
          const float mid = 0.5f * (tune.rollFrom + tune.rollTo) * deg;
          const float around = mid + wrap(sideAngle - mid);
          heldAngle = around < tune.rollFrom * deg ? tune.rollFrom * deg
                      : (around > tune.rollTo * deg ? tune.rollTo * deg : around);
          realAngle = side * heldAngle;
        }
        if (mPortVrRollGrabTime >= 0.3f && mPortVrRollGrabTime - dt < 0.3f) {
          PortLog::Write("[vr] roll: hand %.0f deg around the barrel (0 top, 90 side, 180 bottom), held at %.0f; "
                         "the model's palm at %.0f; window %.0f..%.0f\n",
                         wrap(sideAngle) / deg, wrap(heldAngle) / deg, wrap(side * handAngle) / deg,
                         tune.rollFrom, tune.rollTo);
        }
        float raw = wrap(realAngle - handAngle);
        raw = raw > maxRoll ? maxRoll : (raw < -maxRoll ? -maxRoll : raw);
        if (tune.rollRelative) {
          const float rawHand = std::atan2(real.GetX(), real.GetZ());
          if (!sPortRollStartSet) {
            sPortRollStart = rawHand;
            sPortRollStartSet = true;
          }
          const float lim = tune.rollRelativeMax * deg;
          const float turned = wrap(rawHand - sPortRollStart);
          raw = turned > lim ? lim : (turned < -lim ? -lim : turned);
          if (mPortVrRollGrabTime >= 0.3f && mPortVrRollGrabTime - dt < 0.3f) {
            PortLog::Write("[vr] roll: relative, hand turned %.0f deg round the barrel since the grab, cannon twist "
                           "%.0f (limit +-%.0f)\n",
                           turned / deg, raw / deg, tune.rollRelativeMax);
          }
        }
        const float change = wrap(raw - mPortVrRollTarget);
        if (std::fabs(change) >= tune.rollDeadband * (kPi / 180.f)) {
          const float k = tune.rollSmooth > 0.f ? 1.f - std::exp(-dt / tune.rollSmooth) : 1.f;
          mPortVrRollTarget = wrap(mPortVrRollTarget + change * k);
        }
      }
    }
  } else {
    mPortVrRollGrabTime = 0.f;
    mPortVrRollTarget = 0.f;
    sPortRollStartSet = false;
  }
  float diff = wrap(mPortVrRollTarget - mPortVrGrabRoll);
  const float maxStep = tune.rollSpeed * (kPi / 180.f) * dt;
  diff = diff > maxStep ? maxStep : (diff < -maxStep ? -maxStep : diff);
  mPortVrGrabRoll = wrap(mPortVrGrabRoll + diff);
  if (std::fabs(mPortVrGrabRoll) > 1.e-4f && PortVr::VrCannonTracked()) {
    x4a8_gunWorldXf = x4a8_gunWorldXf * CTransform4f::RotateY(CRelAngle::FromRadians(mPortVrGrabRoll));
  }
}

void CPlayerGun::PortVrUpdateStomp(CStateManager& mgr, float dt) {
  const PortVrHandTune& tune = sPortVrHandTune;
  CPlayer& player = *mgr.Player();
  PortTickBlasts(mgr);
  const bool can = tune.stomp && player.GetMorphballTransitionState() == CPlayer::kMS_Unmorphed &&
                   mgr.GetCameraManager()->IsInFPCamera() && !x740_grappleArm->IsGrappling();
  PortVr::VrSetStompEnabled(can);
  if (can && (tune.stompWave || tune.kickWave) && !mPortStompWaveAsked && !x754_waveBeam.null() &&
      x754_waveBeam->x144_weapons.size() > CPlayerState::kCS_Charged) {
    mPortStompWaveShot =
        TCachedToken< CWeaponDescription >(x754_waveBeam->x144_weapons[CPlayerState::kCS_Charged].GetToken());
    mPortStompWaveShot.Lock();
    mPortStompWaveAsked = true;
  }
  mPortStompCooldown = mPortStompCooldown > dt ? mPortStompCooldown - dt : 0.f;
  const bool held = PortVr::VrStompHeld();
  const bool pressed = held && !mPortStompWasHeld;
  mPortStompWasHeld = held;
  const bool kickHeld = PortVr::VrKickHeld();
  const bool kickPressed = kickHeld && !sPortKickWasHeld;
  sPortKickWasHeld = kickHeld;
  const bool legLoad = tune.stomp && tune.stompLeg && PortVr::VrImmersive();
  const auto updateLeg = [&](bool show, float raise, float slam, float retract) {
    CVector3f fwd = player.GetTransform().GetForward();
    fwd = CVector3f(fwd.GetX(), fwd.GetY(), 0.f);
    fwd = fwd.CanBeNormalized() ? fwd.AsNormalized() : CVector3f(0.f, 1.f, 0.f);
    const CVector3f side(fwd.GetY(), -fwd.GetX(), 0.f);
    const float upm = mPortVrUnitsPerMeter > 0.f ? mPortVrUnitsPerMeter : 1.5f;
    const CVector3f shift = fwd * (-tune.stompLegBack * upm) - side * (tune.stompLegLeft * upm);
    const CVector3f spot = player.GetTranslation() + fwd * tune.stompForward + side * tune.stompSide + shift;
    PortThirdPersonBody::SetStompLeg(legLoad, show && can && tune.stompLeg, raise, slam,
                                     retract, tune.stompLift, spot.GetX(), spot.GetY(), spot.GetZ(), shift.GetX(),
                                     shift.GetY());
  };
  const float slamTime = tune.stompSlam > 0.001f ? tune.stompSlam : 0.001f;
  if (sPortStompAfter >= 0.f) {
    sPortStompAfter += dt;
    const float slam = sPortStompSlamAtLand + sPortStompAfter / slamTime;
    const float back = tune.stompRetract > 0.001f ? (sPortStompAfter - tune.stompHold) / tune.stompRetract
                                                   : (sPortStompAfter > tune.stompHold ? 1.f : 0.f);
    if (back >= 1.f || mPortStompPhase != 0) {
      sPortStompAfter = -1.f;
    } else {
      updateLeg(true, 1.f, slam > 1.f ? 1.f : slam, back > 0.f ? back : 0.f);
    }
  }
  if (sPortStompAfter < 0.f && mPortStompPhase == 0) {
    updateLeg(false, 0.f, 0.f, 0.f);
  }
  if (!can) {
    mPortStompPhase = 0;
    sPortStompDrop = false;
    sPortStompAfter = -1.f;
    sPortKickT = -1.f;
    sPortStompVis = -1.f;
    sPortWallKickArmed = false;
    if (sPortKickDashing) {
      sPortKickDashing = false;
      sPortDashActive = false;
      PortLog::Write("[vr] kick: homing dash cut short (no kicking now)\n");
    }
    return;
  }
  if (sPortKickDashing && dt <= 0.f) {
    sPortKickDashing = false;
    sPortDashActive = false;
    PortLog::Write("[vr] kick: homing dash cut short (frozen)\n");
  }
  const bool onGround = player.GetPlayerMovementState() == NPlayer::kMS_OnGround;
  if (sPortStompVis >= 0.f) {
    if (sPortStompVisAir && mPortStompPhase == 2) {
      sPortStompVis = std::min(sPortStompVis + dt, SamusKickStomp::kStompAirHoldT);
    } else {
      sPortStompVis += dt;
    }
    if (sPortStompVis >= SamusKickStomp::kStompTime) {
      sPortStompVis = -1.f;
    }
  }
  const float kickUpm = mPortVrUnitsPerMeter > 0.f ? mPortVrUnitsPerMeter : 1.5f;
  const float kickArrive = tune.kickReach * kickUpm + 0.5f * tune.kickSize * 0.6f * kickUpm;
  const auto kickPitchOf = [&](const CVector3f& way) {
    const float lo = std::min(tune.kickPitchMin, tune.kickPitchMax) * (3.14159265f / 180.f);
    const float hi = std::max(tune.kickPitchMin, tune.kickPitchMax) * (3.14159265f / 180.f);
    return std::clamp(std::asin(std::clamp(way.GetZ(), -1.f, 1.f)), lo, hi);
  };
  if (sPortKickT >= 0.f) {
    if (sPortKickDashing) {
      sPortKickDashTime += dt;
      const CVector3f hip = player.GetTranslation() + CVector3f(0.f, 0.f, tune.kickHeight * kickUpm);
      CPatterned* const target = TCastToPtr< CPatterned >(mgr.ObjectById(sPortKickDashTarget));
      const char* over = nullptr;
      CVector3f toward = CVector3f::Zero();
      float gap = 0.f;
      if (target == nullptr || !target->IsAlive() || !target->GetTouchBounds()) {
        over = "the target is gone";
      } else {
        toward = PortBoxNearest(*target->GetTouchBounds(), hip) - hip;
        gap = toward.Magnitude();
        const float speed =
            tune.kickDashSpeed * tune.dashDistance / (tune.dashTime > 0.01f ? tune.dashTime : 0.01f);
        sPortKickDashStuck = gap > sPortKickDashGap - 0.2f * speed * dt ? sPortKickDashStuck + 1 : 0;
        sPortKickDashGap = gap;
        if (gap <= kickArrive || gap < 1.e-3f) {
          over = "reached it";
        } else if (sPortKickDashTime >= tune.kickDashMaxTime) {
          over = "out of time";
        } else if (sPortKickDashStuck >= 3) {
          over = "blocked short of it";
        } else {
          sPortDashActive = true;
          sPortDashVelocity = toward * (speed / gap);
          player.SetVelocityWR(sPortDashVelocity);
          mPortDashGlowFade = tune.dashGlowFade;
          if (tune.kickDashImmune) {
            sPortDashImmune = std::max(sPortDashImmune, tune.dashImmuneAfter + dt);
          }
          const float holdT = std::max(0.f, std::min(tune.kickDashHold, tune.kickHitAt - 0.01f));
          sPortKickT = std::min(sPortKickT + dt, holdT);
          return;
        }
      }
      sPortKickDashing = false;
      sPortDashActive = false;
      sPortDashExit = true;
      CVector3f level(toward.GetX(), toward.GetY(), 0.f);
      if (!level.CanBeNormalized()) {
        level = CVector3f(player.GetTransform().GetForward().GetX(), player.GetTransform().GetForward().GetY(), 0.f);
      }
      sPortDashVelocity = level.CanBeNormalized() ? level.AsNormalized() * tune.dashExitSpeed : CVector3f::Zero();
      player.SetVelocityWR(sPortDashVelocity);
      sPortKickDashMetres = (player.GetTranslation() - sPortKickDashStart).Magnitude() / kickUpm;
      if (gap > 1.e-3f) {
        sPortKickAim = toward * (1.f / gap);
        sPortKickAimSet = true;
        sPortKickPitch = kickPitchOf(sPortKickAim);
      }
      PortLog::Write("[vr] kick: homing dash over after %.2f s, %.1f m dashed (%s, %.2f m from it)\n",
                     sPortKickDashTime, sPortKickDashMetres, over, gap / kickUpm);
    }
    sPortKickT += dt;
    if (!sPortKickHit && sPortKickT >= tune.kickHitAt) {
      sPortKickHit = true;
      const auto wallKickLaunch = [&]() {
        const float g = std::max(0.1f, -player.GetGravity());
        const float pushTime = std::max(0.f, gpTweakPlayer->GetAllowedDoubleJumpTime());
        const float pushAccel = std::max(0.f, gpTweakPlayer->GetVerticalDoubleJumpAccel());
        const float lift = gpTweakPlayer->GetImpulseDoubleJump() ? std::max(0.f, gpTweakPlayer->GetDoubleJumpImpulse()) : 0.f;
        const float top = lift + pushAccel * pushTime;
        const float rise = lift * pushTime + 0.5f * pushAccel * pushTime * pushTime + top * top / (2.f * g);
        const float angle = std::clamp(tune.wallKickAngle, 10.f, 85.f) * (3.14159265f / 180.f);
        const float up = std::sqrt(2.f * g * tune.wallKickPower * rise);
        const float out = up / std::tan(angle);
        sPortWallKickVelocity = sPortWallKickAway * out + CVector3f(0.f, 0.f, up);
        sPortWallKickFlight = 2.f * up / g;
        sPortWallKickAsk = true;
        PortLog::Write("[vr] wall kick: launch %.1f units a second out + %.1f up (%.0f deg), away %s (%.2f, %.2f); a "
                       "double jump rises %.2f m here (impulse %.1f, push %.1f for %.2f s, gravity %.1f), x%.1f = "
                       "%.2f m up and about %.2f m out\n",
                       out, up, tune.wallKickAngle, sPortWallKickFrom, sPortWallKickAway.GetX(),
                       sPortWallKickAway.GetY(), rise / kickUpm, lift, pushAccel, pushTime, g, tune.wallKickPower,
                       tune.wallKickPower * rise / kickUpm, out * sPortWallKickFlight / kickUpm);
      };
      const float upm = kickUpm;
      const CVector3f hip = player.GetTranslation() + CVector3f(0.f, 0.f, tune.kickHeight * upm);
      CVector3f forward = sPortKickAimSet ? sPortKickAim : player.GetTransform().GetForward();
      forward = CVector3f(forward.GetX(), forward.GetY(), 0.f);
      forward = forward.CanBeNormalized() ? forward.AsNormalized() : CVector3f(0.f, 1.f, 0.f);
      const CVector3f right(forward.GetY(), -forward.GetX(), 0.f);
      CVector3f foot = player.GetTranslation() + forward * (tune.kickReach * upm) + right * (0.1f * upm) +
                       CVector3f(0.f, 0.f, tune.kickHeight * upm);
      if (sPortKickAimSet) {
        CVector3f way = sPortKickAim;
        float length = tune.kickReach * upm;
        if (const CPatterned* target = TCastToConstPtr< CPatterned >(mgr.GetObjectById(sPortKickDashTarget))) {
          if (target->GetTouchBounds()) {
            const CVector3f to = PortBoxNearest(*target->GetTouchBounds(), hip) - hip;
            if (to.CanBeNormalized()) {
              way = to.AsNormalized();
              length = std::min(length, to.Magnitude());
            }
          }
        }
        foot = hip + way * length;
      } else {
        PortThirdPersonBody::VrKickPoint(foot);
      }
      const float radius = tune.kickSize * 0.6f * upm;
      if (sPortWallKickArmed) {
        sPortWallKickArmed = false;
        CVector3f leg = foot - hip;
        const float legLength = leg.Magnitude();
        leg = legLength > 1.e-3f ? leg * (1.f / legLength) : forward;
        bool footOnWall = false;
        const char* missed = "the foot touched nothing";
        const CRayCastResult face = mgr.RayStaticIntersection(hip, leg, legLength + radius, kPortLassoWallFilter);
        if (face.IsValid()) {
          const CVector3f normal = face.GetPlane().GetNormal();
          CVector3f flat(normal.GetX(), normal.GetY(), 0.f);
          if (flat.Magnitude() > 0.3f) {
            flat = flat.AsNormalized();
            sPortWallKickAway = CVector3f::Dot(flat, hip - face.GetPoint()) < 0.f ? -flat : flat;
            sPortWallKickFrom = "from the wall under her foot";
            footOnWall = true;
          } else {
            missed = normal.GetZ() > 0.f ? "the foot met a floor, not a wall" : "the foot met a ceiling, not a wall";
          }
        }
        if (!footOnWall) {
          const CActor* const hold = TCastToConstPtr< CActor >(mgr.GetObjectById(mPortClimbActor));
          const rstl::optional_object< CAABox > holdBox =
              hold != nullptr ? hold->GetTouchBounds() : rstl::optional_object< CAABox >();
          if (holdBox) {
            const CVector3f nearest = PortBoxNearest(*holdBox, foot);
            const CVector3f flat(hip.GetX() - nearest.GetX(), hip.GetY() - nearest.GetY(), 0.f);
            if ((nearest - foot).Magnitude() <= radius && flat.CanBeNormalized()) {
              sPortWallKickAway = flat.AsNormalized();
              sPortWallKickFrom = "from the platform under her foot";
              footOnWall = true;
            }
          }
        }
        if (footOnWall) {
          wallKickLaunch();
        } else {
          PortLog::Write("[vr] wall kick: none, %s (leg %.2f m + %.2f m of reach round the foot)\n", missed,
                         legLength / upm, radius / upm);
        }
      }
      const CDamageInfo& shot = gpTweakPlayerGun->GetBeamInfo(CPlayerState::kBI_Power).x4_normal;
      const float damage =
          gpTweakPlayerGun->GetBeamInfo(CPlayerState::kBI_Plasma).x4_normal.GetDamage() * tune.kickDamage;
      const CVector3f away = (forward + CVector3f(0.f, 0.f, 0.15f)).AsNormalized();
      TEntityList nearList;
      const CVector3f ext(radius + 2.f, radius + 2.f, radius + 2.f);
      mgr.BuildNearList(nearList, CAABox(foot - ext, foot + ext), CMaterialFilter::skPassEverything, &player);
      const TUniqueId playerId = player.GetUniqueId();
      const CMaterialFilter filter = CMaterialFilter::MakeIncludeExclude(CMaterialList(kMT_Solid), CMaterialList(0));
      int hits = 0;
      float enemyTouch = 1.e30f;
      TUniqueId enemyTouchId = kInvalidUniqueId;
      float sceneryTouch = 1.e30f;
      TUniqueId sceneryTouchId = kInvalidUniqueId;
      int flung = 0;
      for (TEntityList::iterator it = nearList.begin(); it != nearList.end(); ++it) {
        CPatterned* enemy = TCastToPtr< CPatterned >(mgr.ObjectById(*it));
        if (enemy == nullptr || !enemy->IsAlive() || enemy->GetUniqueId() == mPortClimbActor) {
          continue;
        }
        const rstl::optional_object< CAABox > bounds = enemy->GetTouchBounds();
        const float touch = bounds ? (PortBoxNearest(*bounds, foot) - foot).Magnitude() : 1.e30f;
        if (!bounds || touch > radius) {
          continue;
        }
        if (touch < enemyTouch) {
          enemyTouch = touch;
          enemyTouchId = enemy->GetUniqueId();
        }
        if (sPortKickDashMetres > 0.f && tune.kickDashFlingPerM > 0.f) {
          const float metres = std::min(tune.kickDashFlingPerM * sPortKickDashMetres, tune.kickDashFlingMax);
          PortStartMaceFling(mgr, *enemy, PortMaceFlingAway(mgr, *enemy, player.GetTranslation(), forward), upm,
                             metres);
          ++flung;
        }
        mgr.ApplyDamage(playerId, enemy->GetUniqueId(), playerId,
                        CDamageInfo(shot.GetWeaponMode(), damage, 0.f, tune.kickPush), filter, away);
        if (hits < 4) {
          PortLog::Write("[vr] kick: bashed \"%s\": %.1f damage, push %.1f\n", enemy->GetDebugName().c_str(), damage,
                         tune.kickPush);
        }
        ++hits;
      }
      int broke = 0;
      for (TEntityList::iterator it = nearList.begin(); it != nearList.end(); ++it) {
        CActor* actor = TCastToPtr< CActor >(mgr.ObjectById(*it));
        if (actor == nullptr || TCastToPtr< CPatterned >(actor) || !actor->GetActive() ||
            actor->GetUniqueId() == mPortClimbActor) {
          continue;
        }
        const CHealthInfo* health = actor->HealthInfo(mgr);
        if (health == nullptr || health->GetHP() <= 0.f) {
          continue;
        }
        const rstl::optional_object< CAABox > bounds = actor->GetTouchBounds();
        const CVector3f near = bounds ? PortBoxNearest(*bounds, foot) : actor->GetTranslation();
        if ((near - foot).Magnitude() > radius) {
          continue;
        }
        if ((near - foot).Magnitude() < sceneryTouch) {
          sceneryTouch = (near - foot).Magnitude();
          sceneryTouchId = actor->GetUniqueId();
        }
        const float before = health->GetHP();
        mgr.ApplyDamage(playerId, actor->GetUniqueId(), playerId,
                        CDamageInfo(shot.GetWeaponMode(), damage, 0.f, 0.f), filter, away);
        const CHealthInfo* after = actor->HealthInfo(mgr);
        if (broke < 4) {
          PortLog::Write("[vr] kick: struck scenery \"%s\": HP %.1f -> %.1f\n", actor->GetDebugName().c_str(), before,
                         after != nullptr ? after->GetHP() : 0.f);
        }
        ++broke;
      }
      hits += broke;
      bool wallTouched = false;
      if (tune.kickWave && PortSkillOpen(mgr, kPS_KickWave)) {
        const bool loaded = !x754_waveBeam.null() && mPortStompWaveShot.TryCache();
        CActor* touched = TCastToPtr< CActor >(
            mgr.ObjectById(enemyTouchId != kInvalidUniqueId ? enemyTouchId : sceneryTouchId));
        const bool touchedEnemy = touched != nullptr && enemyTouchId != kInvalidUniqueId;
        CRayCastResult wall;
        CVector3f legWay = foot - hip;
        const float legLength = legWay.Magnitude();
        legWay = legLength > 1.e-3f ? legWay * (1.f / legLength) : forward;
        if (touched == nullptr) {
          wall = mgr.RayStaticIntersection(hip, legWay, legLength + radius, kPortLassoWallFilter);
          wallTouched = wall.IsValid();
        }
        if ((touched != nullptr || wallTouched) && !loaded) {
          PortLog::Write("[vr] kick: no Wave blast: the Wave beam's charged shot is not loaded yet\n");
        } else if (touched != nullptr) {
          const rstl::optional_object< CAABox > box = touched->GetTouchBounds();
          const CVector3f aim = touchedEnemy ? touched->GetAimPosition(mgr, 0.f)
                                : box        ? (box->GetMinPoint() + box->GetMaxPoint()) * 0.5f
                                             : touched->GetTranslation();
          CVector3f way = aim - hip;
          way = way.CanBeNormalized() ? way.AsNormalized() : forward;
          float enter = (aim - hip).Magnitude();
          float t = 0.f;
          if (box && PortRayBox(hip, way, *box, t)) {
            enter = t;
          }
          const CVector3f start = hip + way * std::max(0.f, enter - 0.6f);
          const CVector3f end = hip + way * (enter + 2.f);
          if (touchedEnemy) {
            x754_waveBeam->PortSpawnMaceShot(CTransform4f::LookAt(start, end), mgr, touched->GetUniqueId(), 1.f,
                                             x834_27_underwater, dt, tune.kickWaveSize, tune.kickWaveDamage, 0.f);
          } else {
            x754_waveBeam->PortSpawnChargedShotScaled(CTransform4f::LookAt(start, end), mgr, kInvalidUniqueId, 1.f,
                                                      x834_27_underwater, dt, tune.kickWaveSize, tune.kickWaveDamage);
          }
          PortLog::Write("[vr] kick: Wave blast on %s \"%s\" (%.2f m from the hip; size x%.2f, damage x%.2f)\n",
                         touchedEnemy ? "the enemy" : "the scenery", touched->GetDebugName().c_str(), enter / upm,
                         tune.kickWaveSize, tune.kickWaveDamage);
        } else if (wallTouched) {
          const float t = (wall.GetPoint() - hip).Magnitude();
          const CVector3f start = hip + legWay * std::max(0.f, t - 0.6f);
          x754_waveBeam->PortSpawnChargedShotScaled(CTransform4f::LookAt(start, wall.GetPoint()), mgr,
                                                    kInvalidUniqueId, 1.f, x834_27_underwater, dt,
                                                    tune.kickWaveSize, tune.kickWaveDamage);
          PortLog::Write("[vr] kick: Wave blast on a %s %.2f m from the hip (size x%.2f, damage x%.2f)\n",
                         wall.GetPlane().GetNormal().GetZ() > 0.7f ? "floor" : "wall", t / upm, tune.kickWaveSize,
                         tune.kickWaveDamage);
        } else {
          PortLog::Write("[vr] kick: no Wave blast: the foot touched nothing\n");
        }
      }
      mgr.GetRumbleManager()->Rumble(mgr, hits > 0 || wallTouched ? kRFX_PlayerBump : kRFX_PlayerLand,
                                     hits > 0 || wallTouched ? 0.8f : 0.4f, kRP_Three);
      PortLog::Write("[vr] kick: KICK, %d hit, %d of them scenery (reach %.2f m round the foot)%s\n", hits, broke,
                     tune.kickSize * 0.6f, sPortKickDashMetres > 0.f ? ", after a homing dash" : "");
      if (flung > 0) {
        PortLog::Write("[vr] kick: %d flung by the dash (%.1f m dashed x %.2f = %.1f m, at most %.1f)\n", flung,
                       sPortKickDashMetres, tune.kickDashFlingPerM,
                       std::min(tune.kickDashFlingPerM * sPortKickDashMetres, tune.kickDashFlingMax),
                       tune.kickDashFlingMax);
      }
    }
    if (sPortKickT >= tune.kickTime) {
      sPortKickT = -1.f;
    }
    return;
  }
  static float sKickTestClock = 0.f;
  bool testKick = false;
  if (tune.kickTest && !PortVr::VrImmersive()) {
    sKickTestClock += dt;
    testKick = sKickTestClock >= 3.f;
    if (testKick) {
      sKickTestClock = 0.f;
    }
  }
  if (testKick || (kickPressed && mPortStompPhase == 0 && mPortStompCooldown <= 0.f && tune.kick)) {
    sPortKickT = 0.f;
    sPortKickHit = false;
    mPortStompCooldown = tune.stompCooldown;
    sPortKickPitch = 0.f;
    float headPitch = 0.f;
    CVector3f headAt, look;
    if (PortVr::VrHeadGaze(mgr.GetCameraManager()->GetCurrentCameraTransform(mgr), headAt, look)) {
      headPitch = std::asin(std::clamp(look.GetZ(), -1.f, 1.f));
      const float lo = std::min(tune.kickPitchMin, tune.kickPitchMax) * (3.14159265f / 180.f);
      const float hi = std::max(tune.kickPitchMin, tune.kickPitchMax) * (3.14159265f / 180.f);
      sPortKickPitch = std::clamp(headPitch, lo, hi);
    }
    sPortKickDashing = false;
    sPortKickAimSet = false;
    sPortKickDashMetres = 0.f;
    sPortKickDashTarget = kInvalidUniqueId;
    const char* homing = "";
    if (tune.kickDash && !testKick && player.GetOrbitState() == CPlayer::kOS_OrbitObject) {
      CPatterned* const target = TCastToPtr< CPatterned >(mgr.ObjectById(player.GetOrbitTargetId()));
      if (target != nullptr && target->IsAlive() && target->GetTouchBounds()) {
        const CVector3f hip = player.GetTranslation() + CVector3f(0.f, 0.f, tune.kickHeight * kickUpm);
        const CVector3f toward = PortBoxNearest(*target->GetTouchBounds(), hip) - hip;
        const float gap = toward.Magnitude();
        sPortKickDashTarget = target->GetUniqueId();
        if (gap > 1.e-3f) {
          sPortKickAim = toward * (1.f / gap);
          sPortKickAimSet = true;
          sPortKickPitch = kickPitchOf(sPortKickAim);
        }
        if (gap <= kickArrive) {
          homing = ", the locked enemy already in reach (no dash)";
        } else if (tune.kickDashMaxM > 0.f && gap > tune.kickDashMaxM * kickUpm) {
          homing = ", the locked enemy past kick_dash_max_m (no dash)";
          PortLog::Write("[vr] kick: locked \"%s\" is %.1f m away, past kick_dash_max_m %.1f: no dash\n",
                         target->GetDebugName().c_str(), gap / kickUpm, tune.kickDashMaxM);
        } else if (mPortDashTime > 0.f) {
          homing = ", the locked enemy out of reach but a dash is running (no homing)";
        } else if (mPortClimbMode != 0) {
          homing = ", the locked enemy out of reach but she is holding on (no homing)";
        } else if (!PortSkillOpen(mgr, kPS_Dash)) {
          homing = ", the locked enemy out of reach but the dash is locked (Boost Ball)";
        } else {
          sPortKickDashing = true;
          sPortKickDashStart = player.GetTranslation();
          sPortKickDashTime = 0.f;
          sPortKickDashGap = 1.e30f;
          sPortKickDashStuck = 0;
          PortSpawnDashGlow(mgr, mPortDashGlowId);
          mPortDashGlowFade = tune.dashGlowFade;
          CSfxManager::AddEmitter(0x5c4, player.GetTranslation(), CVector3f::Zero(), true, false, 0xb4,
                                  CSfxManager::kAllAreas);
          mgr.GetRumbleManager()->Rumble(mgr, kRFX_PlayerBump, 0.6f, kRP_Two);
          if (tune.kickDashImmune) {
            sPortDashImmune = std::max(sPortDashImmune, tune.dashImmuneAfter + dt);
          }
          homing = ", homing dash at the locked enemy";
          PortLog::Write("[vr] kick: homing dash at \"%s\", %.1f m away (arrives at %.2f m)\n",
                         target->GetDebugName().c_str(), gap / kickUpm, kickArrive / kickUpm);
        }
      }
    }
    sPortWallKickArmed = false;
    if (tune.wallKick && !testKick && mPortClimbMode == 1 &&
        TCastToConstPtr< CPatterned >(mgr.GetObjectById(mPortClimbActor)) == nullptr &&
        PortSkillOpen(mgr, kPS_WallKick)) {
      sPortWallKickArmed = true;
      homing = ", a wall kick if the foot reaches a wall (she is hanging on scenery)";
    }
    PortLog::Write("[vr] kick: start %s, head pitch %+.0f deg, kick pitched %+.0f%s\n",
                   onGround ? "on the ground" : "in the air", headPitch * (180.f / 3.14159265f),
                   sPortKickPitch * (180.f / 3.14159265f), homing);
    return;
  }
  if (pressed && mPortStompPhase == 0 && mPortStompCooldown <= 0.f) {
    mPortStompPhase = onGround ? 1 : 2;
    mPortStompTimer = 0.f;
    sPortStompVis = 0.f;
    sPortStompVisAir = !onGround;
    mPortStompCooldown = tune.stompCooldown;
    const CVector3f v = player.GetVelocityWR();
    mPortStompDropFlat = CVector3f(v.GetX() * 0.5f, v.GetY() * 0.5f, 0.f);
    sPortStompStartZ = player.GetTranslation().GetZ();
    PortLog::Write("[vr] stomp: start %s\n", onGround ? "on the ground" : "in the air (dropping)");
  }
  if (mPortStompPhase == 0) {
    sPortStompDrop = false;
    return;
  }
  mPortStompTimer += dt;
  bool land = false;
  if (mPortStompPhase == 1) {
    land = mPortStompTimer >= tune.stompRaise;
  } else if (onGround) {
    land = true;
  } else if (mPortStompTimer > 3.f) {
    PortLog::Write("[vr] stomp: no ground under her in 3 s, given up\n");
    mPortStompPhase = 0;
    sPortStompDrop = false;
    return;
  } else {
    const float upm = mPortVrUnitsPerMeter > 0.f ? mPortVrUnitsPerMeter : 1.5f;
    const float start = tune.stompDropSpeed;
    const float metres = std::max(0.f, (sPortStompStartZ - player.GetTranslation().GetZ()) / upm);
    float speed = start * std::pow(1.f + tune.stompAccel * upm / start, metres);
    speed = std::min(speed, std::max(tune.stompDropMax, start));
    sPortStompDrop = true;
    sPortStompVelocity = mPortStompDropFlat - CVector3f(0.f, 0.f, speed);
  }
  const auto clamp01 = [](float x) { return x < 0.f ? 0.f : (x > 1.f ? 1.f : x); };
  float legRaise = 0.f;
  float legSlam = 0.f;
  if (mPortStompPhase == 1) {
    const float rise = tune.stompRaise - tune.stompSlam > 0.01f ? tune.stompRaise - tune.stompSlam : 0.01f;
    legRaise = clamp01(mPortStompTimer / rise);
    legSlam = clamp01((mPortStompTimer - rise) / slamTime);
  } else {
    legRaise = clamp01(mPortStompTimer / (tune.stompRaise > 0.01f ? tune.stompRaise : 0.01f));
  }
  if (!land) {
    updateLeg(true, legRaise, legSlam, 0.f);
    return;
  }
  sPortStompAfter = 0.f;
  sPortStompSlamAtLand = legSlam;
  updateLeg(true, 1.f, legSlam, 0.f);
  const int phase = mPortStompPhase;
  mPortStompPhase = 0;
  sPortStompDrop = false;
  CVector3f forward = player.GetTransform().GetForward();
  forward = CVector3f(forward.GetX(), forward.GetY(), 0.f);
  forward = forward.CanBeNormalized() ? forward.AsNormalized() : CVector3f(0.f, 1.f, 0.f);
  const CVector3f right(forward.GetY(), -forward.GetX(), 0.f);
  const CVector3f foot =
      player.GetTranslation() + forward * tune.stompForward + right * tune.stompSide + CVector3f(0.f, 0.f, 0.1f);
  const float upmLand = mPortVrUnitsPerMeter > 0.f ? mPortVrUnitsPerMeter : 1.5f;
  const float fallen = phase == 2 ? std::max(0.f, (sPortStompStartZ - player.GetTranslation().GetZ()) / upmLand) : 0.f;
  const bool waveDrop = tune.stompWave && phase == 2 && fallen >= tune.stompWaveFrom;
  const float scale = tune.stompWavePerMetre * std::min(fallen, std::max(tune.stompWaveMaxAt, tune.stompWaveFrom));
  const float plasmaShot = gpTweakPlayerGun->GetBeamInfo(CPlayerState::kBI_Plasma).x4_normal.GetDamage();
  const float shroomDamage = PortShroomBurstDamage();
  const float burstScale = tune.stompBurstDamage * plasmaShot / (shroomDamage > 0.01f ? shroomDamage : 0.01f);
  const float size = waveDrop ? tune.stompSize * scale : tune.stompBurstSize;
  const float damage = waveDrop ? tune.stompDamage * scale : burstScale;
  if (tune.stompDropsBomb && PortSkillOpen(mgr, kPS_StompBomb) && x784_bombEffects.size() > kBW_Bomb &&
      x784_bombEffects[kBW_Bomb].size() >= 2) {
    const bool big = phase == 2 && fallen >= tune.stompWaveFrom;
    const float bombSize = tune.stompSize * (big ? scale : tune.stompGroundBombSize);
    const float bombScale = tune.stompDamage * (big ? scale : tune.stompGroundBombDamage);
    const CDamageInfo waveShot = !x754_waveBeam.null()
                                     ? x754_waveBeam->GetDamageInfo(mgr, CPlayerState::kCS_Charged, 1.f)
                                     : gpTweakPlayerGun->GetBeamInfo(CPlayerState::kBI_Wave).x20_charged;
    const float bombDamage = waveShot.GetDamage() * bombScale;
    const float bombRadius = std::max(waveShot.GetRadius(), 1.f) * bombSize;
    CDamageInfo info(gpTweakPlayerGun->GetBombInfo().GetWeaponMode(), bombDamage, bombRadius,
                     waveShot.GetKnockBackPower() * bombScale);
    info.SetRadiusDamage(std::max(waveShot.GetRadiusDamage() * bombScale, bombDamage * 0.5f));
    const float half = gpTweakPlayer->GetPlayerBallHalfExtent();
    const CVector3f at = foot + CVector3f(0.f, 0.f, std::max(0.f, std::min(half * bombSize, half) - 0.1f));
    CBomb* const bomb = rs_new CBomb(x784_bombEffects[kBW_Bomb][0], x784_bombEffects[kBW_Bomb][1],
                                     mgr.AllocateUniqueId(), player.GetCurrentAreaId(), x538_playerId, 0.f,
                                     CTransform4f::Translate(at), info);
    if (x784_bombEffects[kBW_Bomb].size() > 2) {
      bomb->SetAttractEffect(x784_bombEffects[kBW_Bomb][2]);
    }
    bomb->PortSetEffectScale(bombSize);
    mgr.AddObject(*bomb);
    const ushort sfx = player.PortHardLandSfx(mgr);
    if (sfx != 0xffff) {
      CSfxManager::SfxStart(sfx, 127, 64, true);
    }
    mgr.GetRumbleManager()->Rumble(mgr, kRFX_PlayerLand, 1.f, kRP_Three);
    PortLog::Write("[vr] stomp: STOMP %s, Morph Ball bomb (%s: size x%.2f, damage x%.2f = %.1f damage, radius %.2f m, "
                   "splash %.1f; %.1f m fallen), sound %04X\n",
                   phase == 1 ? "on the ground" : "after the drop", big ? "by the drop" : "ground size", bombSize,
                   bombScale, bombDamage, bombRadius / upmLand, info.GetRadiusDamage(), fallen, uint(sfx));
    return;
  }
  bool wave = false;
  if (waveDrop && !x754_waveBeam.null() && mPortStompWaveShot.TryCache()) {
    const CVector3f from = foot + CVector3f(0.f, 0.f, 0.6f);
    const CVector3f to = foot - CVector3f(0.f, 0.f, 4.f);
    x754_waveBeam->PortSpawnChargedShotScaled(CTransform4f::LookAt(from, to, forward), mgr, kInvalidUniqueId, 1.f,
                                              x834_27_underwater, dt, size, damage);
    wave = true;
  }
  const bool burst =
      wave || PortSpawnShroomBurst(mgr, foot, player.GetUniqueId(), waveDrop ? burstScale : damage,
                                   waveDrop ? tune.stompBurstSize : size, tune.stompBomb);
  const ushort sfx = player.PortHardLandSfx(mgr);
  if (sfx != 0xffff) {
    CSfxManager::SfxStart(sfx, 127, 64, true);
  }
  mgr.GetRumbleManager()->Rumble(mgr, kRFX_PlayerLand, 1.f, kRP_Three);
  PortLog::Write("[vr] stomp: STOMP %s, %s %s (size x%.2f, damage x%.2f; %.1f m fallen), "
                 "sound %04X\n",
                 phase == 1 ? "on the ground" : "after the drop", wave ? "Wave charged blast" : "shroom burst",
                 burst ? "yes" : "NO", size, damage, fallen, uint(sfx));
}

namespace {
struct SPortShield {
  bool up = false;
  CVector3f center = CVector3f::Zero();
  CVector3f normal = CVector3f(0.f, 1.f, 0.f);
  CVector3f right = CVector3f(1.f, 0.f, 0.f);
  CVector3f upDir = CVector3f(0.f, 0.f, 1.f);
  CVector3f panel[3][4];
  CVector3f panelNormal[3];
  float reach = 0.f;
  float margin = 0.f;
  bool bubble = false;
  float radius = 0.f;
  CVector3f bubbleAt = CVector3f::Zero();
  bool bubbleAtSet = false;
  float flash = 0.f;
  float clock = 0.f;
  float raisedAt = 0.f;
  int bounced = 0;
  int shoved = 0;
  TUniqueId pushIds[8] = {kInvalidUniqueId, kInvalidUniqueId, kInvalidUniqueId, kInvalidUniqueId,
                          kInvalidUniqueId, kInvalidUniqueId, kInvalidUniqueId, kInvalidUniqueId};
  float pushTimes[8] = {-100.f, -100.f, -100.f, -100.f, -100.f, -100.f, -100.f, -100.f};
};
SPortShield sPortShield;
}

namespace {
bool sPortClimbHanging = false;
CVector3f sPortClimbVelocity = CVector3f::Zero();
bool sPortClimbFlingPending = false;
CVector3f sPortClimbFlingVelocity = CVector3f::Zero();
float sPortClimbCarry = 0.f;
bool sPortClimbJumpLetGo = false;
CVector3f sPortClimbFlingNow = CVector3f::Zero();

bool PortRayBox(const CVector3f& o, const CVector3f& d, const CAABox& box, float& t) {
  const float lo[3] = {box.GetMinPoint().GetX(), box.GetMinPoint().GetY(), box.GetMinPoint().GetZ()};
  const float hi[3] = {box.GetMaxPoint().GetX(), box.GetMaxPoint().GetY(), box.GetMaxPoint().GetZ()};
  const float org[3] = {o.GetX(), o.GetY(), o.GetZ()};
  const float dir[3] = {d.GetX(), d.GetY(), d.GetZ()};
  float tNear = 0.f;
  float tFar = 1.e30f;
  for (int a = 0; a < 3; ++a) {
    if (std::fabs(dir[a]) < 1.e-6f) {
      if (org[a] < lo[a] || org[a] > hi[a]) {
        return false;
      }
      continue;
    }
    float t0 = (lo[a] - org[a]) / dir[a];
    float t1 = (hi[a] - org[a]) / dir[a];
    if (t0 > t1) {
      std::swap(t0, t1);
    }
    tNear = t0 > tNear ? t0 : tNear;
    tFar = t1 < tFar ? t1 : tFar;
    if (tNear > tFar) {
      return false;
    }
  }
  t = tNear;
  return true;
}

CVector3f PortBoxNearest(const CAABox& box, const CVector3f& p) {
  const CVector3f& lo = box.GetMinPoint();
  const CVector3f& hi = box.GetMaxPoint();
  return CVector3f(CMath::Clamp(lo.GetX(), p.GetX(), hi.GetX()), CMath::Clamp(lo.GetY(), p.GetY(), hi.GetY()),
                   CMath::Clamp(lo.GetZ(), p.GetZ(), hi.GetZ()));
}

void PortVrClimbBurst(CStateManager& mgr, const CVector3f& pos, float size) {
  if (size <= 0.f || gpTweakGunRes == nullptr) {
    return;
  }
  const TUniqueId id = mgr.AllocateUniqueId();
  if (CExplosion* burst = rs_new CExplosion(
          TLockedToken< CGenDescription >(gpSimplePool->GetObj(SObjectTag('PART', gpTweakGunRes->x2c_bombExplode))),
          id, true, CEntityInfo(mgr.GetPlayer()->GetCurrentAreaId(), CEntity::NullConnectionList),
          rstl::string_l("PortVr climb burst"), CTransform4f::Translate(pos), 0, CVector3f(size, size, size),
          CColor::White())) {
    mgr.AddObject(burst);
  }
}

struct SPortPunch {
  bool valid[3];
  CVector3f prev[3];
  TUniqueId ids[8];
  float times[8];
  float clock;
  int logged;
  SPortPunch() : clock(0.f), logged(0) {
    for (int i = 0; i < 3; ++i) {
      valid[i] = false;
      prev[i] = CVector3f::Zero();
    }
    for (int i = 0; i < 8; ++i) {
      ids[i] = kInvalidUniqueId;
      times[i] = -100.f;
    }
  }
};
SPortPunch sPortPunch;
}

bool PortVrClimbHanging() { return sPortClimbHanging; }
bool PortVrClimbVelocity(CVector3f& velocity) {
  if (sPortClimbHanging) {
    velocity = sPortClimbVelocity;
    return true;
  }
  if (sPortClimbFlingPending) {
    sPortClimbFlingPending = false;
    velocity = sPortClimbFlingVelocity;
    return true;
  }
  return false;
}
bool PortVrClimbCarry() { return sPortClimbCarry > 0.f; }
void PortVrClimbJumpLetGo() {
  sPortClimbHanging = false;
  sPortClimbJumpLetGo = true;
}
void PortVrClimbJumpFling(CVector3f& velocity) {
  velocity = sPortClimbFlingNow;
  sPortClimbCarry = sPortVrHandTune.climbCarry;
}
int PortVrWallKickAir() { return sPortWallKickBurn > 0.f ? 1 : (sPortWallKickAir ? 2 : 0); }
void PortVrWallKickAirEnd(const char* why) {
  if (sPortWallKickAir) {
    PortLog::Write("[vr] wall kick: flight over, %s\n", why);
  }
  sPortWallKickAir = false;
  sPortWallKickBurn = 0.f;
}

void CPlayerGun::PortVrDrainStop(CStateManager& mgr, const char* why) {
  if (mPortDrainOn) {
    const CActor* was = TCastToConstPtr< CActor >(mgr.GetObjectById(mPortDrainTarget));
    const CHealthInfo* health = was != nullptr ? was->GetHealthInfo(mgr) : nullptr;
    const float now = health != nullptr ? (health->GetHP() > 0.f ? health->GetHP() : 0.f) : 0.f;
    if (now < mPortDrainLastHp) {
      mPortDrainOwed += (mPortDrainLastHp - now) * sPortVrHandTune.drainHeal;
      PortMetroidFill(mgr, mPortDrainLastHp - now);
    }
    const int pay = static_cast< int >(mPortDrainOwed + 0.5f);
    if (pay > 0) {
      CPlayerState& ps = *mgr.PlayerState();
      ps.IncrPickUp(CPlayerState::kIT_HealthRefill, pay);
    }
  }
  mPortDrainOwed = 0.f;
  if (mPortDrainBeam != kInvalidUniqueId) {
    mgr.DeleteObjectRequest(mPortDrainBeam);
    mPortDrainBeam = kInvalidUniqueId;
  }
  CSfxManager::SfxStop(mPortDrainSfx);
  mPortDrainSfx.Clear();
  if (mPortDrainOn) {
    PortLog::Write("[vr] drain: over (%s)\n", why);
  }
  mPortDrainOn = false;
  mPortDrainTarget = kInvalidUniqueId;
  mPortDrainTimer = 0.f;
  mPortDrainRespawn = 0.f;
}

void CPlayerGun::PortVrUpdateDrain(CStateManager& mgr, float dt) {
  if (dt <= 0.f) {
    return;
  }
  const PortVrHandTune& tune = sPortVrHandTune;
  CPlayerState& ps = *mgr.PlayerState();
  CPatterned* enemy = mPortClimbMode != 0 ? TCastToPtr< CPatterned >(mgr.ObjectById(mPortClimbActor)) : nullptr;
  if (enemy != nullptr && !enemy->IsAlive()) {
    enemy = nullptr;
  }
  if (enemy == nullptr || !tune.drain) {
    if (mPortDrainTarget != kInvalidUniqueId) {
      const CPatterned* was = TCastToConstPtr< CPatterned >(mgr.GetObjectById(mPortDrainTarget));
      const bool died = tune.drain && (was == nullptr || !was->IsAlive());
      const bool wasOn = mPortDrainOn;
      PortVrDrainStop(mgr, !tune.drain ? "drain=0" : died ? "it died" : "let go");
      if (died && wasOn && tune.metroid && tune.metroidRefill && mgr.GetPlayerState()->PortMetroidForm()) {
        CPlayerState::PortSetMetroidMeter(1.f);
        PortLog::Write("[vr] metroid: an enemy drained to death in the form: the bar is full again\n");
      } else if (died && wasOn && tune.metroid && tune.metroidFillEnemy > 0.f) {
        const float before = CPlayerState::PortMetroidMeter();
        CPlayerState::PortSetMetroidMeter(before + tune.metroidFillEnemy);
        const float after = CPlayerState::PortMetroidMeter();
        PortLog::Write("[vr] metroid: an enemy drained to death: the bar %.0f %% -> %.0f %%\n", before * 100.f,
                       after * 100.f);
        if (before < 1.f && after >= 1.f && !mgr.GetPlayerState()->PortMetroidForm()) {
          PortLog::Write("[vr] metroid: the bar is full (the toggle transforms)\n");
          mgr.GetRumbleManager()->PortRumble(mgr, ERumbleFxId(9), 0.8f, kRP_One, CRumbleManager::kPRS_GrappleArm);
        }
      }
    }
    return;
  }
  const TUniqueId id = enemy->GetUniqueId();
  if (id == mgr.GetBossId()) {
    if (mPortDrainTarget != id || mPortDrainOn) {
      PortVrDrainStop(mgr, "it has the boss bar");
      mPortDrainTarget = id;
      PortLog::Write("[vr] drain: none from %s \"%s\": it has the boss bar\n", typeid(*enemy).name(),
                     enemy->GetDebugName().c_str());
    }
    return;
  }
  if (id != mPortDrainTarget || !mPortDrainOn) {
    PortVrDrainStop(mgr, "another enemy");
    mPortDrainTarget = id;
    mPortDrainOn = true;
    const CHealthInfo* health = enemy->GetHealthInfo(mgr);
    mPortDrainLastHp = health != nullptr ? health->GetHP() : 0.f;
    mPortDrainOwed = 0.f;
    PortLog::Write("[vr] drain: on %s \"%s\" (its health %.1f, worth %.0f energy; Samus %.0f of %.0f)\n",
                   typeid(*enemy).name(), enemy->GetDebugName().c_str(), mPortDrainLastHp,
                   mPortDrainLastHp * tune.drainHeal, ps.GetHealthInfo().GetHP(), ps.CalculateHealth());
  }

  {
    const CHealthInfo* health = enemy->GetHealthInfo(mgr);
    const float now = health != nullptr ? health->GetHP() : mPortDrainLastHp;
    if (now < mPortDrainLastHp) {
      mPortDrainOwed += (mPortDrainLastHp - now) * tune.drainHeal;
      PortMetroidFill(mgr, mPortDrainLastHp - now);
    }
    mPortDrainLastHp = now;
  }
  mPortDrainTimer += dt;
  while (mPortDrainTimer >= tune.drainInterval) {
    mPortDrainTimer -= tune.drainInterval;
    const int pay = static_cast< int >(mPortDrainOwed);
    if (pay <= 0) {
      continue;
    }
    mPortDrainOwed -= static_cast< float >(pay);
    ps.IncrPickUp(CPlayerState::kIT_HealthRefill, pay);
    if (tune.drainRumble > 0.f) {
      mgr.GetRumbleManager()->PortRumble(mgr, ERumbleFxId(9), tune.drainRumble, kRP_One,
                                         CRumbleManager::kPRS_GrappleArm);
    }
  }

  CWaveBuster* beam = nullptr;
  if (mPortDrainBeam != kInvalidUniqueId) {
    beam = static_cast< CWaveBuster* >(mgr.ObjectById(mPortDrainBeam));
    if (beam != nullptr && (!beam->GetActive() || !beam->IsFiring())) {
      mgr.DeleteObjectRequest(mPortDrainBeam);
      beam = nullptr;
      mPortDrainRespawn = 0.25f;
      PortLog::Write("[vr] drain: the Wavebuster switched itself off; again in 0.25 s\n");
    }
    if (beam == nullptr) {
      mPortDrainBeam = kInvalidUniqueId;
    }
  }
  if (!tune.drainBeam) {
    if (beam != nullptr) {
      mgr.DeleteObjectRequest(mPortDrainBeam);
      mPortDrainBeam = kInvalidUniqueId;
    }
    CSfxManager::SfxStop(mPortDrainSfx);
    mPortDrainSfx.Clear();
    return;
  }
  CVector3f palm;
  CVector3f palmNormal;
  if (!x740_grappleArm->PortPalm(palm, palmNormal)) {
    return;
  }
  const CVector3f aim = enemy->GetAimPosition(mgr, 0.f);
  const CVector3f toAim = aim - palm;
  const float length = toAim.Magnitude();
  if (length < 0.05f) {
    return;
  }
  const bool vertical = std::fabs(toAim.GetZ()) > 0.98f * length;
  const CTransform4f xf =
      CTransform4f::LookAt(palm, aim, vertical ? CVector3f(0.f, 1.f, 0.f) : CVector3f(0.f, 0.f, 1.f));
  float curve = 1.f;
  if (tune.drainCurve > 0.f) {
    curve = length / tune.drainCurve;
    curve = curve < 0.15f ? 0.15f : curve > 1.f ? 1.f : curve;
  }
  if (beam == nullptr) {
    mPortDrainRespawn -= dt;
    if (!mPortDrainDescAsked) {
      mPortDrainDesc = TCachedToken< CWeaponDescription >(gpSimplePool->GetObj("WaveBuster"));
      mPortDrainDesc.Lock();
      mPortDrainDescAsked = true;
    }
    if (mPortDrainRespawn <= 0.f && mPortDrainDesc.TryCache()) {
      const CDamageInfo base = NWeaponTypes::get_shot_damage(gpTweakPlayerGun->GetComboDamage(2), mgr);
      const CDamageInfo damage(CWeaponMode(kWT_Wave, false, true, false), base.GetDamage() * tune.drainDamage,
                               base.GetRadius(), base.GetKnockBackPower());
      const uint attribs = CGameProjectile::GetBeamAttribType(kWT_Wave) | CWeapon::kPA_ComboShot;
      mPortDrainBeam = mgr.AllocateUniqueId();
      beam = rs_new CWaveBuster(mPortDrainDesc, kWT_Wave, xf, kMT_Player, damage, mPortDrainBeam, kInvalidAreaId,
                                x538_playerId, id, attribs);
      mgr.AddObject(*beam);
      beam->SetNewTarget(id, mgr);
      if (!CSfxManager::IsPlaying(mPortDrainSfx)) {
        mPortDrainSfx = NWeaponTypes::play_sfx(SFXsam_a_wavcofir_lp_00, false, true, 0x4a);
      }
      PortLog::Write("[vr] drain: Wavebuster from the palm, %.2f units to the target, %.0f damage a second, "
                     "curve x%.2f\n",
                     length, damage.GetDamage() * 60.f, curve);
    }
  }
  if (beam != nullptr) {
    beam->PortSetDrain(curve);
    beam->UpdateFx(xf, dt, mgr);
  }
}

namespace {
bool PortSegmentHitsBox(const CVector3f& a, const CVector3f& b, const CAABox& box, float pad) {
  const CVector3f lo = box.GetMinPoint() - CVector3f(pad, pad, pad);
  const CVector3f hi = box.GetMaxPoint() + CVector3f(pad, pad, pad);
  const float av[3] = {a.GetX(), a.GetY(), a.GetZ()};
  const float dv[3] = {b.GetX() - a.GetX(), b.GetY() - a.GetY(), b.GetZ() - a.GetZ()};
  const float lv[3] = {lo.GetX(), lo.GetY(), lo.GetZ()};
  const float hv[3] = {hi.GetX(), hi.GetY(), hi.GetZ()};
  float t0 = 0.f, t1 = 1.f;
  for (int i = 0; i < 3; ++i) {
    if (std::fabs(dv[i]) < 1.e-6f) {
      if (av[i] < lv[i] || av[i] > hv[i]) {
        return false;
      }
      continue;
    }
    float tn = (lv[i] - av[i]) / dv[i], tf = (hv[i] - av[i]) / dv[i];
    if (tn > tf) {
      std::swap(tn, tf);
    }
    t0 = tn > t0 ? tn : t0;
    t1 = tf < t1 ? tf : t1;
    if (t0 > t1) {
      return false;
    }
  }
  return true;
}
}

void CPlayerGun::PortMetroidFill(CStateManager& mgr, float healthLost) {
  const PortVrHandTune& tune = sPortVrHandTune;
  if (!tune.metroid || healthLost <= 0.f) {
    return;
  }
  const float before = CPlayerState::PortMetroidMeter();
  CPlayerState::PortSetMetroidMeter(before + healthLost * tune.metroidFill);
  const float after = CPlayerState::PortMetroidMeter();
  if (before < 1.f && after >= 1.f && !mgr.GetPlayerState()->PortMetroidForm()) {
    PortLog::Write("[vr] metroid: the bar is full (the toggle transforms)\n");
    mgr.GetRumbleManager()->PortRumble(mgr, ERumbleFxId(9), 0.8f, kRP_One, CRumbleManager::kPRS_GrappleArm);
  }
}

void CPlayerGun::PortMetroidSetForm(CStateManager& mgr, bool on, const char* why, float dt) {
  CPlayerState& ps = *mgr.PlayerState();
  if (on == ps.PortMetroidForm()) {
    return;
  }
  const PortVrHandTune& tune = sPortVrHandTune;
  CPlayer& player = *mgr.Player();
  if (!on) {
    PortVrUpdateSword(mgr, dt, false);
  }
  const int suitWas = int(ps.GetCurrentSuitRaw());
  ps.PortWearMetroidSuit(on);
  player.AsyncLoadSuit(mgr);
  const float size = on ? tune.metroidBurst : 0.5f * tune.metroidBurst;
  if (size > 0.f && x72c_currentBeam != nullptr) {
    const CVector3f foot = player.GetTranslation();
    const CVector3f from = foot + CVector3f(0.f, 0.f, 0.6f);
    const CVector3f to = foot - CVector3f(0.f, 0.f, 4.f);
    x72c_currentBeam->PortSpawnChargedShotScaled(CTransform4f::LookAt(from, to, player.GetTransform().GetForward()),
                                                 mgr, kInvalidUniqueId, 1.f, x834_27_underwater, dt, size, 0.f);
  }
  NWeaponTypes::play_sfx(SFXsam_a_combochg_00, x834_27_underwater, false, 0x4a);
  mgr.GetRumbleManager()->PortRumble(mgr, ERumbleFxId(9), 1.f, kRP_One, CRumbleManager::kPRS_Body);
  PortLog::Write("[vr] metroid: form %s (%s): suit %d -> %d, bar %.0f %%\n", on ? "ON" : "off", why, suitWas,
                 int(ps.GetCurrentSuitRaw()), CPlayerState::PortMetroidMeter() * 100.f);
}

void CPlayerGun::PortVrUpdateMetroid(CStateManager& mgr, float dt) {
  const PortVrHandTune& tune = sPortVrHandTune;
  CPlayerState& ps = *mgr.PlayerState();
  CPlayer& player = *mgr.Player();
  PortVr::VrSetMetroidBinding(tune.metroid ? tune.metroidBind : 0);
  CPatterned::PortSetStagger(tune.stagger, tune.staggerTime);
  if (dt <= 0.f) {
    return;
  }
  if (!tune.metroid) {
    PortMetroidSetForm(mgr, false, "metroid=0", dt);
    CPlayerState::PortTakeMetroidToggle();
    sPortMetroidPhazon = false;
    return;
  }
  const bool held = PortVr::VrMetroidHeld();
  const bool pressed = held && !mPortMetroidBindWas && mgr.GetCameraManager()->IsInFPCamera() &&
                       !player.GetDisableInput();
  mPortMetroidBindWas = held;
  const bool console = CPlayerState::PortTakeMetroidToggle();
  if (pressed || console) {
    const char* how = pressed ? "the toggle" : "console";
    if (ps.PortMetroidForm()) {
      PortMetroidSetForm(mgr, false, how, dt);
    } else if (tune.metroidFree || CPlayerState::PortMetroidMeter() >= 0.999f) {
      PortMetroidSetForm(mgr, true, tune.metroidFree ? (pressed ? "the toggle, metroid_free" : "console, metroid_free")
                                                     : how, dt);
    } else {
      PortLog::Write("[vr] metroid: %s with the bar at %.0f %%: it takes a full bar\n", how,
                     CPlayerState::PortMetroidMeter() * 100.f);
      mgr.GetRumbleManager()->PortRumble(mgr, ERumbleFxId(9), 0.3f, kRP_One, CRumbleManager::kPRS_GrappleArm);
    }
  }
  const bool phazon = tune.metroidPhazon && ps.PortMetroidForm();
  if (phazon != sPortMetroidPhazon) {
    PortLog::Write("[vr] metroid: %s\n", phazon ? "the Phazon Beam takes the Power Beam's place (metroid_phazon)"
                                                : "the Phazon Beam lets go (back to the Power Beam)");
    sPortMetroidPhazon = phazon;
  }
  if (!ps.PortMetroidForm()) {
    PortVrUpdateSword(mgr, dt, false);
    return;
  }
  const bool fireHeld = (x2f4_fireButtonStates & 0x1) != 0;
  const bool plasma = x310_currentBeam == CPlayerState::kBI_Plasma && !x833_28_phazonBeamActive;
  const bool byPull = sPortAxisSword;
  const bool big = byPull ? sPortAxisZone == 2 : tune.sword2 && mPortVrGrab;
  if (tune.sword && plasma && fireHeld && (byPull || big || !mPortVrGrab) &&
      player.GetMorphballTransitionState() == CPlayer::kMS_Unmorphed) {
    mPortSwordHeld += dt;
  } else {
    mPortSwordHeld = 0.f;
  }
  const float delay = big && !mPortSwordOn ? std::max(tune.swordDelay, tune.sword2Delay) : tune.swordDelay;
  const float charge = big && !mPortSwordOn && delay > 0.f ? std::min(1.f, mPortSwordHeld / delay) : 0.f;
  PortVrUpdateSword(mgr, dt, tune.sword && mPortSwordHeld >= delay, big, charge);
  if (tune.metroidFree) {
    return;
  }
  const float rate = (1.f / tune.metroidTime) * (mPortSwordOn ? tune.swordDrain : 1.f);
  CPlayerState::PortSetMetroidMeter(CPlayerState::PortMetroidMeter() - rate * dt);
  if (CPlayerState::PortMetroidMeter() <= 0.f) {
    PortMetroidSetForm(mgr, false, "the bar ran out", dt);
  }
}

void CPlayerGun::PortVrUpdateSword(CStateManager& mgr, float dt, bool want, bool big, float charge) {
  const PortVrHandTune& tune = sPortVrHandTune;
  if (!want) {
    if (mPortSwordOn) {
      PortLog::Write("[vr] sword: off after %.1f s, %d flung\n", mPortSwordTime, sPortSwordFlung);
      CSfxManager::SfxStop(mPortSwordSfx);
      mPortSwordSfx.Clear();
      mPortSwordOn = false;
    }
    PortVrLaser::SetSword(false, 0.f, 0.f);
    PortVrLaser::SetBlade(false, 0.f, 0.f, charge);
    return;
  }
  CPlayer& player = *mgr.Player();
  const float worldScale = PortVr::GetVrSettings().world_scale;
  const float upm = worldScale > 0.f ? worldScale : 1.53f;
  const CVector3f start = x4a8_gunWorldXf * x418_beamLocalXf.GetTranslation() + PortVr::VrCannonModelOffsetWorld();
  const CVector3f forward = x4a8_gunWorldXf.GetForward();
  if (!forward.CanBeNormalized()) {
    return;
  }
  const CVector3f dir = forward.AsNormalized();
  const float reachM = big ? tune.sword2Length : tune.swordLength;
  const float radiusM = big ? tune.sword2Radius : tune.swordRadius;
  const float dps = big ? tune.sword2Dps : tune.swordDps;
  const float flingScale = big ? tune.sword2Fling : tune.swordPushM;
  if (!mPortSwordOn || big != mPortSwordBig) {
    const bool regrip = mPortSwordOn;
    if (!regrip) {
      sPortSwordFlung = 0;
      for (SPortSwordPush& p : sPortSwordPushes) {
        p = SPortSwordPush();
      }
    }
    mPortSwordOn = true;
    mPortSwordBig = big;
    mPortSwordTime = 0.f;
    mPortSwordTimer = tune.swordTick;
    mPortSwordLastDir = dir;
    if (!CSfxManager::IsPlaying(mPortSwordSfx)) {
      mPortSwordSfx = NWeaponTypes::play_sfx(SFXsam_a_placofir_lp_00, x834_27_underwater, true, 0x4a);
    }
    PortLog::Write("[vr] sword: %s, %s (%.0f m at most, %.2f m either side, %.0f damage a second, %s %.2f)\n",
                   regrip ? (sPortAxisSword ? "pull changed" : "grip changed") : "ignited",
                   big ? (sPortAxisSword ? "deep pull: the big blade" : "two hands: the big blade")
                       : (sPortAxisSword ? "light pull: the small blade" : "one hand"),
                   reachM, radiusM, dps, big ? "fling times" : "push in metres", flingScale);
  }
  if (x32c_chargePhase != kCP_NotCharging) {
    CancelCharge(mgr, false);
    StopChargeSound(mgr);
    x32c_chargePhase = kCP_NotCharging;
    x340_chargeBeamFactor = 0.f;
  }
  mPortChargeLatch = true;
  const float maxLength = reachM * upm;
  const CRayCastResult wall = mgr.RayStaticIntersection(start, dir, maxLength, kPortLassoWallFilter);
  float length = maxLength;
  if (wall.IsValid()) {
    const float along = CVector3f::Dot(wall.GetPoint() - start, dir);
    length = along > 0.f ? along : 0.f;
  }
  bool door = false;
  if (big && length > 0.f) {
    TEntityList solids;
    mgr.BuildNearList(solids, start, dir, length, kPortLassoWallFilter, &player);
    TEntityList doors;
    for (TEntityList::iterator it = solids.begin(); it != solids.end(); ++it) {
      if (const CScriptDoor* const shutDoor = TCastToPtr< CScriptDoor >(mgr.ObjectById(*it))) {
        if (shutDoor->GetActive()) {
          doors.push_back(*it);
        }
      }
    }
    if (!doors.empty()) {
      TUniqueId doorId = kInvalidUniqueId;
      const CRayCastResult shut = mgr.RayWorldIntersection(doorId, start, dir, length, kPortLassoWallFilter, doors);
      if (shut.IsValid() && doorId != kInvalidUniqueId) {
        const float along = CVector3f::Dot(shut.GetPoint() - start, dir);
        length = along > 0.f ? (along < length ? along : length) : 0.f;
        door = true;
      }
    }
  }
  if (big) {
    PortVrLaser::SetSword(false, 0.f, 0.f);
    PortVrLaser::SetBlade(true, length / upm, mPortSwordTime, 0.f);
  } else {
    PortVrLaser::SetBlade(false, 0.f, 0.f, 0.f);
    PortVrLaser::SetSword(true, length / upm, tune.swordWidth);
  }
  mPortSwordTime += dt;
  mPortSwordTimer += dt;
  if (mPortSwordTimer < tune.swordTick) {
    return;
  }
  const float tickDt = mPortSwordTimer > 0.5f ? 0.5f : mPortSwordTimer;
  mPortSwordTimer = 0.f;
  float cosine = CVector3f::Dot(mPortSwordLastDir, dir);
  cosine = cosine < -1.f ? -1.f : (cosine > 1.f ? 1.f : cosine);
  const float angle = std::acos(cosine);
  int steps = static_cast< int >(std::ceil(angle / (2.f * 3.14159265f / 180.f)));
  steps = steps < 1 ? 1 : (steps > 30 ? 30 : steps);
  const float pad = radiusM * upm;
  const CVector3f endNow = start + dir * length;
  const CVector3f endWas = start + mPortSwordLastDir * length;
  CVector3f lo(std::min(start.GetX(), std::min(endNow.GetX(), endWas.GetX())) - pad,
               std::min(start.GetY(), std::min(endNow.GetY(), endWas.GetY())) - pad,
               std::min(start.GetZ(), std::min(endNow.GetZ(), endWas.GetZ())) - pad);
  CVector3f hi(std::max(start.GetX(), std::max(endNow.GetX(), endWas.GetX())) + pad,
               std::max(start.GetY(), std::max(endNow.GetY(), endWas.GetY())) + pad,
               std::max(start.GetZ(), std::max(endNow.GetZ(), endWas.GetZ())) + pad);
  TEntityList nearList;
  mgr.BuildNearList(nearList, CAABox(lo, hi), CMaterialFilter::skPassEverything, &player);
  const TUniqueId playerId = player.GetUniqueId();
  const CMaterialFilter filter = CMaterialFilter::MakeIncludeExclude(CMaterialList(kMT_Solid), CMaterialList(0));
  const float damage = dps * tickDt;
  int hits = 0;
  const CVector3f swing(dir.GetX() - mPortSwordLastDir.GetX(), dir.GetY() - mPortSwordLastDir.GetY(), 0.f);
  const CVector3f along(dir.GetX(), dir.GetY(), 0.f);
  const bool swept = angle > 2.f * (3.14159265f / 180.f) && swing.CanBeNormalized();
  const CVector3f flingWay =
      swept ? swing.AsNormalized() : (along.CanBeNormalized() ? along.AsNormalized() : CVector3f(0.f, 1.f, 0.f));
  if (mPortSwordTime <= tickDt + 1.e-3f) {
    PortLog::Write("[vr] sword: first cut, %.1f m long (%s), %d things near, %.0f deg swept\n", length / upm,
                   door ? "a shut door" : (wall.IsValid() ? "a wall" : "full length"), int(nearList.size()),
                   angle * (180.f / 3.14159265f));
  }
  for (TEntityList::iterator it = nearList.begin(); it != nearList.end(); ++it) {
    CActor* const actor = TCastToPtr< CActor >(mgr.ObjectById(*it));
    if (actor == nullptr || actor->GetUniqueId() == playerId) {
      continue;
    }
    const CHealthInfo* health = actor->GetHealthInfo(mgr);
    const rstl::optional_object< CAABox > box = actor->GetTouchBounds();
    if (health == nullptr || health->GetHP() <= 0.f || !box) {
      continue;
    }
    bool inIt = false;
    for (int s = 0; s <= steps && !inIt; ++s) {
      const float q = static_cast< float >(s) / static_cast< float >(steps);
      CVector3f d = mPortSwordLastDir * (1.f - q) + dir * q;
      d = d.CanBeNormalized() ? d.AsNormalized() : dir;
      inIt = PortSegmentHitsBox(start, start + d * length, *box, pad);
    }
    if (!inIt) {
      continue;
    }
    CPatterned* const enemy = flingScale > 0.f ? TCastToPtr< CPatterned >(actor) : nullptr;
    SPortSwordPush* pushed = nullptr;
    if (enemy != nullptr && !big) {
      for (SPortSwordPush& p : sPortSwordPushes) {
        if (p.id == enemy->GetUniqueId()) {
          pushed = &p;
        }
      }
    }
    const bool pushWait =
        pushed != nullptr && mPortMaceClock >= pushed->at && mPortMaceClock - pushed->at < tune.swordPushEvery;
    if (enemy != nullptr && enemy->IsAlive() && enemy->GetUniqueId() != mPortClimbActor && !pushWait &&
        !PortMaceFlingLive(enemy->GetUniqueId())) {
      const float metres = big ? PortMaceFlingSizeMetres(*enemy, upm) * flingScale : flingScale;
      if (metres >= 0.01f) {
        PortStartMaceFling(mgr, *enemy, flingWay, upm, metres);
        if (PortMaceFlingLive(enemy->GetUniqueId())) {
          if (sPortSwordFlung < 6) {
            PortLog::Write("[vr] sword: %s \"%s\" %.2f m %s\n", big ? "flung" : "pushed",
                           enemy->GetDebugName().c_str(), metres,
                           swept ? "the way the blade swung" : "along the blade");
          }
          ++sPortSwordFlung;
          if (!big) {
            if (pushed == nullptr) {
              pushed = &sPortSwordPushes[sPortSwordPushNext];
              sPortSwordPushNext = (sPortSwordPushNext + 1) % 8;
            }
            pushed->id = enemy->GetUniqueId();
            pushed->at = mPortMaceClock;
          }
        }
      }
    }
    mgr.ApplyDamage(playerId, actor->GetUniqueId(), playerId, CDamageInfo(CWeaponMode::Plasma(), damage, 0.f, 0.f),
                    filter, CVector3f::Zero());
    if (CPatterned* const cut = TCastToPtr< CPatterned >(actor)) {
      PortFlingRagDoll(mgr, *cut, nullptr, "on the blade");
    }
    ++hits;
  }
  mPortSwordLastDir = dir;
  if (hits > 0) {
    mgr.GetRumbleManager()->PortRumble(mgr, ERumbleFxId(9), 0.3f, kRP_One, CRumbleManager::kPRS_ArmCannon);
  }
}

void CPlayerGun::PortVrClimbRelease(CStateManager& mgr, const char* why, bool fling, bool jumped) {
  const PortVrHandTune& tune = sPortVrHandTune;
  CPlayer& player = *mgr.Player();
  const int mode = mPortClimbMode;
  mPortClimbMode = 0;
  sPortClimbHanging = false;
  if (mPortClimbBeamOn) {
    mPortClimbBeamOn = false;
    x740_grappleArm->PortLassoBeam(mgr, false, CVector3f::Zero(), CVector3f::Zero(), 0.f, false, 0.f);
  }
  if (mode == 2) {
    CPatterned* enemy = TCastToPtr< CPatterned >(mgr.ObjectById(mPortClimbActor));
    CVector3f v = mPortClimbVel * tune.climbThrow;
    if (v.Magnitude() > tune.climbThrowMax && v.CanBeNormalized()) {
      v = v.AsNormalized() * tune.climbThrowMax;
    }
    if (enemy != nullptr && enemy->IsAlive() && fling && v.Magnitude() >= tune.climbFlingMin) {
      mPortClimbThrown = mPortClimbActor;
      mPortClimbThrowVel = v;
      mPortClimbThrowTime = 0.f;
      const CVector3f at = enemy->GetTranslation();
      PortLog::Write("[vr] climb: threw %s \"%s\" at %.1f units a second (%.1f, %.1f, %.1f) from (%.1f, %.1f, %.1f) "
                     "(%s)\n", typeid(*enemy).name(), enemy->GetDebugName().c_str(), v.Magnitude(), v.GetX(),
                     v.GetY(), v.GetZ(), at.GetX(), at.GetY(), at.GetZ(), why);
    } else {
      PortLog::Write("[vr] climb: let go of the small enemy (%s)\n", why);
    }
  } else if (mode == 1) {
    CVector3f v = mPortClimbVel * tune.climbFling;
    if (v.Magnitude() > tune.climbFlingMax && v.CanBeNormalized()) {
      v = v.AsNormalized() * tune.climbFlingMax;
    }
    if (fling && v.Magnitude() >= tune.climbFlingMin) {
      if (!jumped) {
        sPortClimbFlingPending = true;
        sPortClimbFlingVelocity = v;
      }
      sPortClimbCarry = tune.climbCarry;
      const float g = -player.GetGravity() > 0.1f ? -player.GetGravity() : 0.1f;
      const float z0 = player.GetTranslation().GetZ();
      const float vz = v.GetZ();
      const float disc = vz * vz + 2.f * g * (z0 - mPortClimbStartZ);
      const float back = disc > 0.f ? (vz + std::sqrt(disc)) / g : 0.f;
      mPortClimbCooldown = back > tune.climbCooldown ? back : tune.climbCooldown;
      PortLog::Write("[vr] climb: %s (%.1f, %.1f, %.1f) = %.1f units a second after %.2f s hanging, %.1f above the "
                     "hang's start; grab back in %.2f s (%.2f s to fall below the start) (%s)\n",
                     jumped ? "jump + fling" : "fling", v.GetX(), v.GetY(), v.GetZ(), v.Magnitude(), mPortClimbTime,
                     z0 - mPortClimbStartZ, mPortClimbCooldown, back, why);
    } else {
      PortLog::Write("[vr] climb: let go after %.1f s (%s)\n", mPortClimbTime, why);
    }
  }
  if (mPortClimbActor != mPortClimbThrown) {
    PortReleaseEnemy(mgr, mPortClimbActor, why);
  }
  mPortClimbActor = kInvalidUniqueId;
}

void CPlayerGun::PortVrUpdateClimb(CStateManager& mgr, float dt) {
  const PortVrHandTune& tune = sPortVrHandTune;
  CPlayer& player = *mgr.Player();
  sPortClimbFlingPending = false;
  const float upm = mPortVrUnitsPerMeter > 0.f ? mPortVrUnitsPerMeter : 1.5f;
  const bool onGround = player.GetPlayerMovementState() == NPlayer::kMS_OnGround;
  sPortClimbCarry = onGround ? 0.f : (sPortClimbCarry > dt ? sPortClimbCarry - dt : 0.f);
  if (mPortClimbCooldown > 0.f) {
    mPortClimbCooldown -= dt;
    if (mPortClimbCooldown <= 0.f) {
      mPortClimbCooldown = 0.f;
      if (tune.climbRumble > 0.f) {
        mgr.GetRumbleManager()->PortRumble(mgr, ERumbleFxId(9), 0.5f * tune.climbRumble, kRP_One,
                                           CRumbleManager::kPRS_GrappleArm);
      }
      PortLog::Write("[vr] climb: grab ready again\n");
    }
  }
  PortVrUpdateThrown(mgr, dt);
  if (sPortClimbJumpLetGo) {
    sPortClimbJumpLetGo = false;
    if (mPortClimbMode != 0) {
      PortVrClimbRelease(mgr, "Jump", true, true);
    }
  }
  if (sPortWallKickAsk) {
    sPortWallKickAsk = false;
    if (mPortClimbMode != 0) {
      PortVrClimbRelease(mgr, "wall kick", false);
    }
    sPortWallKickBurn = 0.12f;
    sPortWallKickAge = 0.f;
    sPortWallKickAir = true;
    mPortClimbCooldown = tune.wallKickCooldown;
    CSfxManager::AddEmitter(0x5c4, player.GetTranslation(), CVector3f::Zero(), true, false, 0xb4,
                            CSfxManager::kAllAreas);
    mgr.GetRumbleManager()->Rumble(mgr, kRFX_PlayerBump, 0.8f, kRP_Two);
    PortLog::Write("[vr] wall kick: off the wall, %.2f s of flight if nothing is in the way, the grab back in %.2f s, "
                   "the space jump %s\n",
                   sPortWallKickFlight, tune.wallKickCooldown,
                   mgr.GetPlayerState()->GetItemAmount(CPlayerState::kIT_SpaceJumpBoots) != 0
                       ? "kept for this flight"
                       : "not owned yet");
  }
  if (sPortWallKickBurn > 0.f) {
    const float g = std::max(0.1f, -player.GetGravity());
    sPortClimbFlingPending = true;
    sPortClimbFlingVelocity = sPortWallKickVelocity + CVector3f(0.f, 0.f, -g * sPortWallKickAge);
    sPortClimbCarry = std::max(tune.climbCarry, sPortWallKickFlight - sPortWallKickAge);
    sPortWallKickAge += dt;
    sPortWallKickBurn -= dt;
  }
  const bool held = PortVr::VrGrabHeld();
  if (!held) {
    mPortClimbSqueezeUsed = false;
  }
  const bool able = tune.climb && dt > 0.f && PortVr::VrCannonTracked() && mPortVrFloatWanted && !mPortVrGrab &&
                    !mPortShieldUp &&
                    player.GetMorphballTransitionState() == CPlayer::kMS_Unmorphed &&
                    mgr.GetCameraManager()->IsInFPCamera() && !x740_grappleArm->IsGrappling() &&
                    player.GetGrappleState() == CPlayer::kGS_None;
  CVector3f palm;
  CVector3f palmNormal;
  const bool havePalm = x740_grappleArm->PortPalm(palm, palmNormal);
  if (mPortClimbMode != 0 && (!able || !havePalm)) {
    const char* why = !havePalm                                      ? "the hand can't hold now: no palm"
                      : mPortVrGrab                                  ? "the hand can't hold now: it took the cannon"
                      : !mPortVrFloatWanted                          ? "the hand can't hold now: no floating hand"
                      : x740_grappleArm->IsGrappling() || player.GetGrappleState() != CPlayer::kGS_None
                          ? "the hand can't hold now: grappling"
                      : player.GetMorphballTransitionState() != CPlayer::kMS_Unmorphed
                          ? "the hand can't hold now: morphing"
                      : !mgr.GetCameraManager()->IsInFPCamera()     ? "the hand can't hold now: not first person"
                                                                     : "the hand can't hold now";
    PortVrClimbRelease(mgr, why, false);
  } else if (mPortClimbMode != 0 && !held) {
    PortVrClimbRelease(mgr, "hand opened", true);
  }

  if (mPortLassoHandoff != kInvalidUniqueId) {
    const TUniqueId handoffId = mPortLassoHandoff;
    mPortLassoHandoff = kInvalidUniqueId;
    CPatterned* caught = TCastToPtr< CPatterned >(mgr.ObjectById(handoffId));
    const rstl::optional_object< CAABox > caughtBox =
        caught != nullptr ? caught->GetTouchBounds() : rstl::optional_object< CAABox >();
    const char* refused = caught == nullptr || !caught->IsAlive() ? "it is gone"
                          : handoffId == mgr.GetBossId()          ? "it has the boss bar"
                          : !caughtBox                            ? "it has no box"
                          : mPortClimbMode != 0                   ? "the hand already holds something"
                          : !held                                 ? "the grip opened"
                          : !havePalm                             ? "no palm"
                          : !able                                 ? "the hand can't hold now"
                                                                  : nullptr;
    if (refused != nullptr) {
      PortLog::Write("[vr] lasso: catch not taken into the hand (%s)\n", refused);
      PortReleaseEnemy(mgr, handoffId, "lasso over");
    } else {
      const CVector3f sides = caughtBox->GetMaxPoint() - caughtBox->GetMinPoint();
      const float size = std::max(sides.GetX(), std::max(sides.GetY(), sides.GetZ()));
      const CVector3f point = PortBoxNearest(*caughtBox, palm);
      const bool small = size < tune.climbSmallSize;
      mPortClimbActor = handoffId;
      if (small) {
        mPortClimbMode = 2;
        mPortClimbHold = caught->GetTranslation() - palm;
      } else {
        mPortClimbMode = 1;
        mPortClimbAnchor = caught->GetTransform().GetInverse() * point;
      }
      mPortClimbBeam = point - palm;
      mPortClimbSqueezeUsed = true;
      mPortClimbStartZ = player.GetTranslation().GetZ();
      mPortClimbVel = CVector3f::Zero();
      mPortClimbPrevPalm = palm;
      mPortClimbTime = 0.f;
      if (tune.climbRumble > 0.f) {
        mgr.GetRumbleManager()->PortRumble(mgr, kRFX_PlayerBump, tune.climbRumble, kRP_Two,
                                           CRumbleManager::kPRS_GrappleArm);
      }
      PortLog::Write("[vr] lasso: catch %s \"%s\" (size %.1f) taken into the hand, grip still squeezed: %s, %.2f m "
                     "from the palm\n",
                     typeid(*caught).name(), caught->GetDebugName().c_str(), size,
                     small ? "small, in the hand (dragging)" : "held by the hang", (point - palm).Magnitude() / upm);
    }
  }

  if (mPortClimbMode == 0 && held && !mPortClimbSqueezeUsed && mPortClimbCooldown <= 0.f && able && havePalm &&
      !mPortVrNearCannon && !mPortVrOffTrigger && mPortStompPhase == 0) {
    const float reach = tune.climbReach * upm;
    const float range = tune.climbRange * upm;
    CVector3f dirs[5];
    int dirCount = 0;
    if (palmNormal.CanBeNormalized()) {
      const CVector3f n = palmNormal.AsNormalized();
      CVector3f side = CVector3f::Cross(n, CVector3f(0.f, 0.f, 1.f));
      if (!side.CanBeNormalized()) {
        side = CVector3f::Cross(n, CVector3f(1.f, 0.f, 0.f));
      }
      side = side.AsNormalized();
      const CVector3f up = CVector3f::Cross(side, n).AsNormalized();
      const float tilt = 0.2126f;
      dirs[dirCount++] = n;
      dirs[dirCount++] = (n + side * tilt).AsNormalized();
      dirs[dirCount++] = (n - side * tilt).AsNormalized();
      dirs[dirCount++] = (n + up * tilt).AsNormalized();
      dirs[dirCount++] = (n - up * tilt).AsNormalized();
    }
    TEntityList nearList;
    const float span = range + reach + 3.f;
    const CVector3f ext(span, span, span);
    mgr.BuildNearList(nearList, CAABox(palm - ext, palm + ext), CMaterialFilter::skPassEverything, &player);
    CActor* best = nullptr;
    CPatterned* bestEnemy = nullptr;
    float bestT = range + 1.f;
    CVector3f bestPoint = palm;
    float bestSize = 0.f;
    bool scenery = false;
    for (TEntityList::iterator it = nearList.begin(); it != nearList.end(); ++it) {
      CActor* actor = TCastToPtr< CActor >(mgr.ObjectById(*it));
      if (actor == nullptr || actor->GetUniqueId() == mPortClimbThrown) {
        continue;
      }
      CPatterned* enemy = TCastToPtr< CPatterned >(actor);
      const CScriptPlatform* platform = TCastToConstPtr< CScriptPlatform >(actor);
      if (enemy != nullptr ? !enemy->IsAlive() : platform == nullptr) {
        continue;
      }
      const rstl::optional_object< CAABox > bounds = actor->GetTouchBounds();
      if (!bounds) {
        continue;
      }
      float t = -1.f;
      CVector3f point = palm;
      const CVector3f nearest = PortBoxNearest(*bounds, palm);
      if ((nearest - palm).Magnitude() <= reach) {
        t = 0.f;
        point = nearest;
      } else {
        for (int d = 0; d < dirCount; ++d) {
          float hitT = 0.f;
          if (PortRayBox(palm, dirs[d], *bounds, hitT) && hitT <= range && (t < 0.f || hitT < t)) {
            t = hitT;
            point = palm + dirs[d] * hitT;
          }
        }
      }
      if (t >= 0.f && t < bestT) {
        bestT = t;
        bestPoint = point;
        best = actor;
        bestEnemy = enemy;
        const CVector3f sides = bounds->GetMaxPoint() - bounds->GetMinPoint();
        bestSize = std::max(sides.GetX(), std::max(sides.GetY(), sides.GetZ()));
      }
    }
    const CCollidableSphere touch(CSphere(CVector3f::Zero(), reach), CMaterialList(kMT_Solid));
    if (bestT > 0.f && CGameCollision::DetectStaticCollisionBoolean(mgr, touch, CTransform4f::Translate(palm),
                                                                    kPortLassoWallFilter)) {
      bestT = 0.f;
      bestPoint = palm;
      best = nullptr;
      bestEnemy = nullptr;
      scenery = true;
    } else if (bestT > 0.f) {
      for (int d = 0; d < dirCount; ++d) {
        const CRayCastResult wall = mgr.RayStaticIntersection(palm, dirs[d], range, kPortLassoWallFilter);
        if (!wall.IsValid()) {
          continue;
        }
        const float t = (wall.GetPoint() - palm).Magnitude();
        if (t < bestT) {
          bestT = t;
          bestPoint = wall.GetPoint();
          best = nullptr;
          bestEnemy = nullptr;
          scenery = true;
        }
      }
    }
    bool clamped = false;
    const char* what = "";
    const float holdHeight = (bestPoint.GetZ() - player.GetTranslation().GetZ()) / upm;
    if (bestT <= range && tune.shield && tune.shieldBubble && onGround && bestEnemy == nullptr &&
        holdHeight <= tune.shieldFloorHeight) {
      mPortShieldUp = true;
      mPortShieldKeepCharge = x32c_chargePhase != kCP_NotCharging && (x2ec_lastFireButtonStates & 0x1) != 0;
      mPortClimbSqueezeUsed = true;
      const CVector3f feet = player.GetTranslation();
      sPortShield.bubbleAt = CVector3f(palm.GetX() - feet.GetX(), palm.GetY() - feet.GetY(), 0.f);
      sPortShield.bubbleAtSet = true;
      PortLog::Write("[vr] shield: bubble raised by a grab on the floor (%s %.2f m above her feet, beam %.2f m), its "
                     "middle under the hand, %.2f m from her feet%s\n",
                     best != nullptr ? "a platform" : "scenery", holdHeight, bestT / upm,
                     CVector3f(palm.GetX() - feet.GetX(), palm.GetY() - feet.GetY(), 0.f).Magnitude() / upm,
                     mPortShieldKeepCharge ? ", the held charge kept" : "");
    } else if (bestT <= range) {
      if (bestEnemy != nullptr && bestSize < tune.climbSmallSize && bestEnemy->GetUniqueId() != mgr.GetBossId()) {
        mPortClimbMode = 2;
        mPortClimbActor = bestEnemy->GetUniqueId();
        mPortClimbHold = bestEnemy->GetTranslation() - palm;
        clamped = true;
        what = "a small enemy (dragging)";
      } else if (best != nullptr) {
        mPortClimbMode = 1;
        mPortClimbActor = best->GetUniqueId();
        mPortClimbAnchor = best->GetTransform().GetInverse() * bestPoint;
        clamped = true;
        what = bestEnemy != nullptr ? "an enemy (hanging on it)" : "a platform (hanging on it)";
      } else if (scenery) {
        mPortClimbMode = 1;
        mPortClimbActor = kInvalidUniqueId;
        mPortClimbAnchor = bestPoint;
        clamped = true;
        what = "scenery";
      }
    }
    if (clamped) {
      mPortClimbBeam = bestPoint - palm;
      mPortClimbSqueezeUsed = true;
      mPortClimbStartZ = player.GetTranslation().GetZ();
      mPortClimbVel = CVector3f::Zero();
      mPortClimbPrevPalm = palm;
      mPortClimbTime = 0.f;
      if (tune.climbBurstGrab) {
        PortVrClimbBurst(mgr, bestPoint, tune.climbBurstSize);
      }
      if (tune.climbRumble > 0.f) {
        mgr.GetRumbleManager()->PortRumble(mgr, kRFX_PlayerBump, tune.climbRumble, kRP_Two,
                                           CRumbleManager::kPRS_GrappleArm);
      }
      const CActor* holdActor = TCastToConstPtr< CActor >(mgr.GetObjectById(mPortClimbActor));
      const bool givesJump = mPortClimbMode == 1 && !onGround &&
                             mgr.GetPlayerState()->GetItemAmount(CPlayerState::kIT_SpaceJumpBoots) != 0;
      PortLog::Write("[vr] climb: clamped on %s %s \"%s\" (size %.1f), beam %.2f m, %s%s\n", what,
                     holdActor != nullptr ? typeid(*holdActor).name() : "-",
                     holdActor != nullptr ? holdActor->GetDebugName().c_str() : "", bestSize, bestT / upm,
                     onGround ? "from the ground" : "in the air", givesJump ? ", double jump given back" : "");
    }
  }

  if (mPortClimbMode == 0) {
    mPortClimbPrevPalm = palm;
    return;
  }
  if (sPortWallKickAir && sPortWallKickBurn <= 0.f) {
    sPortWallKickAir = false;
    PortLog::Write("[vr] wall kick: flight over, she grabbed again\n");
  }
  mPortClimbTime += dt;
  const float smooth = dt / 0.08f < 1.f ? dt / 0.08f : 1.f;
  if (mPortClimbMode == 1) {
    CVector3f anchor = mPortClimbAnchor;
    if (mPortClimbActor != kInvalidUniqueId) {
      const CActor* actor = TCastToConstPtr< CActor >(mgr.GetObjectById(mPortClimbActor));
      const CPatterned* enemy = TCastToConstPtr< CPatterned >(mgr.GetObjectById(mPortClimbActor));
      if (actor == nullptr || (enemy != nullptr && !enemy->IsAlive())) {
        PortVrClimbRelease(mgr, "its hold is gone", false);
        mPortClimbPrevPalm = palm;
        return;
      }
      anchor = actor->GetTransform() * mPortClimbAnchor;
      if (enemy != nullptr) {
        PortHoldEnemy(mgr, mPortClimbActor, tune.hangFreeze, "hung on", 0.f);
      }
    }
    if (tune.climbBeam) {
      x740_grappleArm->PortLassoBeam(mgr, true, palm, anchor, 1.f, true, dt);
      mPortClimbBeamOn = true;
    }
    const CVector3f gap = (anchor - mPortClimbBeam) - palm;
    if (gap.Magnitude() > 1.5f * upm) {
      PortVrClimbRelease(mgr, "pulled off its hold", false);
      mPortClimbPrevPalm = palm;
      return;
    }
    const CVector3f pending = mPortClimbTime > dt ? sPortClimbVelocity : CVector3f::Zero();
    CVector3f v = gap * (1.f / dt) - pending;
    const float speed = v.Magnitude();
    if (speed > tune.climbMaxSpeed) {
      v = v * (tune.climbMaxSpeed / speed);
    }
    sPortClimbVelocity = v;
    sPortClimbHanging = true;
    mPortClimbVel = mPortClimbVel + (v - mPortClimbVel) * smooth;
    CVector3f flingNow = mPortClimbVel * tune.climbFling;
    if (flingNow.Magnitude() > tune.climbFlingMax && flingNow.CanBeNormalized()) {
      flingNow = flingNow.AsNormalized() * tune.climbFlingMax;
    }
    sPortClimbFlingNow = flingNow;
  } else {
    CPatterned* enemy = TCastToPtr< CPatterned >(mgr.ObjectById(mPortClimbActor));
    if (enemy == nullptr || !enemy->IsAlive()) {
      PortVrClimbRelease(mgr, "it is gone", false);
      mPortClimbPrevPalm = palm;
      return;
    }
    const CVector3f palmVel = (palm - mPortClimbPrevPalm) * (1.f / dt);
    mPortClimbVel = mPortClimbVel + (palmVel - mPortClimbVel) * smooth;
    enemy->SetTranslation(palm + mPortClimbHold);
    enemy->SetVelocityWR(CVector3f::Zero());
    enemy->SetLastNonCollidingState(enemy->GetMotionState());
    PortHoldEnemy(mgr, mPortClimbActor, tune.grabFreeze, "in the hand", 0.f);
    if (tune.climbBeam) {
      x740_grappleArm->PortLassoBeam(mgr, true, palm, enemy->GetAimPosition(mgr, 0.f), 1.f, true, dt);
      mPortClimbBeamOn = true;
    }
  }
  mPortClimbPrevPalm = palm;
}

void CPlayerGun::PortVrUpdateThrown(CStateManager& mgr, float dt) {
  if (mPortClimbThrown == kInvalidUniqueId || dt <= 0.f) {
    return;
  }
  const PortVrHandTune& tune = sPortVrHandTune;
  CPlayer& player = *mgr.Player();
  CPatterned* enemy = TCastToPtr< CPatterned >(mgr.ObjectById(mPortClimbThrown));
  if (enemy == nullptr || !enemy->IsAlive()) {
    if (enemy != nullptr) {
      PortFlingRagDoll(mgr, *enemy, &mPortClimbThrowVel, "while thrown");
    }
    PortLog::Write("[vr] climb: thrown enemy %s after %.2f s in flight\n", enemy == nullptr ? "is gone" : "died",
                   mPortClimbThrowTime);
    mPortClimbThrown = kInvalidUniqueId;
    return;
  }
  mPortClimbThrowTime += dt;
  PortHoldEnemy(mgr, mPortClimbThrown, tune.flingFreeze, "thrown", tune.flingSpin);
  const float g = -player.GetGravity() > 0.f ? -player.GetGravity() : 0.f;
  mPortClimbThrowVel = mPortClimbThrowVel - CVector3f(0.f, 0.f, g * dt);
  const CVector3f step = mPortClimbThrowVel * dt;
  const float length = step.Magnitude();
  const rstl::optional_object< CAABox > ownBox = enemy->GetTouchBounds();
  const CVector3f from = ownBox ? (ownBox->GetMinPoint() + ownBox->GetMaxPoint()) * 0.5f
                                : enemy->GetTranslation() + CVector3f(0.f, 0.f, 0.5f);
  bool hit = false;
  CVector3f where = from + step;
  TUniqueId struck = kInvalidUniqueId;
  if (length > 1.e-4f) {
    const CRayCastResult wall =
        mgr.RayStaticIntersection(from, step * (1.f / length), length + 0.5f, kPortLassoWallFilter);
    if (wall.IsValid()) {
      hit = true;
      where = wall.GetPoint();
    }
  }
  if (!hit) {
    const CCollidableSphere ball(CSphere(CVector3f::Zero(), 0.3f), CMaterialList(kMT_Solid));
    if (CGameCollision::DetectStaticCollisionBoolean(mgr, ball, CTransform4f::Translate(from + step),
                                                     kPortLassoWallFilter)) {
      hit = true;
      where = from + step;
    }
  }
  if (!hit) {
    TEntityList nearList;
    const CVector3f ext(2.f, 2.f, 2.f);
    mgr.BuildNearList(nearList, CAABox(where - ext, where + ext), CMaterialFilter::skPassEverything, &player);
    for (TEntityList::iterator it = nearList.begin(); it != nearList.end() && !hit; ++it) {
      CPatterned* other = TCastToPtr< CPatterned >(mgr.ObjectById(*it));
      if (other == nullptr || other == enemy || !other->IsAlive()) {
        continue;
      }
      const rstl::optional_object< CAABox > bounds = other->GetTouchBounds();
      if (bounds && (PortBoxNearest(*bounds, where) - where).Magnitude() < 0.3f) {
        hit = true;
        struck = other->GetUniqueId();
      }
    }
  }
  if (hit || mPortClimbThrowTime > 3.f) {
    if (hit) {
      const TUniqueId playerId = player.GetUniqueId();
      const CMaterialFilter filter =
          CMaterialFilter::MakeIncludeExclude(CMaterialList(kMT_Solid), CMaterialList(0));
      const CVector3f dir = mPortClimbThrowVel.CanBeNormalized() ? mPortClimbThrowVel.AsNormalized()
                                                                 : CVector3f(0.f, 0.f, -1.f);
      const float speed = mPortClimbThrowVel.Magnitude();
      const rstl::string& name = enemy->GetDebugName();
      mgr.ApplyDamage(playerId, mPortClimbThrown, playerId,
                      CDamageInfo(CWeaponMode::Power(), tune.climbThrowDamage, 0.f, 0.f), filter, dir);
      const CVector3f bounce = mPortClimbThrowVel * 0.3f;
      PortFlingRagDoll(mgr, *enemy, &bounce, "thrown into something");
      if (struck != kInvalidUniqueId) {
        mgr.ApplyDamage(playerId, struck, playerId,
                        CDamageInfo(CWeaponMode::Power(), tune.climbThrowDamage, 0.f, tune.punchPush), filter, dir);
      }
      if (tune.climbBurstThrow) {
        PortVrClimbBurst(mgr, where, tune.climbBurstSize);
      }
      mgr.GetRumbleManager()->PortRumble(mgr, ERumbleFxId(9), 0.5f, kRP_One, CRumbleManager::kPRS_GrappleArm);
      PortLog::Write("[vr] climb: thrown \"%s\" hit %s at %.1f units a second after %.2f s (%.0f damage)\n",
                     name.c_str(), struck != kInvalidUniqueId ? "an enemy" : "scenery", speed, mPortClimbThrowTime,
                     tune.climbThrowDamage);
    } else {
      PortLog::Write("[vr] climb: thrown enemy flew 3 s without hitting anything, now at (%.1f, %.1f, %.1f)\n",
                     from.GetX(), from.GetY(), from.GetZ());
    }
    PortReleaseEnemy(mgr, mPortClimbThrown, hit ? "it hit something" : "3 s in the air");
    if (hit) {
      PortHoldAfterFlight(mgr, mPortClimbThrown, "thrown into something");
    }
    mPortClimbThrown = kInvalidUniqueId;
    return;
  }
  enemy->SetTranslation(enemy->GetTranslation() + step);
  enemy->SetVelocityWR(CVector3f::Zero());
  enemy->SetLastNonCollidingState(enemy->GetMotionState());
}

static float sLetGoFor = 0.f;

void CPlayerGun::PortVrUpdateShieldPose(CStateManager& mgr, float dt) {
  const PortVrHandTune& tune = sPortVrHandTune;
  CPlayer& player = *mgr.Player();
  const bool held = PortVr::VrGrabHeld();
  const bool pressed = held && !mPortShieldGrabWas;
  mPortShieldGrabWas = held;
  sLetGoFor = held ? 0.f : sLetGoFor + dt;
  const bool letGo = sLetGoFor >= 0.15f;
  const bool able = tune.shield && (tune.shieldPose || tune.shieldBubble) && PortVr::VrCannonTracked() &&
                    mPortVrFloatWanted &&
                    !mPortVrGrab && player.GetMorphballTransitionState() == CPlayer::kMS_Unmorphed &&
                    mgr.GetCameraManager()->IsInFPCamera() && !x740_grappleArm->IsGrappling();
  if (mPortShieldUp && (letGo || !able)) {
    mPortShieldUp = false;
    mPortShieldKeepCharge = false;
    PortLog::Write("[vr] shield: lowered (%s)\n",
                   letGo                                    ? "grab let go"
                   : mPortVrGrab                            ? "the hand took the cannon"
                   : !mPortVrFloatWanted                    ? "no floating hand"
                   : !PortVr::VrCannonTracked()             ? "the cannon is not tracked"
                   : x740_grappleArm->IsGrappling()         ? "grappling"
                   : player.GetMorphballTransitionState() != CPlayer::kMS_Unmorphed ? "morphing"
                                                            : "not first person");
  }
  if (!mPortShieldUp && pressed && able && !tune.shieldBubble && mPortClimbMode == 0 && !mPortVrNearCannon) {
    const CTransform4f camXf = mgr.GetCameraManager()->GetCurrentCameraTransform(mgr);
    CTransform4f grip = CTransform4f::Identity();
    bool gripTrigger = false;
    float gripUpm = 0.f;
    if (PortVr::VrOffHandGrip(player, camXf, grip, gripTrigger, gripUpm, nullptr) && gripUpm > 0.f) {
      const bool offIsRight = !PortVr::GetVrSettings().use_right_hand;
      const CVector3f normal = grip.GetRight() * (offIsRight ? -1.f : 1.f);
      const CVector3f palm = grip.GetTranslation();
      const float upm = gripUpm;
      CVector3f eye = camXf.GetTranslation();
      CVector3f headDirection;
      PortVr::VrHeadGaze(camXf, eye, headDirection);
      const CVector3f chest = eye - CVector3f(0.f, 0.f, tune.shieldChestDrop * upm);
      const CVector3f toChest = chest - palm;
      const float distance = toChest.Magnitude() / upm;
      CVector3f bodyFwd(headDirection.GetX(), headDirection.GetY(), 0.f);
      bodyFwd = bodyFwd.CanBeNormalized() ? bodyFwd.AsNormalized() : CVector3f(0.f, 1.f, 0.f);
      const CVector3f toward = distance > 0.12f && toChest.CanBeNormalized() ? toChest.AsNormalized() : bodyFwd * -1.f;
      const CVector3f bodyRight(bodyFwd.GetY(), -bodyFwd.GetX(), 0.f);
      const CVector3f inward = offIsRight ? bodyRight * -1.f : bodyRight;
      const float towardChest = normal.CanBeNormalized() ? CVector3f::Dot(normal.AsNormalized(), toward) : -1.f;
      const float towardInside = normal.CanBeNormalized() ? CVector3f::Dot(normal.AsNormalized(), inward) : -1.f;
      const float facing = towardChest > towardInside ? towardChest : towardInside;
      const float degrees = std::acos(CMath::Clamp(-1.f, facing, 1.f)) * (180.f / 3.14159265f);
      if (distance <= tune.shieldChestRadius && degrees <= tune.shieldPalmDeg) {
        mPortShieldUp = true;
        mPortShieldKeepCharge = x32c_chargePhase != kCP_NotCharging && (x2ec_lastFireButtonStates & 0x1) != 0;
        PortLog::Write("[vr] shield: raised by pose (hand %.2f m from the chest, palm %.0f deg off it)%s\n", distance,
                       degrees, mPortShieldKeepCharge ? ", the held charge kept" : "");
      } else {
        static int sNoPose = 0;
        if (sNoPose < 30) {
          ++sNoPose;
          CVector3f fwd(headDirection.GetX(), headDirection.GetY(), 0.f);
          fwd = fwd.CanBeNormalized() ? fwd.AsNormalized() : CVector3f(0.f, 1.f, 0.f);
          const CVector3f side(fwd.GetY(), -fwd.GetX(), 0.f);
          const CVector3f rel = (palm - eye) * (1.f / upm);
          const CVector3f n = normal.CanBeNormalized() ? normal.AsNormalized() : normal;
          PortLog::Write("[vr] shield: no pose (hand %.2f m from the chest, palm %.0f deg off it; needs %.2f m, %.0f deg); "
                         "hand from the eyes (%.2f right, %.2f fwd, %.2f up) m, palm faces (%.2f, %.2f, %.2f)\n",
                         distance, degrees, tune.shieldChestRadius, tune.shieldPalmDeg, CVector3f::Dot(rel, side),
                         CVector3f::Dot(rel, fwd), rel.GetZ(), CVector3f::Dot(n, side), CVector3f::Dot(n, fwd), n.GetZ());
        }
      }
    }
  }
  PortVr::VrSetMoveSpeedScale(mPortShieldUp ? tune.shieldSpeed : 1.f);
}

bool CPlayerGun::PortVrBodyCannonElbow(const CStateManager& mgr, bool gunView, CTransform4f& cannon,
                                       CVector3f& elbow) const {
  if (!sPortVrHandTune.vrikCannon || !PortThirdPersonBody::VrBodyShown() || x72c_currentBeam == nullptr) {
    return false;
  }
  PortDreadSamus::CannonFit fit;
  if (!PortDreadSamus::FirstPersonCannonFit(NWeaponTypes::get_current_suit(mgr), fit)) {
    return false;
  }
  const CVector3f pos = mgr.GetCameraManager()->GetGlobalCameraTranslation(mgr);
  CTransform4f modelWorldXf = PortVr::VrWeaponModelTransform(
      CTransform4f::Translate(pos + PortVr::VrCannonModelOffsetWorld()) * GetGunMotionTransform());
  if (x32c_chargePhase != kCP_NotCharging && !IsWeaponStateSet(0x10)) {
    modelWorldXf.AddTranslation(CVector3f(x34c_shakeX, 0.f, x350_shakeZ));
  }
  if (!x72c_currentBeam->PortDreadCannonFrame(modelWorldXf, cannon)) {
    return false;
  }
  if (!gunView && !PortFreeCam::Active()) {
    const CTransform4f worldView = CGraphics::GetViewMatrix();
    cannon = worldView * PortGunView(mgr, worldView).GetQuickInverse() * cannon;
  }
  float bind[3] = {fit.elbow[0], fit.elbow[1], fit.elbow[2]};
  PortThirdPersonBody::VrBodyElbowBind(bind);
  float local[3];
  PortDreadSamus::CannonFitLocal(fit, bind, local);
  elbow = cannon * CVector3f(local[0], local[1], local[2]);
  return true;
}

struct PortCannonFxAtlas {
  bool tried = false;
  bool ok = false;
  std::vector< uint8_t > data;
  GXTexObj tex;
};
static PortCannonFxAtlas sPortCannonFxAtlas[4];
static bool PortCannonFxAtlasReady(int i) {
  if (i < 0 || i > 3) {
    return false;
  }
  PortCannonFxAtlas& a = sPortCannonFxAtlas[i];
  if (a.tried) {
    return a.ok;
  }
  a.tried = true;
  static const char* const kNames[4] = {"shared", "power", "wave", "plasma"};
  const char* base = SDL_GetBasePath();
  const std::string path = std::string(base != nullptr ? base : "") + "cannon_fx/" + kNames[i] + ".png";
  SDL_Surface* loaded = SDL_LoadPNG(path.c_str());
  if (loaded == nullptr) {
    PortLog::Write("[vr] cannon fx: %s not loaded (%s); soft dots instead\n", path.c_str(), SDL_GetError());
    return false;
  }
  SDL_Surface* rgba = SDL_ConvertSurface(loaded, SDL_PIXELFORMAT_RGBA32);
  SDL_DestroySurface(loaded);
  if (rgba == nullptr) {
    PortLog::Write("[vr] cannon fx: %s: no RGBA conversion (%s)\n", path.c_str(), SDL_GetError());
    return false;
  }
  const int w = rgba->w, h = rgba->h;
  if (w != h || w < 8 || (w & (w - 1)) != 0 || w > 4096) {
    PortLog::Write("[vr] cannon fx: %s is %dx%d, not a square power of two\n", path.c_str(), w, h);
    SDL_DestroySurface(rgba);
    return false;
  }
  int levels = 1;
  for (int f = w / 8; f > 1; f >>= 1) {
    ++levels;
  }
  size_t total = 0;
  for (int l = 0, d = w; l < levels; ++l, d >>= 1) {
    total += size_t(d) * size_t(d) * 4;
  }
  a.data.resize(total);
  for (int y = 0; y < h; ++y) {
    std::memcpy(a.data.data() + size_t(y) * w * 4, static_cast< const uint8_t* >(rgba->pixels) + size_t(y) * rgba->pitch,
                size_t(w) * 4);
  }
  SDL_DestroySurface(rgba);
  size_t from = 0;
  size_t to = size_t(w) * w * 4;
  for (int l = 1, d = w / 2; l < levels; ++l, d >>= 1) {
    const int src = d * 2;
    for (int y = 0; y < d; ++y) {
      for (int x = 0; x < d; ++x) {
        for (int c = 0; c < 4; ++c) {
          const uint8_t* q = a.data.data() + from;
          const int sum = q[((2 * y) * src + 2 * x) * 4 + c] + q[((2 * y) * src + 2 * x + 1) * 4 + c] +
                          q[((2 * y + 1) * src + 2 * x) * 4 + c] + q[((2 * y + 1) * src + 2 * x + 1) * 4 + c];
          a.data[to + (size_t(y) * d + x) * 4 + c] = uint8_t((sum + 2) / 4);
        }
      }
    }
    from = to;
    to += size_t(d) * d * 4;
  }
  GXInitTexObj(&a.tex, a.data.data(), u16(w), u16(h), static_cast< GXTexFmt >(GX_TF_RGBA8_PC), GX_CLAMP, GX_CLAMP,
               levels > 1 ? GX_TRUE : GX_FALSE);
  GXInitTexObjLOD(&a.tex, levels > 1 ? GX_LIN_MIP_LIN : GX_LINEAR, GX_LINEAR, 0.f, float(levels - 1), 0.f, GX_FALSE,
                  GX_FALSE, GX_ANISO_1);
  a.ok = true;
  PortLog::Write("[vr] cannon fx: %s %dx%d, %d mip levels\n", path.c_str(), w, h, levels);
  return true;
}

static void PortVrPreloadFx() {
  const PortVrHandTune& tune = sPortVrHandTune;
  if (tune.vrik && tune.vrikCannon && tune.vrikCannonFx && PortDreadSamus::FirstPersonCannonShown() &&
      (tune.vrikFake || PortVr::VrImmersive())) {
    for (int i = 0; i < 4; ++i) {
      PortCannonFxAtlasReady(i);
    }
  }
  PortVrLaser::Preload();
}

void CPlayerGun::PortDrawCannonFx(const CStateManager& mgr, bool placed, const CTransform4f& cannon) const {
  if (!sPortVrHandTune.vrikCannonFx) {
    return;
  }
  PortDreadSamus::CannonFit fit;
  if (!placed ||
      !PortDreadSamus::FirstPersonCannonFit(NWeaponTypes::get_current_suit(mgr), fit)) {
    return;
  }
  SamusCannonFx::State st = sPortCannonFx;
  st.t = PortCannonFxNow();
  st.chargedT = sPortCannonFxChargedAt >= 0.0 ? st.t - sPortCannonFxChargedAt : -1.0;
  const double ts = st.t - st.swapT;
  const bool swapping = ts >= 0.0 && ts < SamusCannonFx::kSwapTime + 0.10;
  static std::vector< SamusCannonFx::Emitter > sEmitters;
  static std::vector< SamusCannonFx::Particle > sAll;
  SamusCannonFx::Particles(st, sEmitters, sAll);
  const std::vector< SamusCannonFx::Particle >& all = sAll;
  const int ice = SamusCannonFx::kIce;
  const bool missileMode = PortCannonAnim::HideTipFx();
  const bool summon = swapping && st.swapFrom == st.swapTo;
  static std::vector< const SamusCannonFx::Particle* > groups[5];
  for (std::vector< const SamusCannonFx::Particle* >& group : groups) {
    group.clear();
  }
  for (const SamusCannonFx::Particle& p : all) {
    const int id = p.emitter;
    const bool idleNow = id >= 100 && id < 110, idleNew = id >= 110 && id < 120;
    if ((missileMode && id >= 100 && id < 300) || (summon && idleNow)) {
      continue;
    }
    if ((idleNow && (swapping ? st.swapFrom : st.beam) == ice) || (idleNew && st.swapTo == ice) ||
        (id >= 200 && id < 300 && st.beam == ice) || (id >= 400 && id < 500 && st.beam == ice)) {
      continue;
    }
    groups[PortCannonFxAtlasReady(p.atlas) ? p.atlas : 4].push_back(&p);
  }
  const CVector3f ax = cannon.Rotate(CVector3f(fit.scale, 0.f, 0.f));
  const CVector3f ay = cannon.Rotate(CVector3f(0.f, fit.scale, 0.f));
  const CVector3f az = cannon.Rotate(CVector3f(0.f, 0.f, fit.scale));
  const CVector3f tip = cannon.GetTranslation() + ax * sPortVrHandTune.vrikFxX + ay * sPortVrHandTune.vrikFxY +
                        az * sPortVrHandTune.vrikFxZ;
  const float unit = ax.Magnitude();
  const CTransform4f view = CGraphics::GetViewMatrix();
  const CVector3f camRight = view.GetColumn(kDX).AsNormalized();
  const CVector3f camUp = view.GetColumn(kDZ).AsNormalized();
  const CVector3f camFwd = view.GetColumn(kDY).AsNormalized();
  const auto channel = [](float v) { return uint(std::clamp(v, 0.f, 1.f) * 255.f + 0.5f); };
  const auto colour = [&](const SamusCannonFx::Particle& p) {
    const float a = p.rgba[3];
    return (channel(p.rgba[0] * a) << 24) | (channel(p.rgba[1] * a) << 16) | (channel(p.rgba[2] * a) << 8) |
           channel(a);
  };
  struct Placed {
    CVector3f centre, u, v;
    float halfU, halfV;
  };
  const float fxScale = std::clamp(sPortVrHandTune.vrikFxScale, 0.1f, 5.f);
  const auto place = [&](const SamusCannonFx::Particle& p) {
    Placed out;
    const float spread = p.emitter >= 300 && p.emitter < 400 ? 1.f : fxScale;
    out.centre = tip + (ax * p.pos[0] + ay * p.pos[1] + az * p.pos[2]) * spread;
    const CVector3f streak = (ax * p.streak[0] + ay * p.streak[1] + az * p.streak[2]) * spread;
    const float size = p.size * unit * fxScale;
    out.halfU = out.halfV = 0.5f * size;
    const CVector3f along = streak - camFwd * CVector3f::Dot(streak, camFwd);
    const float streakLen = streak.Magnitude();
    if (p.orient != 0 && streakLen > 1.e-4f * unit && along.CanBeNormalized()) {
      const CVector3f dir = along.AsNormalized();
      const CVector3f side = CVector3f::Cross(camFwd, dir).AsNormalized();
      if (p.orient == 1) {
        out.u = dir;
        out.v = side;
        out.halfU = 0.5f * (streakLen + size);
        out.centre = out.centre - streak * 0.5f;
      } else {
        out.v = dir;
        out.u = CVector3f::Cross(dir, camFwd).AsNormalized();
      }
      return out;
    }
    const float c = std::cos(p.angle), sn = std::sin(p.angle);
    out.u = camRight * c + camUp * sn;
    out.v = camUp * c - camRight * sn;
    return out;
  };

  CGX::SetNumChans(1);
  CGX::SetNumTevStages(1);
  CGX::SetNumIndStages(0);
  CGX::SetChanCtrl(CGX::Channel0, false, GX_SRC_VTX, GX_SRC_VTX, GX_LIGHT_NULL, GX_DF_NONE, GX_AF_NONE);
  CGX::SetAlphaCompare(GX_ALWAYS, 0, GX_AOP_OR, GX_ALWAYS, 0);
  CGX::SetBlendMode(GX_BM_BLEND, GX_BL_ONE, GX_BL_ONE, GX_LO_CLEAR);
  CGX::SetZMode(true, GX_LEQUAL, false);
  const ERglCullMode cullBefore = CGraphics::GetCullMode();
  CGraphics::SetCullMode(kCM_None);
  CGraphics::SetModelMatrix(CTransform4f::Identity());
  const float depthNear = CGraphics::GetDepthNear(), depthFar = CGraphics::GetDepthFar();
  CGraphics::SetDepthRange(kDepthWorld, kDepthFar);

  static const GXVtxDescList kSpriteVtx[] = {
      {GX_VA_POS, GX_DIRECT},
      {GX_VA_CLR0, GX_DIRECT},
      {GX_VA_TEX0, GX_DIRECT},
      {GX_VA_NULL, GX_NONE},
  };
  for (int g = 0; g < 4; ++g) {
    const std::vector< const SamusCannonFx::Particle* >& ps = groups[g];
    if (ps.empty() || ps.size() > 2000) {
      continue;
    }
    CGX::SetVtxDescv(kSpriteVtx);
    CGX::SetNumTexGens(1);
    CGX::SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY, GX_FALSE, GX_PTIDENTITY);
    CGX::SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
    GXSetTevSwapMode(GX_TEVSTAGE0, GX_TEV_SWAP0, GX_TEV_SWAP0);
    CGX::SetTevDirect(GX_TEVSTAGE0);
    CGraphics::SetTevOp(kTS_Stage0, CGraphics::kEnvModulate);
    CGraphics::SetTevOp(kTS_Stage1, CGraphics::kEnvPassthru);
    CTexture::InvalidateTexmap(GX_TEXMAP0);
    GXLoadTexObj(&sPortCannonFxAtlas[g].tex, GX_TEXMAP0);
    CGX::Begin(GX_TRIANGLES, GX_VTXFMT0, ushort(ps.size() * 6));
    for (const SamusCannonFx::Particle* p : ps) {
      const Placed q = place(*p);
      const uint col = colour(*p);
      const int frame = std::clamp(p->frame, 0, 63);
      const float u0 = float(frame % 8) * 0.125f, v0 = float(frame / 8) * 0.125f;
      const float cs[4] = {-1.f, 1.f, 1.f, -1.f}, ct[4] = {-1.f, -1.f, 1.f, 1.f};
      CVector3f corner[4];
      float tu[4], tv[4];
      for (int i = 0; i < 4; ++i) {
        corner[i] = q.centre + q.u * (q.halfU * cs[i]) + q.v * (q.halfV * ct[i]);
        tu[i] = u0 + 0.125f * 0.5f * (cs[i] + 1.f);
        tv[i] = v0 + 0.125f * 0.5f * (1.f - ct[i]);
      }
      static const int kTri[6] = {0, 1, 2, 0, 2, 3};
      for (int i = 0; i < 6; ++i) {
        const int c = kTri[i];
        GXPosition3f32(corner[c].GetX(), corner[c].GetY(), corner[c].GetZ());
        GXColor1u32(col);
        GXTexCoord2f32(tu[c], tv[c]);
      }
    }
    CGX::End();
  }

  const std::vector< const SamusCannonFx::Particle* >& plain = groups[4];
  if (!plain.empty() && plain.size() <= 2000) {
    static const GXVtxDescList kFanVtx[] = {
        {GX_VA_POS, GX_DIRECT},
        {GX_VA_CLR0, GX_DIRECT},
        {GX_VA_NULL, GX_NONE},
    };
    CGX::SetVtxDescv(kFanVtx);
    CGX::SetNumTexGens(0);
    CGX::SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR0A0);
    CGraphics::SetTevOp(kTS_Stage0, CGraphics::kEnvPassthru);
    CGraphics::SetTevOp(kTS_Stage1, CGraphics::kEnvPassthru);
    constexpr int kRim = 6;
    CGX::Begin(GX_TRIANGLES, GX_VTXFMT0, ushort(plain.size() * kRim * 3));
    for (const SamusCannonFx::Particle* p : plain) {
      const Placed q = place(*p);
      const uint inner = colour(*p);
      for (int i = 0; i < kRim; ++i) {
        const float a0 = 2.f * M_PIF * float(i) / float(kRim), a1 = 2.f * M_PIF * float(i + 1) / float(kRim);
        const CVector3f e0 = q.centre + q.u * (q.halfU * std::cos(a0)) + q.v * (q.halfV * std::sin(a0));
        const CVector3f e1 = q.centre + q.u * (q.halfU * std::cos(a1)) + q.v * (q.halfV * std::sin(a1));
        GXPosition3f32(q.centre.GetX(), q.centre.GetY(), q.centre.GetZ());
        GXColor1u32(inner);
        GXPosition3f32(e0.GetX(), e0.GetY(), e0.GetZ());
        GXColor1u32(0u);
        GXPosition3f32(e1.GetX(), e1.GetY(), e1.GetZ());
        GXColor1u32(0u);
      }
    }
    CGX::End();
  }
  if (sPortVrHandTune.vrikFxMarker) {
    static const GXVtxDescList kLineVtx[] = {
        {GX_VA_POS, GX_DIRECT},
        {GX_VA_CLR0, GX_DIRECT},
        {GX_VA_NULL, GX_NONE},
    };
    CGX::SetVtxDescv(kLineVtx);
    CGX::SetNumTexGens(0);
    CGX::SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR0A0);
    CGraphics::SetTevOp(kTS_Stage0, CGraphics::kEnvPassthru);
    CGX::SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR);
    CGX::SetZMode(false, GX_ALWAYS, false);
    const uint green = 0x20FF40FFu;
    constexpr int kSegs = 24;
    const float r = 0.0326f, w = 0.003f;
    CGX::Begin(GX_TRIANGLESTRIP, GX_VTXFMT0, (kSegs + 1) * 2);
    for (int i = 0; i <= kSegs; ++i) {
      const float a = 2.f * M_PIF * float(i % kSegs) / float(kSegs);
      const CVector3f in = tip + ax * ((r - w) * std::cos(a)) + az * ((r - w) * std::sin(a));
      const CVector3f out = tip + ax * ((r + w) * std::cos(a)) + az * ((r + w) * std::sin(a));
      GXPosition3f32(in.GetX(), in.GetY(), in.GetZ());
      GXColor1u32(green);
      GXPosition3f32(out.GetX(), out.GetY(), out.GetZ());
      GXColor1u32(green);
    }
    CGX::End();
    const float d = 0.004f;
    CGX::Begin(GX_TRIANGLES, GX_VTXFMT0, 6);
    const CVector3f c0 = tip - camRight * (d * unit) - camUp * (d * unit), c1 = tip + camRight * (d * unit) - camUp * (d * unit);
    const CVector3f c2 = tip + camRight * (d * unit) + camUp * (d * unit), c3 = tip - camRight * (d * unit) + camUp * (d * unit);
    const CVector3f quad[6] = {c0, c1, c2, c0, c2, c3};
    for (const CVector3f& q : quad) {
      GXPosition3f32(q.GetX(), q.GetY(), q.GetZ());
      GXColor1u32(green);
    }
    CGX::End();
  }
  CGraphics::SetDepthRange(depthNear, depthFar);
  CGraphics::SetCullMode(cullBefore);
}

static float PortVrClearDistance(const CStateManager& mgr, const CVector3f& eye, const CVector3f& point, float radius) {
  const CVector3f d = point - eye;
  const float length = d.Magnitude();
  if (length < 1.e-3f) {
    return length;
  }
  const CVector3f dir = d * (1.f / length);
  static const CMaterialFilter filter = CMaterialFilter::MakeIncludeExclude(
      CMaterialList(kMT_Solid), CMaterialList(kMT_Player, kMT_ProjectilePassthrough));
  TEntityList nearList;
  mgr.BuildNearList(nearList, eye, dir, length + radius, filter, mgr.GetPlayer());
  TUniqueId hitId = kInvalidUniqueId;
  const CRayCastResult hit = mgr.RayWorldIntersection(hitId, eye, dir, length + radius, filter, nearList);
  if (!hit.IsValid()) {
    return length;
  }
  return std::max(0.f, CVector3f::Dot(hit.GetPoint() - eye, dir) - radius);
}

static CVector3f PortVrCollisionPush(const CStateManager& mgr, const CVector3f& eye, const CVector3f* points,
                                     const float* radii, int count) {
  CVector3f push = CVector3f::Zero();
  float most = 0.f;
  for (int i = 0; i < count; ++i) {
    const CVector3f d = points[i] - eye;
    const float length = d.Magnitude();
    if (length < 1.e-3f) {
      continue;
    }
    const float need = length - PortVrClearDistance(mgr, eye, points[i], radii[i]);
    if (need > most) {
      most = need;
      push = d * (-need / length);
    }
  }
  return push;
}

static CVector3f PortVrEasePush(const CVector3f& now, const CVector3f& want, float release, float dt) {
  if (want.Magnitude() >= now.Magnitude()) {
    return want;
  }
  const CVector3f delta = want - now;
  const float step = release * dt;
  return delta.Magnitude() <= step ? want : now + delta.AsNormalized() * step;
}

static CVector3f sPrevMuzzle = CVector3f::Zero();
static bool sPrevValid = false;
static bool sWasTouching = false;
static float sSinceBounce = 1.f;

void CPlayerGun::PortVrUpdateCollision(CStateManager& mgr, float dt) {
  const PortVrHandTune& tune = sPortVrHandTune;
  static CVector3f sPush = CVector3f::Zero();
  static CVector3f sBounce = CVector3f::Zero();
  static CVector3f sBounceVel = CVector3f::Zero();
  if (!tune.collideCannon || !PortVr::VrImmersive() || !PortVr::VrCannonTracked() ||
      mgr.GetCameraManager()->IsInCinematicCamera() ||
      mgr.GetPlayer()->GetMorphballTransitionState() != CPlayer::kMS_Unmorphed) {
    sPush = CVector3f::Zero();
    sBounce = CVector3f::Zero();
    sBounceVel = CVector3f::Zero();
    sPrevValid = false;
    sWasTouching = false;
    PortVr::VrSetCannonCollisionPush(sPush);
    return;
  }
  const float upm = mPortVrUnitsPerMeter > 0.f ? mPortVrUnitsPerMeter : 1.55f;
  const CVector3f eye = mgr.GetCameraManager()->GetCurrentCameraTransform(mgr).GetTranslation();
  const CVector3f base = mgr.GetCameraManager()->GetGlobalCameraTranslation(mgr) +
                         (PortVr::VrCannonModelOffsetWorld() - PortVr::VrCannonCollisionPush());
  const CTransform4f gun = GetGunMotionTransform();
  const CVector3f barrel = gun.GetForward().CanBeNormalized() ? gun.GetForward().AsNormalized() : CVector3f(0.f, 1.f, 0.f);
  const CVector3f muzzle = base + gun * x418_beamLocalXf.GetTranslation();
  const CVector3f points[2] = {muzzle, muzzle - barrel * (0.25f * upm)};
  const bool charged = x32c_chargePhase == kCP_FxGrown;
  float front = tune.collideCannonRadius * upm;
  if (tune.collideBall && (charged || x32c_chargePhase == kCP_FxGrowing)) {
    float grow = charged ? 1.f : x340_chargeBeamFactor;
    grow = grow < 0.f ? 0.f : grow > 1.f ? 1.f : grow;
    const float ball = tune.collideBallRadius * upm * grow;
    front = ball > front ? ball : front;
  }
  const float radii[2] = {front, tune.collideCannonRadius * 1.5f * upm};
  const float legRadii[2] = {tune.collideCannonRadius * upm, tune.collideCannonRadius * 1.5f * upm};
  const CVector3f want = PortVrCollisionPush(mgr, eye, points, radii, 2);
  CVector3f legPush = CVector3f::Zero();
  CVector3f legA[2][2], legB[2][2];
  float legR[2][2];
  if (tune.collideCannonLegs && PortThirdPersonBody::VrBodyLegCapsules(legA, legB, legR)) {
    for (int pass = 0; pass < 2; ++pass) {
      for (int i = 0; i < 2; ++i) {
        const CVector3f p = points[i] + want + legPush;
        for (int f = 0; f < 2; ++f) {
          for (int s = 0; s < 2; ++s) {
            const CVector3f ab = legB[f][s] - legA[f][s];
            const float len2 = ab.MagSquared();
            float t = len2 > 1e-10f ? CVector3f::Dot(p - legA[f][s], ab) / len2 : 0.f;
            t = t < 0.f ? 0.f : (t > 1.f ? 1.f : t);
            const CVector3f d = p - (legA[f][s] + ab * t);
            const float dist = d.Magnitude();
            const float need = legRadii[i] + legR[f][s];
            if (dist < need) {
              legPush = legPush + (dist > 1e-5f ? d * (1.f / dist) : barrel * -1.f) * (need - dist);
            }
          }
        }
      }
    }
    static bool sWasOnLegs = false;
    static int sLegLogs = 0;
    const bool onLegs = legPush.MagSquared() > 1e-8f;
    if (onLegs && !sWasOnLegs && sLegLogs < 30) {
      ++sLegLogs;
      PortLog::Write("[vr] collide: the cannon stopped by her legs (%.1f cm)\n", legPush.Magnitude() / upm * 100.f);
    }
    sWasOnLegs = onLegs;
  }
  sPush = PortVrEasePush(sPush, want + legPush, tune.collideRelease * upm, dt);
  const bool touching = want.MagSquared() > 1e-8f;
  if (dt > 0.f) {
    sSinceBounce += dt;
    if (charged && touching && !sWasTouching && sPrevValid && sSinceBounce >= 0.15f && tune.collideBounce > 0.f) {
      const CVector3f n = want.AsNormalized();
      const float in = -CVector3f::Dot(muzzle - sPrevMuzzle, n) / dt;
      if (in > tune.collideBounceMin * upm) {
        float out = in * tune.collideBounce;
        const float cap = tune.collideBounceMax * upm;
        out = out > cap ? cap : out;
        sBounceVel = n * out;
        sSinceBounce = 0.f;
        if (tune.collideBounceRumble > 0.f) {
          const float hard = cap > 0.f ? out / cap : 1.f;
          mgr.GetRumbleManager()->PortRumble(mgr, kRFX_PlayerBump, tune.collideBounceRumble * (0.4f + 0.6f * hard),
                                             kRP_Two, CRumbleManager::kPRS_ArmCannon);
        }
        PortLog::Write("[vr] ball bounce: in at %.2f m/s, back at %.2f m/s (ball radius %.2f m)\n", in / upm,
                       out / upm, front / upm);
      }
    }
    const float w = tune.collideBounceReturn < 80.f ? tune.collideBounceReturn : 80.f;
    float left = dt;
    while (left > 0.f) {
      const float step = left > 0.01f ? 0.01f : left;
      left -= step;
      sBounceVel = sBounceVel - (sBounce * (w * w) + sBounceVel * (2.f * w)) * step;
      sBounce = sBounce + sBounceVel * step;
    }
    sPrevMuzzle = muzzle;
    sPrevValid = true;
    sWasTouching = touching;
  }
  PortVr::VrSetCannonCollisionPush(sPush + sBounce);
}

CVector3f CPlayerGun::PortVrHandCollision(const CStateManager& mgr, const CVector3f& wrist, float dt) {
  const PortVrHandTune& tune = sPortVrHandTune;
  static CVector3f sPush = CVector3f::Zero();
  if (!tune.collideHand || !PortVr::VrImmersive()) {
    sPush = CVector3f::Zero();
    return wrist;
  }
  if (mPortClimbMode != 0) {
    sPush = CVector3f::Zero();
    return wrist;
  }
  if (mPortVrGrab) {
    sPush = CVector3f::Zero();
    return wrist + PortVr::VrCannonCollisionPush();
  }
  const float upm = mPortVrUnitsPerMeter > 0.f ? mPortVrUnitsPerMeter : 1.55f;
  const CVector3f eye = mgr.GetCameraManager()->GetCurrentCameraTransform(mgr).GetTranslation();
  const float radius = tune.collideHandRadius * upm;
  const CVector3f want = PortVrCollisionPush(mgr, eye, &wrist, &radius, 1);
  sPush = PortVrEasePush(sPush, want, tune.collideRelease * upm, dt);
  return wrist + sPush;
}

static bool sPortVrFakeGrab = false;
static bool PortVrFlatFakeGrab() { return sPortVrFakeGrab && !PortVr::VrImmersive(); }
static float sOffset = 0.f;
static bool sTurning = false;
static float sBodyOffset = 0.f;
static float sCannonCurl = 0.f;
static bool sLastValid = false;
static int sLastSuit = 0;

static void PortVrResetStatics() {
  sPortMetroidPhazon = false;
  sPortTapCount = 0;
  sPortTapClock = 0.f;
  sPortTapLastPress = -10.f;
  sPortTapAuto = false;
  sPortTapAutoTime = 0.f;
  sPortTapAutoShots = 0;
  sPortAxisMask = false;
  sPortAxisRawHeld = false;
  sPortAxisZone = -1;
  sPortAxisSword = false;
  sPortAxisNormal = false;
  sPortAxisSpent = 0.f;
  sPortAxisTime = 0.f;
  sPortAxisPeak = 0.f;
  sPortAxisShots = 0;
  sPortVrKickGrace = 0.f;
  sPortVrKickKeptLogged = false;
  sPortVrPhazonSuit = false;
  for (SPortMaceStrike& strike : sPortMaceStrikes) {
    strike = SPortMaceStrike();
  }
  for (SPortMaceFling& fling : sPortMaceFlings) {
    fling = SPortMaceFling();
  }
  sPortDashActive = false;
  sPortDashExit = false;
  sPortDashVelocity = CVector3f::Zero();
  sPortDashImmune = 0.f;
  sPortStompDrop = false;
  sPortStompVelocity = CVector3f::Zero();
  sPortStompStartZ = 0.f;
  sPortStompAfter = -1.f;
  sPortStompSlamAtLand = 0.f;
  sPortKickT = -1.f;
  sPortKickHit = false;
  sPortKickWasHeld = false;
  sPortKickPitch = 0.f;
  sPortStompVis = -1.f;
  sPortStompVisAir = false;
  sPortKickDashing = false;
  sPortKickDashTarget = kInvalidUniqueId;
  sPortKickDashStart = CVector3f::Zero();
  sPortKickDashTime = 0.f;
  sPortKickDashGap = 0.f;
  sPortKickDashStuck = 0;
  sPortKickDashMetres = 0.f;
  sPortKickAim = CVector3f::Zero();
  sPortKickAimSet = false;
  sPortWallKickArmed = false;
  sPortWallKickAway = CVector3f::Zero();
  sPortWallKickFrom = "";
  sPortWallKickAsk = false;
  sPortWallKickVelocity = CVector3f::Zero();
  sPortWallKickBurn = 0.f;
  sPortWallKickAge = 0.f;
  sPortWallKickFlight = 0.f;
  sPortWallKickAir = false;
  sPortSwordFlung = 0;
  for (SPortSwordPush& p : sPortSwordPushes) {
    p = SPortSwordPush();
  }
  sPortSwordPushNext = 0;
  sPortRollStart = 0.f;
  sPortRollStartSet = false;
  sPortShield = SPortShield();
  sPortClimbHanging = false;
  sPortClimbVelocity = CVector3f::Zero();
  sPortClimbFlingPending = false;
  sPortClimbFlingVelocity = CVector3f::Zero();
  sPortClimbCarry = 0.f;
  sPortClimbJumpLetGo = false;
  sPortClimbFlingNow = CVector3f::Zero();
  sPortPunch = SPortPunch();
  sPortVrFakeGrab = false;
  sLetGoFor = 0.f;
  sPrevMuzzle = CVector3f::Zero();
  sPrevValid = false;
  sWasTouching = false;
  sSinceBounce = 1.f;
  sOffset = 0.f;
  sTurning = false;
  sBodyOffset = 0.f;
  sCannonCurl = 0.f;
  sLastValid = false;
  sLastSuit = 0;
}

void CPlayerGun::PortVrUpdateBody(CStateManager& mgr, float dt) {
  PortVrUpdateCollision(mgr, dt);
  const PortVrHandTune& tune = sPortVrHandTune;
  const CPlayer& player = *mgr.GetPlayer();
  const bool immersive = PortVr::VrImmersive();
  PortThirdPersonBody::VrBodyInputs in;
  in.load = tune.vrik && (immersive || tune.vrikFake);
  const bool rightHanded = !immersive || PortVr::GetVrSettings().use_right_hand;
  static bool sLoggedLeftHanded = false;
  if (in.load && !rightHanded && !sLoggedLeftHanded) {
    sLoggedLeftHanded = true;
    PortLog::Write("[vr] body: the cannon is in the left hand; the body is right-handed only for now, not drawn\n");
  }
  in.show = in.load && rightHanded && player.GetMorphballTransitionState() == CPlayer::kMS_Unmorphed &&
            mgr.GetCameraManager()->IsInFPCamera() && !mgr.GetCameraManager()->IsInCinematicCamera() &&
            !mgr.GetCameraManager()->IsInterpolationCameraActive() &&
            player.GetCameraState() == CPlayer::kCS_FirstPerson;
  if (in.show) {
    const float upm = immersive && mPortVrUnitsPerMeter > 0.f ? mPortVrUnitsPerMeter : 1.55f;
    in.unitsPerMeter = upm * tune.vrikScale;
    const CTransform4f camXf = mgr.GetCameraManager()->GetCurrentCameraTransform(mgr);
    CVector3f eye = camXf.GetTranslation();
    CVector3f look = camXf.GetForward();
    if (immersive) {
      PortVr::VrHeadGaze(camXf, eye, look);
    } else {
      eye = eye - CVector3f(0.f, 0.f, tune.vrikFakeCrouch * upm);
    }
    CVector3f fwd = player.GetTransform().GetForward();
    fwd = CVector3f(fwd.GetX(), fwd.GetY(), 0.f);
    fwd = fwd.CanBeNormalized() ? fwd.AsNormalized() : CVector3f(0.f, 1.f, 0.f);
    static bool sKickYawHeld = false;
    if (immersive && tune.vrikFollowHead) {
      const auto wrap = [](float a) {
        while (a > 3.14159265f) a -= 2.f * 3.14159265f;
        while (a < -3.14159265f) a += 2.f * 3.14159265f;
        return a;
      };
      const CTransform4f head = PortVr::VrHeadFacingTransform(camXf);
      const CVector3f hf = head.GetForward();
      const CVector3f hu = head.GetUp();
      const float sinPitch = std::clamp(hf.GetZ(), -1.f, 1.f);
      const float cosPitch = std::sqrt(std::max(0.f, 1.f - sinPitch * sinPitch));
      const CVector3f yawDir =
          CVector3f(hf.GetX(), hf.GetY(), 0.f) * cosPitch - CVector3f(hu.GetX(), hu.GetY(), 0.f) * sinPitch;
      if (yawDir.CanBeNormalized()) {
        const float playerYaw = std::atan2(fwd.GetX(), fwd.GetY());
        const float headRel = wrap(std::atan2(yawDir.GetX(), yawDir.GetY()) - playerYaw);
        const float rel = wrap(headRel - sOffset);
        if (sPortKickT >= 0.f) {
          if (!sKickYawHeld) {
            sKickYawHeld = true;
            sOffset = headRel;
            sTurning = false;
          }
        } else {
          sKickYawHeld = false;
          const float zone = tune.vrikTurnDeadzone * (3.14159265f / 180.f);
          if (std::fabs(rel) > zone) {
            sTurning = true;
          }
          if (sTurning) {
            const float step = tune.vrikTurnSpeed * (3.14159265f / 180.f) * dt;
            sOffset = wrap(sOffset + std::clamp(rel, -step, step));
            if (std::fabs(rel) <= std::max(step, 2.f * (3.14159265f / 180.f))) {
              sTurning = false;
            }
          }
        }
        const float bodyYaw = playerYaw + sOffset;
        fwd = CVector3f(std::sin(bodyYaw), std::cos(bodyYaw), 0.f);
      }
    } else if (immersive) {
      CVector3f headFlat(look.GetX(), look.GetY(), 0.f);
      if (headFlat.CanBeNormalized()) {
        headFlat = headFlat.AsNormalized();
        const float playerYaw = std::atan2(fwd.GetX(), fwd.GetY());
        const float headYaw = std::atan2(headFlat.GetX(), headFlat.GetY());
        const auto wrap = [](float a) {
          while (a > 3.14159265f) a -= 2.f * 3.14159265f;
          while (a < -3.14159265f) a += 2.f * 3.14159265f;
          return a;
        };
        const float rel = wrap(headYaw - (playerYaw + sBodyOffset));
        const float zone = tune.vrikTurnDeadzone * (3.14159265f / 180.f);
        if (std::fabs(rel) > zone) {
          const float want = rel > 0.f ? rel - zone : rel + zone;
          const float step = tune.vrikTurnSpeed * (3.14159265f / 180.f) * dt;
          sBodyOffset = wrap(sBodyOffset + (std::fabs(want) <= step ? want : (want > 0.f ? step : -step)));
        }
        const float bodyYaw = playerYaw + sBodyOffset;
        fwd = CVector3f(std::sin(bodyYaw), std::cos(bodyYaw), 0.f);
      }
    }
    const CVector3f right(fwd.GetY(), -fwd.GetX(), 0.f);
    const CVector3f up(0.f, 0.f, 1.f);
    const auto put = [](float out[3], const CVector3f& v) {
      out[0] = v.GetX();
      out[1] = v.GetY();
      out[2] = v.GetZ();
    };
    put(in.eye, eye);
    put(in.facing, fwd);
    for (int c = 0; c < 4; ++c) {
      put(in.cam + 3 * c, camXf.GetColumn(c));
    }
    in.haveCam = true;
    in.floorZ = player.GetBoundingBox().GetMinPoint().GetZ();
    in.back = tune.vrikBack;
    in.dt = dt;
    in.onGround = player.GetPlayerMovementState() == NPlayer::kMS_OnGround;
    in.vz = player.GetVelocityWR().GetZ();
    in.stepDistance = tune.vrikStepDistance;
    in.stepTime = tune.vrikStepTime;
    in.stepLift = tune.vrikStepLift;
    in.kickT = sPortKickT;
    in.kickPitch = sPortKickPitch;
    in.stompT = sPortStompVis;
    in.kickHitAt = tune.kickHitAt;
    in.kickTime = tune.kickTime;
    in.kickReach = tune.kickReach;
    in.kickHeight = tune.kickHeight;
    if (immersive) {
      CVector3f palm, palmNormal;
      if ((mPortVrFloatWanted || mPortVrArmOnCannon) && x740_grappleArm->PortPalm(palm, palmNormal)) {
        CVector3f along = x740_grappleArm->GetTransform().GetForward();
        along = along.CanBeNormalized() ? along.AsNormalized() : fwd;
        put(in.leftWrist, palm - along * (tune.vrikWristBack * upm));
        in.haveLeftWrist = true;
      } else {
        CTransform4f grip = CTransform4f::Identity();
        bool trigger = false;
        float gripUpm = 0.f;
        if (PortVr::VrOffHandGrip(player, camXf, grip, trigger, gripUpm, nullptr)) {
          CVector3f along = grip.GetForward();
          along = along.CanBeNormalized() ? along.AsNormalized() : fwd;
          put(in.leftWrist, grip.GetTranslation() - along * (tune.vrikWristBack * upm));
          in.haveLeftWrist = true;
        }
      }
    } else {
      put(in.leftWrist,
          eye + (right * tune.vrikFakeLeftX + fwd * tune.vrikFakeLeftY + up * tune.vrikFakeLeftZ) * upm);
      in.haveLeftWrist = true;
    }
    mPortVrBodyHand = false;
    const bool handFree = tune.vrikHand;
    if (handFree) {
      static float sSqueeze = 0.f, sTrigger = 0.f, sTrigTouch = 0.f, sThumbTouch = 0.f;
      CVector3f gr, gf, gu, gp;
      bool have = false;
      float squeeze = 0.f, trigger = 0.f;
      bool trigTouch = false, thumbTouch = false;
      if (immersive) {
        CTransform4f grip = CTransform4f::Identity();
        bool gripTrigger = false;
        float gripUpm = 0.f;
        if (PortVr::VrOffHandGrip(player, camXf, grip, gripTrigger, gripUpm, nullptr) && grip.GetRight().CanBeNormalized() &&
            grip.GetForward().CanBeNormalized() && grip.GetUp().CanBeNormalized()) {
          gr = grip.GetRight().AsNormalized();
          gf = grip.GetForward().AsNormalized();
          gu = grip.GetUp().AsNormalized();
          gp = grip.GetTranslation();
          const PortVr::OpenXRInputSnapshot snap = PortVr::OpenXRGetInputSnapshot();
          const PortVr::OpenXRControllerState& c = snap.controllers[0];
          squeeze = c.squeeze_value;
          trigger = c.trigger_value;
          trigTouch = c.trigger_touch || trigger > 0.05f;
          thumbTouch = c.thumbstick_touch || c.thumbrest_touch || c.face_touch || c.primary || c.secondary;
          have = true;
        }
      } else {
        gr = right;
        gf = (up + fwd * 0.7f).AsNormalized();
        gu = CVector3f::Cross(gr, gf).AsNormalized();
        gf = CVector3f::Cross(gu, gr).AsNormalized();
        gp = eye + (right * tune.vrikFakeLeftX + fwd * tune.vrikFakeLeftY + up * tune.vrikFakeLeftZ) * upm;
        CTransform4f fakeCannon = CTransform4f::Identity();
        CVector3f fakeElbow = CVector3f::Zero();
        sPortVrFakeGrab = tune.vrikFakeGrab >= 0.f && PortVrBodyCannonElbow(mgr, false, fakeCannon, fakeElbow);
        if (sPortVrFakeGrab) {
          static bool sLoggedAxes = false;
          if (!sLoggedAxes) {
            sLoggedAxes = true;
            const auto her = [&](const CVector3f& v) {
              const CVector3f n = v.CanBeNormalized() ? v.AsNormalized() : v;
              return CVector3f(CVector3f::Dot(n, right), CVector3f::Dot(n, fwd), CVector3f::Dot(n, up));
            };
            const CVector3f ax = her(fakeCannon.Rotate(CVector3f(1.f, 0.f, 0.f)));
            const CVector3f ay = her(fakeCannon.Rotate(CVector3f(0.f, 1.f, 0.f)));
            const CVector3f az = her(fakeCannon.Rotate(CVector3f(0.f, 0.f, 1.f)));
            PortLog::Write("[vr] grab test: cannon model axes in her (right, forward, up): +X (%.2f, %.2f, %.2f), +Y "
                           "(%.2f, %.2f, %.2f), +Z (%.2f, %.2f, %.2f)\n",
                           ax.GetX(), ax.GetY(), ax.GetZ(), ay.GetX(), ay.GetY(), ay.GetZ(), az.GetX(), az.GetY(),
                           az.GetZ());
          }
          const float y = -0.56f * (1.f - std::clamp(tune.vrikFakeGrab, 0.f, 1.f));
          const CTransform4f inv = fakeCannon.GetInverse();
          CVector3f left = inv.Rotate(right * -1.f);
          left.SetY(0.f);
          left = left.CanBeNormalized() ? left.AsNormalized() : CVector3f(1.f, 0.f, 0.f);
          gp = fakeCannon * (left * 0.15f + CVector3f(0.f, y, 0.f));
          gr = fakeCannon.Rotate(left * -1.f).AsNormalized();
          gf = fakeCannon.Rotate(CVector3f(0.f, 1.f, 0.f)).AsNormalized();
          gu = CVector3f::Cross(gr, gf).AsNormalized();
        }
        squeeze = tune.vrikFakeSqueeze;
        trigger = tune.vrikFakeTrigger;
        trigTouch = tune.vrikFakeTrigTouch > 0.5f;
        thumbTouch = tune.vrikFakeThumbTouch > 0.5f;
        if (tune.vrikFakeCycle) {
          static const float kStates[4][4] = {{0.f, 0.f, 1.f, 1.f}, {1.f, 1.f, 1.f, 1.f}, {1.f, 0.f, 0.f, 1.f},
                                              {1.f, 1.f, 1.f, 0.f}};
          static const char* const kNames[4] = {"hold", "fist", "point", "thumbs up"};
          static float sCycleTime = 0.f;
          static int sCycleState = -1;
          sCycleTime += dt;
          const int state = int(sCycleTime / 2.f) % 4;
          if (state != sCycleState) {
            sCycleState = state;
            PortLog::Write("[vr] body: fake hand %s\n", kNames[state]);
          }
          squeeze = kStates[state][0];
          trigger = kStates[state][1];
          trigTouch = kStates[state][2] > 0.5f;
          thumbTouch = kStates[state][3] > 0.5f;
        }
        have = true;
      }
      const bool lockOnCannon = mPortVrGrab && tune.grabAnchor && tune.grabAllFingers;
      sCannonCurl = SamusHand::SmoothLevel(sCannonCurl, lockOnCannon, dt, 0.1f);
      if (have && sCannonCurl > 0.f) {
        squeeze = std::max(squeeze, sCannonCurl);
        trigger = std::max(trigger, sCannonCurl);
        trigTouch = trigTouch || lockOnCannon;
        thumbTouch = thumbTouch || lockOnCannon;
      }
      if (have) {
        sSqueeze = squeeze;
        sTrigger = trigger;
        sTrigTouch = SamusHand::SmoothLevel(sTrigTouch, trigTouch, dt);
        sThumbTouch = SamusHand::SmoothLevel(sThumbTouch, thumbTouch, dt);
        put(in.gripRight, gr);
        put(in.gripForward, gf);
        put(in.gripUp, gu);
        static const int kHandSuit[4] = {0, 2, 1, 3};
        static const float kWristRight[4] = {-0.0639f, -0.0583f, -0.0583f, -0.0545f};
        const int suit = PortDreadSamus::ServedSuitModel(int(mgr.GetPlayerState()->GetCurrentSuitRaw()));
        in.handSuit = suit >= 0 && suit < 4 ? kHandSuit[suit] : 0;
        const float pr = kWristRight[in.handSuit] + tune.vrikHandIn;
        const float pu = 0.0908f + tune.vrikHandBack;
        put(in.leftWrist, gp + (gr * pr + gf * -0.0262f + gu * pu) * upm);
        put(in.gripPos, gp);
        in.haveLeftWrist = true;
        in.handPose = true;
        in.hand[0] = sSqueeze;
        in.hand[1] = sTrigger;
        in.hand[2] = sTrigTouch;
        in.hand[3] = sTrigTouch;
        in.hand[4] = sThumbTouch;
        in.hand[5] = sThumbTouch;
        mPortVrBodyHand = true;
      }
      static CVector3f sLastWrist = CVector3f::Zero(), sLastR = CVector3f::Zero(), sLastF = CVector3f::Zero(),
                       sLastU = CVector3f::Zero();
      const CTransform4f camInv = camXf.GetQuickInverse();
      if (have) {
        sLastValid = true;
        sLastWrist = camInv * CVector3f(in.leftWrist[0], in.leftWrist[1], in.leftWrist[2]);
        sLastR = camInv.Rotate(gr);
        sLastF = camInv.Rotate(gf);
        sLastU = camInv.Rotate(gu);
        sLastSuit = in.handSuit;
      } else {
        if (sLastValid && immersive) {
          put(in.leftWrist, camXf * sLastWrist);
          put(in.gripPos, camXf * sLastWrist);
          put(in.gripRight, camXf.Rotate(sLastR));
          put(in.gripForward, camXf.Rotate(sLastF));
          put(in.gripUp, camXf.Rotate(sLastU));
          in.handSuit = sLastSuit;
          in.haveLeftWrist = true;
          in.handPose = true;
          in.hand[0] = sSqueeze;
          in.hand[1] = sTrigger;
          in.hand[2] = sTrigTouch;
          in.hand[3] = sTrigTouch;
          in.hand[4] = sThumbTouch;
          in.hand[5] = sThumbTouch;
        }
        mPortVrBodyHand = true;
      }
    }
    in.leftOnCannon = in.handPose && (mPortVrGrab || (!immersive && sPortVrFakeGrab)) && tune.grabAnchor;
    in.leftOnCannonGrab = (!immersive && sPortVrFakeGrab) ? -2 : mPortVrGrabSerial;
    in.gripFingers = tune.grabFingers;
    in.gripSnap = tune.grabSnap;
    in.gripPalm = tune.grabPalm;
    in.gripSnapMax = tune.grabSnapMax;
    const CVector3f muzzle = x4a8_gunWorldXf * x418_beamLocalXf.GetTranslation() + PortVr::VrCannonModelOffsetWorld();
    const CVector3f barrel = x4a8_gunWorldXf.GetForward().CanBeNormalized() ? x4a8_gunWorldXf.GetForward().AsNormalized()
                                                                           : fwd;
    put(in.rightElbow, muzzle - barrel * (tune.vrikElbowBack * upm));
    in.haveRightElbow = true;
  }
  in.terrain = tune.vrikTerrain && player.GetRidingPlatformId() == kInvalidUniqueId;
  in.cannonDepth = tune.vrikCannonDepth && immersive;
  {
    const int suit = NWeaponTypes::get_current_suit(mgr);
    sPortVrPhazonSuit = PortDreadSamus::ServedSuitModel(suit) == CPlayerState::kPS_Phazon ||
                        suit == CPlayerState::kPS_FusionPhazon;
  }
  in.cannonHide = PortVrPhazonBody() || tune.vrikCannonHide;
  in.cannonBoth = !PortVrPhazonBody() && tune.vrikCannonBoth;
  in.samusHeight = tune.vrikHeight * 0.01f;
  in.playerHeight = (tune.vrikPlayerHeight > 0.f ? tune.vrikPlayerHeight : tune.vrikHeight) * 0.01f;
  in.neckCap = tune.vrikNeckCap;
  in.phazonAura = tune.metroid && tune.metroidAura && mgr.GetPlayerState()->PortMetroidForm();
  in.rainArms = tune.rainSplashArms;
  in.rainBody = tune.rainSplashBody;
  in.neckR = tune.vrikNeckR;
  in.skirtR = tune.vrikNeckSkirtR;
  in.skirtD = tune.vrikNeckSkirtD;
  in.collideHandCannon = tune.collideHandCannon;
  in.collideHandLegs = tune.collideHandLegs;
  in.collideFingers = tune.collideFingers;
  in.handRadius = tune.collideHandSize;
  in.legRadius[0] = tune.collideThigh;
  in.legRadius[1] = tune.collideShin;
  in.fingerCurlMax = tune.fingerCurlMax;
  in.wallValid = false;
  if (in.show && in.haveLeftWrist) {
    const CVector3f wristWas(in.leftWrist[0], in.leftWrist[1], in.leftWrist[2]);
    const CVector3f held = PortVrHandCollision(mgr, wristWas, dt);
    in.leftWrist[0] = held.GetX();
    in.leftWrist[1] = held.GetY();
    in.leftWrist[2] = held.GetZ();
    if (tune.collideFingers && in.handPose) {
      const float upmW = mPortVrUnitsPerMeter > 0.f ? mPortVrUnitsPerMeter : 1.55f;
      const CVector3f palm = CVector3f(in.gripPos[0], in.gripPos[1], in.gripPos[2]) + (held - wristWas);
      const CVector3f eyeW = mgr.GetCameraManager()->GetCurrentCameraTransform(mgr).GetTranslation();
      const CVector3f palmNormal(in.gripRight[0], in.gripRight[1], in.gripRight[2]);
      const CVector3f starts[2] = {eyeW, palm};
      const CVector3f ways[2] = {palm - eyeW, palmNormal};
      const float lengths[2] = {(palm - eyeW).Magnitude() + 0.12f * upmW, 0.12f * upmW};
      for (int r = 0; r < 2 && !in.wallValid; ++r) {
        if (!ways[r].CanBeNormalized()) {
          continue;
        }
        const CVector3f dir = ways[r].AsNormalized();
        const CRayCastResult hit = mgr.RayStaticIntersection(starts[r], dir, lengths[r], kPortLassoWallFilter);
        if (!hit.IsValid() || (r == 0 && (hit.GetPoint() - palm).Magnitude() > 0.25f * upmW)) {
          continue;
        }
        CVector3f n = hit.GetPlane().GetNormal();
        if (CVector3f::Dot(n, dir) > 0.f) {
          n = n * -1.f;
        }
        in.wallValid = true;
        in.wallPoint[0] = hit.GetPoint().GetX();
        in.wallPoint[1] = hit.GetPoint().GetY();
        in.wallPoint[2] = hit.GetPoint().GetZ();
        in.wallNormal[0] = n.GetX();
        in.wallNormal[1] = n.GetY();
        in.wallNormal[2] = n.GetZ();
      }
    }
  }
  PortThirdPersonBody::SetVrBody(in, &mgr);
  PortCannonAnim::Tick(x833_28_phazonBeamActive ? int(CPlayerState::kBI_Phazon) : int(x310_currentBeam),
                       x32c_chargePhase != kCP_NotCharging ? x340_chargeBeamFactor : 0.f,
                       x31c_missileMode == kMM_Active && x338_nextState != kNS_ExitMissile,
                       sPortAxisZone >= 0 ? sPortAxisZone == 2
                                          : (mPortVrGrab && (x2f4_fireButtonStates & 0x1) != 0) || PortVr::VrAutofireHeld());
  PortCannonFxTrack(PortCannonFxBeam(int(x310_currentBeam), x833_28_phazonBeamActive),
                    x32c_chargePhase != kCP_NotCharging ? x340_chargeBeamFactor : 0.f,
                    x32c_chargePhase != kCP_NotCharging && x330_chargeState == kCS_Charged);
}

void CPlayerGun::PortVrUpdatePunch(CStateManager& mgr, float dt) {
  const PortVrHandTune& tune = sPortVrHandTune;
  SPortPunch& p = sPortPunch;
  CPlayer& player = *mgr.Player();
  if (!tune.punch || dt <= 0.f || !PortVr::VrCannonTracked() ||
      player.GetMorphballTransitionState() != CPlayer::kMS_Unmorphed || !mgr.GetCameraManager()->IsInFPCamera()) {
    p.valid[0] = p.valid[1] = p.valid[2] = false;
    return;
  }
  p.clock += dt;
  const float upm = mPortVrUnitsPerMeter > 0.f ? mPortVrUnitsPerMeter : 1.5f;
  CVector3f points[3];
  bool have[3];
  CVector3f palmNormal;
  have[0] = mPortVrFloatWanted && mPortClimbMode == 0 && !mPortVrGrab && x740_grappleArm->PortPalm(points[0], palmNormal);
  const CVector3f offset = PortVr::VrCannonModelOffsetWorld();
  points[1] = x4a8_gunWorldXf * x418_beamLocalXf.GetTranslation() + offset;
  const CVector3f barrel = x4a8_gunWorldXf.GetForward().CanBeNormalized() ? x4a8_gunWorldXf.GetForward().AsNormalized()
                                                                         : CVector3f(0.f, 1.f, 0.f);
  points[2] = points[1] - barrel * (tune.punchCannonLength * upm);
  have[1] = have[2] = true;
  const CTransform4f body = player.GetTransform();
  const CTransform4f toBody = body.GetQuickInverse();
  CVector3f vel[3];
  bool moving[3];
  for (int i = 0; i < 3; ++i) {
    const CVector3f local = toBody * points[i];
    moving[i] = have[i] && p.valid[i];
    vel[i] = moving[i] ? body.Rotate((local - p.prev[i]) * (1.f / dt)) : CVector3f::Zero();
    p.prev[i] = local;
    p.valid[i] = have[i];
  }
  struct SSample {
    CVector3f at;
    CVector3f vel;
    float radius;
    bool cannon;
  };
  SSample samples[6];
  int count = 0;
  if (moving[0]) {
    samples[count++] = {points[0], vel[0], tune.punchHandRadius * upm, false};
  }
  if (moving[1] && moving[2]) {
    for (int i = 0; i < 5; ++i) {
      const float t = float(i) / 4.f;
      samples[count++] = {points[1] + (points[2] - points[1]) * t, vel[1] + (vel[2] - vel[1]) * t,
                          tune.punchCannonRadius * upm, true};
    }
  }
  bool swinging = false;
  for (int s = 0; s < count && !swinging; ++s) {
    const float speed = samples[s].vel.Magnitude() / upm;
    swinging = speed >= tune.punchMinSpeed && speed <= tune.punchMaxSpeed;
  }
  if (!swinging) {
    return;
  }
  TEntityList nearList;
  const float reach = std::max(tune.punchHandRadius, tune.punchCannonRadius) * upm + tune.punchCannonLength * upm + 2.f;
  const CVector3f ext(reach, reach, reach);
  mgr.BuildNearList(nearList, CAABox(points[1] - ext, points[1] + ext), CMaterialFilter::skPassEverything, &player);
  const TUniqueId playerId = player.GetUniqueId();
  const CMaterialFilter filter = CMaterialFilter::MakeIncludeExclude(CMaterialList(kMT_Solid), CMaterialList(0));
  for (TEntityList::iterator it = nearList.begin(); it != nearList.end(); ++it) {
    CPatterned* enemy = TCastToPtr< CPatterned >(mgr.ObjectById(*it));
    if (enemy == nullptr || !enemy->IsAlive()) {
      continue;
    }
    const TUniqueId id = enemy->GetUniqueId();
    if (id == mPortClimbActor || id == mPortClimbThrown) {
      continue;
    }
    const rstl::optional_object< CAABox > bounds = enemy->GetTouchBounds();
    if (!bounds) {
      continue;
    }
    int pick = -1;
    float pickSpeed = 0.f;
    for (int s = 0; s < count; ++s) {
      if ((PortBoxNearest(*bounds, samples[s].at) - samples[s].at).Magnitude() > samples[s].radius) {
        continue;
      }
      const float speed = samples[s].vel.Magnitude() / upm;
      if (speed > pickSpeed) {
        pickSpeed = speed;
        pick = s;
      }
    }
    if (pick < 0 || pickSpeed < tune.punchMinSpeed || pickSpeed > tune.punchMaxSpeed) {
      continue;
    }
    int slot = -1;
    int oldest = 0;
    bool cooling = false;
    for (int i = 0; i < 8; ++i) {
      if (p.ids[i] == id) {
        slot = i;
        cooling = p.clock - p.times[i] < tune.punchCooldown;
      }
      if (p.times[i] < p.times[oldest]) {
        oldest = i;
      }
    }
    if (cooling) {
      continue;
    }
    const int use = slot >= 0 ? slot : oldest;
    p.ids[use] = id;
    p.times[use] = p.clock;
    const SSample& hit = samples[pick];
    const float span = tune.punchFullSpeed - tune.punchDamageSpeed;
    float power = span > 1.e-3f ? (pickSpeed - tune.punchDamageSpeed) / span : (pickSpeed >= tune.punchDamageSpeed ? 1.f : 0.f);
    power = CMath::Clamp(0.f, power, 1.f);
    const CDamageInfo& shot =
        gpTweakPlayerGun->GetBeamInfo(hit.cannon ? CPlayerState::kBI_Plasma : CPlayerState::kBI_Power).x4_normal;
    const float damage = shot.GetDamage() * power;
    const float push = tune.punchPush * CMath::Clamp(0.25f, pickSpeed / tune.punchFullSpeed, 1.5f);
    mgr.ApplyDamage(playerId, id, playerId, CDamageInfo(shot.GetWeaponMode(), damage, 0.f, push), filter,
                    hit.vel.CanBeNormalized() ? hit.vel.AsNormalized() : barrel);
    mgr.GetRumbleManager()->PortRumble(mgr, kRFX_PlayerBump, 0.3f + 0.7f * power, kRP_Two,
                                       hit.cannon ? CRumbleManager::kPRS_ArmCannon : CRumbleManager::kPRS_GrappleArm);
    if (p.logged < 40) {
      ++p.logged;
      PortLog::Write("[vr] punch: %s hit %s \"%s\" at %.1f m/s: %.1f damage (%s tier), knockback %.1f\n",
                     hit.cannon ? "cannon" : "hand", typeid(*enemy).name(), enemy->GetDebugName().c_str(), pickSpeed,
                     damage, hit.cannon ? "Plasma" : "Power", push);
    }
  }
}

namespace {

void PortShieldBuild(SPortShield& s, float width, float height, float top, float wing, float wingDeg) {
  const float hw = 0.5f * width;
  const float hh = 0.5f * height;
  const float fw = hw * top;
  const CVector3f& c = s.center;
  const CVector3f& r = s.right;
  const CVector3f& u = s.upDir;
  const CVector3f& n = s.normal;
  const CVector3f bl = c - r * hw - u * hh;
  const CVector3f br = c + r * hw - u * hh;
  const CVector3f tl = c - r * hw + u * hh;
  const CVector3f tr = c + r * hw + u * hh;
  const float a = wingDeg * (3.14159265f / 180.f);
  const CVector3f upFar = c + u * hh + (u * std::cos(a) - n * std::sin(a)) * wing;
  const CVector3f downFar = c - u * hh + (u * -std::cos(a) - n * std::sin(a)) * wing;
  const CVector3f corners[3][4] = {{bl, br, tr, tl},
                                   {tl, tr, upFar + r * fw, upFar - r * fw},
                                   {downFar - r * fw, downFar + r * fw, br, bl}};
  s.reach = 0.f;
  for (int i = 0; i < 3; ++i) {
    for (int k = 0; k < 4; ++k) {
      s.panel[i][k] = corners[i][k];
      s.reach = std::max(s.reach, (corners[i][k] - c).Magnitude());
    }
    CVector3f facing = CVector3f::Cross(corners[i][1] - corners[i][0], corners[i][3] - corners[i][0]);
    facing = facing.CanBeNormalized() ? facing.AsNormalized() : n;
    s.panelNormal[i] = CVector3f::Dot(facing, n) < 0.f ? facing * -1.f : facing;
  }
}

bool PortShieldInside(const SPortShield& s, int i, const CVector3f& p, float margin) {
  const CVector3f* q = s.panel[i];
  const CVector3f& pn = s.panelNormal[i];
  const CVector3f mid = (q[0] + q[1] + q[2] + q[3]) * 0.25f;
  for (int k = 0; k < 4; ++k) {
    const CVector3f edge = q[(k + 1) % 4] - q[k];
    const float len = edge.Magnitude();
    if (len < 1e-4f) {
      continue;
    }
    const float side = CVector3f::Dot(CVector3f::Cross(edge, mid - q[k]), pn) < 0.f ? -1.f : 1.f;
    if (side * CVector3f::Dot(CVector3f::Cross(edge, p - q[k]), pn) < -margin * len) {
      return false;
    }
  }
  return true;
}

bool PortShieldPanelHit(const SPortShield& s, int i, const CVector3f& from, const CVector3f& to, float margin,
                        CVector3f& hit) {
  const CVector3f& pn = s.panelNormal[i];
  const float d0 = CVector3f::Dot(from - s.panel[i][0], pn);
  const float d1 = CVector3f::Dot(to - s.panel[i][0], pn);
  if (d0 <= 0.f || d1 > 0.f) {
    return false;
  }
  hit = from + (to - from) * (d0 / (d0 - d1));
  return PortShieldInside(s, i, hit, margin);
}

bool PortShieldBubbleHit(const SPortShield& s, const CVector3f& from, const CVector3f& to, float margin, CVector3f& hit) {
  const float r = s.radius + margin;
  const CVector3f f = from - s.center;
  const CVector3f d = to - from;
  const float a = CVector3f::Dot(d, d);
  const float b = CVector3f::Dot(f, d);
  const float c = CVector3f::Dot(f, f) - r * r;
  if (c <= 0.f || b >= 0.f || a < 1e-8f) {
    return false;
  }
  const float disc = b * b - a * c;
  if (disc < 0.f) {
    return false;
  }
  const float t = (-b - std::sqrt(disc)) / a;
  if (t < 0.f || t > 1.f) {
    return false;
  }
  hit = from + d * t;
  return true;
}
}

bool PortVrShieldCovers(const CVector3f& from, const CVector3f& to) {
  const SPortShield& s = sPortShield;
  if (!s.up) {
    return false;
  }
  if (s.bubble) {
    return (from - s.center).Magnitude() > s.radius && (to - s.center).Magnitude() <= s.radius + s.margin;
  }
  CVector3f hit = CVector3f::Zero();
  for (int i = 0; i < 3; ++i) {
    if (PortShieldPanelHit(s, i, from, to, s.margin, hit)) {
      return true;
    }
  }
  return false;
}

static void PortVrShieldTick(CStateManager& mgr, CGrappleArm& arm, bool wanted, float upm, float dt) {
  const PortVrHandTune& tune = sPortVrHandTune;
  SPortShield& s = sPortShield;
  s.clock += dt;
  s.flash = s.flash > dt ? s.flash - dt : 0.f;
  CVector3f palm = CVector3f::Zero();
  CVector3f palmNormal = CVector3f(0.f, 1.f, 0.f);
  const bool bubble = tune.shieldBubble;
  if (!wanted || !tune.shield ||
      (!bubble && (!arm.PortPalm(palm, palmNormal) || !palmNormal.CanBeNormalized()))) {
    s.bubbleAtSet = false;
    if (s.up) {
      s.up = false;
      PortLog::Write("[vr] shield: down after %.1f s (%d shots bounced, %d shoves)\n", s.clock - s.raisedAt,
                     s.bounced, s.shoved);
    }
    return;
  }
  if (!s.up) {
    s.up = true;
    s.raisedAt = s.clock;
    s.bounced = s.shoved = 0;
    if (bubble) {
      PortLog::Write("[vr] shield: bubble up (radius %.2f m, its middle %s, %.2f m above her feet)\n",
                     tune.shieldBubbleRadius, s.bubbleAtSet ? "under the hand" : "at her feet (no grab point)",
                     tune.shieldBubbleCenter);
    } else {
      PortLog::Write("[vr] shield: up (middle %.2f x %.2f m, top x%.2f, wings %.2f m at %.0f deg, %.2f m ahead of "
                     "the palm)\n",
                     tune.shieldWidth, tune.shieldHeight, tune.shieldTop, tune.shieldWing, tune.shieldWingAngle,
                     tune.shieldForward);
    }
  }
  s.bubble = bubble;
  if (bubble) {
    if (!s.bubbleAtSet) {
      s.bubbleAt = CVector3f::Zero();
      s.bubbleAtSet = true;
    }
    s.radius = tune.shieldBubbleRadius * upm;
    s.center = mgr.GetPlayer()->GetTranslation() + s.bubbleAt + CVector3f(0.f, 0.f, tune.shieldBubbleCenter * upm);
    s.reach = s.radius;
  } else {
    const CVector3f n = palmNormal.AsNormalized() * (tune.shieldPose ? -1.f : 1.f);
    CVector3f upDir = CVector3f(0.f, 0.f, 1.f) - n * n.GetZ();
    if (!upDir.CanBeNormalized()) {
      const CVector3f fwd = mgr.GetCameraManager()->GetCurrentCameraTransform(mgr).GetForward();
      upDir = fwd - n * CVector3f::Dot(fwd, n);
    }
    if (!upDir.CanBeNormalized()) {
      return;
    }
    s.normal = n;
    s.upDir = upDir.AsNormalized();
    s.right = CVector3f::Cross(s.upDir, n).AsNormalized();
    s.center = palm + n * ((tune.shieldPose ? tune.shieldBack : tune.shieldForward) * upm);
    PortShieldBuild(s, tune.shieldWidth * upm, tune.shieldHeight * upm, tune.shieldTop, tune.shieldWing * upm,
                    tune.shieldWingAngle);
  }

  const CPlayer& player = *mgr.GetPlayer();
  const TUniqueId playerId = player.GetUniqueId();
  const float margin = 0.08f * upm;
  s.margin = margin;
  const auto meets = [&s](const CVector3f& from, const CVector3f& to, float m, CVector3f& hit, CVector3f& face) {
    if (s.bubble) {
      if (!PortShieldBubbleHit(s, from, to, m, hit)) {
        return -1;
      }
      const CVector3f out = hit - s.center;
      face = out.CanBeNormalized() ? out.AsNormalized() : CVector3f(0.f, 0.f, 1.f);
      return 0;
    }
    for (int i = 0; i < 3; ++i) {
      if (PortShieldPanelHit(s, i, from, to, m, hit)) {
        face = s.panelNormal[i];
        return i;
      }
    }
    return -1;
  };
  const auto partName = [&s](int panel) {
    return s.bubble ? "bubble" : panel == 0 ? "middle panel" : panel == 1 ? "top panel" : "bottom panel";
  };
  {
    TEntityList nearList;
    const float r = s.reach + 6.f;
    const CVector3f ext(r, r, r);
    mgr.BuildNearList(nearList, CAABox(s.center - ext, s.center + ext),
                      CMaterialFilter::MakeInclude(CMaterialList(kMT_Projectile)), nullptr);
    for (TEntityList::iterator it = nearList.begin(); it != nearList.end(); ++it) {
      CBouncyGrenade* grenade = dynamic_cast< CBouncyGrenade* >(mgr.ObjectById(*it));
      if (grenade == nullptr) {
        continue;
      }
      const CVector3f pos = grenade->GetTranslation();
      const CVector3f step = grenade->GetVelocityWR() * (dt > 0.f ? dt : 1.f / 60.f);
      CVector3f hit = CVector3f::Zero();
      CVector3f face = CVector3f::Zero();
      const int panel = meets(pos - step, pos + step * 2.f, margin * 3.f, hit, face);
      if (panel < 0 || !grenade->PortExplodeHarmless(mgr)) {
        continue;
      }
      s.flash = tune.shieldFlashTime;
      ++s.bounced;
      mgr.GetRumbleManager()->Rumble(mgr, kRFX_PlayerMissileFire, 0.8f, kRP_Three);
      if (s.bounced <= 12) {
        PortLog::Write("[vr] shield: stopped a grenade on the %s (it burst, harmless)\n", partName(panel));
      }
    }
  }
  {
    TEntityList nearList;
    const float r = s.reach + 4.f;
    const CVector3f ext(r, r, r);
    mgr.BuildNearList(nearList, CAABox(s.center - ext, s.center + ext),
                      CMaterialFilter::MakeInclude(CMaterialList(kMT_Projectile)), nullptr);
    for (TEntityList::iterator it = nearList.begin(); it != nearList.end(); ++it) {
      CGameProjectile* proj = TCastToPtr< CGameProjectile >(mgr.ObjectById(*it));
      if (proj == nullptr || proj->GetOwnerId() == playerId) {
        continue;
      }
      const CVector3f pos = proj->GetTranslation();
      const CVector3f step = proj->GetVelocity();
      const CVector3f from = pos - step;
      const CVector3f to = pos + step;
      CVector3f hit = CVector3f::Zero();
      CVector3f face = CVector3f::Zero();
      const int panel = meets(from, to, margin, hit, face);
      if (panel < 0) {
        continue;
      }
      const float u = s.bubble ? 0.f : CVector3f::Dot(hit - s.center, s.right);
      const float v = s.bubble ? (hit.GetZ() - player.GetTranslation().GetZ())
                               : CVector3f::Dot(hit - s.center, s.upDir);
      const TUniqueId shooter = proj->GetOwnerId();
      bool stopped = false;
      bool concussive = false;
      if (CEnergyProjectile* energy = TCastToPtr< CEnergyProjectile >(mgr.ObjectById(*it))) {
        concussive = energy->PortIsConcussive();
        energy->PortSetForceDeflect(true);
        stopped = energy->Explode(hit, face, kWCR_EnemyShielded, mgr, CDamageVulnerability::NormalVulnerability(),
                                  playerId);
      } else if (!proj->Projectile().PortReflect(face)) {
        continue;
      }
      if (stopped) {
        s.flash = tune.shieldFlashTime;
        ++s.bounced;
        mgr.GetRumbleManager()->Rumble(mgr, kRFX_PlayerMissileFire, 0.8f, kRP_Three);
        if (s.bounced <= 12) {
          PortLog::Write("[vr] shield: bounced %s shot (type %d, damage %.1f, radius %.1f, from %04X) off the %s, "
                         "%.2f m up\n",
                         concussive ? "an explosive" : "an energy", int(proj->GetType()),
                         proj->GetCurrentDamageInfo().GetDamage(), proj->GetCurrentDamageInfo().GetRadius(),
                         uint(shooter.Value()), partName(panel), v / upm);
        }
        continue;
      }
      mgr.RemoveWeaponId(shooter, proj->GetType());
      proj->SetOwnerId(playerId);
      mgr.AddWeaponId(playerId, proj->GetType());
      proj->SetHomingTargetId(kInvalidUniqueId);
      CMaterialList exclude = proj->GetFilter().GetExcludeList();
      exclude.Remove(kMT_Character);
      exclude.Add(kMT_Player);
      proj->SetFilter(CMaterialFilter::MakeIncludeExclude(proj->GetFilter().GetIncludeList(), exclude));
      const CDamageInfo was = proj->GetCurrentDamageInfo();
      CDamageInfo as(CWeaponMode::Power(), was.GetDamage(), was.GetRadius(), was.GetKnockBackPower());
      as.SetRadiusDamage(was.GetRadiusDamage());
      proj->SetDamageInfo(as);
      s.flash = tune.shieldFlashTime;
      ++s.bounced;
      mgr.GetRumbleManager()->Rumble(mgr, kRFX_PlayerMissileFire, 0.6f, kRP_Three);
      if (s.bounced <= 12) {
        PortLog::Write("[vr] shield: bounced a shot (damage %.1f, radius %.1f, from %04X) on the %s, %.2f "
                       "across, %.2f up (m)\n",
                       was.GetDamage(), was.GetRadius(), uint(shooter.Value()), partName(panel), u / upm, v / upm);
      }
    }
  }
  if (tune.shieldPush > 0.f) {
    TEntityList nearList;
    const float r = s.reach + 2.f;
    const CVector3f ext(r, r, r);
    mgr.BuildNearList(nearList, CAABox(s.center - ext, s.center + ext), CMaterialFilter::skPassEverything, &player);
    for (TEntityList::iterator it = nearList.begin(); it != nearList.end(); ++it) {
      CPatterned* enemy = TCastToPtr< CPatterned >(mgr.ObjectById(*it));
      if (enemy == nullptr || !enemy->IsAlive()) {
        continue;
      }
      const rstl::optional_object< CAABox > bounds = enemy->GetTouchBounds();
      if (!bounds) {
        continue;
      }
      const CVector3f& lo = bounds->GetMinPoint();
      const CVector3f& hi = bounds->GetMaxPoint();
      int panel = -1;
      CVector3f shove = s.normal;
      if (s.bubble) {
        const CVector3f p(CMath::Clamp(lo.GetX(), s.center.GetX(), hi.GetX()),
                          CMath::Clamp(lo.GetY(), s.center.GetY(), hi.GetY()),
                          CMath::Clamp(lo.GetZ(), s.center.GetZ(), hi.GetZ()));
        if ((p - s.center).Magnitude() <= s.radius + 0.15f * upm) {
          CVector3f out = (lo + hi) * 0.5f - s.center;
          out = CVector3f(out.GetX(), out.GetY(), 0.f);
          shove = out.CanBeNormalized() ? out.AsNormalized() : CVector3f(0.f, 1.f, 0.f);
          panel = 0;
        }
      }
      for (int i = 0; i < 3 && panel < 0 && !s.bubble; ++i) {
        const CVector3f mid = (s.panel[i][0] + s.panel[i][1] + s.panel[i][2] + s.panel[i][3]) * 0.25f;
        const CVector3f p(CMath::Clamp(lo.GetX(), mid.GetX(), hi.GetX()), CMath::Clamp(lo.GetY(), mid.GetY(), hi.GetY()),
                          CMath::Clamp(lo.GetZ(), mid.GetZ(), hi.GetZ()));
        const float d = CVector3f::Dot(p - mid, s.panelNormal[i]);
        if (d >= -0.15f * upm && d <= 0.3f * upm &&
            PortShieldInside(s, i, p - s.panelNormal[i] * d, margin)) {
          panel = i;
          shove = s.panelNormal[i];
        }
      }
      if (panel < 0) {
        continue;
      }
      const TUniqueId id = enemy->GetUniqueId();
      int slot = -1;
      int oldest = 0;
      bool cooling = false;
      for (int i = 0; i < 8; ++i) {
        if (s.pushIds[i] == id) {
          slot = i;
          cooling = s.clock - s.pushTimes[i] < tune.shieldPushCooldown;
        }
        if (s.pushTimes[i] < s.pushTimes[oldest]) {
          oldest = i;
        }
      }
      if (cooling) {
        continue;
      }
      const int use = slot >= 0 ? slot : oldest;
      s.pushIds[use] = id;
      s.pushTimes[use] = s.clock;
      mgr.ApplyDamage(playerId, id, playerId, CDamageInfo(CWeaponMode::Power(), 0.f, 0.f, tune.shieldPush),
                      CMaterialFilter::MakeIncludeExclude(CMaterialList(kMT_Solid), CMaterialList(0)), shove);
      ++s.shoved;
      s.flash = s.flash > 0.5f * tune.shieldFlashTime ? s.flash : 0.5f * tune.shieldFlashTime;
      if (s.shoved <= 12) {
        PortLog::Write("[vr] shield: shoved %s \"%s\" (knockback %.1f)\n", typeid(*enemy).name(),
                       enemy->GetDebugName().c_str(), tune.shieldPush);
      }
    }
  }
}

void PortRenderVrShield(const CStateManager& mgr) {
  const SPortShield& s = sPortShield;
  const PortVrHandTune& tune = sPortVrHandTune;
  if (!s.up) {
    return;
  }
  const float flash = tune.shieldFlashTime > 0.f ? CMath::Clamp(0.f, s.flash / tune.shieldFlashTime, 1.f) : 0.f;
  const float glow = CMath::Clamp(0.f, tune.shieldAlpha + (tune.shieldFlash - tune.shieldAlpha) * flash, 1.f);
  if (glow <= 0.f) {
    return;
  }
  static const GXVtxDescList kShieldVtx[] = {
      {GX_VA_POS, GX_DIRECT},
      {GX_VA_CLR0, GX_DIRECT},
      {GX_VA_NULL, GX_NONE},
  };
  CGX::SetVtxDescv(kShieldVtx);
  CGX::SetNumChans(1);
  CGX::SetNumTevStages(1);
  CGX::SetChanCtrl(CGX::Channel0, false, GX_SRC_VTX, GX_SRC_VTX, GX_LIGHT_NULL, GX_DF_NONE, GX_AF_NONE);
  CGX::SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_ONE, GX_LO_CLEAR);
  CGX::SetNumTexGens(0);
  CGX::SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR0A0);
  CGX::SetZMode(true, GX_LEQUAL, false);
  CGraphics::SetTevOp(kTS_Stage0, CGraphics::kEnvPassthru);
  CGraphics::SetTevOp(kTS_Stage1, CGraphics::kEnvPassthru);
  const ERglCullMode cullBefore = CGraphics::GetCullMode();
  CGraphics::SetCullMode(kCM_None);
  CGraphics::SetModelMatrix(CTransform4f::Identity());
  const auto rgba = [](float a) {
    const uint alpha = static_cast< uint >(CMath::Clamp(0.f, a, 1.f) * 255.f);
    return (0xFFu << 24) | (0x8Cu << 16) | (0x1Eu << 8) | alpha;
  };
  const auto vertex = [&rgba](const CVector3f& p, float a) {
    GXPosition3f32(p.GetX(), p.GetY(), p.GetZ());
    GXColor1u32(rgba(a));
  };
  if (s.bubble) {
    const float pi = 3.14159265f;
    const int rings = 16;
    const int segs = 48;
    const int meridians = 12;
    struct SBubbleTrig {
      float lon[segs + 1][2];
      float lat0[rings][2];
      float lat1[rings][2];
      float mer[meridians][2];
      float merLat[2 * rings + 1][2];
    };
    static const SBubbleTrig kTrig = [&] {
      SBubbleTrig t;
      for (int j = 0; j <= segs; ++j) {
        const float lon = 2.f * pi * static_cast< float >(j) / static_cast< float >(segs);
        t.lon[j][0] = std::cos(lon);
        t.lon[j][1] = std::sin(lon);
      }
      for (int i = 0; i < rings; ++i) {
        const float lat0 = -0.5f * pi + pi * static_cast< float >(i) / static_cast< float >(rings);
        const float lat1 = lat0 + pi / static_cast< float >(rings);
        t.lat0[i][0] = std::cos(lat0);
        t.lat0[i][1] = std::sin(lat0);
        t.lat1[i][0] = std::cos(lat1);
        t.lat1[i][1] = std::sin(lat1);
      }
      for (int m = 0; m < meridians; ++m) {
        const float lon = 2.f * pi * static_cast< float >(m) / static_cast< float >(meridians);
        t.mer[m][0] = std::cos(lon);
        t.mer[m][1] = std::sin(lon);
      }
      for (int k = 0; k <= 2 * rings; ++k) {
        const float lat = -0.5f * pi + pi * static_cast< float >(k) / static_cast< float >(2 * rings);
        t.merLat[k][0] = std::cos(lat);
        t.merLat[k][1] = std::sin(lat);
      }
      return t;
    }();
    const float r = s.radius;
    const CVector3f c = s.center;
    const auto at = [r, c](const float* lat, const float* lon) {
      return c + CVector3f(r * lat[0] * lon[0], r * lat[0] * lon[1], r * lat[1]);
    };
    const float face = glow * tune.shieldBubbleFace;
    if (face > 0.f) {
      for (int i = 0; i < rings; ++i) {
        CGX::Begin(GX_TRIANGLESTRIP, GX_VTXFMT0, static_cast< ushort >(2 * (segs + 1)));
        for (int j = 0; j <= segs; ++j) {
          vertex(at(kTrig.lat1[i], kTrig.lon[j]), face);
          vertex(at(kTrig.lat0[i], kTrig.lon[j]), face);
        }
        CGX::End();
      }
    }
    CGX::SetLineWidth(8, GX_TO_ZERO);
    for (int m = 0; m < meridians; ++m) {
      CGX::Begin(GX_LINESTRIP, GX_VTXFMT0, static_cast< ushort >(2 * rings + 1));
      for (int k = 0; k <= 2 * rings; ++k) {
        vertex(at(kTrig.merLat[k], kTrig.mer[m]), glow * 1.6f);
      }
      CGX::End();
    }
    if (tune.shieldLines > 0) {
      const int lines = tune.shieldLines * 2 > 24 ? 24 : tune.shieldLines * 2;
      const float drift = s.clock * 0.15f;
      CGX::SetLineWidth(6, GX_TO_ZERO);
      for (int j = 0; j < lines; ++j) {
        float t = (static_cast< float >(j) + 0.5f) / static_cast< float >(lines) + drift;
        t -= std::floor(t);
        const float lat = -0.5f * pi + pi * t;
        const float latTrig[2] = {std::cos(lat), std::sin(lat)};
        CGX::Begin(GX_LINESTRIP, GX_VTXFMT0, static_cast< ushort >(segs + 1));
        for (int k = 0; k <= segs; ++k) {
          vertex(at(latTrig, kTrig.lon[k]), glow * 1.4f);
        }
        CGX::End();
      }
    }
    CGX::SetLineWidth(6, GX_TO_ZERO);
    CGraphics::SetCullMode(cullBefore);
    return;
  }
  for (int i = 0; i < 3; ++i) {
    const CVector3f* q = s.panel[i];
    const float face = i == 0 ? glow : glow * 0.8f;
    CGX::Begin(GX_TRIANGLESTRIP, GX_VTXFMT0, 4);
    vertex(q[0], face);
    vertex(q[1], face);
    vertex(q[3], face);
    vertex(q[2], face);
    CGX::End();
  }
  CGX::SetLineWidth(12, GX_TO_ZERO);
  for (int i = 0; i < 3; ++i) {
    const CVector3f* q = s.panel[i];
    CGX::Begin(GX_LINESTRIP, GX_VTXFMT0, 5);
    for (int k = 0; k <= 4; ++k) {
      vertex(q[k % 4], glow * 2.5f);
    }
    CGX::End();
  }
  if (tune.shieldLines > 0) {
    const int lines = tune.shieldLines > 24 ? 24 : tune.shieldLines;
    const float drift = s.clock * 0.35f;
    CGX::SetLineWidth(6, GX_TO_ZERO);
    for (int i = 0; i < 3; ++i) {
      const CVector3f* q = s.panel[i];
      CGX::Begin(GX_LINES, GX_VTXFMT0, static_cast< ushort >(2 * lines));
      for (int j = 0; j < lines; ++j) {
        float t = (static_cast< float >(j) + 0.5f) / static_cast< float >(lines) + drift;
        t -= std::floor(t);
        vertex(q[0] + (q[3] - q[0]) * t, glow * 1.4f);
        vertex(q[1] + (q[2] - q[1]) * t, glow * 1.4f);
      }
      CGX::End();
    }
  }
  CGX::SetLineWidth(6, GX_TO_ZERO);
  CGraphics::SetCullMode(cullBefore);
}

void CPlayerGun::PortVrUpdateSwingSound(CStateManager& mgr, bool armed, float speed, float dt) {
  const PortVrHandTune& tune = sPortVrHandTune;
  float target = 0.f;
  if (armed && tune.swingSound && tune.swingFull > tune.swingStart) {
    target = (speed - tune.swingStart) / (tune.swingFull - tune.swingStart);
    target = target < 0.f ? 0.f : (target > 1.f ? 1.f : target);
  }
  mPortSwingLevel = target > mPortSwingLevel ? target
                    : (mPortSwingLevel > 3.f * dt ? mPortSwingLevel - 3.f * dt : 0.f);
  const int beam = int(x310_currentBeam);
  const bool sound = armed && mPortSwingLevel > 0.01f;
  if (mPortSwingSfx && (!sound || beam != mPortSwingBeam)) {
    CSfxManager::SfxStop(mPortSwingSfx);
    mPortSwingSfx.Clear();
  }
  if (!sound) {
    return;
  }
  if (!mPortSwingSfx) {
    mPortSwingSfx = NWeaponTypes::play_sfx(sBeamChargeUpSound[beam], x834_27_underwater, true, 0x40);
    mPortSwingBeam = beam;
    if (!mPortSwingLogged) {
      mPortSwingLogged = true;
      PortLog::Write("[vr] swing sound: beam %d's charge loop %s\n", beam,
                     mPortSwingSfx ? "started" : "did NOT start (no handle)");
    }
    if (!mPortSwingSfx) {
      return;
    }
  }
  CSfxManager::SfxVolume(mPortSwingSfx, uchar(20.f + 107.f * mPortSwingLevel));
  CSfxManager::PitchBend(mPortSwingSfx, 0x2000 + int(float(0x1fff) * tune.swingPitch * mPortSwingLevel));
}

void CPlayerGun::PortVrUpdateSmash(CStateManager& mgr, float dt) {
  const CPlayer& player = *mgr.GetPlayer();
  const NPlayer::EPlayerMovementState move = player.GetPlayerMovementState();
  const bool airborne = move != NPlayer::kMS_OnGround;
  const bool wasAirborne = mPortSmashAirborne;
  mPortSmashAirborne = airborne;
  mPortSmashAirTime = airborne ? (wasAirborne ? mPortSmashAirTime + dt : 0.f) : mPortSmashAirTime;
  const bool full = sPortVrHandTune.smash && PortVr::VrCannonTracked() &&
                    x32c_chargePhase == kCP_FxGrown && x72c_currentBeam->IsLoaded() &&
                    player.GetMorphballTransitionState() == CPlayer::kMS_Unmorphed &&
                    player.GetGunHolsterState() == CPlayer::kGH_Drawn;
  if (!full) {
    return;
  }
  const float charge = x340_chargeBeamFactor > 0.f && x340_chargeBeamFactor < 1.f ? x340_chargeBeamFactor
                                                                                  : 1.f;
  const auto shootDown = [&](const CVector3f& above, float size, float damage) {
    const CVector3f start = above + CVector3f(0.f, 0.f, 0.6f);
    const CVector3f target = above - CVector3f(0.f, 0.f, 4.f);
    x72c_currentBeam->PortSpawnChargedShotScaled(
        CTransform4f::LookAt(start, target, player.GetTransform().GetForward()), mgr,
        kInvalidUniqueId, charge, x834_27_underwater, dt, size, damage);
    mgr.GetRumbleManager()->PortRecoilRumble(mgr);
  };

  if (!airborne && wasAirborne) {
    CVector3f forward = x4a8_gunWorldXf.GetForward();
    forward = forward.CanBeNormalized() ? forward.AsNormalized() : CVector3f(0.f, 1.f, 0.f);
    const float fromDown = std::acos(std::min(1.f, std::max(-1.f, -forward.GetZ()))) * (180.f / 3.14159265f);
    if (mPortSmashAirTime < sPortVrHandTune.smashAir) {
      return;
    }
    if (fromDown > sPortVrHandTune.smashAngle) {
      PortLog::Write("[vr] smash: landed charged, cannon %.0f deg from straight down (needs %.0f)\n",
                     fromDown, sPortVrHandTune.smashAngle);
      return;
    }
    const CVector3f ball = x4a8_gunWorldXf * x418_beamLocalXf.GetTranslation() +
                           PortVr::VrCannonModelOffsetWorld();
    const float smashSize = mPortVrGrab ? sPortVrHandTune.smashSizeTwoHand : sPortVrHandTune.smashSize;
    shootDown(ball, smashSize, sPortVrHandTune.smashDamage);
    mgr.GetRumbleManager()->Rumble(mgr, kRFX_PlayerLand, 1.f, kRP_Three);
    CancelCharge(mgr, false);
    StopChargeSound(mgr);
    x32c_chargePhase = kCP_NotCharging;
    x340_chargeBeamFactor = 0.f;
    mPortChargeLatch = true;
    PortLog::Write("[vr] smash: GROUND SMASH after %.2f s in the air, cannon %.0f deg from down "
                   "(%s, size x%.1f, damage x%.1f)\n",
                   mPortSmashAirTime, fromDown, mPortVrGrab ? "two-handed" : "one-handed", smashSize,
                   sPortVrHandTune.smashDamage);
  }
}
#endif

void CPlayerGun::CMotionState::Update(bool firing, float dt, CTransform4f& xf, CStateManager& mgr) {
#ifdef TARGET_PC
  const float extendDist = PortVr::VrImmersive() ? 0.f : xc_curExtendDist;
#else
  const float extendDist = xc_curExtendDist;
#endif
  if (firing) {
    x24_fireState = kFS_StartFire;
    x8_fireTime = 0.f;
  } else if (x24_fireState != kFS_NotFiring) {
    if (x8_fireTime > dt)
      x24_fireState = kFS_Firing;
    x8_fireTime += dt;
  }

  if (x0_24_extendParabola && x20_state == kMS_LockOn) {
    float extendT = extendDist * (1.0f / gGunExtendDistance);
    CTransform4f other =
        CTransform4f::RotateZ(CRelAngle::FromDegrees(extendT * -4.f * (extendT - 1.f) * 15.f));
#ifdef TARGET_PC
    if (sPortRemasteredGun) {
      other = CTransform4f::RotateX(CRelAngle::FromDegrees(extendT * 4.f * (extendT - 1.f) * 10.f));
    }
#endif
    other.SetTranslation(CVector3f(0.f, extendDist, 0.f));
    xf = xf * other;
  } else if (x24_fireState == kFS_StartFire || x24_fireState == kFS_Firing) {
    if (fabs(x14_rotationT - 1.f) < 0.1f) {
      x18_startRotation = x1c_endRotation;
      x14_rotationT = 0.f;
      if (x24_fireState == kFS_StartFire) {
        x1c_endRotation = CCast::StoF(mgr.Random()->Next() % 15);
        x1c_endRotation *= (mgr.Random()->Next() % 100) > 45 ? 1.f : -1.f;
      } else {
        x1c_endRotation = 0.f;
        if (x18_startRotation == x1c_endRotation) {
          x10_curRotation = x1c_endRotation;
          x24_fireState = kFS_NotFiring;
        }
      }
    } else {
      x10_curRotation = (x1c_endRotation - x18_startRotation) * x14_rotationT + x18_startRotation;
    }

    x14_rotationT += (10.f * dt) * (0.8f * (1.f - x14_rotationT));

    const CRelAngle angle = CRelAngle::FromDegrees(x10_curRotation);
    CQuaternion quat = CQuaternion::AxisAngle(CUnitVector3f(xf.GetForward()), angle);

    CTransform4f tmpXf = quat.BuildTransform4f() * xf.GetRotation();
    tmpXf.SetTranslation(xf.GetTranslation());
    xf = tmpXf * CTransform4f::Translate(0.f, extendDist, 0.f);
  } else {
    xf *= CTransform4f::Translate(0.f, extendDist, 0.f);
  }

  switch (x20_state) {
  case kMS_LockOn:
    xc_curExtendDist += 3.f * dt;
    if (xc_curExtendDist > gGunExtendDistance) {
      xc_curExtendDist = gGunExtendDistance;
      x20_state = kMS_One;
      x0_24_extendParabola = false;
    }
    break;
  case kMS_CancelLockOn:
    xc_curExtendDist -= 3.f * dt;
    if (xc_curExtendDist < 0.f) {
      xc_curExtendDist = 0.f;
      x20_state = kMS_Zero;
    }
    break;
  default:
    break;
  }

  if (x0_24_extendParabola != true) {
    if (x4_extendParabolaDelayTimer < 30.f) {
      x4_extendParabolaDelayTimer += dt;
    } else {
      x0_24_extendParabola = true;
      x4_extendParabolaDelayTimer = 0.f;
    }
  }
}

void CPlayerGun::DamageRumble(const CVector3f& location, float damage, const CStateManager&) {
  x398_damageAmt = damage;
  x3dc_damageLocation = location;
}

void CPlayerGun::TakeDamage(bool bigStrike, bool notFromMetroid, CStateManager& mgr) {
  const CPlayer& player = *mgr.GetPlayer();
  bool hasStrikeAngle = false;
  float angle = 0.f;
  if (x398_damageAmt >= 10.f && !bigStrike && !IsWeaponStateSet(0x10) && !x832_26_comboFiring &&
      x384_gunStrikeDelayTimer <= 0.f) {
    x384_gunStrikeDelayTimer = 20.f;
    x364_gunStrikeCoolTimer = 0.75f;
    if (x678_morph.GetGunState() == CGunMorph::kGS_OutWipeDone) {
      CVector3f localDamageLoc = player.GetTransform().TransposeRotate(x3dc_damageLocation);
      angle =
          CAbsAngle::FromRadians(atan2(localDamageLoc.GetY(), localDamageLoc.GetX())).AsDegrees();
      hasStrikeAngle = true;
    }
  }

  if (hasStrikeAngle || bigStrike) {
#ifdef TARGET_PC
    if (mgr.GetPlayerState()->GetCurrentVisor() != CPlayerState::kPV_Scan ||
        PortDebug::ScanShoot()) {
#else
    if (mgr.GetPlayerState()->GetCurrentVisor() != CPlayerState::kPV_Scan) {
#endif
      x73c_gunMotion->PlayPasAnim(SamusGun::kAS_Struck, mgr, angle, bigStrike);
      if ((bigStrike && notFromMetroid) || x833_31_inFreeLook)
        x740_grappleArm->EnterStruck(mgr, angle, bigStrike, !x833_31_inFreeLook);
    }
  }

  x398_damageAmt = 0.f;
  x3dc_damageLocation = CVector3f::Zero();
}

void CPlayerGun::StopChargeSound(CStateManager& mgr) {
  if (x2e0_chargeSfx) {
    CSfxManager::SfxStop(x2e0_chargeSfx);
    x2e0_chargeSfx.Clear();
  }
  if (x830_chargeRumbleHandle != -1) {
    mgr.GetRumbleManager()->StopRumble(x830_chargeRumbleHandle);
    x830_chargeRumbleHandle = -1;
  }
}

void CPlayerGun::CancelFiring(CStateManager& mgr) {
  if (x32c_chargePhase == kCP_ComboFireDone)
    ReturnArmAndGunToDefault(mgr, true);

  if (IsWeaponStateSet(0x10)) {
    StopContinuousBeam(mgr, true);
    ResetToBeam();
  }

  if (x32c_chargePhase != kCP_NotCharging) {
    x72c_currentBeam->ActivateCharge(false, false);
    SetGunLightActive(false, mgr);
    ResetCharge(mgr, true);
  }

  Reset(mgr, IsWeaponStateSet(0x2));
}

void CPlayerGun::AcceptScriptMsg(EScriptObjectMessage msg, TUniqueId sender, CStateManager& mgr) {
  const CPlayer& player = *mgr.GetPlayer();
  const CPlayerState& playerState = *mgr.GetPlayerState();
  const bool isUnmorphed = player.GetMorphballTransitionState() == CPlayer::kMS_Unmorphed;

  switch (msg) {
  case kSM_Registered: {
    CreateGunLight(mgr);
    const CPlayerState::EBeamId currentBeam = playerState.GetCurrentBeam();
#if VERSION >= VERSION_GM8P_00
    LoadBeam(currentBeam, mgr);
#else
    const CPlayerState::EBeamId beam = mCurrentBeamId[currentBeam];
    x320_currentAuxBeam = beam;
    x314_nextBeam = beam;
    x310_currentBeam = beam;
    x72c_currentBeam = x760_selectableBeams[x310_currentBeam];
    x738_nextBeam = x72c_currentBeam;
    x72c_currentBeam->Load(mgr, true);
    x72c_currentBeam->x1bc_rainSplashGenerator = x748_rainSplashGenerator.get();
    x744_auxWeapon->Load(x310_currentBeam, mgr);
#endif
    x6e0_rightHandModel.AnimationData()->SetAnimation(
        CAnimPlaybackParms(mHandAnimId[currentBeam], -1, 1.f, true), false);
    break;
  }
  case kSM_Deleted:
    DeleteGunLight(mgr);
    break;
  case kSM_UpdateSplashInhabitant:
    if (playerState.HasPowerUp(CPlayerState::kIT_PhazonSuit) && isUnmorphed) {
      if (const CScriptWater* water = TCastToConstPtr< CScriptWater >(mgr.GetObjectById(sender))) {
        if (water->GetFluidPlane().GetFluidType() == CFluidPlane::kFT_PhazonFluid) {
          x835_24_canFirePhazon = true;
          x835_25_inPhazonBeam = true;
        }
      }
    }

    if (player.GetDistanceUnderWater() > player.GetEyeHeight()) {
      x834_27_underwater = true;
      if (x744_auxWeapon->IsComboFxActive(mgr) && x310_currentBeam != CPlayerState::kBI_Wave) {
        StopContinuousBeam(mgr, false);
      }
    } else {
      x834_27_underwater = false;
    }
    break;
  case kSM_RemoveSplashInhabitant:
    x834_27_underwater = false;
    x835_24_canFirePhazon = false;
    break;
  case kSM_AddPhazonPoolInhabitant:
    x835_30_inPhazonPool = true;
    if (playerState.HasPowerUp(CPlayerState::kIT_PhazonSuit) && isUnmorphed) {
      x835_24_canFirePhazon = true;
    }
    break;
  case kSM_UpdatePhazonPoolInhabitant:
    x835_30_inPhazonPool = true;
    if (playerState.HasPowerUp(CPlayerState::kIT_PhazonSuit) && isUnmorphed) {
      x835_24_canFirePhazon = true;
      x835_25_inPhazonBeam = true;
      CPhazonBeam* phazon;
      if (x833_28_phazonBeamActive) {
        phazon = static_cast< CPhazonBeam* >(x72c_currentBeam);
      } else {
        break;
      }
      if (phazon->IsFiring(mgr)) {
        if (CEntity* ent = TCastToPtr< CEntity >(mgr.ObjectById(sender))) {
          mgr.DeliverScriptMsg(ent, x538_playerId, kSM_Decrement);
        }
      }
    }
    break;
  case kSM_RemovePhazonPoolInhabitant:
    x835_30_inPhazonPool = false;
    x835_24_canFirePhazon = false;
    break;
  case kSM_Damage: {
    bool bigStrike = false;
    bool metroidAttached = false;

    const CEnergyProjectile* proj = TCastToConstPtr< CEnergyProjectile >(mgr.GetObjectById(sender));
    if (proj && (proj->GetAttribField() & CWeapon::kPA_BigStrike) == CWeapon::kPA_BigStrike) {
      x394_damageTimer = proj->GetDamageDuration();
      bigStrike = true;
    } else if (const CPatterned* ai = TCastToConstPtr< CPatterned >(mgr.GetObjectById(sender))) {
      if (ai->IsMakingBigStrike()) {
        x394_damageTimer = ai->GetDamageDuration();
        bigStrike = true;
        const TUniqueId attachedActor = player.GetAttachedActor();
        if (attachedActor != kInvalidUniqueId) {
          metroidAttached = PATTERNED_CAST_TO(CMetroid, const_cast< CEntity* >(mgr.GetObjectById(attachedActor))) != nullptr;
        }
      }
    }

    if (!x834_30_inBigStrike) {
      if (bigStrike) {
        x834_31_gunMotionInFidgetBasePosition = false;
        CancelFiring(mgr);
      }
      TakeDamage(static_cast< const bool& >(bigStrike), !metroidAttached, mgr);
      x834_30_inBigStrike = bigStrike;
    }
    break;
  }
  case kSM_OnFloor:
    if (player.GetControlsFrozen() && !x834_30_inBigStrike) {
      x2f4_fireButtonStates = 0;
      x2ec_lastFireButtonStates = 0;
      CancelFiring(mgr);
      TakeDamage(true, false, mgr);
      x394_damageTimer = 0.75f;
      x834_30_inBigStrike = true;
    }
    break;
  default:
    break;
  }

  x740_grappleArm->AcceptScriptMsg(msg, sender, mgr);
  CPlasmaBeam* plasmaBeam = x758_plasmaBeam.get();
  plasmaBeam->AcceptScriptMsg(msg, sender, mgr);
  CPhazonBeam* phazonBeam = x75c_phazonBeam.get();
  phazonBeam->AcceptScriptMsg(msg, sender, mgr);
  x744_auxWeapon->AcceptScriptMsg(msg, sender, mgr);
}

void CPlayerGun::StopContinuousBeam(CStateManager& mgr, bool stopSfx) {
  if (IsWeaponStateSet(0x10)) {
    ReturnArmAndGunToDefault(mgr, false);
    x744_auxWeapon->StopComboFx(mgr, stopSfx);

    bool doFx = true;
    if (x310_currentBeam != CPlayerState::kBI_Ice) {
      if (x310_currentBeam < CPlayerState::kBI_Ice) {
        if (x310_currentBeam < CPlayerState::kBI_Power) {
          return;
        }
      } else if (x310_currentBeam >= CPlayerState::kBI_Phazon) {
        return;
      }

      if (x310_currentBeam == CPlayerState::kBI_Power && !x833_28_phazonBeamActive) {
        doFx = false;
      }
      if (doFx) {
        x72c_currentBeam->EnableSecondaryFx(stopSfx ? CGunWeapon::kSFT_None
                                                    : CGunWeapon::kSFT_CancelCharge);
      }
    }
  } else if (x833_28_phazonBeamActive) {
    CPhazonBeam* beam = static_cast< CPhazonBeam* >(x72c_currentBeam);
    if (beam->IsFiring(mgr)) {
      beam->StopBeam(mgr, stopSfx);
    }
  } else if (x310_currentBeam == CPlayerState::kBI_Plasma) {
    CPlasmaBeam* beam = static_cast< CPlasmaBeam* >(x72c_currentBeam);
    if (beam->IsFiring(mgr)) {
      beam->StopBeam(mgr, static_cast< const bool >(stopSfx));
    }
  }
}

void CPlayerGun::RenderEnergyDrainEffects(const CStateManager& mgr) const {
  const CEnergyDrainSource* it;
  const CPlayer* const player = TCastToConstPtr< CPlayer >(mgr.GetObjectById(x538_playerId));
  if (player != nullptr) {
    it = player->GetPlayerEnergyDrain().GetEnergyDrainSources().data();
    while (it != player->GetPlayerEnergyDrain().GetEnergyDrainSources().data() +
                     player->GetPlayerEnergyDrain().GetEnergyDrainSources().size()) {
      CMetroidBeta* metroid = PATTERNED_CAST_TO(CMetroidBeta, const_cast< CEntity* >(mgr.GetObjectById(it->GetEnergyDrainSourceId())));
      if (metroid != nullptr) {
        metroid->RenderHitGunEffect();
        return;
      }
      ++it;
    }
  }
}

void CPlayerGun::DoUserAnimEvents(float dt, CStateManager& mgr) {
  const int aid = mgr.GetPlayer()->GetCurrentAreaId().Value();
  const CAnimData& animData = *x72c_currentBeam->GetSolidModelData().GetAnimationData();
  const CGameCamera& camera = mgr.GetCameraManager()->GetCurrentCamera(mgr);
  const CVector3f origin = x3e8_xf.GetTranslation();
  const CVector3f posToCam = camera.GetTranslation() - origin;

  int soundNodeCount = 0;
  const CSoundPOINode* soundNodes = animData.GetSoundPOIList(soundNodeCount);
  if (soundNodeCount > 0) {
    for (int i = 0; i < soundNodeCount; ++i) {
      const CSoundPOINode* soundNode = &soundNodes[i];
      const int charIdx = soundNode->GetCharacterIndex();
      if (soundNode->GetPoiType() != kPT_Sound)
        continue;
      if (charIdx != -1 && charIdx != animData.GetCharacterIndex())
        continue;
      NWeaponTypes::do_sound_event(x670_animSfx, x328_animSfxPitch, false, soundNode->GetSoundId(),
                                   soundNode->GetWeight(), soundNode->GetFlags(),
                                   soundNode->GetFallOff(), soundNode->GetMaxDistance(), 0x14,
                                   CAudioSys::kMaxVolume, posToCam, origin, aid, mgr);
    }
  }

  int intNodeCount = 0;
  const CInt32POINode* intNodes = animData.GetInt32POIList(intNodeCount);
  if (intNodeCount > 0) {
    for (int i = 0; i < intNodeCount; ++i) {
      const CInt32POINode* intNode = &intNodes[i];
      switch (intNode->GetPoiType()) {
      case kPT_UserEvent:
        DoUserAnimEvent(dt, mgr, *intNode, static_cast< EUserEventType >(intNode->GetValue()));
        break;
      case kPT_SoundInt32: {
        const int charIdx = intNode->GetCharacterIndex();
        if (charIdx != -1 && charIdx != animData.GetCharacterIndex())
          break;
        NWeaponTypes::do_sound_event(x670_animSfx, x328_animSfxPitch, false, intNode->GetValue(),
                                     intNode->GetWeight(), intNode->GetFlags(), 0.1f, 150.f, 0x14,
                                     CAudioSys::kMaxVolume, posToCam, origin, aid, mgr);
        break;
      }
      default:
        break;
      }
    }
  }
}

void CPlayerGun::DoUserAnimEvent(float dt, CStateManager& mgr, const CInt32POINode&,
                                 EUserEventType type) {
  switch (type) {
  case kUE_Projectile: {
    if (x32c_chargePhase != kCP_ComboFireDone) {
      return;
    }

    uchar fireSecondary = 0;
    if (x310_currentBeam != CPlayerState::kBI_Wave &&
        x310_currentBeam != CPlayerState::kBI_Plasma) {
      fireSecondary = 1;
    }

    bool doFireSecondary = fireSecondary ? true : (x2ec_lastFireButtonStates & 0x1);
    if (doFireSecondary) {
      FireSecondary(dt, mgr);
    }
    if (!IsWeaponStateSet(0x10)) {
      EnableWeaponState(0x10);
    }
    CancelCharge(mgr, true);
    if (doFireSecondary) {
      x72c_currentBeam->EnableSecondaryFx(CGunWeapon::kSFT_ToCombo);
    }
    break;
  }
  case kUE_Delete:
  case kUE_DamageOn:
  default:
    break;
  }
}

void CPlayerGun::CancelCharge(CStateManager& mgr, bool withEffect) {
  if (withEffect) {
    x32c_chargePhase = kCP_ChargeCooldown;
    x72c_currentBeam->EnableSecondaryFx(CGunWeapon::kSFT_CancelCharge);
  } else {
    x72c_currentBeam->EnableSecondaryFx(CGunWeapon::kSFT_None);
  }

  x834_24_charging = false;
  x348_chargeCooldownTimer = 0.f;
  x72c_currentBeam->ActivateCharge(false, false);
  SetGunLightActive(false, mgr);
}

void CPlayerGun::EnterFreeLook(CStateManager& mgr) {
  if (!x832_30_requestReturnToDefault)
    x73c_gunMotion->PlayPasAnim(SamusGun::kAS_FreeLook, mgr, 0.f, false);

  const int setId = x73c_gunMotion->GetFreeLookSetId();
  x740_grappleArm->EnterFreeLook(x835_25_inPhazonBeam ? 1 : x310_currentBeam, setId, mgr);
}

void CPlayerGun::EnterFidget(CStateManager& mgr) {
  SamusGun::EFidgetType type = x3a4_fidget.GetType();
  int animSet = x3a4_fidget.GetAnimSet();

  if ((x2fc_fidgetAnimBits & 0x1) == 0x1) {
    x73c_gunMotion->EnterFidget(mgr, type, animSet);
    x834_25_gunMotionFidgeting = true;
  } else {
    x834_25_gunMotionFidgeting = false;
  }

  if ((x2fc_fidgetAnimBits & 0x2) == 0x2) {
    x72c_currentBeam->EnterFidget(mgr, type, animSet);
  }

  if ((x2fc_fidgetAnimBits & 0x4) == 0x4) {
    x740_grappleArm->EnterFidget(mgr, type, type != SamusGun::kFT_Minor ? x310_currentBeam : 0,
                                 animSet);
  }

  UnLoadFidget();
  x3a4_fidget.DoneLoading();
}

void CPlayerGun::UpdateLeftArmTransform(const CModelData& modelData, const CStateManager&) {
  CVector3f elbowOffset(-0.9f, -0.4f, 0.4f);
  CTransform4f& auxXf = x740_grappleArm->AuxTransform();

  if (x834_26_animPlaying) {
    auxXf = CTransform4f::Identity();
  } else {
    GetLctrWithShake(auxXf, modelData, rstl::string_l("elbow"), true, false);
  }

  const CVector3f elbowPos = auxXf * elbowOffset;
  auxXf.SetTranslation(elbowPos);
  x740_grappleArm->SetTransform(x3e8_xf);
}

void CPlayerGun::ReturnArmAndGunToDefault(CStateManager& mgr, bool returnToDefault) {
  if (returnToDefault || !x833_31_inFreeLook) {
    x73c_gunMotion->ReturnToDefault(mgr, false);
#ifdef TARGET_PC
    if (!mPortVrFloatWanted)
#endif
    x740_grappleArm->ReturnToDefault(mgr, 0.f, false);
  }
  if (!x834_25_gunMotionFidgeting)
    x72c_currentBeam->ReturnToDefault(mgr);
  x834_25_gunMotionFidgeting = false;
}

void CPlayerGun::UpdateAuxWeapons(float dt, const CTransform4f& targetXf, CStateManager& mgr) {
#ifdef TARGET_PC
  CTransform4f fireXf = GetGunMotionTransform() * x418_beamLocalXf;
  PortShotFromDrawnMuzzle(mgr, fireXf, false);
  const CVector3f firePoint = fireXf.GetTranslation();
#else
  const CVector3f firePoint = GetGunMotionTransform() * x418_beamLocalXf.GetTranslation();
#endif
  const CVector3f camPos = mgr.GetCameraManager()->GetGlobalCameraTranslation(mgr);
  bool done = x744_auxWeapon->UpdateComboFx(dt, kScaleVector, firePoint + camPos, targetXf, mgr);
  if (IsWeaponStateSet(0x10)) {
    if (x310_currentBeam == CPlayerState::kBI_Wave &&
        x744_auxWeapon->HasTarget(mgr) == kInvalidUniqueId) {
#ifdef TARGET_PC
      TUniqueId targetId = PortHomingTargetId(mgr);
      if (targetId == kInvalidUniqueId && !PortShotOffLock(mgr)) {
#else
      TUniqueId targetId = GetTargetId(mgr);
      if (targetId == kInvalidUniqueId) {
#endif
        targetId = mgr.GetPlayer()->GetAimTargetId();
      }
      x744_auxWeapon->SetNewTarget(targetId, mgr);
    }
    if (done == true) {
      return;
    }

    bool comboDone =
        x310_currentBeam == CPlayerState::kBI_Wave || x310_currentBeam == CPlayerState::kBI_Plasma;
    if (comboDone != true) {
      if (x72c_currentBeam->ComboFireOver()) {
        comboDone = true;
      }
    }

    x72c_currentBeam->EnableSecondaryFx(CGunWeapon::kSFT_CancelCharge);
    if (comboDone) {
      x32c_chargePhase = kCP_ChargeDone;
      ReturnArmAndGunToDefault(mgr, false);
      ResetToBeam();
    }
  } else {
    if (x833_28_phazonBeamActive) {
      CPhazonBeam* phazonBeam = static_cast< CPhazonBeam* >(x72c_currentBeam);
      phazonBeam->UpdateBeam(dt, targetXf, x418_beamLocalXf.GetTranslation(), mgr);
    } else if (x310_currentBeam == CPlayerState::kBI_Plasma) {
      CPlasmaBeam* plasmaBeam = static_cast< CPlasmaBeam* >(x72c_currentBeam);
      plasmaBeam->UpdateBeam(dt, targetXf, x418_beamLocalXf.GetTranslation(), mgr);
    }
  }
}

void CPlayerGun::CancelLockOn() {
  if (x832_29_lockedOn) {
    x832_29_lockedOn = false;
    x6a0_motionState.SetState(CMotionState::kMS_CancelLockOn);
    if (x32c_chargePhase == kCP_NotCharging && int(x318_comboAmmoIdx) != 1) {
      PlayAnim(NWeaponTypes::kGAT_BasePosition, false);
    }
  }
}

void CPlayerGun::CreateGunLight(CStateManager& mgr) {
  if (x53c_lightId != kInvalidUniqueId) {
    return;
  }

  x53c_lightId = mgr.AllocateUniqueId();
  const uint lightId = x53c_lightId.Value();
  mgr.AddObject(rs_new CGameLight(
      x53c_lightId, kInvalidAreaId, false, rstl::string_l("GunLite"), x3e8_xf, x538_playerId,
      CLight::BuildDirectional(CVector3f::Forward(), CColor::Black()), lightId, 0, 0.f));
}

void CPlayerGun::DeleteGunLight(CStateManager& mgr) {
  if (x53c_lightId == kInvalidUniqueId) {
    return;
  }

  mgr.DeleteObjectRequest(x53c_lightId);
  x53c_lightId = kInvalidUniqueId;
}

void CPlayerGun::UpdateGunLight(const CTransform4f& xf, CStateManager& mgr) {
  if (x53c_lightId == kInvalidUniqueId) {
    return;
  }
  if (x32c_chargePhase == kCP_NotCharging) {
    return;
  }

  if (CGameLight* light = TCastToPtr< CGameLight >(mgr.ObjectById(x53c_lightId))) {
    if (light->GetActive()) {
      CElementGen* chargeFx = x72c_currentBeam->GetChargeMuzzleFx();
      light->SetTransform(xf);
      light->SetTranslation(xf.GetTranslation());
      if (chargeFx != NULL && chargeFx->SystemHasLight()) {
        CLight genLight = chargeFx->GetLight();
        genLight.SetColor(
            CColor::Lerp(0, genLight.GetColor().GetColor_u32(), x340_chargeBeamFactor));
#ifdef TARGET_PC
        if (chargeFx->PortIsRemastered()) {
          genLight.SetColor(CColor::Black());
        }
#endif
        light->SetLight(genLight);
      }
    }
  }
}

void CPlayerGun::SetGunLightActive(bool active, CStateManager& mgr) {
  if (x53c_lightId == kInvalidUniqueId) {
    return;
  }

  if (CGameLight* light = TCastToPtr< CGameLight >(mgr.ObjectById(x53c_lightId))) {
    light->SetActive(active);
    if (active) {
      if (CElementGen* chargeFx = x72c_currentBeam->GetChargeMuzzleFx()) {
        if (chargeFx->SystemHasLight()) {
          CLight genLight = chargeFx->GetLight();
          genLight.SetColor(CColor::Black());
          light->SetLight(genLight);
        }
      }
    }
  }
}

void CPlayerGun::LoadHandAnimTokens() {
  CAnimData& animData = *x6e0_rightHandModel.AnimationData();
  rstl::set< CPrimitive > prims;
  for (int i = 0; i < 3; ++i) {
    CAnimPlaybackParms parms(i, -1, 1.f, true);
    animData.GetAnimationPrimitives(parms, prims);
  }
  CAnimData::PrimitiveSetToTokenVector(prims, x540_handAnimTokens, true);
}

void CPlayerGun::ProcessPhazonGunMorph(float dt, CStateManager& mgr) {
  if (x835_26_phazonBeamMorphing) {
    if (x835_27_intoPhazonBeam) {
      x39c_phazonMorphT += 15.f * dt;
      if (x39c_phazonMorphT > 1.f) {
        x39c_phazonMorphT = 1.f;
      }
    } else {
      x39c_phazonMorphT -= 2.f * dt;
      if (x39c_phazonMorphT < 0.f) {
        x835_26_phazonBeamMorphing = false;
        x39c_phazonMorphT = 0.f;
      }
    }
  }

  switch (x33c_phazonBeamState) {
  case kPBS_Entering:
    if (x75c_phazonBeam.get() != NULL) {
      x75c_phazonBeam->Update(dt, mgr);
      if (x75c_phazonBeam->IsLoaded()) {
        StartPhazonBeamTransition(true, mgr, *mgr.PlayerState());
        SetPhazonBeamMorph(false);
        x33c_phazonBeamState = kPBS_Active;
        x338_nextState = kNS_SetupBeam;
      }
    }
    break;
  case kPBS_Exiting:
    if (x738_nextBeam != NULL) {
      x738_nextBeam->Update(dt, mgr);
      if (x738_nextBeam->IsLoaded()) {
        x835_25_inPhazonBeam = false;
        StartPhazonBeamTransition(false, mgr, *mgr.PlayerState());
        SetPhazonBeamMorph(false);
        x33c_phazonBeamState = kPBS_Inactive;
        x338_nextState = kNS_SetupBeam;
      }
    }
    break;
  default:
    break;
  }
}

void CPlayerGun::ProcessGunMorph(float dt, CStateManager& mgr) {
  const CGunMorph::EGunState gunState = x678_morph.GetGunState();
  const bool isUnmorphed = mgr.GetPlayer()->GetMorphballTransitionState() == CPlayer::kMS_Unmorphed;
  CPlayerState* playerState = mgr.PlayerState();

  switch (gunState) {
  case CGunMorph::kGS_InWipeDone:
    if (x310_currentBeam != x314_nextBeam && x734_loadingBeam != NULL) {
#ifdef TARGET_PC
      x734_loadingBeam->Touch(mgr);
      {
        static const CGunWeapon* sWaitBeam = nullptr;
        static float sWait = 0.f;
        if (sWaitBeam != x734_loadingBeam) {
          sWaitBeam = x734_loadingBeam;
          sWait = 0.f;
        }
        sWait += dt;
        if (sWait >= 2.f && !x734_loadingBeam->IsLoaded()) {
          PortLog::Write("[vr] beam change: beam %d still loading after %.1f s (state 0x%04x, combo %s): loading it "
                         "again\n",
                         int(x314_nextBeam), sWait, x734_loadingBeam->PortLoadState(),
                         x744_auxWeapon->IsLoaded() ? "loaded" : "LOADING");
          x734_loadingBeam->Unload(mgr);
          x734_loadingBeam->Load(mgr, false);
          x744_auxWeapon->Load(x314_nextBeam, mgr);
          sWait = 0.f;
        }
      }
#else
      if (!isUnmorphed) {
        x734_loadingBeam->Touch(mgr);
      }
#endif
      if (x734_loadingBeam->IsLoaded() && x744_auxWeapon->IsLoaded()) {
        x730_outgoingBeam = x734_loadingBeam != x72c_currentBeam ? x72c_currentBeam : NULL;
        x734_loadingBeam = NULL;
        x310_currentBeam = x314_nextBeam;
        x320_currentAuxBeam = x314_nextBeam;
        x833_30_canShowAuxMuzzleEffect = true;
        x72c_currentBeam = x760_selectableBeams[x314_nextBeam];
        x738_nextBeam = x72c_currentBeam;
        x678_morph.SetWeaponChanged();
        playerState->SetCurrentBeam(x314_nextBeam);
      }
    }
    break;
  case CGunMorph::kGS_InWipe:
  case CGunMorph::kGS_OutWipe:
#ifdef TARGET_PC
    if (x774_holoTransitionGen->PortIsRemastered()) {
      x774_holoTransitionGen->SetGlobalScale(gunState == CGunMorph::kGS_InWipe
                                                 ? CVector3f(3.f, 3.f, 3.f)
                                                 : kScaleVector);
      x774_holoTransitionGen->SetGlobalTranslation(CVector3f(
          0.f, x678_morph.GetYLerp() - 0.4f * (1.f - x678_morph.GetTransitionFactor()), 0.f));
    } else
#endif
    {
      x774_holoTransitionGen->SetGlobalScale(kScaleVector);
      x774_holoTransitionGen->SetGlobalTranslation(CVector3f(0.f, x678_morph.GetYLerp(), 0.f));
    }
    x774_holoTransitionGen->Update(dt);
    break;
  default:
    break;
  }

  switch (x678_morph.Update(0.2f, 1.292392f, dt)) {
  case CGunMorph::kME_InWipeDone:
    CSfxManager::SfxStart(SFXwpn_morph_in_wipe_done, 0x7f, 0x40, true, CSfxManager::kMaxPriority,
                          false, CSfxManager::kAllAreas);
    break;
  case CGunMorph::kME_OutWipeDone:
    if (x730_outgoingBeam != NULL) {
      if (x730_outgoingBeam != x72c_currentBeam) {
        x730_outgoingBeam->Unload(mgr);
        x730_outgoingBeam = NULL;
      }
    }
    if (isUnmorphed) {
      const ushort* const intoBeamSounds = mIntoBeamSound;
      const short pan = 0x4a;
      NWeaponTypes::play_sfx(intoBeamSounds[x310_currentBeam], x834_27_underwater, false, pan);
    }
    x72c_currentBeam->x1bc_rainSplashGenerator = x748_rainSplashGenerator.get();
    x72c_currentBeam->EnableFx(true);
    PlayAnim(NWeaponTypes::kGAT_ToBeam, false);
    if (x833_31_inFreeLook) {
      EnterFreeLook(mgr);
    } else if (x832_30_requestReturnToDefault) {
      ReturnArmAndGunToDefault(mgr, false);
    }
    if (x834_28_requestImmediateRecharge || (x2ec_lastFireButtonStates & 0x1) != 0) {
#ifdef TARGET_PC
      if (playerState->GetCurrentVisor() != CPlayerState::kPV_Scan || PortDebug::ScanShoot()) {
#else
      if (playerState->GetCurrentVisor() != CPlayerState::kPV_Scan) {
#endif
        x32c_chargePhase = kCP_ChargeRequested;
#ifdef TARGET_PC
        PortStartRapidCharge();
#endif
      }
      x834_28_requestImmediateRecharge = false;
    }
    x832_30_requestReturnToDefault = false;
    x338_nextState = kNS_SetupBeam;
    break;
  default:
    break;
  }
}

void CPlayerGun::AsyncLoadFidget(CStateManager& mgr) {
  SamusGun::EFidgetType type = x3a4_fidget.GetType();
  int animSet = x3a4_fidget.GetAnimSet();
  SamusGun::EFidgetType beamType = type;
  bool beamOnly = x3a4_fidget.GetState() == CFidget::kS_HolsterBeam;

  SetFidgetAnimBits(animSet, beamOnly);

  if ((x2fc_fidgetAnimBits & 0x1) == 0x1) {
    x73c_gunMotion->GunController().LoadFidgetAnimAsync(mgr, type, x310_currentBeam, animSet);
  }

  if ((x2fc_fidgetAnimBits & 0x2) == 0x2) {
    x72c_currentBeam->AsyncLoadFidget(mgr, beamOnly ? SamusGun::kFT_Minor : beamType, animSet);
    x832_31_inRestPose = false;
  }

  if ((x2fc_fidgetAnimBits & 0x4) == 0x4) {
    if (CGunController* gc = x740_grappleArm->GunController()) {
      gc->LoadFidgetAnimAsync(mgr, type, type != SamusGun::kFT_Minor ? x310_currentBeam : 0,
                              animSet);
    }
  }
}

void CPlayerGun::UnLoadFidget() {
  if ((x2fc_fidgetAnimBits & 0x1) == 0x1)
    x73c_gunMotion->GunController().UnLoadFidget();
  if ((x2fc_fidgetAnimBits & 0x2) == 0x2)
    x72c_currentBeam->UnLoadFidget();
  if ((x2fc_fidgetAnimBits & 0x4) == 0x4)
    if (CGunController* gc = x740_grappleArm->GunController())
      gc->UnLoadFidget();
  x2fc_fidgetAnimBits = 0;
}

bool CPlayerGun::IsFidgetLoaded() {
  uint loadFlags = 0;
  if ((x2fc_fidgetAnimBits & 0x1) == 0x1 && x73c_gunMotion->GunController().IsFidgetLoaded()) {
    loadFlags |= 0x1;
  }
  if ((x2fc_fidgetAnimBits & 0x2) == 0x2 && x72c_currentBeam->IsFidgetLoaded()) {
    loadFlags |= 0x2;
  }
  if ((x2fc_fidgetAnimBits & 0x4) == 0x4) {
    if (CGunController* gc = x740_grappleArm->GunController()) {
      if (gc->IsFidgetLoaded()) {
        loadFlags |= 0x4;
      }
    }
  }
  return loadFlags == x2fc_fidgetAnimBits;
}

void CPlayerGun::SetFidgetAnimBits(int animSet, bool beamOnly) {
  x2fc_fidgetAnimBits = 0;
  if (beamOnly) {
    x2fc_fidgetAnimBits = 2;
    return;
  }

  switch (x3a4_fidget.GetType()) {
  case SamusGun::kFT_Minor:
    x2fc_fidgetAnimBits = 1;
    if (animSet <= 0) {
      return;
    }
    if (animSet >= 2) {
      return;
    }
    x2fc_fidgetAnimBits |= 4;
    return;
  case SamusGun::kFT_Major:
    if (animSet >= 6 || animSet < 4) {
      x2fc_fidgetAnimBits = 2;
    } else {
      x2fc_fidgetAnimBits = 1;
    }
    x2fc_fidgetAnimBits |= 4;
    return;
  default:
    return;
  }
}

void CPlayerGun::AsyncLoadSuit(CStateManager& mgr) {
  x72c_currentBeam->AsyncLoadSuitArm(mgr);
  x740_grappleArm->AsyncLoadSuit(mgr);
}

void CPlayerGun::ReturnToRestPose() {
  if (x832_31_inRestPose == true) {
    return;
  }

  if (IsWeaponStateSet(0x1)) {
    PlayAnim(NWeaponTypes::kGAT_BasePosition, false);
  } else if (IsWeaponStateSet(0x4)) {
    PlayAnim(NWeaponTypes::kGAT_ToMissile, false);
  }

  x832_31_inRestPose = true;
}

TUniqueId CPlayerGun::DropPowerBomb(CStateManager& mgr) const {
  const CDamageInfo dInfo = mgr.GetPlayer()->GetDeathTime() <= 0.f
                                ? gpTweakPlayerGun->x8c_powerBomb
                                : CDamageInfo(CWeaponMode::PowerBomb(), 0.f, 0.f, 0.f);
  const float ballHalfExtent = gpTweakPlayer->GetPlayerBallHalfExtent();

  TUniqueId uid = mgr.AllocateUniqueId();
  float zero = 0.f;
  const bool remastered = x784_bombEffects[1].size() > 2;
  if (remastered) {
    const CTransform4f bombXf = CTransform4f::Translate(
        mgr.GetPlayer()->GetTranslation() + CVector3f(zero, zero, ballHalfExtent));
    CExplosion* secondary = rs_new CExplosion(
        x784_bombEffects[1][2], mgr.AllocateUniqueId(), true,
        CEntityInfo(kInvalidAreaId, CEntity::NullConnectionList), rstl::string_l("PBSecondaryVFX"), bombXf,
        0, CVector3f(1.f, 1.f, 1.f), CColor::White());
    mgr.AddObject(secondary);
  }
  CPowerBomb* pBomb =
      rs_new CPowerBomb(x784_bombEffects[1][0], uid, kInvalidAreaId, x538_playerId,
                        CTransform4f::Translate(mgr.GetPlayer()->GetTranslation() +
                                                CVector3f(zero, zero, ballHalfExtent)),
                        dInfo);
  if (remastered) {
    pBomb->SetRemasteredFilter();
  }
  mgr.AddObject(*pBomb);
  return uid;
}

void CPlayerGun::SetPhazonBeamFeedback(bool active) {
  const bool fadeOut = !active;
  CSamusHud::DisplayHudMemo(rstl::wstring_l(gpStringTable->GetString(21)),
                            CHUDMemoParms(5.f, true, fadeOut, false));

  if (CSfxManager::IsPlaying(x2e8_phazonBeamSfx)) {
    CSfxManager::SfxStop(x2e8_phazonBeamSfx);
  }

  x2e8_phazonBeamSfx.Clear();
  if (active) {
    x2e8_phazonBeamSfx =
        NWeaponTypes::play_sfx(SFXsam_a_phazup_lp_00, x834_27_underwater, false, 0x4a);
  }
}

#if VERSION >= VERSION_GM8P_00
void CPlayerGun::SetBeam(CPlayerState::EItemType item, CStateManager& mgr) {
  CPlayerState::EBeamId beam = CPlayerState::kBI_Power;
  switch (item) {
  case CPlayerState::kIT_IceBeam:
    beam = CPlayerState::kBI_Ice;
    break;
  case CPlayerState::kIT_WaveBeam:
    beam = CPlayerState::kBI_Wave;
    break;
  case CPlayerState::kIT_PlasmaBeam:
    beam = CPlayerState::kBI_Plasma;
    break;
  }

  if (mgr.GetPlayerState()->HasPowerUp(item) && beam != x310_currentBeam) {
    x72c_currentBeam->Unload(mgr);
    mgr.PlayerState()->SetCurrentBeam(beam);
    x678_morph =
        CGunMorph(gpTweakPlayerGun->GetGunTransformTime(), gpTweakPlayerGun->GetHoloHoldTime());
    LoadBeam(beam, mgr);
  }
}

void CPlayerGun::LoadBeam(CPlayerState::EBeamId beamId, CStateManager& mgr) {
  const CPlayerState::EBeamId& beam = beamId;
  x310_currentBeam = x314_nextBeam = x320_currentAuxBeam = mCurrentBeamId[beam];
  x72c_currentBeam = x760_selectableBeams[beam];
  x738_nextBeam = x72c_currentBeam;
  x338_nextState = kNS_StatusQuo;
  x72c_currentBeam->Load(mgr, true);
  x72c_currentBeam->x1bc_rainSplashGenerator = x748_rainSplashGenerator.get();
  x744_auxWeapon->Load(beam, mgr);
  DisableWeaponState(0x8);
  ResetToBeam();
}
#endif
