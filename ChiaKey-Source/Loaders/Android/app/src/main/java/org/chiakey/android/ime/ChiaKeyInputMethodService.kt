package org.chiakey.android.ime

import android.content.Intent
import android.inputmethodservice.InputMethodService
import android.text.InputType
import android.text.SpannableString
import android.text.Spanned
import android.text.style.BackgroundColorSpan
import android.text.style.UnderlineSpan
import android.view.KeyEvent
import android.view.View
import android.view.inputmethod.EditorInfo
import androidx.core.content.ContextCompat
import org.chiakey.android.ChiaKeyApplication
import org.chiakey.android.R
import org.chiakey.android.SettingsActivity
import org.chiakey.android.core.BopomofoKeyMap
import org.chiakey.android.core.ChiaKeyNative
import org.chiakey.android.core.EngineState

/**
 * Android InputMethodService implementing a Gboard-style Zhuyin / English / Symbols keyboard
 * backed by ChiaKeyCore and ChiaKey's lexicon & associated phrases.
 */
class ChiaKeyInputMethodService : InputMethodService() {

    private lateinit var app: ChiaKeyApplication
    private lateinit var candidateStrip: CandidateStripView
    private lateinit var keyboardView: KeyboardView
    private lateinit var candidateGrid: CandidateGridView

    private var mode: KeyboardMode = KeyboardMode.ZHUYIN
    private var lastAlphaMode: KeyboardMode = KeyboardMode.ZHUYIN
    private var lastShiftTapTime: Long = 0L
    private var currentPasswordField: Boolean = false
    private var currentIncognito: Boolean = false

    private var showingAssociations: Boolean = false
    private var displayedCandidates: List<String> = emptyList()
    private var isGridExpanded: Boolean = false

    override fun onCreate() {
        super.onCreate()
        app = application as ChiaKeyApplication
        mode = if (app.prefs.lastUsedChinese) KeyboardMode.ZHUYIN else KeyboardMode.ENGLISH_LOWER
        lastAlphaMode = mode
    }

    override fun onCreateInputView(): View {
        val root = layoutInflater.inflate(R.layout.keyboard_root, null)
        candidateStrip = root.findViewById(R.id.candidate_strip)
        keyboardView = root.findViewById(R.id.keyboard_view)
        candidateGrid = root.findViewById(R.id.candidate_grid)

        candidateStrip.listener = object : CandidateStripView.Listener {
            override fun onCandidateClicked(index: Int, text: String) {
                handleCandidateTap(index, text)
            }

            override fun onToggleExpand() {
                setGridExpanded(!isGridExpanded)
            }

            override fun onOpenSettings() {
                val intent = Intent(this@ChiaKeyInputMethodService, SettingsActivity::class.java).apply {
                    addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                }
                startActivity(intent)
            }

            override fun onHideKeyboard() {
                requestHideSelf(0)
            }

            override fun onToggleLanguage() {
                toggleZhuyinEnglish()
            }
        }

        candidateGrid.onCandidateSelected = { index, text ->
            handleCandidateTap(index, text)
        }

        keyboardView.listener = object : KeyboardView.Listener {
            override fun onKeyTap(spec: KeySpec, isLongPress: Boolean) {
                handleKeyTap(spec, isLongPress)
            }

            override fun onBackspaceRepeat() {
                handleBackspace()
            }

            override fun onSpaceCursorMove(deltaSteps: Int) {
                moveCursorBy(deltaSteps)
            }
        }

        applyPreferencesToViews()
        refreshKeyboardLayout()
        return root
    }

    override fun onStartInputView(info: EditorInfo?, restarting: Boolean) {
        super.onStartInputView(info, restarting)
        if (!ChiaKeyNative.isReady()) {
            app.initializeEngineIfAvailable()
        }

        currentPasswordField = isPasswordInputType(info)
        currentIncognito = info != null &&
            (info.imeOptions and EditorInfo.IME_FLAG_NO_PERSONALIZED_LEARNING) != 0

        ChiaKeyNative.setConfig(
            keyboardLayout = "Standard",
            associatedEnabled = app.prefs.associatedPhrasesEnabled && !currentPasswordField,
            learningPaused = !app.prefs.learningEnabled || currentPasswordField || currentIncognito
        )
        ChiaKeyNative.reset()
        showingAssociations = false
        displayedCandidates = emptyList()
        setGridExpanded(false)

        if (currentPasswordField || isLatinOnlyInputType(info)) {
            mode = KeyboardMode.ENGLISH_LOWER
            lastAlphaMode = KeyboardMode.ENGLISH_LOWER
        } else {
            mode = if (app.prefs.lastUsedChinese) KeyboardMode.ZHUYIN else KeyboardMode.ENGLISH_LOWER
            lastAlphaMode = mode
        }

        if (::keyboardView.isInitialized) {
            applyPreferencesToViews()
            keyboardView.enterLabel = resolveEnterLabel(info)
            refreshKeyboardLayout()
            candidateStrip.showIdleToolbar()
        }
    }

