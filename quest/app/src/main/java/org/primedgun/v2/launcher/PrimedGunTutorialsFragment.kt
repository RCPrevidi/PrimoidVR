// SPDX-License-Identifier: GPL-3.0-or-later
package org.primedgun.v2.launcher

import android.os.Bundle
import android.view.LayoutInflater
import android.view.View
import android.view.ViewGroup
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import androidx.core.content.ContextCompat
import androidx.fragment.app.Fragment
import com.google.android.material.dialog.MaterialAlertDialogBuilder
import org.primedgun.v2.R

/** The PC launcher's tutorial pages as text (res/raw/primoid_tutorials.txt). */
class PrimedGunTutorialsFragment : Fragment() {

    override fun onCreateView(inflater: LayoutInflater, container: ViewGroup?, savedInstanceState: Bundle?): View =
        inflater.inflate(R.layout.fragment_primedgun_tutorials, container, false)

    override fun onViewCreated(view: View, savedInstanceState: Bundle?) {
        super.onViewCreated(view, savedInstanceState)
        val column = view.findViewById<LinearLayout>(R.id.primedgun_tutorials_text)
        val scroll = view.findViewById<ScrollView>(R.id.primedgun_tutorials_scroll)
        val titles = LinkedHashMap<String, View>()
        val lines = resources.openRawResource(R.raw.primoid_tutorials).bufferedReader().use { it.readLines() }
        for (line in lines) {
            if (line.isBlank()) continue
            val text = line.substring(2)
            val row = when (line[0]) {
                '#' -> row(text, R.color.primedgun_accent_text, 18f, 18).also { titles[text] = it }
                '!' -> row(text, R.color.primedgun_accent_text, 13f, 2)
                '>' -> row(text, R.color.primedgun_text_muted, 14f, 2)
                '-' -> row("•  $text", R.color.primedgun_text_muted, 14f, 6)
                else -> row(line, R.color.primedgun_text, 15f, 6)
            }
            column.addView(row)
        }
        view.findViewById<Button>(R.id.primedgun_tutorials_jump).setOnClickListener {
            MaterialAlertDialogBuilder(requireContext())
                .setTitle(R.string.primedgun_tutorials_jump)
                .setItems(titles.keys.toTypedArray()) { _, which ->
                    scroll.scrollTo(0, titles.values.elementAt(which).top)
                }
                .show()
        }
    }

    private fun row(text: String, color: Int, size: Float, top: Int) = TextView(requireContext()).apply {
        this.text = text
        textSize = size
        setTextColor(ContextCompat.getColor(requireContext(), color))
        setPadding(0, (top * resources.displayMetrics.density).toInt(), 0, 0)
    }
}
