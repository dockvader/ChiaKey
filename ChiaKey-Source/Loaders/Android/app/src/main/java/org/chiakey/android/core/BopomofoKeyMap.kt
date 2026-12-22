package org.chiakey.android.core

/**
 * Maps Bopomofo symbols on a Gboard-style Taiwan DaChen (Standard) keyboard
 * to the exact ASCII keys expected by ChiaKeyCore's "Standard" layout.
 */
object BopomofoKeyMap {
    private val symbolToAscii: Map<String, Char> = mapOf(
        // Consonants
        "ㄅ" to '1', "ㄆ" to 'q', "ㄇ" to 'a', "ㄈ" to 'z',
        "ㄉ" to '2', "ㄊ" to 'w', "ㄋ" to 's', "ㄌ" to 'x',
        "ㄍ" to 'e', "ㄎ" to 'd', "ㄏ" to 'c',
        "ㄐ" to 'r', "ㄑ" to 'f', "ㄒ" to 'v',
        "ㄓ" to '5', "ㄔ" to 't', "ㄕ" to 'g', "ㄖ" to 'b',
        "ㄗ" to 'y', "ㄘ" to 'h', "ㄙ" to 'n',
        // Medials
        "ㄧ" to 'u', "ㄨ" to 'j', "ㄩ" to 'm',
        // Vowels
        "ㄚ" to '8', "ㄛ" to 'i', "ㄜ" to 'k', "ㄝ" to ',',
        "ㄞ" to '9', "ㄟ" to 'o', "ㄠ" to 'l', "ㄡ" to '.',
        "ㄢ" to '0', "ㄣ" to 'p', "ㄤ" to ';', "ㄥ" to '/',
        "ㄦ" to '-',
        // Tones (1st tone is Space on DaChen Standard)
        "ˉ" to ' ',
        "ˊ" to '6',
        "ˇ" to '3',
        "ˋ" to '4',
        "˙" to '7'
    )

    val allSymbols: Set<String> get() = symbolToAscii.keys

    fun asciiFor(symbol: String): Char? = symbolToAscii[symbol]

    fun isTone(symbol: String): Boolean =
        symbol == "ˉ" || symbol == "ˊ" || symbol == "ˇ" || symbol == "ˋ" || symbol == "˙"
}
