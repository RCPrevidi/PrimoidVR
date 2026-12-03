// SPDX-License-Identifier: GPL-3.0-or-later
package org.primedgun.v2.launcher

import android.content.Context

/** Primoid VR's button layout, as the PC release ships it. Kick, stomp, dash and the Metroid form need it. */
object PrimoidLayout {
    private val KEYS = mapOf(
        "vr_custom_menu_long_press" to 0, "vr_custom_move_hand" to 0, "vr_custom_look_hand" to 1,
        "vr_custom_visor_hand" to 0, "vr_custom_visor_mode" to 0,
        "vr_custom_shoot" to 19, "vr_custom_lock" to 3, "vr_custom_missile" to 17, "vr_custom_map" to 1,
        "vr_custom_morph" to 21, "vr_custom_pause" to 2, "vr_custom_beam" to 18, "vr_custom_jump" to 20,
        "vr_custom_jump_extra" to 0, "vr_custom_autofire" to 0, "vr_custom_grab" to 4, "vr_custom_dash" to 0,
        "vr_custom_stomp" to 25, "vr_custom_kick" to 24,
        "vr_custom_bomb" to 17, "vr_custom_unmorph" to 24, "vr_custom_boost" to 20, "vr_custom_power_bomb" to 18,
        "vr_custom_spider" to 3, "vr_custom_ball_camera" to 4, "vr_custom_spring" to 19,
        "vr_custom_confirm" to 17, "vr_custom_back" to 18, "vr_custom_menu_pause" to 2,
        "vr_custom_menu" to 6, "vr_custom_height" to 5, "vr_custom_visor_hold" to 0,
        "vr_custom_visor_up" to 12, "vr_custom_visor_down" to 13, "vr_custom_visor_left" to 14,
        "vr_custom_visor_right" to 15,
    )
    private val CONTROLS = listOf(
        "X / A", "Y / B", "Trigger", "Grip", "Stick click", "Menu button", "Touchpad press", "Stick up", "Stick down",
        "Stick left", "Stick right", "D-pad up", "D-pad down", "D-pad left", "D-pad right", "Shoulder"
    )

    fun apply() {
        KEYS.forEach { (key, value) -> LauncherSettings.setInt(key, value) }
        LauncherSettings.setFloat("vr_custom_menu_hold_seconds", 1f)
        LauncherSettings.setBool("vr_custom_layout_enabled", true)
    }

    private fun control(binding: Int): String? {
        if (binding !in 1..32) return null
        val left = binding <= 16
        val name = CONTROLS[(binding - 1) % 16]
        return (if (left) "Left " else "Right ") + when (name) {
            "X / A" -> if (left) "X" else "A"
            "Y / B" -> if (left) "Y" else "B"
            else -> name.lowercase()
        }
    }

    /** What each button does now, one line per button, from the saved bindings. */
    fun describe(context: Context, metroidBinding: Int): String {
        val pattern = Regex("""VR_BIND\((\w+), (\d+), "([^"]+)", "([^"]+)"\)""")
        val uses = sortedMapOf<Int, MutableList<String>>()
        context.assets.open("vr_controller_bindings.inc").bufferedReader().useLines { lines ->
            for (line in lines) {
                val m = pattern.matchEntire(line.trim()) ?: continue
                val (name, _, group, label) = m.destructured
                if (group == "Visors" || group == "Menus") continue
                val text = label.substringBefore(" (").substringBefore(" - ")
                uses.getOrPut(LauncherSettings.int("vr_custom_$name")) { mutableListOf() } +=
                    if (group == "Morph Ball") "ball: $text" else text
            }
        }
        if (metroidBinding > 0) uses.getOrPut(metroidBinding) { mutableListOf() } += "Metroid form (tap)"
        return uses.mapNotNull { (binding, what) -> control(binding)?.let { "$it:  ${what.joinToString(", ")}" } }
            .joinToString("\n\n")
    }
}
