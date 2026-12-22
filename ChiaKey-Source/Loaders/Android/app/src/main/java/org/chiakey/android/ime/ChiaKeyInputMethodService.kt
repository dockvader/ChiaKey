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
import android.widget.HorizontalScrollView
import android.widget.TextView
import androidx.core.content.ContextCompat
import androidx.core.view.ViewCompat
import androidx.core.view.WindowInsetsCompat
import org.chiakey.android.ChiaKeyApplication
import org.chiakey.android.R
import org.chiakey.android.SettingsActivity
import org.chiakey.android.core.BopomofoKeyMap
import org.chiakey.android.core.ChiaKeyNative
import org.chiakey.android.core.EngineState

/**
 * Android InputMethodService implementing a Gboard Taiwan Zhuyin / English / Symbols / Emoji
 * keyboard backed by ChiaKeyCore, FastZhuyinIndex (beam Viterbi DP + bigrams.ckb), and
 * context-aware next-word predictions (bigrams.ckb + associated_phrases).
 */
class ChiaKeyInputMethodService : InputMethodService() {

    private lateinit var app: ChiaKeyApplication
    private lateinit var rootView: View
    private lateinit var zhuyinPreviewScroll: HorizontalScrollView
    private lateinit var zhuyinPreviewText: TextView
    private lateinit var candidateStrip: CandidateStripView
    private lateinit var keyboardView: KeyboardView
    private lateinit var candidateGrid: CandidateGridView
    private lateinit var emojiPanel: EmojiPanelView

    private var mode: KeyboardMode = KeyboardMode.ZHUYIN
    private var lastAlphaMode: KeyboardMode = KeyboardMode.ZHUYIN
    private var lastShiftTapTime: Long = 0L
    private var lastEnglishSpaceTapTime: Long = 0L
    private var currentPasswordField: Boolean = false
    private var currentIncognito: Boolean = false

    private var showingAssociations: Boolean = false
    private var displayedCandidates: List<String> = emptyList()
    private var isGridExpanded: Boolean = false
    private var isEmojiOpen: Boolean = false

    // Tracks the last committed Chinese word for bigrams.ckb context ranking.
    private var lastCommittedContext: String = ""

    // Fast-Zhuyin (快拼) composing state
    private val fastZhuyinBuffer = StringBuilder()
    private var fastSyllableTexts: List<String> = emptyList()
    private var fastConsumedCounts: IntArray = IntArray(0)
    private var fastBestPreview: String = ""

    private val isFastZhuyinActive: Boolean
        get() = app.prefs.fastZhuyinEnabled && !currentPasswordField && ChiaKeyNative.isReady()

    private val shouldLearn: Boolean
        get() = app.prefs.learningEnabled && !currentPasswordField && !currentIncognito

    override fun onCreate() {
        super.onCreate()
        app = application as ChiaKeyApplication
        mode = if (app.prefs.lastUsedChinese) KeyboardMode.ZHUYIN else KeyboardMode.ENGLISH_LOWER
        lastAlphaMode = mode
    }

