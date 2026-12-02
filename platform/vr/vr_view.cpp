// SPDX-License-Identifier: GPL-3.0-or-later

#include "vr/vr_view.h"

#include "vr/openxr_controller_snapshot.h"
#include "vr/openxr_integration.h"
#include "vr/prime_vr_policy.h"
#include "vr/vr_beam_wheel.h"
#include "vr/vr_pad.h"
#include "vr/vr_settings.h"
#include "vr/vr_room_scale.h"
#include "port_surface_culling_math.h"

#include "Kyoto/Graphics/CGraphics.hpp"
#include "Kyoto/Math/CFrustumPlanes.hpp"
#include "MetaRender/CCubeRenderer.hpp"
#include "aurora/gfx.h"
#include "dolphin/gx/GXAurora.h"
#include "Kyoto/Math/CQuaternion.hpp"
#include "MetroidPrime/CStateManager.hpp"
#include "MetroidPrime/CGameCollision.hpp"
#include "MetroidPrime/CGroundMovement.hpp"
#include "Collision/CCollisionInfo.hpp"
#include "Collision/CCollisionPrimitive.hpp"
#include "WorldFormat/CMetroidAreaCollider.hpp"
#include "MetroidPrime/Cameras/CCameraManager.hpp"
#include "MetroidPrime/Player/CPlayer.hpp"
#include "MetroidPrime/Tweaks/CTweakPlayer.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace PortVr {
namespace {

constexpr float kPi = 3.14159265358979f;
constexpr float kDegreesToRadians = kPi / 180.0f;
constexpr float kCannonSmoothKeep = 0.24f;
constexpr float kCannonSnapDistance = 2.0f;
constexpr float kModelForwardBackOffset = -0.080f;

struct CannonState {
    bool tracked = false;
    bool smoothValid = false;
    CQuaternion smoothRotation;
    CVector3f smoothPosition;
    CVector3f modelOffsetWorld;
};
CannonState s_cannon;
float s_ballEntryYaw = 0.f;
CVector3f s_ballEntryDirection(0.f, 1.f, 0.f);
CTransform4f s_unmorphBase = CTransform4f::Identity();
CTransform4f s_unmorphFacing = CTransform4f::Identity();
CVector3f s_unmorphOffset = CVector3f::Zero();
RoomScale::State s_roomScale;

bool ImmersiveNow() noexcept {
    if (!OpenXRIsRunning()) {
        return false;
    }
    return PrimeVRPolicyGetSnapshot().presentation == VRPresentationMode::Immersive;
}

CVector3f PrimeFromXr(const std::array<float, 3>& v) noexcept { return CVector3f(v[0], -v[2], v[1]); }

CQuaternion PrimeFromXr(const std::array<float, 4>& q) noexcept { return CQuaternion(q[3], q[0], -q[2], q[1]); }

CQuaternion AxisQuaternion(float x, float y, float z, float radians) noexcept {
    const float half = 0.5f * radians;
    const float s = std::sin(half);
    return CQuaternion(std::cos(half), x * s, y * s, z * s);
}

CQuaternion BodyYaw(const CTransform4f& cameraXf) noexcept {
    CVector3f forward = cameraXf.GetForward();
    forward[kDZ] = 0.f;
    if (!forward.CanBeNormalized()) {
        return CQuaternion::NoRotation();
    }
    forward.Normalize();
    return AxisQuaternion(0.f, 0.f, 1.f, std::atan2(-forward.GetX(), forward.GetY()));
}

bool HeadRotation(CTransform4f& rotation) noexcept {
    OpenXRFrameRequest request{};
    if (!OpenXRLatestFrameRequest(request) || !request.head_valid) {
        return false;
    }
    rotation = PrimeFromXr(request.head_orientation).BuildNormalized().BuildTransform4f();
    return true;
}

CVector3f RoomScaleOffset(const OpenXRFrameRequest& request) noexcept {
    if (!s_roomScale.valid || !request.immersive || !request.base_valid ||
        request.tracking_origin_generation != s_roomScale.generation) {
        return CVector3f::Zero();
    }
    const float lean = GetVrSettings().lean_back_degrees * kDegreesToRadians;
    return AxisQuaternion(1.f, 0.f, 0.f, -lean).Transform(PrimeFromXr(s_roomScale.consumed)) *
           request.units_per_meter;
}

CQuaternion Nlerp(const CQuaternion& from, CQuaternion to, float t) noexcept {
    if (CQuaternion::Dot(from, to) < 0.f) {
        to = CQuaternion(-to.GetScalar(), -to.GetVector());
    }
    const float keep = 1.f - t;
    return CQuaternion(from.GetScalar() * keep + to.GetScalar() * t,
                       from.GetVector() * keep + to.GetVector() * t)
        .BuildNormalized();
}

}

bool VrImmersive() noexcept { return ImmersiveNow(); }

namespace {
bool s_visorDraw = false;
}

void VrBeginVisorDraw() noexcept {
    if (s_visorDraw || !ImmersiveNow()) {
        return;
    }
    s_visorDraw = true;
    AuroraSetStereoDrawRoute(AURORA_STEREO_ROUTE_VISOR);
}

void VrEndVisorDraw() noexcept {
    if (!s_visorDraw) {
        return;
    }
    s_visorDraw = false;
    AuroraSetStereoDrawRoute(AURORA_STEREO_ROUTE_WORLD);
}

bool VrParticlesFaceHead() noexcept { return !s_visorDraw && ImmersiveNow(); }

