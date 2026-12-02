#include "port_third_person_body.h"
#include "port_cannon_anim.h"
#include "port_samus_hand.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "port_dread_samus_mod.h"
#include "port_log.h"
#include "port_shell.h"
#include "port_third_person.h"

#include "Kyoto/Animation/CAnimTreeNode.hpp"
#include "Kyoto/Animation/CCharLayoutInfo.hpp"
#include "Kyoto/CResFactory.hpp"
#include "Kyoto/CSimplePool.hpp"
#include "Kyoto/Math/CQuaternion.hpp"
#include "Kyoto/Math/CRelAngle.hpp"
#include "MetroidPrime/TCastTo.hpp"
#include "Kyoto/Graphics/CModel.hpp"
#include "Kyoto/Graphics/CCubeModel.hpp"
#include "Kyoto/Math/CTransform4f.hpp"
#include "Kyoto/Math/CMath.hpp"
#include "Kyoto/Math/CVector3f.hpp"
#include "Kyoto/Graphics/CGraphics.hpp"
#include "MetaRender/CCubeRenderer.hpp"
#include "MetroidPrime/Cameras/CCameraManager.hpp"
#include "MetroidPrime/Cameras/CGameCamera.hpp"
#include "MetroidPrime/Player/CGrappleArm.hpp"
#include "MetroidPrime/Player/CPlayerGun.hpp"
#include "MetroidPrime/CActorLights.hpp"
#include "MetroidPrime/CAnimData.hpp"
#include "MetroidPrime/CAnimPlaybackParms.hpp"
#include "MetroidPrime/CAnimRes.hpp"
#include "MetroidPrime/CModelData.hpp"
#include "MetroidPrime/CStateManager.hpp"
#include "MetroidPrime/Factories/CCharacterFactory.hpp"
#include "MetroidPrime/Factories/CCharacterFactoryBuilder.hpp"
#include "MetroidPrime/Player/CPlayer.hpp"
#include "MetroidPrime/Player/CPlayerState.hpp"
#include "MetroidPrime/Tweaks/CTweakPlayerRes.hpp"
#include "MetroidPrime/Weapons/WeaponCommon.hpp"
#include "port_freecam.h"
#include "Kyoto/Graphics/CGX.hpp"
#include "Kyoto/Animation/CSkinRules.hpp"
#include "Kyoto/Animation/CSkinnedModel.hpp"
#include "MetroidPrime/CRainSplashGenerator.hpp"
#include "samus_kick_stomp.h"
#include "samus_run_cycle.h"
#include "port_samus_grip_data.inc"

#include <dolphin/gx.h>

#include <memory>
#include <utility>
#include <vector>

