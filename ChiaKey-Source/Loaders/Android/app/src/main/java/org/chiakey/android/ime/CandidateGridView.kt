package org.chiakey.android.ime

import android.content.Context
import android.util.AttributeSet
import android.util.TypedValue
import android.view.Gravity
import android.view.ViewGroup
import android.widget.TextView
import androidx.core.content.ContextCompat
import androidx.recyclerview.widget.GridLayoutManager
import androidx.recyclerview.widget.RecyclerView
import org.chiakey.android.R

/**
 * Expanded multi-column candidate grid drawer (Gboard "▾" expand panel).
 */
class CandidateGridView @JvmOverloads constructor(
    context: Context,
    attrs: AttributeSet? = null,
    defStyleAttr: Int = 0
) : RecyclerView(context, attrs, defStyleAttr) {

    var onCandidateSelected: ((Int, String) -> Unit)? = null
    private val items = mutableListOf<String>()
    private val gridAdapter = GridAdapter()

    init {
        layoutManager = GridLayoutManager(context, 4)
        adapter = gridAdapter
        setBackgroundColor(ContextCompat.getColor(context, R.color.kb_background))
        val pad = (6 * resources.displayMetrics.density).toInt()
        setPadding(pad, pad, pad, pad)
        clipToPadding = false
    }

    fun setCandidates(candidates: List<String>) {
        items.clear()
        items.addAll(candidates)
        gridAdapter.notifyDataSetChanged()
    }

    private inner class GridAdapter : Adapter<CellHolder>() {
        override fun onCreateViewHolder(parent: ViewGroup, viewType: Int): CellHolder {
            val dp = parent.resources.displayMetrics.density
            val tv = TextView(parent.context).apply {
                layoutParams = MarginLayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT,
                    (46 * dp).toInt()
                ).apply {
                    val m = (3 * dp).toInt()
                    setMargins(m, m, m, m)
                }
                gravity = Gravity.CENTER
                setTextSize(TypedValue.COMPLEX_UNIT_DIP, 18f)
                setTextColor(ContextCompat.getColor(parent.context, R.color.kb_key_text))
                setBackgroundResource(R.drawable.candidate_cell_bg)
            }
            return CellHolder(tv)
        }

        override fun getItemCount(): Int = items.size

        override fun onBindViewHolder(holder: CellHolder, position: Int) {
            val text = items[position]
            holder.textView.text = text
            holder.textView.setOnClickListener {
                onCandidateSelected?.invoke(position, text)
            }
        }
    }

    private class CellHolder(val textView: TextView) : ViewHolder(textView)
}
