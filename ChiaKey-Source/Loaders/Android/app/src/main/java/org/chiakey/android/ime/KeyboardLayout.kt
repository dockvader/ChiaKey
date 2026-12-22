package org.chiakey.android.ime

enum class KeyboardMode {
    ZHUYIN,
    ENGLISH_LOWER,
    ENGLISH_SHIFT,
    ENGLISH_CAPS,
    SYMBOLS_1,
    SYMBOLS_2
}

enum class KeyType {
    CHAR,
    BOPOMOFO,
    SHIFT,
    BACKSPACE,
    ENTER,
    SPACE,
    SWITCH_SYMBOLS,
    SWITCH_SYMBOLS_2,
    SWITCH_ALPHA,
    GLOBE,
    PUNCT_COMMA,
    PUNCT_PERIOD
}

data class KeySpec(
    val label: String,
    val output: String = label,
    val type: KeyType = KeyType.CHAR,
    val weight: Float = 1f,
    val longPressOutput: String? = null,
    val hint: String? = longPressOutput,
    val isAccent: Boolean = false,
    val isFunctional: Boolean = false
)

data class KeyboardRow(
    val keys: List<KeySpec>,
    val horizontalPaddingFraction: Float = 0f
)

/**
 * Keyboard layouts matching Gboard Taiwan Zhuyin, English QWERTY, and Symbols pages.
 */
object KeyboardLayouts {

