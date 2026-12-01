package dev.switchruntime

import android.app.Activity
import android.content.Intent
import android.os.Bundle
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import android.widget.Toast
import java.io.File

class MainActivity : Activity() {
    private external fun nativeRuntimeVersion(): String
    private external fun nativeMemoryBudgetSummary(): String
    private external fun nativeHostAbi(): String
    private external fun nativeVulkanCapabilities(): String
    private external fun nativeGuestExecutionStatus(): String
    private external fun nativeMemoryPlatformDiagnostics(): String

    private lateinit var runtimeManager: RuntimePackageManager
    private lateinit var runtimeStatus: TextView

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        runtimeManager = RuntimePackageManager(this)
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

        addLine("Runtime Manager", 22f)
        addLine("Import a versioned SN runtime ZIP. Imported packages are validated and stored privately; they are not loaded or executed yet.")
        content.addView(Button(this).apply {
            text = "Install translation layer"
            setOnClickListener { chooseRuntimePackage() }
        })
        runtimeStatus = TextView(this).apply {
            textSize = 14f
            setPadding(0, 12, 0, 20)
        }
        content.addView(runtimeStatus)
        refreshRuntimeList()
        content.addView(Button(this).apply {
            text = "Add game (not available yet)"
            isEnabled = false
        })
        content.addView(Button(this).apply {
            text = "Play (runtime execution not ready)"
            isEnabled = false
        })
        addLine("Development status: host ABI, Vulkan capability discovery, ELF64/AArch64 validation, guest segment mapping, relative relocations, and TLS preparation are implemented. General Switch execution and NVN/Maxwell graphics translation are not yet enabled.")
        setContentView(ScrollView(this).apply { addView(content) })
    }

    private fun chooseRuntimePackage() {
        val intent = Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
            addCategory(Intent.CATEGORY_OPENABLE)
            type = "application/zip"
        }
        startActivityForResult(intent, REQUEST_RUNTIME_PACKAGE)
    }

    @Deprecated("Uses the platform activity result callback for broad Android compatibility")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode != REQUEST_RUNTIME_PACKAGE || resultCode != RESULT_OK) return
        val uri = data?.data ?: return
        try {
            val temporary = File(cacheDir, "runtime-import-${System.currentTimeMillis()}.zip")
            contentResolver.openInputStream(uri)?.use { input ->
                temporary.outputStream().buffered().use { output -> run {
                    val buffer = ByteArray(32 * 1024)
                    var copied = 0L
                    while (true) {
                        val count = input.read(buffer)
                        if (count < 0) break
                        copied += count
                        require(copied <= 512L * 1024 * 1024) { "Selected archive exceeds 512 MiB" }
                        output.write(buffer, 0, count)
                    }
                } }
            } ?: error("Could not open selected archive")
            val installed = runtimeManager.importZip(temporary)
            temporary.delete()
            Toast.makeText(this, "Installed ${installed.name} ${installed.version}", Toast.LENGTH_LONG).show()
            refreshRuntimeList()
        } catch (error: Exception) {
            Toast.makeText(this, "Runtime install failed: ${error.message}", Toast.LENGTH_LONG).show()
            refreshRuntimeList()
        }
    }

    private fun refreshRuntimeList() {
        val runtimes = runtimeManager.installed()
        runtimeStatus.text = if (runtimes.isEmpty()) {
            "No translation layers installed."
        } else {
            runtimes.joinToString("\\n") { "• ${it.name} ${it.version} (${it.abi}) — imported, not activated" }
        }
    }

    companion object {
        private const val REQUEST_RUNTIME_PACKAGE = 4101
        init { System.loadLibrary("switchruntime") }
    }
}
