package vv.goni.editor

// ILLUSION 1.2.1 — A INSTRUMENTAÇÃO DO OVERLAY (o diagnóstico com evidência).
//
// O dono viu a 1.2.0 FALHAR no C33 real (1600×720 px, landscape): o
// Inspector solto no centro, a viewport em fatia, faixas pretas e a
// hierarquia escura. Antes de mexer no layout, a CADEIA DE MEDIDA inteira
// fica LOGADA em runtime — cada valor no seu sítio, SEMPRE NA MUDANÇA
// (nunca por frame; a regra da casa do log da bridge):
//
//   1. A JANELA do Dialog: o tamanho REAL do decor + a origem NO ECRÃ +
//      os layoutParams (OverlayHost) — se a janela não for 1600×720 em
//      (0,0), TODA a matemática abaixo nasce torta;
//   2. OS INSETS: os que o decor VÊ (attach) e os que a raiz Compose
//      APLICA (safeDrawing, UMA vez) — aplicados duas vezes = painéis a
//      fugir das bordas;
//   3. O RECT ENVIADO pelo Compose (ViewportGeometry.publish — px, coords
//      da superfície) + a ORIGEM que produziu o rect (positionInWindow +
//      getLocationInWindow/OnScreen do ViewportHole);
//   4. O RECT RECEBIDO pelo motor (o par da bridge: o log
//      «bridge: viewport Compose …» do EditorBridge.cpp + o eco do
//      snapshot, logado AQUI quando muda) e o RECT USADO pós-clamp (o
//      «viewport USADO …» do main.cpp);
//   5. O LAYOUT: maxWidth/maxHeight do corpo, a decisão dock/gaveta, as
//      larguras REAIS de Hierarquia/Inspector/viewport em dp e % — o
//      modelo de medida do briefing 1.2.1 em números.
//
// COMO LER (o dono, no dispositivo):
//   adb logcat -s ILLUSION/OVERLAY GONI
// As linhas «janela[…]», «insets[…]», «layout[…]», «viewport-enviado[…]»,
// «viewport-eco[…]» e «viewport USADO» contam a história INTEIRA de cada
// sessão — é a evidência que o relatório cola (RELATORIO-1.2.1.md §1).

import android.util.Log
import android.view.View
import android.view.WindowInsets
import kotlin.math.roundToInt

/**
 * O diário da cadeia de medida do overlay — TUDO on-change (a mesma
 * cláusula do log da bridge: publicar o mesmo rect 60×/s seria mentir
 * com volume).
 */
internal object OverlayDiag {
    const val TAG = "ILLUSION/OVERLAY"

    // as caches do «só na mudança» (uma por família de log)
    private val lastWindow = HashSet<String>()
    private val lastInsets = HashSet<String>()
    private val lastLayout = HashSet<String>()
    private var lastSent = ""
    private var lastOrigin = ""
    private var lastEcho = ""
    private var lastHeight = ""
    private var lastTouchMove = -1L
    private var lastTouchEdge = -1L
    private var lastRejectedHandle = -1L

    // Inclui recolha, formatação, deduplicação e emissão. Não relogar
    // a falha: até o próprio backend Android de Log pode ter falhado.
    private inline fun bestEffort(block: () -> Unit) {
        runCatching(block)
    }

    fun rejectedTicHandle(timeMs: Long, raw: Any?) = bestEffort {
        if (lastRejectedHandle >= 0 && timeMs - lastRejectedHandle < 1000L) return
        lastRejectedHandle = timeMs
        Log.i(TAG, "hierarquia: handle inválido ou repetido: ${raw.toString().take(32)}")
    }

    fun heightBudget(useful: Int, viewport: Int, bottom: Int, drawer: Boolean) = bestEffort {
        val line = "altura: util=${useful}px viewport=${viewport}px painel=${bottom}px gaveta=$drawer"
        if (line == lastHeight) return
        lastHeight = line
        Log.i(TAG, line)
    }

    fun touchEvent(timeMs: Long, count: Int, rect: ViewportTouchRect?, touches: List<ViewportTouch>) = bestEffort {
        if (touches.isEmpty()) return
        val edge = touches.any { it.action != ViewportTouchAction.Move }
        val last = if (edge) lastTouchEdge else lastTouchMove
        val interval = if (edge) 24L else 100L
        if (last >= 0 && timeMs >= last && timeMs - last < interval) return
        if (edge) lastTouchEdge = timeMs else lastTouchMove = timeMs
        val samples = touches.joinToString(" ") {
            "${it.action} id=${it.id}/${it.slot} local=(${it.localX},${it.localY})" +
                " surface=(${it.surfaceX},${it.surfaceY})"
        }
        Log.i(TAG, "toque: n=$count rect=$rect $samples")
    }