namespace PortThirdPersonBody {
namespace {

constexpr uint32_t kAncsCandidates[] = {0xC2E1F513, 0x1413466E, 0x27550808,
                                        0x0C6B791C, 0x58673D8D, 0xC2BF3133};
constexpr int kPhazonChar = 3;
constexpr float kBodyScale = 1.799f;

struct ClipNames {
  const char* a;
  const char* b;
};
constexpr ClipNames kIdle{"B_rready_samus", "B_ready_samus"};
constexpr ClipNames kStop{"B_intorreadyfromwalk_samus", "B_rready_samus"};
enum LocoSlot { kWalkBack, kSlowWalk, kWalk, kSlowRun, kFastRun, kLocoSlots };
constexpr float kLegTurnSpeed = 8.f;
constexpr ClipNames kLoco[kLocoSlots] = {{"Phazon_Struggle_walkback", nullptr},
                                         {"B_slowwalk_samus", "B_walk_samus"},
                                         {"B_walk_samus", "B_slowwalk_samus"},
                                         {"B_slowrunloop_samus", "B_walk_samus"},
                                         {"Thardus_fastrun_samus", nullptr}};
constexpr float kLocoDir[kLocoSlots] = {-1.f, 1.f, 1.f, 1.f, 1.f};
constexpr int kLeadSamples = 16;
constexpr int kStopSamples = 32;
constexpr LocoSlot kForwardTiers[] = {kSlowWalk, kWalk, kSlowRun, kFastRun};
constexpr LocoSlot kBackTiers[] = {kWalkBack};
struct OneShot {
  const char* name;
  float from;
  float to;
};
constexpr OneShot kJump{"01_Intro_Hanger_runandjump_samus", 0.66f, 0.7f};
constexpr OneShot kFall{"01_Intro_Hanger_landintoship_samus", 0.03f, 0.04f};
constexpr OneShot kLand{"01_Intro_Hanger_landintoship_samus", 0.05f, 0.3f};
constexpr OneShot kFlinch{"Omega_Intro_Samus_01_flinch", 0.2f, 0.36f};
constexpr OneShot kScan{"Scan_Cine_forward", 0.03f, 0.03f};
constexpr const char* kTurn = "B_180turn_samus";
constexpr int kTurnSamples = 32;
constexpr float kTurnRate = 0.5f;
constexpr float kFlinchDamage = 10.f;
constexpr float kFlinchIn = 0.1f;
constexpr float kFlinchOut = 0.3f;
constexpr const char* kReady = "B_ready_samus";
constexpr float kAimHold = 0.999f;
constexpr const char* kAimNames[9][2] = {
    {"B_aimr45downl_samus", nullptr}, {"B_aimr45downl_samus", "B_aimr45downr_samus"},
    {"B_aimr45downr_samus", nullptr}, {kReady, nullptr},
    {kReady, nullptr},                {"B_aimrright_samus", nullptr},
    {"B_aimr45upl_samus", nullptr},   {"B_aimr45upc_samus", nullptr},
    {"B_aimr45upr_samus", nullptr}};
constexpr int kSegs = 128;
struct Pose {
  CQuaternion rot[kSegs];
  CVector3f off[kSegs];
};
struct AimCell {
  int clip[2];
  float weight[2];
};
constexpr uint32_t kSkeletonSets[] = {
    0xC2E1F513, 0x1413466E, 0x7FE82575, 0xBD389167, 0xA7C039CB, 0x863C1B6A, 0xBAD39B59,
    0xF7EF3A25, 0x58673D8D, 0x4082E602, 0x27550808, 0x2170BFFC, 0x3B448D15, 0xFD49BDDE,
    0x0FA35B51, 0xD31EFEFE, 0x0C6B791C, 0xC8943F0F, 0xA64B8017, 0xDF9B8A9B, 0x62F4E61D};
struct Clip {
  CAnimData* data = nullptr;
  int index = -1;
  bool Valid() const { return data != nullptr && index >= 0; }
  bool operator==(const Clip& o) const { return data == o.data && index == o.index; }
};

struct State {
  int wantChar = -1;
  int loadedChar = -1;
  uint32_t ancs = 0;
  std::unique_ptr<TCachedToken<CModel>> suitModel;
  std::unique_ptr<TToken<CSkinRules>> suitSkin;
  std::unique_ptr<CModelData> body;
  rstl::vector<CSegId> segs;
  bool posed[kSegs] = {};
  bool upper[kSegs] = {};
  bool freeArm[kSegs] = {};
  CSegId hips = CSegId::Invalid();
  float hipsHeight = 0.f;
  CSegId spine = CSegId::Invalid();
  int idle = -1;
  int ready = -1;
  int stop = -1;
  Clip loco[kLocoSlots];
  float locoSpeed[kLocoSlots] = {};
  float locoStride[kLocoSlots] = {};
  float locoPeak[kLocoSlots] = {};
  float locoLead[kLocoSlots][kLeadSamples] = {};
  float stopLead[kStopSamples] = {};
  float stopStart = 0.f;
  Clip jump, fall, land, flinch, scan, turn;
  float turnYaw[kTurnSamples + 1] = {};
  bool haveYaw = false;
  float lastYaw = 0.f, turned = 0.f, turnWeight = 0.f;
  AimCell aim[9] = {};
  bool aimLayer = false;
  float aimYaw[9] = {};
  float aimPitch[9] = {};
  float gridLeft = 0.f, gridRight = 0.f, gridDown = 0.f, gridUp = 0.f;
  Stance stance = Stance::Idle;
  float stanceWeight[int(Stance::Count)] = {1.f};
  float locoWeight[kLocoSlots] = {};
  float stride = 0.f;
  bool legsBack = false;
  CSegId leg[2][4] = {{CSegId::Invalid(), CSegId::Invalid(), CSegId::Invalid(), CSegId::Invalid()},
                      {CSegId::Invalid(), CSegId::Invalid(), CSegId::Invalid(), CSegId::Invalid()}};
  bool legs = false;
  bool underRightHip[kSegs] = {};
  float thigh[2] = {}, shin[2] = {};
  CVector3f restAnkle[2] = {CVector3f::Zero(), CVector3f::Zero()};
  CVector3f restBall[2] = {CVector3f::Zero(), CVector3f::Zero()};
  float backLoop = 0.f;
  float backDuty = kBackDuty;
  float backWeight = 0.f;
  float backCrouch = 0.f;
  float stepAngle = 3.14159265f;
  float legYaw = 0.f;
  float clock = 0.f;
  float stanceTime[int(Stance::Count)] = {};
  float airTime = 0.f;
  float slowTime = 0.f;
  float brakeTime = 0.f;
  float lastSpeed = 0.f;
  bool haveLast = false;
  CVector3f lastPos = CVector3f::Zero(), lastPlatformPos = CVector3f::Zero();
  CVector3f lastVelocity = CVector3f::Zero();
  TUniqueId lastPlatform = kInvalidUniqueId;
  struct Change {
    float clock;
    Stance to;
    float fwd, side, rise;
  };
  Change changes[8] = {};
  int changeCount = 0;
  float flinchTime = -1.f;
  float scanWeight = 0.f;
  float gunUp = 0.f;
  float gridU = 0.f, gridV = 0.f, gridSpeedU = 0.f, gridSpeedV = 0.f;
  float armTurn = 0.f, armMiss = 0.f;
  float poseYaw = 0.f, posePitch = 0.f, aimYawNow = 0.f, aimPitchNow = 0.f;
  CVector3f pivot = CVector3f::Zero();
  bool animating = false;
  bool legOnly = false;
  std::vector<std::pair<uint32_t, std::unique_ptr<CModelData>>> sets;
  bool allSets = false;
  std::string setNotes;
  Clip pinned;
  float pinPhase = 0.f;
  float pinYaw = 0.f;
  CSegId shoulder = CSegId::Invalid();
  CSegId gunSeg = CSegId::Invalid();
  CSegId muzzleSeg = CSegId::Invalid();
  CQuaternion shoulderPose = CQuaternion::NoRotation();
  bool advanced = false;
  bool haveAim = false;
  CVector3f aimPoint = CVector3f::Zero();
  float aimWeight = 0.f;
  CSegId reachShoulder = CSegId::Invalid();
  CSegId reachElbow = CSegId::Invalid();
  CSegId reachHand = CSegId::Invalid();
  CQuaternion reachShoulderPose = CQuaternion::NoRotation();
  CQuaternion reachElbowPose = CQuaternion::NoRotation();
  CVector3f reachPoint = CVector3f::Zero();
  float reachWeight = 0.f;
  rstl::optional_object<TCachedToken<CTexture>> phazonTex;
  float phazonAngle = 0.f;
  int beam = -1;
  std::unique_ptr<TToken<CModel>> beamModel;
  std::unique_ptr<CModelData> beamData;
  CTransform4f muzzle = CTransform4f::Identity();
  bool muzzleDrawn = false;
};
State s;
BackWalk sBackWalk = BackWalk::Procedural;

int CharIdx(const CStateManager& mgr) {
  const CPlayerState::EPlayerSuit suit = mgr.GetPlayerState()->GetCurrentSuitRaw();
  int charIdx = suit;
  if (mgr.GetPlayerState()->GetIsFusionEnabled()) {
    switch (suit) {
    case CPlayerState::kPS_Power:
      charIdx = 4;
      break;
    case CPlayerState::kPS_Varia:
      charIdx = 7;
      break;
    case CPlayerState::kPS_Gravity:
      charIdx = 6;
      break;
    case CPlayerState::kPS_Phazon:
      charIdx = 8;
      break;
    default:
      break;
    }
  }
  return charIdx;
}

void VrForgetBody();

void Drop() {
  VrForgetBody();
  s.suitModel.reset();
  s.suitSkin.reset();
  s.pinned = Clip();
  s.sets.clear();
  s.allSets = false;
  s.setNotes.clear();
  s.body.reset();
  s.beamData.reset();
  s.beamModel.reset();
  s.phazonTex = rstl::optional_object_null();
  s.wantChar = s.loadedChar = s.beam = -1;
  s.ancs = 0;
  s.animating = false;
  s.haveLast = false;
}

uint32_t PickAncs() {
  for (uint32_t id : kAncsCandidates) {
    if (gpSimplePool->HasObject(SObjectTag('ANCS', id))) {
      return id;
    }
  }
  return 0;
}

void StartLoad(int charIdx) {
  Drop();
  s.wantChar = charIdx;
  s.ancs = PickAncs();
  if (s.ancs == 0) {
    return;
  }
  const CAnimRes res(s.ancs, charIdx, CVector3f(kBodyScale, kBodyScale, kBodyScale), 0, true);
  TLockedToken<CCharacterFactory> factory = gpCharacterFactoryBuilder->GetFactory(res);
  const CCharacterInfo& info = factory->GetCharInfo(charIdx);
  s.suitModel.reset(
      new TCachedToken<CModel>(gpSimplePool->GetObj(SObjectTag('CMDL', info.GetModelId()))));
  s.suitModel->Lock();
  s.suitSkin.reset(
      new TToken<CSkinRules>(gpSimplePool->GetObj(SObjectTag('CSKR', info.GetSkinRulesId()))));
  s.suitSkin->Lock();
  if (charIdx == kPhazonChar) {
    s.phazonTex = TCachedToken<CTexture>(gpSimplePool->GetObj("PhazonIndirectTexture"));
    s.phazonTex->Lock();
  }
  s.loadedChar = charIdx;
}

int Find(const CAnimData& data, const ClipNames& n) {
  int i = data.GetCharacterInfo().GetAnimationIndex(rstl::string_l(n.a));
  if (i < 0) {
    i = data.GetCharacterInfo().GetAnimationIndex(rstl::string_l(n.b));
  }
  return i;
}

bool IsAncestor(const CCharLayoutInfo& layout, CSegId ancestor, CSegId seg) {
  for (int depth = 0; depth < 64 && layout.ContainsSegment(seg); ++depth) {
    seg = layout.GetOriginalParent(seg);
    if (seg == ancestor) {
      return true;
    }
  }
  return false;
}

constexpr int kLayoutSegs = 100;
void SubtreeTable(const CCharLayoutInfo& layout, CSegId root, bool out[kSegs]) {
  for (int i = 0; i < kSegs; ++i) {
    out[i] = i < kLayoutSegs && root != CSegId::Invalid() && IsAncestor(layout, root, CSegId(i));
  }
}

void FindAimBones(const CAnimData& data) {
  const CCharLayoutInfo& layout = *data.GetCharLayoutInfo();
  s.shoulder = CSegId::Invalid();
  s.gunSeg = layout.GetSegIdFromString(rstl::string_l("GUN_LCTR"));
  s.muzzleSeg = layout.GetSegIdFromString(rstl::string_l("Charge_LCTR"));
  if (s.gunSeg == CSegId::Invalid() || s.muzzleSeg == CSegId::Invalid()) {
    return;
  }
  for (const char* name : {"R_shoulder", "L_shoulder"}) {
    const CSegId seg = layout.GetSegIdFromString(rstl::string_l(name));
    if (seg != CSegId::Invalid() && IsAncestor(layout, seg, s.gunSeg) &&
        IsAncestor(layout, seg, s.muzzleSeg)) {
      s.shoulder = seg;
      return;
    }
  }
}

void FindReachBones(const CAnimData& data) {
  const CCharLayoutInfo& layout = *data.GetCharLayoutInfo();
  s.reachShoulder = layout.GetSegIdFromString(rstl::string_l("L_shoulder"));
  s.reachElbow = layout.GetSegIdFromString(rstl::string_l("L_elbow"));
  s.reachHand = layout.GetSegIdFromString(rstl::string_l("L_middle_1"));
  if (s.reachShoulder == CSegId::Invalid() || s.reachElbow == CSegId::Invalid() ||
      s.reachHand == CSegId::Invalid() || s.reachShoulder == s.shoulder ||
      !IsAncestor(layout, s.reachShoulder, s.reachElbow) || !IsAncestor(layout, s.reachElbow, s.reachHand)) {
    s.reachShoulder = CSegId::Invalid();
  }
}

void TurnSeg(CHierarchyPoseBuilder& pb, const CCharLayoutInfo& layout, CSegId seg, const CQuaternion& pose,
             const CQuaternion& turn) {
  CQuaternion parentRot = CQuaternion::NoRotation();
  for (CSegId p = layout.GetOriginalParent(seg); p != CSegId::Character(); p = layout.GetOriginalParent(p)) {
    parentRot = pb.GetSegRotation(p) * parentRot;
  }
  pb.Insert(seg, parentRot.BuildInverted() * turn * parentRot * pose);
}

CVector3f BoreTip(const CTransform4f& gun, const CVector3f& charge, float scale) {
  if (PortDreadSamus::ReplacesWithDread(PortDreadSamus::CutsceneBody(s.loadedChar))) {
    return charge;
  }
  const float reach =
      s.beamData ? s.beamData->GetBounds().GetMaxPoint().GetX() * scale : gun.TransposeMultiply(charge).GetX();
  return gun * CVector3f(reach, 0.f, 0.f);
}

void AimArm(const CStateManager& mgr, CAnimData& data) {
  if (s.shoulder == CSegId::Invalid()) {
    return;
  }
  CHierarchyPoseBuilder& pb = data.PoseBuilder();
  if (s.advanced) {
    s.shoulderPose = pb.GetSegRotation(s.shoulder);
    s.advanced = false;
  }
  pb.Insert(s.shoulder, s.shoulderPose);
  data.SetPoseBuilderValid(false);
  if (s.aimWeight <= 0.f) {
    return;
  }
  const CPlayer& player = *mgr.GetPlayer();
  CTransform4f bodyXf = player.GetTransform();
  CVector3f origin = bodyXf.GetTranslation();
  origin.SetZ(player.GetBoundingBox().GetMinPoint().GetZ());
  bodyXf.SetTranslation(origin);
  const CVector3f target = bodyXf.TransposeMultiply(s.aimPoint) * (1.f / kBodyScale);

  const auto position = [&pb](CSegId seg) {
    CTransform4f xf = CTransform4f::Identity();
    pb.BuildTransform(seg, xf);
    return xf.GetTranslation();
  };
  const auto tip = [&pb, &position] {
    CTransform4f xf = CTransform4f::Identity();
    pb.BuildTransform(s.gunSeg, xf);
    return BoreTip(xf, position(s.muzzleSeg), 1.f / kBodyScale);
  };
  const CVector3f pivot = position(s.shoulder);
  const CVector3f gun = position(s.gunSeg) - pivot;
  const CVector3f muzzle = tip() - pivot;
  if (!(muzzle - gun).CanBeNormalized() || (target - pivot).Magnitude() < 1.f) {
    return;
  }
  CQuaternion turn = CQuaternion::NoRotation();
  for (int i = 0; i < 3; ++i) {
    const CVector3f axis = turn.Transform(muzzle - gun).AsNormalized();
    const CVector3f want = target - (pivot + turn.Transform(muzzle));
    if (!want.CanBeNormalized()) {
      return;
    }
    turn = CQuaternion::ShortestRotationArc(axis, want.AsNormalized()) * turn;
  }
  const float angle = 2.f * std::acos(std::min(std::fabs(turn.GetScalar()), 1.f));
  s.armTurn = angle;
  float weight = s.aimWeight;
  if (angle > kAimMaxRadians) {
    weight *= kAimMaxRadians / angle;
  }
  turn = CQuaternion::Slerp(CQuaternion::NoRotation(), turn, weight);
  const CCharLayoutInfo& layout = *data.GetCharLayoutInfo();
  CQuaternion parentRot = CQuaternion::NoRotation();
  for (CSegId seg = layout.GetOriginalParent(s.shoulder); seg != CSegId::Character();
       seg = layout.GetOriginalParent(seg)) {
    parentRot = pb.GetSegRotation(seg) * parentRot;
  }
  pb.Insert(s.shoulder, parentRot.BuildInverted() * turn * parentRot * s.shoulderPose);
  const CVector3f line = tip() - position(s.gunSeg);
  const CVector3f rest = target - tip();
  s.armMiss = line.CanBeNormalized() && rest.CanBeNormalized()
                  ? std::acos(std::clamp(CVector3f::Dot(line.AsNormalized(), rest.AsNormalized()), -1.f, 1.f))
                  : 0.f;
}

void ReachArm(const CStateManager& mgr, CAnimData& data, bool fresh) {
  if (s.reachShoulder == CSegId::Invalid()) {
    return;
  }
  CHierarchyPoseBuilder& pb = data.PoseBuilder();
  if (fresh) {
    s.reachShoulderPose = pb.GetSegRotation(s.reachShoulder);
    s.reachElbowPose = pb.GetSegRotation(s.reachElbow);
  }
  pb.Insert(s.reachShoulder, s.reachShoulderPose);
  pb.Insert(s.reachElbow, s.reachElbowPose);
  data.SetPoseBuilderValid(false);
  if (s.reachWeight <= 0.f) {
    return;
  }
  const CPlayer& player = *mgr.GetPlayer();
  CTransform4f bodyXf = player.GetTransform();
  CVector3f origin = bodyXf.GetTranslation();
  origin.SetZ(player.GetBoundingBox().GetMinPoint().GetZ());
  bodyXf.SetTranslation(origin);
  const CVector3f target = bodyXf.TransposeMultiply(s.reachPoint) * (1.f / kBodyScale);
  const auto position = [&pb](CSegId seg) {
    CTransform4f xf = CTransform4f::Identity();
    pb.BuildTransform(seg, xf);
    return xf.GetTranslation();
  };
  const CCharLayoutInfo& layout = *data.GetCharLayoutInfo();
  const CVector3f shoulder = position(s.reachShoulder);
  const CVector3f elbow = position(s.reachElbow);
  const CVector3f hand = position(s.reachHand);
  const CVector3f upper = elbow - shoulder;
  const CVector3f fore = hand - elbow;
  const CVector3f line = target - shoulder;
  if (!upper.CanBeNormalized() || !fore.CanBeNormalized() || !line.CanBeNormalized()) {
    return;
  }
  const float l1 = upper.Magnitude();
  const float l2 = fore.Magnitude();
  const CVector3f dir = line.AsNormalized();
  const float reach = std::min(kReachStraight * (l1 + l2), line.Magnitude());
  const float along = (l1 * l1 - l2 * l2 + reach * reach) / (2.f * reach);
  const float out = std::sqrt(std::max(l1 * l1 - along * along, 0.f));
  const CVector3f hint(shoulder.GetX() < 0.f ? -kReachElbowOut : kReachElbowOut, 0.f, -1.f);
  CVector3f pole = hint - dir * CVector3f::Dot(hint, dir);
  if (!pole.CanBeNormalized()) {
    pole = CVector3f(shoulder.GetX() < 0.f ? -1.f : 1.f, 0.f, 0.f);
  }
  pole = pole.AsNormalized();
  const CVector3f wantElbow = shoulder + dir * along + pole * out;
  const CVector3f wantHand = shoulder + dir * reach;
  const CVector3f wantUpper = (wantElbow - shoulder).AsNormalized();
  CQuaternion turn = CQuaternion::ShortestRotationArc(upper.AsNormalized(), wantUpper);
  const CVector3f bend = turn.Transform(fore);
  const CVector3f bendSide = bend - wantUpper * CVector3f::Dot(bend, wantUpper);
  const CVector3f wantFore = wantHand - wantElbow;
  const CVector3f wantSide = wantFore - wantUpper * CVector3f::Dot(wantFore, wantUpper);
  if (bendSide.Magnitude() > 0.05f * l2 && wantSide.CanBeNormalized()) {
    turn = CQuaternion::ShortestRotationArc(bendSide.AsNormalized(), wantSide.AsNormalized()) * turn;
  }
  TurnSeg(pb, layout, s.reachShoulder, s.reachShoulderPose,
          CQuaternion::Slerp(CQuaternion::NoRotation(), turn, s.reachWeight));
  const CVector3f pivot = position(s.reachElbow);
  const CVector3f nowFore = position(s.reachHand) - pivot;
  const CVector3f toHand = wantHand - pivot;
  if (nowFore.CanBeNormalized() && toHand.CanBeNormalized()) {
    const CQuaternion hinge = CQuaternion::ShortestRotationArc(nowFore.AsNormalized(), toHand.AsNormalized());
    TurnSeg(pb, layout, s.reachElbow, s.reachElbowPose,
            CQuaternion::Slerp(CQuaternion::NoRotation(), hinge, s.reachWeight));
  }
}

float Wrap(float phase) { return phase - std::floor(phase); }

CQuaternion Blend(const CQuaternion& a, const CQuaternion& b, float t) {
  const float dot = CQuaternion::Dot(a, b);
  const CQuaternion to = dot < 0.f ? CQuaternion(-b.GetScalar(), -b.GetVector()) : b;
  if (std::fabs(dot) > 0.9995f) {
    return CQuaternion((1.f - t) * a.GetScalar() + t * to.GetScalar(),
                       (1.f - t) * a.GetVector() + t * to.GetVector())
        .BuildNormalized();
  }
  return CQuaternion::Slerp(a, to, t);
}

unsigned sSamples = 0;

void Sample(const Clip& clip, float phase, Pose& out) {
  ++sSamples;
  CAnimData& data = *clip.data;
  data.SetAnimation(CAnimPlaybackParms(clip.index, -1, 1.f, true), true);
  data.SetPhase(phase);
  CHierarchyPoseBuilder& pb = data.PoseBuilder();
  const CCharLayoutInfo& poseLayout = **pb.CharLayoutInfo();
  for (const CSegId& seg : s.segs) {
    pb.Insert(seg, CQuaternion::NoRotation());
    pb.Insert(seg, poseLayout.GetFromParentUnrotated(seg));
  }
  data.PortInvalidatePose();
  data.PreRender();
  const CAnimData& body = *s.body->GetAnimationData();
  const CCharLayoutInfo& bodyLayout = **body.GetPoseBuilder().CharLayoutInfo();
  const bool other = &data != &body && &bodyLayout != &poseLayout;
  for (const CSegId& seg : s.segs) {
    out.rot[seg.val()] = pb.GetSegRotation(seg);
    out.off[seg.val()] = other ? bodyLayout.GetFromParentUnrotated(seg) +
                                     (pb.GetSegOffset(seg) - poseLayout.GetFromParentUnrotated(seg))
                               : pb.GetSegOffset(seg);
  }
}

void Sample(CAnimData& data, int clip, float phase, Pose& out) { Sample(Clip{&data, clip}, phase, out); }

bool SetWired(uint32_t id) {
  return id == 0xA7C039CB || id == 0xBD389167 || id == 0x1413466E || id == 0x7FE82575 ||
         id == 0x58673D8D;
}

void BuildSets(bool all) {
  if (all && s.allSets) {
    return;
  }
  for (uint32_t id : kSkeletonSets) {
    if (id == s.ancs || (!all && !SetWired(id)) ||
        std::any_of(s.sets.begin(), s.sets.end(), [id](const auto& e) { return e.first == id; })) {
      continue;
    }
    if (!gpResourceFactory->GetResLoader().PortLoadable(id)) {
      char line[80];
      std::snprintf(line, sizeof(line), "%08X not on the disc\n", id);
      s.setNotes += line;
      continue;
    }
    const CAnimRes probe(id, 0, CVector3f(kBodyScale, kBodyScale, kBodyScale), 0, true);
    TLockedToken<CCharacterFactory> factory = gpCharacterFactoryBuilder->GetFactory(probe);
    const int charIdx = s.loadedChar < factory->PortNumCharacters() ? s.loadedChar : 0;
    const CAnimRes res(id, charIdx, CVector3f(kBodyScale, kBodyScale, kBodyScale), 0, true);
    std::unique_ptr<CModelData> set(new CModelData(res));
    const CCharLayoutInfo& layout = *set->GetAnimationData()->GetCharLayoutInfo();
    const auto missing = std::count_if(s.segs.begin(), s.segs.end(),
                                       [&](const CSegId& seg) { return !layout.ContainsSegment(seg); });
    if (missing == 0) {
      s.sets.emplace_back(id, std::move(set));
    } else {
      char line[80];
      std::snprintf(line, sizeof(line), "%08X lacks %d of the body's bones\n", id, int(missing));
      s.setNotes += line;
    }
  }
  s.allSets = s.allSets || all;
}

Clip FindClip(const char* name) {
  CAnimData* body = s.body->AnimationData();
  int i = body->GetCharacterInfo().GetAnimationIndex(rstl::string_l(name));
  if (i >= 0) {
    return Clip{body, i};
  }
  for (auto& e : s.sets) {
    CAnimData* data = e.second->AnimationData();
    i = data->GetCharacterInfo().GetAnimationIndex(rstl::string_l(name));
    if (i >= 0) {
      return Clip{data, i};
    }
  }
  return Clip();
}

Clip FindClip(const ClipNames& n) {
  const Clip clip = FindClip(n.a);
  return clip.Valid() || n.b == nullptr ? clip : FindClip(n.b);
}

void Ground(Pose& p) {
  if (s.hips != CSegId::Invalid()) {
    CVector3f& off = p.off[s.hips.val()];
    off.SetZ(std::min(off.GetZ(), s.hipsHeight));
  }
}

float Duration(const Clip& clip) { return std::max(clip.data->GetAnimationDuration(clip.index), 0.1f); }

float ShotSeconds(const Clip& clip, const OneShot& shot) { return (shot.to - shot.from) * Duration(clip); }
float ShotPhase(const Clip& clip, const OneShot& shot, float t) {
  return std::min(shot.from + t / Duration(clip), shot.to);
}

void Overlay(Pose& acc, const Pose& p, float w, bool upperOnly) {
  if (w <= 0.f) {
    return;
  }
  for (const CSegId& seg : s.segs) {
    const int i = seg.val();
    if (upperOnly && !s.upper[i]) {
      continue;
    }
    acc.rot[i] = Blend(acc.rot[i], p.rot[i], w);
    acc.off[i] = acc.off[i] * (1.f - w) + p.off[i] * w;
  }
}

void ApplyPose(CAnimData& data, const Pose& p) {
  CHierarchyPoseBuilder& pb = data.PoseBuilder();
  for (const CSegId& seg : s.segs) {
    pb.Insert(seg, p.rot[seg.val()]);
    pb.Insert(seg, p.off[seg.val()]);
  }
  data.SetPoseBuilderValid(false);
}

void Mix(Pose& acc, float& total, const Pose& p, float w, bool upperOnly) {
  if (w <= 0.f) {
    return;
  }
  total += w;
  const float t = w / total;
  for (const CSegId& seg : s.segs) {
    const int i = seg.val();
    if (upperOnly && !s.upper[i]) {
      continue;
    }
    if (t >= 1.f) {
      acc.rot[i] = p.rot[i];
      acc.off[i] = p.off[i];
    } else {
      acc.rot[i] = Blend(acc.rot[i], p.rot[i], t);
      acc.off[i] = acc.off[i] * (1.f - t) + p.off[i] * t;
    }
  }
}

CVector3f SegPosition(const CAnimData& data, CSegId seg) {
  CTransform4f xf = CTransform4f::Identity();
  data.GetPoseBuilder().BuildTransform(seg, xf);
  return xf.GetTranslation();
}

void CannonAngles(const CAnimData& data, float& yaw, float& pitch) {
  CTransform4f gun = CTransform4f::Identity();
  data.GetPoseBuilder().BuildTransform(s.gunSeg, gun);
  const CVector3f d =
      BoreTip(gun, SegPosition(data, s.muzzleSeg), 1.f / kBodyScale) - gun.GetTranslation();
  yaw = std::atan2(d.GetX(), d.GetY());
  pitch = std::atan2(d.GetZ(), std::sqrt(d.GetX() * d.GetX() + d.GetY() * d.GetY()));
}

Pose sTmp;
Pose sAcc;
Pose sArms;
Pose sModel;
Pose sBlended;
Pose sUpper;
Pose sFreeArm;

void ModelRotations(const CAnimData& data, const Pose& p, Pose& out) {
  const CHierarchyPoseBuilder& pb = data.GetPoseBuilder();
  const CCharLayoutInfo& layout = **pb.CharLayoutInfo();
  bool done[kSegs] = {};
  const auto resolve = [&](auto& self, CSegId seg) -> const CQuaternion& {
    const int i = seg.val();
    if (!done[i]) {
      const CQuaternion local = s.posed[i] ? p.rot[i] : pb.GetSegRotation(seg);
      const CSegId parent = layout.GetOriginalParent(seg);
      out.rot[i] = parent == CSegId::Character() ? local : self(self, parent) * local;
      out.off[i] = p.off[i];
      done[i] = true;
    }
    return out.rot[i];
  };
  for (const CSegId& seg : s.segs) {
    resolve(resolve, seg);
  }
}

void Measure(CAnimData& data) {
  const CCharLayoutInfo& layout = *data.GetCharLayoutInfo();
  const CSegId lFoot = layout.GetSegIdFromString(rstl::string_l("L_ankle"));
  const CSegId rFoot = layout.GetSegIdFromString(rstl::string_l("R_ankle"));
  for (int i = 0; i < kLocoSlots; ++i) {
    const Clip& clip = s.loco[i];
    s.locoSpeed[i] = s.locoStride[i] = s.locoPeak[i] = 0.f;
    std::fill(std::begin(s.locoLead[i]), std::end(s.locoLead[i]), 0.f);
    if (!clip.Valid()) {
      continue;
    }
    s.locoSpeed[i] = std::fabs(clip.data->GetAverageVelocity(clip.index)) * kBodyScale;
    s.locoStride[i] = s.locoSpeed[i] * clip.data->GetAnimationDuration(clip.index);
    if (lFoot == CSegId::Invalid() || rFoot == CSegId::Invalid()) {
      continue;
    }
    float* lead = s.locoLead[i];
    for (int k = 0; k < kLeadSamples; ++k) {
      Sample(clip, float(k) / kLeadSamples, sTmp);
      lead[k] = SegPosition(*clip.data, lFoot).GetY() - SegPosition(*clip.data, rFoot).GetY();
    }
    s.locoPeak[i] = CurvePeak(lead, kLeadSamples);
  }
  std::fill(std::begin(s.stopLead), std::end(s.stopLead), 0.f);
  if (s.stop >= 0 && lFoot != CSegId::Invalid() && rFoot != CSegId::Invalid()) {
    for (int k = 0; k < kStopSamples; ++k) {
      Sample(data, s.stop, float(k) / kStopSamples, sTmp);
      s.stopLead[k] = SegPosition(data, lFoot).GetY() - SegPosition(data, rFoot).GetY();
    }
  }

  s.stopStart = 0.f;

  std::fill(std::begin(s.turnYaw), std::end(s.turnYaw), 0.f);
  const CSegId root = s.hips != CSegId::Invalid() ? layout.GetOriginalParent(s.hips) : CSegId::Invalid();
  if (s.turn.Valid() && root != CSegId::Invalid() && root != CSegId::Character()) {
    float last = 0.f;
    for (int k = 0; k <= kTurnSamples; ++k) {
      Sample(s.turn, std::min(float(k) / kTurnSamples, 0.999f), sTmp);
      const CVector3f f = s.turn.data->GetRootAnimationTree()->GetRotation(root).Transform(CVector3f(0.f, 1.f, 0.f));
      const float yaw = std::atan2(f.GetX(), f.GetY());
      s.turnYaw[k] = k == 0 ? 0.f : s.turnYaw[k - 1] + std::remainder(yaw - last, 2.f * 3.14159265f);
      last = yaw;
    }
  }

  const int ready = data.GetCharacterInfo().GetAnimationIndex(rstl::string_l(kReady));
  const int centre = ready >= 0 ? ready : s.idle;
  for (int c = 0; c < 9; ++c) {
    AimCell& cell = s.aim[c];
    const int parts = kAimNames[c][1] != nullptr ? 2 : 1;
    for (int k = 0; k < 2; ++k) {
      const int i = k < parts ? data.GetCharacterInfo().GetAnimationIndex(rstl::string_l(kAimNames[c][k])) : -1;
      cell.clip[k] = k < parts ? (i >= 0 ? i : centre) : -1;
      cell.weight[k] = k < parts ? 1.f / parts : 0.f;
    }
  }
  s.aimLayer = s.gunSeg != CSegId::Invalid() && s.muzzleSeg != CSegId::Invalid() && centre >= 0;
  if (!s.aimLayer) {
    return;
  }
  for (int c = 0; c < 9; ++c) {
    float total = 0.f;
    for (int k = 0; k < 2; ++k) {
      if (s.aim[c].clip[k] >= 0) {
        Sample(data, s.aim[c].clip[k], kAimHold, sTmp);
        ModelRotations(data, sTmp, sModel);
        Mix(sAcc, total, sModel, s.aim[c].weight[k], false);
      }
    }
    const CCharLayoutInfo& poseLayout = **data.PoseBuilder().CharLayoutInfo();
    for (const CSegId& seg : s.segs) {
      const CSegId parent = poseLayout.GetOriginalParent(seg);
      const CQuaternion parentModel = parent == CSegId::Character() ? CQuaternion::NoRotation()
                                      : s.posed[parent.val()]
                                          ? sAcc.rot[parent.val()]
                                          : data.PoseBuilder().GetSegRotation(parent);
      data.PoseBuilder().Insert(seg, parentModel.BuildInverted() * sAcc.rot[seg.val()]);
      data.PoseBuilder().Insert(seg, sAcc.off[seg.val()]);
    }
    CannonAngles(data, s.aimYaw[c], s.aimPitch[c]);
  }
  for (int row = 0; row < 3; ++row) {
    if (s.aimYaw[row * 3] > s.aimYaw[row * 3 + 2]) {
      std::swap(s.aim[row * 3], s.aim[row * 3 + 2]);
      std::swap(s.aimYaw[row * 3], s.aimYaw[row * 3 + 2]);
      std::swap(s.aimPitch[row * 3], s.aimPitch[row * 3 + 2]);
    }
  }
  const float yaw0 = s.aimYaw[4];
  const float pitch0 = s.aimPitch[4];
  const auto extent = [](float sum, int n) { return n > 0 && sum / n > 0.1f ? sum / n : 0.785f; };
  float left = 0.f, right = 0.f, down = 0.f, up = 0.f;
  int nl = 0, nr = 0, nd = 0, nu = 0;
  for (int c = 0; c < 9; ++c) {
    if (s.aim[c].clip[0] == centre && s.aim[c].clip[1] < 0) {
      continue;
    }
    if (c % 3 == 0) {
      left += yaw0 - s.aimYaw[c], ++nl;
    } else if (c % 3 == 2) {
      right += s.aimYaw[c] - yaw0, ++nr;
    }
    if (c / 3 == 0) {
      down += pitch0 - s.aimPitch[c], ++nd;
    } else if (c / 3 == 2) {
      up += s.aimPitch[c] - pitch0, ++nu;
    }
  }
  s.gridLeft = extent(left, nl);
  s.gridRight = extent(right, nr);
  s.gridDown = extent(down, nd);
  s.gridUp = extent(up, nu);
}

constexpr float kBackLift = 0.1f;
constexpr float kBackBob = 0.02f;
constexpr float kBackCrouch = 0.03f;
constexpr float kBackReach = 0.96f;
constexpr float kBackLean = 0.1f;
constexpr float kBackHalf = 0.3f;
constexpr float kBackCadence = 3.f;
constexpr float kSideHalf = 0.32f;
constexpr float kSideLoop = 0.8f;
constexpr float kSideCadence = 2.4f;
constexpr float kStepGap = 0.12f;

void FindLegBones(CAnimData& data) {
  const CCharLayoutInfo& layout = *data.GetCharLayoutInfo();
  static const char* const kNames[2][4] = {{"L_hip", "L_knee", "L_ankle", "L_ball"},
                                           {"R_hip", "R_knee", "R_ankle", "R_ball"}};
  s.legs = s.ready >= 0 && s.hips != CSegId::Invalid();
  for (int f = 0; f < 2; ++f) {
    for (int b = 0; b < 4; ++b) {
      s.leg[f][b] = layout.GetSegIdFromString(rstl::string_l(kNames[f][b]));
      s.legs = s.legs && s.leg[f][b] != CSegId::Invalid() && s.leg[f][b].val() < kSegs && s.posed[s.leg[f][b].val()];
    }
    s.legs = s.legs && IsAncestor(layout, s.leg[f][0], s.leg[f][1]) && IsAncestor(layout, s.leg[f][1], s.leg[f][2]) &&
             IsAncestor(layout, s.leg[f][2], s.leg[f][3]);
  }
  SubtreeTable(layout, s.leg[1][0], s.underRightHip);
  if (!s.legs) {
    return;
  }
  Sample(data, s.idle, 0.f, sTmp);
  for (int f = 0; f < 2; ++f) {
    const CVector3f hip = SegPosition(data, s.leg[f][0]);
    const CVector3f knee = SegPosition(data, s.leg[f][1]);
    s.restAnkle[f] = SegPosition(data, s.leg[f][2]);
    s.restBall[f] = SegPosition(data, s.leg[f][3]) - s.restAnkle[f];
    s.thigh[f] = (knee - hip).Magnitude();
    s.shin[f] = (s.restAnkle[f] - knee).Magnitude();
    s.legs = s.legs && s.thigh[f] > 1e-3f && s.shin[f] > 1e-3f;
  }
  const Clip& walk = s.loco[kSlowWalk];
  if (walk.Valid()) {
    constexpr int kSamples = 16;
    float x[2] = {0.f, 0.f};
    for (int i = 0; i < kSamples; ++i) {
      Sample(walk, float(i) / kSamples, sTmp);
      for (int f = 0; f < 2; ++f) {
        x[f] += SegPosition(*walk.data, s.leg[f][2]).GetX() / kSamples;
      }
    }
    for (int f = 0; f < 2; ++f) {
      s.restAnkle[f] = CVector3f(x[f], s.restAnkle[f].GetY(), s.restAnkle[f].GetZ());
    }
  }
}

CQuaternion ModelRotation(const CHierarchyPoseBuilder& pb, const CCharLayoutInfo& layout, CSegId seg) {
  CQuaternion rot = pb.GetSegRotation(seg);
  for (CSegId p = layout.GetOriginalParent(seg); p != CSegId::Character(); p = layout.GetOriginalParent(p)) {
    rot = pb.GetSegRotation(p) * rot;
  }
  return rot;
}

void UpperOver(CAnimData& data, Pose& out, const Pose& upper) {
  if (s.spine == CSegId::Invalid()) {
    Overlay(out, upper, 1.f, true);
    return;
  }
  ModelRotations(data, upper, sModel);
  const CQuaternion spine = sModel.rot[s.spine.val()];
  Overlay(out, upper, 1.f, true);
  ModelRotations(data, out, sModel);
  const int sp = s.spine.val();
  const CQuaternion parent = sModel.rot[sp] * out.rot[sp].BuildInverted();
  out.rot[sp] = parent.BuildInverted() * spine;
}

void SolveLeg(CAnimData& data, int f, const CVector3f& target, const CVector3f& pole, float pitch,
              const CQuaternion* undo = nullptr) {
  CHierarchyPoseBuilder& pb = data.PoseBuilder();
  const CCharLayoutInfo& layout = *data.GetCharLayoutInfo();
  const CSegId hipSeg = s.leg[f][0];
  const CSegId kneeSeg = s.leg[f][1];
  const CSegId ankleSeg = s.leg[f][2];
  const CQuaternion ankleReady =
      undo != nullptr ? (*undo * ModelRotation(pb, layout, ankleSeg)).BuildNormalized() : ModelRotation(pb, layout, ankleSeg);

  {
    const CVector3f hip = SegPosition(data, hipSeg);
    const CVector3f knee = SegPosition(data, kneeSeg);
    const CVector3f ankle = SegPosition(data, ankleSeg);
    const CVector3f up = hip - knee;
    const CVector3f down = ankle - knee;
    const float reach = s.thigh[f] + s.shin[f];
    const float d = std::clamp((target - hip).Magnitude(), 0.05f * reach, 0.999f * reach);
    const float want = KneeAngle(s.thigh[f], s.shin[f], d);
    float now = std::acos(std::clamp(CVector3f::Dot(up.AsNormalized(), down.AsNormalized()), -1.f, 1.f));
    CVector3f axis = CVector3f::Cross(up, down);
    if (!axis.CanBeNormalized() || axis.GetX() <= 0.f) {
      now = axis.CanBeNormalized() ? 2.f * 3.14159265f - now : 3.14159265f;
      axis = CVector3f(1.f, 0.f, 0.f);
    }
    TurnSeg(pb, layout, kneeSeg, pb.GetSegRotation(kneeSeg),
            CQuaternion::AxisAngle(CUnitVector3f(axis.AsNormalized()), CRelAngle::FromRadians(want - now)));
  }
  const CVector3f hip = SegPosition(data, hipSeg);
  const CVector3f toAnkle = SegPosition(data, ankleSeg) - hip;
  const CVector3f toTarget = target - hip;
  if (toAnkle.CanBeNormalized() && toTarget.CanBeNormalized()) {
    TurnSeg(pb, layout, hipSeg, pb.GetSegRotation(hipSeg),
            CQuaternion::ShortestRotationArc(toAnkle.AsNormalized(), toTarget.AsNormalized()));
    const CVector3f line = toTarget.AsNormalized();
    const CVector3f kneeDir = SegPosition(data, kneeSeg) - hip;
    const CVector3f a = kneeDir - line * CVector3f::Dot(kneeDir, line);
    const CVector3f b = pole - line * CVector3f::Dot(pole, line);
    if (a.CanBeNormalized() && b.CanBeNormalized()) {
      TurnSeg(pb, layout, hipSeg, pb.GetSegRotation(hipSeg),
              CQuaternion::ShortestRotationArc(a.AsNormalized(), b.AsNormalized()));
    }
  }
  const CQuaternion ankleNow = ModelRotation(pb, layout, ankleSeg);
  TurnSeg(pb, layout, ankleSeg, pb.GetSegRotation(ankleSeg),
          CQuaternion::XRotation(CRelAngle::FromRadians(pitch)) * ankleReady * ankleNow.BuildInverted());
}

void Backpedal(CAnimData& data, Pose& out) {
  const float readyDuration = std::max(data.GetAnimationDuration(s.ready), 0.1f);
  Sample(data, s.ready, Wrap(s.clock / readyDuration), sUpper);
  const float idleDuration = std::max(data.GetAnimationDuration(s.idle), 0.1f);
  Sample(data, s.idle, Wrap(s.clock / idleDuration), out);
  sFreeArm = out;
  UpperOver(data, out, sUpper);
  CHierarchyPoseBuilder& pb = data.PoseBuilder();
  const float leg = 0.5f * (s.thigh[0] + s.shin[0] + s.thigh[1] + s.shin[1]);
  const float dirX = std::sin(s.stepAngle);
  const float dirY = std::cos(s.stepAngle);
  const float across = std::fabs(dirX);
  if (s.loco[kWalk].Valid()) {
    Sample(s.loco[kWalk], Wrap(s.stride + s.locoPeak[kWalk]), sUpper);
    for (const CSegId& seg : s.segs) {
      const int i = seg.val();
      if (s.freeArm[i]) {
        sFreeArm.rot[i] = Blend(sUpper.rot[i], sFreeArm.rot[i], across);
        sFreeArm.off[i] = sUpper.off[i] * (1.f - across) + sFreeArm.off[i] * across;
      }
    }
  }
  for (const CSegId& seg : s.segs) {
    const int i = seg.val();
    if (s.freeArm[i]) {
      out.rot[i] = sFreeArm.rot[i];
      out.off[i] = sFreeArm.off[i];
    }
  }
  const float maxHalf = kBackHalf + (kSideHalf - kBackHalf) * across;
  const float duty = std::clamp(2.f * maxHalf * leg * kBodyScale / std::max(s.backLoop, 0.1f), 0.2f, kBackDuty);
  s.backDuty = duty;
  const float phaseL = Wrap(duty - s.stride);
  const float phase[2] = {phaseL, Wrap(phaseL + 0.5f)};
  const float half = duty * s.backLoop / (2.f * kBodyScale);
  const float midY = 0.5f * (s.restAnkle[0].GetY() + s.restAnkle[1].GetY());
  const float widen = StepWiden(dirX, half, std::fabs(s.restAnkle[0].GetX() - s.restAnkle[1].GetX()), kStepGap * leg);
  const float outX[2] = {s.restAnkle[0].GetX() < s.restAnkle[1].GetX() ? -widen : widen,
                         s.restAnkle[1].GetX() < s.restAnkle[0].GetX() ? -widen : widen};
  const float lift = kBackLift * leg * (1.f + 4.f * (kBackDuty - duty));

  float crouch = kBackCrouch * leg;
  for (int f = 0; f < 2; ++f) {
    const CVector3f hip = SegPosition(data, s.leg[f][0]);
    const float reach = kBackReach * (s.thigh[f] + s.shin[f]);
    for (const float end : {-1.f, 1.f}) {
      const float dx = hip.GetX() - s.restAnkle[f].GetX() - outX[f] + end * dirX * half;
      const float dy = hip.GetY() - midY + end * dirY * half;
      const float dz = std::sqrt(std::max(reach * reach - dx * dx - dy * dy, 0.f));
      crouch = std::max(crouch, hip.GetZ() - s.restAnkle[f].GetZ() - dz);
    }
  }
  s.backCrouch = crouch;
  CVector3f hipsOff = pb.GetSegOffset(s.hips);
  hipsOff.SetZ(hipsOff.GetZ() - crouch - kBackBob * leg * BackpedalBob(phaseL, duty));
  pb.Insert(s.hips, hipsOff);

  for (int f = 0; f < 2; ++f) {
    BackFoot foot = BackpedalFoot(phase[f], duty);
    foot.pitch *= std::max(-dirY, 0.f);
    const CVector3f& ball = s.restBall[f];
    const CVector3f pivot = foot.pitch < 0.f ? ball : CVector3f(0.f, -0.35f * std::fabs(ball.GetY()), -s.restAnkle[f].GetZ());
    const CVector3f roll = pivot - CQuaternion::XRotation(CRelAngle::FromRadians(foot.pitch)).Transform(pivot);
    const CVector3f target(s.restAnkle[f].GetX() + outX[f] - dirX * foot.y * half, midY - dirY * foot.y * half + roll.GetY(),
                           s.restAnkle[f].GetZ() + foot.lift * lift + roll.GetZ());
    SolveLeg(data, f, target, CVector3f(s.restAnkle[f].GetX() < 0.f ? -0.2f : 0.2f, 1.f, 0.f), foot.pitch);
    for (int b = 0; b < 3; ++b) {
      out.rot[s.leg[f][b].val()] = pb.GetSegRotation(s.leg[f][b]);
    }
  }
  out.off[s.hips.val()] = hipsOff;
}

bool WalkLead(float stride, float& lead) {
  float sum = 0.f, amp = 0.f;
  for (int i = 0; i < kLocoSlots; ++i) {
    if (i == kWalkBack || s.locoWeight[i] <= 0.f || !s.loco[i].Valid()) {
      continue;
    }
    const float* curve = s.locoLead[i];
    const float x = Wrap(kLocoDir[i] * stride + s.locoPeak[i]) * kLeadSamples;
    const int k = int(x) % kLeadSamples;
    const float t = x - std::floor(x);
    sum += s.locoWeight[i] * (curve[k] + (curve[(k + 1) % kLeadSamples] - curve[k]) * t);
    amp += s.locoWeight[i] * std::fabs(*std::max_element(curve, curve + kLeadSamples,
                                                         [](float a, float b) { return std::fabs(a) < std::fabs(b); }));
  }
  if (amp <= 0.f) {
    return false;
  }
  lead = sum / amp;
  return true;
}

void PoseBody(CAnimData& data) {
  float total = 0.f;
  const float idleDuration = std::max(data.GetAnimationDuration(s.idle), 0.1f);
  if (s.stanceWeight[int(Stance::Idle)] > 0.f) {
    const float turnWeight = s.turn.Valid() ? s.turnWeight : 0.f;
    if (turnWeight < 1.f) {
      Sample(data, s.idle, Wrap(s.clock / idleDuration), sTmp);
      Mix(sAcc, total, sTmp, s.stanceWeight[int(Stance::Idle)] * (1.f - turnWeight), false);
    }
    if (turnWeight > 0.f) {
      Sample(s.turn, std::min(TurnPhase(s.turned, s.turnYaw, kTurnSamples), 0.999f), sTmp);
      Mix(sAcc, total, sTmp, s.stanceWeight[int(Stance::Idle)] * turnWeight, false);
    }
  }
  if (s.stanceWeight[int(Stance::Stop)] > 0.f) {
    const float duration = std::max(data.GetAnimationDuration(s.stop), 0.1f);
    Sample(data, s.stop, std::min(s.stopStart + s.stanceTime[int(Stance::Stop)] / duration, 0.999f), sTmp);
    Mix(sAcc, total, sTmp, s.stanceWeight[int(Stance::Stop)], false);
  }
  const float backWeight = s.stanceWeight[int(Stance::Loco)] * s.backWeight;
  if (backWeight > 0.f) {
    Backpedal(data, sTmp);
    Mix(sAcc, total, sTmp, backWeight, false);
  }
  for (int i = 0; i < kLocoSlots; ++i) {
    const float w = s.stanceWeight[int(Stance::Loco)] * s.locoWeight[i] * (1.f - s.backWeight);
    if (w > 0.f) {
      Sample(s.loco[i], Wrap(kLocoDir[i] * s.stride + s.locoPeak[i]), sTmp);
      if (kLocoDir[i] < 0.f) {
        Sample(data, s.ready, Wrap(s.clock / std::max(data.GetAnimationDuration(s.ready), 0.1f)), sUpper);
        Overlay(sTmp, sUpper, 1.f, true);
      }
      Mix(sAcc, total, sTmp, w, false);
    }
  }
  const struct {
    Stance stance;
    const Clip& clip;
    const OneShot& shot;
  } shots[] = {{Stance::Jump, s.jump, kJump}, {Stance::Fall, s.fall, kFall}, {Stance::Land, s.land, kLand}};
  for (const auto& e : shots) {
    const float w = s.stanceWeight[int(e.stance)];
    if (w > 0.f && e.clip.Valid()) {
      Sample(e.clip, ShotPhase(e.clip, e.shot, s.stanceTime[int(e.stance)]), sTmp);
      if (e.stance == Stance::Fall && s.jump.Valid()) {
        Sample(s.jump, kJump.to, sUpper);
        UpperOver(data, sTmp, sUpper);
      }
      Ground(sTmp);
      Mix(sAcc, total, sTmp, w, false);
    }
  }
  if (total <= 0.f) {
    Sample(data, s.idle, Wrap(s.clock / idleDuration), sAcc);
  }
  if (s.scanWeight > 0.f && s.scan.Valid()) {
    Sample(s.scan, kScan.from, sTmp);
    Overlay(sAcc, sTmp, s.scanWeight, true);
  }
  if (s.flinchTime >= 0.f && s.flinch.Valid()) {
    const float length = ShotSeconds(s.flinch, kFlinch);
    const float w = std::clamp(std::min(s.flinchTime / kFlinchIn, (length - s.flinchTime) / kFlinchOut), 0.f, 1.f);
    Sample(s.flinch, ShotPhase(s.flinch, kFlinch, s.flinchTime), sTmp);
    Overlay(sAcc, sTmp, w, true);
  }
  if (s.aimLayer && s.aimWeight > 0.f) {
    float cellWeight[9];
    AimGridWeights(s.gridU, s.gridV, cellWeight);
    int clips[18];
    float weights[18];
    int n = 0;
    for (int c = 0; c < 9; ++c) {
      for (int k = 0; k < 2; ++k) {
        const float w = cellWeight[c] * s.aim[c].weight[k];
        if (w <= 0.f || s.aim[c].clip[k] < 0) {
          continue;
        }
        int j = 0;
        while (j < n && clips[j] != s.aim[c].clip[k]) {
          ++j;
        }
        if (j == n) {
          clips[n] = s.aim[c].clip[k];
          weights[n++] = 0.f;
        }
        weights[j] += w;
      }
    }
    float armsTotal = 0.f;
    for (int j = 0; j < n; ++j) {
      Sample(data, clips[j], kAimHold, sTmp);
      ModelRotations(data, sTmp, sModel);
      Mix(sArms, armsTotal, sModel, weights[j], true);
    }
    if (armsTotal > 0.f) {
      ModelRotations(data, sAcc, sModel);
      const CCharLayoutInfo& layout = **data.PoseBuilder().CharLayoutInfo();
      for (const CSegId& seg : s.segs) {
        const int i = seg.val();
        if (!s.upper[i] || s.freeArm[i]) {
          continue;
        }
        sBlended.rot[i] = Blend(sModel.rot[i], sArms.rot[i], s.aimWeight);
      }
      for (const CSegId& seg : s.segs) {
        const int i = seg.val();
        if (!s.upper[i] || s.freeArm[i]) {
          continue;
        }
        const int parent = layout.GetOriginalParent(seg).val();
        const CQuaternion& parentModel = s.upper[parent] ? sBlended.rot[parent] : sModel.rot[parent];
        sAcc.rot[i] = parentModel.BuildInverted() * sBlended.rot[i];
        sAcc.off[i] = sAcc.off[i] * (1.f - s.aimWeight) + sArms.off[i] * s.aimWeight;
      }
    }
  }
  if (backWeight > 0.f && s.spine != CSegId::Invalid()) {
    ModelRotations(data, sAcc, sModel);
    const int sp = s.spine.val();
    const CQuaternion parent = sModel.rot[sp] * sAcc.rot[sp].BuildInverted();
    const CQuaternion lean =
        CQuaternion::XRotation(CRelAngle::FromRadians(-kBackLean * backWeight * std::max(-std::cos(s.stepAngle), 0.f)));
    sAcc.rot[sp] = parent.BuildInverted() * lean * sModel.rot[sp];
  }
  if (std::fabs(s.legYaw) > 1e-4f && s.hips != CSegId::Invalid() && s.spine != CSegId::Invalid()) {
    ModelRotations(data, sAcc, sModel);
    const CQuaternion turn = CQuaternion::ZRotation(CRelAngle::FromRadians(s.legYaw));
    const int h = s.hips.val();
    const int sp = s.spine.val();
    const CQuaternion hipsModel = sModel.rot[h];
    const CQuaternion spineParent = sModel.rot[sp] * sAcc.rot[sp].BuildInverted();
    sAcc.rot[h] = sAcc.rot[h] * hipsModel.BuildInverted() * turn * hipsModel;
    sAcc.rot[sp] = spineParent.BuildInverted() * turn.BuildInverted() * sModel.rot[sp];
  }
  CHierarchyPoseBuilder& pb = data.PoseBuilder();
  for (const CSegId& seg : s.segs) {
    pb.Insert(seg, sAcc.rot[seg.val()]);
    pb.Insert(seg, sAcc.off[seg.val()]);
  }
  data.SetPoseBuilderValid(false);
  if (s.shoulder != CSegId::Invalid()) {
    s.pivot = SegPosition(data, s.shoulder);
  }
  if (s.aimLayer) {
    CannonAngles(data, s.poseYaw, s.posePitch);
  }
  s.advanced = true;
}

void StandStill() {
  s.backWeight = 0.f;
  s.stance = Stance::Idle;
  std::fill(std::begin(s.stanceWeight), std::end(s.stanceWeight), 0.f);
  s.stanceWeight[int(Stance::Idle)] = 1.f;
  std::fill(std::begin(s.locoWeight), std::end(s.locoWeight), 0.f);
  s.locoWeight[kWalk] = 1.f;
  s.flinchTime = -1.f;
  s.scanWeight = 0.f;
  s.airTime = 0.f;
  s.slowTime = s.brakeTime = s.lastSpeed = 0.f;
  s.gunUp = 0.f;
  s.aimWeight = 0.f;
  s.reachWeight = 0.f;
  s.haveLast = false;
  s.haveYaw = false;
  s.turned = s.turnWeight = 0.f;
}

void Build(CStateManager& mgr, bool legOnly = false) {
  s.pinned = Clip();
  const CAnimRes res(s.ancs, s.loadedChar, CVector3f(kBodyScale, kBodyScale, kBodyScale), 0, true);
  s.body.reset(new CModelData(res));
  s.legOnly = legOnly;
  CAnimData* data = s.body->AnimationData();
  s.idle = Find(*data, kIdle);
  s.animating = s.idle >= 0;
  if (!s.animating) {
    return;
  }
  s.ready = data->GetCharacterInfo().GetAnimationIndex(rstl::string_l(kReady));
  if (s.ready < 0) {
    s.ready = s.idle;
  }
  s.stop = Find(*data, kStop);
  if (s.stop < 0) {
    s.stop = s.idle;
  }
  const CCharLayoutInfo& layout = *data->GetCharLayoutInfo();
  const CSegId spine = layout.GetSegIdFromString(rstl::string_l("Spine_1"));
  s.segs.clear();
  std::fill(std::begin(s.posed), std::end(s.posed), false);
  std::fill(std::begin(s.upper), std::end(s.upper), false);
  for (const CSegId& seg : layout.GetBodyPartSegIds()) {
    if (seg.val() != 3 && seg.val() < kSegs) {
      s.segs.push_back(seg);
      s.posed[seg.val()] = true;
      s.upper[seg.val()] = spine != CSegId::Invalid() && (seg == spine || IsAncestor(layout, spine, seg));
    }
  }
  s.spine = spine;
  s.hips = CSegId::Invalid();
  for (const CSegId& seg : s.segs) {
    const CSegId parent = layout.GetOriginalParent(seg);
    if (parent == CSegId::Character() || !s.posed[parent.val()]) {
      s.hips = seg;
      s.hipsHeight = layout.GetFromParentUnrotated(seg).GetZ();
      break;
    }
  }
  FindAimBones(*data);
  FindReachBones(*data);
  std::fill(std::begin(s.freeArm), std::end(s.freeArm), false);
  for (const char* name : {"L_shoulder", "R_shoulder"}) {
    CSegId arm = layout.GetSegIdFromString(rstl::string_l(name));
    if (arm != CSegId::Invalid() && s.shoulder != CSegId::Invalid() && arm != s.shoulder) {
      for (int depth = 0; depth < 64; ++depth) {
        const CSegId parent = layout.GetOriginalParent(arm);
        if (!s.upper[parent.val()] || IsAncestor(layout, parent, s.shoulder)) {
          break;
        }
        arm = parent;
      }
      for (const CSegId& seg : s.segs) {
        s.freeArm[seg.val()] = s.upper[seg.val()] && (seg == arm || IsAncestor(layout, arm, seg));
      }
      break;
    }
  }
  if (legOnly) {
    for (Clip& clip : s.loco) {
      clip = Clip();
    }
    s.jump = s.fall = s.land = s.flinch = s.scan = s.turn = Clip();
    FindLegBones(*data);
    StandStill();
    s.suitModel.reset();
    s.suitSkin.reset();
    return;
  }
  BuildSets(false);
  const Clip walk = FindClip(kLoco[kWalk]);
  for (int i = 0; i < kLocoSlots; ++i) {
    s.loco[i] = FindClip(kLoco[i]);
    if (!s.loco[i].Valid() && (i == kSlowWalk || i == kWalk || i == kSlowRun)) {
      s.loco[i] = walk.Valid() ? walk : Clip{data, s.idle};
    }
  }
  s.jump = FindClip(kJump.name);
  s.fall = FindClip(kFall.name);
  s.land = FindClip(kLand.name);
  s.flinch = FindClip(kFlinch.name);
  s.scan = FindClip(kScan.name);
  s.turn = FindClip(kTurn);
  Measure(*data);
  FindLegBones(*data);
  StandStill();
  s.suitModel.reset();
  s.suitSkin.reset();
}

void PumpBeam(const CStateManager& mgr) {
  const int beam = mgr.GetPlayerState()->GetCurrentBeam();
  if (beam != s.beam) {
    s.beam = beam;
    s.beamData.reset();
    s.beamModel.reset();
    const CAssetId id = gpTweakPlayerRes->GetCinematicBeamResId(CPlayerState::EBeamId(beam));
    if (gpSimplePool->HasObject(SObjectTag('CMDL', id))) {
      s.beamModel.reset(new TToken<CModel>(gpSimplePool->GetObj(SObjectTag('CMDL', id))));
      s.beamModel->Lock();
      s.beamData.reset();
    }
  }
  if (s.beamModel && !s.beamData && s.beamModel->IsLoaded()) {
    const CAssetId id = gpTweakPlayerRes->GetCinematicBeamResId(CPlayerState::EBeamId(s.beam));
    s.beamData.reset(new CModelData(CStaticRes(id, CVector3f(kBodyScale, kBodyScale, kBodyScale))));
  }
}

constexpr float kWarpSpeed = 60.f;
constexpr float kWarpGroundSpeed = 20.f;

CVector3f GroundVelocity(const CStateManager& mgr, const CPlayer& player, float dt) {
  const CVector3f pos = player.GetTranslation();
  const TUniqueId platformId = player.GetRidingPlatformId();
  const CActor* platform =
      platformId != kInvalidUniqueId ? TCastToConstPtr< CActor >(mgr.GetObjectById(platformId)) : nullptr;
  const CVector3f platformPos = platform != nullptr ? platform->GetTranslation() : CVector3f::Zero();
  if (s.haveLast && dt <= 0.f) {
    return s.lastVelocity;
  }
  CVector3f v = CVector3f::Zero();
  if (s.haveLast) {
    CVector3f moved = pos - s.lastPos;
    if (platform != nullptr && platformId == s.lastPlatform) {
      moved = moved - (platformPos - s.lastPlatformPos);
    }
    v = moved * (1.f / dt);
    const bool grounded = player.GetPlayerMovementState() == NPlayer::kMS_OnGround;
    if (v.Magnitude() > kWarpSpeed ||
        (grounded && v.GetX() * v.GetX() + v.GetY() * v.GetY() > kWarpGroundSpeed * kWarpGroundSpeed)) {
      v = CVector3f::Zero();
    }
  }
  s.haveLast = true;
  s.lastPos = pos;
  s.lastPlatform = platform != nullptr ? platformId : kInvalidUniqueId;
  s.lastPlatformPos = platformPos;
  s.lastVelocity = v;
  return v;
}

void Aim(const CStateManager& mgr, bool gunUp, float dt) {
  const CPlayer& player = *mgr.GetPlayer();
  s.haveAim = false;
  if (gunUp) {
    if (player.GetOrbitTargetId() != kInvalidUniqueId &&
        TCastToConstPtr< CActor >(mgr.GetObjectById(player.GetOrbitTargetId())) != nullptr) {
      s.aimPoint = player.GetAssistedTargetAim();
      s.haveAim = true;
    } else {
      s.haveAim = PortThirdPerson::AimPoint(s.aimPoint);
    }
  }
  if (s.haveAim && s.aimLayer) {
    CTransform4f bodyXf = player.GetTransform();
    CVector3f origin = bodyXf.GetTranslation();
    origin.SetZ(player.GetBoundingBox().GetMinPoint().GetZ());
    bodyXf.SetTranslation(origin);
    const CVector3f d = bodyXf.TransposeMultiply(s.aimPoint) * (1.f / kBodyScale) - s.pivot;
    s.aimYawNow = std::atan2(d.GetX(), d.GetY());
    s.aimPitchNow = std::atan2(d.GetZ(), std::sqrt(d.GetX() * d.GetX() + d.GetY() * d.GetY()));
    const float yaw = std::atan2(d.GetX(), d.GetY()) - s.aimYaw[4];
    const float pitch =
        std::atan2(d.GetZ(), std::sqrt(d.GetX() * d.GetX() + d.GetY() * d.GetY())) - s.aimPitch[4];
    const float u = std::clamp(yaw >= 0.f ? yaw / s.gridRight : yaw / s.gridLeft, -1.f, 1.f);
    const float v = std::clamp(pitch >= 0.f ? pitch / s.gridUp : pitch / s.gridDown, -1.f, 1.f);
    if (s.aimWeight <= 0.f) {
      s.gridU = u;
      s.gridV = v;
      s.gridSpeedU = s.gridSpeedV = 0.f;
    } else {
      SmoothToward(s.gridU, s.gridSpeedU, u, dt);
      SmoothToward(s.gridV, s.gridSpeedV, v, dt);
    }
  }
}

struct StompLeg {
  bool load = false;
  bool show = false;
  float raise = 0.f, slam = 0.f, retract = 0.f, lift = 0.5f;
  CVector3f foot = CVector3f::Zero();
  CVector3f shift = CVector3f::Zero();
  bool loggedNoAncs = false;
  const CAnimData* idleData = nullptr;
  unsigned idleSamples = 0;
};
StompLeg sLeg;
Pose sLegIdle;

CTransform4f BodyTransform(const CPlayer& player) {
  CTransform4f bodyXf = player.GetTransform();
  CVector3f origin = bodyXf.GetTranslation();
  origin.SetZ(player.GetBoundingBox().GetMinPoint().GetZ());
  bodyXf.SetTranslation(origin);
  return bodyXf;
}

void StompLegTarget(const CTransform4f& bodyXf, float scale, CVector3f& target, float& pitch);

void PoseStompLeg(CAnimData& data, const CTransform4f& bodyXf) {
  constexpr int f = 1;
  if (sLeg.idleData != &data || sLeg.idleSamples != sSamples) {
    Sample(data, s.idle, 0.f, sLegIdle);
    sLeg.idleData = &data;
    sLeg.idleSamples = sSamples;
  }
  for (const CSegId& seg : s.segs) {
    sAcc.rot[seg.val()] = sLegIdle.rot[seg.val()];
    sAcc.off[seg.val()] = sLegIdle.off[seg.val()];
  }
  ApplyPose(data, sAcc);
  CVector3f target;
  float pitch = 0.f;
  StompLegTarget(bodyXf, kBodyScale, target, pitch);
  const CVector3f rest = s.restAnkle[f];
  const CVector3f pole(rest.GetX() < 0.f ? -0.2f : 0.2f, 1.f, 0.4f);
  SolveLeg(data, f, target, pole, pitch);
  data.SetPoseBuilderValid(false);
  data.BuildPose();
}

void StompLegTarget(const CTransform4f& bodyXf, float scale, CVector3f& target, float& pitch) {
  constexpr int f = 1;
  const CVector3f rest = s.restAnkle[f];
  const CVector3f spot = bodyXf.TransposeMultiply(sLeg.foot) * (1.f / scale);
  const CVector3f slamTarget(spot.GetX(), spot.GetY(), rest.GetZ() + spot.GetZ());
  const CVector3f raised =
      rest + (slamTarget - rest) * kStompLegAhead + CVector3f(0.f, 0.f, sLeg.lift / scale);
  const auto ease = [](float t) {
    t = std::clamp(t, 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
  };
  const auto lerp = [](const CVector3f& a, const CVector3f& b, float t) { return a + (b - a) * t; };
  target = lerp(rest, raised, ease(sLeg.raise));
  target = lerp(target, slamTarget, std::clamp(sLeg.slam, 0.f, 1.f));
  target = lerp(target, rest, ease(sLeg.retract));
  pitch = 0.25f * ease(sLeg.raise) * (1.f - std::clamp(sLeg.slam, 0.f, 1.f));
}

void CollapseToLeg(CAnimData& data) {
  using Map = TSegIdMapVariableSize< CPoseAsTransforms::CElementType >;
  Map& map = const_cast< Map& >(data.GetPose().GetTransforms());
  const CSegId hip = s.leg[1][0];
  if (!map.ContainsDataFor(hip)) {
    return;
  }
  const CPoseAsTransforms::CElementType gone(CMatrix3f::Scale(1e-3f), map.GetElementAt(hip).GetOffset());
  for (CSegId id = map.GetFirstElementPresent(); id != CSegId::Null(); id = map.GetIdAfter(id)) {
    if (id != hip && !s.underRightHip[id.val()]) {
      map.AccessElement(map.GetStorageIndex(id)) = gone;
    }
  }
}

}

void Update(CStateManager& mgr, float dt) {
  const int charIdx = CharIdx(mgr);
  if (charIdx != s.wantChar) {
    StartLoad(charIdx);
  }
  if (s.suitModel && s.suitModel->TryCache() && s.suitSkin->IsLoaded() &&
      s.suitModel->IsLoaded()) {
    s.suitModel->GetObject()->Touch(0);
    Build(mgr);
  } else if (s.body && s.legOnly) {
    Build(mgr);
  }
  if (!s.body || !s.animating) {
    s.haveLast = false;
    s.haveYaw = false;
    return;
  }
  PumpBeam(mgr);

  const CPlayer& player = *mgr.GetPlayer();
  if (s.phazonTex) {
    s.phazonTex->TryCache();
    s.phazonAngle = CMath::ClampRadians(s.phazonAngle + 0.03f);
  }
  if (s.pinned.Valid()) {
    s.aimWeight = 0.f;
    s.reachWeight = 0.f;
    s.haveLast = false;
    s.haveYaw = false;
    return;
  }
  const CTransform4f& xf = player.GetTransform();
  const CVector3f vel = GroundVelocity(mgr, player, dt);
  const float fwd = CVector3f::Dot(vel, xf.GetForward());
  const float side = CVector3f::Dot(vel, xf.GetRight());
  const bool grounded = player.GetPlayerMovementState() == NPlayer::kMS_OnGround;
  s.gunUp = std::max(s.gunUp - dt, 0.f);
  const bool gunUp = s.gunUp > 0.f || player.GetPlayerGun()->IsCharging();

  const float stanceDone = s.stance == Stance::Stop
                               ? s.body->GetAnimationData()->GetAnimationDuration(s.stop) * (1.f - s.stopStart)
                           : s.stance == Stance::Land && s.land.Valid() ? ShotSeconds(s.land, kLand)
                                                                         : 0.f;
  const float speed = std::sqrt(fwd * fwd + side * side);
  s.slowTime = speed < kStandSpeed ? s.slowTime + dt : 0.f;
  if (dt > 0.f) {
    const bool walking = s.stance == Stance::Loco || s.stance == Stance::Stop;
    const bool slowing = speed <= s.lastSpeed - kBrakeDecel * dt;
    s.brakeTime = walking && (slowing || (speed < kBrakeHold && s.brakeTime > 0.f)) ? s.brakeTime + dt : 0.f;
    s.lastSpeed = speed;
  }
  const bool braking = grounded && s.brakeTime >= kBrakeSeconds && speed < kBrakeSpeed;
  const Stance stance = ChooseStance(fwd, side, grounded, vel.GetZ(), s.stance,
                                     s.stanceTime[int(s.stance)] >= stanceDone,
                                     s.airTime >= kLandAirSeconds, s.slowTime >= kSettleSeconds,
                                     braking);
  if (stance == Stance::Loco && s.stance == Stance::Stop) {
    s.brakeTime = 0.f;
  }
  if (stance == Stance::Stop && stance != s.stance) {
    float lead = 0.f, ahead = 0.f;
    s.stopStart = s.stance == Stance::Loco && !s.legsBack && s.backWeight < 0.5f &&
                          WalkLead(s.stride, lead) && WalkLead(s.stride + 0.01f, ahead)
                      ? StopStart(lead, ahead > lead, s.stopLead, kStopSamples)
                      : 0.f;
  }
  if (stance != s.stance) {
    s.stanceTime[int(stance)] = 0.f;
    if (s.changeCount == int(std::size(s.changes))) {
      std::move(s.changes + 1, s.changes + s.changeCount--, s.changes);
    }
    s.changes[s.changeCount++] = {s.clock, stance, fwd, side, vel.GetZ()};
  }
  s.stance = stance;
  const CVector3f facing = xf.GetForward();
  const float yaw = std::atan2(facing.GetX(), facing.GetY());
  const float turn = s.haveYaw ? std::remainder(yaw - s.lastYaw, 2.f * 3.14159265f) : 0.f;
  s.lastYaw = yaw;
  s.haveYaw = true;
  const bool turning = stance == Stance::Idle && dt > 0.f && std::fabs(turn) > kTurnRate * dt;
  if (stance == Stance::Idle && s.turnWeight > 0.f) {
    s.turned += turn;
  }
  if (turning && s.turnWeight == 0.f) {
    s.turned = turn;
  }
  s.turnWeight = Approach(s.turnWeight, turning ? 1.f : 0.f, dt / kBlendSeconds);
  if (s.turnWeight == 0.f) {
    s.turned = 0.f;
  }
  for (int i = 0; i < int(Stance::Count); ++i) {
    s.stanceWeight[i] = Approach(s.stanceWeight[i], i == int(stance) ? 1.f : 0.f, dt / kBlendSeconds);
    s.stanceTime[i] += dt;
  }
  s.airTime = grounded ? 0.f : s.airTime + dt;
  s.clock += dt;
  if (s.flinchTime >= 0.f) {
    s.flinchTime += dt;
    if (!s.flinch.Valid() || s.flinchTime >= ShotSeconds(s.flinch, kFlinch)) {
      s.flinchTime = -1.f;
    }
  }
  if (s.flinchTime < 0.f && player.WasDamaged() && player.GetPrevDamageAmount() >= kFlinchDamage) {
    s.flinchTime = 0.f;
  }
  const bool scanning = player.GetPlayerScanState() == CPlayer::kSS_Scanning;
  s.scanWeight = Approach(s.scanWeight, scanning ? 1.f : 0.f, dt / kBlendSeconds);
  const bool procedural = sBackWalk == BackWalk::Procedural && s.legs;
  if (stance == Stance::Loco) {
    s.legsBack = procedural ? Stepping(fwd, side, s.legsBack) : LegsBackward(fwd, side, s.legsBack);
    if (s.legsBack && procedural) {
      const float want = std::atan2(side, fwd);
      const float turn = std::remainder(want - s.stepAngle, 2.f * 3.14159265f);
      s.stepAngle = s.backWeight <= 0.f ? want
                                        : std::remainder(s.stepAngle + std::clamp(turn, -kLegTurnSpeed * dt, kLegTurnSpeed * dt),
                                                         2.f * 3.14159265f);
    }
    LocoSlot tier[4];
    int n = 0;
    const auto add = [&](const LocoSlot* slots, int count) {
      for (int i = 0; i < count; ++i) {
        if (s.loco[slots[i]].Valid()) {
          tier[n++] = slots[i];
        }
      }
    };
    if (s.legsBack && sBackWalk == BackWalk::Struggle) {
      add(kBackTiers, int(std::size(kBackTiers)));
    }
    if (n == 0) {
      add(kForwardTiers, int(std::size(kForwardTiers)));
    }
    float speeds[4] = {};
    float w[4] = {};
    for (int i = 0; i < n; ++i) {
      speeds[i] = s.locoSpeed[tier[i]];
    }
    LocoWeights(speed, speeds, n, w);
    std::fill(std::begin(s.locoWeight), std::end(s.locoWeight), 0.f);
    for (int i = 0; i < n; ++i) {
      s.locoWeight[tier[i]] = w[i];
    }
  }
  const float legYaw = stance == Stance::Loco && !(s.legsBack && procedural) ? LegYaw(fwd, side, s.legsBack) : 0.f;
  s.legYaw = s.legYaw + std::clamp(legYaw - s.legYaw, -kLegTurnSpeed * dt, kLegTurnSpeed * dt);
  const float across = std::fabs(std::sin(s.stepAngle));
  s.backLoop = std::max((0.5f + (kSideLoop - 0.5f) * across) * s.locoStride[kWalk],
                        speed / (kBackCadence + (kSideCadence - kBackCadence) * across));
  const bool backpedal = s.legsBack && procedural && s.backLoop > 0.1f;
  s.backWeight = Approach(s.backWeight, backpedal ? 1.f : 0.f, dt / kBlendSeconds);
  float stride = 0.f;
  for (int i = 0; i < kLocoSlots; ++i) {
    stride += s.locoWeight[i] * s.locoStride[i];
  }
  stride += (s.backLoop - stride) * s.backWeight;
  if (stride > 0.1f) {
    s.stride = Wrap(s.stride + dt * (s.legsBack ? -speed : speed) / stride);
  }

  Aim(mgr, gunUp, dt);
  s.aimWeight = s.haveAim ? std::min(s.aimWeight + dt / kAimInSeconds, 1.f)
                          : std::max(s.aimWeight - dt / kAimOutSeconds, 0.f);

  const CGrappleArm& arm = player.GetPlayerGun()->GetGrappleArm();
  const bool reach = arm.GetActive() && (arm.BeamActive() || player.GetGrappleState() != CPlayer::kGS_None);
  if (arm.BeamActive()) {
    s.reachPoint = arm.PortGrapplePointPos();
  } else if (const CActor* point = TCastToConstPtr< CActor >(mgr.GetObjectById(player.GetOrbitTargetId()));
             reach && point != nullptr) {
    s.reachPoint = point->GetTranslation();
  }
  s.reachWeight = reach ? std::min(s.reachWeight + dt / kReachInSeconds, 1.f)
                        : std::max(s.reachWeight - dt / kReachOutSeconds, 0.f);
}

bool Ready() { return s.body && s.animating; }

void NoteShot(const CStateManager& mgr) {
  s.gunUp = kGunUpSeconds;
  if (!Ready() || s.pinned.Valid() || s.aimWeight >= 1.f) {
    return;
  }
  const float weight = s.aimWeight;
  s.aimWeight = 0.f;
  Aim(mgr, true, 0.f);
  if (!s.haveAim) {
    s.aimWeight = weight;
    return;
  }
  s.aimWeight = 1.f;
  CAnimData& data = *s.body->AnimationData();
  PoseBody(data);
  AimArm(mgr, data);
}

void PreRender(const CStateManager& mgr) {
  if (Ready()) {
    CAnimData& data = *s.body->AnimationData();
    if (s.pinned.Valid()) {
      Sample(s.pinned, s.pinPhase, sAcc);
      Ground(sAcc);
      ApplyPose(data, sAcc);
      s.advanced = true;
    } else {
      PoseBody(data);
    }
    const bool fresh = s.advanced;
    AimArm(mgr, data);
    ReachArm(mgr, data, fresh);
    s.advanced = false;
    if (s.phazonTex) {
      gpRender->AllocatePhazonSuitMaskTexture();
    }
  }
}

CTransform4f Muzzle(const CTransform4f& xf) {
  const CTransform4f gun = xf * s.body->GetScaledLocatorTransform("GUN_LCTR");
  const CVector3f charge = (xf * s.body->GetScaledLocatorTransform("Charge_LCTR")).GetTranslation();
  const CVector3f tip = BoreTip(gun, charge, 1.f);
  const CVector3f dir = tip - gun.GetTranslation();
  if (dir.Magnitude() < 0.01f) {
    return CTransform4f::Translate(tip);
  }
  return CTransform4f::LookAt(tip, tip + dir);
}

bool Render(const CStateManager& mgr, const CTransform4f& feet, const CActorLights* lights) {
  if (!Ready()) {
    return false;
  }
  const bool phazon = s.phazonTex && s.phazonTex->IsLoaded();
  const bool shell =
      phazon && CModelData::GetRenderingModel(mgr) == CModelData::kWM_Normal && PortShell::Enabled();
  if (phazon && !shell) {
    GXSetDstAlpha(GX_TRUE, 255);
  }
  const CTransform4f xf =
      s.pinned.Valid() ? feet * CTransform4f::RotateZ(CRelAngle::FromDegrees(s.pinYaw)) : feet;
  float cam[3];
  PortThirdPerson::GetCameraPosition(cam);
  const CAABox box = s.body->GetBounds(xf);
  float near2 = 0.f;
  for (int i = 0; i < 3; ++i) {
    const float d = std::max({box.GetMinPoint()[i] - cam[i], cam[i] - box.GetMaxPoint()[i], 0.f});
    near2 += d * d;
  }
  const float fade = std::clamp(std::sqrt(near2) / kFadeDistance, kFadeAlpha, 1.f);
  const CModelFlags flags = fade < 1.f ? CModelFlags(CModelFlags::kT_Blend, fade) : CModelFlags::Normal();
  s.body->Touch(mgr, 0);
  s.body->Render(mgr, xf, lights, flags);
  const bool drawGun = s.beamData && !PortDreadSamus::HasOwnCannon(PortDreadSamus::CutsceneBody(s.loadedChar));
  const CTransform4f gun = drawGun ? xf * s.body->GetScaledLocatorTransform("GUN_LCTR") : xf;
  if (drawGun) {
    s.beamData->Touch(mgr, 0);
    s.beamData->Render(mgr, gun, lights, flags);
  }
  s.muzzle = Muzzle(xf);
  s.muzzleDrawn = true;
  if (shell) {
    const CStateManager* const pmgr = &mgr;
    PortShell::Defer(PortShell::kBody, box, [pmgr, xf, lights, flags] {
      if (s.body) {
        s.body->Render(*pmgr, xf, lights, flags);
      }
    });
    if (drawGun) {
      PortShell::Defer(PortShell::kBody, s.beamData->GetBounds(gun), [pmgr, gun, lights, flags] {
        if (s.beamData) {
          s.beamData->Render(*pmgr, gun, lights, flags);
        }
      });
    }
  } else if (phazon) {
    gpRender->CopyTex(1, true, CGraphics::GetDolphinSpareBuffer(), GX_TF_RGB565, false);
    const CVector3f delta = s.body->GetBounds(xf).GetCenterPoint() -
                            mgr.GetCameraManager()->GetCurrentCamera(mgr).GetTranslation();
    const float radius = CMath::Clamp(0.25f, (6.f - delta.Magnitude()) / 6.f, 2.f);
    gpRender->DrawPhazonSuitIndirectEffect(CColor(0.1f, 0.1f, 0.1f, 1.f), s.phazonTex, radius, 0.05f,
                                           CMath::FastSinR(s.phazonAngle),
                                           0.5f * CMath::FastSinR(s.phazonAngle));
  }
  return true;
}

bool CannonPosition(const CPlayer& player, CVector3f& out) {
  if (!Ready()) {
    return false;
  }
  CTransform4f bodyXf = player.GetTransform();
  CVector3f origin = bodyXf.GetTranslation();
  origin.SetZ(player.GetBoundingBox().GetMinPoint().GetZ());
  bodyXf.SetTranslation(origin);
  out = Muzzle(bodyXf).GetTranslation();
  return true;
}

bool TakeMuzzle(CTransform4f& out) {
  const bool drawn = s.muzzleDrawn && Ready();
  s.muzzleDrawn = false;
  if (drawn) {
    out = s.muzzle;
  }
  return drawn;
}

bool VrGrappleHand(CVector3f& out);

bool GrappleHand(const CPlayer& player, CVector3f& out) {
  if (VrGrappleHand(out)) {
    return true;
  }
  if (!PortThirdPerson::Active() || !Ready() || s.reachShoulder == CSegId::Invalid()) {
    return false;
  }
  CTransform4f bodyXf = player.GetTransform();
  CVector3f origin = bodyXf.GetTranslation();
  origin.SetZ(player.GetBoundingBox().GetMinPoint().GetZ());
  bodyXf.SetTranslation(origin);
  out = (bodyXf * s.body->GetScaledLocatorTransform("L_middle_1")).GetTranslation();
  return true;
}

void Release() { Drop(); }

void Suspend() {
  if (s.body && s.animating) {
    StandStill();
  }
}

void SetStompLeg(bool load, bool show, float raise, float slam, float retract, float lift, float footX,
                 float footY, float footZ, float shiftX, float shiftY) {
  sLeg.shift = CVector3f(shiftX, shiftY, 0.f);
  sLeg.load = load;
  sLeg.show = show && load;
  sLeg.raise = raise;
  sLeg.slam = slam;
  sLeg.retract = retract;
  sLeg.lift = lift;
  sLeg.foot = CVector3f(footX, footY, footZ);
}

bool VrBodyWanted();

bool StompLegWanted() { return sLeg.load || VrBodyWanted(); }

void UpdateStompLeg(CStateManager& mgr) {
  const int charIdx = CharIdx(mgr);
  if (charIdx != s.wantChar) {
    StartLoad(charIdx);
    if (s.ancs == 0 && !sLeg.loggedNoAncs) {
      sLeg.loggedNoAncs = true;
      PortLog::Write("[vr] stomp leg: no cutscene Samus (ANCS) in this world's paks, no leg\n");
    }
  }
  if (s.suitModel && s.suitModel->TryCache() && s.suitSkin->IsLoaded() && s.suitModel->IsLoaded()) {
    s.suitModel->GetObject()->Touch(0);
    Build(mgr, true);
    PortLog::Write("[vr] stomp leg: built ANCS %08X suit %d, idle clip %d, leg bones %s (thigh %.2f, shin %.2f)\n",
                   s.ancs, s.loadedChar, s.idle, s.legs ? "found" : "MISSING", s.thigh[1], s.shin[1]);
  }
}

bool StompLegShown() {
  return sLeg.show && s.body && s.animating && s.legs && !PortThirdPerson::Active() && !VrBodyShown();
}

void RenderStompLeg(const CStateManager& mgr) {
  if (!StompLegShown()) {
    return;
  }
  const CPlayer& player = *mgr.GetPlayer();
  CTransform4f bodyXf = BodyTransform(player);
  bodyXf.SetTranslation(bodyXf.GetTranslation() + sLeg.shift);
  CAnimData& data = *s.body->AnimationData();
  PoseStompLeg(data, bodyXf);
  CollapseToLeg(data);
  s.body->Touch(mgr, 0);
  s.body->Render(mgr, bodyXf, player.GetActorLights(), CModelFlags::Normal());
}

namespace {
struct VrBody {
  VrBodyInputs in;
  const CModelData* built = nullptr;
  bool bones = false;
  CSegId lShoulder = CSegId::Invalid(), lElbow = CSegId::Invalid(), lWrist = CSegId::Invalid();
  CSegId rShoulder = CSegId::Invalid(), rElbow = CSegId::Invalid();
  CSegId lCollar = CSegId::Invalid(), rCollar = CSegId::Invalid();
  CSegId neck = CSegId::Invalid(), head = CSegId::Invalid(), eye = CSegId::Invalid();
  CSegId fingers[SamusHand::kJointCount] = {CSegId::Invalid(), CSegId::Invalid(), CSegId::Invalid(), CSegId::Invalid(),
                                            CSegId::Invalid(), CSegId::Invalid(), CSegId::Invalid(), CSegId::Invalid(),
                                            CSegId::Invalid(), CSegId::Invalid()};
  bool haveFingers = false;
  CVector3f eyeRest = CVector3f::Zero();
  CVector3f hipsRest = CVector3f::Zero();
  CVector3f bindHipR = CVector3f::Zero();
  CVector3f kickPoint = CVector3f::Zero();
  bool haveKickPoint = false;
  int frames = -1;
  bool underNeck[kSegs] = {};
  bool underLWrist[kSegs] = {};
  bool underRElbow[kSegs] = {};
  bool planted = false;
  CVector3f foot[2] = {CVector3f::Zero(), CVector3f::Zero()};
  CVector3f stepFrom[2] = {CVector3f::Zero(), CVector3f::Zero()};
  float stepT = 0.f;
  int stepping = -1;
  CVector3f footPrev[2] = {CVector3f::Zero(), CVector3f::Zero()};
  CVector3f lastOrigin = CVector3f::Zero();
  CVector3f velocity = CVector3f::Zero();
  bool running = false;
  float runPhase = 0.f;
  float runCycles = 0.f;
  float runSpeed = 0.f;
  float runDt = 0.f;
  CVector3f runDir = CVector3f(0.f, 1.f, 0.f);
  float runWeight = 0.f;
  SamusRun::V3 bindAnkle[2] = {};
  SamusRun::V3 bindBall[2] = {};
  CSegId handPoint = CSegId::Invalid();
  CVector3f handWorld = CVector3f::Zero();
  int handFrame = -1;
  bool inAir = false;
  int airJump = 0;
  float airTime = 0.f;
  float fallTime = 0.f;
  float lastVz = 0.f;
  float airPitch[2] = {0.f, 0.f};
  CVector3f airModel[2] = {CVector3f::Zero(), CVector3f::Zero()};
  bool terrainOn = false;
  bool groundValid[2] = {false, false};
  float groundZ[2] = {0.f, 0.f};
  float groundPitch[2] = {0.f, 0.f};
  float stepToZ = 0.f;
  float stepToPitch = 0.f;
  float stepFromPitch = 0.f;
  bool runWasStance[2] = {false, false};
  float runToeZ[2] = {0.f, 0.f};
  float runLandZ[2] = {0.f, 0.f};
  float runLandPitch[2] = {0.f, 0.f};
  float runPathZ[2] = {0.f, 0.f};
  unsigned stepTicks = 0;
  unsigned runSampledAt[2] = {0u, 0u};
  float terrainDrop = 0.f;
};
constexpr float kVrRunSpeed = 1.2f;
VrBody sVr;
void VrForgetBody() {
  sVr.built = nullptr;
  sVr.bones = false;
}
struct VrHandAnchor {
  bool set = false;
  int grab = 0;
  CVector3f wrist = CVector3f::Zero();
  CVector3f wristRaw = CVector3f::Zero();
  float snapped = 0.f;
  CVector3f right = CVector3f::Zero();
  CVector3f forward = CVector3f::Zero();
  float gap = -1.f;
  int ticksSinceDraw = 0;
};
VrHandAnchor sVrAnchor;
struct VrGripReuse {
  bool valid = false;
  int suit = 0;
  float localPerModel = 0.f;
  float frame[5][12] = {};
  SamusHand::HandDeg in;
  float out[SamusHand::kJointCount] = {};
};
VrGripReuse sVrGripReuse;

float VrSmooth(float x) {
  x = std::clamp(x, 0.f, 1.f);
  return x * x * (3.f - 2.f * x);
}

struct VrRunPose {
  CVector3f ankle[2] = {CVector3f::Zero(), CVector3f::Zero()};
  float pitch[2] = {0.f, 0.f};
  bool toesFlat[2] = {false, false};
  bool stance[2] = {false, false};
  float u[2] = {0.f, 0.f};
  float up[2] = {0.f, 0.f};
  SamusRun::Pelvis pelvis = {0.f, 0.f, 0.f};
  SamusRun::Params params = {};
};
VrRunPose VrRunAt(float phaseL, float speed, const CVector3f& dir) {
  VrRunPose out;
  out.params = SamusRun::FromSpeed(speed);
  SamusRun::Foot feet[2];
  for (int f = 0; f < 2; ++f) {
    const SamusRun::V3& a = sVr.bindAnkle[f];
    feet[f] = SamusRun::FootAt(out.params, Wrap(phaseL + 0.5f * f), a, sVr.bindBall[f]);
    const float along = feet[f].target.y - a.y;
    const float up = feet[f].target.z - a.z;
    const float width = std::min(std::fabs(a.x), 0.2617f * out.params.widthScale);
    out.ankle[f] = CVector3f(a.x < 0.f ? -width : width, a.y, a.z) + dir * along + CVector3f(0.f, 0.f, up);
    out.pitch[f] = feet[f].pitch;
    out.toesFlat[f] = feet[f].toesFlat;
    out.stance[f] = feet[f].stance;
    out.u[f] = feet[f].u;
    out.up[f] = up;
  }
  out.pelvis = SamusRun::PelvisAt(speed, phaseL, feet[0], feet[1]);
  return out;
}

struct VrPlace {
  CTransform4f xf = CTransform4f::Identity();
  float upm = 1.55f;
  float drop = 0.f;
  float eyeHeight = 0.f;
  float sizeScale = 1.f;
  float eyeGap = 0.f;
  float crouchPitch = 0.f;
  float hipsBack = 0.f;
  float hipsDrop = 0.f;
};
VrPlace VrPlaceBody(const VrBodyInputs& in) {
  VrPlace out;
  const CVector3f eye(in.eye[0], in.eye[1], in.eye[2]);
  CVector3f fwd(in.facing[0], in.facing[1], 0.f);
  fwd = fwd.CanBeNormalized() ? fwd.AsNormalized() : CVector3f(0.f, 1.f, 0.f);
  const CVector3f right(fwd.GetY(), -fwd.GetX(), 0.f);
  const CVector3f up(0.f, 0.f, 1.f);
  constexpr float kEyeOfHeight = 0.935f;
  const float baseUpm = in.unitsPerMeter > 0.01f ? in.unitsPerMeter : 1.55f;
  out.sizeScale = sVr.eyeRest.GetZ() > 0.5f ? kEyeOfHeight * in.samusHeight / sVr.eyeRest.GetZ() : 1.f;
  out.upm = baseUpm * out.sizeScale;
  out.eyeGap = kEyeOfHeight * (in.playerHeight - in.samusHeight);
  const CVector3f eyeAt = eye - CVector3f(0.f, 0.f, out.eyeGap * baseUpm);
  out.eyeHeight = (eyeAt.GetZ() - in.floorZ) / out.upm;
  out.drop = std::clamp(sVr.eyeRest.GetZ() - out.eyeHeight, 0.f, 0.6f * sVr.eyeRest.GetZ());
  const float deep = std::clamp((out.drop / (0.6f * sVr.eyeRest.GetZ()) - 0.05f) / 0.95f, 0.f, 1.f);
  out.crouchPitch = 85.f * (3.14159265f / 180.f) * std::pow(deep, 1.3f);
  const CVector3f v = sVr.eyeRest - sVr.hipsRest;
  const float sn = std::sin(out.crouchPitch);
  const float cs = std::cos(out.crouchPitch);
  const CVector3f vTurned(v.GetX(), v.GetY() * cs + v.GetZ() * sn, -v.GetY() * sn + v.GetZ() * cs);
  out.hipsBack = 0.7f * v.GetZ() * sn;
  const float eyeZ = std::min(out.eyeHeight, sVr.eyeRest.GetZ());
  out.hipsDrop = std::clamp(sVr.hipsRest.GetZ() - (eyeZ - vTurned.GetZ()), 0.f, 0.7f * sVr.hipsRest.GetZ());
  const CVector3f eyeModel = sVr.hipsRest + CVector3f(0.f, -out.hipsBack, -out.hipsDrop) + vTurned;
  const CTransform4f turnXf = CTransform4f::FromColumns(right, fwd, up, CVector3f::Zero());
  CVector3f origin = eyeAt - fwd * (in.back * out.upm) - turnXf * (eyeModel * out.upm);
  origin.SetZ(in.floorZ);
  out.xf = CTransform4f::FromColumns(right, fwd, up, origin);
  return out;
}

const CMaterialFilter& VrFloorFilter() {
  static const CMaterialFilter filter = CMaterialFilter::MakeIncludeExclude(
      CMaterialList(kMT_Solid), CMaterialList(kMT_ProjectilePassthrough, kMT_Player));
  return filter;
}

bool VrFloorRay(const CStateManager& mgr, CVector3f at, float floorZ, float upm, float& z, CVector3f* normal) {
  at.SetZ(floorZ + 1.f * upm);
  const CRayCastResult hit = mgr.RayStaticIntersection(at, CVector3f(0.f, 0.f, -1.f), 1.5f * upm, VrFloorFilter());
  if (!hit.IsValid()) {
    return false;
  }
  z = hit.GetPoint().GetZ();
  if (normal != nullptr) {
    *normal = hit.GetPlane().GetNormal();
  }
  return true;
}

bool VrFootSupport(const CStateManager& mgr, const CVector3f& mid, const CVector3f& fwd, float floorZ, float upm,
                   float& z, float& pitch) {
  const float offs[4] = {-0.08f, 0.f, 0.07f, 0.13f};
  const CVector3f centre = mid + fwd * (0.02f * upm);
  float h[4] = {0.f, 0.f, 0.f, 0.f};
  bool have[4] = {false, false, false, false};
  CVector3f normal(0.f, 0.f, 1.f);
  float lo = 1e9f;
  float hi = -1e9f;
  for (int i = 0; i < 4; ++i) {
    have[i] = VrFloorRay(mgr, centre + fwd * (offs[i] * upm), floorZ, upm, h[i], i == 1 ? &normal : nullptr);
    if (have[i]) {
      lo = std::min(lo, h[i]);
      hi = std::max(hi, h[i]);
    }
  }
  if (hi < lo) {
    return false;
  }
  const float slope = normal.GetZ() > 0.2f ? -CVector3f::Dot(normal, fwd) / normal.GetZ() : 0.f;
  const float limit = 25.f * (3.14159265f / 180.f);
  if (have[1] && (hi - lo) / upm <= std::fabs(slope) * 0.22f + 0.01f) {
    z = h[1];
    pitch = std::clamp(std::atan(slope), -limit, limit);
  } else {
    z = hi;
    pitch = 0.f;
  }
  z = std::clamp(z, floorZ - 0.5f * upm, floorZ + 0.5f * upm);
  return true;
}

float VrPathTop(const CStateManager& mgr, const CVector3f& from, const CVector3f& dir, float ahead, float floorZ,
                float upm) {
  float top = -1e9f;
  for (int i = 0; i < 4; ++i) {
    float z = 0.f;
    const float d = -0.08f + (ahead + 0.08f) * (i / 3.f);
    if (VrFloorRay(mgr, from + dir * (d * upm), floorZ, upm, z, nullptr)) {
      top = std::max(top, z);
    }
  }
  return top > -1e8f ? std::clamp(top, floorZ - 0.5f * upm, floorZ + 0.5f * upm) : floorZ;
}

VrRunPose VrRunWorld(const VrPlace& place, float phaseL, CVector3f feet[2]) {
  CVector3f dir = place.xf.TransposeRotate(sVr.runDir);
  dir.SetZ(0.f);
  dir = dir.CanBeNormalized() ? dir.AsNormalized() : CVector3f(0.f, 1.f, 0.f);
  const VrRunPose pose = VrRunAt(phaseL, sVr.runSpeed, dir);
  for (int f = 0; f < 2; ++f) {
    feet[f] = place.xf * (pose.ankle[f] * place.upm);
  }
  return pose;
}

float VrRunTerrain(int f, const VrRunPose& pose, float floorZ, float upm, float& pitch) {
  pitch = 0.f;
  if (!sVr.terrainOn) {
    return 0.f;
  }
  const float limit = 0.5f * upm;
  if (pose.stance[f]) {
    pitch = sVr.groundValid[f] ? sVr.groundPitch[f] : 0.f;
    return sVr.groundValid[f] ? std::clamp(sVr.groundZ[f] - floorZ, -limit, limit) : 0.f;
  }
  const float s = pose.u[f];
  const float w = VrSmooth(s);
  const float base = sVr.runToeZ[f] + (sVr.runLandZ[f] - sVr.runToeZ[f]) * w;
  const float clear = sVr.runPathZ[f] + 0.04f * upm * std::sin(3.14159265f * s);
  const float lift = std::clamp(clear - (base + pose.up[f] * upm), 0.f, limit);
  pitch = sVr.runLandPitch[f] * w;
  return std::clamp(base - floorZ, -limit, limit) + lift;
}

void VrStepFeet(const VrBodyInputs& in, const CStateManager* mgr) {
  ++sVr.stepTicks;
  const VrPlace place = VrPlaceBody(in);
  const float upm = place.upm;
  const CVector3f origin = place.xf.GetTranslation();
  CVector3f rest[2];
  for (int f = 0; f < 2; ++f) {
    rest[f] = place.xf * (s.restAnkle[f] * upm);
    sVr.footPrev[f] = sVr.foot[f];
  }
  const bool fresh = !sVr.planted || (origin - sVr.lastOrigin).Magnitude() > 3.f * upm;
  if (in.dt > 0.f && !fresh) {
    const CVector3f v = (origin - sVr.lastOrigin) * (1.f / in.dt);
    sVr.velocity = sVr.velocity * 0.7f + CVector3f(v.GetX(), v.GetY(), 0.f) * 0.3f;
  }
  sVr.lastOrigin = origin;
  const bool terrain = in.terrain && mgr != nullptr;
  sVr.terrainOn = terrain;
  const CVector3f fwd = place.xf.GetColumn(kDY);
  const float floorZ = in.floorZ;
  const float ankleH[2] = {s.restAnkle[0].GetZ() * upm, s.restAnkle[1].GetZ() * upm};
  for (int f = 0; f < 2; ++f) {
    if (!terrain || (sVr.groundValid[f] && std::fabs(sVr.groundZ[f] - floorZ) > 0.55f * upm)) {
      sVr.groundValid[f] = false;
    }
  }
  const auto easeDrop = [&](float lowestSupport) {
    const float want = std::min(0.8f * std::max(0.f, (floorZ - lowestSupport) / upm), 0.12f);
    sVr.terrainDrop += (want - sVr.terrainDrop) * (in.dt > 0.f ? 1.f - std::exp(-in.dt / 0.08f) : 1.f);
  };
  const float vz = in.vz / upm;
  if (!in.onGround && !fresh) {
    if (!sVr.inAir) {
      sVr.inAir = true;
      sVr.airJump = 0;
      sVr.airTime = 0.f;
      sVr.fallTime = 0.f;
      for (int f = 0; f < 2; ++f) {
        sVr.airPitch[f] = 0.f;
        sVr.airModel[f] = place.xf.TransposeMultiply(sVr.foot[f]) * (1.f / upm);
      }
    }
    sVr.airTime += in.dt;
    if (sVr.airJump == 0 && sVr.airTime < 0.3f && vz > 1.f) {
      sVr.airJump = 1;
    } else if (sVr.airJump != 2 && vz > 1.f && vz - sVr.lastVz > 2.f && sVr.airTime > (sVr.airJump == 1 ? 0.25f : 0.3f)) {
      sVr.airJump = 2;
      sVr.airTime = 0.f;
    }
    sVr.fallTime = vz < 0.f ? sVr.fallTime + in.dt : 0.f;
  } else {
    sVr.inAir = false;
  }
  sVr.lastVz = vz;
  if (fresh || !in.onGround) {
    if (fresh || in.dt <= 0.f) {
      for (int f = 0; f < 2; ++f) {
        sVr.foot[f] = rest[f] + (in.onGround ? CVector3f::Zero() : CVector3f(0.f, 0.f, 0.1f * upm));
        sVr.airPitch[f] = 0.f;
      }
    } else {
      CVector3f off[2];
      float pitch[2];
      const float t = sVr.airTime;
      if (sVr.airJump == 2) {
        for (int f = 0; f < 2; ++f) {
          const float side = s.restAnkle[f].GetX() < 0.f ? 1.f : -1.f;
          off[f] = CVector3f(side * 0.4f * std::fabs(s.restAnkle[f].GetX()), -0.08f + 0.02f * f,
                             0.04f + 0.02f * std::sin(7.f * t + 1.6f * f));
          pitch[f] = -0.7f;
        }
      } else if (sVr.airJump == 1) {
        const float tuck = VrSmooth((t - 0.08f) / 0.2f) * (1.f - VrSmooth(sVr.fallTime / 0.3f));
        const float land = VrSmooth(sVr.fallTime / 0.3f);
        const CVector3f push[2] = {CVector3f(0.f, -0.04f, 0.f), CVector3f(0.f, -0.06f, 0.f)};
        const CVector3f tucked[2] = {CVector3f(0.f, 0.06f, 0.38f), CVector3f(0.f, -0.01f, 0.30f)};
        const CVector3f landing(0.f, 0.08f, 0.06f);
        for (int f = 0; f < 2; ++f) {
          off[f] = push[f] + (tucked[f] - push[f]) * tuck;
          off[f] = off[f] + (landing - off[f]) * land;
          pitch[f] = -0.6f + 0.3f * tuck + (0.1f - (-0.6f + 0.3f * tuck)) * land;
        }
      } else {
        for (int f = 0; f < 2; ++f) {
          off[f] = CVector3f(0.f, 0.f, 0.1f);
          pitch[f] = 0.f;
        }
      }
      const float ease = 1.f - std::exp(-in.dt / 0.08f);
      for (int f = 0; f < 2; ++f) {
        sVr.airModel[f] = sVr.airModel[f] + (s.restAnkle[f] + off[f] - sVr.airModel[f]) * ease;
        sVr.airPitch[f] += (pitch[f] - sVr.airPitch[f]) * ease;
        sVr.foot[f] = place.xf * (sVr.airModel[f] * upm);
      }
    }
    sVr.planted = true;
    sVr.stepping = -1;
    sVr.running = false;
    for (int f = 0; f < 2; ++f) {
      sVr.groundValid[f] = false;
      sVr.runWasStance[f] = false;
    }
    easeDrop(floorZ);
    if (fresh) {
      sVr.velocity = CVector3f::Zero();
      for (int f = 0; f < 2; ++f) {
        sVr.footPrev[f] = sVr.foot[f];
      }
    }
    return;
  }
  if (in.dt <= 0.f) {
    return;
  }
  const float speed = sVr.velocity.Magnitude() / upm;
  if (speed > kVrRunSpeed) {
    sVr.runSpeed = speed;
    sVr.runCycles = SamusRun::FromSpeed(speed).cyclesPerS;
    sVr.runPhase = Wrap(sVr.runPhase + sVr.runCycles * in.dt);
    sVr.runDt = in.dt;
    sVr.runDir = sVr.velocity * (1.f / sVr.velocity.Magnitude());
    const VrRunPose pose = VrRunWorld(place, sVr.runPhase, sVr.foot);
    if (terrain) {
      CVector3f dir = sVr.runDir;
      dir.SetZ(0.f);
      dir = dir.CanBeNormalized() ? dir.AsNormalized() : fwd;
      float lowest = 1e9f;
      for (int f = 0; f < 2; ++f) {
        if (pose.stance[f] && !sVr.runWasStance[f]) {
          float z = floorZ, p = 0.f;
          sVr.groundValid[f] = VrFootSupport(*mgr, sVr.foot[f], fwd, floorZ, upm, z, p);
          sVr.groundZ[f] = sVr.groundValid[f] ? z : floorZ;
          sVr.groundPitch[f] = sVr.groundValid[f] ? p : 0.f;
          sVr.groundValid[f] = true;
        } else if (!pose.stance[f] && sVr.runWasStance[f]) {
          sVr.runToeZ[f] = sVr.groundValid[f] ? sVr.groundZ[f] : floorZ;
        }
        if (!pose.stance[f]) {
          if (!sVr.runWasStance[f] && !sVr.groundValid[f]) {
            sVr.runToeZ[f] = floorZ;
          }
          if (!sVr.running || sVr.runWasStance[f] || sVr.stepTicks - sVr.runSampledAt[f] > 1u ||
              ((sVr.stepTicks + unsigned(f)) & 1u) == 0u) {
            sVr.runSampledAt[f] = sVr.stepTicks;
            const float footPhase = Wrap(sVr.runPhase + 0.5f * f);
            const float timeLeft = (1.f - footPhase) / std::max(sVr.runCycles, 0.1f);
            CVector3f land[2];
            VrRunWorld(place, Wrap(-0.5f * f), land);
            const CVector3f landSpot = land[f] + sVr.velocity * timeLeft;
            float z = floorZ, p = 0.f;
            if (!VrFootSupport(*mgr, landSpot, fwd, floorZ, upm, z, p)) {
              z = floorZ;
              p = 0.f;
            }
            sVr.runLandZ[f] = z;
            sVr.runLandPitch[f] = p;
            sVr.runPathZ[f] = VrPathTop(*mgr, sVr.foot[f], dir, 0.17f + 0.08f * speed, floorZ, upm);
          }
        }
        sVr.runWasStance[f] = pose.stance[f];
        if (pose.stance[f] && pose.u[f] < 0.75f) {
          lowest = std::min(lowest, sVr.groundZ[f]);
        } else if (!pose.stance[f] && pose.u[f] > 0.75f) {
          lowest = std::min(lowest, sVr.runLandZ[f]);
        }
        float pitch = 0.f;
        sVr.foot[f].SetZ(sVr.foot[f].GetZ() + VrRunTerrain(f, pose, floorZ, upm, pitch));
      }
      easeDrop(lowest < 1e8f ? lowest : floorZ);
    } else {
      easeDrop(floorZ);
    }
    sVr.stepping = -1;
    sVr.running = true;
    return;
  }
  if (sVr.running) {
    sVr.running = false;
    for (int f = 0; f < 2; ++f) {
      sVr.foot[f].SetZ(rest[f].GetZ());
      sVr.groundValid[f] = false;
      sVr.runWasStance[f] = false;
    }
  }
  const float stepTime = std::max(std::min(in.stepTime - 0.02f * speed, in.stepTime), 0.1f);
  const auto target = [&](int f) { return rest[f] + sVr.velocity * (0.5f * stepTime); };
  const auto flat = [](const CVector3f& a) { return CVector3f(a.GetX(), a.GetY(), 0.f); };
  if (sVr.stepping < 0) {
    float worst = in.stepDistance * upm;
    for (int f = 0; f < 2; ++f) {
      const float off = flat(sVr.foot[f] - rest[f]).Magnitude();
      if (off > worst) {
        worst = off;
        sVr.stepping = f;
      }
    }
    if (sVr.stepping >= 0) {
      sVr.stepFrom[sVr.stepping] = sVr.foot[sVr.stepping];
      sVr.stepFromPitch = sVr.groundValid[sVr.stepping] ? sVr.groundPitch[sVr.stepping] : 0.f;
      sVr.stepT = 0.f;
    }
  }
  if (sVr.stepping >= 0) {
    const int f = sVr.stepping;
    sVr.stepT = std::min(sVr.stepT + in.dt / stepTime, 1.f);
    const float t = sVr.stepT * sVr.stepT * (3.f - 2.f * sVr.stepT);
    CVector3f to = target(f);
    float arc = in.stepLift * upm;
    if (terrain) {
      float z = floorZ, p = 0.f;
      if (!VrFootSupport(*mgr, to, fwd, floorZ, upm, z, p)) {
        z = floorZ;
        p = 0.f;
      }
      sVr.stepToZ = z;
      sVr.stepToPitch = p;
      to.SetZ(z + ankleH[f]);
      arc += 0.6f * std::max(0.f, z - (sVr.stepFrom[f].GetZ() - ankleH[f]));
    }
    sVr.foot[f] = sVr.stepFrom[f] + (to - sVr.stepFrom[f]) * t + CVector3f(0.f, 0.f, std::sin(3.14159265f * sVr.stepT) * arc);
    if (sVr.stepT >= 1.f) {
      sVr.foot[f] = to;
      sVr.stepping = -1;
      if (terrain) {
        sVr.groundZ[f] = sVr.stepToZ;
        sVr.groundPitch[f] = sVr.stepToPitch;
        sVr.groundValid[f] = true;
      }
    }
  }
  float lowest = 1e9f;
  for (int f = 0; f < 2; ++f) {
    if (f == sVr.stepping) {
      if (terrain && sVr.stepT > 0.75f) {
        lowest = std::min(lowest, sVr.stepToZ);
      }
      continue;
    }
    if (terrain && !sVr.groundValid[f]) {
      float z = floorZ, p = 0.f;
      if (!VrFootSupport(*mgr, sVr.foot[f], fwd, floorZ, upm, z, p)) {
        z = floorZ;
        p = 0.f;
      }
      sVr.groundZ[f] = z;
      sVr.groundPitch[f] = p;
      sVr.groundValid[f] = true;
    }
    sVr.foot[f].SetZ(terrain ? sVr.groundZ[f] + ankleH[f] : rest[f].GetZ());
    if (terrain) {
      lowest = std::min(lowest, sVr.groundZ[f]);
    }
  }
  easeDrop(lowest < 1e8f ? lowest : floorZ);
}

void VrBindPose(CAnimData& data, Pose& out) {
  const CCharLayoutInfo& layout = **data.GetPoseBuilder().CharLayoutInfo();
  for (const CSegId& seg : s.segs) {
    out.rot[seg.val()] = CQuaternion::NoRotation();
    out.off[seg.val()] = layout.GetFromParentUnrotated(seg);
  }
}

CSegId VrSeg(const CCharLayoutInfo& layout, const char* name) {
  return layout.GetSegIdFromString(rstl::string_l(name));
}

void FindVrBones(CAnimData& data) {
  const CCharLayoutInfo& layout = *data.GetCharLayoutInfo();
  sVrGripReuse.valid = false;
  sVr.lShoulder = VrSeg(layout, "L_shoulder");
  sVr.lElbow = VrSeg(layout, "L_elbow");
  sVr.lWrist = VrSeg(layout, "L_wrist");
  sVr.rShoulder = VrSeg(layout, "R_shoulder");
  sVr.rElbow = VrSeg(layout, "R_elbow");
  sVr.lCollar = VrSeg(layout, "L_collar");
  sVr.rCollar = VrSeg(layout, "R_collar");
  sVr.neck = VrSeg(layout, "Neck_1");
  sVr.head = VrSeg(layout, "Head_1");
  sVr.handPoint = VrSeg(layout, "L_middle_1");
  if (sVr.handPoint == CSegId::Invalid()) {
    sVr.handPoint = sVr.lWrist;
  }
  sVr.eye = VrSeg(layout, "Visor_LCTR");
  if (sVr.eye == CSegId::Invalid()) {
    sVr.eye = sVr.head;
  }
  const CSegId need[] = {sVr.lShoulder, sVr.lElbow, sVr.lWrist, sVr.rShoulder, sVr.rElbow, sVr.head, sVr.eye};
  sVr.bones = s.legs && s.hips != CSegId::Invalid();
  for (const CSegId& seg : need) {
    sVr.bones = sVr.bones && seg != CSegId::Invalid();
  }
  sVr.bones = sVr.bones && IsAncestor(layout, sVr.lShoulder, sVr.lElbow) && IsAncestor(layout, sVr.lElbow, sVr.lWrist) &&
              IsAncestor(layout, sVr.rShoulder, sVr.rElbow);
  sVr.haveFingers = true;
  for (int i = 0; i < SamusHand::kJointCount; ++i) {
    sVr.fingers[i] = VrSeg(layout, SamusHand::kJointNames[i]);
    sVr.haveFingers = sVr.haveFingers && sVr.fingers[i] != CSegId::Invalid() && sVr.fingers[i].val() < kSegs;
  }
  CVector3f ls = CVector3f::Zero();
  if (sVr.bones) {
    VrBindPose(data, sAcc);
    ApplyPose(data, sAcc);
    sVr.eyeRest = SegPosition(data, sVr.eye);
    sVr.hipsRest = SegPosition(data, s.hips);
    sVr.bindHipR = layout.GetReferenceStanceOffset(s.leg[1][0]);
    ls = SegPosition(data, sVr.lShoulder);
    for (int f = 0; f < 2; ++f) {
      const CVector3f a = layout.GetReferenceStanceOffset(s.leg[f][2]);
      const CVector3f b = layout.GetReferenceStanceOffset(s.leg[f][3]);
      sVr.bindAnkle[f] = {a.GetX(), a.GetY(), a.GetZ()};
      sVr.bindBall[f] = {b.GetX(), b.GetY(), b.GetZ()};
    }
    PortLog::Write("[vr] body: run joints: L ankle (%.4f, %.4f, %.4f) ball (%.4f, %.4f, %.4f); R ankle (%.4f, %.4f, "
                   "%.4f) ball (%.4f, %.4f, %.4f)\n",
                   sVr.bindAnkle[0].x, sVr.bindAnkle[0].y, sVr.bindAnkle[0].z, sVr.bindBall[0].x, sVr.bindBall[0].y,
                   sVr.bindBall[0].z, sVr.bindAnkle[1].x, sVr.bindAnkle[1].y, sVr.bindAnkle[1].z, sVr.bindBall[1].x,
                   sVr.bindBall[1].y, sVr.bindBall[1].z);
  }
  SubtreeTable(layout, sVr.neck != CSegId::Invalid() ? sVr.neck : sVr.head, sVr.underNeck);
  SubtreeTable(layout, sVr.lWrist, sVr.underLWrist);
  SubtreeTable(layout, sVr.rElbow, sVr.underRElbow);
  sVr.built = s.body.get();
  PortLog::Write("[vr] body: bones %s, fingers %s; bind eye (%.3f, %.3f, %.3f), left shoulder (%.3f, %.3f, %.3f) "
                 "model m\n",
                 sVr.bones ? "found" : "MISSING", sVr.haveFingers ? "found" : "MISSING", sVr.eyeRest.GetX(), sVr.eyeRest.GetY(), sVr.eyeRest.GetZ(), ls.GetX(),
                 ls.GetY(), ls.GetZ());
}

void VrArmIk(CAnimData& data, CSegId shoulderSeg, CSegId elbowSeg, CSegId endSeg, const CVector3f& target,
             const CVector3f& poleHint) {
  CHierarchyPoseBuilder& pb = data.PoseBuilder();
  const CCharLayoutInfo& layout = *data.GetCharLayoutInfo();
  const CVector3f shoulder = SegPosition(data, shoulderSeg);
  const CVector3f elbow = SegPosition(data, elbowSeg);
  const CVector3f hand = SegPosition(data, endSeg);
  const CVector3f upper = elbow - shoulder;
  const CVector3f fore = hand - elbow;
  const CVector3f line = target - shoulder;
  if (!upper.CanBeNormalized() || !fore.CanBeNormalized() || !line.CanBeNormalized()) {
    return;
  }
  const float l1 = upper.Magnitude();
  const float l2 = fore.Magnitude();
  const CVector3f dir = line.AsNormalized();
  const float reach = std::clamp(line.Magnitude(), std::fabs(l1 - l2) + 0.02f * (l1 + l2), 0.999f * (l1 + l2));
  const float along = (l1 * l1 - l2 * l2 + reach * reach) / (2.f * reach);
  const float out = std::sqrt(std::max(l1 * l1 - along * along, 0.f));
  CVector3f pole = poleHint - dir * CVector3f::Dot(poleHint, dir);
  if (!pole.CanBeNormalized()) {
    const CVector3f down(0.f, 0.f, -1.f);
    pole = down - dir * CVector3f::Dot(down, dir);
    if (!pole.CanBeNormalized()) {
      pole = CVector3f(0.f, -1.f, 0.f);
    }
  }
  pole = pole.AsNormalized();
  const CVector3f wantElbow = shoulder + dir * along + pole * out;
  const CVector3f wantHand = shoulder + dir * reach;
  const CVector3f wantUpper = (wantElbow - shoulder).AsNormalized();
  CQuaternion turn = CQuaternion::ShortestRotationArc(upper.AsNormalized(), wantUpper);
  const CVector3f bend = turn.Transform(fore);
  const CVector3f bendSide = bend - wantUpper * CVector3f::Dot(bend, wantUpper);
  const CVector3f wantFore = wantHand - wantElbow;
  const CVector3f wantSide = wantFore - wantUpper * CVector3f::Dot(wantFore, wantUpper);
  if (bendSide.Magnitude() > 0.05f * l2 && wantSide.CanBeNormalized()) {
    turn = CQuaternion::ShortestRotationArc(bendSide.AsNormalized(), wantSide.AsNormalized()) * turn;
  }
  TurnSeg(pb, layout, shoulderSeg, pb.GetSegRotation(shoulderSeg), turn);
  const CVector3f pivot = SegPosition(data, elbowSeg);
  const CVector3f nowFore = SegPosition(data, endSeg) - pivot;
  const CVector3f toHand = wantHand - pivot;
  if (nowFore.CanBeNormalized() && toHand.CanBeNormalized()) {
    TurnSeg(pb, layout, elbowSeg, pb.GetSegRotation(elbowSeg),
            CQuaternion::ShortestRotationArc(nowFore.AsNormalized(), toHand.AsNormalized()));
  }
}

void VrCollarFollow(CAnimData& data, CSegId collarSeg, CSegId shoulderSeg, const CVector3f& target,
                    float follow = 0.25f, float limitDeg = 20.f) {
  if (collarSeg == CSegId::Invalid() || shoulderSeg == CSegId::Invalid()) {
    return;
  }
  CHierarchyPoseBuilder& pb = data.PoseBuilder();
  const CCharLayoutInfo& layout = *data.GetCharLayoutInfo();
  const CVector3f collar = SegPosition(data, collarSeg);
  const CVector3f shoulder = SegPosition(data, shoulderSeg);
  const CVector3f from = shoulder - collar;
  const CVector3f to = shoulder + (target - shoulder) * follow - collar;
  if (!from.CanBeNormalized() || !to.CanBeNormalized()) {
    return;
  }
  const CVector3f a = from.AsNormalized();
  const CVector3f b = to.AsNormalized();
  const float angle = std::acos(std::clamp(CVector3f::Dot(a, b), -1.f, 1.f));
  if (angle < 1e-4f) {
    return;
  }
  const float limit = limitDeg * (3.14159265f / 180.f);
  const CQuaternion turn = CQuaternion::ShortestRotationArc(a, b);
  TurnSeg(pb, layout, collarSeg, pb.GetSegRotation(collarSeg),
          angle > limit ? CQuaternion::Slerp(CQuaternion::NoRotation(), turn, limit / angle) : turn);
}

void VrCollapse(CAnimData& data, CSegId seg, bool keepSeg, CSegId at, const bool* under) {
  using Map = TSegIdMapVariableSize< CPoseAsTransforms::CElementType >;
  Map& map = const_cast< Map& >(data.GetPose().GetTransforms());
  if (seg == CSegId::Invalid() || !map.ContainsDataFor(seg)) {
    return;
  }
  const CSegId where = at != CSegId::Invalid() && map.ContainsDataFor(at) ? at : seg;
  const CPoseAsTransforms::CElementType gone(CMatrix3f::Scale(1e-3f), map.GetElementAt(where).GetOffset());
  for (CSegId id = map.GetFirstElementPresent(); id != CSegId::Null(); id = map.GetIdAfter(id)) {
    if ((id == seg && !keepSeg) || under[id.val()]) {
      map.AccessElement(map.GetStorageIndex(id)) = gone;
    }
  }
}

void VrDrawNeckCap(const CVector3f& centre, const CVector3f& up, float r, float r2, float depth) {
  CVector3f side = CVector3f::Cross(up, CVector3f(1.f, 0.f, 0.f));
  if (!side.CanBeNormalized()) {
    side = CVector3f::Cross(up, CVector3f(0.f, 1.f, 0.f));
  }
  side = side.AsNormalized();
  const CVector3f side2 = CVector3f::Cross(up, side).AsNormalized();
  static const GXVtxDescList kCapVtx[] = {
      {GX_VA_POS, GX_DIRECT},
      {GX_VA_CLR0, GX_DIRECT},
      {GX_VA_NULL, GX_NONE},
  };
  CGX::SetVtxDescv(kCapVtx);
  CGX::SetNumChans(1);
  CGX::SetNumTevStages(1);
  CGX::SetChanCtrl(CGX::Channel0, false, GX_SRC_VTX, GX_SRC_VTX, GX_LIGHT_NULL, GX_DF_NONE, GX_AF_NONE);
  CGX::SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR);
  CGX::SetNumTexGens(0);
  CGX::SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR0A0);
  CGX::SetZMode(true, GX_LEQUAL, true);
  CGraphics::SetTevOp(kTS_Stage0, CGraphics::kEnvPassthru);
  CGraphics::SetTevOp(kTS_Stage1, CGraphics::kEnvPassthru);
  const ERglCullMode cullBefore = CGraphics::GetCullMode();
  CGraphics::SetCullMode(kCM_None);
  CGraphics::SetModelMatrix(CTransform4f::Identity());
  constexpr int kSegs = 20;
  const uint black = 0x000000FFu;
  struct RingTrig {
    float cs[kSegs];
    float sn[kSegs];
  };
  static const RingTrig kRing = [] {
    RingTrig t;
    for (int i = 0; i < kSegs; ++i) {
      const float a = 2.f * 3.14159265f * float(i % kSegs) / float(kSegs);
      t.cs[i] = std::cos(a);
      t.sn[i] = std::sin(a);
    }
    return t;
  }();
  const auto ring = [&](int i, float radius, float down) {
    return centre + side * (radius * kRing.cs[i % kSegs]) + side2 * (radius * kRing.sn[i % kSegs]) - up * down;
  };
  const auto vertex = [&](const CVector3f& p) {
    GXPosition3f32(p.GetX(), p.GetY(), p.GetZ());
    GXColor1u32(black);
  };
  CGX::Begin(GX_TRIANGLES, GX_VTXFMT0, kSegs * 3);
  for (int i = 0; i < kSegs; ++i) {
    vertex(centre);
    vertex(ring(i, r, 0.f));
    vertex(ring(i + 1, r, 0.f));
  }
  CGX::End();
  CGX::Begin(GX_TRIANGLESTRIP, GX_VTXFMT0, (kSegs + 1) * 2);
  for (int i = 0; i <= kSegs; ++i) {
    vertex(ring(i, r, 0.f));
    vertex(ring(i, r2, depth));
  }
  CGX::End();
  CGraphics::SetCullMode(cullBefore);
}

bool VrBodyReady() { return s.body && s.animating && s.legs && sVr.bones && sVr.built == s.body.get(); }

struct VrRain {
  std::unique_ptr<CRainSplashGenerator> arms;
  std::unique_ptr<CRainSplashGenerator> body;
  bool wantArms = false;
  bool wantBody = false;
  int armZones = 0;
  CVector3f zoneA[2];
  CVector3f zoneB[2];
  float zoneRadius[2] = {};
  int hiddenCount = 0;
  CVector3f hidden[4];
  float hiddenRadius[4] = {};
  float upm = 1.55f;
  int numNormals = 0;
  int normalStride = 12;
  uint32_t seed = 0x2545F491u;
  int loggedFor = -1;
};
VrRain sVrRain;

float SegmentDistanceSq(const CVector3f& p, const CVector3f& a, const CVector3f& b) {
  const CVector3f ab = b - a;
  const float len = ab.MagSquared();
  const float t = len > 1e-10f ? std::clamp(CVector3f::Dot(p - a, ab) / len, 0.f, 1.f) : 0.f;
  return (p - (a + ab * t)).MagSquared();
}

void VrRainPoints(void*, const CVector3f* positions, const CVector3f*, int count) {
  VrRain& r = sVrRain;
  if (count <= 0) {
    return;
  }
  const uchar* normalBase = reinterpret_cast<const uchar*>(positions) + ((size_t(count) * 12u + 31u) & ~size_t(31));
  const bool normals = r.numNormals == count && r.normalStride >= 12;
  if (r.loggedFor != count) {
    r.loggedFor = count;
    PortLog::Write("[vr] body rain: %d skinned points, %d normals x%d bytes (%s)\n", count, r.numNormals,
                   r.normalStride, normals ? "per point" : "not per point: all up");
  }
  constexpr int kKeep = 48;
  static CVector3f armPts[kKeep], armNrm[kKeep], bodyPts[kKeep], bodyNrm[kKeep];
  int arms = 0, body = 0;
  const bool fillArms = r.wantArms && r.armZones > 0;
  const bool fillBody = r.wantBody;
  for (int tries = 0; tries < 1024 && ((fillArms && arms < kKeep) || (fillBody && body < kKeep)); ++tries) {
    r.seed = r.seed * 1664525u + 1013904223u;
    const int i = int((r.seed >> 8) % uint32_t(count));
    const CVector3f p = positions[i];
    CVector3f n = CVector3f::Up();
    if (normals) {
      const float* f = reinterpret_cast<const float*>(normalBase + size_t(i) * size_t(r.normalStride));
      n = CVector3f(f[0], f[1], f[2]);
      const float length = n.Magnitude();
      if (!(length > 1e-6f) || n.GetZ() < 0.f) {
        continue;
      }
      n = n * (1.f / length);
    }
    bool hiddenPart = false;
    for (int h = 0; h < r.hiddenCount && !hiddenPart; ++h) {
      hiddenPart = (p - r.hidden[h]).MagSquared() < r.hiddenRadius[h] * r.hiddenRadius[h];
    }
    if (hiddenPart) {
      continue;
    }
    bool inArms = false;
    for (int z = 0; z < r.armZones && !inArms; ++z) {
      inArms = SegmentDistanceSq(p, r.zoneA[z], r.zoneB[z]) < r.zoneRadius[z] * r.zoneRadius[z];
    }
    if (inArms) {
      if (r.wantArms && arms < kKeep) {
        armPts[arms] = p * r.upm;
        armNrm[arms++] = n;
      }
    } else if (r.wantBody && body < kKeep) {
      bodyPts[body] = p * r.upm;
      bodyNrm[body++] = n;
    }
  }
  if (arms > 0) {
    r.arms->GeneratePoints(armPts, armNrm, arms);
  }
  if (body > 0) {
    r.body->GeneratePoints(bodyPts, bodyNrm, body);
  }
}
}

