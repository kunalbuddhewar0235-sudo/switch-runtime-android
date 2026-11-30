package dev.switchruntime

import android.app.Activity
import android.content.ContentValues
import android.content.Intent
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.Environment
import android.provider.MediaStore
import android.view.View
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ProgressBar
import android.widget.ScrollView
import android.widget.TextView
import android.widget.Toast
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

class MainActivity : Activity() {
    private external fun nativeRuntimeVersion(): String
    private external fun nativeMemoryBudgetSummary(): String
    private external fun nativeHostAbi(): String
    private external fun nativeVulkanCapabilities(): String
    private external fun nativeGuestExecutionStatus(): String
    private external fun nativeMemoryPlatformDiagnostics(): String

    private lateinit var diagnosticsView: TextView
    private lateinit var runButton: Button
    private lateinit var saveButton: Button
    private lateinit var progressBar: ProgressBar
    private lateinit var progressText: TextView
    @Volatile private var latestDiagnosticReport: String = ""
    @Volatile private var diagnosticsReady: Boolean = false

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

        addLine("On-device diagnostics", 20f)
        addLine(
            "Run the tests, then save and share the complete report. " +
                "The report is stored in Downloads/SwitchRuntime."
        )

        runButton = Button(this).apply {
            text = "Run Diagnostics"
            setOnClickListener { runDiagnostics() }
        }
        content.addView(runButton)

        saveButton = Button(this).apply {
            text = "Save & Share Diagnostic Log"
            isEnabled = false
            setOnClickListener { saveAndShareDiagnosticLog() }
        }
        content.addView(saveButton)

