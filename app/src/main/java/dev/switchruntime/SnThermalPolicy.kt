package dev.switchruntime

/** Maps Android thermal status values to conservative, user-visible workload guidance. */
internal object SnThermalPolicy {
    data class Guidance(val label: String, val advice: String, val deferBackgroundWork: Boolean)

    fun guidance(status: Int): Guidance = when (status) {
        0 -> Guidance("NONE", "No thermal restriction reported.", false)
        1 -> Guidance("LIGHT", "Normal operation; keep sustained workloads measured.", false)
        2 -> Guidance("MODERATE", "Prefer shorter sessions and defer nonessential background work.", true)
        3 -> Guidance("SEVERE", "Reduce sustained workload and pause nonessential background work.", true)
        4 -> Guidance("CRITICAL", "Stop intensive work and allow the device to cool.", true)
        5 -> Guidance("EMERGENCY", "Stop the workload and let Android protect the device.", true)
        6 -> Guidance("SHUTDOWN", "Device shutdown thermal state reported; stop all work.", true)
        else -> Guidance("UNAVAILABLE", "Thermal status is not exposed by this Android version or device.", false)
    }
}
