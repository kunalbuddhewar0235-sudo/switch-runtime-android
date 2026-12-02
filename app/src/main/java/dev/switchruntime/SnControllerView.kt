package dev.switchruntime

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Typeface
import android.util.AttributeSet
import android.view.MotionEvent
import android.view.View
import kotlin.math.hypot
import kotlin.math.min

/** Eden-inspired, translucent dual-stick controller overlay for SN. */
class SnControllerView @JvmOverloads constructor(
    context: Context, attrs: AttributeSet? = null
) : View(context, attrs) {
    data class TouchState(
        val buttons: Set<String>,
        val leftX: Float, val leftY: Float,
        val rightX: Float, val rightY: Float
    )

    var onStateChanged: ((TouchState) -> Unit)? = null
    private val paint = Paint(Paint.ANTI_ALIAS_FLAG)
    private val active = linkedSetOf<String>()
    private var lx = 0f; private var ly = 0f
    private var rx = 0f; private var ry = 0f
    private var leftPressed = false; private var rightPressed = false

    init { isClickable = true }

    override fun onDraw(c: Canvas) {
        super.onDraw(c)
        val w = width.toFloat(); val h = height.toFloat()
        val unit = min(w, h)
        // soft translucent controller deck
        paint.color = Color.argb(78, 9, 17, 28)
        c.drawRoundRect(w*.025f,h*.045f,w*.975f,h*.94f,unit*.09f,unit*.09f,paint)
        paint.style = Paint.Style.STROKE; paint.strokeWidth = dp(1.2f)
        paint.color = Color.argb(95,160,195,225)
        c.drawRoundRect(w*.025f,h*.045f,w*.975f,h*.94f,unit*.09f,unit*.09f,paint)
        paint.style = Paint.Style.FILL

        // Shoulder / trigger row
        pill(c,w*.07f,h*.08f,w*.24f,h*.22f,"L","ZL")
        pill(c,w*.76f,h*.08f,w*.93f,h*.22f,"R","ZR")
        circleButton(c,w*.43f,h*.16f,unit*.045f,"−")
        circleButton(c,w*.57f,h*.16f,unit*.045f,"+")

        // D-pad and left stick
        dpad(c,w*.19f,h*.48f,unit*.115f)
        stick(c,w*.20f,h*.78f,unit*.105f,lx,ly,leftPressed,"L")
        // ABXY diamond
        circleButton(c,w*.82f,h*.38f,unit*.066f,"X")
        circleButton(c,w*.90f,h*.52f,unit*.066f,"A")
        circleButton(c,w*.82f,h*.66f,unit*.066f,"B")
        circleButton(c,w*.74f,h*.52f,unit*.066f,"Y")
        // right stick below face buttons
        stick(c,w*.80f,h*.82f,unit*.085f,rx,ry,rightPressed,"R")
        paint.color=Color.argb(155,220,232,245)
        paint.textSize=unit*.027f
        paint.typeface=Typeface.create(Typeface.DEFAULT,Typeface.NORMAL)
        paint.textAlign=Paint.Align.CENTER
        c.drawText("SN  •  TOUCH CONTROLLER",w*.5f,h*.92f,paint)
        paint.textAlign=Paint.Align.LEFT
    }

    private fun pill(c:Canvas,l:Float,t:Float,r:Float,b:Float,a:String,z:String) {
        roundKey(c,l,t,r,b,a, a in active)
        roundKey(c,l,t+(b-t)*.52f,r,b+(b-t)*.52f,z,z in active)
    }

    private fun roundKey(c:Canvas,l:Float,t:Float,r:Float,b:Float,label:String,down:Boolean) {
        paint.color=if(down) Color.argb(225,35,145,215) else Color.argb(145,42,58,76)
        c.drawRoundRect(l,t,r,b,dp(9f),dp(9f),paint)
        paint.style=Paint.Style.STROKE; paint.strokeWidth=dp(1f)
        paint.color=Color.argb(190,150,190,220); c.drawRoundRect(l,t,r,b,dp(9f),dp(9f),paint)
        paint.style=Paint.Style.FILL
        drawLabel(c,label,(l+r)/2,(t+b)/2+dp(4f),dp(12f))
    }

    private fun circleButton(c:Canvas,x:Float,y:Float,r:Float,label:String) {
        val pressed = when (label) { "+" -> "PLUS" in active; "−" -> "MINUS" in active; else -> label in active }
        paint.color=if(pressed) Color.argb(235,35,145,215) else Color.argb(175,40,57,76)
        c.drawCircle(x,y,r,paint)
        paint.style=Paint.Style.STROKE; paint.strokeWidth=dp(1.5f)
        paint.color=Color.argb(220,175,210,235); c.drawCircle(x,y,r,paint); paint.style=Paint.Style.FILL
        drawLabel(c,label,x,y+dp(4f),r*.92f)
    }

    private fun dpad(c:Canvas,x:Float,y:Float,r:Float) {
        val keys=listOf("UP" to Pair(x,y-r*.65f),"DOWN" to Pair(x,y+r*.65f),
            "LEFT" to Pair(x-r*.65f,y),"RIGHT" to Pair(x+r*.65f,y))
        keys.forEach { (key,p) ->
            paint.color=if(key in active) Color.rgb(42,145,210) else Color.argb(180,48,65,84)
            c.drawRoundRect(p.first-r*.42f,p.second-r*.42f,p.first+r*.42f,p.second+r*.42f,r*.2f,r*.2f,paint)
            paint.style=Paint.Style.STROKE; paint.strokeWidth=dp(1f)
            paint.color=Color.argb(165,155,190,218)
            c.drawRoundRect(p.first-r*.42f,p.second-r*.42f,p.first+r*.42f,p.second+r*.42f,r*.2f,r*.2f,paint)
            paint.style=Paint.Style.FILL
        }
        paint.color=Color.argb(170,35,48,64); c.drawCircle(x,y,r*.35f,paint)
    }

    private fun stick(c:Canvas,x:Float,y:Float,r:Float,dx:Float,dy:Float,down:Boolean,label:String) {
        paint.color=Color.argb(90,100,130,160); c.drawCircle(x,y,r,paint)
        paint.style=Paint.Style.STROKE; paint.strokeWidth=dp(2f)
        paint.color=Color.argb(190,165,205,232); c.drawCircle(x,y,r,paint)
        paint.style=Paint.Style.FILL
        paint.color=if(down) Color.rgb(85,190,245) else Color.argb(235,205,222,238)
        c.drawCircle(x+dx*r,y+dy*r,r*.48f,paint)
        drawLabel(c,label,x,y+r+dp(13f),dp(10f))
    }

    private fun drawLabel(c:Canvas,s:String,x:Float,y:Float,size:Float) {
        paint.color=Color.WHITE; paint.textSize=size; paint.typeface=Typeface.DEFAULT_BOLD
        paint.textAlign=Paint.Align.CENTER; c.drawText(s,x,y,paint); paint.textAlign=Paint.Align.LEFT
    }

    override fun onTouchEvent(e:MotionEvent):Boolean {
        if (e.actionMasked == MotionEvent.ACTION_CANCEL ||
            e.actionMasked == MotionEvent.ACTION_UP) {
            active.clear()
            lx=0f; ly=0f; rx=0f; ry=0f
            leftPressed=false; rightPressed=false
            dispatch(); invalidate()
            return true
        }
        val next=linkedSetOf<String>()
        var nlx=0f; var nly=0f; var nrx=0f; var nry=0f
        var lp=false; var rp=false
        val w=width.toFloat().coerceAtLeast(1f)
        val h=height.toFloat().coerceAtLeast(1f)
        for(i in 0 until e.pointerCount) {
            // ACTION_POINTER_UP still contains the pointer being lifted; exclude it.
            if (e.actionMasked == MotionEvent.ACTION_POINTER_UP && i == e.actionIndex) continue
            val x=e.getX(i)/w
            val y=e.getY(i)/h
            when {
                y < .28f && x < .34f -> {
                    next.add(if (y < .15f) "L" else "ZL")
                }
                y < .28f && x > .66f -> {
                    next.add(if (y < .15f) "R" else "ZR")
                }
                y < .24f && x in .37f.. .63f -> next.add(if(x<.5f) "MINUS" else "PLUS")
                x < .37f && y in .30f.. .65f -> {
                    val dx=x-.19f
                    val dy=y-.48f
                    if(kotlin.math.abs(dx)>kotlin.math.abs(dy)) next.add(if(dx<0) "LEFT" else "RIGHT")
                    else next.add(if(dy<0) "UP" else "DOWN")
                }
                x < .38f && y > .64f -> {
                    lp=true
                    val dx=(x-.20f)/.105f
                    val dy=(y-.78f)/.105f
                    val mag=hypot(dx,dy).coerceAtLeast(1f)
                    nlx=(dx/mag).coerceIn(-1f,1f)
                    nly=(dy/mag).coerceIn(-1f,1f)
                }
                x > .68f && y in .27f.. .73f -> {
                    // Match the nearest face-button center; avoid the old overlapping
                    // center test that incorrectly mapped A and Y to X.
                    val face = listOf(
                        Triple("X", .82f, .38f),
                        Triple("A", .90f, .52f),
                        Triple("B", .82f, .66f),
                        Triple("Y", .74f, .52f)
                    )
                    val nearest = face.minByOrNull { (_, cx, cy) ->
                        val dx=x-cx
                        val dy=y-cy
                        dx*dx+dy*dy
                    }
                    if (nearest != null) {
                        val dx=x-nearest.second
                        val dy=y-nearest.third
                        if (dx*dx+dy*dy <= .095f*.095f) next.add(nearest.first)
                    }
                }
                x > .62f && y > .70f -> {
                    rp=true
                    val dx=(x-.80f)/.085f
                    val dy=(y-.82f)/.085f
                    val mag=hypot(dx,dy).coerceAtLeast(1f)
                    nrx=(dx/mag).coerceIn(-1f,1f)
                    nry=(dy/mag).coerceIn(-1f,1f)
                }
            }
        }
        active.clear()
        active.addAll(next)
        lx=nlx; ly=nly; rx=nrx; ry=nry
        leftPressed=lp; rightPressed=rp
        dispatch()
        invalidate()
        return true
    }

    private fun dispatch() { onStateChanged?.invoke(TouchState(active.toSet(),lx,ly,rx,ry)) }
    private fun dp(v:Float)=v*resources.displayMetrics.density
}
