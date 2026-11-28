package vv.goni.editor

// ILLUSION 1.1.0 (STAGE 1.1) — A TOOLBAR E A BARRA DE ESTADO DO EDITOR.
//
// A TOOLBAR (a regra da casa: nenhum botão decorativo — TODOS falam com a
// engine pela bridge ou com o layout):
//   [☰ hub] [ILLUSION · projeto/cena (+ o ● do dirty)] | [undo] [redo]
//   [guardar] | [▶︎/⏸/■] | [mover/rodar/escalar] [snap] [repor câmara] |
//   [hierarquia] [inspector] [consola/assets/animação] | [UI clássica]
//
// A BARRA DE ESTADO: fps · TICs · verts · draw calls · instâncias — a
// FONTE ÚNICA DrawStats da engine (os MESMOS números da barra C++).

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp

/** A toolbar do editor (todas as ações são reais). */
@Composable
fun EditorTopBar(
    snap: EditorSnapshot,
    bridgeOk: Boolean,
    layout: EditorLayoutState,
    wide: Boolean,
    onExitEditor: () -> Unit,
    onClassicUi: () -> Unit,
) {
    Column(
        Modifier
            .fillMaxWidth()
            .background(IllusionTokens.panel.copy(alpha = 0.99f))
            .statusBarsPadding(),
    ) {
        Row(
            Modifier
                .fillMaxWidth()
                .height(IllusionDims.topBarH)
                .padding(horizontal = 4.dp)
                .horizontalScroll(rememberScrollState()),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(2.dp),
        ) {
            // [☰] sair para o hub
            ToolIcon(IllusionIcons.home, "projetos", tint = IllusionTokens.textPrimary) {
                onExitEditor()
            }

            // a marca + o projeto/cena + o DIRTY (o «•» acende ao trabalho
            // não guardado — o contrato do título do editor de sempre)
            Column(
                Modifier
                    .width(if (wide) 196.dp else 128.dp)
                    .padding(horizontal = 6.dp),
            ) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text(
                        text = "ILLUSION",
                        style = androidx.compose.material3.MaterialTheme.typography.labelMedium,
                        color = IllusionTokens.sapphire,
                        maxLines = 1,
                    )
                    if (snap.dirty) {
                        Box(
                            Modifier
                                .padding(start = 5.dp)
                                .size(5.dp)
                                .clip(CircleShape)
                                .background(IllusionTokens.warn),
                        )
                    }
                }
                Text(
                    text = projectLine(snap),
                    style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                    color = IllusionTokens.textSecondary,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
            }

            ToolDivider()

            // o UNDO/REDO (o g_undo da engine — o estado vem do snapshot)
            ToolIcon(
                IllusionIcons.undo, "desfazer",
                tint = if (snap.editor.canUndo) IllusionTokens.textPrimary
                else IllusionTokens.textDisabled,
            ) {
                if (snap.editor.canUndo) EditorClient.send("undo")
            }
            ToolIcon(
                IllusionIcons.redo, "refazer",
                tint = if (snap.editor.canRedo) IllusionTokens.textPrimary
                else IllusionTokens.textDisabled,
            ) {
                if (snap.editor.canRedo) EditorClient.send("redo")
            }

            // o GUARDAR (o saveActiveScene+manifesto do main)
            ToolIcon(
                IllusionIcons.save, "guardar",
                tint = if (snap.dirty) IllusionTokens.sapphire
                else IllusionTokens.textSecondary,
            ) {
                EditorClient.send("saveScene")
            }

            ToolDivider()

            // play / pause / stop (os MESMOS modos da engine)
            PlayControls(snap)

            ToolDivider()

            // os gizmos (mover/rodar/escalar) — o modo vive NA ENGINE
            ToolIcon(
                IllusionIcons.gizmoMove, "mover",
                tint = if (snap.gizmoMode == 0) IllusionTokens.sapphire
                else IllusionTokens.textSecondary,
            ) {
                EditorClient.send("setGizmoMode", "mode" to 0)
            }
            ToolIcon(
                IllusionIcons.gizmoRotate, "rodar",
                tint = if (snap.gizmoMode == 1) IllusionTokens.sapphire
                else IllusionTokens.textSecondary,
            ) {
                EditorClient.send("setGizmoMode", "mode" to 1)
            }
            ToolIcon(
                IllusionIcons.gizmoScale, "escalar",
                tint = if (snap.gizmoMode == 2) IllusionTokens.sapphire
                else IllusionTokens.textSecondary,
            ) {
                EditorClient.send("setGizmoMode", "mode" to 2)
            }

            // o SNAP (o chip [snap: N] da barra C++ — o valor real da engine)
            ToolIcon(
                IllusionIcons.snap, "íman de posição",
                tint = if (snap.editor.snap > 0f) IllusionTokens.sapphire
                else IllusionTokens.textSecondary,
            ) {
                EditorClient.send(
                    "setSnap",
                    "value" to if (snap.editor.snap > 0f) 0.0 else 0.5,
                )
            }
            if (snap.editor.snap > 0f) {
                Text(
                    snap.editor.snap.toString(),
                    style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                    color = IllusionTokens.textSecondary,
                )
            }

            // repor câmara (o «Repor câmara» da 0.12-Z2 F2)
            ToolIcon(IllusionIcons.resetCam, "repor câmara") {
                EditorClient.send("resetCamera")
            }

            ToolDivider()

            // os PAINÉIS (os toggles do layout — no estreito, um lado
            // fecha o outro: o espaço do viewport é sagrado)
            ToolIcon(
                IllusionIcons.hierarchy, "hierarquia",
                tint = if (layout.hierarchyOpen) IllusionTokens.sapphire
                else IllusionTokens.textSecondary,
            ) {
                if (wide) {
                    layout.hierarchyOpen = !layout.hierarchyOpen
                } else {
                    layout.hierarchyOpen = !layout.hierarchyOpen
                    if (layout.hierarchyOpen) layout.inspectorOpen = false
                }
            }
            ToolIcon(
                IllusionIcons.inspector, "inspector",
                tint = if (layout.inspectorOpen) IllusionTokens.sapphire
                else IllusionTokens.textSecondary,
            ) {
                if (wide) {
                    layout.inspectorOpen = !layout.inspectorOpen
                } else {
                    layout.inspectorOpen = !layout.inspectorOpen
                    if (layout.inspectorOpen) layout.hierarchyOpen = false
                }
            }
            // as abas de baixo (Consola | Assets | Animação)
            ToolIcon(
                IllusionIcons.console, "consola",
                tint = if (layout.bottomTab == BottomTab.CONSOLE) IllusionTokens.sapphire
                else IllusionTokens.textSecondary,
            ) {
                layout.bottomTab =
                    if (layout.bottomTab == BottomTab.CONSOLE) BottomTab.NONE
                    else BottomTab.CONSOLE
            }
            ToolIcon(
                IllusionIcons.assets, "assets",
                tint = if (layout.bottomTab == BottomTab.ASSETS) IllusionTokens.sapphire
                else IllusionTokens.textSecondary,
            ) {
                layout.bottomTab =
                    if (layout.bottomTab == BottomTab.ASSETS) BottomTab.NONE
                    else BottomTab.ASSETS
            }
            ToolIcon(
                IllusionIcons.timeline, "animação",
                tint = if (layout.bottomTab == BottomTab.ANIMATION) IllusionTokens.sapphire
                else IllusionTokens.textSecondary,
            ) {
                layout.bottomTab =
                    if (layout.bottomTab == BottomTab.ANIMATION) BottomTab.NONE
                    else BottomTab.ANIMATION
            }

            ToolDivider()

            // o indicador da bridge (o honesto: verde/âmbar — nunca verde falso)
            Box(
                Modifier
                    .padding(horizontal = 4.dp)
                    .size(8.dp)
                    .clip(CircleShape)
                    .background(
                        when {
                            !bridgeOk -> IllusionTokens.warn
                            snap.consoleErrors > 0 -> IllusionTokens.danger
                            else -> IllusionTokens.ok
                        },
                    ),
            )

            // o FALLBACK: a UI clássica C++ (intacta por contrato)
            ToolIcon(IllusionIcons.classicUi, "UI clássica C++") {
                onClassicUi()
            }
        }
    }
}