bool VrEyeTangents(float& tanHalfWidth, float& tanHalfHeight) noexcept {
    OpenXRFrameRequest request{};
    if (!ImmersiveNow() || !OpenXRLatestFrameRequest(request)) {
        return false;
    }
    const auto tangent = [](float angle) {
        const float maxAngle = 85.f * kDegreesToRadians;
        return std::tan(std::min(std::fabs(angle), maxAngle));
    };
    float width = 0.f;
    float height = 0.f;
    for (const auto& fov : request.eye_fov) {
        width = std::max({width, tangent(fov[0]), tangent(fov[1])});
        height = std::max({height, tangent(fov[2]), tangent(fov[3])});
    }
    if (!(width > 0.f && height > 0.f)) {
        return false;
    }
    tanHalfWidth = width;
    tanHalfHeight = height;
    return true;
}

CTransform4f VrRoomScaleCameraTransform(const CTransform4f& cameraXf) noexcept {
    OpenXRFrameRequest request{};
    if (!ImmersiveNow() || !OpenXRLatestFrameRequest(request)) {
        return cameraXf;
    }
    CTransform4f result = cameraXf;
    result.SetTranslation(cameraXf.GetTranslation() - cameraXf.Rotate(RoomScaleOffset(request)));
    return result;
}

void VrRoomScaleUpdate(CStateManager& mgr, CPlayer& player, float dt) noexcept {
    OpenXRFrameRequest request{};
    const bool tracked = ImmersiveNow() && OpenXRLatestFrameRequest(request) &&
                         request.immersive && request.head_valid && request.base_valid;
    const bool enabled = tracked && GetVrSettings().room_scale && dt > 0.f &&
                         mgr.GetGameState() == CStateManager::kGS_Running &&
                         PrimeVRPolicyGetSnapshot().game_mode == VRGameMode::InGame &&
                         !mgr.GetCameraManager()->IsInCinematicCamera() &&
                         player.GetMorphballTransitionState() == CPlayer::kMS_Unmorphed &&
                         player.GetCameraState() == CPlayer::kCS_FirstPerson &&
                         !player.GetControlsFrozen() && !player.IsAttached() &&
                         player.GetGrappleState() == CPlayer::kGS_None && player.GetDeathTime() == 0.f;
    const auto step = s_roomScale.Update(tracked, enabled, request.tracking_origin_generation,
                                        request.head_position, request.base_position);
    if (!enabled) {
        return;
    }
    CVector3f remaining = BodyYaw(mgr.GetCameraManager()->GetSimulationCameraTransform(mgr))
                              .Transform(PrimeFromXr(step) * request.units_per_meter);
    if (!remaining.CanBeNormalized()) {
        return;
    }
    if (player.GetPlayerMovementState() == NPlayer::kMS_OnGround &&
        player.GetMaterialList().HasMaterial(kMT_GroundCollider) && !player.IsStandardCollider()) {
        RoomScale::MoveGroundedDisplacement(player, remaining, dt, [&] {
            if (gkUseNewPlayerMovement) {
                CGroundMovement::MoveGroundCollider_New(mgr, player, dt, nullptr);
            } else {
                CGroundMovement::MoveGroundCollider(mgr, player, dt, nullptr);
            }
        });
        mgr.UpdateActorInSortedLists(player);
        return;
    }
    const CCollisionPrimitive& prim = *player.GetCollisionPrimitive();
    CAABox bounds = prim.CalculateAABox(player.GetPrimitiveTransform());
    bounds.AccumulateBounds(bounds.GetMinPoint() + remaining);
    bounds.AccumulateBounds(bounds.GetMaxPoint() + remaining);
    const CVector3f margin(0.2f, 0.2f, 0.2f);
    CAreaCollisionCache cache(CAABox(bounds.GetMinPoint() - margin, bounds.GetMaxPoint() + margin));
    CGameCollision::BuildAreaCollisionCache(mgr, cache);
    TEntityList nearList;
    mgr.BuildColliderList(nearList, player, cache.GetCacheBounds());
    for (int slide = 0; slide < 3 && remaining.CanBeNormalized(); ++slide) {
        const float length = remaining.Magnitude();
        const CVector3f direction = remaining / length;
        double distance = length;
        CCollisionInfo info;
        TUniqueId hit = kInvalidUniqueId;
        const bool blocked = CGameCollision::DetectCollision_Cached_Moving(
            mgr, cache, prim, player.GetPrimitiveTransform(), player.GetMaterialFilter(),
            nearList, direction, hit, info, distance);
        const float travel = blocked ? std::clamp(float(distance) - 0.002f, 0.f, length) : length;
        player.SetTranslation(player.GetTranslation() + direction * travel);
        if (!blocked) {
            break;
        }
        remaining -= direction * travel;
        CVector3f normal = info.GetNormalLeft();
        normal.SetZ(0.f);
        if (!normal.CanBeNormalized()) {
            break;
        }
        normal.Normalize();
        const float intoWall = CVector3f::Dot(remaining, normal);
        if (intoWall >= 0.f) {
            break;
        }
        remaining -= normal * intoWall;
    }
    mgr.UpdateActorInSortedLists(player);
}

CTransform4f VrHeadFacingTransform(const CTransform4f& cameraXf) noexcept {
    CTransform4f head = CTransform4f::Identity();
    if (!ImmersiveNow() || !HeadRotation(head)) {
        return cameraXf;
    }
    CTransform4f facing = cameraXf.GetRotation() * head;
    facing.SetTranslation(cameraXf.GetTranslation());
    return facing;
}

