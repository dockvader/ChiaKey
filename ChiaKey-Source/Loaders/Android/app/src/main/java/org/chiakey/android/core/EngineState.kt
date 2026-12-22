package org.chiakey.android.core

/**
 * Snapshot returned by [ChiaKeyNative.snapshot] after each key event or candidate selection.
 */
data class EngineState(
    val readingText: String,
    val composingText: String,
    val preedit: String,
    val committedText: String,
    val preeditCursor: Int,
    val highlightStart: Int,
    val highlightLength: Int,
    val candidates: Array<String>,
    val contextPicks: BooleanArray,
    val candidatesVisible: Boolean,
    val phraseCompletion: Boolean,
    val highlightedCandidateIndex: Int,
    val horizontal: Boolean,
    val tooltip: String,
    val beeped: Boolean
) {
    val isComposing: Boolean
        get() = preedit.isNotEmpty() || candidatesVisible

    override fun equals(other: Any?): Boolean {
        if (this === other) return true
        if (other !is EngineState) return false
        return readingText == other.readingText &&
            composingText == other.composingText &&
            preedit == other.preedit &&
            committedText == other.committedText &&
            preeditCursor == other.preeditCursor &&
            highlightStart == other.highlightStart &&
            highlightLength == other.highlightLength &&
            candidates.contentEquals(other.candidates) &&
            contextPicks.contentEquals(other.contextPicks) &&
            candidatesVisible == other.candidatesVisible &&
            phraseCompletion == other.phraseCompletion &&
            highlightedCandidateIndex == other.highlightedCandidateIndex &&
            horizontal == other.horizontal &&
            tooltip == other.tooltip &&
            beeped == other.beeped
    }

    override fun hashCode(): Int {
        var result = readingText.hashCode()
        result = 31 * result + composingText.hashCode()
        result = 31 * result + preedit.hashCode()
        result = 31 * result + committedText.hashCode()
        result = 31 * result + preeditCursor
        result = 31 * result + highlightStart
        result = 31 * result + highlightLength
        result = 31 * result + candidates.contentHashCode()
        result = 31 * result + contextPicks.contentHashCode()
        result = 31 * result + candidatesVisible.hashCode()
        result = 31 * result + phraseCompletion.hashCode()
        result = 31 * result + highlightedCandidateIndex
        result = 31 * result + horizontal.hashCode()
        result = 31 * result + tooltip.hashCode()
        result = 31 * result + beeped.hashCode()
        return result
    }
}
