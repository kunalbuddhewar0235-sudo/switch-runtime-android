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
        addLine("Switch Translation Runtime", 26f)
        addLine("Native-first execution; targeted translation at incompatible boundaries")
        addLine("Build: 0.2.0-dev")
        addLine("Native core: " + nativeRuntimeVersion())
        addLine(nativeHostAbi())
        addLine(nativeVulkanCapabilities())
        addLine(nativeMemoryBudgetSummary())
        addLine(nativeGuestExecutionStatus())
        addLine("On-device memory capability test:")
        addLine(nativeMemoryPlatformDiagnostics())
        addLine("Status: host ABI and on-device executable-mapping probes passed; ELF64/AArch64 validation, guest segment mapping, relative relocations, TLS template preparation, per-thread guest TLS mapping, and host worker pthread implemented. Host TPIDR_EL0 capture and host SIGUSR2 alternate-stack probe are diagnostic only; neither validates guest-phase signal safety. Guest TPIDR_EL0 switching, synchronous guest-fault recovery, signal-safe guest exit, syscall bridges, guest entry execution, and NVN/Maxwell translation remain in development.")
        setContentView(ScrollView(this).apply { addView(content) })
    }

    companion object {
        init { System.loadLibrary("switchruntime") }
    }
}