    override fun onCreateInputView(): View {
        val root = layoutInflater.inflate(R.layout.keyboard_root, null)
        rootView = root
        zhuyinPreviewScroll = root.findViewById(R.id.zhuyin_preview_scroll)
        zhuyinPreviewText = root.findViewById(R.id.txt_zhuyin_preview)
        candidateStrip = root.findViewById(R.id.candidate_strip)
        keyboardView = root.findViewById(R.id.keyboard_view)
        candidateGrid = root.findViewById(R.id.candidate_grid)
        emojiPanel = root.findViewById(R.id.emoji_panel)

        // Ensure bottom keyboard keys never sit behind Android's gesture navigation bar.
        ViewCompat.setOnApplyWindowInsetsListener(root) { v, insets ->
            val navBarBottom = insets.getInsets(WindowInsetsCompat.Type.navigationBars()).bottom
            v.setPadding(v.paddingLeft, v.paddingTop, v.paddingRight, navBarBottom)
            insets
        }

        zhuyinPreviewText.setOnClickListener {
            if (fastZhuyinBuffer.isNotEmpty()) {
                val raw = fastZhuyinBuffer.toString()
                clearFastZhuyin()
                currentInputConnection?.commitText(raw, 1)
                currentInputConnection?.finishComposingText()
                lastCommittedContext = ""
                clearAssociations()
            }
        }

        candidateStrip.listener = object : CandidateStripView.Listener {
            override fun onCandidateClicked(index: Int, text: String) {
                handleCandidateTap(index, text)
            }

            override fun onToggleExpand() {
                setEmojiOpen(false)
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

            override fun onToggleEmoji() {
                commitPendingComposition()
                setGridExpanded(false)
                setEmojiOpen(!isEmojiOpen)
            }
        }

        candidateGrid.onCandidateSelected = { index, text ->
            handleCandidateTap(index, text)
        }

        emojiPanel.onItemSelected = { item ->
            currentInputConnection?.commitText(item, 1)
            lastCommittedContext = ""
        }
        emojiPanel.onClose = {
            setEmojiOpen(false)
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
            learningPaused = !shouldLearn
        )
        ChiaKeyNative.reset()
        clearFastZhuyin()
        lastCommittedContext = ""
        showingAssociations = false
        displayedCandidates = emptyList()
        setEmojiOpen(false)
        setGridExpanded(false)

        if (currentPasswordField || isLatinOnlyInputType(info)) {
            mode = KeyboardMode.ENGLISH_LOWER
            lastAlphaMode = KeyboardMode.ENGLISH_LOWER
        } else {
            mode = if (app.prefs.lastUsedChinese) {
                KeyboardMode.ZHUYIN
            } else {
                resolveEnglishStartMode()
            }
            lastAlphaMode = mode
        }

        if (::keyboardView.isInitialized) {
            applyPreferencesToViews()
            keyboardView.enterLabel = resolveEnterLabel(info)
            refreshKeyboardLayout()
            updateZhuyinPreviewBar("")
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
            mode == KeyboardMode.ZHUYIN && app.prefs.fastZhuyinEnabled -> "千秋注音（快拼）"
            mode == KeyboardMode.ZHUYIN -> "千秋注音"
            mode == KeyboardMode.SYMBOLS_1 || mode == KeyboardMode.SYMBOLS_2 -> "符號"
            else -> "English"
        }
        candidateStrip.setModeLabel(modeLabel)
    }

    private fun toggleZhuyinEnglish() {
        commitPendingComposition()
        mode = if (lastAlphaMode == KeyboardMode.ZHUYIN) {
            resolveEnglishStartMode()
        } else {
            KeyboardMode.ZHUYIN
        }
        lastAlphaMode = mode
        if (!currentPasswordField) {
            app.prefs.lastUsedChinese = (mode == KeyboardMode.ZHUYIN)
        }
        setEmojiOpen(false)
        setGridExpanded(false)
        clearAssociations()
        refreshKeyboardLayout()
    }

    private fun handleKeyTap(spec: KeySpec, isLongPress: Boolean) {
        val ic = currentInputConnection ?: return

        if (isLongPress && !spec.longPressOutput.isNullOrEmpty()) {
            // Long-press Spacebar in Zhuyin mode inserts explicit 1st tone (ˉ) instead of space.
            if (spec.type == KeyType.SPACE && mode == KeyboardMode.ZHUYIN &&
                spec.longPressOutput == "ˉ"
            ) {
                handleBopomofoKey("ˉ")
                return
            }
            commitPendingComposition()
            ic.commitText(spec.longPressOutput, 1)
            lastCommittedContext = ""
            clearAssociations()
            return
        }

        when (spec.type) {
            KeyType.BOPOMOFO -> handleBopomofoKey(spec.output)
            KeyType.CHAR -> handleCharKey(spec.output)
            KeyType.PUNCT_COMMA, KeyType.PUNCT_PERIOD -> {
                commitPendingComposition()
                ic.commitText(spec.output, 1)
                lastCommittedContext = ""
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
                setEmojiOpen(false)
                setGridExpanded(false)
                refreshKeyboardLayout()
            }
            KeyType.SWITCH_SYMBOLS_2 -> {
                mode = KeyboardMode.SYMBOLS_2
                setEmojiOpen(false)
                setGridExpanded(false)
                refreshKeyboardLayout()
            }
            KeyType.SWITCH_ALPHA -> {
                mode = lastAlphaMode
                setEmojiOpen(false)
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

        if (isFastZhuyinActive) {
            clearAssociations()
            if (BopomofoKeyMap.isTone(symbol)) {
                if (fastZhuyinBuffer.isEmpty()) return
                val lastChar = fastZhuyinBuffer.last().toString()
                if (BopomofoKeyMap.isTone(lastChar)) {
                    fastZhuyinBuffer.setCharAt(fastZhuyinBuffer.length - 1, symbol[0])
                } else {
                    fastZhuyinBuffer.append(symbol)
                }
            } else {
                fastZhuyinBuffer.append(symbol)
            }
            refreshFastZhuyinUi()
            return
        }

        val ascii = BopomofoKeyMap.asciiFor(symbol) ?: return
        clearAssociations()
        ChiaKeyNative.handleAsciiKey(ascii, shift = false)
        syncEngineState()
    }

    private fun refreshFastZhuyinUi() {
        val ic = currentInputConnection ?: return
        val raw = fastZhuyinBuffer.toString()
        if (raw.isEmpty()) {
            clearFastZhuyin()
            ic.finishComposingText()
            displayedCandidates = emptyList()
            setGridExpanded(false)
            candidateStrip.showIdleToolbar()
            return
        }

        val result = ChiaKeyNative.queryFastZhuyin(
            zhuyin = raw,
            prevText = lastCommittedContext,
            limit = 36
        )
        if (result == null) {
            fastSyllableTexts = listOf(raw)
            fastConsumedCounts = IntArray(0)
            fastBestPreview = ""
            updateZhuyinPreviewBar(raw)
            ic.setComposingText(makeUnderlinedText(raw), 1)
            displayedCandidates = emptyList()
            setGridExpanded(false)
            candidateStrip.showIdleToolbar()
            return
        }

        fastSyllableTexts = result.syllableTexts.toList()
        fastConsumedCounts = result.consumedCounts
        fastBestPreview = result.bestPreviewText

        val preview = if (fastSyllableTexts.isNotEmpty()) {
            fastSyllableTexts.joinToString(" ")
        } else {
            raw
        }
        updateZhuyinPreviewBar(preview)

        val composing = if (fastBestPreview.isNotEmpty()) fastBestPreview else raw
        ic.setComposingText(makeUnderlinedText(composing), 1)

        showingAssociations = false
        displayedCandidates = result.candidates.toList()
        if (displayedCandidates.isNotEmpty()) {
            candidateStrip.showCandidates(
                items = displayedCandidates,
                highlightedIndex = 0,
                isAssociation = false
            )
            if (isGridExpanded) {
                candidateGrid.setCandidates(displayedCandidates)
            }
        } else {
            setGridExpanded(false)
            candidateStrip.showIdleToolbar()
        }
    }

    private fun handleCharKey(text: String) {
        commitPendingComposition()
        currentInputConnection?.commitText(text, 1)
        lastCommittedContext = ""
        clearAssociations()
        if (mode == KeyboardMode.ENGLISH_SHIFT) {
            mode = KeyboardMode.ENGLISH_LOWER
            lastAlphaMode = mode
            refreshKeyboardLayout()
        }
    }

    private fun handleSpaceKey() {
        if (mode == KeyboardMode.ZHUYIN && isFastZhuyinActive && fastZhuyinBuffer.isNotEmpty()) {
            if (displayedCandidates.isNotEmpty() && !showingAssociations) {
                handleFastCandidateTap(0, displayedCandidates[0])
            } else {
                commitPendingComposition()
            }
            return
        }
        if (mode == KeyboardMode.ZHUYIN && ChiaKeyNative.isReady() && ChiaKeyNative.isComposing()) {
            ChiaKeyNative.handleKey(ChiaKeyNative.KEY_SPACE, " ")
            syncEngineState()
            return
        }

        val ic = currentInputConnection ?: return
        // Gboard English shortcut: double-tap Space inserts ". " and auto-capitalizes next letter.
        if (mode == KeyboardMode.ENGLISH_LOWER || mode == KeyboardMode.ENGLISH_SHIFT) {
            val now = System.currentTimeMillis()
            if (now - lastEnglishSpaceTapTime < DOUBLE_TAP_MS) {
                val before = ic.getTextBeforeCursor(2, 0)?.toString() ?: ""
                if (before.endsWith(" ") && before.length >= 2 && before[before.length - 2].isLetterOrDigit()) {
                    ic.deleteSurroundingText(1, 0)
                    ic.commitText(". ", 1)
                    lastEnglishSpaceTapTime = 0L
                    if (!currentPasswordField) {
                        mode = KeyboardMode.ENGLISH_SHIFT
                        lastAlphaMode = mode
                        refreshKeyboardLayout()
                    }
                    return
                }
            }
            lastEnglishSpaceTapTime = now
        }

        commitPendingComposition()
        ic.commitText(" ", 1)
        lastCommittedContext = ""
        clearAssociations()
    }

    private fun handleBackspace() {
        if (mode == KeyboardMode.ZHUYIN && isFastZhuyinActive && fastZhuyinBuffer.isNotEmpty()) {
            val len = fastZhuyinBuffer.length
            val prev = Character.codePointBefore(fastZhuyinBuffer, len)
            fastZhuyinBuffer.delete(len - Character.charCount(prev), len)
            refreshFastZhuyinUi()
            return
        }
        if (mode == KeyboardMode.ZHUYIN && ChiaKeyNative.isReady() && ChiaKeyNative.isComposing()) {
            ChiaKeyNative.handleKey(ChiaKeyNative.KEY_BACKSPACE)
            syncEngineState()
            return
        }
        clearAssociations()
        lastCommittedContext = ""
        val ic = currentInputConnection ?: return
        val selected = ic.getSelectedText(0)
        if (!selected.isNullOrEmpty()) {
            ic.commitText("", 1)
        } else {
            ic.deleteSurroundingText(1, 0)
        }
    }

    private fun handleEnterKey() {
        if (mode == KeyboardMode.ZHUYIN && isFastZhuyinActive && fastZhuyinBuffer.isNotEmpty()) {
            commitPendingComposition()
            return
        }
        if (mode == KeyboardMode.ZHUYIN && ChiaKeyNative.isReady() && ChiaKeyNative.isComposing()) {
            ChiaKeyNative.handleKey(ChiaKeyNative.KEY_RETURN)
            syncEngineState()
            return
        }
        clearAssociations()
        lastCommittedContext = ""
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
            lastCommittedContext = text
            if (shouldLearn) ChiaKeyNative.recordUserSelection(text)
            setGridExpanded(false)
            showAssociationsFor(text)
            return
        }
        if (isFastZhuyinActive && fastZhuyinBuffer.isNotEmpty()) {
            handleFastCandidateTap(index, text)
            return
        }
        if (ChiaKeyNative.isReady() && ChiaKeyNative.selectCandidate(index)) {
            setGridExpanded(false)
            syncEngineState()
            if (!ChiaKeyNative.isComposing() && text.isNotEmpty()) {
                lastCommittedContext = text
                showAssociationsFor(text)
            }
        }
    }

    private fun handleFastCandidateTap(index: Int, text: String) {
        val ic = currentInputConnection ?: return
        val consumed = if (index in fastConsumedCounts.indices) {
            fastConsumedCounts[index]
        } else {
            fastSyllableTexts.size
        }

        ic.commitText(text, 1)
        lastCommittedContext = text
        if (shouldLearn) ChiaKeyNative.recordUserSelection(text)
        setGridExpanded(false)

        if (consumed >= fastSyllableTexts.size || fastSyllableTexts.isEmpty()) {
            clearFastZhuyin()
            ic.finishComposingText()
            showAssociationsFor(text)
        } else {
            val remaining = fastSyllableTexts.drop(consumed).joinToString("")
            fastZhuyinBuffer.clear()
            fastZhuyinBuffer.append(remaining)
            refreshFastZhuyinUi()
        }
    }

    private fun syncEngineState() {
        val ic = currentInputConnection ?: return
        val state: EngineState = ChiaKeyNative.snapshot() ?: return

        if (state.committedText.isNotEmpty()) {
            ic.commitText(state.committedText, 1)
            lastCommittedContext = state.committedText
            ChiaKeyNative.acknowledgeCommit()
        }

        updateZhuyinPreviewBar(state.readingText)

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

    private fun updateZhuyinPreviewBar(text: String) {
        if (!::zhuyinPreviewScroll.isInitialized) return
        if (text.isEmpty()) {
            zhuyinPreviewText.text = ""
            zhuyinPreviewScroll.visibility = View.GONE
        } else {
            zhuyinPreviewText.text = text
            zhuyinPreviewScroll.visibility = View.VISIBLE
            zhuyinPreviewScroll.post {
                zhuyinPreviewScroll.fullScroll(View.FOCUS_RIGHT)
            }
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
        if (fastZhuyinBuffer.isEmpty()) {
            displayedCandidates = emptyList()
            if (isGridExpanded) setGridExpanded(false)
            if (::candidateStrip.isInitialized) {
                candidateStrip.showIdleToolbar()
            }
        }
    }

    private fun clearFastZhuyin() {
        fastZhuyinBuffer.clear()
        fastSyllableTexts = emptyList()
        fastConsumedCounts = IntArray(0)
        fastBestPreview = ""
        updateZhuyinPreviewBar("")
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
            if (!isEmojiOpen) keyboardView.visibility = View.VISIBLE
        }
    }

    private fun setEmojiOpen(open: Boolean) {
        isEmojiOpen = open
        if (!::emojiPanel.isInitialized) return
        if (open) {
            emojiPanel.layoutParams = emojiPanel.layoutParams.apply {
                height = keyboardView.height.coerceAtLeast((220 * resources.displayMetrics.density).toInt())
            }
            emojiPanel.visibility = View.VISIBLE
            keyboardView.visibility = View.INVISIBLE
        } else {
            emojiPanel.visibility = View.GONE
            if (!isGridExpanded) keyboardView.visibility = View.VISIBLE
        }
    }

    private fun commitPendingComposition() {
        if (fastZhuyinBuffer.isNotEmpty()) {
            val textToCommit = if (fastBestPreview.isNotEmpty()) {
                fastBestPreview
            } else {
                fastZhuyinBuffer.toString()
            }
            clearFastZhuyin()
            currentInputConnection?.commitText(textToCommit, 1)
            currentInputConnection?.finishComposingText()
            lastCommittedContext = textToCommit
            displayedCandidates = emptyList()
            return
        }
        if (!ChiaKeyNative.isReady() || !ChiaKeyNative.isComposing()) return
        val committed = ChiaKeyNative.commitComposition()
        if (committed.isNotEmpty()) {
            currentInputConnection?.commitText(committed, 1)
            lastCommittedContext = committed
        }
        currentInputConnection?.finishComposingText()
        updateZhuyinPreviewBar("")
    }

    private fun resolveEnglishStartMode(): KeyboardMode {
        if (currentPasswordField) return KeyboardMode.ENGLISH_LOWER
        val before = currentInputConnection?.getTextBeforeCursor(4, 0)?.toString() ?: ""
        return if (before.isEmpty() || before.endsWith("\n") ||
            before.endsWith(". ") || before.endsWith("! ") || before.endsWith("? ")
        ) {
            KeyboardMode.ENGLISH_SHIFT
        } else {
            KeyboardMode.ENGLISH_LOWER
        }
    }

    private fun moveCursorBy(deltaSteps: Int) {
        if (deltaSteps == 0) return
        if (mode == KeyboardMode.ZHUYIN && !isFastZhuyinActive &&
            ChiaKeyNative.isReady() && ChiaKeyNative.isComposing()
        ) {
            val key = if (deltaSteps < 0) ChiaKeyNative.KEY_LEFT else ChiaKeyNative.KEY_RIGHT
            repeat(kotlin.math.abs(deltaSteps)) {
                ChiaKeyNative.handleKey(key)
            }
            syncEngineState()
            return
        }
        if (fastZhuyinBuffer.isNotEmpty()) {
            commitPendingComposition()
        }
        val keyEventCode = if (deltaSteps < 0) KeyEvent.KEYCODE_DPAD_LEFT else KeyEvent.KEYCODE_DPAD_RIGHT
        repeat(kotlin.math.abs(deltaSteps)) {
            sendDownUpKeyEvents(keyEventCode)
        }
    }

    private fun makeUnderlinedText(text: String): CharSequence {
        return SpannableString(text).apply {
            setSpan(UnderlineSpan(), 0, length, Spanned.SPAN_EXCLUSIVE_EXCLUSIVE)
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
