package dev.switchruntime

import android.app.Activity
import android.os.Bundle
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView

class MainActivity : Activity() {
    private external fun nativeRuntimeVersion(): String
    private external fun nativeMemoryBudgetSummary(): String
    private external fun nativeHostAbi(): String
    private external fun nativeVulkanCapabilities(): String
    private external fun nativeGuestExecutionStatus(): String
    private external fun nativeMemoryPlatformDiagnostics(): String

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
        addLine("SN", 30f)
        addLine("Switch Native • Android ARM64 compatibility runtime")
        addLine("Build: 0.1.0-dev")
        addLine("Native core: " + nativeRuntimeVersion())
        addLine(nativeHostAbi())
        addLine(nativeVulkanCapabilities())
        addLine(nativeMemoryBudgetSummary())
        addLine(nativeGuestExecutionStatus())
        addLine("On-device memory capability test:")
        addLine(nativeMemoryPlatformDiagnostics())
        addLine("Development status: host ABI, Vulkan capability discovery, ELF64/AArch64 validation, guest segment mapping, relative relocations, and TLS preparation are implemented. General Switch execution and NVN/Maxwell graphics translation are not yet enabled.")
        setContentView(ScrollView(this).apply { addView(content) })
    }

    companion object {
        init { System.loadLibrary("switchruntime") }
    }
}
