package io.github.francescaclementine.blink.service

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.pm.ServiceInfo
import android.os.Build
import android.os.Handler
import android.os.IBinder
import android.os.Looper
import android.os.PowerManager
import android.os.SystemClock
import android.provider.Settings
import androidx.core.app.NotificationCompat
import androidx.core.content.ContextCompat
import io.github.francescaclementine.blink.BreakActivity
import io.github.francescaclementine.blink.MainActivity
import io.github.francescaclementine.blink.R
import io.github.francescaclementine.blink.core.AndroidBreakSoundController
import io.github.francescaclementine.blink.core.BlinkConfig
import io.github.francescaclementine.blink.core.BlinkConfigStore
import io.github.francescaclementine.blink.core.BlinkEvent
import io.github.francescaclementine.blink.core.BlinkPhase
import io.github.francescaclementine.blink.core.BlinkRuntime
import io.github.francescaclementine.blink.core.BlinkStatsModel
import io.github.francescaclementine.blink.core.BlinkStatsStore
import io.github.francescaclementine.blink.widget.BlinkWidgetUpdater
import io.github.francescaclementine.blink.core.BlinkTimer
import io.github.francescaclementine.blink.core.FocusSession
import io.github.francescaclementine.blink.core.FocusSessionEvent
import io.github.francescaclementine.blink.core.FocusSessionState
import io.github.francescaclementine.blink.core.BreakMode
import io.github.francescaclementine.blink.core.HydrationReminder
import io.github.francescaclementine.blink.core.HydrationStore
import java.time.LocalDate

class BlinkService : Service() {
    private val handler = Handler(Looper.getMainLooper())
    private lateinit var nm: NotificationManager
    private lateinit var configStore: BlinkConfigStore
    private lateinit var statsStore: BlinkStatsStore
    private lateinit var config: BlinkConfig
    private lateinit var stats: BlinkStatsModel
    private lateinit var timer: BlinkTimer
    private val focusSession = FocusSession()
    private lateinit var overlay: BlinkOverlayController
    private lateinit var soundController: AndroidBreakSoundController

    private var lastStatsSaveMs = 0L
    private var receiverRegistered = false
    private var breakPromptIndex = 0
    private var currentBreakPrompt = ""
    private var focusCyclePaused = false
    private var focusPausedByScreen = false
    private var focusRestActive = false

    private val screenReceiver = object : BroadcastReceiver() {
        override fun onReceive(context: Context, intent: Intent) {
            val now = SystemClock.elapsedRealtime()
            when (intent.action) {
                Intent.ACTION_SCREEN_OFF -> {
                    handler.removeCallbacks(tickRunnable)
                    overlay.dismiss()
                    dismissBreakNotification()
                    timer.onScreenOff(now)
                    if (focusSession.state == FocusSessionState.RUNNING) {
                        focusPausedByScreen = focusSession.pause(now)
                    }
                    if (focusRestActive) focusRestActive = false
                    statsStore.save(stats)
                    publishAndNotify(now)
                }
                Intent.ACTION_SCREEN_ON -> {
                    timer.onScreenOn(now)
                    if (focusPausedByScreen) {
                        focusSession.resume(now)
                        focusPausedByScreen = false
                    }
                    publishAndNotify(now)
                    scheduleNextTick(now)
                }
            }
        }
    }

    private val tickRunnable = Runnable { onTick() }
    private val waterReminder = HydrationReminder()

