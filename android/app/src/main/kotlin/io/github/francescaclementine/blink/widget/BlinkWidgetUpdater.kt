package io.github.francescaclementine.blink.widget

import android.appwidget.AppWidgetManager
import android.content.ComponentName
import android.content.Context
import android.widget.RemoteViews
import io.github.francescaclementine.blink.MainActivity
import io.github.francescaclementine.blink.R
import io.github.francescaclementine.blink.core.BlinkPhase
import io.github.francescaclementine.blink.core.BlinkRuntime
import io.github.francescaclementine.blink.service.BlinkService

object BlinkWidgetUpdater {
    fun updateAll(context: Context) {
        val manager = AppWidgetManager.getInstance(context) ?: return
        val ids = manager.getAppWidgetIds(ComponentName(context, BlinkWidgetProvider::class.java))
        if (ids.isEmpty()) return
        val snapshot = BlinkRuntime.state.value
        val phase = snapshot.phase
        val views = RemoteViews(context.packageName, R.layout.blink_widget).apply {
            setTextViewText(R.id.widget_status, BlinkWidgetFormatters.statusLabel(phase))
            val started = phase == BlinkPhase.WORK || phase == BlinkPhase.BREAK
            if (phase == BlinkPhase.STOPPED) {
                setViewVisibility(R.id.widget_chronometer, android.view.View.GONE)
            } else {
                setViewVisibility(R.id.widget_chronometer, android.view.View.VISIBLE)
                setChronometer(R.id.widget_chronometer, snapshot.deadlineElapsedMs, null, started)
            }
            val actionText = when (phase) {
                BlinkPhase.PAUSED, BlinkPhase.AWAY -> "Resume"
                BlinkPhase.STOPPED -> "Start"
                else -> "Pause"
            }
            setTextViewText(R.id.widget_action, actionText)
            val action = when (phase) {
                BlinkPhase.PAUSED, BlinkPhase.AWAY -> BlinkService.ACTION_RESUME
                BlinkPhase.STOPPED -> BlinkService.ACTION_START
                else -> BlinkService.ACTION_PAUSE
            }
            val serviceIntent = android.content.Intent(context, BlinkService::class.java).apply { this.action = action }
            val pendingAction = if (action == BlinkService.ACTION_START) {
                android.app.PendingIntent.getForegroundService(
                    context, 1, serviceIntent,
                    android.app.PendingIntent.FLAG_UPDATE_CURRENT or android.app.PendingIntent.FLAG_IMMUTABLE,
                )
            } else {
                android.app.PendingIntent.getService(
                    context, 1, serviceIntent,
                    android.app.PendingIntent.FLAG_UPDATE_CURRENT or android.app.PendingIntent.FLAG_IMMUTABLE,
                )
            }
            setOnClickPendingIntent(R.id.widget_action, pendingAction)
            val openIntent = android.content.Intent(context, MainActivity::class.java)
            val pendingOpen = android.app.PendingIntent.getActivity(
                context, 0, openIntent,
                android.app.PendingIntent.FLAG_UPDATE_CURRENT or android.app.PendingIntent.FLAG_IMMUTABLE,
            )
            setOnClickPendingIntent(R.id.widget_root, pendingOpen)
        }
        manager.updateAppWidget(ids, views)
    }
}