bool VrHeadGaze(const CTransform4f& cameraXf, CVector3f& origin, CVector3f& direction) noexcept {
    if (!ImmersiveNow()) {
        return false;
    }
    OpenXRFrameRequest request{};
    if (!OpenXRLatestFrameRequest(request) || !request.head_valid) {
        return false;
    }
    const float leanBack = GetVrSettings().lean_back_degrees * kDegreesToRadians;
    const CQuaternion leanInverse = AxisQuaternion(1.f, 0.f, 0.f, -leanBack);
    const CQuaternion head = (leanInverse * PrimeFromXr(request.head_orientation)).BuildNormalized();
    direction = cameraXf.Rotate(head.Transform(CVector3f(0.f, 1.f, 0.f)));
    if (!direction.CanBeNormalized()) {
        return false;
    }
    direction.Normalize();
    CVector3f offset = CVector3f::Zero();
    if (request.base_valid) {
        const std::array<float, 3> fromBase{
            request.head_position[0] - request.base_position[0],
            request.head_position[1] - request.base_position[1],
            request.head_position[2] - request.base_position[2],
        };
        offset = leanInverse.Transform(PrimeFromXr(fromBase)) * request.units_per_meter;
    }
    origin = cameraXf.GetTranslation() + cameraXf.Rotate(offset);
    return true;
}

CTransform4f VrHeadViewTransform(const CTransform4f& cameraXf) noexcept {
    CVector3f origin;
    CVector3f direction;
    if (!VrHeadGaze(cameraXf, origin, direction)) {
        return cameraXf;
    }
    return CTransform4f(VrHeadViewRotation(cameraXf), origin);
}

static CMatrix3f HeadViewRotation(const CTransform4f& cameraXf, bool pausedMap) noexcept {
    const CMatrix3f body = cameraXf.BuildMatrix3f();
    if (!ImmersiveNow() && !(pausedMap && OpenXRIsRunning())) {
        return body;
    }
    OpenXRFrameRequest request{};
    if (!OpenXRLatestFrameRequest(request) || !request.head_valid) {
        return body;
    }
    const float leanBack = GetVrSettings().lean_back_degrees * kDegreesToRadians;
    const CQuaternion leanInverse = AxisQuaternion(1.f, 0.f, 0.f, -leanBack);
    const CQuaternion head = (leanInverse * PrimeFromXr(request.head_orientation)).BuildNormalized();
    const CTransform4f view = cameraXf.GetRotation() * head.BuildTransform4f();
    const CVector3f forward = view.GetForward();
    CVector3f right = CVector3f::Cross(forward, CVector3f(0.f, 0.f, 1.f));
    if (right.Magnitude() < 1.e-3f) {
        right = view.GetRight();
    }
    right.Normalize();
    return CTransform4f::FromColumns(right, forward, CVector3f::Cross(right, forward), CVector3f::Zero())
        .BuildMatrix3f();
}

CMatrix3f VrHeadViewRotation(const CTransform4f& cameraXf) noexcept {
    return HeadViewRotation(cameraXf, false);
}

bool VrMapPlayerYaw(const CTransform4f& cameraXf, float& yaw) noexcept {
    OpenXRFrameRequest request{};
    if (!OpenXRIsRunning() || !OpenXRLatestFrameRequest(request) || !request.head_valid) {
        return false;
    }
    const CVector3f right = HeadViewRotation(cameraXf, true).GetColumn(kDX);
    if (!std::isfinite(right.GetX()) || !std::isfinite(right.GetY()) ||
        right.GetX() * right.GetX() + right.GetY() * right.GetY() < 1.e-6f) {
        return false;
    }
    yaw = std::atan2(right.GetY(), right.GetX());
    return true;
}

bool VrCullingFrustum(const CTransform4f& cameraXf, float nearZ, CFrustumPlanes& frustum) noexcept {
    if (!ImmersiveNow()) {
        return false;
    }
    const PortVrSettings settings = GetVrSettings();
    if (!settings.frustum_culling_enabled) {
        frustum = CFrustumPlanes();
        return true;
    }
    const float degrees = std::clamp(settings.frustum_culling_degrees, 60.0f, 179.0f);
    CTransform4f facing = VrHeadFacingTransform(cameraXf);
    CVector3f headOrigin, headDirection;
    if (VrHeadGaze(cameraXf, headOrigin, headDirection)) {
        facing.SetTranslation(headOrigin);
    } else {
        frustum = CFrustumPlanes();
        return true;
    }
    frustum = CFrustumPlanes(facing, degrees * kDegreesToRadians, 1.0f, nearZ, false, 100.f);
    return true;
}

bool VrFlattenLookPitch() noexcept { return ImmersiveNow(); }

void VrBeginBallCamera(const CTransform4f& firstPersonXf) noexcept {
    s_ballEntryYaw = 0.f;
    s_ballEntryDirection = firstPersonXf.GetForward();
    if (!ImmersiveNow()) {
        return;
    }
    const CVector3f headRight = VrHeadViewRotation(firstPersonXf).GetColumn(kDX);
    const CVector3f bodyRight = firstPersonXf.GetRight();
    const float yaw = std::atan2(headRight.GetY(), headRight.GetX()) -
                      std::atan2(bodyRight.GetY(), bodyRight.GetX());
    s_ballEntryYaw = yaw;
    s_ballEntryDirection = CVector3f(-headRight.GetY(), headRight.GetX(), 0.f);
}

CVector3f VrBallCameraEntryDirection() noexcept { return s_ballEntryDirection; }

CTransform4f VrBallCameraBaseTransform(const CTransform4f& camera, float weight) noexcept {
    if (!ImmersiveNow()) {
        return camera;
    }
    CTransform4f base = camera.GetRotation() *
        AxisQuaternion(0.f, 0.f, 1.f, -s_ballEntryYaw * std::clamp(weight, 0.f, 1.f)).BuildTransform4f();
    base.SetTranslation(camera.GetTranslation());
    return base;
}

void VrBeginUnmorphCamera(const CTransform4f& camera, const CVector3f& eyePosition) noexcept {
    s_unmorphBase = camera.GetRotation();
    CVector3f facing = VrHeadViewRotation(camera).GetColumn(kDY);
    facing.SetZ(0.f);
    if (!facing.CanBeNormalized()) {
        facing = camera.GetForward();
        facing.SetZ(0.f);
    }
    s_unmorphFacing = facing.CanBeNormalized()
        ? CTransform4f::LookAt(CVector3f::Zero(), facing, CVector3f::Up())
        : s_unmorphBase;
    OpenXRFrameRequest request{};
    const CVector3f consumed = OpenXRLatestFrameRequest(request) ? camera.Rotate(RoomScaleOffset(request))
                                                               : CVector3f::Zero();
    s_unmorphOffset = camera.GetTranslation() + consumed - eyePosition;
}

