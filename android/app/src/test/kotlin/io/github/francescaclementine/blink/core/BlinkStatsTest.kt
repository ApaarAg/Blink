package io.github.francescaclementine.blink.core

import org.junit.Assert.assertEquals
import org.junit.Test
import java.time.LocalDate

class BlinkStatsTest {
    @Test
    fun csvRoundTripAndCorruptLinesIgnored() {
        val model = BlinkStatsModel()
        val day1 = LocalDate.of(2026, 12, 21)
        val day2 = LocalDate.of(2026, 12, 22)

        model.recordCompleted(day1)
        model.recordCompleted(day1)
        model.recordSkipped(day1)
        model.recordSnoozed(day1)
        model.addActiveMs(day1, 1500L)
        model.addActiveMs(day1, 700L) // accumulates to 2s total
        model.recordCompleted(day2)

        val csv = model.toCsv()
        val loaded = BlinkStatsModel()
        loaded.loadCsv(csv + "\nbad,row\n2026-99-99,1,2,3,4\n2026-12-20,-1,0,0,0\n")

        assertEquals(DailyStats(day1, 2, 1, 1, 2), loaded.forDate(day1))
        assertEquals(DailyStats(day2, 1, 0, 0, 0), loaded.forDate(day2))
        assertEquals(7, loaded.lastDays(day2).size)
    }

    @Test
    fun monthSummaryOfEmptyHistoryIsZero() {
        val days = BlinkStatsModel().lastDays(LocalDate.of(2028, 3, 10), 30)

        assertEquals(30, days.size)
        assertEquals(StatsSummary(0, 0L, 0), StatsSummary.of(days))
        assertEquals(StatsSummary(0, 0L, 0), StatsSummary.of(emptyList()))
    }

    @Test
    fun monthSummaryCrossesMonthBoundaryAndSkipsMissingDays() {
        val today = LocalDate.of(2028, 3, 10)
        val model = BlinkStatsModel()
        model.loadCsv(
            """
            date,completed_breaks,skipped_breaks,snoozed_breaks,active_seconds
            2028-02-09,50,0,0,90000
            2028-02-10,4,0,0,3600
            2028-02-29,0,3,1,1800
            2028-03-05,2,0,0,0
            2028-03-10,6,1,0,7200
            2028-03-11,70,0,0,90000
            """.trimIndent(),
        )

        val days = model.lastDays(today, 30)

        // Leap year: the window runs from 10 February to 10 March.
        assertEquals(LocalDate.of(2028, 2, 10), days.first().date)
        assertEquals(today, days.last().date)
        // 9 February is too old and 11 March is in the future.
        assertEquals(StatsSummary(completedBreaks = 12, averageActiveSeconds = 4200L, daysWithBreak = 3), StatsSummary.of(days))
    }
}
