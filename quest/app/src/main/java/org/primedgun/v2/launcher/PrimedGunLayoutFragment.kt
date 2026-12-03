// SPDX-License-Identifier: GPL-3.0-or-later
// Derived from PrimedGun's Quest launcher (features/primedgun/ui/PrimedGunLayoutFragment.kt,
// Copyright 2026 PrimedGun Project, GPL-2.0-or-later).
package org.primedgun.v2.launcher

import android.os.Bundle
import android.view.LayoutInflater
import android.view.View
import android.view.ViewGroup
import android.widget.TextView
import androidx.fragment.app.Fragment
import java.io.File
import org.primedgun.v2.QuestStorage
import org.primedgun.v2.R

/**
 * The Layout tab: the controller binding diagram. The port's PrimedGun control scheme
 * (platform/vr/vr_pad.cpp) uses PrimedGun's bindings.
 */
class PrimedGunLayoutFragment : Fragment(), PrimedGunRefreshable {
    override fun onCreateView(
        inflater: LayoutInflater,
        container: ViewGroup?,
        savedInstanceState: Bundle?
    ): View = inflater.inflate(R.layout.fragment_primedgun_layout, container, false)

    override fun onResume() {
        super.onResume()
        refresh()
    }

    override fun refresh() {
        val view = view ?: return
        val custom = LauncherSettings.bool("vr_custom_layout_enabled")
        view.findViewById<View>(R.id.primedgun_layout_image).visibility = if (custom) View.GONE else View.VISIBLE
        view.findViewById<View>(R.id.primedgun_layout_custom).visibility = if (custom) View.VISIBLE else View.GONE
        if (custom) {
            val tune = VrTuneFile(
                File(QuestStorage.userFolder(requireContext()), "vr_hand_tune.txt"), LauncherNative.tuneBaseline()
            )
            tune.load()
            val metroid = tune.effective("metroid_bind")?.toFloatOrNull()?.toInt() ?: 0
            view.findViewById<TextView>(R.id.primedgun_layout_text).text = PrimoidLayout.describe(requireContext(), metroid)
        }
    }
}
