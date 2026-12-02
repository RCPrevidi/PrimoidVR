// SPDX-License-Identifier: GPL-3.0-or-later

#include "vr/vr_pad.h"

#include "vr/openxr_controller_snapshot.h"
#include "vr/openxr_integration.h"
#include "vr/openxr_screen_math.h"
#include "vr/vr_beam_wheel.h"
#include "vr/vr_directional_move.h"
#include "vr/vr_rumble.h"
#include "vr/vr_settings.h"
#include "vr/vr_snap_turn.h"
#include "vr/vr_smooth_turn.h"
#include "vr/vr_controller_layout.h"
#include "vr/vr_visor_dpad.h"
#include "vr/vr_wrist_visor.h"
#include "vr/vr_view.h"
#include "port_log.h"
#if defined(MP_PLATFORM_VISIONOS)
#include "vr/visionos/xr_visionos.h"
#endif

#include "MetroidPrime/CStateManager.hpp"
#include "MetroidPrime/Cameras/CCameraManager.hpp"
#include "MetroidPrime/Player/CPlayer.hpp"
#include "MetroidPrime/Player/CPlayerState.hpp"
#include "MetroidPrime/ScriptObjects/CScriptGrapplePoint.hpp"
#include "MetroidPrime/TCastTo.hpp"

#include <dolphin/pad.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>

namespace PortVr {
namespace {

using screen_math::Quat;
using screen_math::Vec3;

constexpr int8_t kStickFull = 100;
constexpr uint8_t kTriggerFull = 255;
constexpr float kJumpStickThreshold = 0.55f;
constexpr uint32_t kGripGraceSamples = 30;
constexpr uint32_t kBeamPulseSamples = 8;

using BeamWheel::Beam;

struct WheelState {
    bool open = false;
    BeamWheel::Panel panel;
    bool first_sample = true;
    float zero_x = 0.0f;
    float zero_y = 0.0f;
    Beam selected = Beam::None;
    Beam pulse = Beam::None;
    uint32_t pulse_samples = 0;
};

struct MoveState {
    bool owns = false;
    std::array<float, 2> heading{0.0f, 1.0f};
    DirectionalMove::Wish wish;
    float speed = 0.0f;
    float accel = 0.0f;
    float air_accel = 0.0f;
};

std::mutex g_mutex;
VrPadState g_state;
WheelState g_wheel;
VisorDpad::Tracker g_visor;
bool g_walkCarry = false;
WristVisor::Tracker g_wrist;
WristVisor::SelectionQueue g_wristRequests;
int g_wristHover = -1;
SnapTurn::Tracker g_snap;
float g_snap_pending = 0.0f;
MoveState g_move;
DirectionalMove::Ramp g_move_ramp;
bool g_move_ramp_ticked = false;
uint32_t g_move_ramp_tick = 0;
float g_move_speed_scale = 1.0f;
bool g_was_active = false;
bool g_recenter_was_pressed = false;
bool g_was_gameplay = false;
bool g_in_game_menu = false;
uint32_t g_gameplay_samples = 0;
std::atomic<bool> g_custom_layout{false};
std::atomic<bool> g_owns_motor{false};

BOOL ClaimRumbleMotors(u32 chan, u32 cmd) {
    const bool owns = g_owns_motor.load(std::memory_order_relaxed);
    if (chan >= kRumbleChannelCount || (chan == 0 && !owns)) {
        return FALSE;
    }
    OpenXRSetRumble(owns && cmd == PAD_MOTOR_RUMBLE ? 1.0f : 0.0f, static_cast<RumbleChannel>(chan));
    return TRUE;
}

Quat Multiply(const Quat& a, const Quat& b) noexcept {
    return {a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1],
            a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
            a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3],
            a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]};
}

int8_t ToStick(float value) noexcept {
    const float clamped = std::clamp(value, -1.0f, 1.0f);
    return static_cast<int8_t>(std::lround(clamped * kStickFull));
}

bool Pressed(float value) noexcept { return value > 0.5f; }

double NowSeconds() noexcept {
    using namespace std::chrono;
    return duration< double >(steady_clock::now().time_since_epoch()).count();
}

bool VisorPressAccepted(const CStateManager& mgr, const CPlayer& player, bool allowTransition = false) {
    if (player.GetOrbitState() == CPlayer::kOS_Grapple ||
        TCastToConstPtr< CScriptGrapplePoint >(mgr.GetObjectById(player.GetOrbitTargetId()))) {
        return false;
    }
    return player.GetMorphballTransitionState() == CPlayer::kMS_Unmorphed &&
           (allowTransition || !mgr.GetPlayerState()->GetIsVisorTransitioning()) &&
           player.GetPlayerScanState() == CPlayer::kSS_NotScanning;
}

