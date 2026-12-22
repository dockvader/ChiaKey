package org.chiakey.android

import android.app.Application
import com.google.android.material.color.DynamicColors
import org.chiakey.android.core.ChiaKeyNative
import org.chiakey.android.core.LexiconManager
import org.chiakey.android.core.PreferencesManager

class ChiaKeyApplication : Application() {
    lateinit var prefs: PreferencesManager
        private set
    lateinit var lexiconManager: LexiconManager
        private set

    @Volatile
    var lastEngineError: String? = null
        private set

    override fun onCreate() {
        super.onCreate()
        DynamicColors.applyToActivitiesIfAvailable(this)
        prefs = PreferencesManager(this)
        lexiconManager = LexiconManager(this)
        initializeEngineIfAvailable()
    }

    @Synchronized
    fun initializeEngineIfAvailable(): Boolean {
        val status = lexiconManager.status()
        if (!status.installed) {
            lastEngineError = "尚未安裝千秋 V2 詞庫"
            return false
        }
        val err = ChiaKeyNative.init(
            loadedPath = applicationInfo.nativeLibraryDir ?: filesDir.absolutePath,
            resourcePath = lexiconManager.resourceDir.absolutePath,
            writablePath = lexiconManager.writableDir.absolutePath,
            lexiconDbPath = status.databasePath,
            lexiconPackageRoot = status.packageRoot,
            keyboardLayout = "Standard",
            associatedEnabled = prefs.associatedPhrasesEnabled,
            learningPaused = !prefs.learningEnabled
        )
        lastEngineError = err
        return err == null
    }

    fun applyConfig() {
        ChiaKeyNative.setConfig(
            keyboardLayout = "Standard",
            associatedEnabled = prefs.associatedPhrasesEnabled,
            learningPaused = !prefs.learningEnabled
        )
    }

    override fun onTerminate() {
        ChiaKeyNative.shutdown()
        super.onTerminate()
    }
}
