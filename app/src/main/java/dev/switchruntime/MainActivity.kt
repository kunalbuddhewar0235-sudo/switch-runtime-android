package dev.switchruntime

import android.app.Activity
import android.os.Bundle
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView

class MainActivity : Activity() {
    private external fun nativeRuntimeVersion(): String
    private external fun nativeMemoryBudgetSummary(): String

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val content = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(32, 40, 32, 32)
        }
        fun addLine(value: String, size: Float = 16f) {
            content.addView(TextView(this).apply {
                text = value
                textSize = size
                setPadding(0, 0, 0, 20)
            })
        }
        addLine("Switch Runtime", 26f)
        addLine("Independent Android runtime foundation")
        addLine("Build: 0.1.0-dev")
        addLine("Native core: " + nativeRuntimeVersion())
        addLine(nativeMemoryBudgetSummary())
        addLine("Status: foundation only. No game execution or rendering backend is available yet.")
        addLine("Next: guest address space, ARM64 execution, Horizon services, and Vulkan/NVN.")
        setContentView(ScrollView(this).apply { addView(content) })
    }

    companion object {
        init { System.loadLibrary("switchruntime") }
    }
}
