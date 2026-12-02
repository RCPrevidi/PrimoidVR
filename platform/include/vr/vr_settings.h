// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <iosfwd>
#include <string>

namespace PortVr {

enum class MirrorView : uint8_t { Normal, Both, Left, Right, None };
enum class ControllerModeSetting : uint8_t { PrimedGun, Gamepad, None };
enum class RumbleHand : uint8_t { Both, Left, Right, Split };
enum class FoveationLevel : uint8_t { Off, Low, Medium, High };

struct PortVrSettings {
    bool wrist_visor_enabled = false;
    float wrist_offset_x = 0.f;
    float wrist_offset_y = 0.f;
    float wrist_offset_z = 0.f;
    float wrist_pitch = 40.f;
    float wrist_yaw = -40.f;
    float wrist_roll = 50.f;

    bool custom_layout_enabled = false;
    bool custom_menu_long_press = false;
    float custom_menu_hold_seconds = 1.0f;
    float custom_trigger_threshold = 0.55f;
    float custom_grip_threshold = 0.55f;
    float custom_touchpad_threshold = 0.55f;
    float custom_stick_threshold = 0.55f;
    int custom_label_profile = 0;
    int custom_move_hand = 0;
    int custom_look_hand = 1;
    int custom_visor_hand = 0;
    int custom_visor_mode = 0;
#define VR_BIND(name, initial, group, label) int custom_##name = initial;
#include "vr/vr_controller_bindings.inc"
#undef VR_BIND

    bool enabled = true;
    bool required = false;
    MirrorView mirror_view = MirrorView::Left;
    ControllerModeSetting controller_mode = ControllerModeSetting::PrimedGun;
    uint32_t frame_interpolation_fps = 0;
#if defined(__ANDROID__)
    float render_scale = 0.85f;
#else
    float render_scale = 1.0f;
#endif
    float lean_back_degrees = 0.0f;
    bool passthrough = true;
    bool diagnostics_logging = false;
    bool room_scale = true;
    bool immersive_replay = true;
    bool multiview = true;
    FoveationLevel foveation = FoveationLevel::Off;
    bool direct_present = true;
#if defined(__ANDROID__)
    bool pipelined_rendering = true;
#else
    bool pipelined_rendering = false;
#endif
    bool deindex_vertices = true;
    std::string performance_level = "boost";
    float display_refresh_rate = 0.0f;
    float screen_distance_meters = 1.5f;
    float screen_width_meters = 2.0f;
    bool xray_blur_enabled = true;
    bool cinematic_screen_enabled = true;
    bool game_menu_screen_enabled = false;
    bool message_box_immersive = true;
    bool floating_hud = false;

    bool builtin_patches_enabled = true;
    bool patch_no_idle_sway = true;
    bool patch_disable_arm_cannon_idle_fidget = true;
    bool patch_cannon_rotation = true;
    bool patch_gun_ray_target = true;
    bool patch_reticle = true;
    bool use_right_hand = true;
    float offset_x = 0.0f;
    float offset_y = 0.0f;
    float offset_z = 0.0f;
    float model_offset_x = 0.0f;
    float model_offset_y = -0.150f;
    float model_offset_z = 0.0f;
    float rot_offset_x = 0.0f;
    float rot_offset_y = 0.0f;
    float rot_offset_z = 0.0f;
    float world_scale = 1.50f;
    bool rumble_enabled = true;
    float rumble_intensity = 1.0f;
    RumbleHand rumble_hand = RumbleHand::Split;
    bool grip_inputs_enabled = true;
    bool grip_inputs_use_trackpad = false;
    float trackpad_press_threshold = 0.5f;
    float index_grip_press_threshold = 0.5f;
    bool combat_jump_use_primary_button = false;
    bool joycon_hand_tracking = true;
    bool gun_targeting_enabled = true;
    bool cannon_targeting = true;
    float gun_targeting_distance = 60.0f;
    float gun_targeting_radius = 4.0f;
    bool visor_helmet_enabled = false;
    bool vr_overlays_enabled = true;
    bool height_prompt_enabled = true;
    bool vr_menu_hold_left_stick = false;
    bool vr_menu_requires_head_zone = false;
    bool vr_menu_floating = false;
    bool frustum_culling_enabled = true;
    bool remove_cinematic_bars = true;
    bool sky_at_infinity = true;
    bool space_warp = true;
    bool scan_zoom = true;
    bool beam_wheel_hud_highlight = true;
    bool look_to_lock_on = true;
    bool look_to_grapple = true;
    bool look_lock_no_camera_turn = false;
    float frustum_culling_degrees = 115.0f;
    float metroid_hud_distance = 0.10f;
    float metroid_hud_size = 0.75f;
    float metroid_hud_offset_up = 0.0f;
    float metroid_hud_offset_down = 0.0f;
    float metroid_hud_offset_left = 0.0f;
    float metroid_hud_offset_right = 0.0f;
    bool position_marker_enabled = true;
    bool xr_dpad_enabled = true;
    float xr_dpad_head_radius = 0.28f;
    float xr_dpad_head_y_below = 0.02f;
    float xr_dpad_deadzone = 0.45f;
    bool directional_movement_enabled = true;
    bool directional_movement_use_right_stick = false;
    bool directional_movement_use_hmd_direction = false;
    float directional_movement_deadzone = 0.25f;
    float directional_movement_speed = 14.0f;
    float directional_movement_accel = 45.0f;
    float directional_movement_air_accel = 8.0f;
    float look_yaw_sensitivity = 1.0f;
    bool snap_turn_enabled = false;
    int snap_turn_degrees = 45;
    int vr_state_slot = 1;
    int cannon_texture_slot = 0;

    bool operator==(const PortVrSettings&) const = default;

    bool CannonTargetingForVisor(bool scanVisor) const noexcept {
        return cannon_targeting && gun_targeting_enabled && !scanVisor;
    }
};

inline constexpr float kVrRenderScaleMin = 0.25f;
inline constexpr float kVrRenderScaleMax = 2.0f;
inline constexpr float kVrLeanBackDegreesLimit = 45.0f;

PortVrSettings GetVrSettings() noexcept;
void SetVrSettings(const PortVrSettings& settings) noexcept;
void PushVrSettingsToAurora() noexcept;
float VrVisorEyeOffsetScaleSetting() noexcept;
void ResetVrCalibrationOffsets() noexcept;
void ApplyVrSamusArmPreset() noexcept;

bool ApplyVrSetting(const std::string& key, const std::string& value) noexcept;
void WriteVrSettings(std::ostream& out);

void ApplyVrEnvironmentOverrides() noexcept;

}
