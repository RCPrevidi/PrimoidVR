// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Kyoto/Math/CMatrix3f.hpp"
#include <array>
#include "Kyoto/Math/CTransform4f.hpp"
#include "Kyoto/Math/CVector3f.hpp"
#include "MetroidPrime/TGameTypes.hpp"

class CFrustumPlanes;
class CPlayer;
class CStateManager;

namespace PortSurfaceCulling { struct StereoVolume; }
class CGuiModel;

namespace PortVr {

bool VrImmersive() noexcept;

void VrRoomScaleUpdate(CStateManager& mgr, CPlayer& player, float dt) noexcept;
CTransform4f VrRoomScaleCameraTransform(const CTransform4f& cameraXf) noexcept;

CTransform4f VrHeadFacingTransform(const CTransform4f& cameraXf) noexcept;

bool VrHeadGaze(const CTransform4f& cameraXf, CVector3f& origin, CVector3f& direction) noexcept;

CMatrix3f VrHeadViewRotation(const CTransform4f& cameraXf) noexcept;
bool VrMapPlayerYaw(const CTransform4f& cameraXf, float& yaw) noexcept;
CTransform4f VrHeadViewTransform(const CTransform4f& cameraXf) noexcept;

void VrBeginVisorDraw() noexcept;
void VrEndVisorDraw() noexcept;
bool VrParticlesFaceHead() noexcept;
bool VrEyeTangents(float& tanHalfWidth, float& tanHalfHeight) noexcept;

bool VrCullingFrustum(const CTransform4f& cameraXf, float nearZ, CFrustumPlanes& frustum) noexcept;

bool VrSurfaceCullingVolume(const CTransform4f& cameraXf,
                            PortSurfaceCulling::StereoVolume& volume) noexcept;

bool VrFlattenLookPitch() noexcept;
void VrBeginBallCamera(const CTransform4f& firstPersonXf) noexcept;
CVector3f VrBallCameraEntryDirection() noexcept;
CTransform4f VrBallCameraBaseTransform(const CTransform4f& camera, float weight = 1.f) noexcept;
void VrBeginUnmorphCamera(const CTransform4f& camera, const CVector3f& eyePosition) noexcept;
CTransform4f VrUnmorphCameraBase(const CTransform4f& camera) noexcept;
CTransform4f VrUnmorphFacingTransform(const CTransform4f& player) noexcept;
CTransform4f VrUnmorphCameraTransform(const CVector3f& eyePosition, float progress) noexcept;
bool VrNoCameraBob() noexcept;
bool VrNoArmCannonFidget() noexcept;
bool VrRemoveCinematicBars() noexcept;
bool VrSkyAtInfinity() noexcept;
bool VrHideSpaceWarp() noexcept;
bool VrScanWindowNoZoom() noexcept;
void VrNoteMessageBox(bool open, bool cinematic) noexcept;
bool VrMessageBoxOpen() noexcept;
bool VrMessageBoxCinematic() noexcept;
bool VrMessageBoxInView() noexcept;
bool VrFloatingHud() noexcept;
void VrNoteGameMenu(bool open) noexcept;
bool VrGameMenuOpen() noexcept;
bool VrGameMenuInView() noexcept;
void VrMapHologram(float& distance, float& halfHeight, float& clearance, float& nearPlane) noexcept;
void VrHeadLockedScales(float& xy, float& depth) noexcept;
void VrResetEyeDepth() noexcept;
void VrScreenPlane(float& halfWidth, float& halfHeight, float& distance) noexcept;
void VrSetPauseScreenRoute(unsigned route) noexcept;
class VrPauseModel3D {
public:
    VrPauseModel3D() noexcept;
    ~VrPauseModel3D() noexcept;
    VrPauseModel3D(const VrPauseModel3D&) = delete;
    VrPauseModel3D& operator=(const VrPauseModel3D&) = delete;
    bool Active() const noexcept { return active_; }

private:
    bool active_ = false;
};
int VrBeamWheelHoverBeam() noexcept;

CTransform4f VrTrackingToWorldTransform(const CPlayer& player, const CTransform4f& cameraXf) noexcept;
void VrWristVisorDraw(const CStateManager& mgr) noexcept;
void VrWristCaptureModels(CGuiModel* const* icons, CGuiModel* const* frames) noexcept;
void VrWristForgetModel(const CGuiModel* widget) noexcept;

bool VrCannonTransform(const CStateManager& mgr, const CPlayer& player, const CTransform4f& cameraXf,
                       CTransform4f& gunXf) noexcept;
bool VrCannonTracked() noexcept;
bool VrPadAimTurn(const CStateManager& mgr, const CPlayer& player, const CTransform4f& cameraXf,
                  CTransform4f& turn) noexcept;
bool VrPadAimRay(const CStateManager& mgr, CVector3f& origin, CVector3f& direction) noexcept;
bool VrMirrorWeaponModels() noexcept;
CTransform4f VrWeaponModelTransform(const CTransform4f& pose) noexcept;
bool VrCannonAim(const CPlayer& player, const CTransform4f& cameraXf,
                 CVector3f& origin, CVector3f& direction) noexcept;
bool VrCannonTargetPoint(const CStateManager& mgr, CVector3f& point) noexcept;
void VrResetCannonSmoothing() noexcept;

void VrLookTargetUpdate(CStateManager& mgr, const CPlayer& player) noexcept;
bool VrLookToScanTarget(const CStateManager& mgr, TUniqueId& id) noexcept;
const TUniqueId* VrLookToScanNearby(const CStateManager& mgr, int& count) noexcept;
bool VrLookToLockTarget(const CStateManager& mgr, TUniqueId gamePick, TUniqueId& id) noexcept;
bool VrLookHoldsFacing(const CStateManager& mgr, const CPlayer& player) noexcept;
CVector3f VrCannonModelOffsetWorld() noexcept;
void VrSetCannonCollisionPush(const CVector3f& push) noexcept;
CVector3f VrCannonCollisionPush() noexcept;
bool VrOffHandGrip(const CPlayer& player, const CTransform4f& cameraXf, CTransform4f& gripXf,
                   bool& trigger, float& unitsPerMeter, CTransform4f* aimXf = nullptr) noexcept;
void VrSetOffGripClaimed(bool claimed) noexcept;
bool VrOffGripClaimed() noexcept;
void VrSetFireInputs(bool autofireBound, bool autofireHeld, bool grabHeld) noexcept;
bool VrAutofireBound() noexcept;
bool VrAutofireHeld() noexcept;
bool VrGrabHeld() noexcept;
void VrSetShootAxisMode(float press) noexcept;
float VrShootAxisPress() noexcept;
void VrSetShootAxis(float value) noexcept;
float VrShootAxis() noexcept;
void VrSetDashInput(bool held, float moveX, float moveY) noexcept;
bool VrDashHeld() noexcept;
void VrSetDashEnabled(bool enabled) noexcept;
bool VrDashEnabled() noexcept;
void VrDashStick(float& moveX, float& moveY) noexcept;
void VrSetStompEnabled(bool enabled) noexcept;
bool VrStompEnabled() noexcept;
void VrSetStompInput(bool held) noexcept;
bool VrStompHeld() noexcept;
void VrSetKickInput(bool held) noexcept;
bool VrKickHeld() noexcept;
void VrSetMetroidBinding(int binding) noexcept;
int VrMetroidBinding() noexcept;
void VrSetMetroidInput(bool held) noexcept;
bool VrMetroidHeld() noexcept;
void VrSetOffHandAnchored(bool anchored) noexcept;
bool VrOffHandAnchored() noexcept;
void VrClearGameplayInputs() noexcept;

void VrMenuUpdate() noexcept;

}
