package org.chiakey.android.core

/**
 * Result of a mobile fast-Zhuyin (快拼 / 免聲調即時選字) lookup against ChiaKey's unigrams.
 */
data class FastZhuyinResult(
    val syllableTexts: Array<String>,
    val candidates: Array<String>,
    val consumedCounts: IntArray,
    val bestPreviewText: String
) {
    override fun equals(other: Any?): Boolean {
        if (this === other) return true
        if (other !is FastZhuyinResult) return false
        return syllableTexts.contentEquals(other.syllableTexts) &&
            candidates.contentEquals(other.candidates) &&
            consumedCounts.contentEquals(other.consumedCounts) &&
            bestPreviewText == other.bestPreviewText
    }

    override fun hashCode(): Int {
        var result = syllableTexts.contentHashCode()
        result = 31 * result + candidates.contentHashCode()
        result = 31 * result + consumedCounts.contentHashCode()
        result = 31 * result + bestPreviewText.hashCode()
        return result
    }
}
