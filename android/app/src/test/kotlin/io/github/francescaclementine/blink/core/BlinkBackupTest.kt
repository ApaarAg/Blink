package io.github.francescaclementine.blink.core

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Assert.fail
import org.junit.Test
import java.io.File
import java.time.LocalDate

class BlinkBackupTest {
    private val settings = BackupSettings(BlinkConfig(), waterEnabled = false, waterGoalMl = 2000)
    private val days = listOf(
        DailyStats(LocalDate.of(2026, 12, 30), 7, 1, 0, 9000),
        DailyStats(LocalDate.of(2026, 12, 31), 10, 5, 1, 20000),
    )

    private fun plan(json: String) = BlinkBackup.plan(json.toByteArray(), settings, days)

    private fun assertRejected(json: ByteArray, problem: BackupProblem) {
        try {
            BlinkBackup.plan(json, settings, days)
        } catch (error: BackupException) {
            assertEquals(problem, error.problem)
            return
        }
        fail("Accepted: ${String(json).take(200)}")
    }

    /** The Linux tests read the same file, so both apps agree on the format. */
    @Test
    fun readsTheSampleSharedWithLinux() {
        val sample = File("../../linux/tests/data/backup-v1.json").readBytes()
        val plan = BlinkBackup.plan(sample, settings, days)

        assertEquals(
            BlinkConfig(
                workSeconds = 1500,
                breakSeconds = 30,
                snoozeSeconds = 600,
                awayResetSeconds = 420,
                breakMode = BreakMode.OVERLAY,
                soundEnabled = true,
                strictMode = true,
                stretchReminderEnabled = true,
                rotatingPrompts = false,
                startOnBoot = true,
                personalBreakNote = "Rest your eyes \"now\" · 👀",
            ),
            plan.after.config,
        )
        assertTrue(plan.after.waterEnabled)
        assertEquals(2500, plan.after.waterGoalMl)
        assertEquals(0, plan.settingsSkipped)
        assertEquals(1, plan.daysAdded)
        assertEquals(1, plan.daysUpdated)

        val merged = BlinkStatsModel().apply {
            merge(days)
            merge(plan.days)
        }
        assertEquals(
            listOf(
                DailyStats(LocalDate.of(2026, 12, 30), 7, 1, 0, 9000),
                DailyStats(LocalDate.of(2026, 12, 31), 12, 5, 1, 20000),
                DailyStats(LocalDate.of(2027, 1, 1), 5, 0, 3, 7200),
            ),
            merged.days(),
        )
        assertFalse(BlinkBackup.plan(sample, plan.after, merged.days()).hasChanges)
    }

    @Test
    fun exportCanBeImported() {
        val exported = BackupSettings(
            BlinkConfig(
                workSeconds = 90,
                breakMode = BreakMode.NOTIFICATION,
                strictMode = true,
                personalBreakNote = "Tab\\ \"quoted\" é 👀",
            ),
            waterEnabled = true,
            waterGoalMl = 750,
        )
        val json = BlinkBackup.serialize(exported, days).toByteArray()
        val plan = BlinkBackup.plan(json, settings, emptyList())
        assertEquals(exported, plan.after)
        assertEquals(days, plan.days)
        assertEquals(2, plan.daysAdded)

        val firstRun = BlinkBackup.serialize(settings, emptyList()).toByteArray()
        assertFalse(BlinkBackup.plan(firstRun, settings, emptyList()).hasChanges)
    }

    @Test
    fun soundStaysOnTheDevice() {
        val mine = settings.copy(config = BlinkConfig(soundUri = "content://media/chime"))
        val json = BlinkBackup.serialize(mine, days)
        assertFalse(json.contains("chime"))
        assertEquals(mine, BlinkBackup.plan(json.toByteArray(), mine, days).after)
    }

