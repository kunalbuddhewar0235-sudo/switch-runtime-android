package dev.switchruntime

import java.util.concurrent.ArrayBlockingQueue
import java.util.concurrent.atomic.AtomicLong

/**
 * Platform-neutral controller event boundary.
 * Android touch controls publish normalized states here; a future JNI guest-input
 * consumer can drain the same immutable events without depending on Android Views.
 */
class SnInputBridge(capacity: Int = 256) {
    data class State(
        val sequence: Long,
        val buttons: Set<String>,
        val leftX: Float,
        val leftY: Float,
        val rightX: Float,
        val rightY: Float,
        val timestampNanos: Long
    )

    private val sequence = AtomicLong(0)
    private val events = ArrayBlockingQueue<State>(capacity.coerceAtLeast(8))
    @Volatile private var latest = State(0, emptySet(), 0f, 0f, 0f, 0f, System.nanoTime())

    fun publish(
        buttons: Set<String>,
        leftX: Float,
        leftY: Float,
        rightX: Float,
        rightY: Float
    ): State {
        val state = State(
            sequence.incrementAndGet(),
            buttons.toSet(),
            leftX.coerceIn(-1f, 1f),
            leftY.coerceIn(-1f, 1f),
            rightX.coerceIn(-1f, 1f),
            rightY.coerceIn(-1f, 1f),
            System.nanoTime()
        )
        latest = state
        // Preserve the newest input under overload rather than blocking the UI thread.
        if (!events.offer(state)) {
            events.poll()
            events.offer(state)
        }
        return state
    }

    fun snapshot(): State = latest
    fun poll(): State? = events.poll()
    fun pendingEvents(): Int = events.size
    fun clear() {
        events.clear()
        publish(emptySet(), 0f, 0f, 0f, 0f)
    }
}