    override fun onCreate() {
        super.onCreate()
        nm = getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
        configStore = BlinkConfigStore(this)
        statsStore = BlinkStatsStore(this)
        config = configStore.load()
        currentBreakPrompt = resources.getStringArray(R.array.break_prompts).first()
        stats = statsStore.load()
        timer = BlinkTimer(
            workSeconds = config.workSeconds,
            breakSeconds = config.breakSeconds,
            snoozeSeconds = config.snoozeSeconds,
            awayResetSeconds = config.awayResetSeconds,
            stretchReminderEnabled = config.stretchReminderEnabled,
        )
        overlay = BlinkOverlayController(
            context = this,
            onSkip = { handleSkip() },
            onSnooze = { handleSnooze() },
        )
        soundController = AndroidBreakSoundController(this, handler)
        createChannels()

        val filter = IntentFilter().apply {
            addAction(Intent.ACTION_SCREEN_OFF)
            addAction(Intent.ACTION_SCREEN_ON)
        }
        ContextCompat.registerReceiver(
            this,
            screenReceiver,
            filter,
            ContextCompat.RECEIVER_NOT_EXPORTED,
        )
        receiverRegistered = true
        BlinkRuntime.ensureLoaded(this)
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        val now = SystemClock.elapsedRealtime()
        when (intent?.action) {
            ACTION_START -> {
                config = configStore.load()
                timer.updateDurations(
                    config.workSeconds,
                    config.breakSeconds,
                    config.snoozeSeconds,
                    config.awayResetSeconds,
                    config.stretchReminderEnabled,
                    now,
                )
                if (timer.phase == BlinkPhase.STOPPED) {
                    timer.start(now)
                    val pm = getSystemService(Context.POWER_SERVICE) as PowerManager
                    if (!pm.isInteractive) {
                        timer.onScreenOff(now)
                    }
                }
                publishAndNotify(now)
                scheduleNextTick(now)
            }
            ACTION_START_FOCUS -> startFocusSession(intent, now)
            ACTION_PAUSE_FOCUS -> {
                focusSession.pause(now)
                publishAndNotify(now)
                scheduleNextTick(now)
            }
            ACTION_RESUME_FOCUS -> {
                focusSession.resume(now)
                publishAndNotify(now)
                scheduleNextTick(now)
            }
            ACTION_STOP_FOCUS -> stopFocusSession(now)
            ACTION_STOP -> {
                handler.removeCallbacks(tickRunnable)
                overlay.dismiss()
                dismissBreakNotification()
                dismissWarningNotification()
                focusSession.stop()
                focusRestActive = false
                focusCyclePaused = false
                timer.stop()
                statsStore.save(stats)
                BlinkRuntime.publish(timer, config, stats, now)
                runCatching { BlinkWidgetUpdater.updateAll(this) }
                stopForeground(STOP_FOREGROUND_REMOVE)
                stopSelf()
                return START_NOT_STICKY
            }
            ACTION_PAUSE -> {
                overlay.dismiss()
                dismissBreakNotification()
                dismissWarningNotification()
                timer.pause(now)
                publishAndNotify(now)
                scheduleNextTick(now)
            }
            ACTION_PAUSE_30M -> {
                overlay.dismiss()
                dismissBreakNotification()
                dismissWarningNotification()
                timer.pause(now, 30 * 60)
                publishAndNotify(now)
                scheduleNextTick(now)
            }
            ACTION_PAUSE_1H -> {
                overlay.dismiss()
                dismissBreakNotification()
                dismissWarningNotification()
                timer.pause(now, 60 * 60)
                publishAndNotify(now)
                scheduleNextTick(now)
            }
            ACTION_RESUME -> {
                timer.resume(now)
                publishAndNotify(now)
                scheduleNextTick(now)
            }
            ACTION_BREAK_NOW -> {
                dismissWarningNotification()
                timer.breakNow(now)
                advanceBreakPrompt()
                enterForeground(buildStatusNotification(now))
                presentBreak(now)
                publishAndNotify(now)
                scheduleNextTick(now)
            }
            ACTION_SKIP -> handleSkip()
            ACTION_SNOOZE -> handleSnooze()
            ACTION_RELOAD_CONFIG -> {
                config = configStore.load()
                timer.updateDurations(
                    config.workSeconds,
                    config.breakSeconds,
                    config.snoozeSeconds,
                    config.awayResetSeconds,
                    config.stretchReminderEnabled,
                    now,
                )
                publishAndNotify(now)
                if (timer.phase != BlinkPhase.STOPPED) {
                    scheduleNextTick(now)
                }
            }
            else -> {
                if (timer.phase == BlinkPhase.STOPPED) {
                    timer.start(now)
                }
                enterForeground(buildStatusNotification(now))
                publishAndNotify(now)
                scheduleNextTick(now)
            }
        }
        return START_STICKY
    }

