// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>

class CStateManager;

namespace PortVr {

void VrPadUpdate(const CStateManager* mgr) noexcept;

void VrNoteInGameMenu(bool open) noexcept;

float VrTakeSnapTurn() noexcept;

struct VrMove {
    bool owns = false;
    bool moving = false;
    float right = 0.0f;
    float forward = 0.0f;
};
VrMove VrDirectionalMove(float flatSpeed, bool onGround, float dt, uint32_t tick) noexcept;
void VrSetMoveSpeedScale(float scale) noexcept;

struct VrPadState {
    bool active = false;
    bool gameplay = false;
    float smooth_turn_speed_scale = 1.0f;
    bool orbit_lock = false;
    bool weapon_panel = false;
    int weapon_selected = -1;
    uint32_t weapon_hand = 1;
    bool wrist_visible = false;
    int wrist_hover = -1;
    unsigned wrist_owned = 0;
    bool visor_zone = false;
    bool visor_grip = false;
    int visor_direction = -1;
    bool move_owned = false;
    bool move_moving = false;
    float move_heading_degrees = 0.0f;
};
VrPadState GetVrPadState() noexcept;

bool VrPadOwnsPort0() noexcept;
bool VrCustomLayoutActive() noexcept;
int VrTakeWristVisorRequest() noexcept;

}