CTransform4f VrUnmorphCameraBase(const CTransform4f& camera) noexcept {
    CTransform4f view = s_unmorphBase;
    view.SetTranslation(camera.GetTranslation());
    return view;
}

CTransform4f VrUnmorphFacingTransform(const CTransform4f& player) noexcept {
    CTransform4f facing = s_unmorphFacing;
    facing.SetTranslation(player.GetTranslation());
    return facing;
}

CTransform4f VrUnmorphCameraTransform(const CVector3f& eyePosition, float progress) noexcept {
    CTransform4f view = s_unmorphBase;
    view.SetTranslation(eyePosition + s_unmorphOffset * (1.f - std::clamp(progress, 0.f, 1.f)));
    return view;
}

bool VrSurfaceCullingVolume(const CTransform4f& cameraXf,
                            PortSurfaceCulling::StereoVolume& volume) noexcept {
    volume = {};
    const PortVrSettings settings = GetVrSettings();
    OpenXRFrameRequest request{};
    if (!settings.frustum_culling_enabled || !ImmersiveNow() ||
        !OpenXRLatestFrameRequest(request) || !request.immersive || !request.head_valid ||
        !request.base_valid || !std::isfinite(request.units_per_meter) || request.units_per_meter <= 0.f) {
        return false;
    }
    const CQuaternion leanInverse = AxisQuaternion(1.f, 0.f, 0.f, -settings.lean_back_degrees * kDegreesToRadians);
    const auto vector = [](const CVector3f& v) {
        return PortSurfaceCulling::Vector{v.GetX(), v.GetY(), v.GetZ()};
    };
    for (size_t eye = 0; eye < 2; ++eye) {
        float norm = 0.f;
        for (float component : request.eye_orientation[eye]) { norm += component * component; }
        if (!std::isfinite(norm) || norm < 1.e-8f) { return false; }
        const CQuaternion rotation = (leanInverse * PrimeFromXr(request.eye_orientation[eye])).BuildNormalized();
        const CTransform4f facing = cameraXf.GetRotation() * rotation.BuildTransform4f();
        const std::array<float, 3> fromBase{
            request.eye_position[eye][0] - request.base_position[0],
            request.eye_position[eye][1] - request.base_position[1],
            request.eye_position[eye][2] - request.base_position[2],
        };
        const CVector3f origin = cameraXf.GetTranslation() +
            cameraXf.Rotate(leanInverse.Transform(PrimeFromXr(fromBase)) * request.units_per_meter);
        if (!volume.eyes[eye].Build(vector(origin), vector(facing.GetRight()), vector(facing.GetForward()),
                                   vector(facing.GetUp()), request.eye_fov[eye],
                                   7.5f * kDegreesToRadians, 0.10f * request.units_per_meter)) {
            return false;
        }
    }
    return true;
}

bool VrNoCameraBob() noexcept { return ImmersiveNow() && GetVrSettings().patch_no_idle_sway; }

bool VrNoArmCannonFidget() noexcept {
    return ImmersiveNow() && GetVrSettings().patch_disable_arm_cannon_idle_fidget;
}

bool VrRemoveCinematicBars() noexcept {
    return OpenXRIsRunning() && GetVrSettings().remove_cinematic_bars;
}

bool VrSkyAtInfinity() noexcept { return OpenXRIsRunning() && GetVrSettings().sky_at_infinity; }

bool VrHideSpaceWarp() noexcept { return OpenXRIsRunning() && !GetVrSettings().space_warp; }

bool VrScanWindowNoZoom() noexcept { return ImmersiveNow() && !GetVrSettings().scan_zoom; }

namespace {
bool s_messageBoxOpen = false;
bool s_messageBoxCinematic = false;
}

void VrNoteMessageBox(bool open, bool cinematic) noexcept {
    s_messageBoxOpen = open;
    s_messageBoxCinematic = open && cinematic;
}

bool VrMessageBoxOpen() noexcept { return s_messageBoxOpen; }

bool VrMessageBoxCinematic() noexcept { return s_messageBoxCinematic; }

bool VrFloatingHud() noexcept { return GetVrSettings().floating_hud; }

namespace {
bool s_gameMenuOpen = false;
constexpr float kMapHologramDistanceMeters = 1.2f;
constexpr float kMapHologramHalfHeightMeters = 0.45f;
constexpr float kMapHologramClearanceMeters = 0.5f;
constexpr float kMapHologramNearMeters = 0.3f;
}

void VrNoteGameMenu(bool open) noexcept { s_gameMenuOpen = open; }

bool VrGameMenuOpen() noexcept { return s_gameMenuOpen; }

bool VrGameMenuInView() noexcept {
    return s_gameMenuOpen && OpenXRIsRunning() &&
           PrimeVRPolicyPresentationFor(VRGameMode::Paused) == VRPresentationMode::Immersive;
}

namespace {
unsigned s_pauseScreenRoute = 0;
constexpr float kPauseModelAheadMeters = 0.15f;
}

void VrHeadLockedScales(float& xy, float& depth) noexcept {
    const PortVrSettings& settings = GetVrSettings();
    depth = settings.metroid_hud_distance;
    xy = settings.metroid_hud_size * settings.metroid_hud_distance;
}

