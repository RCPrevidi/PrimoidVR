// SPDX-License-Identifier: GPL-3.0-or-later
package org.primedgun.v2.launcher

import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.text.Editable
import android.text.TextWatcher
import android.view.LayoutInflater
import android.view.View
import android.view.ViewGroup
import android.widget.Button
import android.widget.EditText
import android.widget.TextView
import androidx.fragment.app.Fragment
import androidx.recyclerview.widget.LinearLayoutManager
import androidx.recyclerview.widget.RecyclerView
import com.google.android.material.dialog.MaterialAlertDialogBuilder
import java.io.File
import org.primedgun.v2.QuestStorage
import org.primedgun.v2.R

/** Primoid VR's "Nish's VR settings": every vr_hand_tune.txt key, saved as it changes and read live by the game. */
class PrimedGunVrSettingsFragment : Fragment(), PrimedGunRefreshable {

    private class Row(val section: Int, val search: String, val item: PrimedGunItem)

    private companion object {
        const val WRITE_DELAY_MS = 150L
        val HELMET_KEYS = setOf("helm", "helm_model")
    }

    private val handler = Handler(Looper.getMainLooper())
    private val pending = LinkedHashMap<String, String?>()
    private val write = Runnable { flush() }

    private val sections by lazy { LauncherNative.tuneSections().toList() }
    private val table by lazy { LauncherNative.tuneKeys().map(VrTuneKey::parse) }
    private val tune by lazy {
        VrTuneFile(File(QuestStorage.userFolder(requireContext()), "vr_hand_tune.txt"), LauncherNative.tuneBaseline())
    }

    private var rows: List<Row> = emptyList()
    private var shown: List<PrimedGunItem> = emptyList()
    private var headerAt: Map<Int, Int> = emptyMap()
    private var builtText: String? = null
    private var builtRunning = false
    private var shownWords: List<String> = emptyList()
    private var list: RecyclerView? = null
    private var search: EditText? = null
    private var status: TextView? = null

    private val launcher: LauncherActivity? get() = activity as? LauncherActivity
    private val gameRunning: Boolean get() = launcher?.gameRunning ?: false

    override fun onCreateView(inflater: LayoutInflater, container: ViewGroup?, savedInstanceState: Bundle?): View =
        inflater.inflate(R.layout.fragment_primedgun_vr_settings, container, false)

    override fun onViewCreated(view: View, savedInstanceState: Bundle?) {
        super.onViewCreated(view, savedInstanceState)
        list = view.findViewById<RecyclerView>(R.id.primedgun_vr_list).apply {
            layoutManager = LinearLayoutManager(requireContext())
        }
        status = view.findViewById(R.id.primedgun_vr_status)
        search = view.findViewById<EditText>(R.id.primedgun_vr_search).apply {
            addTextChangedListener(object : TextWatcher {
                override fun beforeTextChanged(s: CharSequence?, start: Int, count: Int, after: Int) = Unit
                override fun onTextChanged(s: CharSequence?, start: Int, before: Int, count: Int) = Unit
                override fun afterTextChanged(s: Editable?) = show()
            })
        }
        view.findViewById<Button>(R.id.primedgun_vr_sections).setOnClickListener { pickSection() }
        view.findViewById<Button>(R.id.primedgun_vr_reset).setOnClickListener {
            confirmReset(getString(R.string.primedgun_vr_reset_all)) { tune.keys }
        }
        builtText = null
        refresh()
    }

    override fun onResume() {
        super.onResume()
        refresh()
    }

    override fun onPause() {
        super.onPause()
        flush()
    }

    override fun onDestroyView() {
        super.onDestroyView()
        list = null
        search = null
        status = null
    }

    override fun refresh() {
        if (list == null) return
        flush()
        tune.load()
        if (tune.text != builtText || gameRunning != builtRunning) {
            rebuild()
        }
    }

    private fun rebuild() {
        builtText = tune.text
        builtRunning = gameRunning
        val known = table.mapTo(HashSet()) { it.name }
        val other = tune.keys.filter { it !in known }.map(::unknownKey)
        rows = (extraRows() + table.filter { it.name !in HELMET_KEYS }.plus(other).mapNotNull(::row))
            .sortedBy { it.section }
        setStatus(
            if (tune.readable) getString(R.string.primedgun_vr_note)
            else getString(R.string.primedgun_vr_unreadable, tune.file.path)
        )
        show()
    }