bool VrBodyWanted() { return sVr.in.load; }

struct VrLegCapsules {
  bool valid = false;
  int frame = -100;
  CVector3f a[2][2], b[2][2];
  CVector3f aWorld[2][2], bWorld[2][2];
  float r[2][2] = {};
  float rWorld[2][2] = {};
};
static VrLegCapsules sVrLegs;

void SetVrBody(const VrBodyInputs& in, const CStateManager* mgr) {
  if (in.show && !sVr.in.show) {
    sVr.frames = 0;
    sVr.handFrame = -1;
    sVrLegs.valid = false;
  } else if (!in.show && sVr.in.show && sVr.frames >= 0) {
    PortLog::Write("[vr] body: drawn %d frames\n", sVr.frames);
    sVr.frames = -1;
  }
  sVr.in = in;
  sVr.in.show = in.show && in.load;
  ++sVrAnchor.ticksSinceDraw;
  if (!in.leftOnCannon) {
    sVrAnchor.set = false;
    sVrAnchor.gap = -1.f;
  }
  if (s.body && s.animating && sVr.built != s.body.get()) {
    FindVrBones(*s.body->AnimationData());
    sVr.planted = false;
  }
  if (mgr != nullptr && in.dt > 0.f && sVr.in.show) {
    if (!sVrRain.arms) {
      sVrRain.arms.reset(new CRainSplashGenerator(CVector3f(1.f, 1.f, 1.f), 20, 2, 0.f, 0.125f));
      sVrRain.body.reset(new CRainSplashGenerator(CVector3f(1.f, 1.f, 1.f), 40, 3, 0.f, 0.125f));
    }
    sVrRain.arms->Update(in.dt, const_cast<CStateManager&>(*mgr));
    sVrRain.body->Update(in.dt, const_cast<CStateManager&>(*mgr));
  }
  if (sVr.in.show && VrBodyReady()) {
    VrStepFeet(sVr.in, mgr);
    sVr.runWeight = std::clamp(sVr.runWeight + (sVr.running ? 4.f : -4.f) * in.dt, 0.f, 1.f);
  } else {
    sVr.planted = false;
    sVr.running = false;
    sVr.runWeight = 0.f;
  }
}

