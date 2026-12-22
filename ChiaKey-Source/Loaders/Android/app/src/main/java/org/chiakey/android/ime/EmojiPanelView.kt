package org.chiakey.android.ime

import android.content.Context
import android.util.AttributeSet
import android.util.TypedValue
import android.view.Gravity
import android.view.ViewGroup
import android.widget.LinearLayout
import android.widget.TextView
import androidx.core.content.ContextCompat
import androidx.recyclerview.widget.GridLayoutManager
import androidx.recyclerview.widget.RecyclerView
import org.chiakey.android.R

/**
 * Compact Gboard-style Emoji & Kaomoji panel for quick access from the keyboard toolbar.
 */
class EmojiPanelView @JvmOverloads constructor(
    context: Context,
    attrs: AttributeSet? = null,
    defStyleAttr: Int = 0
) : LinearLayout(context, attrs, defStyleAttr) {

    var onItemSelected: ((String) -> Unit)? = null
    var onClose: (() -> Unit)? = null

    init {
        orientation = VERTICAL
        setBackgroundColor(ContextCompat.getColor(context, R.color.kb_background))
        val dp = resources.displayMetrics.density

        val recycler = RecyclerView(context).apply {
            layoutParams = LayoutParams(LayoutParams.MATCH_PARENT, 0, 1f)
            layoutManager = GridLayoutManager(context, 7)
            val pad = (6 * dp).toInt()
            setPadding(pad, pad, pad, pad)
            clipToPadding = false
            adapter = EmojiAdapter(ITEMS) { item ->
                onItemSelected?.invoke(item)
            }
        }

        val bottomBar = LinearLayout(context).apply {
            orientation = HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            layoutParams = LayoutParams(LayoutParams.MATCH_PARENT, (42 * dp).toInt())
            setPadding((10 * dp).toInt(), 0, (10 * dp).toInt(), 0)
        }

        val backBtn = TextView(context).apply {
            text = "返回鍵盤"
            setTextSize(TypedValue.COMPLEX_UNIT_DIP, 14f)
            setTextColor(ContextCompat.getColor(context, R.color.kb_accent_key_bg))
            gravity = Gravity.CENTER
            setPadding((14 * dp).toInt(), (6 * dp).toInt(), (14 * dp).toInt(), (6 * dp).toInt())
            setBackgroundResource(R.drawable.candidate_cell_bg)
            setOnClickListener { onClose?.invoke() }
        }
        bottomBar.addView(backBtn)

        addView(recycler)
        addView(bottomBar)
    }

    private class EmojiAdapter(
        private val items: List<String>,
        private val onClick: (String) -> Unit
    ) : RecyclerView.Adapter<Holder>() {
        override fun onCreateViewHolder(parent: ViewGroup, viewType: Int): Holder {
            val dp = parent.resources.displayMetrics.density
            val tv = TextView(parent.context).apply {
                layoutParams = RecyclerView.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT,
                    (44 * dp).toInt()
                )
                gravity = Gravity.CENTER
                setTextSize(TypedValue.COMPLEX_UNIT_DIP, 22f)
                val outValue = TypedValue()
                parent.context.theme.resolveAttribute(
                    android.R.attr.selectableItemBackgroundBorderless,
                    outValue,
                    true
                )
                setBackgroundResource(outValue.resourceId)
            }
            return Holder(tv)
        }

        override fun getItemCount(): Int = items.size

        override fun onBindViewHolder(holder: Holder, position: Int) {
            val item = items[position]
            val dp = holder.textView.resources.displayMetrics.density
            holder.textView.text = item
            holder.textView.setTextSize(
                TypedValue.COMPLEX_UNIT_DIP,
                if (item.length > 2 && item.all { it.code < 128 }) 13f else 22f
            )
            holder.textView.setPadding(0, (2 * dp).toInt(), 0, (2 * dp).toInt())
            holder.textView.setOnClickListener { onClick(item) }
        }
    }

    private class Holder(val textView: TextView) : RecyclerView.ViewHolder(textView)

    companion object {
        private val ITEMS = listOf(
            "😀", "😃", "😄", "😁", "😅", "😂", "🤣",
            "😊", "😇", "🥰", "😍", "😘", "😋", "😎",
            "🤔", "🤨", "😐", "🙄", "😮", "😲", "🥺",
            "😢", "😭", "😤", "😡", "🤯", "😴", "🤒",
            "👍", "👎", "👌", "✌️", "🙏", "👏", "🙌",
            "❤️", "🧡", "💛", "💚", "💙", "💜", "💯",
            "🔥", "✨", "🎉", "🎁", "☕", "🧋", "🍜",
            "XD", "QQ", "Orz", "^_^", "T_T", "www", "o_O"
        )
    }
}