private fun projectLine(snap: EditorSnapshot): String {
    if (snap.projectName.isEmpty()) return "a engine a arrancar…"
    return if (snap.sceneName.isEmpty()) {
        snap.projectName
    } else {
        "${snap.projectName} · ${snap.sceneName}"
    }
}

@Composable
private fun ToolDivider() {
    Box(
        Modifier
            .padding(horizontal = 4.dp)
            .width(1.dp)
            .height(22.dp)
            .background(IllusionTokens.border),
    )
}

/** Um botão-ícone da toolbar (44dp de alvo — a lei do toque da casa). */
@Composable
private fun ToolIcon(
    icon: androidx.compose.ui.graphics.vector.ImageVector,
    label: String,
    tint: Color = IllusionTokens.textSecondary,
    onClick: () -> Unit,
) {
    Icon(
        imageVector = icon,
        contentDescription = label,
        modifier = Modifier
            .size(40.dp)
            .clip(CircleShape)
            .clickable(onClick = onClick)
            .padding(9.dp),
        tint = tint,
    )
}

/** O trio ▶︎/⏸/■ — o estado vem do snapshot (a fonte é a engine). */
@Composable
private fun PlayControls(snap: EditorSnapshot) {
    if (!snap.play.mode) {
        ToolIcon(IllusionIcons.play, "play", tint = IllusionTokens.ok) {
            EditorClient.send("play")
        }
    } else {
        ToolIcon(
            if (snap.play.paused) IllusionIcons.play else IllusionIcons.pause,
            if (snap.play.paused) "retomar" else "pausa",
            tint = IllusionTokens.warn,
        ) {
            EditorClient.send("pause")
        }
        ToolIcon(IllusionIcons.stop, "stop", tint = IllusionTokens.danger) {
            EditorClient.send("stop")
        }
    }
}

