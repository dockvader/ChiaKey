package org.chiakey.android.core

/**
 * Thin JNI wrapper around ChiaKeyCore (C++).
 *
 * All OVKeyCode constants match ChiaKey-Source/Frameworks/OpenVanilla/Headers/OVKey.h.
 */
object ChiaKeyNative {
    const val KEY_BACKSPACE = 8
    const val KEY_TAB = 9
    const val KEY_RETURN = 13
    const val KEY_ESC = 27
    const val KEY_LEFT = 28
    const val KEY_RIGHT = 29
    const val KEY_UP = 30
    const val KEY_DOWN = 31
    const val KEY_SPACE = 32
    const val KEY_DELETE = 127

    private var loaded = false

    init {
        try {
            System.loadLibrary("chiakey_jni")
            loaded = true
        } catch (_: UnsatisfiedLinkError) {
            loaded = false
        }
    }

    val isLibraryLoaded: Boolean
        get() = loaded

    fun init(
        loadedPath: String,
        resourcePath: String,
        writablePath: String,
        lexiconDbPath: String,
        lexiconPackageRoot: String,
        keyboardLayout: String = "Standard",
        associatedEnabled: Boolean = true,
        learningPaused: Boolean = false
    ): String? {
        if (!loaded) return "Native library libchiakey_jni.so failed to load"
        return nativeInit(
            loadedPath, resourcePath, writablePath,
            lexiconDbPath, lexiconPackageRoot,
            keyboardLayout, associatedEnabled, learningPaused
        )
    }

    fun shutdown() {
        if (loaded) nativeShutdown()
    }

    fun isReady(): Boolean = loaded && nativeIsReady()

    fun setConfig(keyboardLayout: String, associatedEnabled: Boolean, learningPaused: Boolean) {
        if (loaded) nativeSetConfig(keyboardLayout, associatedEnabled, learningPaused)
    }

    fun handleKey(
        keyCode: Int,
        receivedString: String = "",
        shift: Boolean = false,
        ctrl: Boolean = false,
        alt: Boolean = false,
        directText: Boolean = false
    ): Boolean = loaded && nativeHandleKey(keyCode, receivedString, shift, ctrl, alt, directText)

    fun handleAsciiKey(asciiChar: Char, shift: Boolean = false): Boolean =
        loaded && nativeHandleAsciiKey(asciiChar, shift)

    fun selectCandidate(index: Int): Boolean = loaded && nativeSelectCandidate(index)

    fun reset() {
        if (loaded) nativeReset()
    }

    fun commitComposition(): String = if (loaded) nativeCommitComposition() else ""

    fun isComposing(): Boolean = loaded && nativeIsComposing()

    fun snapshot(): EngineState? = if (loaded) nativeSnapshot() else null

    fun acknowledgeCommit() {
        if (loaded) nativeAcknowledgeCommit()
    }

    fun queryAssociatedPhrases(text: String, limit: Int = 24): List<String> {
        if (!loaded || text.isEmpty() || limit <= 0) return emptyList()
        return nativeQueryAssociatedPhrases(text, limit).toList()
    }

    fun queryFastZhuyin(
        zhuyin: String,
        prevText: String = "",
        limit: Int = 36
    ): FastZhuyinResult? {
        if (!loaded || zhuyin.isEmpty() || limit <= 0) return null
        return nativeQueryFastZhuyin(zhuyin, prevText, limit)
    }

    fun recordUserSelection(text: String) {
        if (loaded && text.isNotEmpty()) nativeRecordUserSelection(text)
    }

    fun lexiconVersion(): String = if (loaded) nativeLexiconVersion() else ""

    fun saveLearning(): Boolean = !loaded || nativeSaveLearning()

    private external fun nativeInit(
        loadedPath: String,
        resourcePath: String,
        writablePath: String,
        lexiconDbPath: String,
        lexiconPackageRoot: String,
        keyboardLayout: String,
        associatedEnabled: Boolean,
        learningPaused: Boolean
    ): String?

    private external fun nativeShutdown()
    private external fun nativeIsReady(): Boolean
    private external fun nativeSetConfig(
        keyboardLayout: String,
        associatedEnabled: Boolean,
        learningPaused: Boolean
    )
    private external fun nativeHandleKey(
        keyCode: Int,
        receivedString: String,
        shift: Boolean,
        ctrl: Boolean,
        alt: Boolean,
        directText: Boolean
    ): Boolean
    private external fun nativeHandleAsciiKey(asciiChar: Char, shift: Boolean): Boolean
    private external fun nativeSelectCandidate(index: Int): Boolean
    private external fun nativeReset()
    private external fun nativeCommitComposition(): String
    private external fun nativeIsComposing(): Boolean
    private external fun nativeSnapshot(): EngineState?
    private external fun nativeAcknowledgeCommit()
    private external fun nativeQueryAssociatedPhrases(text: String, limit: Int): Array<String>
    private external fun nativeQueryFastZhuyin(
        zhuyin: String,
        prevText: String,
        limit: Int
    ): FastZhuyinResult?
    private external fun nativeRecordUserSelection(text: String)
    private external fun nativeLexiconVersion(): String
    private external fun nativeSaveLearning(): Boolean
}