    val zhuyin: List<KeyboardRow> = listOf(
        // Row 1: 11 keys (matching Gboard Taiwan Zhuyin DaChen layout)
        KeyboardRow(
            listOf(
                KeySpec("ㄅ", "ㄅ", KeyType.BOPOMOFO, longPressOutput = "1"),
                KeySpec("ㄉ", "ㄉ", KeyType.BOPOMOFO, longPressOutput = "2"),
                KeySpec("ˇ", "ˇ", KeyType.BOPOMOFO, longPressOutput = "3"),
                KeySpec("ˋ", "ˋ", KeyType.BOPOMOFO, longPressOutput = "4"),
                KeySpec("ㄓ", "ㄓ", KeyType.BOPOMOFO, longPressOutput = "5"),
                KeySpec("ˊ", "ˊ", KeyType.BOPOMOFO, longPressOutput = "6"),
                KeySpec("˙", "˙", KeyType.BOPOMOFO, longPressOutput = "7"),
                KeySpec("ㄚ", "ㄚ", KeyType.BOPOMOFO, longPressOutput = "8"),
                KeySpec("ㄞ", "ㄞ", KeyType.BOPOMOFO, longPressOutput = "9"),
                KeySpec("ㄢ", "ㄢ", KeyType.BOPOMOFO, longPressOutput = "0"),
                KeySpec("ㄦ", "ㄦ", KeyType.BOPOMOFO, longPressOutput = "-")
            )
        ),
        // Row 2: 10 keys, slightly inset
        KeyboardRow(
            listOf(
                KeySpec("ㄆ", "ㄆ", KeyType.BOPOMOFO),
                KeySpec("ㄊ", "ㄊ", KeyType.BOPOMOFO),
                KeySpec("ㄍ", "ㄍ", KeyType.BOPOMOFO),
                KeySpec("ㄐ", "ㄐ", KeyType.BOPOMOFO),
                KeySpec("ㄔ", "ㄔ", KeyType.BOPOMOFO),
                KeySpec("ㄗ", "ㄗ", KeyType.BOPOMOFO),
                KeySpec("ㄧ", "ㄧ", KeyType.BOPOMOFO),
                KeySpec("ㄛ", "ㄛ", KeyType.BOPOMOFO),
                KeySpec("ㄟ", "ㄟ", KeyType.BOPOMOFO),
                KeySpec("ㄣ", "ㄣ", KeyType.BOPOMOFO)
            ),
            horizontalPaddingFraction = 0.045f
        ),
        // Row 3: 10 keys, slightly inset
        KeyboardRow(
            listOf(
                KeySpec("ㄇ", "ㄇ", KeyType.BOPOMOFO),
                KeySpec("ㄋ", "ㄋ", KeyType.BOPOMOFO),
                KeySpec("ㄎ", "ㄎ", KeyType.BOPOMOFO),
                KeySpec("ㄑ", "ㄑ", KeyType.BOPOMOFO),
                KeySpec("ㄕ", "ㄕ", KeyType.BOPOMOFO),
                KeySpec("ㄘ", "ㄘ", KeyType.BOPOMOFO),
                KeySpec("ㄨ", "ㄨ", KeyType.BOPOMOFO),
                KeySpec("ㄜ", "ㄜ", KeyType.BOPOMOFO),
                KeySpec("ㄠ", "ㄠ", KeyType.BOPOMOFO),
                KeySpec("ㄤ", "ㄤ", KeyType.BOPOMOFO)
            ),
            horizontalPaddingFraction = 0.045f
        ),
        // Row 4: 10 keys + Backspace
        KeyboardRow(
            listOf(
                KeySpec("ㄈ", "ㄈ", KeyType.BOPOMOFO),
                KeySpec("ㄌ", "ㄌ", KeyType.BOPOMOFO),
                KeySpec("ㄏ", "ㄏ", KeyType.BOPOMOFO),
                KeySpec("ㄒ", "ㄒ", KeyType.BOPOMOFO),
                KeySpec("ㄖ", "ㄖ", KeyType.BOPOMOFO),
                KeySpec("ㄙ", "ㄙ", KeyType.BOPOMOFO),
                KeySpec("ㄩ", "ㄩ", KeyType.BOPOMOFO),
                KeySpec("ㄝ", "ㄝ", KeyType.BOPOMOFO),
                KeySpec("ㄡ", "ㄡ", KeyType.BOPOMOFO),
                KeySpec("ㄥ", "ㄥ", KeyType.BOPOMOFO),
                KeySpec("⌫", "", KeyType.BACKSPACE, weight = 1.35f, isFunctional = true)
            )
        ),
        // Row 5: Bottom action bar
        KeyboardRow(
            listOf(
                KeySpec("?123", "", KeyType.SWITCH_SYMBOLS, weight = 1.45f, isFunctional = true),
                KeySpec("，", "，", KeyType.PUNCT_COMMA, weight = 1.0f, longPressOutput = "、", isFunctional = true),
                KeySpec("🌐", "", KeyType.GLOBE, weight = 1.0f, isFunctional = true),
                KeySpec("注音", " ", KeyType.SPACE, weight = 4.2f, longPressOutput = "ˉ", hint = "ˉ"),
                KeySpec("。", "。", KeyType.PUNCT_PERIOD, weight = 1.0f, longPressOutput = "？", isFunctional = true),
                KeySpec("↵", "", KeyType.ENTER, weight = 1.55f, isAccent = true, isFunctional = true)
            )
        )
    )