    override fun onFinishInputView(finishingInput: Boolean) {
        commitPendingComposition()
        ChiaKeyNative.saveLearning()
        super.onFinishInputView(finishingInput)
    }

    private fun applyPreferencesToViews() {
        keyboardView.hapticEnabled = app.prefs.hapticFeedback
        keyboardView.soundEnabled = app.prefs.soundOnKeypress
        keyboardView.popupEnabled = app.prefs.keyPopupPreview
        keyboardView.spaceSwipeEnabled = app.prefs.spaceCursorSwipeEnabled
        keyboardView.heightScale = app.prefs.keyboardHeightScale
    }

    private fun refreshKeyboardLayout() {
        val fullWidth = lastAlphaMode == KeyboardMode.ZHUYIN && !currentPasswordField
        keyboardView.shiftState = mode
        keyboardView.setRows(KeyboardLayouts.rowsFor(mode, fullWidth))
        val modeLabel = when {
            !ChiaKeyNative.isReady() && mode == KeyboardMode.ZHUYIN -> "尚未載入詞庫（點此設定）"
            mode == KeyboardMode.ZHUYIN -> "千秋注音"
            mode == KeyboardMode.SYMBOLS_1 || mode == KeyboardMode.SYMBOLS_2 -> "符號"
            else -> "English"
        }
        candidateStrip.setModeLabel(modeLabel)
    }

    private fun toggleZhuyinEnglish() {
        commitPendingComposition()
        mode = if (lastAlphaMode == KeyboardMode.ZHUYIN) {
            KeyboardMode.ENGLISH_LOWER
        } else {
            KeyboardMode.ZHUYIN
        }
        lastAlphaMode = mode
        if (!currentPasswordField) {
            app.prefs.lastUsedChinese = (mode == KeyboardMode.ZHUYIN)
        }
        setGridExpanded(false)
        clearAssociations()
        refreshKeyboardLayout()
    }

    private fun handleKeyTap(spec: KeySpec, isLongPress: Boolean) {
        val ic = currentInputConnection ?: return

        if (isLongPress && !spec.longPressOutput.isNullOrEmpty()) {
            commitPendingComposition()
            ic.commitText(spec.longPressOutput, 1)
            clearAssociations()
            return
        }

        when (spec.type) {
            KeyType.BOPOMOFO -> handleBopomofoKey(spec.output)
            KeyType.CHAR -> handleCharKey(spec.output)
            KeyType.PUNCT_COMMA, KeyType.PUNCT_PERIOD -> {
                commitPendingComposition()
                ic.commitText(spec.output, 1)
                clearAssociations()
            }
            KeyType.SPACE -> handleSpaceKey()
            KeyType.BACKSPACE -> handleBackspace()
            KeyType.ENTER -> handleEnterKey()
            KeyType.SHIFT -> handleShiftKey()
            KeyType.GLOBE -> toggleZhuyinEnglish()
            KeyType.SWITCH_SYMBOLS -> {
                commitPendingComposition()
                mode = KeyboardMode.SYMBOLS_1
                setGridExpanded(false)
                refreshKeyboardLayout()
            }
            KeyType.SWITCH_SYMBOLS_2 -> {
                mode = KeyboardMode.SYMBOLS_2
                setGridExpanded(false)
                refreshKeyboardLayout()
            }
            KeyType.SWITCH_ALPHA -> {
                mode = lastAlphaMode
                setGridExpanded(false)
                refreshKeyboardLayout()
            }
        }
    }

    private fun handleBopomofoKey(symbol: String) {
        if (!ChiaKeyNative.isReady() || currentPasswordField) {
            currentInputConnection?.commitText(symbol, 1)
            return
        }
        val ascii = BopomofoKeyMap.asciiFor(symbol) ?: return
        clearAssociations()
        ChiaKeyNative.handleAsciiKey(ascii, shift = false)
        syncEngineState()
    }

    private fun handleCharKey(text: String) {
        commitPendingComposition()
        currentInputConnection?.commitText(text, 1)
        clearAssociations()
        if (mode == KeyboardMode.ENGLISH_SHIFT) {
            mode = KeyboardMode.ENGLISH_LOWER
            lastAlphaMode = mode
            refreshKeyboardLayout()
        }
    }

    private fun handleSpaceKey() {
        if (mode == KeyboardMode.ZHUYIN && ChiaKeyNative.isReady() && ChiaKeyNative.isComposing()) {
            ChiaKeyNative.handleKey(ChiaKeyNative.KEY_SPACE, " ")
            syncEngineState()
            return
        }
        commitPendingComposition()
        currentInputConnection?.commitText(" ", 1)
        clearAssociations()
    }

