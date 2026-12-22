package org.chiakey.android

import org.chiakey.android.core.BopomofoKeyMap
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Test

class BopomofoKeyMapTest {
    @Test
    fun allStandardSymbolsMapToUniqueAscii() {
        val symbols = BopomofoKeyMap.allSymbols
        assertEquals(42, symbols.size)

        val asciiValues = symbols.map { BopomofoKeyMap.asciiFor(it) }
        assertTrue(asciiValues.all { it != null })
        assertEquals(symbols.size, asciiValues.toSet().size)
    }

    @Test
    fun knownDaChenMappingsMatchChiaKeyCore() {
        // "你好" = ㄋㄧˇㄏㄠˇ -> su3cl3
        assertEquals('s', BopomofoKeyMap.asciiFor("ㄋ"))
        assertEquals('u', BopomofoKeyMap.asciiFor("ㄧ"))
        assertEquals('3', BopomofoKeyMap.asciiFor("ˇ"))
        assertEquals('c', BopomofoKeyMap.asciiFor("ㄏ"))
        assertEquals('l', BopomofoKeyMap.asciiFor("ㄠ"))

        // Tones
        assertEquals(' ', BopomofoKeyMap.asciiFor("ˉ"))
        assertEquals('6', BopomofoKeyMap.asciiFor("ˊ"))
        assertEquals('4', BopomofoKeyMap.asciiFor("ˋ"))
        assertEquals('7', BopomofoKeyMap.asciiFor("˙"))
    }

    @Test
    fun tonePredicateRecognizesAllFiveTones() {
        listOf("ˉ", "ˊ", "ˇ", "ˋ", "˙").forEach {
            assertTrue("Expected tone: $it", BopomofoKeyMap.isTone(it))
        }
        assertNotNull(BopomofoKeyMap.asciiFor("ㄅ"))
    }
}
