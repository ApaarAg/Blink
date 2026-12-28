package io.github.francescaclementine.blink.core

import java.time.LocalDate
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class HydrationTest {
    private val day = LocalDate.of(2027, 1, 1)
    private val water = Hydration(date = day, enabled = true, totalMl = 500)
    private val hour = HydrationDefaults.REMIND_AFTER_MS

    @Test
    fun keepsTotalOnSameDay() {
        assertEquals(500, water.on(day).totalMl)
    }

    @Test
    fun resetsTotalOnNewDay() {
        assertEquals(0, water.on(day.plusDays(1)).totalMl)
    }

    @Test
    fun remindsAfterAnActiveHour() {
        val reminder = HydrationReminder()
        assertFalse(reminder.onActive(hour - 1, water))
        assertTrue(reminder.onActive(1, water))
    }

    @Test
    fun staysQuietWhenOff() {
        assertFalse(HydrationReminder().onActive(hour, water.copy(enabled = false)))
    }

    @Test
    fun staysQuietWhenGoalReached() {
        assertFalse(HydrationReminder().onActive(hour, water.copy(totalMl = water.goalMl)))
    }
}