uint16_t DpadButton(VisorDpad::Dir dir) noexcept {
    switch (dir) {
    case VisorDpad::Dir::Up:
        return PAD_BUTTON_UP;
    case VisorDpad::Dir::Right:
        return PAD_BUTTON_RIGHT;
    case VisorDpad::Dir::Down:
        return PAD_BUTTON_DOWN;
    case VisorDpad::Dir::Left:
        return PAD_BUTTON_LEFT;
    default:
        return 0;
    }
}

bool GripPressed(const OpenXRControllerState& hand, bool index, const PortVrSettings& settings) {
    if (index) {
        if (settings.grip_inputs_use_trackpad) {
            return hand.trackpad_force > settings.trackpad_press_threshold || hand.trackpad_click;
        }
        return hand.squeeze_force > settings.index_grip_press_threshold || hand.squeeze_click;
    }
    return hand.squeeze_click || hand.squeeze_value > 0.5f;
}

void SetBeamCStick(Beam beam, PADStatus& pad) noexcept {
    const std::array<int, 2> direction = BeamWheel::CStickDirection(beam);
    if (direction[0] != 0) {
        pad.substickX = static_cast<int8_t>(direction[0] * kStickFull);
    }
    if (direction[1] != 0) {
        pad.substickY = static_cast<int8_t>(direction[1] * kStickFull);
    }
}

void UpdateWeaponWheel(const OpenXRControllerState& weapon, bool modifier, bool gameplay, PADStatus& pad) {
    WheelState& wheel = g_wheel;
    if (wheel.pulse_samples > 0) {
        SetBeamCStick(wheel.pulse, pad);
        if (--wheel.pulse_samples == 0) {
            wheel.pulse = Beam::None;
        }
    }
    if (!modifier || !gameplay) {
        if (wheel.open && wheel.selected != Beam::None) {
            wheel.pulse = wheel.selected;
            wheel.pulse_samples = kBeamPulseSamples;
            SetBeamCStick(wheel.pulse, pad);
        }
        wheel.open = false;
        wheel.selected = Beam::None;
        return;
    }
    const OpenXRPoseState& pose = weapon.aim_pose.valid ? weapon.aim_pose : weapon.grip_pose;
    if (!pose.valid) {
        return;
    }
    if (!wheel.open) {
        wheel.open = true;
        wheel.panel = BeamWheel::OpenPanel(pose.position, pose.orientation);
        wheel.first_sample = true;
        wheel.selected = Beam::None;
    }
    const std::array<float, 2> aim = BeamWheel::Measure(wheel.panel, pose.position, pose.orientation);
    if (wheel.first_sample) {
        wheel.first_sample = false;
        wheel.zero_x = aim[0];
        wheel.zero_y = aim[1];
    }
    wheel.selected = BeamWheel::Pick(aim[0] - wheel.zero_x, aim[1] - wheel.zero_y);
}