bool VrBodyShown() { return sVr.in.show && VrBodyReady() && !PortThirdPerson::Active(); }

bool VrBodyHandAnchorGap(float& metres) {
  if (!sVrAnchor.set || sVrAnchor.gap < 0.f || sVrAnchor.ticksSinceDraw > 3) {
    return false;
  }
  metres = sVrAnchor.gap;
  return true;
}

static CQuaternion VrWristFromGrip(const CVector3f& r, const CVector3f& f, const CVector3f& u) {
  static const CQuaternion kWristFromGrip(0.754157f, 0.0818f, -0.6384f, -0.130389f);
  return (CQuaternion::FromMatrix(CTransform4f::FromColumns(r, f, u, CVector3f::Zero())).BuildNormalized() *
          kWristFromGrip)
      .BuildNormalized();
}

static float VrCannonLocalPerMetre(const CTransform4f& cannon, float upm) {
  const float worldPerLocal = cannon.Rotate(CVector3f(0.f, 1.f, 0.f)).Magnitude();
  return worldPerLocal > 1e-6f ? upm / worldPerLocal : 0.f;
}

static bool VrCannonSurface(int suit, float y, float theta, float& radius) {
  const SamusGrip::CannonShape& c = SamusGrip::kCannon[std::clamp(suit, 0, 3)];
  if (c.y1 <= c.y0 || y < c.y0 || y > c.y1) {
    return false;
  }
  const float fs = std::clamp((y - c.y0) / (c.y1 - c.y0) * float(SamusGrip::kStations) - 0.5f, 0.f,
                              float(SamusGrip::kStations - 1));
  const int s0 = int(fs);
  const int s1 = std::min(s0 + 1, SamusGrip::kStations - 1);
  const float ts = fs - float(s0);
  float fa = theta / 6.28318531f * float(SamusGrip::kAngles) - 0.5f;
  fa -= std::floor(fa / float(SamusGrip::kAngles)) * float(SamusGrip::kAngles);
  const int a0 = int(fa) % SamusGrip::kAngles;
  const int a1 = (a0 + 1) % SamusGrip::kAngles;
  const float ta = fa - std::floor(fa);
  const float r0 = c.r[s0][a0] + (c.r[s0][a1] - c.r[s0][a0]) * ta;
  const float r1 = c.r[s1][a0] + (c.r[s1][a1] - c.r[s1][a0]) * ta;
  radius = r0 + (r1 - r0) * ts;
  return true;
}