    private fun handleBackspace() {
        if (mode == KeyboardMode.ZHUYIN && ChiaKeyNative.isReady() && ChiaKeyNative.isComposing()) {
            ChiaKeyNative.handleKey(ChiaKeyNative.KEY_BACKSPACE)
            syncEngineState()
            return
        }
        clearAssociations()
        val ic = currentInputConnection ?: return
        val selected = ic.getSelectedText(0)
        if (!selected.isNullOrEmpty()) {
            ic.commitText("", 1)
        } else {
            ic.deleteSurroundingText(1, 0)
        }
    }

    private fun handleEnterKey() {
        if (mode == KeyboardMode.ZHUYIN && ChiaKeyNative.isReady() && ChiaKeyNative.isComposing()) {
            ChiaKeyNative.handleKey(ChiaKeyNative.KEY_RETURN)
            syncEngineState()
            return
        }
        clearAssociations()
        val ic = currentInputConnection ?: return
        val info = currentInputEditorInfo
        val actionId = if (info != null) info.imeOptions and EditorInfo.IME_MASK_ACTION else EditorInfo.IME_ACTION_NONE
        if (actionId != EditorInfo.IME_ACTION_NONE && actionId != EditorInfo.IME_ACTION_UNSPECIFIED) {
            ic.performEditorAction(actionId)
        } else {
            sendDownUpKeyEvents(KeyEvent.KEYCODE_ENTER)
        }
    }

    private fun handleShiftKey() {
        val now = System.currentTimeMillis()
        mode = when (mode) {
            KeyboardMode.ENGLISH_LOWER -> KeyboardMode.ENGLISH_SHIFT
            KeyboardMode.ENGLISH_SHIFT -> {
                if (now - lastShiftTapTime < DOUBLE_TAP_MS) {
                    KeyboardMode.ENGLISH_CAPS
                } else {
                    KeyboardMode.ENGLISH_LOWER
                }
            }
            KeyboardMode.ENGLISH_CAPS -> KeyboardMode.ENGLISH_LOWER
            else -> mode
        }
        lastShiftTapTime = now
        lastAlphaMode = mode
        refreshKeyboardLayout()
    }

    private fun handleCandidateTap(index: Int, text: String) {
        val ic = currentInputConnection ?: return
        if (showingAssociations) {
            ic.commitText(text, 1)
            setGridExpanded(false)
            showAssociationsFor(text)
            return
        }
        if (ChiaKeyNative.isReady() && ChiaKeyNative.selectCandidate(index)) {
            setGridExpanded(false)
            syncEngineState()
            // If composition finished after picking, offer ChiaKey associated phrases!
            if (!ChiaKeyNative.isComposing() && text.isNotEmpty()) {
                showAssociationsFor(text)
            }
        }
    }

    private fun syncEngineState() {
        val ic = currentInputConnection ?: return
        val state: EngineState = ChiaKeyNative.snapshot() ?: return

        if (state.committedText.isNotEmpty()) {
            ic.commitText(state.committedText, 1)
            ChiaKeyNative.acknowledgeCommit()
        }

        if (state.preedit.isNotEmpty()) {
            val spanned = SpannableString(state.preedit)
            spanned.setSpan(
                UnderlineSpan(),
                0,
                spanned.length,
                Spanned.SPAN_EXCLUSIVE_EXCLUSIVE
            )
            if (state.highlightLength > 0) {
                val start = state.highlightStart.coerceIn(0, spanned.length)
                val end = (start + state.highlightLength).coerceIn(start, spanned.length)
                if (end > start) {
                    spanned.setSpan(
                        BackgroundColorSpan(ContextCompat.getColor(this, R.color.kb_composing_highlight)),
                        start,
                        end,
                        Spanned.SPAN_EXCLUSIVE_EXCLUSIVE
                    )
                }
            }
            ic.setComposingText(spanned, 1)
        } else {
            ic.finishComposingText()
        }

        if (state.candidatesVisible && state.candidates.isNotEmpty()) {
            showingAssociations = false
            displayedCandidates = state.candidates.toList()
            candidateStrip.showCandidates(
                items = displayedCandidates,
                highlightedIndex = state.highlightedCandidateIndex,
                isAssociation = false
            )
            if (isGridExpanded) {
                candidateGrid.setCandidates(displayedCandidates)
            }
        } else if (state.committedText.isNotEmpty() && !state.isComposing) {
            setGridExpanded(false)
            showAssociationsFor(state.committedText)
        } else if (!showingAssociations) {
            setGridExpanded(false)
            displayedCandidates = emptyList()
            candidateStrip.showIdleToolbar()
        }
    }