    private fun startFocusSession(intent: Intent, now: Long) {
        enterForeground(buildStatusNotification(now))
        val durationSeconds = intent.getIntExtra(EXTRA_FOCUS_SECONDS, 0)
        val breakSeconds = intent.getIntExtra(EXTRA_FOCUS_BREAK_SECONDS, 0)
        if (focusSession.state != FocusSessionState.STOPPED || focusRestActive ||
            (timer.phase != BlinkPhase.STOPPED && timer.phase != BlinkPhase.WORK) ||
            !focusSession.start(durationSeconds, breakSeconds, now)
        ) {
            if (timer.phase == BlinkPhase.STOPPED &&
                focusSession.state == FocusSessionState.STOPPED &&
                !focusRestActive
            ) {
                stopForeground(STOP_FOREGROUND_REMOVE)
                stopSelf()
            } else {
                publishAndNotify(now)
                scheduleNextTick(now)
            }
            return
        }

        focusCyclePaused = timer.phase == BlinkPhase.WORK
        if (focusCyclePaused) {
            timer.pause(now)
        }
        dismissWarningNotification()
        enterForeground(buildStatusNotification(now))
        publishAndNotify(now)
        scheduleNextTick(now)
    }

    private fun stopFocusSession(now: Long) {
        if (!focusSession.stop()) return
        if (focusCyclePaused) {
            timer.resume(now)
            val powerManager = getSystemService(Context.POWER_SERVICE) as PowerManager
            if (!powerManager.isInteractive) {
                timer.onScreenOff(now)
            }
            focusCyclePaused = false
        } else if (timer.phase == BlinkPhase.STOPPED) {
            focusPausedByScreen = false
            publishAndNotify(now)
            stopForeground(STOP_FOREGROUND_REMOVE)
            stopSelf()
            return
        }
        focusPausedByScreen = false
        publishAndNotify(now)
        scheduleNextTick(now)
    }

    private fun handleSkip() {
        val now = SystemClock.elapsedRealtime()
        overlay.dismiss()
        dismissBreakNotification()
        dismissWarningNotification()
        if (timer.phase == BlinkPhase.BREAK && !focusRestActive) {
            stats.recordSkipped(LocalDate.now())
            statsStore.save(stats)
        }
        focusRestActive = false
        focusCyclePaused = false
        timer.skip(now)
        publishAndNotify(now)
        scheduleNextTick(now)
    }

    private fun handleSnooze() {
        val now = SystemClock.elapsedRealtime()
        overlay.dismiss()
        dismissBreakNotification()
        dismissWarningNotification()
        if (timer.phase == BlinkPhase.BREAK && !focusRestActive) {
            stats.recordSnoozed(LocalDate.now())
            statsStore.save(stats)
        }
        focusRestActive = false
        focusCyclePaused = false
        timer.snooze(now)
        publishAndNotify(now)
        scheduleNextTick(now)
    }

