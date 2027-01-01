package io.github.francescaclementine.blink.core

enum class FocusSessionState {
    STOPPED,
    RUNNING,
    PAUSED,
}

enum class FocusSessionEvent {
    COMPLETED,
}

/**
 * Pure monotonic focus countdown, kept separate from Blink's regular cycle.
 */
class FocusSession {
    var state: FocusSessionState = FocusSessionState.STOPPED
        private set

    var durationMs: Long = 0L
        private set

    var restorativeBreakMs: Long = 0L
        private set

    private var deadlineMs: Long = 0L
    private var pausedRemainingMs: Long = 0L
    private var lastNowMs: Long = 0L

    fun start(durationSeconds: Int, restorativeBreakSeconds: Int, nowMs: Long): Boolean {
        if (durationSeconds <= 0 || restorativeBreakSeconds <= 0) return false
        durationMs = durationSeconds * 1000L
        restorativeBreakMs = restorativeBreakSeconds * 1000L
        pausedRemainingMs = durationMs
        lastNowMs = nowMs
        deadlineMs = addDuration(nowMs, durationMs)
        state = FocusSessionState.RUNNING
        return true
    }

    fun tick(nowMs: Long): FocusSessionEvent? {
        if (state != FocusSessionState.RUNNING) return null
        val now = effectiveNow(nowMs)
        lastNowMs = now
        if (now < deadlineMs) return null

        state = FocusSessionState.STOPPED
        pausedRemainingMs = 0L
        deadlineMs = 0L
        return FocusSessionEvent.COMPLETED
    }

    fun pause(nowMs: Long): Boolean {
        if (state != FocusSessionState.RUNNING) return false
        val now = effectiveNow(nowMs)
        if (now >= deadlineMs) return false
        pausedRemainingMs = (deadlineMs - now).coerceAtLeast(0L)
        lastNowMs = now
        deadlineMs = 0L
        state = FocusSessionState.PAUSED
        return true
    }

    fun resume(nowMs: Long): Boolean {
        if (state != FocusSessionState.PAUSED) return false
        val now = effectiveNow(nowMs)
        lastNowMs = now
        deadlineMs = addDuration(now, pausedRemainingMs)
        state = FocusSessionState.RUNNING
        return true
    }

    fun stop(): Boolean {
        if (state == FocusSessionState.STOPPED) return false
        state = FocusSessionState.STOPPED
        pausedRemainingMs = 0L
        deadlineMs = 0L
        return true
    }

    fun remainingMs(nowMs: Long): Long = when (state) {
        FocusSessionState.STOPPED -> 0L
        FocusSessionState.PAUSED -> pausedRemainingMs
        FocusSessionState.RUNNING -> (deadlineMs - effectiveNow(nowMs)).coerceAtLeast(0L)
    }

    fun remainingSeconds(nowMs: Long): Long {
        val remaining = remainingMs(nowMs)
        return if (remaining == 0L) 0L else 1L + (remaining - 1L) / 1000L
    }

    private fun effectiveNow(nowMs: Long): Long = maxOf(lastNowMs, nowMs)

    private fun addDuration(nowMs: Long, durationMs: Long): Long =
        if (nowMs > Long.MAX_VALUE - durationMs) Long.MAX_VALUE else nowMs + durationMs

    companion object {
        const val POMODORO_WORK_SECONDS = 25 * 60
        const val POMODORO_BREAK_SECONDS = 5 * 60
        const val DEEP_WORK_SECONDS = 50 * 60
        const val DEEP_WORK_BREAK_SECONDS = 10 * 60
    }
}
