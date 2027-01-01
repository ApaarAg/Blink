package io.github.francescaclementine.blink.core

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class FocusSessionTest {
    @Test
    fun startsCountsDownAndCompletesAtDeadline() {
        val session = FocusSession()
        assertFalse(session.start(0, 5 * 60, 1000L))
        assertFalse(session.start(25 * 60, 0, 1000L))
        assertTrue(session.start(
            FocusSession.POMODORO_WORK_SECONDS,
            FocusSession.POMODORO_BREAK_SECONDS,
            1000L,
        ))
        assertEquals(FocusSession.POMODORO_BREAK_SECONDS * 1000L, session.restorativeBreakMs)
        assertEquals(FocusSessionState.RUNNING, session.state)
        assertEquals(1500L, session.remainingSeconds(1000L))
        assertEquals(null, session.tick(1_500_999L))
        assertEquals(1L, session.remainingMs(1_500_999L))
        assertEquals(FocusSessionEvent.COMPLETED, session.tick(1_501_000L))
        assertEquals(FocusSessionState.STOPPED, session.state)
        assertEquals(0L, session.remainingMs(1_501_000L))
        assertEquals(null, session.tick(1_502_000L))
    }

    @Test
    fun pauseAndResumePreserveRemainingTime() {
        val session = FocusSession()
        assertFalse(session.pause(500L))
        assertTrue(session.start(
            FocusSession.DEEP_WORK_SECONDS,
            FocusSession.DEEP_WORK_BREAK_SECONDS,
            500L,
        ))
        assertEquals(FocusSession.DEEP_WORK_BREAK_SECONDS * 1000L, session.restorativeBreakMs)
        assertTrue(session.pause(600_500L))
        assertEquals(FocusSessionState.PAUSED, session.state)
        assertEquals(2_400_000L, session.remainingMs(9_000_000L))
        assertEquals(null, session.tick(9_000_000L))

        assertTrue(session.resume(9_000_000L))
        assertEquals(FocusSessionState.RUNNING, session.state)
        assertEquals(2_400_000L, session.remainingMs(9_000_000L))
        assertEquals(null, session.tick(11_399_999L))
        assertEquals(FocusSessionEvent.COMPLETED, session.tick(11_400_000L))
    }

    @Test
    fun earlyStopAndMonotonicGuard() {
        val session = FocusSession()
        assertTrue(session.start(300, 5 * 60, 10_000L))
        assertEquals(290_000L, session.remainingMs(20_000L))
        assertEquals(null, session.tick(20_000L))
        assertEquals(290_000L, session.remainingMs(9_000L))
        assertTrue(session.stop())
        assertFalse(session.stop())
        assertEquals(0L, session.remainingMs(20_000L))
    }

    @Test
    fun pausingAtDeadlineDoesNotFreezeTheSession() {
        val session = FocusSession()
        assertTrue(session.start(1, 1, 1000L))
        assertFalse(session.pause(2000L))
        assertEquals(FocusSessionEvent.COMPLETED, session.tick(2000L))
    }
}