    private fun onTick() {
        val now = SystemClock.elapsedRealtime()
        if (focusSession.tick(now) == FocusSessionEvent.COMPLETED) {
            if (focusCyclePaused) {
                timer.resume(now)
                focusCyclePaused = false
            }
            focusRestActive = true
            currentBreakPrompt = getString(R.string.focus_break_prompt)
            dismissWarningNotification()
            timer.breakNow(now, focusSession.restorativeBreakMs)
            presentBreak(now)
        }
        val result = timer.tick(now)
        val water = HydrationStore(this).load(LocalDate.now())
        if (waterReminder.onActive(result.activeDeltaMs, water)) postWaterNotification()
        if (result.activeDeltaMs > 0L) {
            stats.addActiveMs(LocalDate.now(), result.activeDeltaMs)
            if (now - lastStatsSaveMs >= 60_000L) {
                statsStore.save(stats)
                lastStatsSaveMs = now
            }
        }

        for (event in result.events) {
            when (event) {
                BlinkEvent.WARN_PRE_BREAK -> postWarningNotification()
                BlinkEvent.START_BREAK -> {
                    dismissWarningNotification()
                    advanceBreakPrompt()
                    presentBreak(now)
                }
                BlinkEvent.BREAK_COMPLETED -> {
                    overlay.dismiss()
                    dismissBreakNotification()
                    if (focusRestActive) {
                        focusRestActive = false
                        currentBreakPrompt = resources.getStringArray(R.array.break_prompts).first()
                    } else {
                        stats.recordCompleted(LocalDate.now())
                        statsStore.save(stats)
                        playChimeIfEnabled()
                    }
                }
                BlinkEvent.STRETCH_REMINDER -> postStretchNotification()
            }
        }

        publishAndNotify(now)
        scheduleNextTick(now)
    }

    private fun scheduleNextTick(now: Long) {
        handler.removeCallbacks(tickRunnable)
        if (focusSession.state == FocusSessionState.RUNNING) {
            handler.postDelayed(tickRunnable, 1000L)
            return
        }
        val delayMs = when (timer.phase) {
            BlinkPhase.STOPPED, BlinkPhase.AWAY -> return
            BlinkPhase.BREAK -> 1000L
            BlinkPhase.WORK -> {
                val rem = timer.remainingMs(now)
                when {
                    rem <= 15_000L -> 1000L
                    rem <= 60_000L -> ((rem - 10_000L).coerceIn(1000L, 5000L))
                    else -> 10_000L
                }
            }
            BlinkPhase.PAUSED -> {
                val timed = timer.timedPauseRemainingSeconds(now)
                if (timed <= 0L) return
                (timed * 1000L).coerceAtMost(30_000L)
            }
        }
        handler.postDelayed(tickRunnable, delayMs)
    }

    private fun advanceBreakPrompt() {
        val prompts = resources.getStringArray(R.array.break_prompts)
        currentBreakPrompt = if (!config.rotatingPrompts || prompts.isEmpty()) {
            prompts.firstOrNull().orEmpty()
        } else {
            prompts[breakPromptIndex.mod(prompts.size)]
        }
        if (config.rotatingPrompts) {
            breakPromptIndex++
        }
    }

    private fun presentBreak(now: Long) {
        playChimeIfEnabled()
        val remMs = timer.remainingMs(now)
        val useOverlay = config.breakMode == BreakMode.OVERLAY && Settings.canDrawOverlays(this)
        if (useOverlay) {
            overlay.show(
                config,
                remMs,
                if (timer.movementBreakActive) movementCue(120000L - remMs) else currentBreakPrompt,
                restorative = focusRestActive,
                totalDurationMs = timer.phaseDurationMs,
            )
        } else {
            postBreakNotification()
            if (config.breakMode == BreakMode.OVERLAY) {
                runCatching {
                    startActivity(
                        Intent(this, BreakActivity::class.java).apply {
                            flags = Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_CLEAR_TOP
                        },
                    )
                }
            }
        }
    }

    private fun movementCue(elapsedMs: Long): String {
        val cues = resources.getStringArray(R.array.movement_cues)
        val cue = cues[((elapsedMs / 30_000L).toInt()).coerceIn(0, cues.lastIndex)]
        return "$cue ${getString(R.string.movement_safety_text)}"
    }

    private fun playChimeIfEnabled() {
        if (!config.soundEnabled) return
        soundController.play(config.soundUri)
    }