void VrResetEyeDepth() noexcept {
    const CGraphics::CProjectionState projection = CGraphics::GetProjectionState();
    const CTransform4f viewPoint = CGraphics::GetViewMatrix();
    const CTransform4f model = CGraphics::GetModelMatrix();
    const float depthNear = CGraphics::GetDepthNear();
    const float depthFar = CGraphics::GetDepthFar();
    const rstl::pair< CVector2f, CVector2f > vp = gpRender->SetViewportOrtho(true, -4096.f, 4096.f);
    const CVector2f& lt = vp.first;
    const CVector2f& rb = vp.second;
    CGraphics::SetDepthRange(1.f, 1.f);
    gpRender->SetModelMatrix(CTransform4f::Identity());
    gpRender->SetBlendMode_NoColorWrite();
    CGraphics::SetDepthWriteMode(true, kE_Always, true);
    gpRender->BeginTriangleStrip(4);
    gpRender->PrimColor(CColor::White());
    gpRender->PrimVertex(CVector3f(lt.GetX() - 1.f, 0.f, 1.f + rb.GetY()));
    gpRender->PrimVertex(CVector3f(lt.GetX() - 1.f, 0.f, lt.GetY() - 1.f));
    gpRender->PrimVertex(CVector3f(1.f + rb.GetX(), 0.f, 1.f + rb.GetY()));
    gpRender->PrimVertex(CVector3f(1.f + rb.GetX(), 0.f, lt.GetY() - 1.f));
    gpRender->EndPrimitive();
    CGraphics::SetDepthWriteMode(true, kE_LEqual, true);
    gpRender->SetBlendMode_AlphaBlended();
    CGraphics::SetDepthRange(depthNear, depthFar);
    gpRender->SetModelMatrix(model);
    CGraphics::SetViewPointMatrix(viewPoint);
    CGraphics::SetProjectionState(projection);
}

void VrScreenPlane(float& halfWidth, float& halfHeight, float& distance) noexcept {
    const PortVrSettings& settings = GetVrSettings();
    const float unitsPerMeter = settings.world_scale;
    const CViewport& viewport = CGraphics::GetViewport();
    halfWidth = 0.5f * settings.screen_width_meters * unitsPerMeter;
    halfHeight = viewport.mWidth > 0 ? halfWidth * static_cast< float >(viewport.mHeight) /
                                           static_cast< float >(viewport.mWidth)
                                     : 0.f;
    distance = settings.screen_distance_meters * unitsPerMeter;
}

void VrSetPauseScreenRoute(unsigned route) noexcept { s_pauseScreenRoute = route; }

VrPauseModel3D::VrPauseModel3D() noexcept {
    if (s_pauseScreenRoute == 0) {
        return;
    }
    const CGraphics::CProjectionState& projection = CGraphics::GetProjectionState();
    const float height = std::fabs(projection.GetTop() - projection.GetBottom());
    const float depth = (CGraphics::GetViewMatrix().GetQuickInverse() * CVector3f::Zero()).GetY();
    float halfWidth = 0.f;
    float halfHeight = 0.f;
    float distance = 0.f;
    VrScreenPlane(halfWidth, halfHeight, distance);
    if (!projection.IsPerspective() || height <= 0.f || depth <= projection.GetNear() ||
        halfHeight <= 0.f || distance <= 0.f) {
        return;
    }
    const float focalY = 2.f * projection.GetNear() / height;
    const float unitsPerMeter = GetVrSettings().world_scale;
    const float ahead = std::max(0.5f * distance, distance - kPauseModelAheadMeters * unitsPerMeter);
    const float scale = halfHeight * focalY / depth * (ahead / distance);
    const float offsetZ = scale * depth - ahead;
    AuroraSetStereoDrawRoute(AURORA_STEREO_ROUTE_WORLD);
    VrResetEyeDepth();
    AuroraSetStereoDrawRoute(s_pauseScreenRoute == AURORA_STEREO_ROUTE_FLOATING_HUD ? AURORA_STEREO_ROUTE_FLOATING_3D
                                                                                 : AURORA_STEREO_ROUTE_ANCHORED_3D);
    AuroraSetStereoPlacement3D(scale, 0.f, 0.f, offsetZ);
    active_ = true;
}

VrPauseModel3D::~VrPauseModel3D() noexcept {
    if (!active_) {
        return;
    }
    AuroraSetStereoPlacement3D(1.f, 0.f, 0.f, 0.f);
    AuroraSetStereoDrawRoute(s_pauseScreenRoute);
}

void VrMapHologram(float& distance, float& halfHeight, float& clearance, float& nearPlane) noexcept {
    const float unitsPerMeter = GetVrSettings().world_scale;
    distance = kMapHologramDistanceMeters * unitsPerMeter;
    halfHeight = kMapHologramHalfHeightMeters * unitsPerMeter;
    clearance = kMapHologramClearanceMeters * unitsPerMeter;
    nearPlane = kMapHologramNearMeters * unitsPerMeter;
}

bool VrMessageBoxInView() noexcept {
    if (!s_messageBoxOpen || !OpenXRIsRunning()) {
        return false;
    }
    const VRGameMode mode = s_messageBoxCinematic ? VRGameMode::Cinematic : VRGameMode::Message;
    return PrimeVRPolicyPresentationFor(mode) == VRPresentationMode::Immersive;
}

int VrBeamWheelHoverBeam() noexcept {
    if (!GetVrSettings().beam_wheel_hud_highlight) {
        return -1;
    }
    const VrPadState pad = GetVrPadState();
    if (!pad.active || !pad.gameplay || !pad.weapon_panel) {
        return -1;
    }
    if (pad.weapon_selected < 0 || pad.weapon_selected > 3) {
        return -1;
    }
    return BeamWheel::GameBeamId(static_cast<BeamWheel::Beam>(pad.weapon_selected));
}

