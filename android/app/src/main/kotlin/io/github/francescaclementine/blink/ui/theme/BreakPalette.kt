package io.github.francescaclementine.blink.ui.theme

import androidx.compose.ui.graphics.Color

/** Colors of the break screen, shared by the overlay view and BreakActivity. */
data class BreakPalette(
    val text: Color,
    val muted: Color,
    val hint: Color,
    val accent: Color,
    val track: Color,
    val buttonBorder: Color,
    val buttonBorderDp: Int,
) {
    companion object {
        val Default = BreakPalette(
            text = BlinkText,
            muted = BlinkTextMuted,
            hint = BlinkTextSubtle,
            accent = BlinkAccent,
            track = Color(0x24E8EDF2),
            buttonBorder = Color(0x33E8EDF2),
            buttonBorderDp = 1,
        )

        val HighContrast = BreakPalette(
            text = Color.White,
            muted = Color(0xFFDFE6EE),
            hint = Color(0xFFDFE6EE),
            accent = Color(0xFF80E8DC),
            track = Color(0x73E8EDF2),
            buttonBorder = Color(0xFFDFE6EE),
            buttonBorderDp = 2,
        )

        fun of(highContrast: Boolean): BreakPalette = if (highContrast) HighContrast else Default
    }
}