    private fun enterForeground(notification: Notification) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.UPSIDE_DOWN_CAKE) {
            startForeground(
                NOTIF_STATUS_ID,
                notification,
                ServiceInfo.FOREGROUND_SERVICE_TYPE_SPECIAL_USE,
            )
        } else {
            startForeground(NOTIF_STATUS_ID, notification)
        }
    }

    private fun publishAndNotify(now: Long) {
        BlinkRuntime.publish(
            timer,
            config,
            stats,
            now,
            currentBreakPrompt,
            focusSession,
            focusRestActive,
        )
        runCatching { BlinkWidgetUpdater.updateAll(this) }
        if (timer.phase != BlinkPhase.STOPPED || focusSession.state != FocusSessionState.STOPPED) {
            runCatching { nm.notify(NOTIF_STATUS_ID, buildStatusNotification(now)) }
        }
    }

    private fun buildStatusNotification(now: Long): Notification {
        val focusRunning = focusSession.state == FocusSessionState.RUNNING
        val rem = if (focusRunning) focusSession.remainingSeconds(now) else timer.remainingSeconds(now)
        val (title, text) = if (focusRunning) {
            "${getString(R.string.focus_session)} · ${BlinkTimer.formatRemaining(rem)}" to
                getString(R.string.focus_remaining, BlinkTimer.formatRemaining(rem))
        } else if (focusSession.state == FocusSessionState.PAUSED) {
            "${getString(R.string.focus_session)} · ${getString(R.string.focus_paused)}" to
                getString(R.string.focus_remaining, BlinkTimer.formatRemaining(focusSession.remainingSeconds(now)))
        } else when (timer.phase) {
            BlinkPhase.WORK -> "${getString(R.string.app_name)} · ${BlinkTimer.formatRemaining(rem)}" to getString(R.string.next_eye_break_in, BlinkTimer.formatRemaining(rem))
            BlinkPhase.BREAK -> if (focusRestActive) {
                getString(R.string.focus_restorative_break) to getString(R.string.focus_break_prompt)
            } else {
                getString(R.string.notification_break_countdown, rem.toInt()) to getString(R.string.look_20_feet_and_blink)
            }
            BlinkPhase.PAUSED -> {
                val timed = timer.timedPauseRemainingSeconds(now)
                if (timed > 0L) {
                    "${getString(R.string.app_name)} · ${getString(R.string.status_paused)}" to getString(R.string.resumes_in, BlinkTimer.formatRemaining(timed))
                } else {
                    "${getString(R.string.app_name)} · ${getString(R.string.status_paused)}" to getString(R.string.tap_resume_when_ready)
                }
            }
            BlinkPhase.AWAY -> "${getString(R.string.app_name)} · ${getString(R.string.status_away)}" to getString(R.string.paused_screen_off)
            BlinkPhase.STOPPED -> getString(R.string.app_name) to getString(R.string.stopped)
        }

        val openIntent = PendingIntent.getActivity(
            this,
            10,
            Intent(this, MainActivity::class.java),
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE,
        )

        val builder = NotificationCompat.Builder(this, CHANNEL_STATUS)
            .setSmallIcon(R.drawable.ic_stat_blink)
            .setContentTitle(title)
            .setContentText(text)
            .setContentIntent(openIntent)
            .setOngoing(true)
            .setOnlyAlertOnce(true)
            .setSilent(true)
            .setPriority(NotificationCompat.PRIORITY_LOW)
            .setCategory(NotificationCompat.CATEGORY_SERVICE)

        if (focusRunning) {
            builder.addAction(0, getString(R.string.pause), servicePendingIntent(ACTION_PAUSE_FOCUS, 31))
            builder.addAction(0, getString(R.string.stop_focus), servicePendingIntent(ACTION_STOP_FOCUS, 32))
        } else if (focusSession.state == FocusSessionState.PAUSED) {
            builder.addAction(0, getString(R.string.resume), servicePendingIntent(ACTION_RESUME_FOCUS, 33))
            builder.addAction(0, getString(R.string.stop_focus), servicePendingIntent(ACTION_STOP_FOCUS, 34))
        } else if (timer.phase == BlinkPhase.PAUSED) {
            builder.addAction(0, getString(R.string.resume), servicePendingIntent(ACTION_RESUME, 11))
        } else if (timer.phase == BlinkPhase.WORK) {
            builder.addAction(0, getString(R.string.pause), servicePendingIntent(ACTION_PAUSE, 12))
            builder.addAction(0, getString(R.string.break_now), servicePendingIntent(ACTION_BREAK_NOW, 13))
        }
        if (!focusRunning && focusSession.state != FocusSessionState.PAUSED) {
            builder.addAction(0, getString(R.string.stop), servicePendingIntent(ACTION_STOP, 14))
        }
        return builder.build()
    }

    private fun postWarningNotification() {
        val notif = NotificationCompat.Builder(this, CHANNEL_ALERTS)
            .setSmallIcon(R.drawable.ic_stat_blink)
            .setContentTitle(getString(R.string.eye_break_in_10_seconds))
            .setContentText(getString(R.string.look_far_away_soon))
            .setAutoCancel(true)
            .setTimeoutAfter(10_000L)
            .setPriority(NotificationCompat.PRIORITY_DEFAULT)
            .build()
        runCatching { nm.notify(NOTIF_WARNING_ID, notif) }
    }
    private fun postWaterNotification() {
        val intent = Intent(this, MainActivity::class.java)
            .addFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP)
        val open = PendingIntent.getActivity(
            this, 4004, intent, PendingIntent.FLAG_IMMUTABLE,
        )
        val notif = NotificationCompat.Builder(this, CHANNEL_ALERTS)
            .setSmallIcon(R.drawable.ic_stat_blink)
            .setContentTitle(getString(R.string.water_reminder_title))
            .setContentText(getString(R.string.water_reminder_text))
            .setContentIntent(open)
            .setAutoCancel(true)
            .build()
        runCatching { nm.notify(4004, notif) }
    }
    private fun postStretchNotification() {
        val notif = NotificationCompat.Builder(this, CHANNEL_ALERTS)
            .setSmallIcon(R.drawable.ic_stat_blink)
            .setContentTitle(getString(R.string.time_to_stretch))
            .setContentText(getString(R.string.stretch_notification))
            .setAutoCancel(true)
            .setPriority(NotificationCompat.PRIORITY_DEFAULT)
            .build()
        runCatching { nm.notify(NOTIF_STRETCH_ID, notif) }
    }

    private fun postBreakNotification() {
        val breakIntent = PendingIntent.getActivity(
            this,
            20,
            Intent(this, BreakActivity::class.java).apply {
                flags = Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_CLEAR_TOP
            },
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE,
        )

        val builder = NotificationCompat.Builder(this, CHANNEL_BREAK)
            .setSmallIcon(R.drawable.ic_stat_blink)
            .setContentTitle(
                getString(if (focusRestActive) R.string.focus_restorative_break else R.string.time_for_eye_break),
            )
            .setContentText(
                if (focusRestActive) {
                    getString(R.string.focus_break_prompt)
                } else {
                    getString(R.string.break_notification_text, config.breakSeconds)
                },
            )
            .setContentIntent(breakIntent)
            .setFullScreenIntent(breakIntent, true)
            .setPriority(NotificationCompat.PRIORITY_HIGH)
            .setCategory(NotificationCompat.CATEGORY_ALARM)
            .setOngoing(true)
            .setAutoCancel(false)
            .addAction(0, getString(R.string.snooze), servicePendingIntent(ACTION_SNOOZE, 21))

        if (!config.strictMode) {
            builder.addAction(0, getString(R.string.skip), servicePendingIntent(ACTION_SKIP, 22))
        }
        runCatching { nm.notify(NOTIF_BREAK_ID, builder.build()) }
    }

    private fun dismissBreakNotification() {
        nm.cancel(NOTIF_BREAK_ID)
    }

    private fun dismissWarningNotification() {
        nm.cancel(NOTIF_WARNING_ID)
    }

    private fun servicePendingIntent(action: String, requestCode: Int): PendingIntent {
        val intent = Intent(this, BlinkService::class.java).apply { this.action = action }
        return PendingIntent.getService(
            this,
            requestCode,
            intent,
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE,
        )
    }

    private fun createChannels() {
        nm.createNotificationChannel(
            NotificationChannel(CHANNEL_STATUS, getString(R.string.channel_timer_status), NotificationManager.IMPORTANCE_LOW).apply {
                description = getString(R.string.channel_timer_status_description)
                setShowBadge(false)
            },
        )
        nm.createNotificationChannel(
            NotificationChannel(CHANNEL_BREAK, getString(R.string.channel_eye_breaks), NotificationManager.IMPORTANCE_HIGH).apply {
                description = getString(R.string.channel_eye_breaks_description)
                setSound(null, null)
            },
        )
        nm.createNotificationChannel(
            NotificationChannel(CHANNEL_ALERTS, getString(R.string.channel_alerts), NotificationManager.IMPORTANCE_DEFAULT).apply {
                description = getString(R.string.channel_alerts_description)
            },
        )
    }

    override fun onDestroy() {
        handler.removeCallbacks(tickRunnable)
        soundController.stop()
        overlay.dismiss()
        if (receiverRegistered) {
            runCatching { unregisterReceiver(screenReceiver) }
            receiverRegistered = false
        }
        statsStore.save(stats)
        super.onDestroy()
    }

    override fun onBind(intent: Intent?): IBinder? = null

    companion object {
        const val ACTION_START = "io.github.francescaclementine.blink.START"
        const val ACTION_STOP = "io.github.francescaclementine.blink.STOP"
        const val ACTION_PAUSE = "io.github.francescaclementine.blink.PAUSE"
        const val ACTION_PAUSE_30M = "io.github.francescaclementine.blink.PAUSE_30M"
        const val ACTION_PAUSE_1H = "io.github.francescaclementine.blink.PAUSE_1H"
        const val ACTION_RESUME = "io.github.francescaclementine.blink.RESUME"
        const val ACTION_BREAK_NOW = "io.github.francescaclementine.blink.BREAK_NOW"
        const val ACTION_SKIP = "io.github.francescaclementine.blink.SKIP"
        const val ACTION_SNOOZE = "io.github.francescaclementine.blink.SNOOZE"
        const val ACTION_RELOAD_CONFIG = "io.github.francescaclementine.blink.RELOAD_CONFIG"
        const val ACTION_START_FOCUS = "io.github.francescaclementine.blink.START_FOCUS"
        const val ACTION_PAUSE_FOCUS = "io.github.francescaclementine.blink.PAUSE_FOCUS"
        const val ACTION_RESUME_FOCUS = "io.github.francescaclementine.blink.RESUME_FOCUS"
        const val ACTION_STOP_FOCUS = "io.github.francescaclementine.blink.STOP_FOCUS"
        const val EXTRA_FOCUS_SECONDS = "io.github.francescaclementine.blink.FOCUS_SECONDS"
        const val EXTRA_FOCUS_BREAK_SECONDS = "io.github.francescaclementine.blink.FOCUS_BREAK_SECONDS"

        private const val CHANNEL_STATUS = "blink_status"
        private const val CHANNEL_BREAK = "blink_break"
        private const val CHANNEL_ALERTS = "blink_alerts"

        private const val NOTIF_STATUS_ID = 1001
        private const val NOTIF_BREAK_ID = 1002
        private const val NOTIF_WARNING_ID = 1003
        private const val NOTIF_STRETCH_ID = 1004

        fun sendAction(context: Context, action: String) {
            val intent = Intent(context, BlinkService::class.java).apply { this.action = action }
            if (action == ACTION_START || action == ACTION_BREAK_NOW || action == ACTION_START_FOCUS) {
                ContextCompat.startForegroundService(context, intent)
            } else {
                context.startService(intent)
            }
        }

        fun sendFocusAction(context: Context, durationSeconds: Int, breakSeconds: Int) {
            val intent = Intent(context, BlinkService::class.java).apply {
                action = ACTION_START_FOCUS
                putExtra(EXTRA_FOCUS_SECONDS, durationSeconds)
                putExtra(EXTRA_FOCUS_BREAK_SECONDS, breakSeconds)
            }
            ContextCompat.startForegroundService(context, intent)
        }
    }
}