void ApplyClassic(const OpenXRControllerState& left, const OpenXRControllerState& right, uint32_t weapon_hand,
                  bool morph_ball, const PortVrSettings& settings,
                  const std::array<bool, 2>& index_grip, PADStatus& pad) {
    const OpenXRControllerState& weapon = weapon_hand == 1 ? right : left;
    const OpenXRControllerState& off = weapon_hand == 1 ? left : right;
    pad.stickX = ToStick(left.thumbstick_x);
    pad.stickY = ToStick(left.thumbstick_y);
    pad.substickX = ToStick(right.thumbstick_x);
    pad.substickY = ToStick(right.thumbstick_y);
    if (settings.custom_layout_enabled) {
        const std::array<OpenXRControllerState, 2> hands{left, right};
        const auto bound = [&](int binding) { return ControllerLayout::Pressed(hands, binding, ControllerLayout::Thresholds(settings)); };
        if (morph_ball) {
            if (bound(settings.custom_bomb)) pad.button |= PAD_BUTTON_A;
            if (bound(settings.custom_unmorph)) pad.button |= PAD_BUTTON_X;
            if (bound(settings.custom_boost)) pad.button |= PAD_BUTTON_B;
            if (bound(settings.custom_power_bomb)) pad.button |= PAD_BUTTON_Y;
            if (bound(settings.custom_spider)) { pad.button |= PAD_TRIGGER_R; pad.triggerRight = 255; }
            if (bound(settings.custom_ball_camera)) { pad.button |= PAD_TRIGGER_L; pad.triggerLeft = 255; }
            pad.substickY = std::min<int8_t>(pad.substickY, 0);
            if (bound(settings.custom_spring)) pad.substickY = kStickFull;
        } else {
            if (bound(settings.custom_confirm)) pad.button |= PAD_BUTTON_A;
            if (bound(settings.custom_back)) pad.button |= PAD_BUTTON_B;
            if (bound(settings.custom_lock)) { pad.button |= PAD_TRIGGER_L; pad.triggerLeft = 255; }
            if (bound(settings.custom_shoot)) { pad.button |= PAD_TRIGGER_R; pad.triggerRight = 255; }
            if (bound(settings.custom_missile)) pad.button |= PAD_BUTTON_Y;
        }
        if (bound(settings.custom_menu_pause)) pad.button |= PAD_BUTTON_START;
        if (bound(settings.custom_map)) pad.button |= PAD_TRIGGER_Z;
        pad.analogA = (pad.button & PAD_BUTTON_A) ? 255 : 0;
        pad.analogB = (pad.button & PAD_BUTTON_B) ? 255 : 0;
        return;
    }
    if (morph_ball ? off.primary : left.primary) pad.button |= PAD_BUTTON_X;
    if (left.secondary) pad.button |= PAD_BUTTON_START;
    if (morph_ball ? weapon.primary : right.primary) pad.button |= PAD_BUTTON_A;
    if (right.secondary) pad.button |= PAD_BUTTON_B;
    if (Pressed(off.trigger_value) || off.trigger_click) {
        pad.button |= PAD_TRIGGER_L;
        pad.triggerLeft = kTriggerFull;
    }
    if (Pressed(weapon.trigger_value) || weapon.trigger_click) {
        pad.button |= PAD_TRIGGER_R;
        pad.triggerRight = kTriggerFull;
    }
    if (settings.grip_inputs_enabled) {
        if (!VrOffGripClaimed() && GripPressed(off, index_grip[weapon_hand == 1 ? 0 : 1], settings)) pad.button |= PAD_TRIGGER_Z;
        if (GripPressed(weapon, index_grip[weapon_hand], settings)) pad.button |= PAD_BUTTON_Y;
    }
}

bool s_jumpWasDown = false;
bool s_visorGripWas = false;
bool s_visorGripOwned = false;

