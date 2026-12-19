package vv.goni.editor

// ILLUSION REDESIGN UX/UI — A PERFORMANCE (a FASE 8/10 do briefing).
//
// A regra dupla: «Apresentar dados REAIS. Não inventar métricas» +
// «Medir antes de declarar melhorias de performance». Este painel é a
// LEITURA da FONTE ÚNICA DrawStats da engine (os MESMOS números da
// barra de estado e do editor C++ — fps, tics, verts, draw calls,
// instâncias) com duas apresentações honestas:
//
//   · O PAINEL de números do ÚLTIMO snapshot (o estado actual da
//     engine — nada de amostragem escondida);
//   · A CURVA do FPS: uma HISTÓRIA das últimas leituras do snapshot
//     (o histórico é uma MEDIÇÃO REAL DO LADO DA UI, ao ritmo do poll
//     de 10 Hz — o rótulo diz SEMPRE «medição do lado da UI»; a
//     engine NÃO é instrumentada por aqui, e o número médio/mínimo
//     nasce DAS leituras que chegam, nunca de simulação);
//   · O JOB DE IMPORT com o progresso real (os atómicos da engine).
//
// NADA aqui é inventado: sem leitura não há linha; a curva parte do
// ZERO honesto e o rótulo explica de onde vêm os números.

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.unit.dp

// o comprimento da história do fps (as últimas leituras — o anel fixo)
private const val FPS_HISTORY = 90

/** o painel da PERFORMANCE (a DrawStats real + a curva medida pela UI). */
@Composable
fun PerformancePanel(snap: EditorSnapshot, modifier: Modifier = Modifier) {
    Column(
        modifier
            .verticalScroll(rememberScrollState())
            .background(IllusionTokens.panel)
            .padding(bottom = 12.dp),
    ) {
        PanelHeader("Performance")

        // ---- O ESTADO ACTUAL (a fonte é a engine) -------------------------
        SectionTitle("O frame (a fonte é a DrawStats da engine)")
        StatBig("fps", if (snap.stats.fps > 0f) "${snap.stats.fps.toInt()}" else "—")
        StatRow("TICs", "${snap.stats.tics}")
        StatRow("vértices", formatCount(snap.stats.verts))
        StatRow("draw calls", "${snap.stats.drawCalls}")
        if (snap.stats.instances > 0) {
            StatRow("instâncias", "${snap.stats.instances}")
        }

        // ---- A CURVA DO FPS (a medição do lado da UI) ---------------------
        SectionTitle("A curva do fps (medição do lado da UI, 10 Hz)")
        val history = remember { FpsHistory() }
        // FASE 15 (§3.5) — UMA amostra por POLL identificável: o pollSeq
        // do EditorClient sobe a CADA decodificação bem-sucedida do
        // snapshot (10 Hz) e o LaunchedEffect corre UMA vez por número
        // novo. As RECONFIGURAÇÕES da UI (recomposições sem leitura nova —
        // o arrasto das pegas, abrir/fechar folhas) NÃO entram mais na
        // história (o SideEffect da 1.ª versão empurrava uma amostra por
        // RECOMPOSIÇÃO — duplicava medições); a história é da SESSÃO do
        // painel (fechar e reabrir recomeça — a nota de baixo diz-no)
        val pollSeq by EditorClient.pollSeq.collectAsState()
        LaunchedEffect(pollSeq) {
            if (snap.stats.fps > 0f) history.push(snap.stats.fps)
        }
        val avg = history.avg()
        val min = history.min()
        Text(
            "média ${if (avg > 0) avg.toInt() else "—"} fps · " +
                "mínimo ${if (min > 0) min.toInt() else "—"} fps · " +
                "${history.count}/${FPS_HISTORY} leituras",
            style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
            color = IllusionTokens.textSecondary,
            modifier = Modifier.padding(horizontal = 12.dp, vertical = 2.dp),
        )
        FpsCurve(
            history = history,
            modifier = Modifier
                .fillMaxWidth()
                .height(96.dp)
                .padding(horizontal = 12.dp, vertical = 4.dp),
        )
        if (history.count < 3) {
            Text(
                "a curva nasce das leituras do snapshot (a 1.ª leva alguns " +
                    "segundos) — nada é estimado",
                style = androidx.compose.material3.MaterialTheme.typography.bodySmall,
                color = IllusionTokens.textDisabled,
                modifier = Modifier.padding(horizontal = 12.dp, vertical = 2.dp),
            )
        }

        // ---- O JOB DE IMPORT (o progresso real dos atómicos) --------------
        SectionTitle("O import")
        if (snap.importState.active && snap.importState.bytesTotal > 0) {
            val pct = (100.0 * snap.importState.bytesDone /
                snap.importState.bytesTotal).toInt()
            StatRow("em curso", "$pct%")
            StatRow("bytes", "${snap.importState.bytesDone} / " +
                "${snap.importState.bytesTotal}")
        } else {
            StatRow("em curso", "não")
        }

        // ---- A NOTA HONESTA ------------------------------------------------
        Text(
            "Os números vêm da DrawStats da engine (a FONTE ÚNICA, os MESMOS " +
                "da barra de estado); a curva é a história das leituras do lado " +
                "da UI — uma amostra por poll do snapshot (10 Hz); fechar e " +
                "reabrir o painel recomeça a história; nenhuma métrica é " +
                "simulada.",
            style = androidx.compose.material3.MaterialTheme.typography.bodySmall,
            color = IllusionTokens.textDisabled,
            modifier = Modifier.padding(horizontal = 12.dp, vertical = 8.dp),
        )
    }
}

