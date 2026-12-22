package org.chiakey.android

import org.chiakey.android.core.BopomofoKeyMap
import org.chiakey.android.ime.KeyType
import org.chiakey.android.ime.KeyboardLayouts
import org.chiakey.android.ime.KeyboardMode
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class KeyboardLayoutTest {
    @Test
    fun zhuyinLayoutContainsAllNonFirstToneSymbols() {
        val rows = KeyboardLayouts.zhuyin
        assertEquals(5, rows.size)

        val keys = rows.flatMap { it.keys }
        val bopomofoOutputs = keys.filter { it.type == KeyType.BOPOMOFO }.map { it.output }.toSet()
        val expected = BopomofoKeyMap.allSymbols - "ˉ"
        assertEquals(expected, bopomofoOutputs)

        assertTrue(keys.any { it.type == KeyType.BACKSPACE })
        assertTrue(keys.any { it.type == KeyType.SPACE && it.longPressOutput == "ˉ" })
        assertTrue(keys.any { it.type == KeyType.ENTER })
        assertTrue(keys.any { it.type == KeyType.GLOBE })
        assertTrue(keys.any { it.type == KeyType.SWITCH_SYMBOLS })
    }

    @Test
    fun englishLayoutContainsAllLetters() {
        val lower = KeyboardLayouts.rowsFor(KeyboardMode.ENGLISH_LOWER, false)
            .flatMap { it.keys }
            .filter { it.type == KeyType.CHAR }
            .map { it.output }
            .toSet()
        assertEquals(('a'..'z').map { it.toString() }.toSet(), lower)

        val upper = KeyboardLayouts.rowsFor(KeyboardMode.ENGLISH_SHIFT, false)
            .flatMap { it.keys }
            .filter { it.type == KeyType.CHAR }
            .map { it.output }
            .toSet()
        assertEquals(('A'..'Z').map { it.toString() }.toSet(), upper)
    }

    @Test
    fun symbolPagesProvideRequiredControls() {
        for (mode in listOf(KeyboardMode.SYMBOLS_1, KeyboardMode.SYMBOLS_2)) {
            for (fullWidth in listOf(true, false)) {
                val keys = KeyboardLayouts.rowsFor(mode, fullWidth).flatMap { it.keys }
                assertTrue(keys.any { it.type == KeyType.SWITCH_ALPHA })
                assertTrue(keys.any { it.type == KeyType.BACKSPACE })
                assertTrue(keys.any { it.type == KeyType.SPACE })
                assertTrue(keys.any { it.type == KeyType.ENTER })
            }
        }
    }
}
