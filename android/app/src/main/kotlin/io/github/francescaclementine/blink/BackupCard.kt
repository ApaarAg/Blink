package io.github.francescaclementine.blink

import android.content.Context
import android.net.Uri
import android.widget.Toast
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.annotation.StringRes
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import io.github.francescaclementine.blink.core.BackupException
import io.github.francescaclementine.blink.core.BackupPlan
import io.github.francescaclementine.blink.core.BackupProblem
import io.github.francescaclementine.blink.core.BackupSettings
import io.github.francescaclementine.blink.core.BlinkBackup
import io.github.francescaclementine.blink.core.BlinkRuntime
import io.github.francescaclementine.blink.core.BreakMode
import io.github.francescaclementine.blink.ui.theme.BlinkAccent
import io.github.francescaclementine.blink.ui.theme.BlinkBorderStrong
import io.github.francescaclementine.blink.ui.theme.BlinkSurface
import io.github.francescaclementine.blink.ui.theme.BlinkText
import io.github.francescaclementine.blink.ui.theme.BlinkTextMuted
import io.github.francescaclementine.blink.ui.theme.BlinkTextSubtle
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.ByteArrayOutputStream
import java.io.IOException
import java.time.LocalDate

internal class BackupActions(val export: () -> Unit, val import: () -> Unit)

private sealed interface BackupDialog {
    data class Confirm(val plan: BackupPlan) : BackupDialog
    data class Message(@param:StringRes val title: Int, val text: String?) : BackupDialog
}

@Composable
internal fun rememberBackupActions(
    currentSettings: () -> BackupSettings,
    onImported: (BackupSettings) -> Unit,
): BackupActions {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    var dialog by remember { mutableStateOf<BackupDialog?>(null) }

    val exportLauncher = rememberLauncherForActivityResult(
        ActivityResultContracts.CreateDocument("application/json"),
    ) { uri ->
        if (uri == null) return@rememberLauncherForActivityResult
        val text = BlinkBackup.serialize(
            currentSettings(),
            BlinkRuntime.currentStats(context).days(),
        )
        scope.launch {
            try {
                withContext(Dispatchers.IO) { writeBackup(context, uri, text) }
                Toast.makeText(context, R.string.backup_exported, Toast.LENGTH_SHORT).show()
            } catch (error: CancellationException) {
                throw error
            } catch (_: Exception) {
                dialog = BackupDialog.Message(R.string.backup_export_failed, null)
            }
        }
    }

    val importLauncher = rememberLauncherForActivityResult(
        ActivityResultContracts.OpenDocument(),
    ) { uri ->
        if (uri == null) return@rememberLauncherForActivityResult
        val settings = currentSettings()
        val days = BlinkRuntime.currentStats(context).days()
        scope.launch {
            dialog = try {
                val plan = withContext(Dispatchers.IO) {
                    BlinkBackup.plan(readBackup(context, uri), settings, days)
                }
                if (plan.hasChanges) {
                    BackupDialog.Confirm(plan)
                } else {
                    BackupDialog.Message(
                        R.string.backup_up_to_date,
                        context.getString(R.string.backup_up_to_date_text),
                    )
                }
            } catch (error: CancellationException) {
                throw error
            } catch (error: BackupException) {
                BackupDialog.Message(R.string.backup_rejected, describe(context, error))
            } catch (_: Exception) {
                BackupDialog.Message(R.string.backup_open_failed, null)
            }
        }
    }

    when (val shown = dialog) {
        is BackupDialog.Confirm -> ConfirmDialog(
            plan = shown.plan,
            onDismiss = { dialog = null },
            onConfirm = {
                dialog = if (BlinkRuntime.importStats(context, shown.plan.days)) {
                    onImported(shown.plan.after)
                    Toast.makeText(context, R.string.backup_imported, Toast.LENGTH_SHORT).show()
                    null
                } else {
                    BackupDialog.Message(
                        R.string.backup_save_failed,
                        context.getString(R.string.backup_save_failed_text),
                    )
                }
            },
        )
        is BackupDialog.Message -> AlertDialog(
            onDismissRequest = { dialog = null },
            title = { Text(stringResource(shown.title), fontSize = 18.sp) },
            text = shown.text?.let { text -> { Text(text) } },
            confirmButton = {
                TextButton(onClick = { dialog = null }) {
                    Text(stringResource(R.string.close), color = BlinkAccent)
                }
            },
            containerColor = BlinkSurface,
            titleContentColor = BlinkText,
            textContentColor = BlinkTextMuted,
        )
        null -> Unit
    }

    return BackupActions(
        export = { exportLauncher.launch("blink-backup-${LocalDate.now()}.json") },
        // Some file apps don't know the JSON type, so the content is checked instead.
        import = { importLauncher.launch(arrayOf("*/*")) },
    )
}

@Composable
internal fun BackupCard(actions: BackupActions) {
    BlinkCard {
        Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
            Text(
                stringResource(R.string.backup),
                fontSize = 11.sp,
                fontWeight = FontWeight.SemiBold,
                color = BlinkTextSubtle,
                letterSpacing = 0.8.sp,
            )
            Text(stringResource(R.string.backup_explanation), fontSize = 13.sp, color = BlinkTextMuted)
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(10.dp),
            ) {
                BackupButton(R.string.backup_export, actions.export, Modifier.weight(1f))
                BackupButton(R.string.backup_import, actions.import, Modifier.weight(1f))
            }
        }
    }
}

@Composable
private fun BackupButton(@StringRes label: Int, onClick: () -> Unit, modifier: Modifier) {
    OutlinedButton(
        onClick = onClick,
        shape = RoundedCornerShape(999.dp),
        border = BorderStroke(1.dp, BlinkBorderStrong),
        modifier = modifier,
    ) {
        Text(stringResource(label), color = BlinkAccent, fontSize = 13.sp)
    }
}

