package io.github.francescaclementine.blink.core

import org.junit.Assert.assertEquals
import org.junit.Test

class PersonalBreakNoteTest {
    private fun saved(note: String) = BlinkConfig(personalBreakNote = note).sanitized()

    @Test
    fun emptyOrBlankNotesLeavePromptAlone() {
        assertEquals("", BlinkConfig().personalBreakNote)
        for (note in listOf("", "   ", "\t\n  ")) {
            assertEquals("", saved(note).personalBreakNote)
            assertEquals("Blink", saved(note).breakCaption("Blink"))
        }
    }

    @Test
    fun spacesSurviveTypingButSavedNoteIsTrimmedAndSingleLine() {
        assertEquals("Rest ", BlinkConfig.limitBreakNote("Rest "))
        val config = saved("  Rest\r\nyour jaw  ")
        assertEquals("Rest your jaw", config.personalBreakNote)
        assertEquals("Rest your jaw\nBlink", config.breakCaption("Blink"))
    }

    @Test
    fun clearingNoteRestoresOriginalPrompt() {
        val cleared = saved("Sit up").copy(personalBreakNote = "").sanitized()
        assertEquals("Look away", cleared.breakCaption("Look away"))
    }

    @Test
    fun keepsExactly120CharactersAndTruncatesLongNotes() {
        val limit = "a".repeat(120)
        assertEquals(limit, saved(limit).personalBreakNote)
        assertEquals(limit, saved(limit + "extra").personalBreakNote)
    }

    @Test
    fun emojiAtLimitStaysIntact() {
        val limit = "a".repeat(119) + "🌿"
        assertEquals(limit, saved(limit + "!").personalBreakNote)
    }
}
