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

    /** 1. A JANELA: o tamanho REAL do decor + a origem NO ECRÃ. */
    fun windowFrame(source: String, decor: View) {
        try {
            val pos = IntArray(2)
            decor.getLocationOnScreen(pos)
            val key = "$source ${decor.width}x${decor.height}+${pos[0]}+${pos[1]}"
            if (!lastWindow.add(key)) return
            Log.i(
                TAG,
                "janela[$source]: decor ${decor.width}x${decor.height}px " +
                    "origem no ecra (${pos[0]},${pos[1]})"
            )
        } catch (_: Throwable) {
            // o diagnóstico NUNCA derruba o editor
        }
    }

    /** os layoutParams da janela (o MATCH_PARENT chegou ao WindowManager?). */
    fun windowAttrs(source: String, w: Int, h: Int, gravity: Int, cutout: Int) {
        val key = "$source lp=$w.$h g=$gravity c=$cutout"
        if (!lastWindow.add(key)) return
        Log.i(
            TAG,
            "janela[$source]: layoutParams w=$w h=$h gravity=$gravity " +
                "cutoutMode=$cutout (-1=MATCH_PARENT, 2=shortEdges)"
        )
    }

    /** 2a. OS INSETS que o DECOR vê (logado no attach, pós-show). */
    fun decorInsets(source: String, ins: WindowInsets) {
        try {
            val sb = StringBuilder("insets[$source]: decor ve ")
            sb.append("sysBar(t=").append(ins.getSystemWindowInsetTop())
                .append(",b=").append(ins.getSystemWindowInsetBottom())
                .append(",l=").append(ins.getSystemWindowInsetLeft())
                .append(",r=").append(ins.getSystemWindowInsetRight())
                .append(")")
            val line = sb.toString()
            if (!lastInsets.add(line)) return
            Log.i(TAG, line)
        } catch (_: Throwable) {
        }
    }

    /** 2b. OS INSETS que a RAIZ Compose aplica (safeDrawing, UMA vez). */
    fun composeInsets(
        source: String,
        top: Int, bottom: Int, left: Int, right: Int,
    ) {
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
    ) {
        val line = "viewport-origem: posNaJanela(%.1f,%.1f) + janelaNoEcra(" +
            "%d,%d)-(%d,%d) = origem(%.1f,%.1f)".format(
                posInWindowX, posInWindowY,
                viewOnScreenX, viewOnScreenY, viewInWindowX, viewInWindowY,
                originX, originY,
            )
        if (line == lastOrigin) return
        lastOrigin = line
        Log.i(TAG, line)
    }

    /** 3b. O RECT ENVIADO à engine (px, coords da superfície). */
    fun viewportSent(x: Int, y: Int, w: Int, h: Int, again: Boolean) {
        val line = "viewport-enviado${if (again) "(re-publicado)" else ""}: " +
            "rect ${w}x${h}px em ($x,$y)"
        if (line == lastSent && !again) return
        lastSent = line
        Log.i(TAG, line)
    }

    /** 4. O ECO do snapshot (a engine ACEITOU o rect publicado?). */
    fun viewportEcho(ok: Boolean, x: Float, y: Float, w: Float, h: Float) {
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
    ) {
        val pct = if (maxW > 0f) viewportW / maxW * 100f else 0f
        val line = "layout: corpo ${maxW}x${maxH}dp " +
            "modo=${if (wide) "DOCK(hier|viewport|insp)" else "GAVETAS"} " +
            "hier=${hierW}dp insp=${inspW}dp viewport=${viewportW}dp " +
            "(${pct.toInt()}% do corpo) abertos(hier=$hierarchyOpen," +
            "insp=$inspectorOpen)"
        if (!lastLayout.add(line)) return
        Log.i(TAG, line)
    }

    /**
     * 5b. A CLASSE de apresentação do REDESIGN (telemóvel/tablet/desktop
     * pela ÁREA ÚTIL — o REDESIGN UX/UI §5.4; on-change no logcat).
     */
    fun paneMode(mode: String) {
        val line = "classe: $mode (a apresentacao escolhida pela area util)"
        if (!lastLayout.add(line)) return
        Log.i(TAG, line)
    }

    /**
     * 5c. FASE 15 §5 — A APRESENTAÇÃO DO PLAY (on-change): em play o ecrã
     * é TODO do jogo (a chrome do editor sai; a barra da engine fica por
     * baixo da janela); no fim o editor volta ao SEU lugar. A evidência
     * da transição Edit↔Play no logcat do dono.
     */
    fun playPresentation(playing: Boolean) {
        val line = if (playing) {
            "play: apresentacao exclusiva do jogo (a chrome do editor sai)"
        } else {
            "play: fim — o editor volta ao seu lugar"
        }
        if (!lastLayout.add(line)) return
        Log.i(TAG, line)
    }
}