    fun english(uppercase: Boolean): List<KeyboardRow> {
        fun ch(lower: String, upper: String = lower.uppercase(), longPress: String? = null): KeySpec {
            val v = if (uppercase) upper else lower
            return KeySpec(v, v, KeyType.CHAR, longPressOutput = longPress)
        }
        return listOf(
            KeyboardRow(
                listOf(
                    ch("q", longPress = "1"),
                    ch("w", longPress = "2"),
                    ch("e", longPress = "3"),
                    ch("r", longPress = "4"),
                    ch("t", longPress = "5"),
                    ch("y", longPress = "6"),
                    ch("u", longPress = "7"),
                    ch("i", longPress = "8"),
                    ch("o", longPress = "9"),
                    ch("p", longPress = "0")
                )
            ),
            KeyboardRow(
                listOf(
                    ch("a"), ch("s"), ch("d"), ch("f"), ch("g"),
                    ch("h"), ch("j"), ch("k"), ch("l")
                ),
                horizontalPaddingFraction = 0.05f
            ),
            KeyboardRow(
                listOf(
                    KeySpec("⇧", "", KeyType.SHIFT, weight = 1.45f, isFunctional = true),
                    ch("z"), ch("x"), ch("c"), ch("v"),
                    ch("b"), ch("n"), ch("m"),
                    KeySpec("⌫", "", KeyType.BACKSPACE, weight = 1.45f, isFunctional = true)
                )
            ),
            KeyboardRow(
                listOf(
                    KeySpec("?123", "", KeyType.SWITCH_SYMBOLS, weight = 1.45f, isFunctional = true),
                    KeySpec(",", ",", KeyType.PUNCT_COMMA, weight = 1.0f, longPressOutput = "!", isFunctional = true),
                    KeySpec("🌐", "", KeyType.GLOBE, weight = 1.0f, isFunctional = true),
                    KeySpec("English", " ", KeyType.SPACE, weight = 4.2f),
                    KeySpec(".", ".", KeyType.PUNCT_PERIOD, weight = 1.0f, longPressOutput = "?", isFunctional = true),
                    KeySpec("↵", "", KeyType.ENTER, weight = 1.55f, isAccent = true, isFunctional = true)
                )
            )
        )
    }

    fun symbols1(fullWidth: Boolean): List<KeyboardRow> = if (fullWidth) {
        listOf(
            KeyboardRow("1234567890".map { KeySpec(it.toString(), it.toString()) }),
            KeyboardRow(listOf("@", "#", "＄", "％", "&", "-", "+", "(", ")", "／").map {
                KeySpec(it, it)
            }),
            KeyboardRow(
                listOf(KeySpec("=\\<", "", KeyType.SWITCH_SYMBOLS_2, weight = 1.45f, isFunctional = true)) +
                    listOf("＊", "「", "」", "：", "；", "！", "？").map { KeySpec(it, it) } +
                    listOf(KeySpec("⌫", "", KeyType.BACKSPACE, weight = 1.45f, isFunctional = true))
            ),
            KeyboardRow(
                listOf(
                    KeySpec("注音", "", KeyType.SWITCH_ALPHA, weight = 1.45f, isFunctional = true),
                    KeySpec("，", "，", KeyType.PUNCT_COMMA, weight = 1.0f, isFunctional = true),
                    KeySpec("、", "、", KeyType.CHAR, weight = 1.0f, isFunctional = true),
                    KeySpec("空白", " ", KeyType.SPACE, weight = 3.8f),
                    KeySpec("。", "。", KeyType.PUNCT_PERIOD, weight = 1.0f, isFunctional = true),
                    KeySpec("↵", "", KeyType.ENTER, weight = 1.55f, isAccent = true, isFunctional = true)
                )
            )
        )
    } else {
        listOf(
            KeyboardRow("1234567890".map { KeySpec(it.toString(), it.toString()) }),
            KeyboardRow(listOf("@", "#", "$", "_", "&", "-", "+", "(", ")", "/").map {
                KeySpec(it, it)
            }),
            KeyboardRow(
                listOf(KeySpec("=\\<", "", KeyType.SWITCH_SYMBOLS_2, weight = 1.45f, isFunctional = true)) +
                    listOf("*", "\"", "'", ":", ";", "!", "?").map { KeySpec(it, it) } +
                    listOf(KeySpec("⌫", "", KeyType.BACKSPACE, weight = 1.45f, isFunctional = true))
            ),
            KeyboardRow(
                listOf(
                    KeySpec("ABC", "", KeyType.SWITCH_ALPHA, weight = 1.45f, isFunctional = true),
                    KeySpec(",", ",", KeyType.PUNCT_COMMA, weight = 1.0f, isFunctional = true),
                    KeySpec("🌐", "", KeyType.GLOBE, weight = 1.0f, isFunctional = true),
                    KeySpec("Space", " ", KeyType.SPACE, weight = 3.8f),
                    KeySpec(".", ".", KeyType.PUNCT_PERIOD, weight = 1.0f, isFunctional = true),
                    KeySpec("↵", "", KeyType.ENTER, weight = 1.55f, isAccent = true, isFunctional = true)
                )
            )
        )
    }

