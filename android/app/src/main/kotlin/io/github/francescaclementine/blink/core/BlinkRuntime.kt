package io.github.francescaclementine.blink.core

import android.content.Context
import android.os.SystemClock
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import java.time.LocalDate

data class BlinkSnapshot(
    val phase: BlinkPhase = BlinkPhase.STOPPED,
    val remainingSeconds: Long = BlinkConfig.DEFAULT_WORK_SECONDS.toLong(),
    val progress: Float = 1f,
    val deadlineElapsedMs: Long = 0L,
    val phaseDurationMs: Long = BlinkConfig.DEFAULT_WORK_SECONDS * 1000L,
    val timedPauseRemainingSeconds: Long = 0L,
    val breakPrompt: String = BlinkTimer.BREAK_PROMPTS.first(),
    val focusState: FocusSessionState = FocusSessionState.STOPPED,
    val focusRemainingMs: Long = 0L,
    val focusRemainingSeconds: Long = 0L,
    val focusDeadlineElapsedMs: Long = 0L,
    val focusDurationMs: Long = 0L,
    val focusRestActive: Boolean = false,
    val config: BlinkConfig = BlinkConfig(),
    val todayStats: DailyStats = DailyStats(LocalDate.now()),
    val weekStats: List<DailyStats> = emptyList(),
    val monthStats: List<DailyStats> = emptyList(),
)

object BlinkRuntime {
    private val _state = MutableStateFlow(BlinkSnapshot())
    val state: StateFlow<BlinkSnapshot> = _state.asStateFlow()

    @Volatile
    private var initialized = false

    fun ensureLoaded(context: Context) {
        if (initialized) return
        synchronized(this) {
            if (initialized) return
            val cfg = BlinkConfigStore(context).load()
            val stats = BlinkStatsStore(context).load()
            val today = LocalDate.now()
            _state.value = BlinkSnapshot(
                phase = BlinkPhase.STOPPED,
                remainingSeconds = cfg.workSeconds.toLong(),
                progress = 1f,
                config = cfg,
                todayStats = stats.forDate(today),
                weekStats = stats.lastDays(today, 7),
                monthStats = stats.lastDays(today, 30),
            )
            initialized = true
        }
    }

    fun publish(
        timer: BlinkTimer,
        config: BlinkConfig,
        stats: BlinkStatsModel,
        nowMs: Long = SystemClock.elapsedRealtime(),
        breakPrompt: String = _state.value.breakPrompt,
        focusSession: FocusSession? = null,
        focusRestActive: Boolean = false,
    ) {
        val today = LocalDate.now()
        val remMs = timer.remainingMs(nowMs)
        val activeDeadline = if (timer.phase == BlinkPhase.WORK || timer.phase == BlinkPhase.BREAK) {
            nowMs + remMs
        } else {
            0L
        }
        _state.value = BlinkSnapshot(
            phase = timer.phase,
            remainingSeconds = timer.remainingSeconds(nowMs),
            progress = timer.progress(nowMs),
            deadlineElapsedMs = activeDeadline,
            phaseDurationMs = timer.phaseDurationMs.coerceAtLeast(1000L),
            timedPauseRemainingSeconds = timer.timedPauseRemainingSeconds(nowMs),
            breakPrompt = breakPrompt,
            focusState = focusSession?.state ?: FocusSessionState.STOPPED,
            focusRemainingMs = focusSession?.remainingMs(nowMs) ?: 0L,
            focusRemainingSeconds = focusSession?.remainingSeconds(nowMs) ?: 0L,
            focusDeadlineElapsedMs = if (focusSession?.state == FocusSessionState.RUNNING) {
                nowMs + (focusSession.remainingMs(nowMs))
            } else {
                0L
            },
            focusDurationMs = focusSession?.durationMs ?: 0L,
            focusRestActive = focusRestActive,
            config = config,
            todayStats = stats.forDate(today),
            weekStats = stats.lastDays(today, 7),
            monthStats = stats.lastDays(today, 30),
        )
    }

    fun publishConfig(config: BlinkConfig) {
        val cur = _state.value
        _state.value = cur.copy(
            config = config,
            remainingSeconds = if (cur.phase == BlinkPhase.STOPPED) config.workSeconds.toLong() else cur.remainingSeconds,
        )
    }

    fun refreshStats(context: Context) {
        val stats = BlinkStatsStore(context).load()
        val today = LocalDate.now()
        _state.value = _state.value.copy(
            todayStats = stats.forDate(today),
            weekStats = stats.lastDays(today, 7),
            monthStats = stats.lastDays(today, 30),
        )
    }
}
