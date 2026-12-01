package dev.switchruntime

import android.util.Log

/** Central SN diagnostics logger. Never pass key bytes or key-file contents. */
object SnLog {
    private const val TAG = "SN"

    fun info(event: String, detail: String? = null) {
        Log.i(TAG, format(event, detail))
    }

    fun warn(event: String, detail: String? = null) {
        Log.w(TAG, format(event, detail))
    }

    fun error(event: String, error: Throwable? = null) {
        // Exception messages only; callers must not include secrets or raw file data.
        Log.e(TAG, format(event, error?.javaClass?.simpleName + ": " + error?.message), error)
    }

    private fun format(event: String, detail: String?): String =
        if (detail.isNullOrBlank()) event else "$event · $detail"
}
