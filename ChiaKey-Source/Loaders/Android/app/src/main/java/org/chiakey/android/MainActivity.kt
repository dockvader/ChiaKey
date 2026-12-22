package org.chiakey.android

import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.provider.OpenableColumns
import android.provider.Settings
import android.view.View
import android.view.inputmethod.InputMethodManager
import android.widget.Toast
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AppCompatActivity
import androidx.lifecycle.lifecycleScope
import kotlinx.coroutines.launch
import org.chiakey.android.core.ChiaKeyNative
import org.chiakey.android.databinding.ActivityMainBinding

class MainActivity : AppCompatActivity() {

    private lateinit var binding: ActivityMainBinding
    private lateinit var app: ChiaKeyApplication

    private val importFilesLauncher = registerForActivityResult(
        ActivityResultContracts.OpenMultipleDocuments()
    ) { uris ->
        if (uris.isEmpty()) return@registerForActivityResult
        setBusy(true, "正在匯入詞庫檔案…", 40)
        lifecycleScope.launch {
            val result = app.lexiconManager.importLocalFiles(uris) { resolveDisplayName(it) }
            result.onSuccess {
                val ok = app.initializeEngineIfAvailable()
                setBusy(false, "", 0)
                updateStatus()
                val msg = if (ok) "詞庫已匯入並啟用！" else "詞庫已匯入，但引擎啟動失敗：${app.lastEngineError}"
                Toast.makeText(this@MainActivity, msg, Toast.LENGTH_LONG).show()
            }.onFailure { err ->
                setBusy(false, "", 0)
                Toast.makeText(this@MainActivity, err.message ?: "匯入失敗", Toast.LENGTH_LONG).show()
            }
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        app = application as ChiaKeyApplication
        binding = ActivityMainBinding.inflate(layoutInflater)
        setContentView(binding.root)

        binding.btnEnableIme.setOnClickListener {
            startActivity(Intent(Settings.ACTION_INPUT_METHOD_SETTINGS))
        }

        binding.btnSwitchIme.setOnClickListener {
            val imm = getSystemService(INPUT_METHOD_SERVICE) as InputMethodManager
            imm.showInputMethodPicker()
        }

        binding.btnOpenSettings.setOnClickListener {
            startActivity(Intent(this, SettingsActivity::class.java))
        }

        binding.btnDownloadLexicon.setOnClickListener {
            setBusy(true, "準備下載千秋 V2 詞庫…", 2)
            lifecycleScope.launch {
                val result = app.lexiconManager.downloadLatestPackage { msg, pct ->
                    runOnUiThread { setBusy(true, msg, pct) }
                }
                result.onSuccess { status ->
                    val ok = app.initializeEngineIfAvailable()
                    setBusy(false, "", 0)
                    updateStatus()
                    val toast = if (ok) {
                        "已下載並驗證詞庫 ${status.version}"
                    } else {
                        "下載完成但啟動失敗：${app.lastEngineError}"
                    }
                    Toast.makeText(this@MainActivity, toast, Toast.LENGTH_LONG).show()
                }.onFailure { err ->
                    setBusy(false, "", 0)
                    Toast.makeText(
                        this@MainActivity,
                        "下載失敗：${err.message}",
                        Toast.LENGTH_LONG
                    ).show()
                }
            }
        }

        binding.btnImportLexicon.setOnClickListener {
            importFilesLauncher.launch(arrayOf("*/*"))
        }
    }

    override fun onResume() {
        super.onResume()
        updateStatus()
    }

    private fun updateStatus() {
        val imm = getSystemService(INPUT_METHOD_SERVICE) as InputMethodManager
        val imeId = "$packageName/.ime.ChiaKeyInputMethodService"
        val enabled = imm.enabledInputMethodList.any {
            it.packageName == packageName || it.id == imeId
        }
        val selected = Settings.Secure.getString(
            contentResolver,
            Settings.Secure.DEFAULT_INPUT_METHOD
        )?.startsWith(packageName) == true

        binding.txtImeStatus.text = when {
            selected -> "狀態：已啟用並設為目前輸入法"
            enabled -> "狀態：已啟用，請切換成千秋輸入法"
            else -> "狀態：尚未在系統設定啟用"
        }

        val lexStatus = app.lexiconManager.status()
        binding.txtLexiconStatus.text = if (lexStatus.installed) {
            val engineText = if (ChiaKeyNative.isReady()) "引擎就緒" else "等待啟動"
            val fmt = if (lexStatus.format > 0) "V2 format ${lexStatus.format}" else "本機匯入"
            "詞庫：${lexStatus.version}（$fmt，$engineText）"
        } else {
            "詞庫：尚未安裝，請下載或匯入 lexicon.db 與 bigrams.ckb"
        }
    }

    private fun setBusy(busy: Boolean, message: String, progress: Int) {
        binding.btnDownloadLexicon.isEnabled = !busy
        binding.btnImportLexicon.isEnabled = !busy
        binding.progressContainer.visibility = if (busy) View.VISIBLE else View.GONE
        binding.txtProgress.text = message
        binding.progressBar.progress = progress
    }

    private fun resolveDisplayName(uri: Uri): String? {
        contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { c ->
            if (c.moveToFirst()) {
                val idx = c.getColumnIndex(OpenableColumns.DISPLAY_NAME)
                if (idx >= 0) return c.getString(idx)
            }
        }
        return uri.lastPathSegment
    }
}
