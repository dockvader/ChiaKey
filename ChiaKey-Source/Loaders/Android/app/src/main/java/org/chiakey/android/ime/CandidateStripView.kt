package org.chiakey.android.ime

import android.content.Context
import android.graphics.Typeface
import android.util.AttributeSet
import android.util.TypedValue
import android.view.Gravity
import android.view.View
import android.widget.HorizontalScrollView
import android.widget.ImageButton
import android.widget.LinearLayout
import android.widget.TextView
import androidx.core.content.ContextCompat
import org.chiakey.android.R

/**
 * Gboard-style top bar above the keyboard.
 *
 * Shows either:
 * 1. Quick toolbar (Settings, mode label, hide keyboard) when idle with no suggestions.
 * 2. Scrollable candidates / associated phrases strip with an expand chevron.
 */
class CandidateStripView @JvmOverloads constructor(
    context: Context,
    attrs: AttributeSet? = null,
    defStyleAttr: Int = 0
) : LinearLayout(context, attrs, defStyleAttr) {

    interface Listener {
        fun onCandidateClicked(index: Int, text: String)
        fun onToggleExpand()
        fun onOpenSettings()
        fun onHideKeyboard()
        fun onToggleLanguage()
        fun onToggleEmoji()
    }

    var listener: Listener? = null

    private val dp = resources.displayMetrics.density
    private val toolbarContainer: LinearLayout
    private val candidatesContainer: LinearLayout
    private val scrollView: HorizontalScrollView
    private val chipsRow: LinearLayout
    private val expandButton: ImageButton
    private val modeBadge: TextView

    private var expanded = false
    private var colorText: Int = 0
    private var colorHighlight: Int = 0
    private var colorDivider: Int = 0
    private var colorHint: Int = 0

    init {
        orientation = HORIZONTAL
        gravity = Gravity.CENTER_VERTICAL
        refreshColors()

        // --- Idle toolbar ---
        toolbarContainer = LinearLayout(context).apply {
            orientation = HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            layoutParams = LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT)
            setPadding((6 * dp).toInt(), 0, (6 * dp).toInt(), 0)
        }

        val settingsBtn = makeIconButton(R.drawable.ic_settings, "設定") {
            listener?.onOpenSettings()
        }
        val emojiBtn = makeIconButton(R.drawable.ic_emoji, "表情符號") {
            listener?.onToggleEmoji()
        }
        modeBadge = TextView(context).apply {
            text = "千秋注音"
            setTextSize(TypedValue.COMPLEX_UNIT_DIP, 13f)
            setTextColor(colorHint)
            gravity = Gravity.CENTER
            layoutParams = LayoutParams(0, LayoutParams.MATCH_PARENT, 1f)
            setOnClickListener { listener?.onToggleLanguage() }
        }
        val hideBtn = makeIconButton(R.drawable.ic_keyboard_hide, "收起鍵盤") {
            listener?.onHideKeyboard()
        }

        toolbarContainer.addView(settingsBtn)
        toolbarContainer.addView(emojiBtn)
        toolbarContainer.addView(modeBadge)
        toolbarContainer.addView(hideBtn)

        // --- Candidates / associated phrases strip ---
        candidatesContainer = LinearLayout(context).apply {
            orientation = HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            layoutParams = LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT)
            visibility = GONE
        }

        scrollView = HorizontalScrollView(context).apply {
            isHorizontalScrollBarEnabled = false
            layoutParams = LayoutParams(0, LayoutParams.MATCH_PARENT, 1f)
        }
        chipsRow = LinearLayout(context).apply {
            orientation = HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            layoutParams = LayoutParams(LayoutParams.WRAP_CONTENT, LayoutParams.MATCH_PARENT)
        }
        scrollView.addView(chipsRow)

        expandButton = makeIconButton(R.drawable.ic_expand_more, "展開候選字") {
            listener?.onToggleExpand()
        }

        candidatesContainer.addView(scrollView)
        candidatesContainer.addView(expandButton)

        addView(toolbarContainer)
        addView(candidatesContainer)
    }

    fun refreshColors() {
        colorText = ContextCompat.getColor(context, R.color.kb_key_text)
        colorHighlight = ContextCompat.getColor(context, R.color.kb_accent_key_bg)
        colorDivider = ContextCompat.getColor(context, R.color.kb_strip_divider)
        colorHint = ContextCompat.getColor(context, R.color.kb_hint_text)
        setBackgroundColor(ContextCompat.getColor(context, R.color.kb_background))
    }

    fun setModeLabel(label: String) {
        modeBadge.text = label
    }

    fun setExpanded(isExpanded: Boolean) {
        expanded = isExpanded
        expandButton.setImageResource(
            if (isExpanded) R.drawable.ic_expand_less else R.drawable.ic_expand_more
        )
    }

    fun showIdleToolbar() {
        chipsRow.removeAllViews()
        candidatesContainer.visibility = GONE
        toolbarContainer.visibility = VISIBLE
    }

    fun showCandidates(
        items: List<String>,
        highlightedIndex: Int = -1,
        isAssociation: Boolean = false
    ) {
        if (items.isEmpty()) {
            showIdleToolbar()
            return
        }

        toolbarContainer.visibility = GONE
        candidatesContainer.visibility = VISIBLE
        chipsRow.removeAllViews()

        items.forEachIndexed { idx, word ->
            if (idx > 0) {
                val divider = View(context).apply {
                    layoutParams = LayoutParams((1 * dp).toInt().coerceAtLeast(1), (18 * dp).toInt())
                    setBackgroundColor(colorDivider)
                }
                chipsRow.addView(divider)
            }

            val chip = TextView(context).apply {
                text = word
                setTextSize(TypedValue.COMPLEX_UNIT_DIP, 17f)
                gravity = Gravity.CENTER
                minWidth = (52 * dp).toInt()
                setPadding((14 * dp).toInt(), 0, (14 * dp).toInt(), 0)
                layoutParams = LayoutParams(LayoutParams.WRAP_CONTENT, LayoutParams.MATCH_PARENT)
                val highlighted = idx == highlightedIndex
                setTextColor(if (highlighted) colorHighlight else colorText)
                typeface = if (highlighted || (isAssociation && idx == 0)) {
                    Typeface.create(Typeface.DEFAULT, Typeface.BOLD)
                } else {
                    Typeface.create(Typeface.DEFAULT, Typeface.NORMAL)
                }
                val outValue = TypedValue()
                context.theme.resolveAttribute(android.R.attr.selectableItemBackground, outValue, true)
                setBackgroundResource(outValue.resourceId)
                setOnClickListener { listener?.onCandidateClicked(idx, word) }
            }
            chipsRow.addView(chip)
        }

        expandButton.visibility = if (items.size > 3) VISIBLE else INVISIBLE
        scrollView.post { scrollView.scrollTo(0, 0) }
    }

    private fun makeIconButton(resId: Int, desc: String, onClick: () -> Unit): ImageButton {
        return ImageButton(context).apply {
            setImageResource(resId)
            contentDescription = desc
            val outValue = TypedValue()
            context.theme.resolveAttribute(android.R.attr.selectableItemBackgroundBorderless, outValue, true)
            setBackgroundResource(outValue.resourceId)
            setColorFilter(colorHint)
            layoutParams = LayoutParams((44 * dp).toInt(), LayoutParams.MATCH_PARENT)
            setOnClickListener { onClick() }
        }
    }
}