static float VrCapsuleDepth(int suit, const CTransform4f& modelToLocal, float localPerModel,
                            const SamusGrip::FingerJoint& j, const CVector3f& start, const CVector3f& end) {
  const CVector3f a = modelToLocal * start;
  const CVector3f b = modelToLocal * end;
  const float rad = j.radius * localPerModel;
  float deepest = -1e9f;
  for (int i = 0; i <= 4; ++i) {
    const CVector3f p = a + (b - a) * (float(i) * 0.25f);
    float surface = 0.f;
    if (!VrCannonSurface(suit, p.GetY(), std::atan2(p.GetZ(), p.GetX()), surface)) {
      continue;
    }
    deepest = std::max(deepest, surface + rad - std::sqrt(p.GetX() * p.GetX() + p.GetZ() * p.GetZ()));
  }
  return deepest;
}

struct VrHandObstacles {
  bool cannon = false;
  CTransform4f modelToLocal = CTransform4f::Identity();
  float localPerModel = 0.f;
  int legs = 0;
  CVector3f legA[4], legB[4];
  float legR[4] = {};
  bool wall = false;
  CVector3f wallPoint = CVector3f::Zero(), wallNormal = CVector3f(0.f, 0.f, 1.f);
  bool Any() const { return cannon || legs > 0 || wall; }
};