CTransform4f VrTrackingToWorldTransform(const CPlayer& player, const CTransform4f& cameraXf) noexcept {
    const auto settings = GetVrSettings();
    OpenXRPoseState head;
    OpenXRGetHandAndHead(0, nullptr, &head);
    OpenXRFrameRequest request{};
    const bool haveRequest = OpenXRLatestFrameRequest(request);
    const float scale = haveRequest && request.units_per_meter > 0.f ? request.units_per_meter : settings.world_scale;
    std::array<float, 3> base{};
    if (haveRequest && request.base_valid) {
        base = request.base_position;
        if (s_roomScale.valid && request.tracking_origin_generation == s_roomScale.generation) {
            base[0] += s_roomScale.consumed[0]; base[2] += s_roomScale.consumed[2];
        }
    } else if (head.valid) base = head.position;
    const auto body = BodyYaw(cameraXf);
    const auto origin = player.GetEyePosition() - body.Transform(PrimeFromXr(base) * scale);
    const auto x = body.Transform(CVector3f(scale, 0.f, 0.f));
    const auto y = body.Transform(CVector3f(0.f, 0.f, scale));
    const auto z = body.Transform(CVector3f(0.f, -scale, 0.f));
    return CTransform4f(x.GetX(), y.GetX(), z.GetX(), origin.GetX(),
                        x.GetY(), y.GetY(), z.GetY(), origin.GetY(),
                        x.GetZ(), y.GetZ(), z.GetZ(), origin.GetZ());
}

namespace {
bool TrackedCannonPose(const CPlayer& player, const CTransform4f& cameraXf,
                       const PortVrSettings& settings, CVector3f& worldPosition,
                       CQuaternion& worldRotation, float& scale) noexcept {
    if (!settings.patch_cannon_rotation || !ImmersiveNow()) {
        return false;
    }
    OpenXRControllerState hand;
    OpenXRPoseState head;
    const bool runtimeActive = OpenXRGetHandAndHead(settings.use_right_hand ? 1 : 0, &hand, &head);
    if (!runtimeActive || !hand.connected || !hand.aim_pose.valid) {
        return false;
    }

    OpenXRFrameRequest request{};
    const bool haveRequest = OpenXRLatestFrameRequest(request);
    scale = haveRequest && request.units_per_meter > 0.f ? request.units_per_meter : settings.world_scale;
    std::array<float, 3> base{};
    if (haveRequest && request.base_valid) {
        base = request.base_position;
        if (s_roomScale.valid && request.tracking_origin_generation == s_roomScale.generation) {
            base[0] += s_roomScale.consumed[0];
            base[2] += s_roomScale.consumed[2];
        }
    } else if (head.valid) {
        base = head.position;
    }
    const std::array<float, 3> relativeXr{
        hand.aim_pose.position[0] - base[0],
        hand.aim_pose.position[1] - base[1],
        hand.aim_pose.position[2] - base[2],
    };
    const CVector3f relative =
        PrimeFromXr(relativeXr) * scale +
        CVector3f(settings.offset_x * scale, -settings.offset_z * scale, settings.offset_y * scale);

    const CQuaternion body = BodyYaw(cameraXf);
    worldPosition = player.GetEyePosition() + body.Transform(relative);

    const CQuaternion offsets = AxisQuaternion(0.f, 0.f, 1.f, settings.rot_offset_y * kDegreesToRadians) *
                                AxisQuaternion(1.f, 0.f, 0.f, settings.rot_offset_x * kDegreesToRadians) *
                                AxisQuaternion(0.f, 1.f, 0.f, -settings.rot_offset_z * kDegreesToRadians);
    worldRotation = (body * PrimeFromXr(hand.aim_pose.orientation) * offsets).BuildNormalized();
    return true;
}
}

bool VrCannonAim(const CPlayer& player, const CTransform4f& cameraXf,
                 CVector3f& origin, CVector3f& direction) noexcept {
    CQuaternion rotation;
    float scale;
    if (!TrackedCannonPose(player, cameraXf, GetVrSettings(), origin, rotation, scale)) {
        return false;
    }
    direction = rotation.Transform(CVector3f(0.f, 1.f, 0.f));
    return true;
}

bool VrOffHandGrip(const CPlayer& player, const CTransform4f& cameraXf, CTransform4f& gripXf,
                   bool& trigger, float& unitsPerMeter, CTransform4f* aimXf) noexcept {
    if (!ImmersiveNow()) {
        return false;
    }
    const PortVrSettings settings = GetVrSettings();
    OpenXRControllerState hand;
    OpenXRPoseState head;
    const bool runtimeActive = OpenXRGetHandAndHead(settings.use_right_hand ? 0 : 1, &hand, &head);
    if (!runtimeActive || !hand.connected || !hand.grip_pose.valid) {
        return false;
    }
    OpenXRFrameRequest request{};
    const bool haveRequest = OpenXRLatestFrameRequest(request);
    unitsPerMeter = haveRequest && request.units_per_meter > 0.f ? request.units_per_meter : settings.world_scale;
    std::array<float, 3> base{};
    if (haveRequest && request.base_valid) {
        base = request.base_position;
        if (s_roomScale.valid && request.tracking_origin_generation == s_roomScale.generation) {
            base[0] += s_roomScale.consumed[0];
            base[2] += s_roomScale.consumed[2];
        }
    } else if (head.valid) {
        base = head.position;
    }
    const std::array<float, 3> relativeXr{
        hand.grip_pose.position[0] - base[0],
        hand.grip_pose.position[1] - base[1],
        hand.grip_pose.position[2] - base[2],
    };
    const CQuaternion body = BodyYaw(cameraXf);
    gripXf = (body * PrimeFromXr(hand.grip_pose.orientation)).BuildNormalized().BuildTransform4f();
    gripXf.SetTranslation(player.GetEyePosition() + body.Transform(PrimeFromXr(relativeXr) * unitsPerMeter));
    if (aimXf != nullptr) {
        *aimXf = gripXf;
        if (hand.aim_pose.valid) {
            const std::array<float, 3> aimRelativeXr{
                hand.aim_pose.position[0] - base[0],
                hand.aim_pose.position[1] - base[1],
                hand.aim_pose.position[2] - base[2],
            };
            *aimXf = (body * PrimeFromXr(hand.aim_pose.orientation)).BuildNormalized().BuildTransform4f();
            aimXf->SetTranslation(player.GetEyePosition() +
                                  body.Transform(PrimeFromXr(aimRelativeXr) * unitsPerMeter));
        }
    }
    trigger = hand.trigger_click || hand.trigger_value > 0.5f;
    return true;
}