float ApplyGameplay(const OpenXRControllerState& left, const OpenXRControllerState& right, uint32_t weapon_hand,
                   bool orbit, bool grapple, bool grips_ready, const PortVrSettings& settings,
                   const std::array<bool, 2>& index_grip, PADStatus& pad) {
    const OpenXRControllerState& weapon = weapon_hand == 1 ? right : left;
    const OpenXRControllerState& off = weapon_hand == 1 ? left : right;
    const OpenXRControllerState& move = settings.directional_movement_use_right_stick ? right : left;
    const OpenXRControllerState& look = settings.custom_layout_enabled ? (settings.custom_look_hand == 0 ? left : right)
        : settings.directional_movement_use_right_stick ? left : right;
    const std::array<OpenXRControllerState, 2> hands{left, right};
    const bool custom = settings.custom_layout_enabled;
    const int off_grip_binding = (weapon_hand == 1 ? 0 : 1) * ControllerLayout::ControlsPerHand + 4;
    const int grab_binding = custom ? settings.custom_grab : off_grip_binding;
    const auto bound = [&](int binding) {
        if (custom && (binding == settings.custom_beam ||
            (settings.custom_visor_mode == 1 && binding == settings.custom_visor_hold))) return false;
        if (custom && VrOffGripClaimed() && grab_binding != 0 && binding == grab_binding) return false;
        return ControllerLayout::Pressed(hands, binding, ControllerLayout::Thresholds(settings));
    };
    const bool modifier = custom ? ControllerLayout::Pressed(hands, settings.custom_beam, ControllerLayout::Thresholds(settings)) : weapon.secondary;
    const bool a_jump = settings.combat_jump_use_primary_button;

    float turnSpeedScale = 1.0f;
    pad.stickY = ToStick(move.thumbstick_y);
    if (orbit) {
        pad.stickX = ToStick(move.thumbstick_x);
    } else {
        float turn = settings.directional_movement_enabled && !grapple ? 0.0f : move.thumbstick_x;
        if (!settings.snap_turn_enabled && !modifier) {
            const float sensitivity = grapple ? std::min(settings.look_yaw_sensitivity, 1.0f)
                                              : settings.look_yaw_sensitivity;
            const auto smooth = SmoothTurn::Mix(turn, look.thumbstick_x, sensitivity);
            turn = smooth.stick;
            turnSpeedScale = smooth.speed_scale;
        }
        pad.stickX = ToStick(turn);
    }
    const auto jumpBinding = [&](int binding) {
        const int part = binding > 0 ? (binding - 1) % 16 + 1 : 0;
        return bound(binding) && !(modifier && part >= 8 && part <= 11);
    };
    const bool stick_jump = look.thumbstick_y > kJumpStickThreshold && !modifier;
    bool joycons = false;
#if defined(MP_PLATFORM_VISIONOS)
    joycons = xr_visionos_hand_tracked_gamepads_claimed();
#endif
    const bool jump = custom ? (jumpBinding(settings.custom_jump) || jumpBinding(settings.custom_jump_extra))
                             : joycons ? (weapon.primary || stick_jump)
                                       : a_jump ? weapon.primary : stick_jump;
    const bool grab_held = custom ? (grab_binding != 0 &&
                                     ControllerLayout::Pressed(hands, grab_binding, ControllerLayout::Thresholds(settings)))
                                  : GripPressed(off, index_grip[weapon_hand == 1 ? 0 : 1], settings);
    static bool s_jumpDashes = false;
    if (jump && !s_jumpWasDown) {
        s_jumpDashes = custom && grab_held && !VrOffHandAnchored() && VrDashEnabled();
    }
    s_jumpWasDown = jump;
    const bool jump_dash = jump && s_jumpDashes;
    if (jump && !jump_dash) {
        pad.button |= PAD_BUTTON_B;
        pad.analogB = kTriggerFull;
    }
    const bool shoot_blocked = custom && (settings.custom_shoot == settings.custom_beam ||
        (settings.custom_visor_mode == 1 && settings.custom_shoot == settings.custom_visor_hold) ||
        (VrOffGripClaimed() && grab_binding != 0 && settings.custom_shoot == grab_binding));
    const float shoot_axis = shoot_blocked ? 0.f
        : custom ? ControllerLayout::Value(hands, settings.custom_shoot)
        : (weapon.trigger_analog || weapon.trigger_value > 0.f) ? weapon.trigger_value
        : weapon.trigger_click ? 1.f : 0.f;
    const float axis_press = VrShootAxisPress();
    static bool s_axisShoot = false;
    s_axisShoot = axis_press > 0.f && shoot_axis > (s_axisShoot ? std::max(axis_press * 0.5f, axis_press - 0.05f) : axis_press);
    const bool shoot_now = axis_press > 0.f ? s_axisShoot
        : custom ? bound(settings.custom_shoot) : (Pressed(weapon.trigger_value) || weapon.trigger_click);
    VrSetShootAxis(shoot_axis);
    if (shoot_now) {
        pad.button |= PAD_BUTTON_A;
        pad.analogA = kTriggerFull;
    }
    if (custom ? bound(settings.custom_lock) : (Pressed(off.trigger_value) || off.trigger_click)) {
        pad.button |= PAD_TRIGGER_L;
        pad.triggerLeft = kTriggerFull;
    }
    if (custom ? bound(settings.custom_morph) : off.primary) pad.button |= PAD_BUTTON_X;
    if (custom ? bound(settings.custom_pause) : (off.secondary && !off.menu && !modifier)) pad.button |= PAD_BUTTON_START;
    if (custom || (settings.grip_inputs_enabled && grips_ready)) {
        if (!VrOffGripClaimed() &&
            (custom ? bound(settings.custom_map) : GripPressed(off, index_grip[weapon_hand == 1 ? 0 : 1], settings))) pad.button |= PAD_TRIGGER_Z;
        if (custom ? bound(settings.custom_missile) : GripPressed(weapon, index_grip[weapon_hand], settings)) pad.button |= PAD_BUTTON_Y;
    }
    const bool autofire_bound = custom && settings.custom_autofire != 0;
    const bool shoot_held = custom && shoot_now;
    const bool autofire_pressed = autofire_bound && bound(settings.custom_autofire);
    if (autofire_pressed && shoot_held) pad.button |= PAD_BUTTON_Y;
    VrSetFireInputs(autofire_bound, autofire_pressed && !shoot_held, grab_held);
    const bool stomp = custom && settings.custom_stomp != 0 &&
                       ControllerLayout::Pressed(hands, settings.custom_stomp, ControllerLayout::Thresholds(settings)) &&
                       VrStompEnabled();
    VrSetStompInput(stomp);
    VrSetDashInput((custom && settings.custom_dash != 0 &&
                    ControllerLayout::Pressed(hands, settings.custom_dash, ControllerLayout::Thresholds(settings))) ||
                       jump_dash,
                   move.thumbstick_x, move.thumbstick_y);
    VrSetKickInput(custom && settings.custom_kick != 0 &&
                   ControllerLayout::Pressed(hands, settings.custom_kick, ControllerLayout::Thresholds(settings)));
    {
        const int bind = custom ? VrMetroidBinding() : 0;
        const bool down = bind != 0 && ControllerLayout::Pressed(hands, bind, ControllerLayout::Thresholds(settings));
        const bool sharesMenu = bind != 0 && ((settings.custom_menu_long_press && bind == settings.custom_menu) ||
                                              bind == settings.custom_height);
        static bool s_metroidWas = false;
        static std::chrono::steady_clock::time_point s_metroidDown{};
        static std::chrono::steady_clock::time_point s_metroidPulseUntil{};
        const auto now = std::chrono::steady_clock::now();
        bool held = down;
        if (sharesMenu) {
            if (down && !s_metroidWas) {
                s_metroidDown = now;
            } else if (!down && s_metroidWas &&
                       std::chrono::duration<float>(now - s_metroidDown).count() < settings.custom_menu_hold_seconds) {
                s_metroidPulseUntil = now + std::chrono::milliseconds(100);
            }
            held = now < s_metroidPulseUntil;
        }
        s_metroidWas = down;
        VrSetMetroidInput(held);
    }
    return turnSpeedScale;
}

}