    /** 1. A JANELA: o tamanho REAL do decor + a origem NO ECRÃ. */
    fun windowFrame(source: String, decor: View) = bestEffort {
        val pos = IntArray(2)
        decor.getLocationOnScreen(pos)
        val key = "$source ${decor.width}x${decor.height}+${pos[0]}+${pos[1]}"
        if (!lastWindow.add(key)) return
        Log.i(
            TAG,
            "janela[$source]: decor ${decor.width}x${decor.height}px " +
                "origem no ecra (${pos[0]},${pos[1]})"
        )
    }

    /** os layoutParams da janela (o MATCH_PARENT chegou ao WindowManager?). */
    fun windowAttrs(source: String, w: Int, h: Int, gravity: Int, cutout: Int) = bestEffort {
        val key = "$source lp=$w.$h g=$gravity c=$cutout"
        if (!lastWindow.add(key)) return
        Log.i(
            TAG,
            "janela[$source]: layoutParams w=$w h=$h gravity=$gravity " +
                "cutoutMode=$cutout (-1=MATCH_PARENT, 2=shortEdges)"
        )
    }

    /** 2a. OS INSETS que o DECOR vê (logado no attach, pós-show). */
    fun decorInsets(source: String, ins: WindowInsets) = bestEffort {
        val sb = StringBuilder("insets[$source]: decor ve ")
        sb.append("sysBar(t=").append(ins.getSystemWindowInsetTop())
            .append(",b=").append(ins.getSystemWindowInsetBottom())
            .append(",l=").append(ins.getSystemWindowInsetLeft())
            .append(",r=").append(ins.getSystemWindowInsetRight())
            .append(")")
        val line = sb.toString()
        if (!lastInsets.add(line)) return
        Log.i(TAG, line)
    }

    /** 2b. OS INSETS que a RAIZ Compose aplica (safeDrawing, UMA vez). */
    fun composeInsets(
        source: String,
        top: Int, bottom: Int, left: Int, right: Int,
    ) = bestEffort {
        val line = "insets[$source]: raiz aplica safeDrawing " +
            "t=$top b=$bottom l=$left r=$right px"
        if (!lastInsets.add(line)) return
        Log.i(TAG, line)
    }

    /** 3a. A ORIGEM do buraco (a soma que produziu o rect publicado). */
    fun viewportOrigin(
        posInWindowX: Float, posInWindowY: Float,
        viewInWindowX: Int, viewInWindowY: Int,
        viewOnScreenX: Int, viewOnScreenY: Int,
        originX: Float, originY: Float,
    ) = bestEffort {
        val line = "viewport-origem: posNaJanela(${posInWindowX.roundToInt()},${posInWindowY.roundToInt()})" +
            " + janelaNoEcra($viewOnScreenX,$viewOnScreenY)-($viewInWindowX,$viewInWindowY)" +
            " = origem(${originX.roundToInt()},${originY.roundToInt()})"
        if (line == lastOrigin) return
        lastOrigin = line
        Log.i(TAG, line)
    }

    /** 3b. O RECT ENVIADO à engine (px, coords da superfície). */
    fun viewportSent(x: Int, y: Int, w: Int, h: Int, again: Boolean) = bestEffort {
        val line = "viewport-enviado${if (again) "(re-publicado)" else ""}: " +
            "rect ${w}x${h}px em ($x,$y)"
        if (line == lastSent && !again) return
        lastSent = line
        Log.i(TAG, line)
    }

    /** 4. O ECO do snapshot (a engine ACEITOU o rect publicado?). */
    fun viewportEcho(ok: Boolean, x: Float, y: Float, w: Float, h: Float) = bestEffort {
        val line = "viewport-eco: ok=$ok rect ${w.toInt()}x${h.toInt()}px " +
            "em (${x.toInt()},${y.toInt()})"
        if (line == lastEcho) return
        lastEcho = line
        Log.i(TAG, line)
    }

    /** 5. O LAYOUT: o corpo, a decisão e as larguras REAIS dos painéis. */
    fun layout(
        maxW: Float, maxH: Float,
        wide: Boolean,
        hierW: Float, inspW: Float, viewportW: Float,
        hierarchyOpen: Boolean, inspectorOpen: Boolean,
    ) = bestEffort {
        val pct = if (maxW > 0f) viewportW / maxW * 100f else 0f
        val line = "layout: corpo ${maxW}x${maxH}dp " +
            "modo=${if (wide) "DOCK(hier|viewport|insp)" else "GAVETAS"} " +
            "hier=${hierW}dp insp=${inspW}dp viewport=${viewportW}dp " +
            "(${pct.toInt()}% do corpo) abertos(hier=$hierarchyOpen," +
            "insp=$inspectorOpen)"
        if (!lastLayout.add(line)) return
        Log.i(TAG, line)
    }
}