namespace {
bool s_offGripClaimed = false;
}

void VrSetOffGripClaimed(bool claimed) noexcept { s_offGripClaimed = claimed; }

bool VrOffGripClaimed() noexcept { return s_offGripClaimed; }

namespace {
bool s_autofireBound = false;
bool s_autofireHeld = false;
bool s_grabHeld = false;
}

void VrSetFireInputs(bool autofireBound, bool autofireHeld, bool grabHeld) noexcept {
    s_autofireBound = autofireBound;
    s_autofireHeld = autofireHeld;
    s_grabHeld = grabHeld;
}

bool VrAutofireBound() noexcept { return s_autofireBound && ImmersiveNow(); }

bool VrAutofireHeld() noexcept { return s_autofireHeld && ImmersiveNow(); }

bool VrGrabHeld() noexcept { return s_grabHeld && ImmersiveNow(); }

namespace {
float s_shootAxisPress = 0.f;
float s_shootAxis = 0.f;
}

void VrSetShootAxisMode(float press) noexcept { s_shootAxisPress = press; }

float VrShootAxisPress() noexcept { return ImmersiveNow() ? s_shootAxisPress : 0.f; }

void VrSetShootAxis(float value) noexcept { s_shootAxis = value; }

float VrShootAxis() noexcept { return ImmersiveNow() ? s_shootAxis : -1.f; }

namespace {
bool s_dashHeld = false;
float s_dashX = 0.f;
float s_dashY = 0.f;
bool s_dashWait = false;
bool s_stompWait = false;
bool s_kickWait = false;
bool s_metroidWait = false;
bool PressAfterRelease(bool held, bool& wait) noexcept {
    if (wait && !held) {
        wait = false;
    }
    return held && !wait;
}
}

void VrSetDashInput(bool held, float moveX, float moveY) noexcept {
    s_dashHeld = PressAfterRelease(held, s_dashWait);
    s_dashX = moveX;
    s_dashY = moveY;
}

bool VrDashHeld() noexcept { return s_dashHeld && ImmersiveNow(); }

namespace {
bool s_dashEnabled = true;
}

void VrSetDashEnabled(bool enabled) noexcept { s_dashEnabled = enabled; }
bool VrDashEnabled() noexcept { return s_dashEnabled; }

void VrDashStick(float& moveX, float& moveY) noexcept {
    moveX = s_dashX;
    moveY = s_dashY;
}

namespace {
bool s_stompEnabled = false;
bool s_stompHeld = false;
}

void VrSetStompEnabled(bool enabled) noexcept { s_stompEnabled = enabled; }
bool VrStompEnabled() noexcept { return s_stompEnabled && ImmersiveNow(); }
namespace {
bool s_kickHeld = false;
bool s_offHandAnchored = false;
}
void VrSetKickInput(bool held) noexcept { s_kickHeld = PressAfterRelease(held, s_kickWait); }
bool VrKickHeld() noexcept { return s_kickHeld && ImmersiveNow(); }
namespace {
int s_metroidBinding = 5;
bool s_metroidHeld = false;
}
void VrSetMetroidBinding(int binding) noexcept { s_metroidBinding = binding; }
int VrMetroidBinding() noexcept { return s_metroidBinding; }
void VrSetMetroidInput(bool held) noexcept { s_metroidHeld = PressAfterRelease(held, s_metroidWait); }
bool VrMetroidHeld() noexcept { return s_metroidHeld && ImmersiveNow(); }
void VrSetOffHandAnchored(bool anchored) noexcept { s_offHandAnchored = anchored; }
bool VrOffHandAnchored() noexcept { return s_offHandAnchored && ImmersiveNow(); }
void VrSetStompInput(bool held) noexcept { s_stompHeld = PressAfterRelease(held, s_stompWait); }
bool VrStompHeld() noexcept { return s_stompHeld && ImmersiveNow(); }
void VrClearGameplayInputs() noexcept {
    s_autofireHeld = false;
    s_grabHeld = false;
    s_dashWait = s_dashWait || s_dashHeld;
    s_stompWait = s_stompWait || s_stompHeld;
    s_kickWait = s_kickWait || s_kickHeld;
    s_metroidWait = s_metroidWait || s_metroidHeld;
    s_dashHeld = false;
    s_dashX = 0.f;
    s_dashY = 0.f;
    s_stompHeld = false;
    s_kickHeld = false;
    s_metroidHeld = false;
}

