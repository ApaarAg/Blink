package io.github.francescaclementine.blink.core

/** Pure timing rules for reduced motion, where the ring steps once per second. */
object BreakMotion {
    /** The in-app switch reduces motion; the system setting always can too. */
    fun isReduced(config: BlinkConfig, systemAnimationsEnabled: Boolean): Boolean =
        config.reducedMotion || !systemAnimationsEnabled

    /** Rounds up to the whole second that the countdown shows. */
    fun steppedRemainingMs(remainingMs: Long): Long {
        val clamped = remainingMs.coerceAtLeast(0L)
        return (clamped + 999L) / 1000L * 1000L
    }

    /** Delay until the shown second changes. */
    fun delayToNextStepMs(remainingMs: Long): Long =
        if (remainingMs <= 0L) 0L else (remainingMs - 1L) % 1000L + 1L
}
