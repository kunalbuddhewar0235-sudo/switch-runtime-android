package dev.switchruntime

import android.app.Activity
import android.app.AlertDialog
import android.content.pm.ActivityInfo
import android.content.res.Configuration
import android.content.Intent
import android.graphics.Color
import android.graphics.BitmapFactory
import android.net.Uri
import android.os.Bundle
import android.provider.OpenableColumns
import android.view.Gravity
import android.view.View
import android.view.MotionEvent
import android.view.WindowManager
import android.widget.Button
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.ImageView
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
    private external fun nativeSubmitControllerState(buttons: Long, leftX: Float, leftY: Float, rightX: Float, rightY: Float)
    private external fun nativeControllerInputStatus(): String

    private lateinit var runtimeManager: RuntimePackageManager
    private lateinit var keyVault: SnKeyVault
    private lateinit var deviceHealth: SnDeviceHealth
    private var thermalSummaryView: TextView? = null
    private lateinit var page: LinearLayout
    private lateinit var navLibrary: TextView
    private lateinit var navRuntimes: TextView
    private lateinit var navDevice: TextView
    private lateinit var navKeys: TextView
    private lateinit var shellHeader: LinearLayout
    private lateinit var shellNav: LinearLayout
    private lateinit var shellScroll: ScrollView
    private var libraryFilter = FILTER_ALL
    private var libraryQuery = ""
    private val io = Executors.newSingleThreadExecutor()
    private val destroyed = AtomicBoolean(false)
    private var currentPage = PAGE_LIBRARY
    private var selectedGameUri: String? = null
    private var sessionGameUri: String? = null
    private var pendingContentKind: String? = null
    private var sessionAutoRotate = true
    private var sessionPaused = false
    private var sessionTouchControls = true
    private var edgeSwipeStartX = Float.NaN
    private var edgeSwipeStartY = 0f

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        runtimeManager = RuntimePackageManager(this)
        keyVault = SnKeyVault(this)
        deviceHealth = SnDeviceHealth(this)
        val prefs = getSharedPreferences(PREFS, MODE_PRIVATE)
        ACCENT = when (prefs.getString(SETTING_ACCENT, "Ocean")) {
            "Nintendo Red" -> Color.rgb(230, 0, 45)
            "Violet" -> Color.rgb(177, 128, 255)
            else -> Color.rgb(83, 190, 255)
        }
        sessionAutoRotate = prefs.getBoolean(SETTING_ROTATE_DEFAULT, true)
        sessionTouchControls = prefs.getBoolean(SETTING_TOUCH_DEFAULT, true)
        window.statusBarColor = BG
        window.navigationBarColor = BG
        renderShell()
        showPage(PAGE_LIBRARY)
    }

    private fun renderShell() {
        val root = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setBackgroundColor(BG) }
        val header = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setPadding(dp(22), dp(16), dp(22), dp(12))
        }
        val menuButton = label("☰", 25, WHITE, true).apply {
            contentDescription = "Open navigation"; isFocusable = true
            setPadding(0, dp(8), dp(16), dp(8)); setOnClickListener { showNavigationDrawer() }
        }
        header.addView(menuButton)
        val brand = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        brand.addView(label("SN", 30, WHITE, true))
        brand.addView(label("SWITCH NATIVE", 10, MUTED, true))
        header.addView(brand, LinearLayout.LayoutParams(0, -2, 1f))
        val settingsShortcut = label("⚙  SETTINGS", 10, ACCENT, true).apply {
            isFocusable = true
            setPadding(dp(10), dp(10), 0, dp(10))
            setOnClickListener { selectedGameUri = null; showPage(PAGE_SETTINGS) }
        }
        header.addView(settingsShortcut)
        shellHeader = header
        root.addView(header)
        val scroll = ScrollView(this).apply {
            isFillViewport = true
            clipToPadding = false
            setPadding(dp(16), 0, dp(16), dp(18))
        }
        shellScroll = scroll
        page = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        scroll.addView(page)
        root.addView(scroll, LinearLayout.LayoutParams(-1, 0, 1f))
        val nav = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER
            setPadding(dp(8), dp(8), dp(8), dp(10))
            setBackgroundColor(Color.rgb(16, 20, 27))
            elevation = dp(10).toFloat()
        }
        navLibrary = navItem("GAMES")
        navRuntimes = navItem("RUNTIMES")
        navDevice = navItem("SYSTEM")
        navKeys = navItem("KEYS")
        listOf(navLibrary, navRuntimes, navDevice, navKeys).forEach {
            nav.addView(it, LinearLayout.LayoutParams(0, dp(52), 1f))
        }
        navLibrary.setOnClickListener { selectedGameUri = null; showPage(PAGE_LIBRARY) }
        navRuntimes.setOnClickListener { selectedGameUri = null; showPage(PAGE_RUNTIMES) }
        navDevice.setOnClickListener { selectedGameUri = null; showPage(PAGE_DEVICE) }
        navKeys.setOnClickListener { selectedGameUri = null; showPage(PAGE_KEYS) }
        shellNav = nav
        root.addView(nav)
        setContentView(root)
    }

    private fun showPage(target: String) {
        currentPage = target
        val inSession = target == PAGE_SESSION
        shellHeader.visibility = if (inSession) View.GONE else View.VISIBLE
        shellNav.visibility = if (inSession) View.GONE else View.VISIBLE
        shellScroll.setPadding(if (inSession) 0 else dp(16), 0, if (inSession) 0 else dp(16), if (inSession) 0 else dp(18))
        // SN is a landscape-only console interface on every screen.
        requestedOrientation = ActivityInfo.SCREEN_ORIENTATION_LANDSCAPE
        if (target == PAGE_SESSION) window.decorView.post { enterImmersiveSession() } else leaveImmersiveSession()
        page.removeAllViews()
        navLibrary.setTextColor(if (target == PAGE_LIBRARY) ACCENT else MUTED)
        navRuntimes.setTextColor(if (target == PAGE_RUNTIMES) ACCENT else MUTED)
        navDevice.setTextColor(if (target == PAGE_DEVICE) ACCENT else MUTED)
        navKeys.setTextColor(if (target == PAGE_KEYS) ACCENT else MUTED)
        when (target) {
            PAGE_LIBRARY -> if (selectedGameUri == null) renderLibrary() else renderGameDetails(selectedGameUri!!)
            PAGE_HOME -> renderLibrary()
            PAGE_HOME_BREW -> renderHomebrew()
            PAGE_UPDATES -> renderLinkedContent(CONTENT_UPDATE)
            PAGE_DLC -> renderLinkedContent(CONTENT_DLC)
            PAGE_RUNTIMES -> renderRuntimes()
            PAGE_DEVICE -> renderDevice()
            PAGE_KEYS -> renderKeyManager()
            PAGE_SETTINGS -> renderSettings()
            PAGE_SESSION -> renderGameSession()
        }
    }

    private fun renderSettings() {
        val prefs = getSharedPreferences(PREFS, MODE_PRIVATE)
        page.addView(label("HOME  /  SETTINGS", 11, ACCENT, true))
        page.addView(label("Customize SN", 27, WHITE, true))
        page.addView(label("Arrange sections and tune the launcher experience.", 13, MUTED))
        page.addView(space(12))

        val sections = listOf(
            "Appearance" to "Accent colour and tile style",
            "Library" to "Game sorting and tile density",
            "Quick Panel" to "Edge gestures and session controls",
            "Input" to "Touch controls and rotation defaults",
            "System" to "Runtime, keys and device diagnostics",
            "About" to "Build status and compatibility"
        )
        val stored = prefs.getString(SETTING_ORDER, "") ?: ""
        val order = stored.split("|").filter { it in sections.map { s -> s.first } }.toMutableList()
        sections.map { it.first }.forEach { if (it !in order) order.add(it) }

        page.addView(label("SETTINGS LAYOUT  ·  MOVE SECTIONS", 10, ACCENT, true))
        order.toList().forEachIndexed { index, name ->
            val description = sections.first { it.first == name }.second
            val row = LinearLayout(this).apply {
                orientation = LinearLayout.HORIZONTAL
                gravity = Gravity.CENTER_VERTICAL
                setPadding(dp(12), dp(8), dp(8), dp(8))
                background = roundedPanel(PANEL, dp(12))
                layoutParams = LinearLayout.LayoutParams(-1, -2).apply { bottomMargin = dp(7) }
            }
            val textColumn = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
            textColumn.addView(label(name, 14, WHITE, true))
            textColumn.addView(label(description, 10, MUTED))
            row.addView(textColumn, LinearLayout.LayoutParams(0, -2, 1f))
            val up = Button(this).apply {
                text = "↑"; isAllCaps = false; isEnabled = index > 0
                setOnClickListener {
                    val moved = order.removeAt(index); order.add(index - 1, moved)
                    prefs.edit().putString(SETTING_ORDER, order.joinToString("|")).apply()
                    showPage(PAGE_SETTINGS)
                }
            }
            val down = Button(this).apply {
                text = "↓"; isAllCaps = false; isEnabled = index < order.lastIndex
                setOnClickListener {
                    val moved = order.removeAt(index); order.add(index + 1, moved)
                    prefs.edit().putString(SETTING_ORDER, order.joinToString("|")).apply()
                    showPage(PAGE_SETTINGS)
                }
            }
            row.addView(up)
            row.addView(down)
            row.setOnClickListener { openSettingsSection(name) }
            page.addView(row)
        }
        page.addView(label("Tap a section to edit it. Use the arrows to rearrange the settings menu; the order is saved on this device.", 11, MUTED))
        page.addView(actionButton("RESTORE DEFAULT SETTINGS ORDER") {
            prefs.edit().remove(SETTING_ORDER).apply()
            showPage(PAGE_SETTINGS)
        })
    }

    private fun openSettingsSection(section: String) {
        val prefs = getSharedPreferences(PREFS, MODE_PRIVATE)
        when (section) {
            "Appearance" -> {
                val choices = arrayOf("Ocean", "Nintendo Red", "Violet")
                val current = prefs.getString(SETTING_ACCENT, "Ocean")
                val selected = choices.indexOf(current).coerceAtLeast(0)
                AlertDialog.Builder(this).setTitle("Accent theme")
                    .setSingleChoiceItems(choices, selected) { dialog, which ->
                        prefs.edit().putString(SETTING_ACCENT, choices[which]).apply()
                        ACCENT = when (choices[which]) {
                            "Nintendo Red" -> Color.rgb(230, 0, 45)
                            "Violet" -> Color.rgb(177, 128, 255)
                            else -> Color.rgb(83, 190, 255)
                        }
                        dialog.dismiss()
                        showPage(PAGE_SETTINGS)
                    }.setNegativeButton("Cancel", null).show()
            }
            "Library" -> {
                val sortChoices = arrayOf("Added order", "Name A–Z")
                val sort = prefs.getString(SETTING_SORT, "Added order")
                val compact = android.widget.Switch(this).apply {
                    text = "Compact game tiles"
                    isChecked = prefs.getBoolean(SETTING_COMPACT_TILES, false)
                }
                val panel = LinearLayout(this).apply {
                    orientation = LinearLayout.VERTICAL
                    setPadding(dp(20), dp(8), dp(20), 0)
                    addView(label("Sort games", 12, MUTED, true))
                    val spinner = android.widget.Spinner(this@MainActivity)
                    spinner.adapter = android.widget.ArrayAdapter(this@MainActivity, android.R.layout.simple_spinner_dropdown_item, sortChoices)
                    spinner.setSelection(sortChoices.indexOf(sort).coerceAtLeast(0))
                    addView(spinner)
                    addView(compact)
                    tag = spinner
                }
                AlertDialog.Builder(this).setTitle("Library settings").setView(panel)
                    .setNegativeButton("Cancel", null)
                    .setPositiveButton("Save") { _, _ ->
                        val spinner = panel.tag as android.widget.Spinner
                        prefs.edit().putString(SETTING_SORT, sortChoices[spinner.selectedItemPosition])
                            .putBoolean(SETTING_COMPACT_TILES, compact.isChecked).apply()
                        showPage(PAGE_SETTINGS)
                    }.show()
            }
            "Quick Panel" -> {
                val edge = android.widget.Switch(this).apply {
                    text = "Open quick panel with edge swipe"
                    isChecked = prefs.getBoolean(SETTING_EDGE_PANEL, true)
                }
                AlertDialog.Builder(this).setTitle("Quick panel")
                    .setView(LinearLayout(this).apply {
                        orientation = LinearLayout.VERTICAL
                        setPadding(dp(20), dp(8), dp(20), 0)
                        addView(edge)
                        addView(label("The session drawer remains available from the session screen. The global quick panel is available from library and settings screens.", 11, MUTED))
                    })
                    .setNegativeButton("Cancel", null)
                    .setPositiveButton("Save") { _, _ ->
                        prefs.edit().putBoolean(SETTING_EDGE_PANEL, edge.isChecked).apply()
                    }.show()
            }
            "Input" -> {
                val orientationNote = label("Display orientation: Landscape only", 13, ACCENT, true)
                val touch = android.widget.Switch(this).apply {
                    text = "Enable touch controller by default"
                    isChecked = prefs.getBoolean(SETTING_TOUCH_DEFAULT, true)
                }
                AlertDialog.Builder(this).setTitle("Input and session defaults")
                    .setView(LinearLayout(this).apply {
                        orientation = LinearLayout.VERTICAL
                        setPadding(dp(20), dp(8), dp(20), 0)
                        addView(orientationNote); addView(touch)
                    })
                    .setNegativeButton("Cancel", null)
                    .setPositiveButton("Save") { _, _ ->
                        prefs.edit().putBoolean(SETTING_TOUCH_DEFAULT, touch.isChecked).apply()
                        sessionAutoRotate = false
                        sessionTouchControls = touch.isChecked
                    }.show()
            }
            "System" -> AlertDialog.Builder(this).setTitle("System")
                .setMessage("Open System for device diagnostics, Runtime Manager for packages, or Keys for your encrypted key vault.")
                .setItems(arrayOf("Device diagnostics", "Runtime Manager", "Key manager")) { _, which ->
                    when (which) {
                        0 -> showPage(PAGE_DEVICE)
                        1 -> showPage(PAGE_RUNTIMES)
                        else -> showPage(PAGE_KEYS)
                    }
                }.show()
            "About" -> AlertDialog.Builder(this).setTitle("SN · Switch Native")
                .setMessage("Console-style Android launcher and compatibility-runtime shell. This build does not yet execute Switch games; CPU context switching, Horizon services, title loading and NVN/Maxwell-to-Vulkan rendering remain under development.")
                .setPositiveButton("OK", null).show()
        }
    }

    private fun renderLibrary() {
        page.addView(label("HOME  /  GAME LIBRARY", 11, ACCENT, true))
        page.addView(label("Your games", 28, WHITE, true))
        page.addView(label("Your collection, ready when the runtime is.", 13, MUTED))
        val libraryActions = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        libraryActions.addView(actionButton("⌕  SEARCH") { showLibrarySearch() }, LinearLayout.LayoutParams(0, -2, 1f).apply { rightMargin = dp(6) })
        libraryActions.addView(actionButton("▤  BROWSE FILES") { chooseGameFile() }, LinearLayout.LayoutParams(0, -2, 1f).apply { leftMargin = dp(6) })
        page.addView(libraryActions)
        page.addView(space(8))
        val hero = card().apply {
            setPadding(dp(20), dp(20), dp(20), dp(18))
            background = roundedPanel(Color.rgb(28, 37, 50), dp(18))
        }
        hero.addView(label("SN  ·  uLAUNCH-INSPIRED HOME", 10, ACCENT, true))
        hero.addView(space(6))
        hero.addView(label("One place for your Switch library.", 21, WHITE, true))
        hero.addView(label("Import your own game files, manage runtime packages and check device readiness.", 12, MUTED))
        hero.addView(actionButton("＋  ADD GAME FILE") { chooseGameFile() })
        page.addView(hero)

        val games = loadGames()
        val sortMode = getSharedPreferences(PREFS, MODE_PRIVATE).getString(SETTING_SORT, "Added order")
        val orderedGames = (0 until games.length()).mapNotNull { games.optJSONObject(it) }
            .let { list -> if (sortMode == "Name A–Z") list.sortedBy { it.optString("name").lowercase() } else list }
        val count = orderedGames.size
        val folders = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        folders.addView(shortcutTile("GAMES", "${orderedGames.count { it.optString("format").lowercase() != "nro" }} titles") {
            libraryFilter = FILTER_GAMES; selectedGameUri = null; showPage(PAGE_LIBRARY)
        }, LinearLayout.LayoutParams(0, -2, 1f).apply { rightMargin = dp(5) })
        folders.addView(shortcutTile("HOMEBREW", "${orderedGames.count { it.optString("format").lowercase() == "nro" }} apps") {
            showPage(PAGE_HOME_BREW)
        }, LinearLayout.LayoutParams(0, -2, 1f).apply { leftMargin = dp(5) })
        page.addView(label("FOLDERS", 10, ACCENT, true)); page.addView(folders)
        val visibleGames = orderedGames.filter { item ->
            val format = item.optString("format").lowercase()
            val categoryMatch = when (libraryFilter) {
                FILTER_GAMES -> format != "nro"
                FILTER_HOME_BREW -> format == "nro"
                else -> true
            }
            categoryMatch && (libraryQuery.isBlank() || item.optString("name").contains(libraryQuery, true) || format.contains(libraryQuery, true))
        }
        val heading = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setPadding(0, dp(10), 0, dp(8))
        }
        heading.addView(label(if (libraryFilter == FILTER_GAMES) "GAMES" else "ALL GAMES", 11, WHITE, true), LinearLayout.LayoutParams(0, -2, 1f))
        heading.addView(label(if (libraryQuery.isBlank()) "${visibleGames.size} IN VIEW" else "${visibleGames.size} RESULTS", 10, MUTED, true))
        page.addView(heading)

        if (visibleGames.isEmpty()) {
            val empty = card().apply { background = roundedPanel(PANEL, dp(16)) }
            empty.addView(label("Your library is empty", 17, WHITE, true))
            empty.addView(label("Added NSP, XCI, NSZ, XCZ or NRO file references will appear here as selectable game tiles.", 12, MUTED))
            page.addView(empty)
        } else {
            val strip = android.widget.HorizontalScrollView(this).apply {
                isHorizontalScrollBarEnabled = false
                clipToPadding = false
                setPadding(0, dp(2), 0, dp(12))
            }
            val row = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
            val palette = listOf(Color.rgb(48, 67, 91), Color.rgb(75, 49, 73), Color.rgb(43, 78, 76), Color.rgb(83, 65, 42))
            for (i in visibleGames.indices) {
                val item = visibleGames[i]
                val uri = item.optString("uri")
                val name = item.optString("name", "Unknown game")
                val format = item.optString("format", "GAME FILE").uppercase()
                val available = canRead(Uri.parse(uri))
                val tile = LinearLayout(this).apply {
                    orientation = LinearLayout.VERTICAL
                    setPadding(dp(14), dp(14), dp(14), dp(12))
                    background = roundedPanel(palette[i % palette.size], dp(14))
                    isFocusable = true
                    isClickable = true
                    setOnClickListener { selectedGameUri = uri; showPage(PAGE_LIBRARY) }
                }
                val artworkUri = item.optString("artworkUri")
                val cover = ImageView(this).apply {
                    scaleType = ImageView.ScaleType.CENTER_CROP
                    background = roundedPanel(Color.argb(70, 0, 0, 0), dp(10))
                    if (artworkUri.isNotBlank()) loadArtworkInto(this, Uri.parse(artworkUri), 420, 620)
                    else setImageResource(android.R.drawable.ic_menu_gallery)
                    contentDescription = "$name artwork"
                }
                tile.addView(cover, LinearLayout.LayoutParams(-1, dp(112)))
                tile.addView(space(10))
                tile.addView(label(name, 14, WHITE, true))
                tile.addView(label(format, 9, Color.rgb(180, 218, 255), true))
                tile.addView(label(if (available) "SOURCE READY" else "SOURCE MISSING", 9, if (available) Color.rgb(150, 220, 175) else WARNING, true))
                val compact = getSharedPreferences(PREFS, MODE_PRIVATE).getBoolean(SETTING_COMPACT_TILES, false)
                tile.layoutParams = LinearLayout.LayoutParams(dp(if (compact) 142 else 164), dp(if (compact) 180 else 202)).apply { rightMargin = dp(10) }
                row.addView(tile)
            }
            strip.addView(row)
            page.addView(strip)
            page.addView(actionButton("＋  ADD ANOTHER GAME") { chooseGameFile() })
        }

        page.addView(space(4))
        page.addView(label("SYSTEM SHORTCUTS", 11, WHITE, true))
        val shortcuts = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        shortcuts.addView(shortcutTile("RUNTIMES", "Manage packages") {
            selectedGameUri = null; showPage(PAGE_RUNTIMES)
        }, LinearLayout.LayoutParams(0, -2, 1f).apply { rightMargin = dp(6) })
        shortcuts.addView(shortcutTile("SYSTEM", "Device checks") {
            selectedGameUri = null; showPage(PAGE_DEVICE)
        }, LinearLayout.LayoutParams(0, -2, 1f).apply { leftMargin = dp(6) })
        page.addView(shortcuts)

        val status = card().apply { background = roundedPanel(Color.rgb(25, 31, 40), dp(14)) }
        status.addView(label("RUNTIME READINESS", 10, ACCENT, true))
        status.addView(label("Library and controller preview are available. Game execution remains locked until the CPU, Horizon and graphics backends pass their acceptance tests.", 12, MUTED))
        page.addView(status)
    }

    private fun shortcutTile(title: String, subtitle: String, action: () -> Unit): LinearLayout {
        val tile = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(13), dp(14), dp(10), dp(12))
            background = roundedPanel(PANEL, dp(12))
            isFocusable = true
            isClickable = true
            setOnClickListener { action() }
        }
        tile.addView(label(title, 11, WHITE, true))
        tile.addView(label(subtitle, 10, MUTED))
        return tile
    }

    private fun roundedPanel(color: Int, radius: Int): android.graphics.drawable.GradientDrawable =
        android.graphics.drawable.GradientDrawable().apply {
            setColor(color)
            cornerRadius = radius.toFloat()
        }

    private fun renderGameDetails(uriString: String) {
        val games = loadGames()
        val index = (0 until games.length()).firstOrNull { games.optJSONObject(it)?.optString("uri") == uriString }
        val item = index?.let { games.optJSONObject(it) }
        if (item == null) { selectedGameUri = null; renderLibrary(); return }
        page.addView(actionButton("←  BACK TO LIBRARY") { selectedGameUri = null; showPage(PAGE_LIBRARY) })
        page.addView(space(8))
        page.addView(label(item.optString("name", "Game"), 24, WHITE, true))
        val artworkUri = item.optString("artworkUri")
        if (artworkUri.isNotBlank()) {
            val artwork = ImageView(this).apply { scaleType = ImageView.ScaleType.CENTER_CROP; contentDescription = "Game artwork" }
            page.addView(artwork, LinearLayout.LayoutParams(-1, dp(180)))
            loadArtworkInto(artwork, Uri.parse(artworkUri), 960, 540)
        }
        page.addView(actionButton("▧  SET GAME ARTWORK") { chooseGameArtwork(uriString) })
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
        renderContentGroup(uriString, CONTENT_UPDATE, "GAME UPDATE")
        renderContentGroup(uriString, CONTENT_DLC, "DLC")
        page.addView(actionButton(if (available) "▶  OPEN SESSION PREVIEW" else "SESSION PREVIEW · SOURCE UNAVAILABLE", enabled = available) {
            sessionGameUri = uriString; sessionPaused = false
            window.decorView.post { showPage(PAGE_SESSION); enterImmersiveSession() }
        })
        page.addView(actionButton("REMOVE FROM LIBRARY") { confirmRemove(uriString) })
        page.addView(label("Removing a game only removes its SN library entry and saved profile. The source file is never deleted.", 11, MUTED))
    }


    private fun renderGameSession() {
        val uri = sessionGameUri
        val game = uri?.let { target ->
            val games = loadGames()
            (0 until games.length()).mapNotNull { games.optJSONObject(it) }
                .firstOrNull { it.optString("uri") == target }
        }
        if (uri == null || game == null) {
            sessionGameUri = null
            selectedGameUri = null
            showPage(PAGE_LIBRARY)
            return
        }
        val savedSession = profileFor(uri)
        sessionAutoRotate = savedSession.optBoolean("sessionAutoRotate", sessionAutoRotate)
        sessionTouchControls = savedSession.optBoolean("sessionTouchControls", sessionTouchControls)
        page.addView(label(game.optString("name", "Game"), 18, WHITE, true))
        page.addView(label("SESSION PREVIEW · IMMERSIVE LANDSCAPE", 10, ACCENT, true))
        page.addView(label("Switch game execution is not enabled in this build.", 11, MUTED))
        page.addView(actionButton("SESSION MENU  ·  SWIPE FROM LEFT OR RIGHT EDGE") { showSessionMenu() })
        SnLog.info("game_session_opened", "sensor landscape requested")
        page.addView(actionButton(if (sessionAutoRotate) "AUTO ROTATE: ON  ·  TAP TO LOCK" else "AUTO ROTATE: OFF  ·  TAP TO ENABLE") {
            sessionAutoRotate = !sessionAutoRotate
            SnLog.info("session_rotation_changed", if (sessionAutoRotate) "sensor landscape" else "fixed landscape")
            showPage(PAGE_SESSION)
        })
        val controllerCard = card()
        controllerCard.addView(label("TOUCH CONTROLLER", 11, ACCENT, true))
        controllerCard.addView(label("Eden-inspired layout · multi-touch buttons and analog area", 12, MUTED))
        val controllerStatus = label("Input bridge ready · no buttons pressed", 11, WHITE)
        val controller = SnControllerView(this).apply {
            isEnabled = sessionTouchControls && !sessionPaused
            alpha = if (sessionPaused) 0.35f else 1.0f
            onStateChanged = { state ->
                if (!sessionPaused && sessionTouchControls) {
                val buttons = state.buttons
                val bitIndex = mapOf(
                    "A" to 0, "B" to 1, "X" to 2, "Y" to 3,
                    "UP" to 4, "DOWN" to 5, "LEFT" to 6, "RIGHT" to 7,
                    "L" to 8, "R" to 9, "ZL" to 10, "ZR" to 11,
                    "PLUS" to 12, "MINUS" to 13
                )
                val mask = buttons.fold(0L) { acc, name ->
                    val bit = bitIndex[name]
                    if (bit == null) acc else acc or (1L shl bit)
                }
                nativeSubmitControllerState(mask, state.leftX, state.leftY, state.rightX, state.rightY)
                controllerStatus.text = safeDiagnostic { nativeControllerInputStatus() }
                }
            }
        }
        controllerCard.addView(controller, LinearLayout.LayoutParams(-1, dp(340)))
        controllerCard.addView(controllerStatus)
        page.addView(controllerCard)
        val gate = card()
        gate.addView(label(if (sessionPaused) "SESSION PAUSED · INPUT PREVIEW ONLY" else "RUNTIME EXECUTION BLOCKED", 12, WARNING, true))
        gate.addView(label("Touch events now flow through the SN event queue and JNI into a native controller-state snapshot. The guest input consumer is not connected yet, so this does not control a running game. CPU context, Horizon services, title-content handling, NVN/Maxwell translation and Vulkan presentation remain incomplete.", 12, MUTED))
        gate.addView(label(safeDiagnostic { nativeControllerInputStatus() }, 11, MUTED))
        page.addView(gate)
    }

    private fun enterImmersiveSession() {
        window.addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN)
        if (android.os.Build.VERSION.SDK_INT >= 30) {
            window.setDecorFitsSystemWindows(false)
            window.insetsController?.let { it.systemBarsBehavior = android.view.WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE; it.hide(android.view.WindowInsets.Type.statusBars() or android.view.WindowInsets.Type.navigationBars()) }
        }
        @Suppress("DEPRECATION")
        window.decorView.systemUiVisibility = (
            View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY or
            View.SYSTEM_UI_FLAG_LAYOUT_STABLE or
            View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN or
            View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION or
            View.SYSTEM_UI_FLAG_FULLSCREEN or
            View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
        )
        window.decorView.setOnSystemUiVisibilityChangeListener { visibility ->
            val hidden = (visibility and View.SYSTEM_UI_FLAG_FULLSCREEN) != 0 &&
                (visibility and View.SYSTEM_UI_FLAG_HIDE_NAVIGATION) != 0
            if (currentPage == PAGE_SESSION && !hidden) window.decorView.post { enterImmersiveSession() }
        }
        if (android.os.Build.VERSION.SDK_INT >= 30) {
            window.insetsController?.let { controller ->
                controller.systemBarsBehavior = android.view.WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
                controller.hide(android.view.WindowInsets.Type.statusBars() or android.view.WindowInsets.Type.navigationBars())
            }
        }
    }

    private fun leaveImmersiveSession() {
        window.decorView.setOnSystemUiVisibilityChangeListener(null)
        if (android.os.Build.VERSION.SDK_INT >= 30) window.setDecorFitsSystemWindows(true)
        @Suppress("DEPRECATION")
        window.decorView.systemUiVisibility = View.SYSTEM_UI_FLAG_VISIBLE
        window.clearFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN)
    }

    override fun onResume() {
        super.onResume()
        if (currentPage == PAGE_SESSION) window.decorView.post { enterImmersiveSession() }
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (hasFocus && currentPage == PAGE_SESSION) window.decorView.post { enterImmersiveSession() }
    }

    override fun dispatchTouchEvent(event: MotionEvent): Boolean {
        val globalEdgeEnabled = getSharedPreferences(PREFS, MODE_PRIVATE)
            .getBoolean(SETTING_EDGE_PANEL, true)
        if (currentPage == PAGE_SESSION || globalEdgeEnabled) {
            // Avoid Android's outer system-back strip: use a narrow inward-swipe
            // band just inside it, on either side of the display.
            val systemGestureGuard = dp(24).toFloat()
            val edgeWidth = dp(48).toFloat()
            when (event.actionMasked) {
                MotionEvent.ACTION_DOWN -> {
                    edgeSwipeStartX = if ((event.x in systemGestureGuard..edgeWidth) ||
                        (event.x in (resources.displayMetrics.widthPixels - edgeWidth)..(resources.displayMetrics.widthPixels - systemGestureGuard))) event.x else Float.NaN
                    edgeSwipeStartY = event.y
                }
                MotionEvent.ACTION_UP -> {
                    val start = edgeSwipeStartX
                    if (!start.isNaN()) {
                        val dx = event.x - start
                        val dy = event.y - edgeSwipeStartY
                        if (kotlin.math.abs(dx) > dp(64) && kotlin.math.abs(dx) > kotlin.math.abs(dy) * 1.2f) {
                            edgeSwipeStartX = Float.NaN
                            val fromLeft = start < resources.displayMetrics.widthPixels / 2f
                            if (currentPage == PAGE_SESSION) showSessionMenu(fromLeft)
                            else showGlobalQuickPanel(fromLeft)
                            return true
                        }
                    }
                    edgeSwipeStartX = Float.NaN
                }
                MotionEvent.ACTION_CANCEL -> edgeSwipeStartX = Float.NaN
            }
        }
        return super.dispatchTouchEvent(event)
    }

    private fun showNavigationDrawer() {
        val panel = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setPadding(dp(18), dp(18), dp(18), dp(14)); background = roundedPanel(Color.rgb(18, 23, 31), dp(18)) }
        panel.addView(label("SN  /  NAVIGATION", 11, ACCENT, true)); panel.addView(label("Explore", 21, WHITE, true))
        val drawer = android.app.Dialog(this)
        fun destination(title: String, target: String) { panel.addView(actionButton(title) { selectedGameUri = null; if (target == PAGE_LIBRARY) libraryFilter = FILTER_ALL; drawer.dismiss(); showPage(target) }) }
        destination("⌂  HOME", PAGE_HOME)
        panel.addView(actionButton("▤  BROWSE FILES") { drawer.dismiss(); chooseGameFile() })
        destination("▦  ALL GAMES", PAGE_LIBRARY)
        destination("◇  HOMEBREW", PAGE_HOME_BREW)
        destination("↻  UPDATES", PAGE_UPDATES)
        destination("＋  DLC", PAGE_DLC)
        destination("⚙  RUNTIME", PAGE_RUNTIMES)
        destination("⚙  SETTINGS", PAGE_SETTINGS)
        panel.addView(actionButton("CLOSE") { drawer.dismiss() })
        drawer.setContentView(panel)
        drawer.window?.let { w -> w.setBackgroundDrawableResource(android.R.color.transparent); w.setLayout((resources.displayMetrics.widthPixels * 0.78f).toInt(), -1); w.setGravity(Gravity.LEFT or Gravity.CENTER_VERTICAL); w.addFlags(WindowManager.LayoutParams.FLAG_DIM_BEHIND); val p = w.attributes; p.dimAmount = 0.4f; w.attributes = p }
        drawer.show(); drawer.window?.setLayout((resources.displayMetrics.widthPixels * 0.78f).toInt(), -1)
    }

    private fun showLibrarySearch() {
        val field = android.widget.EditText(this).apply { hint = "Game title or file type"; setSingleLine(true); setText(libraryQuery); setSelection(text.length) }
        AlertDialog.Builder(this).setTitle("Search library").setView(field)
            .setNegativeButton("Cancel", null)
            .setNeutralButton("Clear") { _, _ -> libraryQuery = ""; showPage(PAGE_LIBRARY) }
            .setPositiveButton("Search") { _, _ -> libraryQuery = field.text.toString().trim(); showPage(PAGE_LIBRARY) }
            .show()
    }

    private fun renderLinkedContent(kind: String) {
        val heading = if (kind == CONTENT_UPDATE) "Updates" else "DLC"
        page.addView(label("LIBRARY  /  " + heading.uppercase(), 11, ACCENT, true))
        page.addView(label(heading, 27, WHITE, true))
        page.addView(label("Content references linked to titles in your library.", 13, MUTED))
        val games = loadGames()
        var count = 0
        for (i in 0 until games.length()) {
            val game = games.optJSONObject(i) ?: continue
            val gameUri = game.optString("uri")
            val records = loadContentFiles(gameUri, kind)
            for (j in 0 until records.length()) {
                val record = records.optJSONObject(j) ?: continue
                count++
                val item = card()
                item.addView(label(record.optString("name", "Content file"), 14, WHITE, true))
                item.addView(label("TITLE  ·  " + game.optString("name", "Unknown title"), 11, ACCENT, true))
                item.addView(label(if (canRead(Uri.parse(record.optString("uri")))) "Source available" else "Source unavailable", 11, MUTED))
                item.addView(actionButton("OPEN LINKED TITLE") { selectedGameUri = gameUri; showPage(PAGE_LIBRARY) })
                page.addView(item)
            }
        }
        if (count == 0) {
            val empty = card()
            empty.addView(label("No " + heading + " linked yet", 16, WHITE, true))
            empty.addView(label("Open a title in Games and attach its " + heading + " file from the title details screen.", 12, MUTED))
            page.addView(empty)
        }
        page.addView(label(count.toString() + " linked file reference(s). SN does not install or apply these files yet.", 11, MUTED))
    }

    private fun renderHomebrew() {
        page.addView(label("HOME  /  HOMEBREW", 11, ACCENT, true)); page.addView(label("Homebrew", 27, WHITE, true)); page.addView(label("Your registered NRO homebrew files.", 13, MUTED))
        val games = loadGames(); val items = (0 until games.length()).mapNotNull { games.optJSONObject(it) }.filter { it.optString("format").equals("nro", true) }
        if (items.isEmpty()) { val empty = card(); empty.addView(label("No homebrew apps yet", 16, WHITE, true)); empty.addView(label("Add an NRO file from Games. Homebrew execution is not implemented yet.", 12, MUTED)); page.addView(empty) }
        else items.forEach { item -> val uri = item.optString("uri"); page.addView(shortcutTile(item.optString("name", "Homebrew"), if (canRead(Uri.parse(uri))) "NRO · source available" else "NRO · source missing") { selectedGameUri = uri; showPage(PAGE_LIBRARY) }) }
        page.addView(label("NRO files are catalogued only; SN does not execute homebrew binaries yet.", 11, MUTED))
    }

    private fun showGlobalQuickPanel(fromLeftEdge: Boolean) {
        if (currentPage == PAGE_SESSION) return
        val panel = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(18), dp(16), dp(18), dp(12))
            background = roundedPanel(Color.rgb(18, 23, 31), dp(18))
        }
        panel.addView(label("SN  /  QUICK PANEL", 11, ACCENT, true))
        panel.addView(label("Quick access", 20, WHITE, true))
        panel.addView(label("Swipe from either edge to open this panel.", 11, MUTED))
        val quickDialog = android.app.Dialog(this)
        fun entry(title: String, target: String) {
            panel.addView(actionButton(title) {
                quickDialog.dismiss()
                selectedGameUri = null
                showPage(target)
            })
        }
        entry("HOME  ·  GAME LIBRARY", PAGE_LIBRARY)
        entry("RUNTIME MANAGER", PAGE_RUNTIMES)
        entry("DEVICE DIAGNOSTICS", PAGE_DEVICE)
        entry("KEY MANAGER", PAGE_KEYS)
        entry("SETTINGS", PAGE_SETTINGS)
        panel.addView(actionButton("CLOSE") { quickDialog.dismiss() })
        quickDialog.setContentView(panel)
        quickDialog.window?.let { w ->
            w.setBackgroundDrawableResource(android.R.color.transparent)
            w.setLayout((resources.displayMetrics.widthPixels * 0.84f).toInt(), -2)
            w.setGravity(if (fromLeftEdge) Gravity.LEFT or Gravity.CENTER_VERTICAL else Gravity.RIGHT or Gravity.CENTER_VERTICAL)
            w.addFlags(WindowManager.LayoutParams.FLAG_DIM_BEHIND)
            val params = w.attributes
            params.dimAmount = 0.42f
            w.attributes = params
        }
        quickDialog.show()
        quickDialog.window?.setLayout((resources.displayMetrics.widthPixels * 0.84f).toInt(), -2)
    }

    private fun showSessionMenu(fromLeftEdge: Boolean = true) {
        if (currentPage != PAGE_SESSION) return
        val panel = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(20), dp(8), dp(20), dp(8))
        }
        panel.addView(label("SESSION CONTROL", 11, ACCENT, true))
        panel.addView(label("Swipe in from either screen edge to open this panel.", 12, MUTED))
        val pauseText = if (sessionPaused) "RESUME SESSION" else "PAUSE SESSION"
        panel.addView(actionButton(pauseText) {
            sessionPaused = !sessionPaused
            SnLog.info("session_pause_changed", if (sessionPaused) "paused input preview" else "resumed input preview")
            showPage(PAGE_SESSION)
        })
        panel.addView(actionButton("SETTINGS") { showSessionSettings() })
        panel.addView(actionButton("SAVE SETTINGS") {
            saveSessionSettings()
            Toast.makeText(this, "Session settings saved", Toast.LENGTH_SHORT).show()
        })
        panel.addView(actionButton("SAVE STATE · NOT AVAILABLE", enabled = false) { })
        panel.addView(actionButton("EXIT SESSION") {
            AlertDialog.Builder(this).setTitle("Exit session?")
                .setMessage("Return to game details? The current session is only a controller preview; save-state capture is not available until guest execution exists.")
                .setNegativeButton("Cancel", null)
                .setPositiveButton("Exit") { _, _ ->
                    sessionPaused = false
                    sessionGameUri = null
                    selectedGameUri = null
                    showPage(PAGE_LIBRARY)
                }.show()
        })
        val drawer = android.app.Dialog(this)
        drawer.setContentView(panel)
        drawer.window?.let { w ->
            w.setBackgroundDrawableResource(android.R.color.transparent)
            w.setLayout((resources.displayMetrics.widthPixels * 0.82f).toInt(), -1)
            w.setGravity(if (fromLeftEdge) Gravity.LEFT or Gravity.CENTER_VERTICAL else Gravity.RIGHT or Gravity.CENTER_VERTICAL)
            w.addFlags(WindowManager.LayoutParams.FLAG_DIM_BEHIND)
            val params = w.attributes
            params.dimAmount = 0.45f
            w.attributes = params
        }
        drawer.show()
        drawer.window?.setLayout((resources.displayMetrics.widthPixels * 0.82f).toInt(), -1)
    }

    private fun showSessionSettings() {
        val uri = sessionGameUri ?: return
        val panel = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(20), dp(8), dp(20), 0)
        }
        val rotate = android.widget.Switch(this).apply {
            text = "Allow landscape rotation"
            isChecked = sessionAutoRotate
        }
        val controls = android.widget.Switch(this).apply {
            text = "Touch controller enabled"
            isChecked = sessionTouchControls
        }
        panel.addView(rotate)
        panel.addView(controls)
        panel.addView(label("Display stays immersive while the session is open. Graphics and performance options will become active when a renderer and guest runtime are implemented.", 12, MUTED))
        AlertDialog.Builder(this).setTitle("Session settings").setView(panel)
            .setNegativeButton("Cancel", null)
            .setPositiveButton("Apply") { _, _ ->
                sessionAutoRotate = rotate.isChecked
                sessionTouchControls = controls.isChecked
                saveSessionSettings()
                showPage(PAGE_SESSION)
            }.show()
    }

    private fun saveSessionSettings() {
        val uri = sessionGameUri ?: return
        val profile = profileFor(uri)
        profile.put("sessionAutoRotate", sessionAutoRotate)
        profile.put("sessionTouchControls", sessionTouchControls)
        saveProfile(uri, profile)
    }

    private fun renderContentGroup(gameUri: String, kind: String, heading: String) {
        val records = loadContentFiles(gameUri, kind)
        val group = card()
        group.addView(label(heading, 10, ACCENT, true))
        if (records.length() == 0) {
            group.addView(label("No " + heading.lowercase() + " files linked", 13, MUTED))
        } else {
            for (i in 0 until records.length()) {
                val record = records.optJSONObject(i) ?: continue
                val row = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
                val info = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
                info.addView(label(record.optString("name", "Content file"), 13, WHITE, true))
                info.addView(label(if (canRead(Uri.parse(record.optString("uri")))) "Source available" else "Source unavailable · reselect file", 11, MUTED))
                row.addView(info, LinearLayout.LayoutParams(0, -2, 1f))
                val remove = Button(this).apply {
                    text = "REMOVE"; isAllCaps = false
                    setOnClickListener { removeContentFile(gameUri, kind, record.optString("uri")) }
                }
                row.addView(remove)
                group.addView(row)
            }
        }
        group.addView(actionButton("＋  ADD " + heading) { chooseContentFile(gameUri, kind) })
        group.addView(label("Linked file references only. SN does not yet inspect, install, merge or apply this content.", 10, MUTED))
        page.addView(group)
    }

    private fun loadContentFiles(gameUri: String, kind: String): JSONArray = runCatching {
        JSONArray(getSharedPreferences(PREFS, MODE_PRIVATE).getString(CONTENT_PREFIX + kind + ":" + gameUri, "[]"))
    }.getOrElse { JSONArray() }

    private fun chooseContentFile(gameUri: String, kind: String) {
        pendingContentKind = kind
        selectedGameUri = gameUri
        val request = if (kind == CONTENT_UPDATE) REQUEST_UPDATE_FILE else REQUEST_DLC_FILE
        startActivityForResult(Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
            addCategory(Intent.CATEGORY_OPENABLE)
            type = "*/*"
            addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION)
        }, request)
    }

    private fun registerContentFile(uri: Uri, kind: String) {
        val gameUri = selectedGameUri ?: return
        val name = queryDisplayName(uri) ?: uri.lastPathSegment ?: "Switch content"
        val extension = name.substringAfterLast('.', "").lowercase()
        if (extension !in setOf("nsp", "xci", "nsz", "xcz")) {
            Toast.makeText(this, "Select an NSP, XCI, NSZ or XCZ content file.", Toast.LENGTH_LONG).show()
            return
        }
        try { contentResolver.takePersistableUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION) } catch (_: Exception) { }
        val records = loadContentFiles(gameUri, kind)
        val duplicate = (0 until records.length()).any { records.optJSONObject(it)?.optString("uri") == uri.toString() }
        if (!duplicate) {
            records.put(JSONObject().put("name", name).put("uri", uri.toString()))
            getSharedPreferences(PREFS, MODE_PRIVATE).edit()
                .putString(CONTENT_PREFIX + kind + ":" + gameUri, records.toString()).apply()
        }
        Toast.makeText(this, if (duplicate) "Content already linked" else "Linked " + name, Toast.LENGTH_SHORT).show()
        pendingContentKind = null
        showPage(PAGE_LIBRARY)
    }

    private fun removeContentFile(gameUri: String, kind: String, contentUri: String) {
        val old = loadContentFiles(gameUri, kind)
        val updated = JSONArray()
        for (i in 0 until old.length()) {
            val item = old.optJSONObject(i) ?: continue
            if (item.optString("uri") != contentUri) updated.put(item)
        }
        getSharedPreferences(PREFS, MODE_PRIVATE).edit()
            .putString(CONTENT_PREFIX + kind + ":" + gameUri, updated.toString()).apply()
        showPage(PAGE_LIBRARY)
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
                    .remove(PROFILE_PREFIX + uri)
                    .remove(CONTENT_PREFIX + CONTENT_UPDATE + ":" + uri)
                    .remove(CONTENT_PREFIX + CONTENT_DLC + ":" + uri)
                    .apply()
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

    private fun renderKeyManager() {
        page.addView(label("Key manager", 25, WHITE, true))
        page.addView(label("Import your own legally obtained key files. SN encrypts them at rest using Android Keystore.", 13, MUTED))
        page.addView(space(16))
        renderKeyCard(SnKeyVault.Kind.PROD)
        renderKeyCard(SnKeyVault.Kind.TITLE)
        val safety = card()
        safety.addView(label("SECURITY & COMPATIBILITY", 14, WHITE, true))
        safety.addView(label("Key values are never shown in the interface or written to logs. Files are encrypted with AES-256-GCM; the encryption key is held by Android Keystore. Import validation checks text structure and hexadecimal entries only. It does not prove that keys are authentic, complete or compatible.", 12, MUTED))
        page.addView(safety)
        val notice = card()
        notice.addView(label("Runtime status", 14, WHITE, true))
        notice.addView(label("Key import does not enable game execution. SN still needs firmware/service support, title-content handling, CPU execution and graphics translation.", 12, MUTED))
        page.addView(notice)
    }

    private fun renderKeyCard(kind: SnKeyVault.Kind) {
        val status = keyVault.status(kind)
        val item = card()
        item.addView(label(kind.label.uppercase(), 11, ACCENT, true))
        item.addView(label(when {
            !status.present -> "NOT IMPORTED"
            !status.valid -> "UNREADABLE · Re-import required"
            else -> "ENCRYPTED · " + status.entries + " entries validated"
        }, 14, if (status.valid) WHITE else WARNING, true))
        item.addView(actionButton(if (status.present) "REPLACE " + kind.label.uppercase() else "IMPORT " + kind.label.uppercase()) {
            chooseKeyFile(kind)
        })
        if (status.present) item.addView(actionButton("REMOVE " + kind.label.uppercase()) {
            AlertDialog.Builder(this).setTitle("Remove " + kind.label + "?")
                .setMessage("Delete the encrypted copy from SN? Your original source file will not be changed.")
                .setNegativeButton("Cancel", null)
                .setPositiveButton("Remove") { _, _ ->
                    runCatching { keyVault.remove(kind) }
                        .onSuccess { Toast.makeText(this, kind.label + " removed", Toast.LENGTH_SHORT).show(); showPage(PAGE_KEYS) }
                        .onFailure { Toast.makeText(this, "Could not remove key file", Toast.LENGTH_LONG).show() }
                }.show()
        })
        page.addView(item)
    }

    private fun chooseKeyFile(kind: SnKeyVault.Kind) {
        val request = if (kind == SnKeyVault.Kind.PROD) REQUEST_PROD_KEYS else REQUEST_TITLE_KEYS
        startActivityForResult(Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
            addCategory(Intent.CATEGORY_OPENABLE)
            type = "*/*"
            addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION)
        }, request)
    }

    private fun importKeyFile(uri: Uri, kind: SnKeyVault.Kind) {
        try { contentResolver.takePersistableUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION) } catch (_: Exception) { }
        Toast.makeText(this, "Reading, validating and encrypting " + kind.label + "…", Toast.LENGTH_SHORT).show()
        io.execute {
            var bytes: ByteArray? = null
            try {
                bytes = contentResolver.openInputStream(uri)?.use { input ->
                    val output = java.io.ByteArrayOutputStream()
                    val buffer = ByteArray(8192)
                    try {
                        var total = 0
                        while (true) {
                            val count = input.read(buffer)
                            if (count < 0) break
                            total += count
                            require(total <= MAX_KEY_FILE_BYTES) { "Key file exceeds 2 MiB" }
                            output.write(buffer, 0, count)
                        }
                        output.toByteArray()
                    } finally {
                        buffer.fill(0)
                    }
                } ?: error("Could not open selected file")
                val status = keyVault.import(kind, bytes)
                SnLog.info("key_import_succeeded", "slot=${kind.name}; entries=${status.entries}")
                postUi {
                    Toast.makeText(this, kind.label + " encrypted; " + status.entries + " entries validated", Toast.LENGTH_LONG).show()
                    if (currentPage == PAGE_KEYS) showPage(PAGE_KEYS)
                }
            } catch (error: Exception) {
                SnLog.error("key_import_failed", error)
                val safeMessage = when (error) {
                    is SnKeyVault.ImportFailure -> error.message
                    else -> "[FILE_ACCESS] Could not read selected document (" + error.javaClass.simpleName + ")."
                } ?: "[UNKNOWN] Import failed."
                postUi {
                    AlertDialog.Builder(this)
                        .setTitle(kind.label + " import failed")
                        .setMessage(safeMessage + "\n\nNo key contents were logged. Send this error text for diagnosis.")
                        .setPositiveButton("OK", null)
                        .show()
                }
            } finally {
                bytes?.fill(0)
            }
        }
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
        val healthCard = card()
        healthCard.addView(label("THERMAL & MEMORY HEALTH", 10, ACCENT, true))
        thermalSummaryView = label(deviceHealth.snapshot().displayText, 13, WHITE)
        healthCard.addView(thermalSummaryView)
        healthCard.addView(label("Thermal guidance is advisory. Android controls device-level thermal mitigation; SN does not change CPU/GPU clocks.", 10, MUTED))
        page.addView(healthCard)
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
            addCategory(Intent.CATEGORY_OPENABLE)
            type = "*/*"
            addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION)
        }, REQUEST_RUNTIME_PACKAGE)
    }

    private fun loadArtworkInto(target: ImageView, uri: Uri, maxWidth: Int, maxHeight: Int) {
        target.setImageResource(android.R.drawable.ic_menu_gallery)
        io.execute {
            val bitmap = runCatching {
                val bounds = BitmapFactory.Options().apply { inJustDecodeBounds = true }
                contentResolver.openInputStream(uri)?.use { BitmapFactory.decodeStream(it, null, bounds) }
                require(bounds.outWidth > 0 && bounds.outHeight > 0) { "Invalid artwork image" }
                var sample = 1
                while (bounds.outWidth / (sample * 2) >= maxWidth &&
                    bounds.outHeight / (sample * 2) >= maxHeight) sample *= 2
                val options = BitmapFactory.Options().apply {
                    inSampleSize = sample
                    inPreferredConfig = android.graphics.Bitmap.Config.RGB_565
                }
                contentResolver.openInputStream(uri)?.use { BitmapFactory.decodeStream(it, null, options) }
            }.getOrNull()
            if (bitmap != null) postUi { target.setImageBitmap(bitmap) }
        }
    }

    private fun chooseGameArtwork(gameUri: String) {
        selectedGameUri = gameUri
        startActivityForResult(Intent(Intent.ACTION_OPEN_DOCUMENT).apply { addCategory(Intent.CATEGORY_OPENABLE); type = "image/*"; addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION) }, REQUEST_GAME_ARTWORK)
    }

    private fun registerGameArtwork(artwork: Uri) {
        val gameUri = selectedGameUri ?: return
        try { contentResolver.takePersistableUriPermission(artwork, Intent.FLAG_GRANT_READ_URI_PERMISSION) } catch (_: Exception) { }
        val games = loadGames()
        for (i in 0 until games.length()) { val item = games.optJSONObject(i) ?: continue; if (item.optString("uri") == gameUri) item.put("artworkUri", artwork.toString()) }
        getSharedPreferences(PREFS, MODE_PRIVATE).edit().putString(KEY_GAMES, games.toString()).apply()
        Toast.makeText(this, "Game artwork saved", Toast.LENGTH_SHORT).show(); showPage(PAGE_LIBRARY)
    }

    private fun chooseGameFile() {
        startActivityForResult(Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
            addCategory(Intent.CATEGORY_OPENABLE)
            type = "*/*"
            addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION)
        }, REQUEST_GAME_FILE)
    }

    @Deprecated("Uses platform activity result callback for broad Android compatibility")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (resultCode != RESULT_OK) return
        val uri = data?.data ?: return
        if (requestCode == REQUEST_RUNTIME_PACKAGE) importRuntime(uri)
        if (requestCode == REQUEST_GAME_FILE) registerGame(uri)
        if (requestCode == REQUEST_GAME_ARTWORK) registerGameArtwork(uri)
        if (requestCode == REQUEST_PROD_KEYS) importKeyFile(uri, SnKeyVault.Kind.PROD)
        if (requestCode == REQUEST_TITLE_KEYS) importKeyFile(uri, SnKeyVault.Kind.TITLE)
        if (requestCode == REQUEST_UPDATE_FILE) registerContentFile(uri, CONTENT_UPDATE)
        if (requestCode == REQUEST_DLC_FILE) registerContentFile(uri, CONTENT_DLC)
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

    // Artwork is decoded off the UI thread and downsampled to the view's target
    // dimensions to avoid full-resolution cover images exhausting app memory.

    private fun loadGames(): JSONArray = runCatching {
        JSONArray(getSharedPreferences(PREFS, MODE_PRIVATE).getString(KEY_GAMES, "[]"))
    }.getOrElse { JSONArray() }

    private fun postUi(action: () -> Unit) {
        if (!destroyed.get()) runOnUiThread { if (!destroyed.get()) action() }
    }

    private fun navItem(text: String) = TextView(this).apply {
        this.text = text; textSize = 10f; gravity = Gravity.CENTER
        setTypeface(null, android.graphics.Typeface.BOLD); setTextColor(MUTED)
        isFocusable = true
        contentDescription = text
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

    override fun onBackPressed() {
        if (currentPage == PAGE_SESSION) {
            showSessionMenu()
            return
        }
        super.onBackPressed()
    }

    override fun onConfigurationChanged(newConfig: Configuration) {
        super.onConfigurationChanged(newConfig)
        showPage(currentPage)
    }

    override fun onResume() {
        super.onResume()
        if (::deviceHealth.isInitialized) {
            deviceHealth.start { snapshot ->
                if (currentPage == PAGE_DEVICE) thermalSummaryView?.text = snapshot.displayText
            }
            if (currentPage == PAGE_DEVICE) thermalSummaryView?.text = deviceHealth.snapshot().displayText
        }
    }

    override fun onPause() {
        if (::deviceHealth.isInitialized) deviceHealth.stop()
        super.onPause()
    }

    override fun onDestroy() {
        if (::deviceHealth.isInitialized) deviceHealth.stop()
        destroyed.set(true)
        io.shutdown()
        super.onDestroy()
    }

    companion object {
        private const val PAGE_HOME = "home"
        private const val PAGE_HOME_BREW = "homebrew"
        private const val PAGE_UPDATES = "updates"
        private const val PAGE_DLC = "dlc"
        private const val FILTER_ALL = "all"
        private const val FILTER_GAMES = "games"
        private const val FILTER_HOME_BREW = "homebrew"
        private const val PAGE_LIBRARY = "library"
        private const val PAGE_RUNTIMES = "runtimes"
        private const val PAGE_DEVICE = "device"
        private const val PAGE_KEYS = "keys"
        private const val PAGE_SETTINGS = "settings"
        private const val PAGE_SESSION = "session"
        private const val CONTENT_UPDATE = "update"
        private const val CONTENT_DLC = "dlc"
        private const val CONTENT_PREFIX = "content:"
        private const val REQUEST_RUNTIME_PACKAGE = 4101
        private const val REQUEST_GAME_FILE = 4102
        private const val REQUEST_GAME_ARTWORK = 4107
        private const val REQUEST_PROD_KEYS = 4103
        private const val REQUEST_TITLE_KEYS = 4104
        private const val REQUEST_UPDATE_FILE = 4105
        private const val REQUEST_DLC_FILE = 4106
        private const val MAX_KEY_FILE_BYTES = 2 * 1024 * 1024
        private const val MAX_ARCHIVE_BYTES = 512L * 1024 * 1024
        private const val PREFS = "sn_library"
        private const val KEY_GAMES = "games"
        private const val SETTING_ORDER = "settings_order"
        private const val SETTING_SORT = "library_sort"
        private const val SETTING_COMPACT_TILES = "compact_tiles"
        private const val SETTING_EDGE_PANEL = "edge_panel"
        private const val SETTING_ROTATE_DEFAULT = "rotate_default"
        private const val SETTING_TOUCH_DEFAULT = "touch_default"
        private const val SETTING_ACCENT = "accent_theme"
        private const val PROFILE_PREFIX = "profile:"
        private val BG = Color.rgb(11, 15, 20)
        private val PANEL = Color.rgb(25, 32, 42)
        private val WHITE = Color.rgb(239, 244, 250)
        private val MUTED = Color.rgb(151, 164, 181)
        private var ACCENT = Color.rgb(83, 190, 255)
        private val WARNING = Color.rgb(255, 171, 92)
        init { System.loadLibrary("switchruntime") }
    }
}