    private fun show() {
        val list = list ?: return
        val words = search?.text?.toString().orEmpty().lowercase().split(' ').filter { it.isNotEmpty() }
        val items = ArrayList<PrimedGunItem>()
        val headers = LinkedHashMap<Int, Int>()
        for ((section, inSection) in rows.filter { r -> words.all { it in r.search } }.groupBy { it.section }) {
            headers[section] = items.size
            items += PrimedGunItem.Header(sections[section])
            inSection.mapTo(items) { it.item }
            if (words.isEmpty()) {
                val keys = table.filter { it.section == section }.map { it.name }
                items += PrimedGunItem.Action(getString(R.string.primedgun_vr_reset_section, sections[section]), edits = false) {
                    confirmReset(sections[section]) { keys.filter(tune::has) }
                }
            }
        }
        if (items.isEmpty()) items += PrimedGunItem.Note(getString(R.string.primedgun_vr_no_match))
        shown = items
        headerAt = headers
        val place = (list.layoutManager as LinearLayoutManager).onSaveInstanceState()
        list.adapter = PrimedGunItemAdapter(shown) { }
        if (words == shownWords) list.layoutManager?.onRestoreInstanceState(place)
        shownWords = words
    }

    private fun pickSection() {
        search?.setText("")
        val present = headerAt.keys.toList()
        MaterialAlertDialogBuilder(requireContext())
            .setTitle(R.string.primedgun_vr_sections)
            .setItems(present.map { sections[it] }.toTypedArray()) { _, which ->
                val at = headerAt[present[which]] ?: return@setItems
                (list?.layoutManager as? LinearLayoutManager)?.scrollToPositionWithOffset(at, 0)
            }
            .show()
    }

    private fun confirmReset(what: String, keys: () -> Collection<String>) {
        MaterialAlertDialogBuilder(requireContext())
            .setTitle(what)
            .setMessage(R.string.primedgun_vr_reset_message)
            .setPositiveButton(R.string.primedgun_yes) { _, _ ->
                flush()
                keys().toList().forEach { pending[it] = null }
                flush()
                refresh()
            }
            .setNegativeButton(R.string.primedgun_no, null)
            .show()
    }

    // --- rows -------------------------------------------------------------------------

    private fun unknownKey(name: String): VrTuneKey {
        val value = tune.raw(name)?.toFloatOrNull()
        val size = value?.let { maxOf(1f, kotlin.math.abs(it) * 4f) } ?: 0f
        val step = if (value != null && kotlin.math.abs(value) >= 10f) 1f else 0.01f
        return VrTuneKey(
            sections.lastIndex, name, name, if (value != null) 'f' else 't',
            if (value != null && value < 0f) -kotlin.math.ceil(size) else 0f, kotlin.math.ceil(size), step,
            "", emptyList(), ""
        )
    }

    private fun row(key: VrTuneKey): Row? {
        val item = when {
            key.kind == 'b' -> PrimedGunItem.Switch(
                title = key.label,
                description = key.tip,
                get = { VrTuneFile.isOn(current(key)) },
                set = { queue(key.name, if (it) "1" else "0") }
            )
            key.kind == 'c' -> choiceItem(key)
            key.isNumber -> sliderItem(key)
            else -> return null
        }
        val search = "${key.label} ${key.name} ${sections[key.section]} ${key.tip}".lowercase()
        return Row(key.section, search, item)
    }

    private fun choiceItem(key: VrTuneKey): PrimedGunItem {
        val now = current(key)
        val options = key.choices.toMutableList()
        if (options.none { VrTuneFile.sameChoice(it.first, now) }) options += now to now
        return PrimedGunItem.Choice(
            title = key.label,
            labels = options.map { it.second },
            values = options.map { it.first },
            description = key.tip,
            get = { current(key).let { v -> options.firstOrNull { VrTuneFile.sameChoice(it.first, v) }?.first ?: v } },
            set = { queue(key.name, it) }
        )
    }