static CVector3f VrClosestOnSegment(const CVector3f& p, const CVector3f& a, const CVector3f& b) {
  const CVector3f ab = b - a;
  const float len2 = ab.MagSquared();
  float t = len2 > 1e-10f ? CVector3f::Dot(p - a, ab) / len2 : 0.f;
  t = std::clamp(t, 0.f, 1.f);
  return a + ab * t;
}

static float VrObstacleDepth(int suit, const VrHandObstacles& o, const SamusGrip::FingerJoint& j,
                             const CVector3f& jointPos, const CQuaternion& jointRot, const CVector3f& ref) {
  const CVector3f start = jointPos + jointRot.Transform(CVector3f(j.start[0], j.start[1], j.start[2]) - ref);
  const CVector3f end = start + jointRot.Transform(CVector3f(j.axis[0], j.axis[1], j.axis[2]) * j.length);
  float deepest = -1e9f;
  if (o.cannon && o.localPerModel > 0.f) {
    deepest = VrCapsuleDepth(suit, o.modelToLocal, o.localPerModel, j, start, end) / o.localPerModel;
  }
  if (o.legs == 0 && !o.wall) {
    return deepest;
  }
  for (int i = 0; i <= 4; ++i) {
    const CVector3f p = start + (end - start) * (float(i) * 0.25f);
    for (int c = 0; c < o.legs; ++c) {
      deepest = std::max(deepest, j.radius + o.legR[c] - (p - VrClosestOnSegment(p, o.legA[c], o.legB[c])).Magnitude());
    }
    if (o.wall) {
      deepest = std::max(deepest, j.radius - CVector3f::Dot(p - o.wallPoint, o.wallNormal));
    }
  }
  return deepest;
}

static CVector3f VrHandPushOut(int suit, const VrHandObstacles& o, const CVector3f& wrist, const CVector3f& palm,
                               float radius) {
  CVector3f push = CVector3f::Zero();
  const CTransform4f localToModel = o.cannon ? o.modelToLocal.GetInverse() : CTransform4f::Identity();
  for (int pass = 0; pass < 2; ++pass) {
    for (int k = 0; k < 2; ++k) {
      const CVector3f p = (k == 0 ? wrist : palm) + push;
      for (int c = 0; c < o.legs; ++c) {
        const CVector3f q = VrClosestOnSegment(p, o.legA[c], o.legB[c]);
        const CVector3f d = p - q;
        const float dist = d.Magnitude();
        const float need = radius + o.legR[c];
        if (dist < need) {
          push = push + (dist > 1e-5f ? d * (1.f / dist) : CVector3f(-1.f, 0.f, 0.f)) * (need - dist);
        }
      }
      if (o.cannon && o.localPerModel > 0.f) {
        const CVector3f l = o.modelToLocal * p;
        float surface = 0.f;
        if (VrCannonSurface(suit, l.GetY(), std::atan2(l.GetZ(), l.GetX()), surface)) {
          const float rr = std::sqrt(l.GetX() * l.GetX() + l.GetZ() * l.GetZ());
          const float needL = surface + radius * o.localPerModel;
          if (rr < needL) {
            const float ux = rr > 1e-5f ? l.GetX() / rr : -1.f;
            const float uz = rr > 1e-5f ? l.GetZ() / rr : 0.f;
            const CVector3f out = localToModel * CVector3f(ux * needL, l.GetY(), uz * needL);
            push = push + (out - p);
          }
        }
      }
    }
  }
  return push;
}

static float VrCannonMaxRadius(int suit) {
  static float sMost[4] = {-1.f, -1.f, -1.f, -1.f};
  const int si = std::clamp(suit, 0, 3);
  if (sMost[si] < 0.f) {
    float most = 0.f;
    for (const auto& row : SamusGrip::kCannon[si].r) {
      for (const float r : row) {
        most = std::max(most, r);
      }
    }
    sMost[si] = most;
  }
  return sMost[si];
}

static void VrGripCannonFingers(CAnimData& data, int suit, SamusHand::HandDeg& deg, const VrHandObstacles& obs,
                                float curlOut = 0.f, VrGripReuse* reuse = nullptr) {
  const CTransform4f& modelToLocal = obs.modelToLocal;
  const float localPerModel = obs.localPerModel;
  CHierarchyPoseBuilder& pb = data.PoseBuilder();
  const CCharLayoutInfo& layout = *data.GetCharLayoutInfo();
  const int si = std::clamp(suit, 0, 3);
  const SamusGrip::FingerJoint* fj = SamusGrip::kFinger[si];
  const SamusHand::Suit hs = SamusHand::Suit(si);
  const bool cannonObs = obs.cannon && localPerModel > 0.f;
  CVector3f parentPosOf[5];
  CQuaternion parentRotOf[5];
  for (int f = 0; f < 5; ++f) {
    const CSegId parent = layout.GetOriginalParent(sVr.fingers[2 * f]);
    parentPosOf[f] = SegPosition(data, parent);
    parentRotOf[f] = ModelRotation(pb, layout, parent);
  }
  float frame[5][12] = {};
  const bool reusable = reuse != nullptr && cannonObs && obs.legs == 0 && !obs.wall && curlOut <= 0.f;
  if (reusable) {
    for (int f = 0; f < 5; ++f) {
      const CVector3f col[4] = {modelToLocal.Rotate(parentRotOf[f].Transform(CVector3f(1.f, 0.f, 0.f))),
                                modelToLocal.Rotate(parentRotOf[f].Transform(CVector3f(0.f, 1.f, 0.f))),
                                modelToLocal.Rotate(parentRotOf[f].Transform(CVector3f(0.f, 0.f, 1.f))),
                                modelToLocal * parentPosOf[f]};
      for (int a = 0; a < 4; ++a) {
        frame[f][3 * a] = col[a].GetX();
        frame[f][3 * a + 1] = col[a].GetY();
        frame[f][3 * a + 2] = col[a].GetZ();
      }
    }
    bool same = reuse->valid && reuse->suit == si &&
                std::fabs(reuse->localPerModel - localPerModel) <= 5e-4f * localPerModel;
    for (int f = 0; f < 5 && same; ++f) {
      for (int i = 0; i < 12 && same; ++i) {
        same = std::fabs(reuse->frame[f][i] - frame[f][i]) <= (i < 9 ? 5e-4f : 1e-4f) * localPerModel;
      }
    }
    for (int j = 0; j < SamusHand::kJointCount && same; ++j) {
      same = std::fabs(reuse->in.j[j].flex - deg.j[j].flex) <= 0.05f &&
             std::fabs(reuse->in.j[j].spread - deg.j[j].spread) <= 0.05f &&
             std::fabs(reuse->in.j[j].twist - deg.j[j].twist) <= 0.05f;
    }
    if (same) {
      for (int j = 0; j < SamusHand::kJointCount; ++j) {
        deg.j[j].flex = reuse->out[j];
      }
      return;
    }
    reuse->valid = false;
    reuse->in = deg;
  }
  float cannonTop = 0.f;
  float localStretch = 0.f;
  if (cannonObs) {
    const CVector3f col[3] = {modelToLocal.Rotate(CVector3f(1.f, 0.f, 0.f)),
                              modelToLocal.Rotate(CVector3f(0.f, 1.f, 0.f)),
                              modelToLocal.Rotate(CVector3f(0.f, 0.f, 1.f))};
    float most = 0.f;
    for (int a = 0; a < 3; ++a) {
      float sum = 0.f;
      for (int b = 0; b < 3; ++b) {
        sum += std::fabs(CVector3f::Dot(col[a], col[b]));
      }
      if (sum > most || sum != sum) {
        most = sum;
      }
    }
    localStretch = std::sqrt(most);
    cannonTop = VrCannonMaxRadius(suit);
  }
  for (int f = 0; f < 5; ++f) {
    const int k = 2 * f;
    const int m = 2 * f + 1;
    const CSegId ks = sVr.fingers[k];
    const CSegId ms = sVr.fingers[m];
    const CSegId parent = layout.GetOriginalParent(ks);
    const CVector3f parentPos = parentPosOf[f];
    const CQuaternion parentRot = parentRotOf[f];
    const CVector3f refParent = layout.GetReferenceStanceOffset(parent);
    const CVector3f refK = layout.GetReferenceStanceOffset(ks);
    const CVector3f refM = layout.GetReferenceStanceOffset(ms);
    const CVector3f kPos = parentPos + parentRot.Transform(refK - refParent);
    const float kTarget = deg.j[k].flex;
    const float mTarget = deg.j[m].flex;
    const float kStart = std::min(kTarget, fj[k].openDeg);
    const float mStart = std::min(mTarget, fj[m].openDeg);
    bool kOn = kTarget > kStart;
    bool mOn = mTarget > mStart;
    if (!kOn && !mOn && curlOut <= 0.f) {
      continue;
    }
    {
      const float reachK = (CVector3f(fj[k].start[0], fj[k].start[1], fj[k].start[2]) - refK).Magnitude() +
                           (CVector3f(fj[k].axis[0], fj[k].axis[1], fj[k].axis[2]) * fj[k].length).Magnitude();
      const float reachM = (refM - refK).Magnitude() +
                           (CVector3f(fj[m].start[0], fj[m].start[1], fj[m].start[2]) - refM).Magnitude() +
                           (CVector3f(fj[m].axis[0], fj[m].axis[1], fj[m].axis[2]) * fj[m].length).Magnitude();
      const float reach =
          1.1f * std::max(reachK, reachM) * std::max(CQuaternion::Dot(parentRot, parentRot), 1.f) + 0.01f;
      const float rad = std::max(fj[k].radius, fj[m].radius);
      bool clear = true;
      if (cannonObs) {
        const CVector3f l = modelToLocal * kPos;
        clear = std::sqrt(l.GetX() * l.GetX() + l.GetZ() * l.GetZ()) >
                cannonTop + rad * localPerModel + reach * localStretch;
      }
      for (int c = 0; c < obs.legs && clear; ++c) {
        clear = (kPos - VrClosestOnSegment(kPos, obs.legA[c], obs.legB[c])).Magnitude() > reach + rad + obs.legR[c];
      }
      if (clear && obs.wall) {
        clear = CVector3f::Dot(kPos - obs.wallPoint, obs.wallNormal) > reach + rad;
      }
      if (clear) {
        deg.j[k].flex = kOn ? kStart + (kTarget - kStart) * 1.f : kStart;
        deg.j[m].flex = mOn ? mStart + (mTarget - mStart) * 1.f : mStart;
        continue;
      }
    }
    const SamusHand::FlexJoint flexK = SamusHand::FlexJointSetup(hs, k, deg.j[k]);
    const SamusHand::FlexJoint flexM = SamusHand::FlexJointSetup(hs, m, deg.j[m]);
    const auto rotK = [&](float kFlex) {
      const SamusHand::Quat q = SamusHand::FlexJointQuat(flexK, kFlex);
      return parentRot * CQuaternion(q.w, q.x, q.y, q.z);
    };
    const auto depthM = [&](const CQuaternion& kRot, float mFlex) {
      const SamusHand::Quat q = SamusHand::FlexJointQuat(flexM, mFlex);
      const CQuaternion mRot = kRot * CQuaternion(q.w, q.x, q.y, q.z);
      const CVector3f mPos = kPos + kRot.Transform(refM - refK);
      return VrObstacleDepth(suit, obs, fj[m], mPos, mRot, refM);
    };
    const auto depth = [&](float kFlex, float mFlex, float& dK, float& dM) {
      const CQuaternion kRot = rotK(kFlex);
      dK = VrObstacleDepth(suit, obs, fj[k], kPos, kRot, refK);
      dM = depthM(kRot, mFlex);
    };
    const bool testK = f != 0;
    float kFlex = kStart;
    float mFlex = mStart;
    float dK = 0.f;
    float dM = 0.f;
    depth(kFlex, mFlex, dK, dM);
    constexpr int kSteps = 32;
    constexpr float kSlack = 1e-5f;
    for (int i = 1; i <= kSteps && (kOn || mOn); ++i) {
      const float t = float(i) / float(kSteps);
      if (kOn) {
        const float next = kStart + (kTarget - kStart) * t;
        float nK = 0.f;
        float nM = 0.f;
        depth(next, mFlex, nK, nM);
        if ((testK && nK > std::max(dK, 0.f) + kSlack) || nM > std::max(dM, 0.f) + kSlack) {
          kOn = false;
        } else {
          kFlex = next;
          dK = nK;
          dM = nM;
        }
      }
      if (mOn) {
        const float next = mStart + (mTarget - mStart) * t;
        const float nM = depthM(rotK(kFlex), next);
        if (nM > std::max(dM, 0.f) + kSlack) {
          mOn = false;
        } else {
          mFlex = next;
          dM = nM;
        }
      }
    }
    if (curlOut > 0.f) {
      depth(kFlex, mFlex, dK, dM);
      if ((testK && dK > kSlack) || dM > kSlack) {
        const float k0 = kFlex;
        const float m0 = mFlex;
        for (float add = 5.f;; add += 5.f) {
          const float a = std::min(add, curlOut);
          depth(k0 + a, m0 + a, dK, dM);
          kFlex = k0 + a;
          mFlex = m0 + a;
          if (!((testK && dK > kSlack) || dM > kSlack) || a >= curlOut) {
            break;
          }
        }
      }
    }
    deg.j[k].flex = kFlex;
    deg.j[m].flex = mFlex;
  }
  if (reusable) {
    reuse->valid = true;
    reuse->suit = si;
    reuse->localPerModel = localPerModel;
    for (int f = 0; f < 5; ++f) {
      for (int i = 0; i < 12; ++i) {
        reuse->frame[f][i] = frame[f][i];
      }
    }
    for (int j = 0; j < SamusHand::kJointCount; ++j) {
      reuse->out[j] = deg.j[j].flex;
    }
  }
}

