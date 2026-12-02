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
        // Avoid Throwable stack traces/messages: third-party exceptions may
        // embed document URIs or input fragments. Log only a stable class name.
        val type = error?.javaClass?.simpleName ?: "Unknown"
        Log.e(TAG, format(event, type))
    }

    private fun format(event: String, detail: String?): String =
        if (detail.isNullOrBlank()) event else "$event · $detail"
}
