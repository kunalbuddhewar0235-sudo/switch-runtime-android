package dev.switchruntime

import android.content.Context
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.Color
import android.graphics.Typeface
import android.util.AttributeSet
import android.view.MotionEvent
import android.view.View
import kotlin.math.min

/**
 * SN's touch controller surface.
 *
 * This provides an Eden-inspired layout and multi-touch visual state. It is
 * intentionally not wired to guest input until the runtime input bridge exists.
 */
class SnControllerView @JvmOverloads constructor(
    context: Context, attrs: AttributeSet? = null
) : View(context, attrs) {
    var onInputChanged: ((String) -> Unit)? = null
    private val paint = Paint(Paint.ANTI_ALIAS_FLAG)
    private val active = linkedSetOf<String>()
    private var stickX = 0f
    private var stickY = 0f
    private var stickActive = false
    private var rightStickX = 0f
    private var rightStickY = 0f
    private var rightStickActive = false

    init { setLayerType(View.LAYER_TYPE_SOFTWARE, null) }

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)
        val unit = min(width, height).toFloat()
        val r = unit * 0.105f
        val leftX = width * 0.19f
        val centerY = height * 0.69f
        drawStick(canvas, leftX, centerY, r, stickX, stickY, stickActive, "L")
        drawStick(canvas, width * 0.79f, height * 0.88f, r * 0.78f, rightStickX, rightStickY, rightStickActive, "R")
        drawButton(canvas, width * 0.81f, centerY - r * 0.85f, r * 0.58f, "X")
        drawButton(canvas, width * 0.91f, centerY, r * 0.58f, "A")
        drawButton(canvas, width * 0.81f, centerY + r * 0.85f, r * 0.58f, "B")
        drawButton(canvas, width * 0.71f, centerY, r * 0.58f, "Y")
        drawButton(canvas, width * 0.5f, height * 0.88f, r * 0.48f, "＋")
        drawButton(canvas, width * 0.5f, height * 0.56f, r * 0.48f, "−")
        drawButton(canvas, width * 0.12f, height * 0.22f, r * 0.45f, "L")
        drawButton(canvas, width * 0.26f, height * 0.22f, r * 0.45f, "ZL")
        drawButton(canvas, width * 0.74f, height * 0.22f, r * 0.45f, "ZR")
        drawButton(canvas, width * 0.88f, height * 0.22f, r * 0.45f, "R")
        drawDpad(canvas, width * 0.19f, centerY + r * 1.95f, r * 0.48f)
        paint.color = Color.argb(155, 225, 235, 245)
        paint.textSize = r * 0.25f
        paint.typeface = Typeface.create(Typeface.DEFAULT, Typeface.NORMAL)
        canvas.drawText("SN TOUCH CONTROLS · INPUT BRIDGE NOT CONNECTED", width * 0.08f, height * 0.97f, paint)
    }

    private fun drawStick(c: Canvas, x: Float, y: Float, r: Float, dx: Float, dy: Float, pressed: Boolean, text: String) {
        paint.color = Color.argb(105, 100, 125, 150); c.drawCircle(x, y, r, paint)
        paint.style = Paint.Style.STROKE; paint.strokeWidth = 3f
        paint.color = Color.argb(190, 150, 190, 220); c.drawCircle(x, y, r, paint); paint.style = Paint.Style.FILL
        paint.color = if (pressed) Color.rgb(83, 190, 255) else Color.argb(220, 205, 220, 235)
        c.drawCircle(x + dx, y + dy, r * 0.48f, paint)
        drawText(c, text, x, y + r * 1.55f, r * 0.3f)
    }

    private fun drawButton(c: Canvas, x: Float, y: Float, r: Float, text: String) {
        paint.color = if (text in active) Color.rgb(40, 145, 205) else Color.argb(145, 40, 54, 70)
        c.drawCircle(x, y, r, paint)
        paint.style = Paint.Style.STROKE; paint.strokeWidth = 2f
        paint.color = Color.argb(210, 170, 205, 230); c.drawCircle(x, y, r, paint); paint.style = Paint.Style.FILL
        drawText(c, text, x, y + r * 0.32f, r * 0.72f)
    }

    private fun drawDpad(c: Canvas, x: Float, y: Float, r: Float) {
        listOf("UP" to Pair(x, y-r), "DOWN" to Pair(x, y+r), "LEFT" to Pair(x-r, y), "RIGHT" to Pair(x+r, y)).forEach { (key, p) ->
            paint.color = if (key in active) Color.rgb(40,145,205) else Color.argb(155,45,60,76)
            c.drawRoundRect(p.first-r*0.42f,p.second-r*0.42f,p.first+r*0.42f,p.second+r*0.42f,r*0.18f,r*0.18f,paint)
        }
    }

    private fun drawText(c: Canvas, value: String, x: Float, y: Float, size: Float) {
        paint.color = Color.WHITE; paint.textSize = size; paint.typeface = Typeface.DEFAULT_BOLD
        paint.textAlign = Paint.Align.CENTER; c.drawText(value, x, y, paint); paint.textAlign = Paint.Align.LEFT
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        val names = linkedSetOf<String>()
        var sx = stickX; var sy = stickY; var left = false
        var rsx = rightStickX; var rsy = rightStickY; var right = false
        for (i in 0 until event.pointerCount) {
            val x = event.getX(i); val y = event.getY(i)
            val nx = x / width.coerceAtLeast(1); val ny = y / height.coerceAtLeast(1)
            if (nx < 0.34f && ny > 0.78f) {
                when {
                    nx < 0.13f -> names.add("LEFT")
                    nx > 0.25f -> names.add("RIGHT")
                    else -> names.add("DOWN")
                }
            } else if (nx in 0.61f..0.97f && ny > 0.78f) {
                right = true
                val cx = width * 0.79f; val cy = height * 0.88f
                val radius = min(width, height) * 0.082f
                rsx = (x-cx).coerceIn(-radius, radius); rsy = (y-cy).coerceIn(-radius, radius)
            } else if (nx < 0.39f && ny > 0.38f) {
                left = true
                val cx = width * 0.19f; val cy = height * 0.69f
                val radius = min(width, height) * 0.105f
                sx = (x-cx).coerceIn(-radius, radius); sy = (y-cy).coerceIn(-radius, radius)
                if (ny > 0.82f) {
                    if (ny < 0.9f) names.add("DOWN") else names.add("DOWN")
                }
            } else {
                val name = when {
                    nx > 0.66f && ny in 0.43f..0.84f -> when {
                        ny < 0.57f -> "X"
                        nx > 0.85f && ny < 0.72f -> "A"
                        ny > 0.72f -> "B"
                        else -> "Y"
                    }
                    ny < 0.32f && nx < 0.4f -> if (nx < 0.19f) "L" else "ZL"
                    ny < 0.32f && nx > 0.6f -> if (nx > 0.82f) "R" else "ZR"
                    ny > 0.82f && nx in 0.4f..0.6f -> "PLUS"
                    ny in 0.4f..0.68f && nx in 0.08f..0.3f -> when {
                        ny < 0.55f -> "UP"
                        nx < 0.16f -> "LEFT"
                        nx > 0.23f -> "RIGHT"
                        else -> "DOWN"
                    }
                    else -> null
                }
                if (name != null) names.add(name)
            }
        }
        active.clear(); active.addAll(names)
        stickX = sx; stickY = sy; stickActive = left
        rightStickX = rsx; rightStickY = rsy; rightStickActive = right
        onInputChanged?.invoke((active + (if (left) setOf("LEFT_STICK") else emptySet()) + (if (right) setOf("RIGHT_STICK") else emptySet())).joinToString(", ").ifEmpty { "No buttons pressed" })
        invalidate()
        return true
    }
}