static void VrAnchorLeftHand(VrBodyInputs& in, bool haveCannon, const CTransform4f& cannon, float upm) {
  if (!in.leftOnCannon || !in.haveLeftWrist || !in.handPose) {
    sVrAnchor.set = false;
    sVrAnchor.gap = -1.f;
    return;
  }
  if (!haveCannon) {
    sVrAnchor.gap = -1.f;
    return;
  }
  const auto vec = [](const float* p) { return CVector3f(p[0], p[1], p[2]); };
  const auto put = [](float* out, const CVector3f& v) {
    out[0] = v.GetX();
    out[1] = v.GetY();
    out[2] = v.GetZ();
  };
  const CVector3f wrist = vec(in.leftWrist);
  if (!sVrAnchor.set || sVrAnchor.grab != in.leftOnCannonGrab) {
    const CTransform4f inv = cannon.GetInverse();
    sVrAnchor.set = true;
    sVrAnchor.grab = in.leftOnCannonGrab;
    sVrAnchor.wristRaw = inv * wrist;
    sVrAnchor.wrist = sVrAnchor.wristRaw;
    sVrAnchor.right = inv.Rotate(vec(in.gripRight));
    sVrAnchor.forward = inv.Rotate(vec(in.gripForward));
    sVrAnchor.snapped = 0.f;
    const float localPerMetre = VrCannonLocalPerMetre(cannon, upm);
    const CVector3f grip = inv * vec(in.gripPos);
    const float around = std::sqrt(grip.GetX() * grip.GetX() + grip.GetZ() * grip.GetZ());
    float least = 0.f;
    bool measured = false;
    if (in.gripSnap && localPerMetre > 0.f && around > 1e-4f && sVr.haveFingers && s.body) {
      const CVector3f outward(grip.GetX() / around, 0.f, grip.GetZ() / around);
      const CCharLayoutInfo& layout = *s.body->AnimationData()->GetCharLayoutInfo();
      const CVector3f refWrist = layout.GetReferenceStanceOffset(sVr.lWrist);
      const CQuaternion wristRot = VrWristFromGrip(vec(in.gripRight), vec(in.gripForward), vec(in.gripUp));
      const SamusGrip::FingerJoint* fj = SamusGrip::kFinger[std::clamp(in.handSuit, 0, 3)];
      CVector3f a[4], b[4];
      float rad[4];
      for (int i = 0; i < 4; ++i) {
        const SamusGrip::FingerJoint& j = fj[2 * (i + 1)];
        const CVector3f s0 =
            wrist + wristRot.Transform(CVector3f(j.start[0], j.start[1], j.start[2]) - refWrist) * upm;
        const CVector3f s1 = s0 + wristRot.Transform(CVector3f(j.axis[0], j.axis[1], j.axis[2]) * j.length) * upm;
        a[i] = inv * s0;
        b[i] = inv * s1;
        rad[i] = j.radius * localPerMetre;
      }
      const float room = in.gripPalm * localPerMetre;
      const float limit = in.gripSnapMax * localPerMetre;
      float move = 0.f;
      for (int iter = 0; iter < 6; ++iter) {
        least = 1e9f;
        for (int i = 0; i < 4; ++i) {
          for (int t = 0; t <= 4; ++t) {
            const CVector3f p = a[i] + (b[i] - a[i]) * (float(t) * 0.25f) + outward * move;
            float surface = 0.f;
            if (VrCannonSurface(in.handSuit, p.GetY(), std::atan2(p.GetZ(), p.GetX()), surface)) {
              least = std::min(least, std::sqrt(p.GetX() * p.GetX() + p.GetZ() * p.GetZ()) - surface - rad[i]);
            }
          }
        }
        if (least > 1e8f) {
          break;
        }
        measured = true;
        const float step = least - room;
        move = std::clamp(move - step, -limit, limit);
        if (std::fabs(step) < 1e-4f) {
          break;
        }
      }
      if (measured) {
        sVrAnchor.wrist = sVrAnchor.wristRaw + outward * move;
        sVrAnchor.snapped = move / localPerMetre;
      }
    }
    PortLog::Write("[vr] grab: hand held on the cannon at (%.3f, %.3f, %.3f) in its model frame; palm moved %+.3f m "
                   "off the barrel line (- = toward it; finger bases %s, %.3f m from its surface before the last step)\n",
                   sVrAnchor.wrist.GetX(), sVrAnchor.wrist.GetY(), sVrAnchor.wrist.GetZ(), sVrAnchor.snapped,
                   measured ? "over the barrel" : "not over the barrel: no snap",
                   measured && localPerMetre > 0.f ? least / localPerMetre : 0.f);
  }
  const CVector3f held = cannon * sVrAnchor.wrist;
  sVrAnchor.gap = (cannon * sVrAnchor.wristRaw - wrist).Magnitude() / (upm > 0.01f ? upm : 1.55f);
  sVrAnchor.ticksSinceDraw = 0;
  CVector3f f = cannon.Rotate(sVrAnchor.forward);
  CVector3f r = cannon.Rotate(sVrAnchor.right);
  if (!f.CanBeNormalized() || !r.CanBeNormalized()) {
    return;
  }
  f = f.AsNormalized();
  r = r - f * CVector3f::Dot(r, f);
  if (!r.CanBeNormalized()) {
    return;
  }
  r = r.AsNormalized();
  put(in.leftWrist, held);
  put(in.gripRight, r);
  put(in.gripForward, f);
  put(in.gripUp, CVector3f::Cross(r, f));
}

bool VrKickPoint(CVector3f& out) {
  if (!VrBodyShown() || !sVr.haveKickPoint) {
    return false;
  }
  out = sVr.kickPoint;
  return true;
}

bool VrBodyLegCapsules(CVector3f a[2][2], CVector3f b[2][2], float radius[2][2]) {
  if (!VrBodyShown() || !sVrLegs.valid || sVr.frames - sVrLegs.frame > 3) {
    return false;
  }
  for (int f = 0; f < 2; ++f) {
    for (int p = 0; p < 2; ++p) {
      a[f][p] = sVrLegs.aWorld[f][p];
      b[f][p] = sVrLegs.bWorld[f][p];
      radius[f][p] = sVrLegs.rWorld[f][p];
    }
  }
  return true;
}

bool VrGrappleHand(CVector3f& out) {
  if (!VrBodyShown() || sVr.handFrame < 0 || sVr.frames - sVr.handFrame > 1) {
    return false;
  }
  out = sVr.handWorld;
  return true;
}

bool VrBodyElbowBind(float out[3]) {
  if (!VrBodyReady()) {
    return false;
  }
  const CVector3f e = s.body->AnimationData()->GetCharLayoutInfo()->GetReferenceStanceOffset(sVr.rElbow);
  out[0] = e.GetX();
  out[1] = e.GetY();
  out[2] = e.GetZ();
  return true;
}

static struct {
  bool valid = false;
  uint frame = 0;
  CTransform4f xf = CTransform4f::Identity();
  uint axisFrame = ~0u;
  CVector3f back = CVector3f::Zero();
  CVector3f tip = CVector3f::Zero();
} sVrHeatDraw;

void RenderVrBodyHeat(const CStateManager& mgr) {
  const uint frame = uint(CGraphics::GetFrameCounter());
  if (!VrBodyShown() || !sVrHeatDraw.valid || sVrHeatDraw.frame != frame) {
    return;
  }
  const CModel* model = *s.body->PickAnimatedModel(CModelData::kWM_ThermalHot).GetModel();
  const CCubeModel* cube = model != nullptr ? model->GetCubeModel() : nullptr;
  if (cube == nullptr) {
    return;
  }
  const PortCannonAnim::ThermalLook look = PortCannonAnim::ThermalBodyLook();
  CCubeRenderer::SPortVrBodyThermal t;
  t.model = cube;
  t.cannonMask = PortCannonAnim::CannonMaterialMask(*cube);
  t.ice = look.ice && mgr.GetPlayerState()->GetCurrentBeam() == CPlayerState::kBI_Ice;
  t.suitMul = look.suitMul;
  t.suitAdd = look.suitAdd;
  t.iceSuit = look.iceSuit;
  t.iceCannon = look.iceCannon;
  const float reverse = t.ice ? look.iceCannon * look.iceReverse : 1.f;
  t.glow = look.glow * reverse;
  const CVector3f along = sVrHeatDraw.tip - sVrHeatDraw.back;
  const bool axis = sVrHeatDraw.axisFrame == frame && along.MagSquared() > 1e-8f;
  if (axis) {
    const CVector3f a = along * (1.f / along.MagSquared());
    const float k = 0.5f / (1.f - look.gradStart);
    t.gradRows[0][0] = k * a.GetX();
    t.gradRows[0][1] = k * a.GetY();
    t.gradRows[0][2] = k * a.GetZ();
    t.gradRows[0][3] = -k * (CVector3f::Dot(sVrHeatDraw.back, a) + look.gradStart);
    t.gradRows[1][3] = 0.5f;
    t.grad = look.grad * reverse;
  }
  static int sLoggedState = -1;
  const int state = (t.ice ? 1 : 0) | (axis ? 2 : 0) | (t.cannonMask != 0 ? 4 : 0);
  if (state != sLoggedState) {
    sLoggedState = state;
    PortLog::Write("[vr] body thermal: %s; cannon materials %llx, barrel %s (%.3f m elbow to muzzle); suit %.2f x ramp + "
                   "%.2f, cannon grad %.2f glow %.2f (heat %.2f)\n",
                   t.ice ? "Ice Beam, ultra cold, the cannon's map reversed" : "warm", (unsigned long long)t.cannonMask,
                   axis ? "found" : "missing, no gradient", along.Magnitude(), t.suitMul, t.suitAdd, t.grad, t.glow,
                   look.heat);
  }
  CAnimData::PortSetPresentBuilt(s.body->AnimationData());
  CCubeRenderer::PortSetVrBodyThermal(&t);
  s.body->RenderThermal(sVrHeatDraw.xf, CColor(1.f, 1.f, 1.f, 1.f), CColor(0.f, 0.f, 0.f, 0.f),
                        CModelFlags(CModelFlags::kT_Opaque, 1.f));
  CCubeRenderer::PortSetVrBodyThermal(nullptr);
  CAnimData::PortSetPresentBuilt(nullptr);
}

rstl::optional_object< TCachedToken< CTexture > >* sVrAuraTex = nullptr;
float sVrAuraAngle = 0.f;
static std::chrono::steady_clock::time_point sVrAuraAt;
static bool sVrAuraTimed = false;

bool VrAuraReady() {
  if (sVrAuraTex == nullptr) {
    sVrAuraTex = new rstl::optional_object< TCachedToken< CTexture > >(
        TCachedToken< CTexture >(gpSimplePool->GetObj("PhazonIndirectTexture")));
    (*sVrAuraTex)->Lock();
  }
  (*sVrAuraTex)->TryCache();
  return (*sVrAuraTex)->IsLoaded();
}

