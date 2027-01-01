package io.github.francescaclementine.blink.core

import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonNull
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.addJsonObject
import kotlinx.serialization.json.buildJsonObject
import kotlinx.serialization.json.put
import kotlinx.serialization.json.putJsonArray
import kotlinx.serialization.json.putJsonObject
import java.nio.ByteBuffer
import java.time.LocalDate

data class BackupSettings(
    val config: BlinkConfig,
    val waterEnabled: Boolean,
    val waterGoalMl: Int,
)

enum class BackupProblem { TOO_LARGE, INVALID, NEWER_VERSION }

/** [field] names the key that is wrong, when one is known. */
class BackupException(val problem: BackupProblem, val field: String? = null) :
    Exception("$problem ${field.orEmpty()}")

/** What an import would change. Nothing is applied until the caller does so. */
data class BackupPlan(
    val before: BackupSettings,
    val after: BackupSettings,
    /** Values this app does not support, which keep their current setting. */
    val settingsSkipped: Int,
    val days: List<DailyStats>,
    val daysAdded: Int,
    val daysUpdated: Int,
) {
    val hasChanges: Boolean get() = before != after || daysAdded > 0 || daysUpdated > 0
}

/** Reads and writes the format described in docs/backup-format.md. */
object BlinkBackup {
    const val SCHEMA_VERSION = 1
    const val MAX_BYTES = 2 * 1024 * 1024
    private const val MAX_NESTING = 32

    private val json = Json { prettyPrint = true }
    private val wholeNumber = Regex("-?(0|[1-9][0-9]*)")
    private val calendarDate = Regex("[0-9]{4}-[0-9]{2}-[0-9]{2}")

    fun serialize(settings: BackupSettings, days: List<DailyStats>): String {
        val config = settings.config
        val root = buildJsonObject {
            put("schema_version", SCHEMA_VERSION)
            putJsonObject("settings") {
                put("work_seconds", config.workSeconds)
                put("break_seconds", config.breakSeconds)
                put("snooze_seconds", config.snoozeSeconds)
                put("away_reset_seconds", config.awayResetSeconds)
                put("break_mode", config.breakMode.name.lowercase())
                put("sound_enabled", config.soundEnabled)
                put("strict_mode", config.strictMode)
                put("stretch_reminder_enabled", config.stretchReminderEnabled)
                put("rotating_prompts", config.rotatingPrompts)
                put("start_automatically", config.startOnBoot)
                put("water_enabled", settings.waterEnabled)
                put("water_goal_ml", settings.waterGoalMl)
                put("break_note", config.personalBreakNote)
            }
            putJsonArray("daily_stats") {
                days.forEach { day ->
                    addJsonObject {
                        put("date", day.date.toString())
                        put("completed_breaks", day.completedBreaks)
                        put("skipped_breaks", day.skippedBreaks)
                        put("snoozed_breaks", day.snoozedBreaks)
                        put("active_seconds", day.activeSeconds.coerceAtMost(Int.MAX_VALUE.toLong()))
                    }
                }
            }
        }
        return json.encodeToString(JsonObject.serializer(), root)
    }

    /** Checks the whole file first. Throws [BackupException] if anything is wrong. */
    fun plan(data: ByteArray, current: BackupSettings, currentDays: List<DailyStats>): BackupPlan {
        val root = parse(data)
        val version = root.wholeNumber("schema_version") ?: invalid("schema_version")
        if (version < 1) invalid("schema_version")
        if (version > SCHEMA_VERSION) throw BackupException(BackupProblem.NEWER_VERSION)
        if ("settings" !in root && "daily_stats" !in root) invalid()

        var skipped = 0
        val after = root["settings"]?.let { element ->
            val settings = element as? JsonObject ?: invalid("settings")
            readSettings(settings, current) { skipped++ }
        } ?: current

        val fromFile = BlinkStatsModel()
        root["daily_stats"]?.let { element ->
            val entries = element as? JsonArray ?: invalid("daily_stats")
            fromFile.merge(entries.map(::readDay))
        }
        val days = fromFile.days()
        val currentByDate = currentDays.associateBy { it.date }
        return BackupPlan(
            before = current,
            after = after,
            settingsSkipped = skipped,
            days = days,
            daysAdded = days.count { it.date !in currentByDate },
            daysUpdated = days.count { day ->
                currentByDate[day.date]?.let { it.mergedWith(day) != it } ?: false
            },
        )
    }

    private fun parse(data: ByteArray): JsonObject {
        if (data.size > MAX_BYTES) throw BackupException(BackupProblem.TOO_LARGE)
        val element = try {
            val text = Charsets.UTF_8.newDecoder().decode(ByteBuffer.wrap(data)).toString()
            if (!nestingIsSafe(text)) invalid()
            json.parseToJsonElement(text)
        } catch (error: BackupException) {
            throw error
        } catch (_: Exception) {
            invalid()
        }
        return element as? JsonObject ?: invalid()
    }