    @Test
    fun missingAndUnknownKeysAreFine() {
        val plan = plan(
            """{"schema_version": 1, "future": {"a": [1]},
                "settings": {"strict_mode": true, "idle_pause_seconds": 60, "new": null}}""",
        )
        assertEquals(settings.copy(config = BlinkConfig(strictMode = true)), plan.after)
        assertEquals(0, plan.settingsSkipped)
        assertTrue(plan.days.isEmpty())

        val statsOnly = plan("""{"schema_version": 1, "daily_stats": [{"date": "2024-02-29", "mood": "ok"}]}""")
        assertEquals(settings, statsOnly.after)
        assertEquals(listOf(DailyStats(LocalDate.of(2024, 2, 29))), statsOnly.days)
    }

    @Test
    fun unsupportedValuesKeepTheCurrentSetting() {
        val plan = plan(
            """{"schema_version": 1, "settings": {"work_seconds": 0, "break_seconds": 999999999999,
                "water_goal_ml": -5, "break_mode": "hologram", "snooze_seconds": 120}}""",
        )
        assertEquals(4, plan.settingsSkipped)
        assertEquals(settings.copy(config = BlinkConfig(snoozeSeconds = 120)), plan.after)
    }

    @Test
    fun duplicateDatesKeepTheHigherCounts() {
        val plan = plan(
            """{"schema_version": 1, "daily_stats": [
                {"date": "2027-01-01", "completed_breaks": 4},
                {"date": "2026-12-31", "completed_breaks": 3},
                {"date": "2027-01-01", "completed_breaks": 2, "active_seconds": 60}]}""",
        )
        assertEquals(2, plan.days.size)
        assertEquals(DailyStats(LocalDate.of(2027, 1, 1), 4, 0, 0, 60), plan.days.last())
        assertEquals(1, plan.daysAdded)
        assertEquals(0, plan.daysUpdated)
    }

    @Test
    fun badFilesAreRejected() {
        listOf(
            "",
            "not json",
            "[]",
            "null",
            "{}",
            """{"schema_version": 1}""",
            """{"settings": {}}""",
            """{"schema_version": "1", "settings": {}}""",
            """{"schema_version": 1.5, "settings": {}}""",
            """{"schema_version": 0, "settings": {}}""",
            """{"schema_version": 1, "settings": []}""",
            """{"schema_version": 1, "settings": null}""",
            """{"schema_version": 1, "settings": {"work_seconds": "9"}}""",
            """{"schema_version": 1, "settings": {"work_seconds": null}}""",
            """{"schema_version": 1, "settings": {"strict_mode": 1}}""",
            """{"schema_version": 1, "settings": {"strict_mode": "true"}}""",
            """{"schema_version": 1, "settings": {"break_note": 5}}""",
            """{"schema_version": 1, "settings": {"break_note": null}}""",
            """{"schema_version": 1, "daily_stats": {}}""",
            """{"schema_version": 1, "daily_stats": [3]}""",
            """{"schema_version": 1, "daily_stats": [{}]}""",
            """{"schema_version": 1, "daily_stats": [{"date": 20270101}]}""",
            """{"schema_version": 1, "daily_stats": [{"date": "2027-02-29"}]}""",
            // A bad last entry rejects the whole file.
            """{"schema_version": 1, "settings": {"strict_mode": true}, "daily_stats": [
                {"date": "2027-01-01", "completed_breaks": 1},
                {"date": "2027-01-02", "completed_breaks": -1}]}""",
            """{"schema_version": 1, "daily_stats": [{"date": "2027-01-01", "active_seconds": 2147483648}]}""",
            // Cut off in the middle, as after an interrupted copy.
            """{"schema_version": 1, "daily_stats": [{"date": "2027-01-01"""",
            """{"schema_version": 1, "settings": {}} extra""",
            "[".repeat(1_000_000),
        ).forEach { assertRejected(it.toByteArray(), BackupProblem.INVALID) }

        val notUtf8 = """{"schema_version": 1, "settings": {"break_note": "?"}}""".toByteArray()
        notUtf8[notUtf8.indexOf('?'.code.toByte())] = 0xFF.toByte()
        assertRejected(notUtf8, BackupProblem.INVALID)
        assertRejected("""{"schema_version": 2, "settings": "changed"}""".toByteArray(), BackupProblem.NEWER_VERSION)
        assertRejected(ByteArray(BlinkBackup.MAX_BYTES + 1) { ' '.code.toByte() }, BackupProblem.TOO_LARGE)
    }
}
