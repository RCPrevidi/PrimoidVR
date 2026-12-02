// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#if defined(MP_ENABLE_OPENXR)

#include "vr/openxr_controller_snapshot.h"
#include "vr/openxr_hand_inputs.h"
#include "vr/openxr_runtime.h"
#include "vr/openxr_screen_math.h"
#include "vr/openxr_settings_panel.h"
#include "vr/vr_settings.h"

#include <array>
#include <cstdint>
#include <string>

namespace PortVr {

struct OpenXRPointerScreen {
    bool valid = false;
    XrPosef pose{{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f}};
    float half_width_meters = 0.0f;
    float half_height_meters = 0.0f;
};

struct OpenXRMenuPlacement {
    bool placed = false;
    XrPosef pose{{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f}};
    float width_meters = 0.0f;
    float height_meters = 0.0f;
    bool laser = false;
    XrPosef laser_pose{{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f}};
    float laser_length_meters = 0.0f;
    bool dot = false;
    XrPosef dot_pose{{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f}};
};

OpenXRControllerMode OpenXRGetControllerMode() noexcept;

class OpenXRInput final {
public:
    explicit OpenXRInput(OpenXRLogCallback logger = {});
    ~OpenXRInput();

    OpenXRInput(const OpenXRInput&) = delete;
    OpenXRInput& operator=(const OpenXRInput&) = delete;

    bool Create(OpenXRRuntime& runtime);
    void Destroy();

    void Sync(XrTime predicted_display_time, const OpenXRPointerScreen& screen, bool panel_available);

    const OpenXRMenuPlacement& MenuPlacement() const noexcept { return m_menu_placement; }

    void Idle();

    void ApplyHaptic(uint32_t hand, float amplitude, XrDuration duration);

    bool IsCreated() const noexcept { return m_created; }
    const std::string& LastError() const noexcept { return m_last_error; }

private:
    static constexpr uint32_t kHands = 2;

    bool CreateActions();
    bool SuggestBindings();
    void CreatePoseSpaces();
    void DestroyPoseSpaces();
    void LoadInputClock();
    XrTime InputSampleTime(XrTime predicted_display_time) const;
    bool Locate(XrSpace space, XrTime time, screen_math::Pose& pose) const;
    void PlaceMenu(XrTime input_time, const settings_panel::Frame& frame, const PortVrSettings& settings);
    void PublishSnapshot(XrTime input_time, const std::array<HandInputs, kHands>& hands,
                         const std::array<bool, kHands>& connected, bool withheld);
    void LogInteractionProfiles();
    void UpdateRumble();
    void StopRumble();
    bool Check(XrResult result, const char* operation);
    void Log(OpenXRLogLevel level, const std::string& message) const noexcept;

    OpenXRLogCallback m_logger;
    OpenXRRuntime* m_runtime = nullptr;
    XrActionSet m_action_set = XR_NULL_HANDLE;
    XrAction m_thumbstick = XR_NULL_HANDLE;
    XrAction m_thumbstick_click = XR_NULL_HANDLE;
    XrAction m_thumbstick_touch = XR_NULL_HANDLE;
    XrAction m_trigger_touch = XR_NULL_HANDLE;
    XrAction m_thumbrest_touch = XR_NULL_HANDLE;
    XrAction m_face_touch = XR_NULL_HANDLE;
    XrAction m_trigger = XR_NULL_HANDLE;
    XrAction m_trigger_click = XR_NULL_HANDLE;
    XrAction m_squeeze = XR_NULL_HANDLE;
    XrAction m_squeeze_click = XR_NULL_HANDLE;
    XrAction m_squeeze_force = XR_NULL_HANDLE;
    XrAction m_trackpad_click = XR_NULL_HANDLE;
    XrAction m_trackpad_force = XR_NULL_HANDLE;
    XrAction m_button_primary = XR_NULL_HANDLE;
    XrAction m_button_secondary = XR_NULL_HANDLE;
    XrAction m_dpad_up = XR_NULL_HANDLE, m_dpad_down = XR_NULL_HANDLE;
    XrAction m_dpad_left = XR_NULL_HANDLE, m_dpad_right = XR_NULL_HANDLE;
    XrAction m_shoulder = XR_NULL_HANDLE;
    XrAction m_button_tertiary = XR_NULL_HANDLE, m_button_quaternary = XR_NULL_HANDLE;
    XrAction m_menu = XR_NULL_HANDLE;
    XrAction m_aim_pose = XR_NULL_HANDLE;
    XrAction m_grip_pose = XR_NULL_HANDLE;
    XrAction m_haptic = XR_NULL_HANDLE;
    XrPath m_hand_paths[kHands]{};
    XrSpace m_aim_spaces[kHands]{};
    XrSpace m_grip_spaces[kHands]{};
    PFN_xrVoidFunction m_convert_now_to_xr_time = nullptr;
    settings_panel::Controls m_panel_controls;
    XrTime m_last_input_time = 0;
    OpenXRMenuPlacement m_menu_placement{};
    bool m_floating_valid = false;
    screen_math::Pose m_floating_pose{};
    bool m_haptics_active[kHands]{};
    uint64_t m_profile_serial = 0;
    std::array<std::string, kHands> m_profile_names{};
    uint64_t m_frame_serial = 0;
    std::array<OpenXRControllerState, kHands> m_pending_extra{};

    bool m_created = false;
    bool m_logged_sync_failure = false;
    std::string m_last_error;
};

void OpenXRApplyVirtualGamepad() noexcept;

}

#endif
