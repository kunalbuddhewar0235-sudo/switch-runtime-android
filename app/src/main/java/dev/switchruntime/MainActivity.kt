package dev.switchruntime

import android.app.Activity
import android.app.AlertDialog
import android.content.Intent
import android.graphics.Color
import android.net.Uri
import android.os.Bundle
import android.provider.OpenableColumns
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import android.widget.Toast
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.util.concurrent.Executors
import java.util.concurrent.atomic.AtomicBoolean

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
    private val destroyed = AtomicBoolean(false)
    private var currentPage = PAGE_LIBRARY
    private var selectedGameUri: String? = null

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        runtimeManager = RuntimePackageManager(this)
        window.statusBarColor = BG
        window.navigationBarColor = BG
        renderShell()
        showPage(PAGE_LIBRARY)
    }

    private fun renderShell() {
        val root = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setBackgroundColor(BG) }
        val header = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(22), dp(22), dp(22), dp(14))
        }
        header.addView(label("SN", 30, WHITE, true))
        header.addView(label("SWITCH NATIVE  /  ANDROID", 10, MUTED, true))
        root.addView(header)
        val scroll = ScrollView(this).apply { isFillViewport = true; clipToPadding = false; setPadding(dp(16), 0, dp(16), dp(16)) }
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
        navLibrary.setOnClickListener { selectedGameUri = null; showPage(PAGE_LIBRARY) }
        navRuntimes.setOnClickListener { selectedGameUri = null; showPage(PAGE_RUNTIMES) }
        navDevice.setOnClickListener { selectedGameUri = null; showPage(PAGE_DEVICE) }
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
            PAGE_LIBRARY -> if (selectedGameUri == null) renderLibrary() else renderGameDetails(selectedGameUri!!)
            PAGE_RUNTIMES -> renderRuntimes()
            PAGE_DEVICE -> renderDevice()
        }
    }

    private fun renderLibrary() {
        page.addView(label("Your games", 25, WHITE, true))
        page.addView(label("Your local collection · profiles are saved per game", 13, MUTED))
        page.addView(space(16))
        val games = loadGames()
        if (games.length() == 0) {
            val empty = card()
            empty.addView(label("No games added", 19, WHITE, true))
            empty.addView(label("Add a legally obtained Switch game file. SN registers the file reference; it does not decrypt or execute it.", 13, MUTED))
            empty.addView(actionButton("＋  ADD GAME FILE") { chooseGameFile() })
            page.addView(empty)
        } else {
            for (i in 0 until games.length()) {
                val item = games.optJSONObject(i) ?: continue
                val uri = item.optString("uri")
                val available = canRead(Uri.parse(uri))
                val entry = card()
                entry.addView(label(item.optString("name", "Unknown game"), 17, WHITE, true))
                entry.addView(label(item.optString("format", "Game file").uppercase(), 10, ACCENT, true))
                entry.addView(label(if (available) "File reference available" else "FILE UNAVAILABLE · Re-select the source file", 12, if (available) MUTED else WARNING))
                entry.addView(actionButton("GAME DETAILS  →") { selectedGameUri = uri; showPage(PAGE_LIBRARY) })
                page.addView(entry)
            }
            page.addView(actionButton("＋  ADD ANOTHER GAME") { chooseGameFile() })
        }
        val note = card()
        note.addView(label("Execution status", 15, WHITE, true))
        note.addView(label("Play remains disabled. CPU context switching, Horizon services, NVN/Maxwell translation and Vulkan presentation are not yet complete.", 12, MUTED))
        page.addView(note)
    }

    private fun renderGameDetails(uriString: String) {
        val games = loadGames()
        val index = (0 until games.length()).firstOrNull { games.optJSONObject(it)?.optString("uri") == uriString }
        val item = index?.let { games.optJSONObject(it) }
        if (item == null) { selectedGameUri = null; renderLibrary(); return }
        page.addView(actionButton("←  BACK TO LIBRARY") { selectedGameUri = null; showPage(PAGE_LIBRARY) })
        page.addView(space(8))
        page.addView(label(item.optString("name", "Game"), 24, WHITE, true))
        page.addView(label(item.optString("format", "unknown").uppercase() + "  ·  LOCAL FILE", 11, ACCENT, true))
        val fileUri = Uri.parse(uriString)
        val available = canRead(fileUri)
        val details = card()
        details.addView(label("FILE STATUS", 10, ACCENT, true))
        details.addView(label(if (available) "Readable URI permission available" else "Source is unavailable. Re-add the file from its current location.", 13, if (available) WHITE else WARNING))
        details.addView(label("URI: $uriString", 10, MUTED))
        queryFileSize(fileUri)?.let { details.addView(label("Size: $it", 12, MUTED)) }
        page.addView(details)

        val profile = profileFor(uriString)
        val settings = card()
        settings.addView(label("PER-GAME PROFILE", 10, ACCENT, true))
        settings.addView(label("Runtime: " + profile.optString("runtime", "Automatic (not activated)"), 13, WHITE))
        settings.addView(label("Graphics: " + profile.optString("graphics", "System Vulkan"), 13, WHITE))
        settings.addView(label("Resolution: " + profile.optString("resolution", "100%"), 13, WHITE))
        settings.addView(label("CPU policy: " + profile.optString("cpu", "Safe default"), 13, WHITE))
        settings.addView(label("These values are saved preferences only; they do not change runtime behavior yet.", 11, MUTED))
        settings.addView(actionButton("EDIT GAME PROFILE") { editProfile(uriString) })
        page.addView(settings)
        page.addView(actionButton("PLAY  ·  NOT READY", enabled = false) {})
        page.addView(actionButton("REMOVE FROM LIBRARY") { confirmRemove(uriString) })
        page.addView(label("Removing a game only removes its SN library entry and saved profile. The source file is never deleted.", 11, MUTED))
    }

    private fun editProfile(uri: String) {
        val p = profileFor(uri)
        val fields = listOf(
            "runtime" to arrayOf("Automatic (not activated)", "SN runtime (not activated)"),
            "graphics" to arrayOf("System Vulkan", "Turnip (unverified)"),
            "resolution" to arrayOf("50%", "75%", "100%", "125%", "150%"),
            "cpu" to arrayOf("Safe default", "Native-first (not enabled)", "JIT fallback (not enabled)")
        )
        val labels = arrayOf("Runtime preference", "Graphics preference", "Resolution scale", "CPU policy")
        val chosen = IntArray(fields.size)
        val views = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setPadding(dp(20), dp(8), dp(20), 0) }
        fields.forEachIndexed { i, pair ->
            views.addView(label(labels[i], 12, MUTED, true))
            val values = pair.second
            val current = p.optString(pair.first, values[0])
            chosen[i] = values.indexOf(current).coerceAtLeast(0)
            val spinner = android.widget.Spinner(this)
            spinner.adapter = android.widget.ArrayAdapter(this, android.R.layout.simple_spinner_dropdown_item, values)
            spinner.setSelection(chosen[i])
            spinner.onItemSelectedListener = object : android.widget.AdapterView.OnItemSelectedListener {
                override fun onNothingSelected(parent: android.widget.AdapterView<*>?) {}
                override fun onItemSelected(parent: android.widget.AdapterView<*>?, view: View?, position: Int, id: Long) { chosen[i] = position }
            }
            views.addView(spinner)
        }
        AlertDialog.Builder(this).setTitle("Game profile").setView(views)
            .setNegativeButton("Cancel", null)
            .setPositiveButton("Save") { _, _ ->
                fields.forEachIndexed { i, pair -> p.put(pair.first, pair.second[chosen[i]]) }
                saveProfile(uri, p)
                showPage(PAGE_LIBRARY)
            }.show()
    }

    private fun confirmRemove(uri: String) {
        AlertDialog.Builder(this).setTitle("Remove game?")
            .setMessage("Remove this entry and its profile from SN? The original file will not be deleted.")
            .setNegativeButton("Cancel", null)
            .setPositiveButton("Remove") { _, _ ->
                val old = loadGames()
                val updated = JSONArray()
                for (i in 0 until old.length()) {
                    val obj = old.optJSONObject(i) ?: continue
                    if (obj.optString("uri") != uri) updated.put(obj)
                }
                getSharedPreferences(PREFS, MODE_PRIVATE).edit().putString(KEY_GAMES, updated.toString())
                    .remove(PROFILE_PREFIX + uri).apply()
                selectedGameUri = null
                showPage(PAGE_LIBRARY)
            }.show()
    }

    private fun renderRuntimes() {
        page.addView(label("Translation layers", 25, WHITE, true))
        page.addView(label("Install and manage SN runtime packages.", 13, MUTED))
        page.addView(space(16))
        val install = card()
        install.addView(label("SN Runtime Manager", 18, WHITE, true))
        install.addView(label("Import a versioned runtime ZIP. SN verifies its manifest, ARM64 ABI, paths and SHA-256 checksums before installation.", 13, MUTED))
        install.addView(actionButton("＋  INSTALL TRANSLATION LAYER") { chooseRuntimePackage() })
        page.addView(install)
        val installed = runtimeManager.installed()
        page.addView(label("INSTALLED  ·  ${installed.size}", 11, MUTED, true))
        if (installed.isEmpty()) {
            val empty = card()
            empty.addView(label("No runtimes installed", 15, WHITE, true))
            empty.addView(label("Installed translation layers will appear here.", 12, MUTED))
            page.addView(empty)
        } else installed.forEach { runtime ->
            val item = card()
            item.addView(label(runtime.name, 17, WHITE, true))
            item.addView(label("Version ${runtime.version}  ·  ${runtime.abi}", 12, MUTED))
            item.addView(label("IMPORTED · NOT ACTIVATED", 10, ACCENT, true))
            page.addView(item)
        }
        val warning = card()
        warning.addView(label("Activation is unavailable", 14, WHITE, true))
        warning.addView(label("Imported packages remain inert. SN does not load their native libraries.", 12, MUTED))
        page.addView(warning)
    }

    private fun renderDevice() {
        page.addView(label("Device & diagnostics", 25, WHITE, true))
        page.addView(label("Hardware capabilities detected by SN.", 13, MUTED))
        page.addView(space(16))
        diagnosticCard("HOST ABI", safeDiagnostic { nativeHostAbi() })
        diagnosticCard("VULKAN", safeDiagnostic { nativeVulkanCapabilities() })
        diagnosticCard("NATIVE CORE", safeDiagnostic { nativeRuntimeVersion() })
        diagnosticCard("MEMORY", safeDiagnostic { nativeMemoryBudgetSummary() })
        diagnosticCard("GUEST EXECUTION GATE", safeDiagnostic { nativeGuestExecutionStatus() })
        diagnosticCard("MEMORY PLATFORM TEST", safeDiagnostic { nativeMemoryPlatformDiagnostics() })
        val info = card()
        info.addView(label("Target device", 15, WHITE, true))
        info.addView(label("Initial target: Snapdragon 7s Gen 3 · Adreno 810 · Android ARM64. Performance and compatibility must be measured on hardware.", 12, MUTED))
        page.addView(info)
    }

    private fun safeDiagnostic(read: () -> String): String = runCatching(read).getOrElse { "Diagnostic unavailable: ${it.javaClass.simpleName}" }

    private fun diagnosticCard(title: String, value: String) {
        val item = card()
        item.addView(label(title, 10, ACCENT, true))
        item.addView(label(value, 13, WHITE))
        page.addView(item)
    }

    private fun chooseRuntimePackage() {
        startActivityForResult(Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
            addCategory(Intent.CATEGORY_OPENABLE); type = "*/*"
        }, REQUEST_RUNTIME_PACKAGE)
    }

    private fun chooseGameFile() {
        startActivityForResult(Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
            addCategory(Intent.CATEGORY_OPENABLE); type = "*/*"
        }, REQUEST_GAME_FILE)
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
                postUi { Toast.makeText(this, "Installed ${runtime.name} ${runtime.version}", Toast.LENGTH_LONG).show(); if (currentPage == PAGE_RUNTIMES) showPage(PAGE_RUNTIMES) }
            } catch (error: Exception) {
                postUi { Toast.makeText(this, "Install failed: ${error.message}", Toast.LENGTH_LONG).show() }
            } finally { temporary?.delete() }
        }
    }

    private fun registerGame(uri: Uri) {
        val name = queryDisplayName(uri) ?: uri.lastPathSegment ?: "Switch game"
        val extension = name.substringAfterLast('.', "").lowercase()
        if (extension !in setOf("nsp", "xci", "nsz", "xcz", "nro")) {
            Toast.makeText(this, "Unsupported file. Select NSP, XCI, NSZ, XCZ or NRO.", Toast.LENGTH_LONG).show()
            return
        }
        try { contentResolver.takePersistableUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION) } catch (_: Exception) { }
        val games = loadGames()
        val duplicate = (0 until games.length()).any { games.optJSONObject(it)?.optString("uri") == uri.toString() }
        if (!duplicate) {
            games.put(JSONObject().put("name", name).put("format", extension).put("uri", uri.toString()))
            getSharedPreferences(PREFS, MODE_PRIVATE).edit().putString(KEY_GAMES, games.toString()).apply()
        }
        Toast.makeText(this, if (duplicate) "Game already in library" else "Added $name", Toast.LENGTH_SHORT).show()
        if (currentPage == PAGE_LIBRARY) showPage(PAGE_LIBRARY)
    }

    private fun queryDisplayName(uri: Uri): String? = runCatching {
        contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { c ->
            if (c.moveToFirst()) c.getString(0) else null
        }
    }.getOrNull()

    private fun queryFileSize(uri: Uri): String? = runCatching {
        contentResolver.query(uri, arrayOf(OpenableColumns.SIZE), null, null, null)?.use { c ->
            if (c.moveToFirst() && !c.isNull(0)) android.text.format.Formatter.formatFileSize(this, c.getLong(0)) else null
        }
    }.getOrNull()

    private fun canRead(uri: Uri): Boolean = runCatching {
        contentResolver.openFileDescriptor(uri, "r")?.use { true } ?: false
    }.getOrDefault(false)

    private fun profileFor(uri: String): JSONObject = runCatching {
        JSONObject(getSharedPreferences(PREFS, MODE_PRIVATE).getString(PROFILE_PREFIX + uri, "{}"))
    }.getOrElse { JSONObject() }

    private fun saveProfile(uri: String, profile: JSONObject) {
        getSharedPreferences(PREFS, MODE_PRIVATE).edit().putString(PROFILE_PREFIX + uri, profile.toString()).apply()
    }

    private fun loadGames(): JSONArray = runCatching {
        JSONArray(getSharedPreferences(PREFS, MODE_PRIVATE).getString(KEY_GAMES, "[]"))
    }.getOrElse { JSONArray() }

    private fun postUi(action: () -> Unit) {
        if (!destroyed.get()) runOnUiThread { if (!destroyed.get()) action() }
    }

    private fun navItem(text: String) = TextView(this).apply {
        this.text = text; textSize = 11f; gravity = Gravity.CENTER
        setTypeface(null, android.graphics.Typeface.BOLD); setTextColor(MUTED)
    }

    private fun label(text: String, size: Int, color: Int, bold: Boolean = false) = TextView(this).apply {
        this.text = text; textSize = size.toFloat(); setTextColor(color)
        if (bold) setTypeface(null, android.graphics.Typeface.BOLD)
        setPadding(0, 0, 0, dp(7))
    }

    private fun card() = LinearLayout(this).apply {
        orientation = LinearLayout.VERTICAL; setPadding(dp(16), dp(16), dp(16), dp(14)); setBackgroundColor(PANEL)
        layoutParams = LinearLayout.LayoutParams(-1, -2).apply { bottomMargin = dp(12) }
    }

    private fun actionButton(text: String, enabled: Boolean = true, action: () -> Unit) = Button(this).apply {
        this.text = text; isAllCaps = false; isEnabled = enabled; setOnClickListener { action() }
    }

    private fun space(height: Int) = View(this).apply { layoutParams = LinearLayout.LayoutParams(1, dp(height)) }
    private fun dp(value: Int): Int = (value * resources.displayMetrics.density).toInt()

    override fun onDestroy() {
        destroyed.set(true)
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
        private const val PROFILE_PREFIX = "profile:"
        private val BG = Color.rgb(11, 15, 20)
        private val PANEL = Color.rgb(25, 32, 42)
        private val WHITE = Color.rgb(239, 244, 250)
        private val MUTED = Color.rgb(151, 164, 181)
        private val ACCENT = Color.rgb(83, 190, 255)
        private val WARNING = Color.rgb(255, 171, 92)
        init { System.loadLibrary("switchruntime") }
    }
}
