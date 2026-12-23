// fpvDESK for Android: what B2FPV adds to fpvDROID's app beside the changes android/brand_android.py makes in place:
// the fonts, the wordmark, the LED spectrum, the free channels and the links to B2FPV.
// SPDX-License-Identifier: GPL-2.0-only
package com.fpvdroid.app

import android.content.Context
import android.content.Intent
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.Typeface
import android.graphics.fonts.Font
import android.graphics.fonts.FontFamily
import android.net.Uri
import android.text.SpannableString
import android.text.Spanned
import android.text.style.ForegroundColorSpan
import android.widget.LinearLayout
import java.nio.ByteBuffer
import kotlin.math.abs
import kotlin.math.max

object B2fpv {
    /** One of the fonts built into the app (its Java resources); the system's own where it cannot be read. */
    private fun font(file: String, orElse: String): Typeface = try {
        val bytes = B2fpv::class.java.getResourceAsStream("/b2fpv/$file")!!.use { it.readBytes() }
        val direct = ByteBuffer.allocateDirect(bytes.size).apply { put(bytes); rewind() }
        Typeface.CustomFallbackBuilder(FontFamily.Builder(Font.Builder(direct).build()).build())
            .setSystemFallback("sans-serif-condensed").build()
    } catch (e: Exception) {
        Typeface.create(orElse, Typeface.NORMAL)
    }

    val TEXT = font("BarlowCondensed-Medium.ttf", "sans-serif-condensed")
    val BOLD = font("BarlowCondensed-SemiBold.ttf", "sans-serif-condensed-medium")
    val DISPLAY = font("BebasNeue-Regular.ttf", "sans-serif-condensed-medium")   // capitals only

    /** Barlow Condensed is narrow: this much larger, it reads as the app's own font did, in the same room. */
    const val TEXT_SCALE = 1.14f

    fun wordmark(): CharSequence = SpannableString("B2FPV  FPVDESK").apply {
        setSpan(ForegroundColorSpan(Skin.ACCENT), 0, 5, Spanned.SPAN_EXCLUSIVE_EXCLUSIVE)
    }

    /**
     * The spectrum as columns of LEDs, as fpvDESK on a computer draws it: the channel chosen in red, the rest in white.
     * [x], [y]: where a frequency and a level are; [cell]: a column's width, px.
     */
    fun leds(c: Canvas, paint: Paint, sp: Spectrum, width: Float, bottom: Float, cell: Float, chosenMhz: Double,
             x: (Double) -> Float, y: (Float) -> Float) {
        val seg = cell * 0.72f
        val gap = max(1f, cell * 0.2f)
        val columns = (width / cell).toInt()
        val level = FloatArray(columns) { Float.NaN }
        for (i in sp.db.indices) {
            val v = sp.db[i]
            if (v.isNaN()) continue
            val at = (x(sp.firstMhz + i * sp.binMhz) / cell).toInt()
            if (at in 0 until columns && !(level[at] >= v)) level[at] = v
        }
        val half = x(chosenMhz + 9) - x(chosenMhz)
        val chosen = x(chosenMhz)
        for (k in 0 until columns) {
            if (level[k].isNaN()) continue
            val left = k * cell
            val lit = max(1, ((bottom - y(level[k])) / seg).toInt())
            paint.color = if (chosenMhz > 0 && abs(left + cell / 2 - chosen) <= half) Skin.ACCENT else LED
            for (n in 0 until lit)
                c.drawRect(left + gap / 2, bottom - (n + 1) * seg + gap, left + cell - gap / 2, bottom - n * seg, paint)
        }
    }
    private val LED = android.graphics.Color.rgb(214, 214, 208)

    /**
     * The analog channels of [plan] with nothing on them in the sweep [sp]: the third loudest bin within 8 MHz is under
     * 8 dB (a lone spike is no transmitter). Empty until all of the span has been swept once.
     */
    fun freeChannels(plan: Plan, sp: Spectrum?): List<String> {
        if (sp == null || !plan.analog || sp.sweeps < 1) return emptyList()
        return plan.markers.filter { m ->
            val near = sp.db.indices.filter { abs(sp.firstMhz + it * sp.binMhz - m.mhz) <= 8 }.map { sp.db[it] }
            near.size >= 3 && near.none { it.isNaN() } && near.sortedDescending()[2] < 8f
        }.map { it.name }
    }

    private fun open(ctx: Context, url: String) {
        try {
            ctx.startActivity(Intent(Intent.ACTION_VIEW, Uri.parse(url)).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
        } catch (e: Exception) {
            android.widget.Toast.makeText(ctx, url, android.widget.Toast.LENGTH_LONG).show()   // no browser: the address
        }
    }

    /** The rows that lead to B2FPV, at the foot of the Signal tab. */
    fun addLinks(page: LinearLayout) {
        val ctx = page.context
        fun row(title: String, detail: String, button: String, url: String) {
            page.addView(divider(ctx))
            page.addView(SettingRow(ctx, title, detail, PillButton(ctx, button).apply { setOnClickListener { open(ctx, url) } }))
        }
        row("Stuck? Ask the B2FPV group", "No question is too beginner", "Open Facebook", "https://facebook.com/groups/b2fpv")
        row("fpvDESK by Beginner to FPV", "The guide, the Mac and Windows apps, frames and parts", "Open b2fpv.com",
            "https://b2fpv.com/pages/fpvdesk")
    }
}
