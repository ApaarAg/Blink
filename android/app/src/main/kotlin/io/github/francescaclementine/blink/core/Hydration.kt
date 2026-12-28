package io.github.francescaclementine.blink.core

import java.time.LocalDate
object HydrationDefaults {
    const val GLASS_ML = 250
    const val GOAL_ML = 2000
    const val MIN_GOAL_ML = 250
    const val MAX_GOAL_ML = 5000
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