bool VrCannonTransform(const CStateManager& mgr, const CPlayer& player, const CTransform4f& cameraXf,
                       CTransform4f& gunXf) noexcept {
    (void)mgr;
    s_cannon.tracked = false;
    s_cannon.modelOffsetWorld = CVector3f::Zero();
    const PortVrSettings settings = GetVrSettings();
    CVector3f worldPosition;
    CQuaternion worldRotation;
    float scale;
    if (!TrackedCannonPose(player, cameraXf, settings, worldPosition, worldRotation, scale)) {
        s_cannon.smoothValid = false;
        return false;
    }

    const CVector3f jump = worldPosition - s_cannon.smoothPosition;
    if (!s_cannon.smoothValid || CVector3f::Dot(jump, jump) > kCannonSnapDistance * kCannonSnapDistance) {
        s_cannon.smoothRotation = worldRotation;
        s_cannon.smoothPosition = worldPosition;
        s_cannon.smoothValid = true;
    } else {
        s_cannon.smoothPosition = s_cannon.smoothPosition * kCannonSmoothKeep + worldPosition * (1.f - kCannonSmoothKeep);
        s_cannon.smoothRotation = Nlerp(s_cannon.smoothRotation, worldRotation, 1.f - kCannonSmoothKeep);
    }

    gunXf = s_cannon.smoothRotation.BuildTransform4f();
    gunXf.SetTranslation(s_cannon.smoothPosition);
    const CVector3f modelLocal(settings.model_offset_x * scale,
                               (kModelForwardBackOffset + settings.model_offset_y) * scale,
                               settings.model_offset_z * scale);
    s_cannon.modelOffsetWorld = gunXf.Rotate(modelLocal);
    s_cannon.tracked = true;
    return true;
}

bool VrCannonTracked() noexcept { return s_cannon.tracked; }

namespace {
struct PadAimState {
    bool stamped = false;
    unsigned int stamp = 0;
    CVector3f local = CVector3f(0.f, 1.f, 0.f);
    bool active = false;
    CVector3f origin = CVector3f::Zero();
    CVector3f direction = CVector3f(0.f, 1.f, 0.f);
};
PadAimState s_padAim;
constexpr float kPadAimMaxStep = 9.f * kDegreesToRadians;

CVector3f TurnToward(const CVector3f& from, const CVector3f& to, float maxAngle) noexcept {
    const float cosine = std::clamp(CVector3f::Dot(from, to), -1.f, 1.f);
    const float angle = std::acos(cosine);
    if (angle <= maxAngle) {
        return to;
    }
    CVector3f across = to - from * cosine;
    if (!across.CanBeNormalized()) {
        across = CVector3f(0.f, 0.f, 1.f) - from * from.GetZ();
        if (!across.CanBeNormalized()) {
            return to;
        }
    }
    across.Normalize();
    return from * std::cos(maxAngle) + across * std::sin(maxAngle);
}
}

bool VrPadAimTurn(const CStateManager& mgr, const CPlayer& player, const CTransform4f& cameraXf,
                  CTransform4f& turn) noexcept {
    if (!ImmersiveNow()) {
        s_padAim.local = CVector3f(0.f, 1.f, 0.f);
        s_padAim.active = false;
        return false;
    }
    const CVector3f pivot = cameraXf.GetTranslation();
    const CTransform4f cameraRotation = cameraXf.GetRotation();

    CVector3f wanted(0.f, 1.f, 0.f);
    if (player.GetMorphballTransitionState() == CPlayer::kMS_Unmorphed) {
        const CPlayer::EPlayerOrbitState orbit = player.GetOrbitState();
        const CVector3f toTarget = player.GetOrbitPoint() - pivot;
        if ((orbit == CPlayer::kOS_OrbitObject || orbit == CPlayer::kOS_ForcedOrbitObject) &&
            mgr.GetObjectById(player.GetOrbitTargetId()) != nullptr && toTarget.CanBeNormalized()) {
            wanted = cameraRotation.TransposeRotate(toTarget.AsNormalized());
        } else if (player.IsInFreeLook()) {
            const float limit = gpTweakPlayer->GetVerticalFreeLookAngleVel();
            const float pitch = std::clamp(player.GetFreeLookAngleX(), -limit, limit);
            const float yaw = player.GetFreeLookAngleZ();
            wanted = CVector3f(std::sin(-yaw) * std::cos(pitch), std::cos(-yaw) * std::cos(pitch), std::sin(pitch));
        }
    }

    const unsigned int stamp = mgr.GetUpdateFrameIndex();
    if (!s_padAim.stamped || stamp != s_padAim.stamp) {
        s_padAim.stamped = true;
        s_padAim.stamp = stamp;
        s_padAim.local = TurnToward(s_padAim.local, wanted, kPadAimMaxStep);
    }
    s_padAim.active = s_padAim.local.GetY() < 1.f - 1.e-6f;
    if (!s_padAim.active) {
        return false;
    }

    const CVector3f aim = cameraRotation.Rotate(s_padAim.local).AsNormalized();
    turn = CTransform4f::LookAt(CVector3f::Zero(), aim) * cameraRotation.GetQuickInverse();
    turn.SetTranslation(pivot - turn.Rotate(pivot));
    s_padAim.origin = pivot;
    s_padAim.direction = aim;
    return true;
}

bool VrPadAimRay(const CStateManager& mgr, CVector3f& origin, CVector3f& direction) noexcept {
    if (!s_padAim.active || !s_padAim.stamped || mgr.GetUpdateFrameIndex() - s_padAim.stamp > 2u) {
        return false;
    }
    origin = s_padAim.origin;
    direction = s_padAim.direction;
    return true;
}

bool VrMirrorWeaponModels() noexcept { return ImmersiveNow() && !GetVrSettings().use_right_hand; }

CTransform4f VrWeaponModelTransform(const CTransform4f& pose) noexcept {
    return VrMirrorWeaponModels() ? pose * CTransform4f::Scale(-1.f, 1.f, 1.f) : pose;
}

void VrResetCannonSmoothing() noexcept { s_cannon.smoothValid = false; }

static CVector3f s_cannonCollisionPush = CVector3f::Zero();
void VrSetCannonCollisionPush(const CVector3f& push) noexcept { s_cannonCollisionPush = push; }
CVector3f VrCannonCollisionPush() noexcept { return s_cannonCollisionPush; }

CVector3f VrCannonModelOffsetWorld() noexcept {
    return s_cannon.tracked ? s_cannon.modelOffsetWorld + s_cannonCollisionPush : CVector3f::Zero();
}

}
