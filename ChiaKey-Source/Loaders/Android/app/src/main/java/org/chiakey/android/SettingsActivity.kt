package org.chiakey.android

import android.os.Bundle
import androidx.appcompat.app.AppCompatActivity
import org.chiakey.android.databinding.ActivitySettingsBinding

class SettingsActivity : AppCompatActivity() {

    private lateinit var binding: ActivitySettingsBinding
    private lateinit var app: ChiaKeyApplication

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        app = application as ChiaKeyApplication
        binding = ActivitySettingsBinding.inflate(layoutInflater)
        setContentView(binding.root)
        supportActionBar?.setDisplayHomeAsUpEnabled(true)

        val prefs = app.prefs
        binding.switchHaptic.isChecked = prefs.hapticFeedback
        binding.switchSound.isChecked = prefs.soundOnKeypress
        binding.switchPopup.isChecked = prefs.keyPopupPreview
        binding.switchSpaceSwipe.isChecked = prefs.spaceCursorSwipeEnabled
        binding.switchFastZhuyin.isChecked = prefs.fastZhuyinEnabled
        binding.switchAssociated.isChecked = prefs.associatedPhrasesEnabled
        binding.switchLearning.isChecked = prefs.learningEnabled

        when {
            prefs.keyboardHeightScale < 0.95f -> binding.radioHeightShort.isChecked = true
            prefs.keyboardHeightScale > 1.05f -> binding.radioHeightTall.isChecked = true
            else -> binding.radioHeightNormal.isChecked = true
        }

        binding.switchHaptic.setOnCheckedChangeListener { _, checked ->
            prefs.hapticFeedback = checked
        }
        binding.switchSound.setOnCheckedChangeListener { _, checked ->
            prefs.soundOnKeypress = checked
        }
        binding.switchPopup.setOnCheckedChangeListener { _, checked ->
            prefs.keyPopupPreview = checked
        }
        binding.switchSpaceSwipe.setOnCheckedChangeListener { _, checked ->
            prefs.spaceCursorSwipeEnabled = checked
        }
        binding.switchFastZhuyin.setOnCheckedChangeListener { _, checked ->
            prefs.fastZhuyinEnabled = checked
        }
        binding.switchAssociated.setOnCheckedChangeListener { _, checked ->
            prefs.associatedPhrasesEnabled = checked
            app.applyConfig()
        }
        binding.switchLearning.setOnCheckedChangeListener { _, checked ->
            prefs.learningEnabled = checked
            app.applyConfig()
        }
        binding.radioGroupHeight.setOnCheckedChangeListener { _, checkedId ->
            prefs.keyboardHeightScale = when (checkedId) {
                R.id.radio_height_short -> 0.90f
                R.id.radio_height_tall -> 1.12f
                else -> 1.0f
            }
        }
    }

    override fun onSupportNavigateUp(): Boolean {
        finish()
        return true
    }
}
