package io.github.francescaclementine.blink.widget

import io.github.francescaclementine.blink.core.BlinkPhase
import io.github.francescaclementine.blink.core.BlinkRuntime
import io.github.francescaclementine.blink.core.BlinkSnapshot

object BlinkWidgetFormatters {
    fun statusLabel(phase: BlinkPhase): String = when (phase) {
        BlinkPhase.WORK, BlinkPhase.BREAK -> "Running"
        BlinkPhase.PAUSED, BlinkPhase.AWAY -> "Paused"
        BlinkPhase.STOPPED -> "Stopped"
    }

    fun secondsUntilNextBreak(snapshot: BlinkSnapshot, nowMs: Long): Long =
        snapshot.remainingSeconds.coerceAtLeast(0L)
}