    private fun showAssociationsFor(committedText: String) {
        if (!app.prefs.associatedPhrasesEnabled || currentPasswordField || !ChiaKeyNative.isReady()) {
            clearAssociations()
            return
        }
        val associations = ChiaKeyNative.queryAssociatedPhrases(committedText, limit = 24)
        if (associations.isEmpty()) {
            clearAssociations()
            return
        }
        showingAssociations = true
        displayedCandidates = associations
        candidateStrip.showCandidates(
            items = associations,
            highlightedIndex = -1,
            isAssociation = true
        )
        if (isGridExpanded) {
            candidateGrid.setCandidates(associations)
        }
    }

    private fun clearAssociations() {
        showingAssociations = false
        displayedCandidates = emptyList()
        if (isGridExpanded) setGridExpanded(false)
        if (::candidateStrip.isInitialized) {
            candidateStrip.showIdleToolbar()
        }
    }

    private fun setGridExpanded(expanded: Boolean) {
        isGridExpanded = expanded && displayedCandidates.isNotEmpty()
        if (!::candidateGrid.isInitialized) return
        candidateStrip.setExpanded(isGridExpanded)
        if (isGridExpanded) {
            candidateGrid.layoutParams = candidateGrid.layoutParams.apply {
                height = keyboardView.height.coerceAtLeast((200 * resources.displayMetrics.density).toInt())
            }
            candidateGrid.setCandidates(displayedCandidates)
            candidateGrid.visibility = View.VISIBLE
            keyboardView.visibility = View.INVISIBLE
        } else {
            candidateGrid.visibility = View.GONE
            keyboardView.visibility = View.VISIBLE
        }
    }

    private fun commitPendingComposition() {
        if (!ChiaKeyNative.isReady() || !ChiaKeyNative.isComposing()) return
        val committed = ChiaKeyNative.commitComposition()
        if (committed.isNotEmpty()) {
            currentInputConnection?.commitText(committed, 1)
        }
        currentInputConnection?.finishComposingText()
    }

    private fun moveCursorBy(deltaSteps: Int) {
        if (deltaSteps == 0) return
        if (mode == KeyboardMode.ZHUYIN && ChiaKeyNative.isReady() && ChiaKeyNative.isComposing()) {
            val key = if (deltaSteps < 0) ChiaKeyNative.KEY_LEFT else ChiaKeyNative.KEY_RIGHT
            repeat(kotlin.math.abs(deltaSteps)) {
                ChiaKeyNative.handleKey(key)
            }
            syncEngineState()
            return
        }
        val keyEventCode = if (deltaSteps < 0) KeyEvent.KEYCODE_DPAD_LEFT else KeyEvent.KEYCODE_DPAD_RIGHT
        repeat(kotlin.math.abs(deltaSteps)) {
            sendDownUpKeyEvents(keyEventCode)
        }
    }

    private fun resolveEnterLabel(info: EditorInfo?): String {
        if (info == null) return "↵"
        return when (info.imeOptions and EditorInfo.IME_MASK_ACTION) {
            EditorInfo.IME_ACTION_SEARCH -> "搜尋"
            EditorInfo.IME_ACTION_SEND -> "傳送"
            EditorInfo.IME_ACTION_GO -> "前往"
            EditorInfo.IME_ACTION_NEXT -> "下一項"
            EditorInfo.IME_ACTION_DONE -> "完成"
            else -> "↵"
        }
    }

    private fun isPasswordInputType(info: EditorInfo?): Boolean {
        if (info == null) return false
        val type = info.inputType
        val cls = type and InputType.TYPE_MASK_CLASS
        val variation = type and InputType.TYPE_MASK_VARIATION
        return (cls == InputType.TYPE_CLASS_TEXT && (
            variation == InputType.TYPE_TEXT_VARIATION_PASSWORD ||
                variation == InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD ||
                variation == InputType.TYPE_TEXT_VARIATION_WEB_PASSWORD
            )) || (cls == InputType.TYPE_CLASS_NUMBER && variation == InputType.TYPE_NUMBER_VARIATION_PASSWORD)
    }

    private fun isLatinOnlyInputType(info: EditorInfo?): Boolean {
        if (info == null) return false
        val cls = info.inputType and InputType.TYPE_MASK_CLASS
        val variation = info.inputType and InputType.TYPE_MASK_VARIATION
        return cls == InputType.TYPE_CLASS_TEXT && (
            variation == InputType.TYPE_TEXT_VARIATION_EMAIL_ADDRESS ||
                variation == InputType.TYPE_TEXT_VARIATION_WEB_EMAIL_ADDRESS ||
                variation == InputType.TYPE_TEXT_VARIATION_URI
            )
    }

    companion object {
        private const val DOUBLE_TAP_MS = 350L
    }
}
