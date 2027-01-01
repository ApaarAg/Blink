package io.github.francescaclementine.blink.widget

import io.github.francescaclementine.blink.core.BlinkPhase
import io.github.francescaclementine.blink.core.BlinkRuntime
import org.junit.Assert.assertEquals
import org.junit.Test

class BlinkWidgetFormattersTest {
    @Test
    fun statusLabels() {
        assertEquals("Running", BlinkWidgetFormatters.statusLabel(BlinkPhase.WORK))
        assertEquals("Running", BlinkWidgetFormatters.statusLabel(BlinkPhase.BREAK))
        assertEquals("Paused", BlinkWidgetFormatters.statusLabel(BlinkPhase.PAUSED))
        assertEquals("Paused", BlinkWidgetFormatters.statusLabel(BlinkPhase.AWAY))
        assertEquals("Stopped", BlinkWidgetFormatters.statusLabel(BlinkPhase.STOPPED))
    }
}