void VrPadUpdate(const CStateManager* mgr) noexcept {
    PortVrSettings settings = GetVrSettings();
    if (settings.custom_layout_enabled) {
        settings.controller_mode = ControllerModeSetting::PrimedGun;
        settings.directional_movement_use_right_stick = settings.custom_move_hand == 1;
    }
    const bool active = settings.enabled && settings.controller_mode == ControllerModeSetting::PrimedGun &&
                        OpenXRIsRunning();
    OpenXRInputSnapshot snapshot;
    if (active) {
        snapshot = OpenXRGetInputSnapshot();
    }
    const bool controllers = active && snapshot.runtime_active &&
                             (snapshot.controllers[0].connected || snapshot.controllers[1].connected);
    g_custom_layout.store(controllers && settings.custom_layout_enabled, std::memory_order_relaxed);
    if (!controllers) {
        if (g_was_active) {
            PADClearVirtualStatus(0);
            g_owns_motor.store(false, std::memory_order_relaxed);
            OpenXRClearRumble();
            g_was_active = false;
        }
        VrClearGameplayInputs();
        s_jumpWasDown = false;
        s_visorGripWas = false;
        s_visorGripOwned = false;
        std::lock_guard lock(g_mutex);
        g_state = {};
        g_wheel = {};
        g_visor.Reset();
        g_wrist.Reset();
        g_wristRequests.Reset(); g_wristHover = -1;
        g_snap.Reset();
        g_snap_pending = 0.0f;
        g_move = {};
        g_gameplay_samples = 0;
        return;
    }
    if (!g_was_active) {
        PADControlMotor(0, PAD_MOTOR_STOP_HARD);
        OpenXRClearRumble();
        PADSetMotorCallback(ClaimRumbleMotors);
        g_owns_motor.store(true, std::memory_order_relaxed);
    }
    g_was_active = true;

    bool gameplay = false;
    bool morph_ball = false;
    bool orbit = false;
    bool grapple = false;
    bool visor_press_accepted = false;
    bool visor_changing = false;
    if (mgr != nullptr && mgr->GetPlayer() != nullptr) {
        const CPlayer* player = mgr->GetPlayer();
        const bool first_person = player->GetCameraState() == CPlayer::kCS_FirstPerson;
        const bool unmorphed = player->GetMorphballTransitionState() == CPlayer::kMS_Unmorphed;
        const bool cinematic = mgr->GetCameraManager() != nullptr && mgr->GetCameraManager()->IsInCinematicCamera();
        gameplay = first_person && unmorphed && !cinematic && !mgr->GetInMapScreen() && !g_in_game_menu;
        morph_ball = player->GetMorphballTransitionState() == CPlayer::kMS_Morphed &&
                     !cinematic && !mgr->GetInMapScreen() && !g_in_game_menu;
        if (gameplay) {
            const CPlayer::EPlayerOrbitState state = player->GetOrbitState();
            orbit = state == CPlayer::kOS_OrbitObject || state == CPlayer::kOS_ForcedOrbitObject ||
                    state == CPlayer::kOS_OrbitPoint || state == CPlayer::kOS_OrbitCarcass;
            grapple = state == CPlayer::kOS_Grapple;
            visor_press_accepted = VisorPressAccepted(*mgr, *player);
            visor_changing = mgr->GetPlayerState()->GetIsVisorTransitioning();
        }
    }
    if (gameplay && !g_was_gameplay) {
        g_gameplay_samples = 0;
    }
    g_was_gameplay = gameplay;
    if (gameplay && g_gameplay_samples < kGripGraceSamples) {
        ++g_gameplay_samples;
    }
    const bool grips_ready = g_gameplay_samples >= kGripGraceSamples;

    const uint32_t weapon_hand = settings.use_right_hand ? 1u : 0u;
    unsigned wristOwned = 1u;
    if (mgr && mgr->GetPlayerState()) {
        const auto& playerState = *mgr->GetPlayerState();
        if (playerState.HasPowerUp(CPlayerState::kIT_ScanVisor)) wristOwned |= 4u;
        if (playerState.HasPowerUp(CPlayerState::kIT_ThermalVisor)) wristOwned |= 8u;
        if (playerState.HasPowerUp(CPlayerState::kIT_XRayVisor)) wristOwned |= 2u;
    }
    const bool wristActive = settings.wrist_visor_enabled && gameplay && VrImmersive();
    const int wristHover = wristActive ? WristVisor::Hover(snapshot, weapon_hand, g_wristHover, WristVisor::Calibration(settings)) : -1;
    const auto wrist = g_wrist.Update(wristActive, wristHover, WristVisor::SelectionPressed(snapshot, settings.use_right_hand, settings),
                                      WristVisor::SlotMask(wristOwned), wristActive && mgr && VisorPressAccepted(*mgr, *mgr->GetPlayer(), true));
    g_wristHover = wristHover;
    if (!wristActive) g_wristRequests.Reset();
    if (wrist.selected >= 0) g_wristRequests.Submit(WristVisor::VisorForSlot[wrist.selected], NowSeconds());
    if (wrist.consume) WristVisor::ConsumeSelection(snapshot, weapon_hand);
    if (wrist.hover >= 0) snapshot.controllers[1u - weapon_hand].primary = false;
    const uint32_t visor_hand = settings.custom_layout_enabled ? settings.custom_visor_hand : weapon_hand == 1 ? 0u : 1u;
    OpenXRControllerState left = snapshot.controllers[0];
    OpenXRControllerState right = snapshot.controllers[1];
    const OpenXRControllerState& weapon = snapshot.controllers[weapon_hand];

    VisorDpad::Output visor;
    {
        const OpenXRControllerState& hand = snapshot.controllers[visor_hand];
        VisorDpad::Input in;
        in.armed = settings.xr_dpad_enabled && gameplay && hand.connected && hand.aim_pose.valid &&
                   snapshot.head_pose.valid;
        in.near_head = in.armed && VisorDpad::HandNearHead(hand.aim_pose.position, snapshot.head_pose.position,
                                                           settings.xr_dpad_head_radius,
                                                           settings.xr_dpad_head_y_below);
        in.stick_x = hand.thumbstick_x;
        in.stick_y = hand.thumbstick_y;
        in.deadzone = VisorDpad::EffectiveDeadzone(settings.xr_dpad_deadzone);
        in.accepting = visor_press_accepted;
        in.now = NowSeconds();
        if (settings.custom_layout_enabled) {
            const bool holdMode = settings.custom_visor_mode == 1;
            const bool held = ControllerLayout::Pressed(snapshot.controllers, settings.custom_visor_hold, ControllerLayout::Thresholds(settings));
            in.armed = gameplay && hand.connected && settings.custom_visor_mode != 2 &&
                       (holdMode ? held : (hand.aim_pose.valid && snapshot.head_pose.valid));
            if (holdMode) {
                in.near_head = held;
                if (!held) g_visor.Reset();
            }
        }
        if (wrist.hover >= 0 || wrist.consume) { in.armed = false; g_visor.Reset(); }
        {
            static bool s_zoneWas = false;
            const uint32_t move_hand = settings.directional_movement_use_right_stick ? 1u : 0u;
            const float stick = std::sqrt(in.stick_x * in.stick_x + in.stick_y * in.stick_y);
            const bool holdMode = settings.custom_layout_enabled && settings.custom_visor_mode == 1;
            const bool walking = move_hand == visor_hand && !holdMode &&
                                 stick > std::min(settings.directional_movement_deadzone, in.deadzone);
            if (in.armed && in.near_head && !s_zoneWas && walking && !g_walkCarry) {
                g_walkCarry = true;
                PortLog::Write("[vr] visor zone entered while walking: the stick keeps walking until it is let go\n");
            }
            if (g_walkCarry && stick < in.deadzone * 0.5f) g_walkCarry = false;
            if (g_walkCarry) {
                in.stick_x = 0.0f;
                in.stick_y = 0.0f;
            }
            visor = g_visor.Update(in);
            if (!visor.zone) g_walkCarry = false;
            s_zoneWas = visor.zone;
        }
    }
    {
        const uint32_t look_hand = settings.custom_layout_enabled ? settings.custom_look_hand : settings.directional_movement_use_right_stick ? 0u : 1u;
        const OpenXRControllerState& hand = snapshot.controllers[look_hand];
        SnapTurn::Input in;
        in.enabled = settings.snap_turn_enabled;
        in.connected = hand.connected;
        in.stick_x = hand.thumbstick_x;
        in.near_head = (look_hand == visor_hand && visor.zone) ||
                       (!settings.custom_layout_enabled && hand.aim_pose.valid && snapshot.head_pose.valid &&
                        VisorDpad::HandNearHead(hand.aim_pose.position, snapshot.head_pose.position,
                                                settings.xr_dpad_head_radius, settings.xr_dpad_head_y_below));
        in.accepting = gameplay && !visor_changing;
        in.degrees = settings.snap_turn_degrees;
        in.now = NowSeconds();
        const float turn = g_snap.Update(in);
        if (turn != 0.0f) {
            g_snap_pending = turn;
        } else if (!gameplay) {
            g_snap_pending = 0.0f;
        }
    }
    {
        const OpenXRControllerState& hand = settings.directional_movement_use_right_stick ? right : left;
        const OpenXRPoseState& pose =
            settings.directional_movement_use_hmd_direction ? snapshot.head_pose : hand.aim_pose;
        g_move = {};
        g_move.owns = settings.directional_movement_enabled && gameplay && !orbit && !grapple && hand.connected &&
                      pose.valid;
        if (g_move.owns) {
            g_move.heading = DirectionalMove::Heading(pose.orientation);
            if (!visor.zone || g_walkCarry) {
                g_move.wish = DirectionalMove::FromStick(g_move.heading, hand.thumbstick_x, hand.thumbstick_y,
                                                         settings.directional_movement_deadzone);
            }
            g_move.speed = settings.directional_movement_speed;
            g_move.accel = settings.directional_movement_accel;
            g_move.air_accel = settings.directional_movement_air_accel;
        }
    }
    if (visor.zone && !g_walkCarry) {
        OpenXRControllerState& hand = visor_hand == 0 ? left : right;
        hand.thumbstick_x = 0.0f;
        hand.thumbstick_y = 0.0f;
    }
    std::array<bool, 2> index_grip{};
    for (uint32_t h = 0; h < 2; ++h) {
        if (h == visor_hand || !settings.custom_layout_enabled) {
            index_grip[h] = snapshot.interaction_profiles[h].find("valve/index_controller") != std::string::npos;
        }
    }
    {
        OpenXRControllerState& hand = visor_hand == 0 ? left : right;
        const bool grip = GripPressed(hand, index_grip[visor_hand], settings);
        if (grip && !s_visorGripWas && visor.zone) s_visorGripOwned = true;
        if (!grip) s_visorGripOwned = false;
        s_visorGripWas = grip;
        if (s_visorGripOwned) {
            hand.squeeze_click = false;
            hand.squeeze_value = 0.0f;
            hand.squeeze_force = 0.0f;
            if (index_grip[visor_hand] && settings.grip_inputs_use_trackpad) {
                hand.trackpad_click = false;
                hand.trackpad_force = 0.0f;
            }
        }
    }

    {
        const bool pressed = (settings.custom_layout_enabled
            ? ControllerLayout::Pressed(snapshot.controllers, settings.custom_height, ControllerLayout::Thresholds(settings))
            : right.connected && right.thumbstick_click) && !visor.zone;
        const bool sharesMenu = settings.custom_layout_enabled && settings.custom_menu_long_press &&
                                settings.custom_height != 0 && settings.custom_height == settings.custom_menu;
        const int metroidBind = settings.custom_layout_enabled ? VrMetroidBinding() : 0;
        const bool sharesMetroid = !sharesMenu && metroidBind != 0 && settings.custom_height == metroidBind;
        static std::chrono::steady_clock::time_point s_heightDown{};
        static bool s_heightHoldFired = false;
        if (pressed && !g_recenter_was_pressed) {
            s_heightDown = std::chrono::steady_clock::now();
            s_heightHoldFired = false;
            if (!sharesMenu && !sharesMetroid) {
                OpenXRRequestRecenter();
            }
        } else if (pressed && sharesMetroid && !s_heightHoldFired &&
                   std::chrono::duration<float>(std::chrono::steady_clock::now() - s_heightDown).count() >=
                       settings.custom_menu_hold_seconds) {
            OpenXRRequestRecenter();
            s_heightHoldFired = true;
        } else if (!pressed && g_recenter_was_pressed && sharesMenu) {
            const float held = std::chrono::duration<float>(std::chrono::steady_clock::now() - s_heightDown).count();
            if (held < settings.custom_menu_hold_seconds) {
                OpenXRRequestRecenter();
            }
        }
        g_recenter_was_pressed = pressed;
    }

    PADStatus pad{};
    pad.err = PAD_ERR_NONE;
    float turnSpeedScale = 1.0f;
    if (gameplay) {
        turnSpeedScale = ApplyGameplay(left, right, weapon_hand, orbit, grapple, grips_ready, settings,
                                       index_grip, pad);
    } else {
        ApplyClassic(left, right, weapon_hand, morph_ball, settings, index_grip, pad);
        const bool pausedScreen = mgr != nullptr && mgr->GetPlayer() != nullptr &&
                                  (mgr->GetInMapScreen() || g_in_game_menu);
        if (!pausedScreen) {
            VrClearGameplayInputs();
            s_jumpWasDown = false;
        }
    }
    const bool beamHeld = settings.custom_layout_enabled
        ? ControllerLayout::Pressed(snapshot.controllers, settings.custom_beam, ControllerLayout::Thresholds(settings)) : weapon.secondary;
    UpdateWeaponWheel(weapon, gameplay && beamHeld, gameplay, pad);
    pad.button |= DpadButton(visor.held);
    if (settings.custom_layout_enabled) {
        const auto bound = [&](int binding) { return ControllerLayout::Pressed(snapshot.controllers, binding, ControllerLayout::Thresholds(settings)); };
        if (bound(settings.custom_visor_up)) pad.button |= PAD_BUTTON_UP;
        if (bound(settings.custom_visor_down)) pad.button |= PAD_BUTTON_DOWN;
        if (bound(settings.custom_visor_left)) pad.button |= PAD_BUTTON_LEFT;
        if (bound(settings.custom_visor_right)) pad.button |= PAD_BUTTON_RIGHT;
    }
    PADSetVirtualExclusive(0, settings.custom_layout_enabled);
    PADSetVirtualStatus(0, &pad);

    std::lock_guard lock(g_mutex);
    g_state.active = true;
    g_state.gameplay = gameplay;
    g_state.orbit_lock = orbit;
    g_state.smooth_turn_speed_scale = turnSpeedScale;
    g_state.weapon_panel = g_wheel.open;
    g_state.weapon_selected = static_cast<int>(g_wheel.selected);
    g_state.weapon_hand = weapon_hand;
    g_state.wrist_visible = wristActive;
    g_state.wrist_hover = wrist.hover;
    g_state.wrist_owned = wristOwned;
    g_state.visor_zone = visor.zone;
    g_state.visor_grip = s_visorGripOwned;
    g_state.visor_direction = static_cast<int>(visor.direction);
    g_state.move_owned = g_move.owns;
    g_state.move_moving = g_move.wish.moving;
    g_state.move_heading_degrees =
        g_move.owns ? std::atan2(g_move.heading[0], g_move.heading[1]) * (180.0f / 3.14159265358979f) : 0.0f;
}