@Composable
private fun ConfirmDialog(plan: BackupPlan, onDismiss: () -> Unit, onConfirm: () -> Unit) {
    val changes = describeChanges(plan)
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text(stringResource(R.string.backup_confirm), fontSize = 18.sp) },
        text = {
            Column(
                modifier = Modifier.verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(4.dp),
            ) {
                Text(
                    stringResource(
                        if (changes.isEmpty()) R.string.backup_settings_same else R.string.backup_settings_change,
                    ),
                )
                changes.forEach { Text(stringResource(R.string.backup_line, it)) }
                if (plan.settingsSkipped > 0) {
                    Text(stringResource(R.string.backup_settings_skipped, plan.settingsSkipped))
                }
                Text(
                    stringResource(R.string.backup_days, plan.days.size),
                    modifier = Modifier.padTop(),
                )
                Text(stringResource(R.string.backup_line, stringResource(R.string.backup_days_added, plan.daysAdded)))
                Text(stringResource(R.string.backup_line, stringResource(R.string.backup_days_updated, plan.daysUpdated)))
                Text(stringResource(R.string.backup_merge_note), modifier = Modifier.padTop())
            }
        },
        confirmButton = {
            TextButton(onClick = onConfirm) {
                Text(stringResource(R.string.backup_confirm_action), color = BlinkAccent)
            }
        },
        dismissButton = {
            TextButton(onClick = onDismiss) {
                Text(stringResource(R.string.cancel), color = BlinkTextMuted)
            }
        },
        containerColor = BlinkSurface,
        titleContentColor = BlinkText,
        textContentColor = BlinkTextMuted,
    )
}

@Composable
private fun describeChanges(plan: BackupPlan): List<String> {
    val before = plan.before.config
    val after = plan.after.config
    return listOfNotNull(
        changeLine(
            R.string.work_interval,
            formatSecondsShort(before.workSeconds),
            formatSecondsShort(after.workSeconds),
        ),
        changeLine(
            R.string.break_duration,
            formatSecondsShort(before.breakSeconds),
            formatSecondsShort(after.breakSeconds),
        ),
        changeLine(
            R.string.snooze_duration,
            formatSecondsShort(before.snoozeSeconds),
            formatSecondsShort(after.snoozeSeconds),
        ),
        changeLine(
            R.string.reset_after_screen_off,
            formatSecondsShort(before.awayResetSeconds),
            formatSecondsShort(after.awayResetSeconds),
        ),
        changeLine(
            R.string.backup_water_goal,
            stringResource(R.string.water_total, plan.before.waterGoalMl),
            stringResource(R.string.water_total, plan.after.waterGoalMl),
        ),
        changeLine(R.string.backup_break_style, modeName(before.breakMode), modeName(after.breakMode)),
        toggleLine(R.string.break_chime_sound, before.soundEnabled, after.soundEnabled),
        toggleLine(R.string.strict_mode, before.strictMode, after.strictMode),
        toggleLine(R.string.stretch_reminder, before.stretchReminderEnabled, after.stretchReminderEnabled),
        toggleLine(R.string.rotate_break_prompts, before.rotatingPrompts, after.rotatingPrompts),
        toggleLine(R.string.start_on_boot, before.startOnBoot, after.startOnBoot),
        toggleLine(R.string.track_water, plan.before.waterEnabled, plan.after.waterEnabled),
        if (before.personalBreakNote == after.personalBreakNote) {
            null
        } else {
            stringResource(
                R.string.backup_value,
                stringResource(R.string.backup_note_label),
                after.personalBreakNote.ifEmpty { stringResource(R.string.backup_note_removed) },
            )
        },
    )
}

@Composable
private fun changeLine(@StringRes label: Int, old: String, new: String): String? =
    if (old == new) null else stringResource(R.string.backup_change, stringResource(label), old, new)

@Composable
private fun toggleLine(@StringRes label: Int, old: Boolean, new: Boolean): String? =
    if (old == new) {
        null
    } else {
        stringResource(
            R.string.backup_value,
            stringResource(label),
            stringResource(if (new) R.string.backup_on else R.string.backup_off),
        )
    }

@Composable
private fun modeName(mode: BreakMode): String = stringResource(
    when (mode) {
        BreakMode.NOTIFICATION -> R.string.notification
        BreakMode.OVERLAY -> R.string.full_screen_overlay
    },
)

private fun Modifier.padTop(): Modifier = padding(top = 8.dp)

private fun describe(context: Context, error: BackupException): String = when (error.problem) {
    BackupProblem.TOO_LARGE -> context.getString(R.string.backup_too_large)
    BackupProblem.NEWER_VERSION -> context.getString(R.string.backup_newer)
    BackupProblem.INVALID -> error.field
        ?.let { context.getString(R.string.backup_invalid_field, it) }
        ?: context.getString(R.string.backup_invalid)
}

private fun writeBackup(context: Context, uri: Uri, text: String) {
    // "t" clears an existing longer file, which plain "w" may leave behind.
    val stream = context.contentResolver.openOutputStream(uri, "wt") ?: throw IOException("No stream")
    stream.use { it.write(text.toByteArray()) }
}

/** Stops just past the limit, which is enough to reject the file. */
private fun readBackup(context: Context, uri: Uri): ByteArray {
    val stream = context.contentResolver.openInputStream(uri) ?: throw IOException("No stream")
    return stream.use { input ->
        val output = ByteArrayOutputStream()
        val buffer = ByteArray(8192)
        while (output.size() <= BlinkBackup.MAX_BYTES) {
            val count = input.read(buffer)
            if (count < 0) break
            output.write(buffer, 0, count)
        }
        output.toByteArray()
    }
}