    private fun nestingIsSafe(text: String): Boolean {
        var depth = 0
        var inString = false
        var escaped = false
        for (c in text) {
            when {
                escaped -> escaped = false
                inString -> if (c == '\\') escaped = true else if (c == '"') inString = false
                c == '"' -> inString = true
                c == '{' || c == '[' -> if (++depth > MAX_NESTING) return false
                c == '}' || c == ']' -> depth--
            }
        }
        return true
    }

    private fun readSettings(
        source: JsonObject,
        current: BackupSettings,
        onSkipped: () -> Unit,
    ): BackupSettings {
        fun number(key: String, currentValue: Int, limits: IntRange): Int {
            val value = source.wholeNumber(key) ?: return currentValue
            if (value in limits.first.toLong()..limits.last.toLong()) return value.toInt()
            onSkipped()
            return currentValue
        }
        fun flag(key: String, currentValue: Boolean): Boolean = when (val value = source[key]) {
            null -> currentValue
            JsonPrimitive(true) -> true
            JsonPrimitive(false) -> false
            else -> invalid(key)
        }

        val config = current.config
        val mode = source.text("break_mode")?.let { name ->
            BreakMode.entries.firstOrNull { it.name.lowercase() == name }.also { if (it == null) onSkipped() }
        }
        return BackupSettings(
            config = config.copy(
                workSeconds = number(
                    "work_seconds", config.workSeconds,
                    BlinkConfig.MIN_WORK_SECONDS..BlinkConfig.MAX_WORK_SECONDS,
                ),
                breakSeconds = number(
                    "break_seconds", config.breakSeconds,
                    BlinkConfig.MIN_BREAK_SECONDS..BlinkConfig.MAX_BREAK_SECONDS,
                ),
                snoozeSeconds = number(
                    "snooze_seconds", config.snoozeSeconds,
                    BlinkConfig.MIN_SNOOZE_SECONDS..BlinkConfig.MAX_SNOOZE_SECONDS,
                ),
                awayResetSeconds = number(
                    "away_reset_seconds", config.awayResetSeconds,
                    BlinkConfig.MIN_AWAY_RESET_SECONDS..BlinkConfig.MAX_AWAY_RESET_SECONDS,
                ),
                breakMode = mode ?: config.breakMode,
                soundEnabled = flag("sound_enabled", config.soundEnabled),
                strictMode = flag("strict_mode", config.strictMode),
                stretchReminderEnabled = flag("stretch_reminder_enabled", config.stretchReminderEnabled),
                rotatingPrompts = flag("rotating_prompts", config.rotatingPrompts),
                startOnBoot = flag("start_automatically", config.startOnBoot),
                personalBreakNote = source.text("break_note") ?: config.personalBreakNote,
            ).sanitized(),
            waterEnabled = flag("water_enabled", current.waterEnabled),
            waterGoalMl = number(
                "water_goal_ml", current.waterGoalMl,
                HydrationDefaults.MIN_GOAL_ML..HydrationDefaults.MAX_GOAL_ML,
            ),
        )
    }

    private fun readDay(element: JsonElement): DailyStats {
        val entry = element as? JsonObject ?: invalid("daily_stats")
        val date = entry.text("date")
            ?.takeIf(calendarDate::matches)
            ?.let { runCatching { LocalDate.parse(it) }.getOrNull() }
            ?: invalid("date")
        fun count(key: String): Int {
            val value = entry.wholeNumber(key) ?: return 0
            if (value !in 0L..Int.MAX_VALUE.toLong()) invalid(key)
            return value.toInt()
        }
        return DailyStats(
            date = date,
            completedBreaks = count("completed_breaks"),
            skippedBreaks = count("skipped_breaks"),
            snoozedBreaks = count("snoozed_breaks"),
            activeSeconds = count("active_seconds").toLong(),
        )
    }

    /** Null means the key is missing. A wrong type rejects the file. */
    private fun JsonObject.wholeNumber(key: String): Long? {
        val element = this[key] ?: return null
        val value = element as? JsonPrimitive ?: invalid(key)
        if (value.isString || !wholeNumber.matches(value.content)) invalid(key)
        return value.content.toLongOrNull() ?: invalid(key)
    }

    private fun JsonObject.text(key: String): String? {
        val element = this[key] ?: return null
        val value = element as? JsonPrimitive ?: invalid(key)
        if (value is JsonNull || !value.isString) invalid(key)
        return value.content
    }

    private fun invalid(field: String? = null): Nothing =
        throw BackupException(BackupProblem.INVALID, field)
}