int VrTakeWristVisorRequest() noexcept { return g_wristRequests.Take(NowSeconds()); }

void VrNoteInGameMenu(bool open) noexcept { g_in_game_menu = open; }

float VrTakeSnapTurn() noexcept {
    const float turn = g_snap_pending;
    g_snap_pending = 0.0f;
    return turn;
}

void VrSetMoveSpeedScale(float scale) noexcept { g_move_speed_scale = scale > 0.0f ? scale : 0.0f; }

VrMove VrDirectionalMove(float flatSpeed, bool onGround, float dt, uint32_t tick) noexcept {
    if (!g_move_ramp_ticked || (tick != g_move_ramp_tick && tick != g_move_ramp_tick + 1)) {
        g_move_ramp.Reset();
    }
    g_move_ramp_ticked = true;
    g_move_ramp_tick = tick;

    VrMove move;
    move.owns = g_move.owns;
    if (!g_move.owns || !g_move.wish.moving) {
        g_move_ramp.Reset();
        return move;
    }
    const float speed = g_move_ramp.Step(flatSpeed, g_move.speed * g_move.wish.push * g_move_speed_scale,
                                         onGround ? g_move.accel : g_move.air_accel, dt);
    move.moving = true;
    move.right = g_move.wish.right * speed;
    move.forward = g_move.wish.forward * speed;
    return move;
}

VrPadState GetVrPadState() noexcept {
    std::lock_guard lock(g_mutex);
    return g_state;
}

bool VrCustomLayoutActive() noexcept { return g_custom_layout.load(std::memory_order_relaxed); }

bool VrPadOwnsPort0() noexcept { return g_owns_motor.load(std::memory_order_relaxed); }

}
