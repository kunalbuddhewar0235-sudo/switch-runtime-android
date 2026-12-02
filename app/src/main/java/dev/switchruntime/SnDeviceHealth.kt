package dev.switchruntime

import android.app.ActivityManager
import android.content.Context
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.os.PowerManager
import android.os.SystemClock
import java.util.concurrent.Executor

/** Read-only Android device-health adapter; it never alters clocks or bypasses Android thermal management. */
internal class SnDeviceHealth(context: Context) {
    data class Snapshot(
        val thermalStatus: String,
        val advice: String,
        val deferBackgroundWork: Boolean,
        val availableMemoryBytes: Long,
        val lowMemory: Boolean,
        val thermalHeadroom: Float?
    ) {
        val displayText: String
            get() {
                val memoryMiB = availableMemoryBytes / (1024L * 1024L)
                val headroomText = thermalHeadroom?.takeIf { it.isFinite() && it >= 0f }
                    ?.let { " · headroom %.2f".format(it) } ?: ""
                return "Thermal: $thermalStatus$headroomText\nAvailable RAM: ${memoryMiB} MiB" +
                    (if (lowMemory) " · Android reports low memory" else "") +
                    "\n$advice"
            }
    }

    private val appContext = context.applicationContext
    private val powerManager = appContext.getSystemService(Context.POWER_SERVICE) as PowerManager
    private val activityManager = appContext.getSystemService(Context.ACTIVITY_SERVICE) as ActivityManager
    private val mainHandler = Handler(Looper.getMainLooper())
    private val executor = Executor { command -> mainHandler.post(command) }
    private var listener: PowerManager.OnThermalStatusChangedListener? = null
    private var registered = false
    private var cachedHeadroom: Float? = null
    private var lastHeadroomReadMs = 0L

    @Synchronized
    fun snapshot(): Snapshot {
        val status = if (Build.VERSION.SDK_INT >= 29) powerManager.currentThermalStatus else -1
        val guidance = SnThermalPolicy.guidance(status)
        val memory = ActivityManager.MemoryInfo()
        activityManager.getMemoryInfo(memory)
        return Snapshot(guidance.label, guidance.advice, guidance.deferBackgroundWork,
            memory.availMem, memory.lowMemory, readHeadroom())
    }

    @Synchronized
    private fun readHeadroom(): Float? {
        if (Build.VERSION.SDK_INT < 30) return null
        val now = SystemClock.elapsedRealtime()
        if (lastHeadroomReadMs != 0L && now - lastHeadroomReadMs < HEADROOM_INTERVAL_MS) return cachedHeadroom
        lastHeadroomReadMs = now
        cachedHeadroom = runCatching { powerManager.getThermalHeadroom(10) }
            .getOrNull()?.takeIf { it.isFinite() && it >= 0f }
        return cachedHeadroom
    }

    @Synchronized
    fun start(onChanged: (Snapshot) -> Unit) {
        if (Build.VERSION.SDK_INT < 29 || registered) return
        val callback = PowerManager.OnThermalStatusChangedListener { onChanged(snapshot()) }
        listener = callback
        runCatching {
            powerManager.addThermalStatusListener(executor, callback)
            registered = true
        }.onFailure { listener = null }
    }

    @Synchronized
    fun stop() {
        if (!registered || Build.VERSION.SDK_INT < 29) return
        listener?.let { runCatching { powerManager.removeThermalStatusListener(it) } }
        listener = null
        registered = false
    }

    companion object { private const val HEADROOM_INTERVAL_MS = 10_000L }
}