    private fun sliderItem(key: VrTuneKey): PrimedGunItem {
        val number = { current(key).toFloatOrNull() ?: key.default.toFloatOrNull() ?: key.min }
        val (min, max) = VrTuneFile.rangeFor(key, number())
        val decimals = VrTuneFile.decimalsOf(key)
        return PrimedGunItem.Slider(
            title = key.label,
            min = min, max = max, step = key.step,
            description = key.tip,
            format = { v ->
                val exact = number()
                val same = VrTuneFile.units(exact, min, key.step) == VrTuneFile.units(v, min, key.step)
                val value = if (same) exact else v
                if (key.kind == 'p') VrTuneFile.number(value * 100f, 1) + " %"
                else VrTuneFile.number(value, if (same) 4 else decimals)
            },
            get = number,
            set = { queue(key.name, VrTuneFile.number(it, decimals)) }
        )
    }

    private fun extraRows(): List<Row> {
        val body = sections.indexOf("VR body")
        val helmet = sections.indexOf("Helmet")
        val out = ArrayList<Row>()
        if (body >= 0) {
            val suit: PrimedGunItem = if (gameRunning) {
                PrimedGunItem.Note(getString(R.string.primedgun_vr_suit_locked))
            } else {
                PrimedGunItem.Choice(
                    title = getString(R.string.primedgun_vr_suit),
                    labels = resources.getStringArray(R.array.primedgun_vr_suit_labels).toList(),
                    values = listOf("auto", "imported", "power", "varia", "gravity", "metroid"),
                    description = getString(R.string.primedgun_vr_suit_note),
                    get = { LauncherSettings.string("dread_suit_override") },
                    set = {
                        LauncherSettings.set("dread_suit_override", it)
                        launcher?.onSettingsEdited()
                    }
                )
            }
            out += Row(body, "samus suit override dread power varia gravity metroid vr body", suit)
        }
        val helm = table.firstOrNull { it.name == "helm" }
        val model = table.firstOrNull { it.name == "helm_model" }
        if (helmet >= 0 && helm != null && model != null) {
            val art = File(QuestStorage.userFolder(requireContext()), "helmet")
            val values = listOf("0", "1", "2", "3").filter {
                when (it) {
                    "1" -> art.isDirectory
                    "2", "3" -> File(art, "v$it").isDirectory
                    else -> true
                }
            }
            out += Row(
                helmet, "helmet helm helm_model off hud visor model",
                PrimedGunItem.Choice(
                    title = getString(R.string.primedgun_vr_helmet),
                    labels = values.map { if (it == "0") getString(R.string.primedgun_vr_helmet_off) else "Helmet $it" },
                    values = values,
                    description = if (values.size == 1) getString(R.string.primedgun_vr_helmet_missing) else null,
                    get = {
                        if (VrTuneFile.isOn(current(helm))) current(model).toFloatOrNull()?.toInt()?.toString() ?: "1" else "0"
                    },
                    set = {
                        queue("helm", if (it == "0") "0" else "1")
                        if (it != "0") queue("helm_model", it)
                    }
                )
            )
        }
        return out
    }

    // --- values -----------------------------------------------------------------------

    private fun current(key: VrTuneKey): String =
        if (key.name in pending) pending[key.name] ?: tune.builtIn(key) else tune.value(key)

    private fun queue(key: String, value: String) {
        pending[key] = value
        handler.removeCallbacks(write)
        handler.postDelayed(write, WRITE_DELAY_MS)
    }

    private fun flush() {
        handler.removeCallbacks(write)
        if (pending.isEmpty()) return
        val changes = LinkedHashMap(pending)
        pending.clear()
        val error = tune.apply(changes)
        if (error == null) {
            if (changes.values.none { it == null }) builtText = tune.text
            setStatus(
                getString(
                    R.string.primedgun_vr_saved,
                    changes.entries.take(3).joinToString(", ") { if (it.value == null) it.key else "${it.key}=${it.value}" }
                )
            )
        } else {
            setStatus(getString(R.string.primedgun_vr_save_failed, error))
        }
    }

    private fun setStatus(text: String) {
        status?.text = text
    }
}
