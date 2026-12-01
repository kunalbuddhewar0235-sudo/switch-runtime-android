package dev.switchruntime

import android.app.Activity
import android.content.Intent
import android.graphics.Color
import android.net.Uri
import android.os.Bundle
import android.provider.OpenableColumns
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import android.widget.Toast
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.util.concurrent.Executors

class MainActivity : Activity() {
    private external fun nativeRuntimeVersion(): String
    private external fun nativeMemoryBudgetSummary(): String
    private external fun nativeHostAbi(): String
    private external fun nativeVulkanCapabilities(): String
    private external fun nativeGuestExecutionStatus(): String
    private external fun nativeMemoryPlatformDiagnostics(): String

    private lateinit var runtimeManager: RuntimePackageManager
    private lateinit var page: LinearLayout
    private lateinit var navLibrary: TextView
    private lateinit var navRuntimes: TextView
    private lateinit var navDevice: TextView
    private val io = Executors.newSingleThreadExecutor()
    private var currentPage = PAGE_LIBRARY

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        runtimeManager = RuntimePackageManager(this)
        window.statusBarColor = Color.rgb(11, 15, 20)
        window.navigationBarColor = Color.rgb(11, 15, 20)
        window.decorView.systemUiVisibility = 0
        renderShell()
        showPage(PAGE_LIBRARY)
    }

    private fun renderShell() {
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(BG)
        }
        val header = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(22), dp(22), dp(22), dp(14))
        }
        header.addView(label("SN", 30, WHITE, true))
        header.addView(label("SWITCH NATIVE  /  ANDROID", 10, MUTED, true))
        root.addView(header)

        val scroll = ScrollView(this).apply {
            isFillViewport = true
            clipToPadding = false
            setPadding(dp(16), 0, dp(16), dp(16))
        }
        page = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        scroll.addView(page)
        root.addView(scroll, LinearLayout.LayoutParams(-1, 0, 1f))

        val nav = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER
            setPadding(dp(8), dp(8), dp(8), dp(12))
            setBackgroundColor(PANEL)
        }
        navLibrary = navItem("LIBRARY")
        navRuntimes = navItem("RUNTIMES")
        navDevice = navItem("DEVICE")
        nav.addView(navLibrary, LinearLayout.LayoutParams(0, dp(48), 1f))
        nav.addView(navRuntimes, LinearLayout.LayoutParams(0, dp(48), 1f))
        nav.addView(navDevice, LinearLayout.LayoutParams(0, dp(48), 1f))
        navLibrary.setOnClickListener { showPage(PAGE_LIBRARY) }
        navRuntimes.setOnClickListener { showPage(PAGE_RUNTIMES) }
        navDevice.setOnClickListener { showPage(PAGE_DEVICE) }
        root.addView(nav)
        setContentView(root)
    }

    private fun showPage(target: String) {
        currentPage = target
        page.removeAllViews()
        navLibrary.setTextColor(if (target == PAGE_LIBRARY) ACCENT else MUTED)
        navRuntimes.setTextColor(if (target == PAGE_RUNTIMES) ACCENT else MUTED)
        navDevice.setTextColor(if (target == PAGE_DEVICE) ACCENT else MUTED)
        when (target) {
            PAGE_LIBRARY -> renderLibrary()
            PAGE_RUNTIMES -> renderRuntimes()
            PAGE_DEVICE -> renderDevice()
        }
    }

    private fun renderLibrary() {
        page.addView(label("Your games", 25, WHITE, true))
        page.addView(label("Keep your game collection in one place.", 13, MUTED))
        page.addView(space(16))
        val games = loadGames()
        if (games.length() == 0) {
            val empty = card()
            empty.addView(label("No games added", 19, WHITE, true))
            empty.addView(label("Add a legally obtained Switch game file. SN will register it in your library.", 13, MUTED))
            empty.addView(actionButton("＋  ADD GAME FILE") { chooseGameFile() })
            page.addView(empty)
        } else {
            for (i in 0 until games.length()) {
                val item = games.optJSONObject(i) ?: continue
                val entry = card()
                entry.addView(label(item.optString("name", "Unknown game"), 17, WHITE, true))
                entry.addView(label(item.optString("format", "Game file").uppercase(), 10, ACCENT, true))
                entry.addView(label("Registered locally · Game execution not enabled", 12, MUTED))
                entry.addView(actionButton("PLAY  ·  NOT READY", enabled = false) {})
                page.addView(entry)
            }
            page.addView(actionButton("＋  ADD ANOTHER GAME") { chooseGameFile() })
        }
        val note = card()
        note.addView(label("SN compatibility status", 15, WHITE, true))
        note.addView(label("The game library is available. CPU execution, Horizon services and graphics translation are still under development, so launching is intentionally disabled.", 12, MUTED))
        page.addView(note)
    }

    private fun renderRuntimes() {
        page.addView(label("Translation layers", 25, WHITE, true))
        page.addView(label("Install and manage SN runtime packages.", 13, MUTED))
        page.addView(space(16))
        val install = card()
        install.addView(label("SN Runtime Manager", 18, WHITE, true))
        install.addView(label("Import a versioned runtime ZIP. SN verifies its manifest, ARM64 ABI, file paths and SHA-256 checksums before installation.", 13, MUTED))
        install.addView(actionButton("＋  INSTALL TRANSLATION LAYER") { chooseRuntimePackage() })
        page.addView(install)

        val installed = runtimeManager.installed()
        page.addView(label("INSTALLED  ·  ${installed.size}", 11, MUTED, true))
        if (installed.isEmpty()) {
            val empty = card()
            empty.addView(label("No runtimes installed", 15, WHITE, true))
            empty.addView(label("Your installed translation layers will appear here.", 12, MUTED))
            page.addView(empty)
        } else {
            installed.forEach { runtime ->
                val item = card()
                item.addView(label(runtime.name, 17, WHITE, true))
                item.addView(label("Version ${runtime.version}  ·  ${runtime.abi}", 12, MUTED))
                item.addView(label("IMPORTED · NOT ACTIVATED", 10, ACCENT, true))
                page.addView(item)
            }
        }
        val warning = card()
        warning.addView(label("Runtime activation is not available yet", 14, WHITE, true))
        warning.addView(label("Imported packages remain inert. SN will not load native libraries until runtime activation and compatibility checks are implemented.", 12, MUTED))
        page.addView(warning)
    }

    private fun renderDevice() {
        page.addView(label("Device & diagnostics", 25, WHITE, true))
        page.addView(label("Hardware capabilities detected by SN.", 13, MUTED))
        page.addView(space(16))
        diagnosticCard("HOST ABI", nativeHostAbi())
        diagnosticCard("VULKAN", nativeVulkanCapabilities())
        diagnosticCard("NATIVE CORE", nativeRuntimeVersion())
        diagnosticCard("MEMORY", nativeMemoryBudgetSummary())
        diagnosticCard("GUEST EXECUTION GATE", nativeGuestExecutionStatus())
        diagnosticCard("MEMORY PLATFORM TEST", nativeMemoryPlatformDiagnostics())
        val info = card()
        info.addView(label("Target device", 15, WHITE, true))
        info.addView(label("Initial optimization target: Snapdragon 7s Gen 3 · Adreno 810 · Android ARM64. Device performance and game compatibility must be measured on hardware.", 12, MUTED))
        page.addView(info)
    }

    private fun diagnosticCard(title: String, value: String) {
        val item = card()
        item.addView(label(title, 10, ACCENT, true))
        item.addView(label(value, 13, WHITE))
        page.addView(item)
    }

    private fun chooseRuntimePackage() {
        val intent = Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
            addCategory(Intent.CATEGORY_OPENABLE)
            type = "application/zip"
        }
        startActivityForResult(intent, REQUEST_RUNTIME_PACKAGE)
    }

    private fun chooseGameFile() {
        val intent = Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
            addCategory(Intent.CATEGORY_OPENABLE)
            type = "*/*"
        }
        startActivityForResult(intent, REQUEST_GAME_FILE)
    }

    @Deprecated("Uses platform activity result callback for broad Android compatibility")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (resultCode != RESULT_OK) return
        val uri = data?.data ?: return
        if (requestCode == REQUEST_RUNTIME_PACKAGE) importRuntime(uri)
        if (requestCode == REQUEST_GAME_FILE) registerGame(uri)
    }

    private fun importRuntime(uri: Uri) {
        Toast.makeText(this, "Validating runtime package…", Toast.LENGTH_SHORT).show()
        io.execute {
            var temporary: File? = null
            try {
                temporary = File(cacheDir, "runtime-import-${System.nanoTime()}.zip")
                contentResolver.openInputStream(uri)?.use { input ->
                    temporary.outputStream().buffered().use { output ->
                        val buffer = ByteArray(32 * 1024)
                        var copied = 0L
                        while (true) {
                            val count = input.read(buffer)
                            if (count < 0) break
                            copied += count
                            require(copied <= MAX_ARCHIVE_BYTES) { "Archive exceeds 512 MiB" }
                            output.write(buffer, 0, count)
                        }
                    }
                } ?: error("Could not open selected archive")
                val runtime = runtimeManager.importZip(temporary)
                runOnUiThread {
                    Toast.makeText(this, "Installed ${runtime.name} ${runtime.version}", Toast.LENGTH_LONG).show()
                    if (currentPage == PAGE_RUNTIMES) showPage(PAGE_RUNTIMES)
                }
            } catch (error: Exception) {
                runOnUiThread {
                    Toast.makeText(this, "Install failed: ${error.message}", Toast.LENGTH_LONG).show()
                }
            } finally {
                temporary?.delete()
            }
        }
    }

    private fun registerGame(uri: Uri) {
        val name = queryDisplayName(uri) ?: uri.lastPathSegment ?: "Switch game"
        val extension = name.substringAfterLast('.', "").lowercase()
        val supported = setOf("nsp", "xci", "nsz", "xcz", "nro")
        if (extension !in supported) {
            Toast.makeText(this, "Unsupported file extension. Select NSP, XCI, NSZ, XCZ or NRO.", Toast.LENGTH_LONG).show()
            return
        }
        try {
            contentResolver.takePersistableUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION)
        } catch (_: Exception) { }
        val games = loadGames()
        val duplicate = (0 until games.length()).any { games.optJSONObject(it)?.optString("uri") == uri.toString() }
        if (!duplicate) {
            games.put(JSONObject().put("name", name).put("format", extension).put("uri", uri.toString()))
            getSharedPreferences(PREFS, MODE_PRIVATE).edit().putString(KEY_GAMES, games.toString()).apply()
        }
        Toast.makeText(this, if (duplicate) "Game already in library" else "Added $name", Toast.LENGTH_SHORT).show()
        if (currentPage == PAGE_LIBRARY) showPage(PAGE_LIBRARY)
    }

    private fun queryDisplayName(uri: Uri): String? {
        contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { cursor ->
            if (cursor.moveToFirst()) return cursor.getString(0)
        }
        return null
    }

    private fun loadGames(): JSONArray = runCatching {
        JSONArray(getSharedPreferences(PREFS, MODE_PRIVATE).getString(KEY_GAMES, "[]"))
    }.getOrElse { JSONArray() }

    private fun navItem(text: String) = TextView(this).apply {
        this.text = text
        textSize = 11f
        gravity = Gravity.CENTER
        setTypeface(null, android.graphics.Typeface.BOLD)
        setTextColor(MUTED)
    }

    private fun label(text: String, size: Int, color: Int, bold: Boolean = false) = TextView(this).apply {
        this.text = text
        textSize = size.toFloat()
        setTextColor(color)
        if (bold) setTypeface(null, android.graphics.Typeface.BOLD)
        setPadding(0, 0, 0, dp(7))
    }

    private fun card(): LinearLayout = LinearLayout(this).apply {
        orientation = LinearLayout.VERTICAL
        setPadding(dp(16), dp(16), dp(16), dp(14))
        setBackgroundColor(PANEL)
        val params = LinearLayout.LayoutParams(-1, -2)
        params.bottomMargin = dp(12)
        layoutParams = params
    }

    private fun actionButton(text: String, enabled: Boolean = true, action: () -> Unit) =
        Button(this).apply {
            this.text = text
            isAllCaps = false
            isEnabled = enabled
            setOnClickListener { action() }
        }

    private fun space(height: Int) = View(this).apply {
        layoutParams = LinearLayout.LayoutParams(1, dp(height))
    }

    private fun dp(value: Int): Int = (value * resources.displayMetrics.density).toInt()

    override fun onDestroy() {
        io.shutdown()
        super.onDestroy()
    }

    companion object {
        private const val PAGE_LIBRARY = "library"
        private const val PAGE_RUNTIMES = "runtimes"
        private const val PAGE_DEVICE = "device"
        private const val REQUEST_RUNTIME_PACKAGE = 4101
        private const val REQUEST_GAME_FILE = 4102
        private const val MAX_ARCHIVE_BYTES = 512L * 1024 * 1024
        private const val PREFS = "sn_library"
        private const val KEY_GAMES = "games"
        private val BG = Color.rgb(11, 15, 20)
        private val PANEL = Color.rgb(25, 32, 42)
        private val WHITE = Color.rgb(239, 244, 250)
        private val MUTED = Color.rgb(151, 164, 181)
        private val ACCENT = Color.rgb(83, 190, 255)
        init { System.loadLibrary("switchruntime") }
    }
}
