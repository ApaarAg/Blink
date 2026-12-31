package io.github.francescaclementine.blink.core

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class BreakMotionTest {
    @Test
    fun accessibilityOptionsAreOffByDefault() {
        assertFalse(BlinkConfig().reducedMotion)
        assertFalse(BlinkConfig().highContrast)
        assertTrue(BlinkConfig(reducedMotion = true).sanitized().reducedMotion)
        assertTrue(BlinkConfig(highContrast = true).sanitized().highContrast)
    }

    @Test
    fun reducedMotionFollowsSystemAndSwitch() {
        assertFalse(BreakMotion.isReduced(BlinkConfig(), systemAnimationsEnabled = true))
        assertTrue(BreakMotion.isReduced(BlinkConfig(), systemAnimationsEnabled = false))
        assertTrue(BreakMotion.isReduced(BlinkConfig(reducedMotion = true), systemAnimationsEnabled = true))
    }

    @Test
    fun ringStepsOnWholeSeconds() {
        assertEquals(20_000L, BreakMotion.steppedRemainingMs(20_000L))
        assertEquals(20_000L, BreakMotion.steppedRemainingMs(19_001L))
        assertEquals(19_000L, BreakMotion.steppedRemainingMs(19_000L))
        assertEquals(1_000L, BreakMotion.steppedRemainingMs(1L))
        assertEquals(0L, BreakMotion.steppedRemainingMs(0L))
        assertEquals(0L, BreakMotion.steppedRemainingMs(-5L))
    }

    @Test
    fun nextStepLandsOnTheSecondBoundary() {
        assertEquals(1_000L, BreakMotion.delayToNextStepMs(20_000L))
        assertEquals(500L, BreakMotion.delayToNextStepMs(19_500L))
        assertEquals(1L, BreakMotion.delayToNextStepMs(19_001L))
        assertEquals(0L, BreakMotion.delayToNextStepMs(0L))
    }
}
