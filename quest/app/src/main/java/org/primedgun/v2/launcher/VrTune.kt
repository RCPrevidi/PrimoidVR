// SPDX-License-Identifier: GPL-3.0-or-later
package org.primedgun.v2.launcher

import java.io.File
import java.io.IOException
import java.nio.file.Files
import java.nio.file.StandardCopyOption
import java.util.Locale
import kotlin.math.abs
import kotlin.math.ceil
import kotlin.math.log10
import kotlin.math.roundToInt

class VrTuneKey(
    val section: Int,
    val name: String,
    val label: String,
    val kind: Char,
    val min: Float,
    val max: Float,
    val step: Float,
    val default: String,
    val choices: List<Pair<String, String>>,
    val tip: String,
) {
    val isNumber: Boolean get() = kind == 'f' || kind == 'i' || kind == 'p'

    companion object {
        fun parse(row: String): VrTuneKey {
            val f = row.split('\t')
            return VrTuneKey(
                section = f[0].toInt(),
                name = f[1],
                label = f[2],
                kind = f[3][0],
                min = f[4].toFloat(),
                max = f[5].toFloat(),
                step = f[6].toFloat(),
                default = f[7],
                choices = f[8].split('|').filter { '=' in it }
                    .map { it.substringBefore('=') to it.substringAfter('=') },
                tip = f[9],
            )
        }
    }
}

class VrTuneFile(val file: File, builtIn: String) {
    private val builtInValues: Map<String, String> = valuesOf(builtIn.split('\n'))
    private var lines: List<String> = emptyList()
    private var values: Map<String, String> = emptyMap()
    private var crlf = false

    var text: String = ""
        private set
    var readable: Boolean = true
        private set

    fun load(): Boolean {
        val read = try {
            if (file.exists()) file.readText() else ""
        } catch (e: IOException) {
            readable = false
            return false
        }
        readable = true
        text = read
        crlf = "\r\n" in read
        val body = read.replace("\r\n", "\n").removeSuffix("\n")
        lines = if (body.isEmpty()) emptyList() else body.split('\n')
        values = valuesOf(lines)
        return true
    }

    fun has(key: String): Boolean = key in values

    val keys: Set<String> get() = values.keys

    fun builtIn(key: VrTuneKey): String = builtInValues[key.name] ?: key.default

    fun value(key: VrTuneKey): String = values[key.name] ?: builtIn(key)

    fun raw(key: String): String? = values[key]

    fun effective(key: String): String? = values[key] ?: builtInValues[key]

    /** A null value removes the key, so the game uses its built-in value. Returns the error, or null. */
    fun apply(changes: Map<String, String?>): String? {
        if (!load()) return "cannot read ${file.path}"
        val out = lines.toMutableList()
        for ((key, value) in changes) {
            if (value == null) {
                out.removeAll { keyOf(it) == key }
                continue
            }
            val at = out.indexOfLast { keyOf(it) == key }
            if (at >= 0) out[at] = "$key=$value" else out += "$key=$value"
        }
        val newline = if (crlf) "\r\n" else "\n"
        val next = if (out.isEmpty()) "" else out.joinToString(newline, postfix = newline)
        val temp = File(file.parentFile, file.name + ".tmp")
        try {
            temp.writeText(next)
            Files.move(temp.toPath(), file.toPath(), StandardCopyOption.REPLACE_EXISTING)
        } catch (e: IOException) {
            temp.delete()
            return e.message ?: "cannot write ${file.path}"
        }
        load()
        return null
    }

    companion object {
        private fun keyOf(line: String): String? {
            val t = line.trim()
            val eq = t.indexOf('=')
            return if (t.startsWith("#") || eq <= 0) null else t.substring(0, eq).trim()
        }

        private fun valuesOf(lines: List<String>): Map<String, String> {
            val out = LinkedHashMap<String, String>()
            for (line in lines) {
                val key = keyOf(line) ?: continue
                out[key] = line.substringAfter('=').trim()
            }
            return out
        }

        fun isOn(value: String): Boolean = value.toFloatOrNull()?.let { it != 0f } ?: (value != "0" && value.isNotEmpty())

        private fun decimals(number: Float): Int {
            val text = String.format(Locale.ROOT, "%.4f", number).trimEnd('0')
            return text.length - text.indexOf('.') - 1
        }

        fun decimalsOf(key: VrTuneKey): Int = if (key.kind == 'i') 0 else {
            val ofStep = if (key.step >= 1f) 0 else ceil(-log10(key.step.toDouble()) - 1e-6).toInt()
            maxOf(ofStep, decimals(key.step), decimals(key.min)).coerceIn(0, 4)
        }

        fun number(value: Float, decimals: Int): String {
            val text = String.format(Locale.ROOT, "%.${decimals}f", value)
            val short = if ('.' in text) text.trimEnd('0').trimEnd('.') else text
            return if (short == "-0") "0" else short
        }

        fun rangeFor(key: VrTuneKey, value: Float): Pair<Float, Float> {
            var min = key.min
            var max = key.max
            if (value < min) min -= ceil((min - value) / key.step) * key.step
            if (value > max) max += ceil((value - max) / key.step) * key.step
            return min to max
        }

        fun sameChoice(a: String, b: String): Boolean {
            val x = a.toFloatOrNull()
            val y = b.toFloatOrNull()
            return if (x != null && y != null) abs(x - y) < 1e-6f else a == b
        }

        fun units(value: Float, min: Float, step: Float): Int = ((value - min) / step).roundToInt()
    }
}
