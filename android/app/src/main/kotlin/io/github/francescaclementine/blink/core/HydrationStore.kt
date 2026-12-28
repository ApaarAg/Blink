package io.github.francescaclementine.blink.core

import android.content.Context
import java.time.LocalDate

class HydrationStore(context: Context) {
    private val prefs = context.getSharedPreferences("hydration", Context.MODE_PRIVATE)

    fun load(today: LocalDate): Hydration {
        val date = prefs.getString("date", null)?.let(LocalDate::parse) ?: today
        return Hydration(
            date = date,
            enabled = prefs.getBoolean("enabled", false),
            totalMl = prefs.getInt("total", 0),
            goalMl = prefs.getInt("goal", HydrationDefaults.GOAL_ML),
        ).on(today)
    }

    fun save(water: Hydration) {
        prefs.edit()
            .putString("date", water.date.toString())
            .putBoolean("enabled", water.enabled)
            .putInt("total", water.totalMl)
            .putInt("goal", water.goalMl)
            .apply()
    }
}