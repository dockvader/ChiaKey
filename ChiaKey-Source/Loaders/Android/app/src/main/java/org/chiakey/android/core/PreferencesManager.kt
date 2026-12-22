package org.chiakey.android.core

import android.content.Context
import android.content.SharedPreferences

/**
 * Persists user preferences for the ChiaKey Android keyboard.
 */
class PreferencesManager(context: Context) {
    private val prefs: SharedPreferences =
        context.applicationContext.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)

    var hapticFeedback: Boolean
        get() = prefs.getBoolean(KEY_HAPTIC, true)
        set(value) = prefs.edit().putBoolean(KEY_HAPTIC, value).apply()

    var soundOnKeypress: Boolean
        get() = prefs.getBoolean(KEY_SOUND, false)
        set(value) = prefs.edit().putBoolean(KEY_SOUND, value).apply()

    var keyPopupPreview: Boolean
        get() = prefs.getBoolean(KEY_POPUP, true)
        set(value) = prefs.edit().putBoolean(KEY_POPUP, value).apply()

    var associatedPhrasesEnabled: Boolean
        get() = prefs.getBoolean(KEY_ASSOCIATED, true)
        set(value) = prefs.edit().putBoolean(KEY_ASSOCIATED, value).apply()

    var learningEnabled: Boolean
        get() = prefs.getBoolean(KEY_LEARNING, true)
        set(value) = prefs.edit().putBoolean(KEY_LEARNING, value).apply()

    /** Keyboard row height multiplier: 0.90f (short), 1.0f (normal), 1.12f (tall). */
    var keyboardHeightScale: Float
        get() = prefs.getFloat(KEY_HEIGHT_SCALE, 1.0f)
        set(value) = prefs.edit().putFloat(KEY_HEIGHT_SCALE, value.coerceIn(0.85f, 1.25f)).apply()

    var spaceCursorSwipeEnabled: Boolean
        get() = prefs.getBoolean(KEY_SPACE_SWIPE, true)
        set(value) = prefs.edit().putBoolean(KEY_SPACE_SWIPE, value).apply()

    var fastZhuyinEnabled: Boolean
        get() = prefs.getBoolean(KEY_FAST_ZHUYIN, true)
        set(value) = prefs.edit().putBoolean(KEY_FAST_ZHUYIN, value).apply()

    var lastUsedChinese: Boolean
        get() = prefs.getBoolean(KEY_LAST_CHINESE, true)
        set(value) = prefs.edit().putBoolean(KEY_LAST_CHINESE, value).apply()

    companion object {
        private const val PREFS_NAME = "chiakey_prefs"
        private const val KEY_HAPTIC = "haptic_feedback"
        private const val KEY_SOUND = "sound_on_keypress"
        private const val KEY_POPUP = "key_popup_preview"
        private const val KEY_ASSOCIATED = "associated_phrases"
        private const val KEY_LEARNING = "learning_enabled"
        private const val KEY_HEIGHT_SCALE = "keyboard_height_scale"
        private const val KEY_SPACE_SWIPE = "space_cursor_swipe"
        private const val KEY_FAST_ZHUYIN = "fast_zhuyin_enabled"
        private const val KEY_LAST_CHINESE = "last_used_chinese"
    }
}
