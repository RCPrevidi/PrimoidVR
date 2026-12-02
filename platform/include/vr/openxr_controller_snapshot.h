// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "vr/vr_rumble.h"

#include <array>
#include <cstdint>
#include <string>

namespace PortVr {

struct OpenXRPoseState {
    bool valid = false;
    std::array<float, 3> position{};
    std::array<float, 4> orientation{0.0f, 0.0f, 0.0f, 1.0f};
};

struct OpenXRControllerState {
    bool connected = false;
    bool primary = false;
    bool secondary = false;
    bool menu = false;
    bool dpad_up = false, dpad_down = false, dpad_left = false, dpad_right = false;
    bool shoulder = false;
    bool tertiary = false, quaternary = false;
    bool thumbstick_click = false;
    bool thumbstick_touch = false;
    bool trigger_touch = false;
    bool thumbrest_touch = false;
    bool face_touch = false;
    bool trackpad_click = false;
    float trackpad_force = 0.0f;
    bool trigger_analog = false;
    bool grip_analog = false;
    bool touchpad_analog = false;
    float trigger_value = 0.0f;
    bool trigger_click = false;
    float squeeze_value = 0.0f;
    bool squeeze_click = false;
    float squeeze_force = 0.0f;
    float thumbstick_x = 0.0f;
    float thumbstick_y = 0.0f;
    OpenXRPoseState aim_pose;
    OpenXRPoseState grip_pose;
    bool velocity_valid = false;
    std::array<float, 3> linear_velocity{};
    std::array<float, 3> angular_velocity{};
};

struct OpenXRInputSnapshot {
    bool runtime_active = false;
    uint64_t frame_serial = 0;
    int64_t sample_time_xr = 0;
    OpenXRPoseState head_pose;
    std::array<OpenXRControllerState, 2> controllers{};
    std::array<std::string, 2> interaction_profiles{};
};

void OpenXRPublishInputSnapshot(const OpenXRInputSnapshot& snapshot) noexcept;
OpenXRInputSnapshot OpenXRGetInputSnapshot() noexcept;
bool OpenXRGetHandAndHead(int hand, OpenXRControllerState* handOut, OpenXRPoseState* headOut) noexcept;

void OpenXRSetRumble(float amplitude, RumbleChannel channel = RumbleChannel::Body) noexcept;
void OpenXRClearRumble() noexcept;
RumbleLevels OpenXRTakeRumble() noexcept;

}