/** A barra de estado (a FONTE ÚNICA DrawStats — os números da engine). */
@Composable
fun StatusBar(snap: EditorSnapshot) {
    Row(
        Modifier
            .fillMaxWidth()
            .height(IllusionDims.statusH)
            .background(IllusionTokens.bg.copy(alpha = 0.96f))
            .padding(horizontal = 10.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(14.dp),
    ) {
        StatusItem("fps", if (snap.stats.fps > 0f) "${snap.stats.fps.toInt()}" else "—")
        StatusItem("tics", "${snap.stats.tics}")
        StatusItem("verts", formatCount(snap.stats.verts))
        StatusItem("draws", "${snap.stats.drawCalls}")
        if (snap.stats.instances > 0) {
            StatusItem("inst.", "${snap.stats.instances}")
        }
        if (snap.play.mode) {
            Text(
                if (snap.play.paused) "EM PAUSA" else "A CORRER",
                style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                color = if (snap.play.paused) IllusionTokens.warn else IllusionTokens.ok,
            )
        }
        if (snap.dirty) {
            Text(
                "não guardado",
                style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                color = IllusionTokens.warn,
            )
        }
    }
}

private fun formatCount(n: Int): String =
    if (n >= 1000) "%.1fk".format(n / 1000.0) else "$n"

@Composable
private fun StatusItem(label: String, value: String) {
    Text(
        text = "$label $value",
        style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
        color = IllusionTokens.textSecondary,
    )
}
