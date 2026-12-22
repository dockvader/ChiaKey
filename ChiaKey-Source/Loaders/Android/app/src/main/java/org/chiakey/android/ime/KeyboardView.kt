package org.chiakey.android.ime

import android.content.Context
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.RectF
import android.graphics.Typeface
import android.os.Handler
import android.os.Looper
import android.util.AttributeSet
import android.util.TypedValue
import android.view.Gravity
import android.view.HapticFeedbackConstants
import android.view.MotionEvent
import android.view.SoundEffectConstants
import android.view.View
import android.view.ViewGroup
import android.widget.PopupWindow
import android.widget.TextView
import androidx.core.content.ContextCompat
import org.chiakey.android.R
import kotlin.math.abs

/**
 * Custom Gboard-style keyboard view supporting multi-touch key presses, key preview popups,
 * long-press secondary characters, repeating backspace, and horizontal spacebar cursor swipe.
 */
class KeyboardView @JvmOverloads constructor(
    context: Context,
    attrs: AttributeSet? = null,
    defStyleAttr: Int = 0
) : View(context, attrs, defStyleAttr) {

    interface Listener {
        fun onKeyTap(spec: KeySpec, isLongPress: Boolean)
        fun onBackspaceRepeat()
        fun onSpaceCursorMove(deltaSteps: Int)
    }

    private data class KeyBounds(val spec: KeySpec, val rect: RectF, val hitRect: RectF)

    var listener: Listener? = null
    var hapticEnabled: Boolean = true
    var soundEnabled: Boolean = false
    var popupEnabled: Boolean = true
    var spaceSwipeEnabled: Boolean = true
    var enterLabel: String = "↵"
        set(value) {
            field = value
            invalidate()
        }
    var shiftState: KeyboardMode = KeyboardMode.ENGLISH_LOWER
        set(value) {
            field = value
            invalidate()
        }
    var heightScale: Float = 1.0f
        set(value) {
            field = value.coerceIn(0.85f, 1.25f)
            requestLayout()
        }

    private var rows: List<KeyboardRow> = KeyboardLayouts.zhuyin
    private val keyBoundsList = mutableListOf<KeyBounds>()
    private val activePointers = mutableMapOf<Int, KeyBounds>()
    private val longPressTriggered = mutableSetOf<Int>()
    private val handler = Handler(Looper.getMainLooper())

    private var spacePointerId: Int = -1
    private var spaceStartX: Float = 0f
    private var spaceAccumulatedSteps: Int = 0
    private var spaceSwiped: Boolean = false

    private var backspacePointerId: Int = -1
    private var backspaceStartX: Float = 0f
    private var backspaceSwipeSteps: Int = 0
    private var backspaceActive = false
    private val backspaceRepeatRunnable = object : Runnable {
        override fun run() {
            if (!backspaceActive) return
            listener?.onBackspaceRepeat()
            performFeedback(light = true)
            handler.postDelayed(this, BACKSPACE_REPEAT_MS)
        }
    }

    private val longPressRunnables = mutableMapOf<Int, Runnable>()

    private val iconBackspace by lazy { ContextCompat.getDrawable(context, R.drawable.ic_backspace)?.mutate() }
    private val iconGlobe by lazy { ContextCompat.getDrawable(context, R.drawable.ic_globe)?.mutate() }
    private val iconShift by lazy { ContextCompat.getDrawable(context, R.drawable.ic_shift)?.mutate() }
    private val iconShiftFilled by lazy { ContextCompat.getDrawable(context, R.drawable.ic_shift_filled)?.mutate() }
    private val iconEnter by lazy { ContextCompat.getDrawable(context, R.drawable.ic_enter)?.mutate() }

    private val keyBgPaint = Paint(Paint.ANTI_ALIAS_FLAG)
    private val keyShadowPaint = Paint(Paint.ANTI_ALIAS_FLAG)
    private val textPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        textAlign = Paint.Align.CENTER
        typeface = Typeface.create(Typeface.DEFAULT, Typeface.NORMAL)
    }
    private val hintPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        textAlign = Paint.Align.RIGHT
    }
    private val spaceLabelPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        textAlign = Paint.Align.CENTER
    }

    private var popupWindow: PopupWindow? = null
    private var popupText: TextView? = null

    private val dp = resources.displayMetrics.density
    private val cornerRadius = 6f * dp
    private val keyGapX = 4.5f * dp
    private val keyGapY = 7f * dp
    private val sidePadding = 3.5f * dp
    private val topPadding = 6f * dp
    private val bottomPadding = 8f * dp
    private val spaceSwipeStepPx = 14f * dp

    private var colorBoardBg = 0
    private var colorKeyBg = 0
    private var colorKeyPressed = 0
    private var colorFuncKeyBg = 0
    private var colorFuncKeyPressed = 0
    private var colorAccentKeyBg = 0
    private var colorAccentKeyPressed = 0
    private var colorKeyText = 0
    private var colorFuncKeyText = 0
    private var colorAccentKeyText = 0
    private var colorHintText = 0
    private var colorShadow = 0

    init {
        refreshColors()
    }

    fun refreshColors() {
        colorBoardBg = ContextCompat.getColor(context, R.color.kb_background)
        colorKeyBg = ContextCompat.getColor(context, R.color.kb_key_bg)
        colorKeyPressed = ContextCompat.getColor(context, R.color.kb_key_pressed)
        colorFuncKeyBg = ContextCompat.getColor(context, R.color.kb_func_key_bg)
        colorFuncKeyPressed = ContextCompat.getColor(context, R.color.kb_func_key_pressed)
        colorAccentKeyBg = ContextCompat.getColor(context, R.color.kb_accent_key_bg)
        colorAccentKeyPressed = ContextCompat.getColor(context, R.color.kb_accent_key_pressed)
        colorKeyText = ContextCompat.getColor(context, R.color.kb_key_text)
        colorFuncKeyText = ContextCompat.getColor(context, R.color.kb_func_key_text)
        colorAccentKeyText = ContextCompat.getColor(context, R.color.kb_accent_key_text)
        colorHintText = ContextCompat.getColor(context, R.color.kb_hint_text)
        colorShadow = ContextCompat.getColor(context, R.color.kb_key_shadow)
        setBackgroundColor(colorBoardBg)
        invalidate()
    }

    fun setRows(newRows: List<KeyboardRow>) {
        cancelAllPointers()
        rows = newRows
        requestLayout()
        computeKeyBounds(width, height)
        invalidate()
    }

    override fun onMeasure(widthMeasureSpec: Int, heightMeasureSpec: Int) {
        val w = MeasureSpec.getSize(widthMeasureSpec)
        val baseRowHeightDp = if (rows.size >= 5) 45f else 54f
        val desiredHeight = (baseRowHeightDp * rows.size * heightScale * dp + topPadding + bottomPadding).toInt()
        setMeasuredDimension(w, resolveSize(desiredHeight, heightMeasureSpec))
    }

    override fun onSizeChanged(w: Int, h: Int, oldw: Int, oldh: Int) {
        super.onSizeChanged(w, h, oldw, oldh)
        computeKeyBounds(w, h)
    }

    private fun computeKeyBounds(w: Int, h: Int) {
        keyBoundsList.clear()
        if (w <= 0 || h <= 0 || rows.isEmpty()) return

        val availH = (h - topPadding - bottomPadding).coerceAtLeast(1f)
        val rowH = availH / rows.size
        val contentW = (w - sidePadding * 2).coerceAtLeast(1f)

        rows.forEachIndexed { rowIdx, row ->
            val padX = contentW * row.horizontalPaddingFraction
            val usableW = (contentW - padX * 2).coerceAtLeast(1f)
            val totalWeight = row.keys.sumOf { it.weight.toDouble() }.toFloat().coerceAtLeast(1f)
            var x = sidePadding + padX
            val y = topPadding + rowIdx * rowH

            row.keys.forEach { spec ->
                val keyW = usableW * (spec.weight / totalWeight)
                val visualRect = RectF(
                    x + keyGapX * 0.5f,
                    y + keyGapY * 0.5f,
                    x + keyW - keyGapX * 0.5f,
                    y + rowH - keyGapY * 0.5f
                )
                val hitRect = RectF(x, y, x + keyW, y + rowH)
                keyBoundsList += KeyBounds(spec, visualRect, hitRect)
                x += keyW
            }
        }
    }

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)
        val pressedSpecs = activePointers.values.map { it.spec }.toSet()

        for (kb in keyBoundsList) {
            val spec = kb.spec
            val r = kb.rect
            val isPressed = spec in pressedSpecs

            // Subtle Gboard key drop shadow
            keyShadowPaint.color = colorShadow
            canvas.drawRoundRect(r.left, r.top + 1.2f * dp, r.right, r.bottom + 1.2f * dp, cornerRadius, cornerRadius, keyShadowPaint)

            keyBgPaint.color = when {
                spec.isAccent -> if (isPressed) colorAccentKeyPressed else colorAccentKeyBg
                spec.isFunctional -> if (isPressed) colorFuncKeyPressed else colorFuncKeyBg
                else -> if (isPressed) colorKeyPressed else colorKeyBg
            }
            val pillRadius = if (spec.isAccent) r.height() * 0.42f else cornerRadius
            canvas.drawRoundRect(r, pillRadius, pillRadius, keyBgPaint)

            val cx = r.centerX()
            val cy = r.centerY()

            when (spec.type) {
                KeyType.SPACE -> {
                    spaceLabelPaint.color = colorHintText
                    spaceLabelPaint.textSize = 13f * dp
                    val fm = spaceLabelPaint.fontMetrics
                    canvas.drawText(spec.label, cx, cy - (fm.ascent + fm.descent) * 0.5f, spaceLabelPaint)
                    val hint = spec.hint
                    if (!hint.isNullOrEmpty()) {
                        hintPaint.color = colorHintText
                        hintPaint.textSize = 10f * dp
                        canvas.drawText(hint, r.right - 6f * dp, r.top + 12f * dp, hintPaint)
                    }
                }
                KeyType.ENTER -> {
                    if (enterLabel.length > 1) {
                        textPaint.color = colorAccentKeyText
                        textPaint.textSize = 13.5f * dp
                        textPaint.typeface = Typeface.create(Typeface.DEFAULT, Typeface.BOLD)
                        val fm = textPaint.fontMetrics
                        canvas.drawText(enterLabel, cx, cy - (fm.ascent + fm.descent) * 0.5f, textPaint)
                        textPaint.typeface = Typeface.create(Typeface.DEFAULT, Typeface.NORMAL)
                    } else {
                        drawCenteredIcon(canvas, iconEnter, cx, cy, 22f * dp, colorAccentKeyText)
                    }
                }
                KeyType.BACKSPACE -> {
                    drawCenteredIcon(canvas, iconBackspace, cx, cy, 21f * dp, colorFuncKeyText)
                }
                KeyType.GLOBE -> {
                    drawCenteredIcon(canvas, iconGlobe, cx, cy, 20f * dp, colorFuncKeyText)
                }
                KeyType.SHIFT -> {
                    val icon = when (shiftState) {
                        KeyboardMode.ENGLISH_SHIFT, KeyboardMode.ENGLISH_CAPS -> iconShiftFilled
                        else -> iconShift
                    }
                    val tint = if (shiftState == KeyboardMode.ENGLISH_CAPS) colorAccentKeyBg else colorFuncKeyText
                    drawCenteredIcon(canvas, icon, cx, cy, 21f * dp, tint)
                }
                else -> {
                    val displayLabel = spec.label
                    textPaint.color = if (spec.isFunctional) colorFuncKeyText else colorKeyText
                    textPaint.textSize = when {
                        spec.type == KeyType.SWITCH_SYMBOLS ||
                            spec.type == KeyType.SWITCH_SYMBOLS_2 ||
                            spec.type == KeyType.SWITCH_ALPHA -> 13.5f * dp
                        spec.type == KeyType.BOPOMOFO -> 18.5f * dp
                        displayLabel.length > 1 -> 15f * dp
                        else -> 21f * dp
                    }
                    val fm = textPaint.fontMetrics
                    canvas.drawText(displayLabel, cx, cy - (fm.ascent + fm.descent) * 0.5f, textPaint)

                    val hint = spec.hint
                    if (!hint.isNullOrEmpty()) {
                        hintPaint.color = colorHintText
                        hintPaint.textSize = 9.5f * dp
                        canvas.drawText(hint, r.right - 3.5f * dp, r.top + 11f * dp, hintPaint)
                    }
                }
            }
        }
    }

    private fun drawCenteredIcon(
        canvas: Canvas,
        drawable: android.graphics.drawable.Drawable?,
        cx: Float,
        cy: Float,
        sizePx: Float,
        tint: Int
    ) {
        drawable ?: return
        val half = (sizePx * 0.5f).toInt()
        drawable.setBounds(cx.toInt() - half, cy.toInt() - half, cx.toInt() + half, cy.toInt() + half)
        drawable.setTint(tint)
        drawable.draw(canvas)
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        val actionIndex = event.actionIndex
        val pointerId = event.getPointerId(actionIndex)

        when (event.actionMasked) {
            MotionEvent.ACTION_DOWN, MotionEvent.ACTION_POINTER_DOWN -> {
                val x = event.getX(actionIndex)
                val y = event.getY(actionIndex)
                val hit = findKey(x, y) ?: return true

                activePointers[pointerId] = hit
                performFeedback(light = false)

                if (hit.spec.type == KeyType.BACKSPACE) {
                    backspaceActive = true
                    backspacePointerId = pointerId
                    backspaceStartX = x
                    backspaceSwipeSteps = 0
                    listener?.onKeyTap(hit.spec, isLongPress = false)
                    handler.removeCallbacks(backspaceRepeatRunnable)
                    handler.postDelayed(backspaceRepeatRunnable, BACKSPACE_INITIAL_DELAY_MS)
                } else if (hit.spec.type == KeyType.SPACE) {
                    spacePointerId = pointerId
                    spaceStartX = x
                    spaceAccumulatedSteps = 0
                    spaceSwiped = false
                    val longPressOut = hit.spec.longPressOutput
                    if (!longPressOut.isNullOrEmpty()) {
                        val r = Runnable {
                            if (!spaceSwiped) {
                                longPressTriggered += pointerId
                                performFeedback(light = true)
                                listener?.onKeyTap(hit.spec, isLongPress = true)
                            }
                        }
                        longPressRunnables[pointerId] = r
                        handler.postDelayed(r, LONG_PRESS_MS)
                    }
                } else {
                    if (popupEnabled && !hit.spec.isFunctional) {
                        showPopup(hit)
                    }
                    val longPressOut = hit.spec.longPressOutput
                    if (!longPressOut.isNullOrEmpty()) {
                        val r = Runnable {
                            longPressTriggered += pointerId
                            dismissPopup()
                            performFeedback(light = true)
                            listener?.onKeyTap(hit.spec, isLongPress = true)
                        }
                        longPressRunnables[pointerId] = r
                        handler.postDelayed(r, LONG_PRESS_MS)
                    }
                }
                invalidate()
                return true
            }

            MotionEvent.ACTION_MOVE -> {
                if (backspacePointerId != -1) {
                    val idx = event.findPointerIndex(backspacePointerId)
                    if (idx >= 0) {
                        val dxLeft = backspaceStartX - event.getX(idx)
                        if (dxLeft >= spaceSwipeStepPx * 1.4f) {
                            // User is swiping left from Backspace: switch from timer repeat to swipe delete.
                            handler.removeCallbacks(backspaceRepeatRunnable)
                            val steps = (dxLeft / (spaceSwipeStepPx * 1.4f)).toInt()
                            if (steps > backspaceSwipeSteps) {
                                repeat(steps - backspaceSwipeSteps) {
                                    listener?.onBackspaceRepeat()
                                }
                                backspaceSwipeSteps = steps
                                performFeedback(light = true)
                            }
                        }
                    }
                }
                if (spacePointerId != -1 && spaceSwipeEnabled) {
                    val idx = event.findPointerIndex(spacePointerId)
                    if (idx >= 0) {
                        val dx = event.getX(idx) - spaceStartX
                        val totalSteps = (dx / spaceSwipeStepPx).toInt()
                        if (abs(dx) >= spaceSwipeStepPx * 0.6f) {
                            cancelLongPress(spacePointerId)
                        }
                        if (totalSteps != spaceAccumulatedSteps) {
                            if (abs(dx) >= spaceSwipeStepPx) spaceSwiped = true
                            val delta = totalSteps - spaceAccumulatedSteps
                            spaceAccumulatedSteps = totalSteps
                            listener?.onSpaceCursorMove(delta)
                            performFeedback(light = true)
                        }
                    }
                }
                return true
            }

            MotionEvent.ACTION_UP, MotionEvent.ACTION_POINTER_UP -> {
                val kb = activePointers.remove(pointerId)
                cancelLongPress(pointerId)
                dismissPopup()

                if (kb != null) {
                    when (kb.spec.type) {
                        KeyType.BACKSPACE -> {
                            stopBackspaceRepeat()
                            if (pointerId == backspacePointerId) backspacePointerId = -1
                        }
                        KeyType.SPACE -> {
                            val wasSwiped = spaceSwiped && pointerId == spacePointerId
                            val wasLong = longPressTriggered.remove(pointerId)
                            if (pointerId == spacePointerId) spacePointerId = -1
                            if (!wasSwiped && !wasLong) {
                                listener?.onKeyTap(kb.spec, isLongPress = false)
                            }
                        }
                        else -> {
                            if (!longPressTriggered.remove(pointerId)) {
                                listener?.onKeyTap(kb.spec, isLongPress = false)
                            }
                        }
                    }
                }
                invalidate()
                return true
            }

            MotionEvent.ACTION_CANCEL -> {
                cancelAllPointers()
                invalidate()
                return true
            }
        }
        return super.onTouchEvent(event)
    }

    private fun cancelLongPress(pointerId: Int) {
        longPressRunnables.remove(pointerId)?.let { handler.removeCallbacks(it) }
    }

    private fun stopBackspaceRepeat() {
        backspaceActive = false
        handler.removeCallbacks(backspaceRepeatRunnable)
    }

    private fun cancelAllPointers() {
        longPressRunnables.values.forEach { handler.removeCallbacks(it) }
        longPressRunnables.clear()
        longPressTriggered.clear()
        activePointers.clear()
        stopBackspaceRepeat()
        backspacePointerId = -1
        spacePointerId = -1
        spaceSwiped = false
        dismissPopup()
    }

    private fun findKey(x: Float, y: Float): KeyBounds? {
        for (kb in keyBoundsList) {
            if (kb.hitRect.contains(x, y)) return kb
        }
        return keyBoundsList.minByOrNull { kb ->
            val dx = kb.rect.centerX() - x
            val dy = kb.rect.centerY() - y
            dx * dx + dy * dy
        }
    }

    private fun performFeedback(light: Boolean) {
        if (hapticEnabled) {
            performHapticFeedback(
                if (light) HapticFeedbackConstants.CLOCK_TICK else HapticFeedbackConstants.KEYBOARD_TAP,
                HapticFeedbackConstants.FLAG_IGNORE_VIEW_SETTING
            )
        }
        if (soundEnabled && !light) {
            playSoundEffect(SoundEffectConstants.CLICK)
        }
    }

    private fun showPopup(kb: KeyBounds) {
        val text = kb.spec.label
        if (text.isEmpty() || !isAttachedToWindow || windowToken == null) return

        if (popupWindow == null) {
            val tv = TextView(context).apply {
                gravity = Gravity.CENTER
                setTextSize(TypedValue.COMPLEX_UNIT_DIP, 28f)
                setTextColor(colorKeyText)
                background = ContextCompat.getDrawable(context, R.drawable.key_popup_bg)
            }
            popupText = tv
            popupWindow = PopupWindow(
                tv,
                (52 * dp).toInt(),
                (60 * dp).toInt(),
                false
            ).apply {
                isTouchable = false
                isClippingEnabled = false
                elevation = 8 * dp
            }
        }

        val tv = popupText ?: return
        val pw = popupWindow ?: return
        tv.text = text
        tv.setTextColor(colorKeyText)

        val loc = IntArray(2)
        getLocationInWindow(loc)
        val x = (loc[0] + kb.rect.centerX() - pw.width * 0.5f).toInt()
        val y = (loc[1] + kb.rect.top - pw.height - 4 * dp).toInt()

        try {
            if (pw.isShowing) {
                pw.update(x, y, pw.width, pw.height)
            } else {
                pw.showAtLocation(this, Gravity.NO_GRAVITY, x, y)
            }
        } catch (_: Exception) {
            // Ignore window token race on rapid dismiss
        }
    }

    private fun dismissPopup() {
        try {
            popupWindow?.dismiss()
        } catch (_: Exception) {
        }
    }

    override fun onDetachedFromWindow() {
        cancelAllPointers()
        super.onDetachedFromWindow()
    }

    companion object {
        private const val LONG_PRESS_MS = 380L
        private const val BACKSPACE_INITIAL_DELAY_MS = 420L
        private const val BACKSPACE_REPEAT_MS = 55L
    }
}