void RenderVrBody(const CStateManager& mgr) {
  if (!VrBodyShown()) {
    return;
  }
  sLeg.idleData = nullptr;
  VrBodyInputs in = sVr.in;
  const CPlayer& player = *mgr.GetPlayer();
  CAnimData& data = *s.body->AnimationData();
  const float present = CCameraManager::GetPresentationInterpolation();
  const float between = present >= 0.f && present < 1.f ? present : 1.f;
  if (in.haveCam && !PortFreeCam::Active()) {
    const auto vec = [](const float* p) { return CVector3f(p[0], p[1], p[2]); };
    const auto put = [](float* out, const CVector3f& v) {
      out[0] = v.GetX();
      out[1] = v.GetY();
      out[2] = v.GetZ();
    };
    const CTransform4f tickCam =
        CTransform4f::FromColumns(vec(in.cam), vec(in.cam + 3), vec(in.cam + 6), vec(in.cam + 9));
    const CTransform4f move = mgr.GetCameraManager()->GetCurrentCameraTransform(mgr) * tickCam.GetQuickInverse();
    const CVector3f eye0 = vec(in.eye);
    const CVector3f eye1 = move * eye0;
    put(in.eye, eye1);
    in.floorZ += eye1.GetZ() - eye0.GetZ();
    put(in.facing, move.Rotate(vec(in.facing)));
    in.facing[2] = 0.f;
    put(in.leftWrist, move * vec(in.leftWrist));
    put(in.gripPos, move * vec(in.gripPos));
    put(in.rightElbow, move * vec(in.rightElbow));
    put(in.gripRight, move.Rotate(vec(in.gripRight)));
    put(in.gripForward, move.Rotate(vec(in.gripForward)));
    put(in.gripUp, move.Rotate(vec(in.gripUp)));
  }
  const VrPlace place = VrPlaceBody(in);
  const float upm = place.upm;
  const CTransform4f& bodyXf = place.xf;
  const CVector3f kickHip = sVr.bindHipR;
  const CTransform4f kickTurn = CTransform4f::RotateX(CRelAngle::FromRadians(in.kickPitch));
  const auto kickPitched = [&](const CVector3f& p) { return kickHip + kickTurn.Rotate(p - kickHip); };
  {
    static const SamusKickStomp::Pose hit = SamusKickStomp::KickAt(SamusKickStomp::kKickHitT);
    const SamusRun::V3& a = sVr.bindAnkle[1];
    sVr.kickPoint = bodyXf * (kickPitched(CVector3f(a.x + hit.ankle.x, a.y + hit.ankle.y + 0.1175f,
                                                    a.z + hit.ankle.z - 0.0075f)) *
                              upm);
    sVr.haveKickPoint = true;
  }
  CVector3f feet[2];
  float feetPitch[2] = {0.f, 0.f};
  bool toesFlat[2] = {false, false};
  for (int f = 0; f < 2; ++f) {
    feet[f] = sVr.footPrev[f] + (sVr.foot[f] - sVr.footPrev[f]) * between;
    if (sVr.inAir) {
      feet[f] = place.xf * (sVr.airModel[f] * upm);
      feetPitch[f] = sVr.airPitch[f];
    } else if (sVr.terrainOn) {
      feetPitch[f] = f == sVr.stepping
                         ? sVr.stepFromPitch + (sVr.stepToPitch - sVr.stepFromPitch) * VrSmooth(sVr.stepT)
                         : (sVr.groundValid[f] ? sVr.groundPitch[f] : 0.f);
    }
  }
  VrRunPose run;
  const bool runPosed = sVr.running && sVr.planted;
  if (runPosed) {
    run = VrRunWorld(place, Wrap(sVr.runPhase - (1.f - between) * sVr.runCycles * sVr.runDt), feet);
    for (int f = 0; f < 2; ++f) {
      float slopePitch = 0.f;
      feet[f].SetZ(feet[f].GetZ() + VrRunTerrain(f, run, in.floorZ, upm, slopePitch));
      feetPitch[f] = run.pitch[f] + slopePitch;
      toesFlat[f] = run.toesFlat[f];
    }
  }
  const float runW = runPosed ? sVr.runWeight : 0.f;
  const float runCrouch = runW * run.pelvis.drop;
  SamusKickStomp::Pose move = {};
  bool movePosed = false;
  if (in.kickT >= 0.f && !sLeg.show) {
    move = SamusKickStomp::KickAt(in.kickT);
    movePosed = true;
  } else if (in.stompT >= 0.f) {
    move = SamusKickStomp::StompAt(in.stompT);
    movePosed = true;
  }
  VrBindPose(data, sAcc);
  const int hips = s.hips.val();
  const float terrainDrop = sVr.terrainOn && !sVr.inAir ? sVr.terrainDrop : 0.f;
  const float deg = 3.14159265f / 180.f;
  const float yawDeg = runW * run.pelvis.yawDeg + (movePosed ? move.yawDeg : 0.f);
  const float rollDeg = runW * run.pelvis.rollDeg + (movePosed ? move.rollDeg : 0.f);
  const float leanDeg = movePosed ? move.leanDeg : 0.f;
  sAcc.off[hips] = sAcc.off[hips] + CVector3f(0.f, -place.hipsBack + (movePosed ? move.fwd : 0.f),
                                              -place.hipsDrop - runCrouch - terrainDrop - (movePosed ? move.drop : 0.f));
  const CQuaternion crouch = CQuaternion::XRotation(CRelAngle::FromRadians(-place.crouchPitch));
  const CQuaternion crouchUndo = crouch.BuildInverted();
  const CQuaternion pelvis = (crouch * CQuaternion::ZRotation(CRelAngle::FromRadians(yawDeg * deg)) *
                              CQuaternion::XRotation(CRelAngle::FromRadians(leanDeg * deg)) *
                              CQuaternion::YRotation(CRelAngle::FromRadians(rollDeg * deg)))
                                 .BuildNormalized();
  sAcc.rot[hips] = pelvis;
  if (s.spine != CSegId::Invalid() && s.spine.val() < kSegs) {
    const CQuaternion chest = (crouch * CQuaternion::ZRotation(CRelAngle::FromRadians(0.4f * yawDeg * deg)) *
                               CQuaternion::XRotation(CRelAngle::FromRadians(leanDeg * deg)))
                                  .BuildNormalized();
    sAcc.rot[s.spine.val()] = (pelvis.BuildInverted() * chest).BuildNormalized();
  }
  ApplyPose(data, sAcc);
  const auto toModel = [&](const float p[3]) {
    return bodyXf.TransposeMultiply(CVector3f(p[0], p[1], p[2])) * (1.f / upm);
  };
  CTransform4f cannon = CTransform4f::Identity();
  CVector3f cannonElbow = CVector3f::Zero();
  PortDreadSamus::CannonFit fit;
  const bool merge = player.GetPlayerGun()->PortVrBodyCannonElbow(mgr, false, cannon, cannonElbow) &&
                     PortDreadSamus::FirstPersonCannonFit(NWeaponTypes::get_current_suit(mgr), fit);
  VrAnchorLeftHand(in, merge, cannon, upm);
  VrHandObstacles handObs;
  if (in.haveLeftWrist && !in.leftOnCannon) {
    if (in.collideHandCannon && merge) {
      const float lpm = VrCannonLocalPerMetre(cannon, upm);
      if (lpm > 0.f) {
        handObs.cannon = true;
        handObs.localPerModel = lpm;
        handObs.modelToLocal = cannon.GetInverse() * bodyXf * CTransform4f::Scale(upm, upm, upm);
      }
    }
    if (in.collideHandLegs && sVrLegs.valid && sVr.frames - sVrLegs.frame <= 3) {
      for (int f = 0; f < 2; ++f) {
        for (int p = 0; p < 2; ++p) {
          handObs.legA[handObs.legs] = sVrLegs.a[f][p];
          handObs.legB[handObs.legs] = sVrLegs.b[f][p];
          handObs.legR[handObs.legs] = sVrLegs.r[f][p];
          ++handObs.legs;
        }
      }
    }
    if (in.wallValid) {
      const CVector3f n = bodyXf.TransposeRotate(CVector3f(in.wallNormal[0], in.wallNormal[1], in.wallNormal[2]));
      if (n.CanBeNormalized()) {
        handObs.wall = true;
        handObs.wallPoint = toModel(in.wallPoint);
        handObs.wallNormal = n.AsNormalized();
      }
    }
  }
  CVector3f leftTarget = in.haveLeftWrist ? toModel(in.leftWrist) : CVector3f::Zero();
  CVector3f leftPalm = in.handPose ? toModel(in.gripPos) : leftTarget;
  if (in.haveLeftWrist && (handObs.cannon || handObs.legs > 0)) {
    VrHandObstacles pushObs = handObs;
    pushObs.wall = false;
    const CVector3f push = VrHandPushOut(in.handSuit, pushObs, leftTarget, leftPalm, in.handRadius);
    leftTarget = leftTarget + push;
    leftPalm = leftPalm + push;
  }
  if (in.haveLeftWrist) {
    VrCollarFollow(data, sVr.lCollar, sVr.lShoulder, leftTarget);
    VrArmIk(data, sVr.lShoulder, sVr.lElbow, sVr.lWrist, leftTarget, CVector3f(-0.25f, -0.35f, -0.25f));
  }
  const bool hand = in.handPose && sVr.haveFingers;
  if (hand) {
    CHierarchyPoseBuilder& pb = data.PoseBuilder();
    const CCharLayoutInfo& layout = *data.GetCharLayoutInfo();
    const auto toModelDir = [&](const float d[3]) { return bodyXf.TransposeRotate(CVector3f(d[0], d[1], d[2])); };
    const CVector3f r = toModelDir(in.gripRight), f = toModelDir(in.gripForward), u = toModelDir(in.gripUp);
    const CQuaternion want = VrWristFromGrip(r, f, u);
    const CQuaternion parent = ModelRotation(pb, layout, layout.GetOriginalParent(sVr.lWrist));
    pb.Insert(sVr.lWrist, parent.BuildInverted() * want);
    SamusHand::Inputs hi;
    hi.squeeze = in.hand[0];
    hi.trigger = in.hand[1];
    hi.trigNear = in.hand[2];
    hi.trigTouch = in.hand[3];
    hi.thumbNear = in.hand[4];
    hi.thumbTouch = in.hand[5];
    const SamusHand::Suit handSuit = SamusHand::Suit(std::clamp(in.handSuit, 0, 3));
    SamusHand::HandDeg deg = SamusHand::HandFromInputs(handSuit, hi);
    if (in.leftOnCannon && in.gripFingers && merge && sVrAnchor.set) {
      const float localPerModel = VrCannonLocalPerMetre(cannon, upm);
      if (localPerModel > 0.f) {
        const CTransform4f modelToLocal = cannon.GetInverse() * bodyXf * CTransform4f::Scale(upm, upm, upm);
        VrHandObstacles grabObs;
        grabObs.cannon = true;
        grabObs.modelToLocal = modelToLocal;
        grabObs.localPerModel = localPerModel;
        VrGripCannonFingers(data, in.handSuit, deg, grabObs, 0.f, &sVrGripReuse);
      }
    } else if (in.collideFingers && handObs.Any()) {
      const float nearM = 0.25f;
      VrHandObstacles near;
      if (handObs.cannon) {
        const CVector3f l = handObs.modelToLocal * leftPalm;
        float surface = 0.f;
        if (VrCannonSurface(in.handSuit, l.GetY(), std::atan2(l.GetZ(), l.GetX()), surface) &&
            std::sqrt(l.GetX() * l.GetX() + l.GetZ() * l.GetZ()) < surface + nearM * handObs.localPerModel) {
          near.cannon = true;
          near.modelToLocal = handObs.modelToLocal;
          near.localPerModel = handObs.localPerModel;
        }
      }
      for (int c = 0; c < handObs.legs; ++c) {
        if ((leftPalm - VrClosestOnSegment(leftPalm, handObs.legA[c], handObs.legB[c])).Magnitude() <
            handObs.legR[c] + nearM) {
          near.legA[near.legs] = handObs.legA[c];
          near.legB[near.legs] = handObs.legB[c];
          near.legR[near.legs] = handObs.legR[c];
          ++near.legs;
        }
      }
      if (handObs.wall && std::fabs(CVector3f::Dot(leftPalm - handObs.wallPoint, handObs.wallNormal)) < nearM) {
        near.wall = true;
        near.wallPoint = handObs.wallPoint;
        near.wallNormal = handObs.wallNormal;
      }
      if (near.Any()) {
        VrGripCannonFingers(data, in.handSuit, deg, near, in.fingerCurlMax);
      }
    }
    SamusHand::Quat q[SamusHand::kJointCount];
    SamusHand::FingerLocalQuats(handSuit, deg, q);
    for (int i = 0; i < SamusHand::kJointCount; ++i) {
      pb.Insert(sVr.fingers[i], CQuaternion(q[i].w, q[i].x, q[i].y, q[i].z));
    }
  }
  const CVector3f cannonElbowModel = bodyXf.TransposeMultiply(cannonElbow) * (1.f / upm);
  if (merge || in.haveRightElbow) {
    const CVector3f elbowTarget = merge ? cannonElbowModel : toModel(in.rightElbow);
    VrCollarFollow(data, sVr.rCollar, sVr.rShoulder, elbowTarget, merge ? 0.4f : 0.25f, merge ? 30.f : 20.f);
    CHierarchyPoseBuilder& pb = data.PoseBuilder();
    const CCharLayoutInfo& layout = *data.GetCharLayoutInfo();
    const CVector3f shoulder = SegPosition(data, sVr.rShoulder);
    const CVector3f upper = SegPosition(data, sVr.rElbow) - shoulder;
    const CVector3f want = elbowTarget - shoulder;
    if (upper.CanBeNormalized() && want.CanBeNormalized()) {
      TurnSeg(pb, layout, sVr.rShoulder, pb.GetSegRotation(sVr.rShoulder),
              CQuaternion::ShortestRotationArc(upper.AsNormalized(), want.AsNormalized()));
      if (merge) {
        const CVector3f axis = (SegPosition(data, sVr.rElbow) - SegPosition(data, sVr.rShoulder));
        float fu[3], fs[3];
        PortDreadSamus::CannonFitBasis(fit, fu, fs);
        CVector3f col[3];
        bool frameOk = true;
        for (int i = 0; i < 3 && frameOk; ++i) {
          col[i] = bodyXf.TransposeRotate(cannon.Rotate(CVector3f(fu[i], fit.axis[i], -fs[i])));
          frameOk = col[i].CanBeNormalized();
          if (frameOk) {
            col[i] = col[i].AsNormalized();
          }
        }
        if (axis.CanBeNormalized() && frameOk) {
          const CVector3f u = axis.AsNormalized();
          const CQuaternion need =
              CQuaternion::FromMatrix(CTransform4f::FromColumns(col[0], col[1], col[2], CVector3f::Zero()))
                  .BuildNormalized();
          const CQuaternion rest = (need * ModelRotation(pb, layout, sVr.rShoulder).BuildInverted()).BuildNormalized();
          float angle = 2.f * std::atan2(CVector3f::Dot(rest.GetVector(), u), rest.GetScalar());
          while (angle > 3.14159265f) angle -= 2.f * 3.14159265f;
          while (angle < -3.14159265f) angle += 2.f * 3.14159265f;
          const float limit = 110.f * (3.14159265f / 180.f);
          angle = std::clamp(angle, -limit, limit);
          TurnSeg(pb, layout, sVr.rShoulder, pb.GetSegRotation(sVr.rShoulder),
                  CQuaternion::AxisAngle(CUnitVector3f(u), CRelAngle::FromRadians(angle)));
        }
      }
    }
  }
  for (int f = 0; f < 2; ++f) {
    CVector3f target = sVr.planted ? bodyXf.TransposeMultiply(feet[f]) * (1.f / upm) : s.restAnkle[f];
    float pitch = sVr.planted ? feetPitch[f] : 0.f;
    CVector3f pole(s.restAnkle[f].GetX() < 0.f ? -0.2f : 0.2f, 1.f, 0.4f);
    if (f == 1 && movePosed) {
      const SamusRun::V3& a = sVr.bindAnkle[1];
      target = CVector3f(a.x + move.ankle.x, a.y + move.ankle.y, a.z + move.ankle.z);
      pitch = move.pitch;
      pole = CVector3f(move.pole.x, move.pole.y, move.pole.z);
      if (in.kickT >= 0.f && !sLeg.show) {
        target = kickPitched(target);
        pole = kickTurn.Rotate(pole);
        pitch += in.kickPitch;
      }
    } else if (f == 1 && sLeg.show) {
      StompLegTarget(bodyXf, upm, target, pitch);
    }
    SolveLeg(data, f, target, pole, pitch, &crouchUndo);
    if (toesFlat[f] && !(f == 1 && (sLeg.show || movePosed))) {
      CHierarchyPoseBuilder& pb = data.PoseBuilder();
      const CCharLayoutInfo& layout = *data.GetCharLayoutInfo();
      const CQuaternion foot = ModelRotation(pb, layout, s.leg[f][2]);
      pb.Insert(s.leg[f][3],
                (foot.BuildInverted() * CQuaternion::XRotation(CRelAngle::FromRadians(-pitch)) * foot).BuildNormalized());
    }
  }
  data.SetPoseBuilderValid(false);
  data.BuildPose();
  if (s.legs) {
    for (int f = 0; f < 2; ++f) {
      const CVector3f hip = SegPosition(data, s.leg[f][0]);
      const CVector3f knee = SegPosition(data, s.leg[f][1]);
      const CVector3f ankle = SegPosition(data, s.leg[f][2]);
      sVrLegs.a[f][0] = hip;
      sVrLegs.b[f][0] = knee;
      sVrLegs.a[f][1] = knee;
      sVrLegs.b[f][1] = ankle;
      for (int p = 0; p < 2; ++p) {
        sVrLegs.r[f][p] = in.legRadius[p];
        sVrLegs.aWorld[f][p] = bodyXf * (sVrLegs.a[f][p] * upm);
        sVrLegs.bWorld[f][p] = bodyXf * (sVrLegs.b[f][p] * upm);
        sVrLegs.rWorld[f][p] = in.legRadius[p] * upm;
      }
    }
    sVrLegs.valid = true;
    sVrLegs.frame = sVr.frames;
  }
  if (hand && sVr.handPoint != CSegId::Invalid()) {
    sVr.handWorld = bodyXf * (SegPosition(data, sVr.handPoint) * upm);
    sVr.handFrame = sVr.frames;
  } else {
    sVr.handFrame = -1;
  }
  float armStretch = 1.f;
  if (merge) {
    using Map = TSegIdMapVariableSize< CPoseAsTransforms::CElementType >;
    Map& map = const_cast< Map& >(data.GetPose().GetTransforms());
    const CCharLayoutInfo& layout = *data.GetCharLayoutInfo();
    if (map.ContainsDataFor(sVr.rShoulder) && map.ContainsDataFor(sVr.rElbow)) {
      const CVector3f s0 = layout.GetReferenceStanceOffset(sVr.rShoulder);
      const CVector3f e0 = layout.GetReferenceStanceOffset(sVr.rElbow);
      const CVector3f bindUpper = e0 - s0;
      const CPoseAsTransforms::CElementType sh = map.GetElementAt(sVr.rShoulder);
      const float reach = (cannonElbowModel - sh.GetOffset()).Magnitude();
      if (bindUpper.CanBeNormalized()) {
        armStretch = std::clamp(reach / bindUpper.Magnitude(), 0.6f, 1.8f);
        const CVector3f d = bindUpper.AsNormalized();
        const float k = armStretch - 1.f;
        const CMatrix3f stretch(1.f + k * d.GetX() * d.GetX(), k * d.GetX() * d.GetY(), k * d.GetX() * d.GetZ(),
                                k * d.GetY() * d.GetX(), 1.f + k * d.GetY() * d.GetY(), k * d.GetY() * d.GetZ(),
                                k * d.GetZ() * d.GetX(), k * d.GetZ() * d.GetY(), 1.f + k * d.GetZ() * d.GetZ());
        map.AccessElement(map.GetStorageIndex(sVr.rShoulder)) =
            CPoseAsTransforms::CElementType(sh.GetRotation() * stretch, sh.GetOffset());
      }
      float up[3], side[3];
      PortDreadSamus::CannonFitBasis(fit, up, side);
      CVector3f col[3] = {CVector3f::Zero(), CVector3f::Zero(), CVector3f::Zero()};
      const bool foldAway = !in.cannonHide && !in.cannonBoth;
      const float inside = foldAway ? 0.001f : 1.f;
      for (int i = 0; i < 3; ++i) {
        const CVector3f local(fit.scale * up[i], fit.scale * fit.axis[i], -fit.scale * side[i]);
        col[i] = bodyXf.TransposeRotate(cannon.Rotate(local)) * (1.f / upm);
      }
      const CMatrix3f lin0 = CTransform4f::FromColumns(col[0], col[1], col[2], CVector3f::Zero()).BuildMatrix3f();
      const CMatrix3f lin = CTransform4f::FromColumns(col[0] * inside, col[1] * inside, col[2] * inside,
                                                      CVector3f::Zero())
                                .BuildMatrix3f();
      const CVector3f fitTip(fit.tip[0], fit.tip[1], fit.tip[2]);
      const CVector3f barrel = lin0 * CVector3f(fit.axis[0], fit.axis[1], fit.axis[2]);
      const CVector3f pivot =
          foldAway ? cannonElbowModel
                   : lin0 * (fitTip - e0) + cannonElbowModel -
                         (barrel.CanBeNormalized() ? barrel.AsNormalized() * 0.005f : CVector3f::Zero());
      if (!foldAway) {
        sVrHeatDraw.back = cannonElbowModel;
        sVrHeatDraw.tip = lin0 * (fitTip - e0) + cannonElbowModel;
        sVrHeatDraw.axisFrame = uint(CGraphics::GetFrameCounter());
      }
      for (CSegId id = map.GetFirstElementPresent(); id != CSegId::Null(); id = map.GetIdAfter(id)) {
        if (id == sVr.rElbow || sVr.underRElbow[id.val()]) {
          const CVector3f ref = layout.GetReferenceStanceOffset(id);
          const CVector3f exact = lin0 * (ref - e0) + cannonElbowModel;
          map.AccessElement(map.GetStorageIndex(id)) =
              CPoseAsTransforms::CElementType(lin, pivot + (exact - pivot) * inside);
        }
      }
    }
  }
  VrCollapse(data, sVr.neck != CSegId::Invalid() ? sVr.neck : sVr.head, false, CSegId::Invalid(), sVr.underNeck);
  if (!hand) {
    VrCollapse(data, sVr.lWrist, false, CSegId::Invalid(), sVr.underLWrist);
  }
  if (!merge) {
    VrCollapse(data, sVr.rElbow, false, CSegId::Invalid(), sVr.underRElbow);
  }
  s.body->Touch(mgr, 0);
  VrRain& rain = sVrRain;
  const bool rainPoints = rain.arms && ((in.rainArms && rain.arms->PortWantsPoints()) ||
                                        (in.rainBody && rain.body->PortWantsPoints()));
  if (rainPoints) {
    rain.wantArms = in.rainArms;
    rain.wantBody = in.rainBody;
    rain.upm = upm;
    const TLockedToken<CSkinnedModel>& skinned = data.GetModelData();
    const CModel* skinModel = skinned->GetModel().operator->();
    rain.numNormals = skinned->PortNumNormals();
    rain.normalStride =
        skinModel != nullptr && skinModel->GetCubeModel() != nullptr ? int(skinModel->GetCubeModel()->NormalVecs() * 12) : 0;
    rain.armZones = 0;
    const auto armZone = [&](const CVector3f& a, const CVector3f& b, float radius) {
      rain.zoneA[rain.armZones] = a;
      rain.zoneB[rain.armZones] = b;
      rain.zoneRadius[rain.armZones++] = radius;
    };
    if (hand && sVr.lElbow != CSegId::Invalid() && sVr.lWrist != CSegId::Invalid()) {
      const CVector3f e = SegPosition(data, sVr.lElbow);
      const CVector3f w = SegPosition(data, sVr.lWrist);
      const CVector3f along = w - e;
      armZone(e, along.CanBeNormalized() ? w + along.AsNormalized() * 0.17f : w, 0.09f);
    }
    if (merge && (in.cannonHide || in.cannonBoth) && sVr.rElbow != CSegId::Invalid()) {
      armZone(SegPosition(data, sVr.rElbow), bodyXf.TransposeMultiply(cannon.GetTranslation()) * (1.f / upm), 0.11f);
    }
    rain.hiddenCount = 0;
    const auto hide = [&](const CVector3f& at, float radius) {
      rain.hidden[rain.hiddenCount] = at;
      rain.hiddenRadius[rain.hiddenCount++] = radius;
    };
    hide(SegPosition(data, sVr.neck != CSegId::Invalid() ? sVr.neck : sVr.head), 0.12f);
    if (!hand && sVr.lWrist != CSegId::Invalid()) {
      hide(SegPosition(data, sVr.lWrist), 0.06f);
    }
    if (!merge && sVr.rElbow != CSegId::Invalid()) {
      hide(SegPosition(data, sVr.rElbow), 0.06f);
    } else if (merge && !in.cannonHide && !in.cannonBoth) {
      hide(cannonElbowModel, 0.06f);
    }
    CSkinnedModel::SetPointGeneratorFunc(&rain, VrRainPoints);
  }
  CAnimData::PortSetPresentBuilt(&data);
  const bool aura = in.phazonAura && CModelData::GetRenderingModel(mgr) == CModelData::kWM_Normal && VrAuraReady();
  {
    static int sAuraWas = -1;
    if (int(aura) != sAuraWas) {
      if (sAuraWas >= 0 || aura) {
        PortLog::Write("[vr] phazon aura: %s\n", aura ? "ON round the VR body (the Metroid form, metroid_aura)"
                                                       : (in.phazonAura ? "waiting (texture loading or not a normal visor)"
                                                                        : "off"));
      }
      sAuraWas = int(aura);
    }
  }
  if (aura) {
    gpRender->AllocatePhazonSuitMaskTexture();
    GXSetDstAlpha(GX_TRUE, 255);
  }
  const CTransform4f drawXf = bodyXf * CTransform4f::Scale(upm / kBodyScale);
  PortCannonAnim::BeginBodyDraw(*s.body, mgr);
  s.body->Render(mgr, drawXf, player.GetActorLights(), CModelFlags::Normal());
  PortCannonAnim::EndBodyDraw();
  if (aura) {
    gpRender->CopyTex(1, true, CGraphics::GetDolphinSpareBuffer(), GX_TF_RGB565, false);
    const std::chrono::steady_clock::time_point auraNow = std::chrono::steady_clock::now();
    const float auraDt = sVrAuraTimed ? std::chrono::duration< float >(auraNow - sVrAuraAt).count() : 1.f / 90.f;
    sVrAuraAt = auraNow;
    sVrAuraTimed = true;
    sVrAuraAngle = CMath::ClampRadians(sVrAuraAngle + 0.03f * 90.f * std::clamp(auraDt, 0.f, 0.1f));
    const CVector3f delta = s.body->GetBounds(drawXf).GetCenterPoint() -
                            mgr.GetCameraManager()->GetCurrentCamera(mgr).GetTranslation();
    const float radius = CMath::Clamp(0.25f, (6.f - delta.Magnitude()) / 6.f, 2.f);
    gpRender->DrawPhazonSuitIndirectEffect(CColor(0.1f, 0.1f, 0.1f, 1.f), *sVrAuraTex, radius, 0.05f,
                                           CMath::FastSinR(sVrAuraAngle), 0.5f * CMath::FastSinR(sVrAuraAngle));
    GXSetDstAlpha(GX_FALSE, 0);
  }
  sVrHeatDraw.valid = true;
  sVrHeatDraw.frame = uint(CGraphics::GetFrameCounter());
  sVrHeatDraw.xf = drawXf;
  if (merge && (in.cannonHide || in.cannonBoth) && sVr.rElbow != CSegId::Invalid()) {
    using Map = TSegIdMapVariableSize< CPoseAsTransforms::CElementType >;
    const Map& map = data.GetPose().GetTransforms();
    if (map.ContainsDataFor(sVr.rElbow)) {
      const CPoseAsTransforms::CElementType el = map.GetElementAt(sVr.rElbow);
      const CCharLayoutInfo& layout = *data.GetCharLayoutInfo();
      const CVector3f origin = layout.GetReferenceStanceOffset(sVr.rElbow);
      const CTransform4f skin(el.GetRotation(), el.GetOffset() - el.GetRotation() * origin);
      const CTransform4f toWorld = drawXf * CTransform4f::Scale(s.body->GetScale()) * skin;
      PortCannonAnim::DrawFans(toWorld, player.GetActorLights(), mgr,
                               PortDreadSamus::ServedSuitModel(int(mgr.GetPlayerState()->GetCurrentSuitRaw())));
    }
  }
  CAnimData::PortSetPresentBuilt(nullptr);
  if (rainPoints) {
    CSkinnedModel::ClearPointGeneratorFunc();
  }
  if (in.neckCap && sVr.neck != CSegId::Invalid()) {
    const CCharLayoutInfo& layout = *data.GetCharLayoutInfo();
    const CSegId parent = layout.GetOriginalParent(sVr.neck);
    const CVector3f neck = SegPosition(data, sVr.neck);
    const CVector3f below = parent != CSegId::Character() ? SegPosition(data, parent) : neck - CVector3f(0.f, 0.f, 0.1f);
    const CVector3f along = neck - below;
    if (along.CanBeNormalized()) {
      const CVector3f upModel = along.AsNormalized();
      const CVector3f upWorld = bodyXf.Rotate(upModel).AsNormalized();
      VrDrawNeckCap(bodyXf * ((neck - upModel * 0.01f) * upm), upWorld, in.neckR * upm, in.skirtR * upm,
                    in.skirtD * upm);
    }
  }
  if (rain.arms) {
    if (in.rainArms) {
      rain.arms->Draw(bodyXf);
    }
    if (in.rainBody) {
      rain.body->Draw(bodyXf);
    }
  }
  if (sVr.frames >= 0) {
    ++sVr.frames;
  }
}

std::string DescribeClips() {
  if (!Ready()) {
    return "body not ready\n";
  }
  BuildSets(true);
  std::string out;
  char line[200];
  const auto list = [&](uint32_t id, const CAnimData& data) {
    for (const auto& info : data.GetCharacterInfo().PortAnimInfo()) {
      const int i = info.first;
      std::snprintf(line, sizeof(line), "%08X %2d %-40s %6.3fs %6.3f u/s\n", id, i,
                    info.second.second.data(), data.GetAnimationDuration(i),
                    data.GetAverageVelocity(i));
      out += line;
    }
  };
  list(s.ancs, *s.body->GetAnimationData());
  for (const auto& e : s.sets) {
    list(e.first, *e.second->GetAnimationData());
  }
  return out + s.setNotes;
}

std::string DescribeFeet() {
  if (!Ready()) {
    return "body not ready\n";
  }
  std::string out;
  char line[200];
  if (s.pinned.Valid()) {
    Sample(s.pinned, s.pinPhase, sTmp);
    const CCharLayoutInfo& layout = *s.body->GetAnimationData()->GetCharLayoutInfo();
    for (const CSegId& seg : s.segs) {
      const CSegId parent = layout.GetOriginalParent(seg);
      if (parent != CSegId::Character() && s.posed[parent.val()]) {
        continue;
      }
      const CVector3f& o = sTmp.off[seg.val()];
      const CVector3f r = layout.GetFromParentUnrotated(seg);
      std::snprintf(line, sizeof(line), "top %d (parent %d) off %+.3f %+.3f %+.3f rest %+.3f %+.3f %+.3f\n",
                    seg.val(), parent.val(), o.GetX(), o.GetY(), o.GetZ(), r.GetX(), r.GetY(), r.GetZ());
      out += line;
    }
  }
  for (int i = 0; i < kLocoSlots; ++i) {
    std::snprintf(line, sizeof(line), "%-26s %s %5.2f u/s stride %5.2f peak %4.2f w %4.2f\n",
                  kLoco[i].a, s.loco[i].Valid() ? "ok " : "---", s.locoSpeed[i], s.locoStride[i],
                  s.locoPeak[i], s.locoWeight[i]);
    out += line;
  }
  std::snprintf(line, sizeof(line), "turn %s turned %+.2f phase %.2f w %4.2f\n", s.turn.Valid() ? "ok " : "---",
                s.turned, TurnPhase(s.turned, s.turnYaw, kTurnSamples), s.turnWeight);
  out += line;
  std::snprintf(line, sizeof(line), "stop start %.2f\n", s.stopStart);
  out += line;
  static const char* const kStanceNames[] = {"idle", "stop", "loco", "jump", "fall", "land"};
  std::snprintf(line, sizeof(line), "stance %s air %.2f flinch %.2f scan %.2f; clips jump %d fall %d land %d flinch %d scan %d\n",
                kStanceNames[int(s.stance)], s.airTime, s.flinchTime, s.scanWeight,
                int(s.jump.Valid()), int(s.fall.Valid()), int(s.land.Valid()), int(s.flinch.Valid()),
                int(s.scan.Valid()));
  out += line;
  std::snprintf(line, sizeof(line), "legs %s yaw %.1f deg step %.1f deg\n", s.legsBack ? "back" : "forward",
                s.legYaw * 57.29578f, s.stepAngle * 57.29578f);
  out += line;
  std::snprintf(line, sizeof(line),
                "backpedal %s weight %.2f loop %.2f u duty %.2f crouch %.3f legs %d thigh %.3f/%.3f shin %.3f/%.3f\n",
                sBackWalk == BackWalk::Procedural ? "procedural"
                : sBackWalk == BackWalk::Struggle ? "struggle"
                                                  : "reverse",
                s.backWeight, s.backLoop, s.backDuty, s.backCrouch, int(s.legs), s.thigh[0], s.thigh[1], s.shin[0], s.shin[1]);
  out += line;
  std::snprintf(line, sizeof(line), "standing feet L %+.3f %+.3f %+.3f R %+.3f %+.3f %+.3f\n", s.restAnkle[0].GetX(),
                s.restAnkle[0].GetY(), s.restAnkle[0].GetZ(), s.restAnkle[1].GetX(), s.restAnkle[1].GetY(),
                s.restAnkle[1].GetZ());
  out += line;
  for (int i = 0; i < s.changeCount; ++i) {
    const auto& c = s.changes[i];
    std::snprintf(line, sizeof(line), "  %8.2fs -> %s fwd %+.2f side %+.2f rise %+.2f\n", c.clock,
                  kStanceNames[int(c.to)], c.fwd, c.side, c.rise);
    out += line;
  }
  if (!s.aimLayer) {
    return out + "no aim layer\n";
  }
  for (int c = 0; c < 9; ++c) {
    std::snprintf(line, sizeof(line), "aim %d,%d clips %d+%d yaw %+6.1f pitch %+6.1f\n", c / 3, c % 3,
                  s.aim[c].clip[0], s.aim[c].clip[1], s.aimYaw[c] * 57.2958f, s.aimPitch[c] * 57.2958f);
    out += line;
  }
  std::snprintf(line, sizeof(line), "grid left %.1f right %.1f down %.1f up %.1f; now %+.2f,%+.2f w %.2f; shoulder turn %.1f miss %.1f; posed %+.1f/%+.1f aim %+.1f/%+.1f\n",
                s.gridLeft * 57.2958f, s.gridRight * 57.2958f, s.gridDown * 57.2958f,
                s.gridUp * 57.2958f, s.gridU, s.gridV, s.aimWeight, s.armTurn * 57.2958f,
                s.armMiss * 57.2958f, s.poseYaw * 57.2958f, s.posePitch * 57.2958f,
                s.aimYawNow * 57.2958f, s.aimPitchNow * 57.2958f);
  return out + line;
}

void SetBackWalk(BackWalk mode) { sBackWalk = mode; }
BackWalk GetBackWalk() { return sBackWalk; }

bool PinClip(const char* name, float phase, float yaw) {
  if (name == nullptr || !Ready()) {
    s.pinned = Clip();
    return name == nullptr;
  }
  BuildSets(true);
  const Clip clip = FindClip(name);
  if (!clip.Valid()) {
    return false;
  }
  s.pinned = clip;
  s.pinPhase = phase - std::floor(phase);
  s.pinYaw = yaw;
  return true;
}

}
