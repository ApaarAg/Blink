package io.github.francescaclementine.blink.core

import java.time.LocalDate

object HydrationDefaults {
    const val GLASS_ML = 250
    const val GOAL_ML = 2000
    const val MIN_GOAL_ML = 250
    const val MAX_GOAL_ML = 5000
    const val REMIND_AFTER_MS = 60 * 60_000L
}

data class Hydration(
    val date: LocalDate,
    val enabled: Boolean = false,
    val totalMl: Int = 0,
    val goalMl: Int = HydrationDefaults.GOAL_ML,
) {
    fun on(today: LocalDate) =
        if (today == date) this else copy(date = today, totalMl = 0)
}

class HydrationReminder {
    private var activeMs = 0L
    private var lastTotalMl = 0

    fun onActive(deltaMs: Long, water: Hydration): Boolean {
        // Logic -> if the total is higher then a new glass is added , so reset the timer
        if (water.totalMl > lastTotalMl) activeMs = 0L
        lastTotalMl = water.totalMl

        if (!water.enabled || water.totalMl >= water.goalMl) {
            activeMs = 0L
            return false
        }
        activeMs += deltaMs
        if (activeMs < HydrationDefaults.REMIND_AFTER_MS) return false
        activeMs = 0L
        return true
    }
}