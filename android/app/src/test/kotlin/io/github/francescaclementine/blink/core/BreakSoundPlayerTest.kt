package io.github.francescaclementine.blink.core

import org.junit.Assert.assertEquals
import org.junit.Test

class BreakSoundPlayerTest {
    private class FakeBackend(
        private val uriPlayable: Boolean = true,
    ) : BreakSoundBackend {
        var uriCalls = 0
        var lastUri: String? = null
        var defaultBeepCalls = 0

        override fun playUri(uriString: String): Boolean {
            uriCalls++
            lastUri = uriString
            return uriPlayable
        }

        override fun playDefaultBeep() {
            defaultBeepCalls++
        }
    }

    @Test
    fun blankOrEmptySoundUriUsesDefaultBeep() {
        for (uri in listOf("", "   ", "\t")) {
            val backend = FakeBackend(uriPlayable = true)
            val result = BreakSoundPlayer.playWithBackend(uri, backend)
            assertEquals(BreakSoundResult.DEFAULT_BEEP, result)
            assertEquals(0, backend.uriCalls)
            assertEquals(1, backend.defaultBeepCalls)
        }
    }

    @Test
    fun validCustomSoundUriPlaysCustomRingtone() {
        val backend = FakeBackend(uriPlayable = true)
        val uri = "content://media/internal/audio/media/42"
        val result = BreakSoundPlayer.playWithBackend(uri, backend)
        assertEquals(BreakSoundResult.CUSTOM_RINGTONE, result)
        assertEquals(1, backend.uriCalls)
        assertEquals(uri, backend.lastUri)
        assertEquals(0, backend.defaultBeepCalls)
    }

    @Test
    fun missingOrUnreadableCustomUriFallsBackToDefaultBeep() {
        val backend = FakeBackend(uriPlayable = false)
        val uri = "content://media/external/audio/media/missing"
        val result = BreakSoundPlayer.playWithBackend(uri, backend)
        assertEquals(BreakSoundResult.DEFAULT_BEEP, result)
        assertEquals(1, backend.uriCalls)
        assertEquals(1, backend.defaultBeepCalls)
    }

    @Test
    fun configSanitizesWhitespaceAroundSoundUri() {
        val cfg = BlinkConfig(soundUri = "  content://settings/system/notification_sound  ").sanitized()
        assertEquals("content://settings/system/notification_sound", cfg.soundUri)
        assertEquals("", BlinkConfig().soundUri)
    }
}