    fun symbols2(fullWidth: Boolean): List<KeyboardRow> = if (fullWidth) {
        listOf(
            KeyboardRow(listOf("~", "～", "｜", "•", "√", "π", "÷", "×", "§", "°").map { KeySpec(it, it) }),
            KeyboardRow(listOf("『", "』", "【", "】", "《", "》", "（", "）", "…", "—").map { KeySpec(it, it) }),
            KeyboardRow(
                listOf(KeySpec("?123", "", KeyType.SWITCH_SYMBOLS, weight = 1.45f, isFunctional = true)) +
                    listOf("＝", "＜", "＞", "＾", "＠", "￥", "€").map { KeySpec(it, it) } +
                    listOf(KeySpec("⌫", "", KeyType.BACKSPACE, weight = 1.45f, isFunctional = true))
            ),
            KeyboardRow(
                listOf(
                    KeySpec("注音", "", KeyType.SWITCH_ALPHA, weight = 1.45f, isFunctional = true),
                    KeySpec("，", "，", KeyType.PUNCT_COMMA, weight = 1.0f, isFunctional = true),
                    KeySpec("・", "・", KeyType.CHAR, weight = 1.0f, isFunctional = true),
                    KeySpec("空白", " ", KeyType.SPACE, weight = 3.8f),
                    KeySpec("。", "。", KeyType.PUNCT_PERIOD, weight = 1.0f, isFunctional = true),
                    KeySpec("↵", "", KeyType.ENTER, weight = 1.55f, isAccent = true, isFunctional = true)
                )
            )
        )
    } else {
        listOf(
            KeyboardRow(listOf("~", "`", "|", "•", "√", "π", "÷", "×", "§", "°").map { KeySpec(it, it) }),
            KeyboardRow(listOf("¥", "€", "£", "¢", "^", "=", "{", "}", "[", "]").map { KeySpec(it, it) }),
            KeyboardRow(
                listOf(KeySpec("?123", "", KeyType.SWITCH_SYMBOLS, weight = 1.45f, isFunctional = true)) +
                    listOf("\\", "%", "<", ">", "_", "…", "—").map { KeySpec(it, it) } +
                    listOf(KeySpec("⌫", "", KeyType.BACKSPACE, weight = 1.45f, isFunctional = true))
            ),
            KeyboardRow(
                listOf(
                    KeySpec("ABC", "", KeyType.SWITCH_ALPHA, weight = 1.45f, isFunctional = true),
                    KeySpec(",", ",", KeyType.PUNCT_COMMA, weight = 1.0f, isFunctional = true),
                    KeySpec("🌐", "", KeyType.GLOBE, weight = 1.0f, isFunctional = true),
                    KeySpec("Space", " ", KeyType.SPACE, weight = 3.8f),
                    KeySpec(".", ".", KeyType.PUNCT_PERIOD, weight = 1.0f, isFunctional = true),
                    KeySpec("↵", "", KeyType.ENTER, weight = 1.55f, isAccent = true, isFunctional = true)
                )
            )
        )
    }

    fun rowsFor(mode: KeyboardMode, fullWidthSymbols: Boolean): List<KeyboardRow> = when (mode) {
        KeyboardMode.ZHUYIN -> zhuyin
        KeyboardMode.ENGLISH_LOWER -> english(false)
        KeyboardMode.ENGLISH_SHIFT, KeyboardMode.ENGLISH_CAPS -> english(true)
        KeyboardMode.SYMBOLS_1 -> symbols1(fullWidthSymbols)
        KeyboardMode.SYMBOLS_2 -> symbols2(fullWidthSymbols)
    }
}
