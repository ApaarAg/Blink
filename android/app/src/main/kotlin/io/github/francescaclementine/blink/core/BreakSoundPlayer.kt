package io.github.francescaclementine.blink.core

import android.content.Context
import android.media.AudioAttributes
import android.media.AudioManager
import android.media.Ringtone
import android.media.RingtoneManager
import android.media.ToneGenerator
import android.net.Uri
import android.os.Handler
import io.github.francescaclementine.blink.R

enum class BreakSoundResult {
    CUSTOM_RINGTONE,
    DEFAULT_BEEP,
}

interface BreakSoundBackend {
    fun playUri(uriString: String): Boolean
    fun playDefaultBeep()
}

object BreakSoundPlayer {
    fun playWithBackend(soundUri: String, backend: BreakSoundBackend): BreakSoundResult {
        if (soundUri.isNotBlank() && backend.playUri(soundUri)) {
            return BreakSoundResult.CUSTOM_RINGTONE
        }
        backend.playDefaultBeep()
        return BreakSoundResult.DEFAULT_BEEP
    }
}

class AndroidBreakSoundController(
    context: Context,
    private val handler: Handler,
) {
    private val appContext = context.applicationContext

    @Volatile
    private var activeRingtone: Ringtone? = null

    private val backend = object : BreakSoundBackend {
        override fun playUri(uriString: String): Boolean {
            return runCatching {
                stop()
                val uri = Uri.parse(uriString)
                val ringtone = RingtoneManager.getRingtone(appContext, uri) ?: return false
                ringtone.audioAttributes = AudioAttributes.Builder()
                    .setUsage(AudioAttributes.USAGE_NOTIFICATION)
                    .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
                    .build()
                activeRingtone = ringtone
                ringtone.play()
                handler.postDelayed(
                    {
                        runCatching {
                            if (activeRingtone === ringtone) {
                                ringtone.stop()
                                activeRingtone = null
                            }
                        }
                    },
                    MAX_RING_DURATION_MS,
                )
                true
            }.getOrDefault(false)
        }

        override fun playDefaultBeep() {
            runCatching {
                val tg = ToneGenerator(AudioManager.STREAM_NOTIFICATION, 45)
                tg.startTone(ToneGenerator.TONE_PROP_BEEP, 160)
                handler.postDelayed({ runCatching { tg.release() } }, 350L)
            }
        }
    }

    fun play(soundUri: String): BreakSoundResult =
        BreakSoundPlayer.playWithBackend(soundUri, backend)

    fun stop() {
        val current = activeRingtone
        activeRingtone = null
        if (current != null) {
            runCatching { current.stop() }
        }
    }

    companion object {
        private const val MAX_RING_DURATION_MS = 4000L

        fun resolveToneTitle(context: Context, soundUri: String): String {
            if (soundUri.isBlank()) return context.getString(R.string.default_chime)
            return runCatching {
                RingtoneManager.getRingtone(context, Uri.parse(soundUri))?.getTitle(context)
            }.getOrNull()?.takeIf { it.isNotBlank() } ?: context.getString(R.string.custom_tone)
        }
    }
}