        progressText = TextView(this).apply {
            textSize = 14f
            text = "Ready"
            setPadding(0, 18, 0, 6)
        }
        content.addView(progressText)
        progressBar = ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal).apply {
            max = 100
            progress = 0
            visibility = View.GONE
            contentDescription = "Diagnostic test progress"
        }
        content.addView(progressBar)

        diagnosticsView = TextView(this).apply {
            textSize = 14f
            setTextIsSelectable(true)
            setPadding(0, 20, 0, 24)
            text = "Diagnostics have not been run yet. Tap Run Diagnostics."
        }
        content.addView(diagnosticsView)

        setContentView(ScrollView(this).apply { addView(content) })
        runDiagnostics()
    }

    private fun collectDiagnosticReport(): String {
        val timestamp = SimpleDateFormat("yyyy-MM-dd HH:mm:ss z", Locale.US).format(Date())
        val appVersion = try {
            @Suppress("DEPRECATION")
            val info = packageManager.getPackageInfo(packageName, 0)
            "${info.versionName} (${if (Build.VERSION.SDK_INT >= 28) info.longVersionCode else info.versionCode.toLong()})"
        } catch (_: Exception) { "unknown" }

        val sections = mutableListOf<Pair<String, String>>()
        fun capture(label: String, action: () -> String) {
            updateDiagnosticProgress(progressBar.progress.coerceAtMost(85), "Checking: $label")
            val value = try { action() } catch (error: Throwable) {
                "FAILED to collect $label: ${error.javaClass.simpleName}: ${error.message}"
            }
            sections += label to value
            updateDiagnosticProgress((20 + sections.size * 10).coerceAtMost(90), "Completed: $label")
        }

        updateDiagnosticProgress(5, "Reading device and Android information")
        capture("Runtime", ::nativeRuntimeVersion)
        capture("Host ABI", ::nativeHostAbi)
        capture("Vulkan", ::nativeVulkanCapabilities)
        capture("Memory budget", ::nativeMemoryBudgetSummary)
        capture("Guest execution implementation status", ::nativeGuestExecutionStatus)
        capture("On-device diagnostic tests", ::nativeMemoryPlatformDiagnostics)

        return buildString {
            appendLine("Switch Translation Runtime diagnostic report")
            appendLine("Timestamp: $timestamp")
            appendLine("App version: $appVersion")
            appendLine("Device: ${Build.MANUFACTURER} ${Build.MODEL}")
            appendLine("Android: ${Build.VERSION.RELEASE} (SDK ${Build.VERSION.SDK_INT})")
            appendLine("ABI: ${Build.SUPPORTED_ABIS.joinToString()}")
            sections.forEach { (label, value) ->
                appendLine()
                appendLine("=== $label ===")
                appendLine(value)
            }
            appendLine()
            appendLine("=== Safety ===")
            appendLine("General Switch module/game execution remains disabled.")
        }
    }

    private fun updateDiagnosticProgress(value: Int, message: String) {
        runOnUiThread {
            progressBar.progress = value.coerceIn(0, 100)
            progressText.text = "$message — ${progressBar.progress}%"
        }
    }

    private fun runDiagnostics() {
        runButton.isEnabled = false
        saveButton.isEnabled = false
        diagnosticsReady = false
        latestDiagnosticReport = ""
        progressBar.progress = 0
        progressBar.visibility = View.VISIBLE
        progressText.text = "Starting diagnostics — 0%"
        diagnosticsView.text = "Running on-device diagnostics. Please wait..."
        Thread {
            val report = try { collectDiagnosticReport() } catch (error: Throwable) {
                "Diagnostic collection failed: ${error.javaClass.simpleName}: ${error.message}"
            }
            latestDiagnosticReport = report
            diagnosticsReady = true
            runOnUiThread {
                progressBar.progress = 100
                progressText.text = if (report.startsWith("Diagnostic collection failed:")) {
                    "Diagnostics finished with an error — 100%"
                } else {
                    "Diagnostics complete — 100%"
                }
                diagnosticsView.text = report
                runButton.isEnabled = true
                saveButton.isEnabled = true
            }
        }.start()
    }

    private fun saveAndShareDiagnosticLog() {
        val report = latestDiagnosticReport
        if (!diagnosticsReady || report.isBlank()) {
            Toast.makeText(this, "Run diagnostics first.", Toast.LENGTH_SHORT).show()
            return
        }

        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.Q) {
            Toast.makeText(
                this,
                "Automatic Downloads export requires Android 10 or newer. The report is visible above; use Select all and Copy.",
                Toast.LENGTH_LONG
            ).show()
            return
        }

        saveButton.isEnabled = false
        try {
            val stamp = SimpleDateFormat("yyyyMMdd-HHmmss", Locale.US).format(Date())
            val fileName = "switch-runtime-diagnostics-$stamp.txt"
            val values = ContentValues().apply {
                put(MediaStore.MediaColumns.DISPLAY_NAME, fileName)
                put(MediaStore.MediaColumns.MIME_TYPE, "text/plain")
                put(
                    MediaStore.MediaColumns.RELATIVE_PATH,
                    Environment.DIRECTORY_DOWNLOADS + "/SwitchRuntime"
                )
                put(MediaStore.MediaColumns.IS_PENDING, 1)
            }

            val resolver = contentResolver
            val uri: Uri = resolver.insert(
                MediaStore.Downloads.EXTERNAL_CONTENT_URI,
                values
            ) ?: throw IllegalStateException("Android could not create the log file")

            try {
                resolver.openOutputStream(uri, "w")?.bufferedWriter(Charsets.UTF_8)?.use {
                    it.write(report)
                } ?: throw IllegalStateException("Could not open the diagnostic file")
                val completed = ContentValues().apply {
                    put(MediaStore.MediaColumns.IS_PENDING, 0)
                }
                resolver.update(uri, completed, null, null)

                Toast.makeText(
                    this,
                    "Saved to Downloads/SwitchRuntime/$fileName",
                    Toast.LENGTH_LONG
                ).show()

                val shareIntent = Intent(Intent.ACTION_SEND).apply {
                    type = "text/plain"
                    putExtra(Intent.EXTRA_SUBJECT, "Switch Runtime diagnostic log")
                    putExtra(Intent.EXTRA_TEXT, "Switch Runtime diagnostic log attached.")
                    putExtra(Intent.EXTRA_STREAM, uri)
                    clipData = android.content.ClipData.newUri(
                        contentResolver, "Diagnostic log", uri
                    )
                    addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
                }
                startActivity(Intent.createChooser(shareIntent, "Share diagnostic log"))
            } catch (error: Throwable) {
                resolver.delete(uri, null, null)
                throw error
            }
        } catch (error: Throwable) {
            Toast.makeText(
                this,
                "Could not save diagnostic log: ${error.message}",
                Toast.LENGTH_LONG
            ).show()
        } finally {
            saveButton.isEnabled = true
        }
    }

    companion object {
        init { System.loadLibrary("switchruntime") }
    }
}
