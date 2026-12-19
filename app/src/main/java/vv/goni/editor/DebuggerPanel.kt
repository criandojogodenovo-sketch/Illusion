package vv.goni.editor

// ILLUSION REDESIGN UX/UI — O DEBUGGER (a FASE 8 do briefing).
//
// A regra da casa e do briefing: «Apresentar dados reais. Não inventar
// métricas. Não confundir dados simulados com medições reais.» — este
// painel é a LEITURA HONESTA do ESTADO REAL da engine e da ponte (tudo
// o que o snapshot publica), sem NADA inventado:
//
//   · A PONTE: o protocolo, o estado (ok/nok), o overlay activo e o
//     ECO do rect do viewport (a engine aceitou? qual rect?);
//   · O PROJECTO: nome/cena, play/pausa, o gizmo, a SELECÇÃO (o handle
//     em bruto), o dirty, o último save, o undo/redo disponível, o snap;
//   · O ESTADO DO EDITOR por números (consola: total de linhas e
//     ERROS; o job de import com os bytes);
//   · OS ERROS RECENTES: as últimas linhas E/ da consola e a última
//     falha de ficheiro da bridge (o «vermelho honesto» de sempre).
//
// Tudo É do snapshot — nada é fabricado; o que não existe está marcado
// «—» (o desconhecido honesto da casa).

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.unit.dp

/** o painel do DEBUGGER (a leitura honesta do estado real da engine). */
@Composable
fun DebuggerPanel(snap: EditorSnapshot, modifier: Modifier = Modifier) {
    Column(
        modifier
            .verticalScroll(rememberScrollState())
            .background(IllusionTokens.panel)
            .padding(bottom = 12.dp),
    ) {
        PanelHeader("Debugger")

        // ---- A PONTE -----------------------------------------------------
        SectionTitle("A ponte")
        DebugRow("protocolo", snap.protocol.toString())
        DebugRow(
            "ponte",
            if (snap.ok) "acordada (snapshot a chegar)" else "indisponível",
        )
        DebugRow("overlay Compose", if (snap.overlay) "activo" else "desligado")
        DebugRow(
            "eco do viewport",
            if (snap.viewportEcho.ok) {
                "ok ${snap.viewportEcho.w.toInt()}x${snap.viewportEcho.h.toInt()}px " +
                    "em (${snap.viewportEcho.x.toInt()},${snap.viewportEcho.y.toInt()})"
            } else {
                "sem rect aceito (a engine segue o fallback C++)"
            },
        )

        // ---- O PROJECTO E O EDITOR ---------------------------------------
        SectionTitle("O editor")
        DebugRow("projeto", snap.projectName.ifEmpty { "—" })
        DebugRow("cena", snap.sceneName.ifEmpty { "—" })
        DebugRow(
            "play",
            when {
                !snap.play.mode -> "parado"
                snap.play.paused -> "EM PAUSA"
                else -> "a correr"
            },
        )
        DebugRow(
            "gizmo",
            when (snap.gizmoMode) {
                0 -> "mover"
                1 -> "rodar"
                else -> "escalar"
            },
        )
        DebugRow(
            "selecção",
            if (snap.selection != 0L) snap.selection.toString() else "—",
        )
        DebugRow("dirty", if (snap.dirty) "sim (não guardado)" else "não")
        DebugRow("último save", if (snap.editor.lastSaveOk) "ok" else "falhou / —")
        DebugRow("undo/redo", "${snap.editor.canUndo} / ${snap.editor.canRedo}")
        DebugRow("snap", if (snap.editor.snap > 0f) snap.editor.snap.toString() else "off")
        DebugRow("consola", "${snap.consoleLines} linha(s) · ${snap.consoleErrors} erro(s)")

        // ---- O JOB DE IMPORT ---------------------------------------------
        SectionTitle("O import")
        if (snap.importState.active && snap.importState.bytesTotal > 0) {
            val pct = (100.0 * snap.importState.bytesDone /
                snap.importState.bytesTotal).toInt()
            DebugRow("em curso", "$pct% · ${formatBytes(snap.importState.bytesDone)}")
        } else {
            DebugRow("em curso", "não")
        }

        // ---- AS ÚLTIMAS ERROS REAIS (o vermelho honesto) ------------------
        SectionTitle("Últimos erros")
        val errors = remember(snap.consoleTail) {
            snap.consoleTail.filter { it.level == 'E' || it.level == 'W' }
        }
        if (errors.isEmpty()) {
            DebugRow("consola", "sem erros recentes")
        } else {
            errors.takeLast(8).forEach { l ->
                Text(
                    l.text,
                    style = androidx.compose.material3.MaterialTheme.typography.labelSmall.copy(
                        fontFamily = FontFamily.Monospace,
                    ),
                    color = if (l.level == 'E') IllusionTokens.danger else IllusionTokens.warn,
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(horizontal = 12.dp, vertical = 1.dp),
                )
            }
        }

        // a última falha de ficheiro da bridge (o anel fsResults)
        val fsErr = remember(snap.fsResults) {
            snap.fsResults.lastOrNull { !it.ok }?.let { r ->
                (r.err ?: "falha desconhecida")
            }
        }
        if (fsErr != null) {
            Text(
                "fs: $fsErr",
                style = androidx.compose.material3.MaterialTheme.typography.labelSmall.copy(
                    fontFamily = FontFamily.Monospace,
                ),
                color = IllusionTokens.danger,
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(horizontal = 12.dp, vertical = 1.dp),
            )
        }

        // ---- A NOTA HONESTA ------------------------------------------------
        Text(
            "Leitura do snapshot da engine (a fonte é a ponte) — nada aqui é " +
                "simulado nem inventado.",
            style = androidx.compose.material3.MaterialTheme.typography.bodySmall,
            color = IllusionTokens.textDisabled,
            modifier = Modifier.padding(horizontal = 12.dp, vertical = 8.dp),
        )
    }
}

/** uma linha chave→valor do debugger (o rótulo + o valor real). */
@Composable
private fun DebugRow(key: String, value: String) {
    Row(
        Modifier
            .fillMaxWidth()
            .height(28.dp)
            .padding(horizontal = 12.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(
            key,
            style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
            color = IllusionTokens.textSecondary,
            modifier = Modifier.size(width = 110.dp, height = 20.dp)
                .padding(end = 6.dp),
            maxLines = 1,
        )
        Text(
            value,
            style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
            color = IllusionTokens.textPrimary,
        )
    }
}

private fun formatBytes(b: Long): String = when {
    b >= 1024 * 1024 -> "%.1f MB".format(b / (1024.0 * 1024.0))
    b >= 1024 -> "%.1f KB".format(b / 1024.0)
    else -> "$b B"
}