/** a história do fps (o anel fixo — zero alocação por leitura). */
private class FpsHistory {
    val buf = FloatArray(FPS_HISTORY)
    var count = 0
    var next = 0   // o cursor do anel (a curva lê-o — mesmo ficheiro)

    fun push(v: Float) {
        buf[next] = v
        next = (next + 1) % FPS_HISTORY
        if (count < FPS_HISTORY) count++
    }

    fun avg(): Float {
        if (count == 0) return 0f
        var s = 0f
        for (i in 0 until count) s += buf[i]
        return s / count
    }

    fun min(): Float {
        if (count == 0) return 0f
        var m = Float.MAX_VALUE
        for (i in 0 until count) if (buf[i] < m) m = buf[i]
        return m
    }

    /** a leitura i-ésima por ORDEM DE CHEGADA (a curva lê por aqui). */
    fun at(i: Int): Float {
        val start = (next - count + FPS_HISTORY) % FPS_HISTORY
        return buf[(start + i) % FPS_HISTORY]
    }
}

/** a curva do fps (as leituras em barras — a escala 0..90 fps). */
@Composable
private fun FpsCurve(history: FpsHistory, modifier: Modifier = Modifier) {
    val line = IllusionTokens.sapphire
    val grid = IllusionTokens.border
    Canvas(modifier) {
        val w = size.width
        val h = size.height
        // a grelha (as linhas de 30/60 fps — a leitura do eixo)
        for (f in listOf(30f, 60f)) {
            val y = h - (f / 90f) * h
            drawLine(
                color = grid,
                start = Offset(0f, y),
                end = Offset(w, y),
                strokeWidth = 1f,
            )
        }
        if (history.count < 2) return@Canvas
        val step = w / (FPS_HISTORY - 1).coerceAtLeast(1)
        val startIdx = (history.next - history.count + FPS_HISTORY) % FPS_HISTORY
        // o caminho da curva (as leituras reais, clamp visual a 90fps)
        var prevX = 0f
        var prevY = h - (history.buf[startIdx] / 90f).coerceIn(0f, 1f) * h
        for (i in 1 until history.count) {
            val idx = (startIdx + i) % FPS_HISTORY
            val x = i * step
            val y = h - (history.buf[idx] / 90f).coerceIn(0f, 1f) * h
            drawLine(
                color = line,
                start = Offset(prevX, prevY),
                end = Offset(x, y),
                strokeWidth = 2f,
            )
            prevX = x
            prevY = y
        }
    }
}

/** o número GRANDE do fps (o estado actual da engine). */
@Composable
private fun StatBig(label: String, value: String) {
    Row(
        Modifier
            .fillMaxWidth()
            .padding(horizontal = 12.dp, vertical = 2.dp),
        verticalAlignment = androidx.compose.ui.Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(10.dp),
    ) {
        Text(
            value,
            style = androidx.compose.material3.MaterialTheme.typography.titleLarge,
            color = IllusionTokens.sapphire,
        )
        Text(
            label,
            style = androidx.compose.material3.MaterialTheme.typography.labelMedium,
            color = IllusionTokens.textSecondary,
        )
    }
}

/** uma linha de estatística (o rótulo + o valor real). */
@Composable
private fun StatRow(label: String, value: String) {
    Row(
        Modifier
            .fillMaxWidth()
            .height(26.dp)
            .padding(horizontal = 12.dp),
        verticalAlignment = androidx.compose.ui.Alignment.CenterVertically,
    ) {
        Text(
            label,
            style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
            color = IllusionTokens.textSecondary,
            modifier = Modifier.weight(1f),
        )
        Text(
            value,
            style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
            color = IllusionTokens.textPrimary,
        )
    }
}

private fun formatCount(n: Int): String =
    if (n >= 1000) "%.1fk".format(n / 1000.0) else "$n"
