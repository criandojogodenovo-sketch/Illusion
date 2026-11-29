package vv.goni.editor

// ILLUSION 1.2.0 (STAGE 1.2) — A TOOLBAR E A BARRA DE ESTADO DO EDITOR.
//
// O REPAIR DA REGRESSÃO (a 1.1.0 mandava TODOS os ~24 botões numa linha
// scrollable de 40dp — no C33 de 800dp os TOGGLES DOS PAINÉIS e as abas
// do baixo ficavam FORA DO ECRÃ no fim do scroll: o dono não tinha onde
// abrir a hierarquia nem o conjunto de baixo):
//
//   A TOOLBAR DE TOPO conserva as ações principais e tem um menu …
//   fixo para Consola, Animação e a UI clássica C++.
//
//   A TOOLBAR DO VIEWPORT (ViewportToolbar, NOVA) = as FERRAMENTAS DA
//   VISTA, flutuando na borda de CIMA do buraco (o padrão dos editores
//   profissionais — o vpchrome do editor C++ é o molde): [▶︎/⏸/■] |
//   [mover/rodar/escalar] [o snap com o valor] [repor câmara].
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
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp

/** A toolbar do editor — o GLOBAL (todas as ações são reais). */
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
            .background(IllusionTokens.toolbarBg.copy(alpha = 0.99f)),
    ) {
        Row(
            Modifier
                .fillMaxWidth()
                .height(IllusionDims.topBarH)
                .padding(horizontal = 4.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Row(
                Modifier.weight(1f).horizontalScroll(rememberScrollState()),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(2.dp),
            ) {
                // [☰] sair para o hub
                ToolIcon(IllusionIcons.home, "projetos", tint = IllusionTokens.textPrimary) {
                    onExitEditor()
                }

                // a marca + o projeto/cena + o DIRTY — a largura GENEROSA no
                // largo (a 1.1.0 truncava num bloco FIXO de 196dp mesmo com o
                // ecrã a sobrar; o scroll da barra fica como rede de segurança
                // do estreito — os TOGGLES DOS PAINÉIS vêm logo a seguir)
                Column(
                    Modifier
                        .width(if (wide) 260.dp else 140.dp)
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

                // ---- OS PAINÉIS PRIMEIRO (a cura da 1.1.0: os toggles CEDO,
                //      sempre à vista — nunca mais no fim de um scroll) ------
                ToolDivider()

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
                ToolIcon(
                    IllusionIcons.assets, "assets",
                    tint = if (layout.bottomTab == BottomTab.ASSETS) IllusionTokens.sapphire
                    else IllusionTokens.textSecondary,
                ) {
                    layout.bottomTab =
                        if (layout.bottomTab == BottomTab.ASSETS) BottomTab.NONE
                        else BottomTab.ASSETS
                }

                // ---- o histórico + o guardar -----------------------------------
                ToolDivider()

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
                ToolIcon(
                    IllusionIcons.save, "guardar",
                    tint = if (snap.dirty) IllusionTokens.sapphire
                    else IllusionTokens.textSecondary,
                ) {
                    EditorClient.send("saveScene")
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
            }
            EditorOverflowMenu(layout, onClassicUi)
        }

        // O DIVISOR DA REGIÃO (a 1.1.0 fundia a toolbar com o painel de
        // baixo — a mesma cor de painel sem fronteira lia-se como um
        // bloco único: «toolbar e inspector fundidos»)
        Box(
            Modifier
                .fillMaxWidth()
                .height(1.dp)
                .background(IllusionTokens.borderActive.copy(alpha = 0.35f)),
        )
    }
}

@Composable
private fun EditorOverflowMenu(layout: EditorLayoutState, onClassicUi: () -> Unit) {
    var expanded by remember { mutableStateOf(false) }
    Box {
        ToolIcon(IllusionIcons.more, "Mais ações") { expanded = true }
        DropdownMenu(expanded = expanded, onDismissRequest = { expanded = false }) {
            for ((tab, icon, label) in listOf(
                Triple(BottomTab.CONSOLE, IllusionIcons.console, "Consola"),
                Triple(BottomTab.ANIMATION, IllusionIcons.timeline, "Animação"),
            )) {
                val active = layout.bottomTab == tab
                DropdownMenuItem(
                    text = { Text(if (active) "Fechar $label" else label) },
                    leadingIcon = {
                        Icon(
                            icon, contentDescription = null,
                            tint = if (active) IllusionTokens.sapphire else IllusionTokens.textSecondary,
                        )
                    },
                    onClick = {
                        expanded = false
                        layout.bottomTab = if (active) BottomTab.NONE else tab
                    },
                )
            }
            DropdownMenuItem(
                text = { Text("UI clássica C++") },
                leadingIcon = { Icon(IllusionIcons.classicUi, contentDescription = null) },
                onClick = {
                    expanded = false
                    onClassicUi()
                },
            )
        }
    }
}

/**
 * A TOOLBAR DO VIEWPORT (1.2.0 — NOVA): as ferramentas da VISTA flutuam
 * na borda de CIMA do buraco (o molde é o vpchrome do editor C++ — o
 * padrão dos editores profissionais). O play/pause/stop, o modo do gizmo,
 * o snap e o repor câmara vivem AQUI — a barra de topo fica LIMPA e os
 * botões deixam de ficar fora do ecrã no C33.
 */
@Composable
fun ViewportToolbar(snap: EditorSnapshot) {
    Row(
        Modifier
            .padding(top = 6.dp)
            .clip(RoundedCornerShape(10.dp))
            .background(IllusionTokens.elevated.copy(alpha = 0.92f))
            .horizontalScroll(rememberScrollState())
            .padding(horizontal = 4.dp, vertical = 2.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(2.dp),
    ) {
        // play / pause / stop (os MESMOS modos da engine)
        PlayControls(snap)

        ToolDivider()

        // os gizmos (mover/rodar/escalar) — o modo vive NA ENGINE
        ToolIcon(
            IllusionIcons.gizmoMove, "mover",
            tint = if (snap.gizmoMode == 0) IllusionTokens.sapphire
            else IllusionTokens.textSecondary,
            size = 32.dp,
        ) {
            EditorClient.send("setGizmoMode", "mode" to 0)
        }
        ToolIcon(
            IllusionIcons.gizmoRotate, "rodar",
            tint = if (snap.gizmoMode == 1) IllusionTokens.sapphire
            else IllusionTokens.textSecondary,
            size = 32.dp,
        ) {
            EditorClient.send("setGizmoMode", "mode" to 1)
        }
        ToolIcon(
            IllusionIcons.gizmoScale, "escalar",
            tint = if (snap.gizmoMode == 2) IllusionTokens.sapphire
            else IllusionTokens.textSecondary,
            size = 32.dp,
        ) {
            EditorClient.send("setGizmoMode", "mode" to 2)
        }

        // o SNAP (o chip [snap: N] da barra C++ — o valor real da engine)
        ToolIcon(
            IllusionIcons.snap, "íman de posição",
            tint = if (snap.editor.snap > 0f) IllusionTokens.sapphire
            else IllusionTokens.textSecondary,
            size = 32.dp,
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
        ToolIcon(
            IllusionIcons.resetCam, "repor câmara",
            tint = IllusionTokens.textSecondary,
            size = 32.dp,
        ) {
            EditorClient.send("resetCamera")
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

/** Um botão-ícone (40dp de alvo por defeito — a lei do toque da casa). */
@Composable
private fun ToolIcon(
    icon: androidx.compose.ui.graphics.vector.ImageVector,
    label: String,
    tint: Color = IllusionTokens.textSecondary,
    size: androidx.compose.ui.unit.Dp = 40.dp,
    onClick: () -> Unit,
) {
    Icon(
        imageVector = icon,
        contentDescription = label,
        modifier = Modifier
            .size(size)
            .clip(CircleShape)
            .clickable(onClick = onClick)
            .padding(8.dp),
        tint = tint,
    )
}

/** O trio ▶︎/⏸/■ — o estado vem do snapshot (a fonte é a engine). */
@Composable
private fun PlayControls(snap: EditorSnapshot) {
    if (!snap.play.mode) {
        ToolIcon(IllusionIcons.play, "play", tint = IllusionTokens.ok, size = 32.dp) {
            EditorClient.send("play")
        }
    } else {
        ToolIcon(
            if (snap.play.paused) IllusionIcons.play else IllusionIcons.pause,
            if (snap.play.paused) "retomar" else "pausa",
            tint = IllusionTokens.warn,
            size = 32.dp,
        ) {
            EditorClient.send("pause")
        }
        ToolIcon(
            IllusionIcons.stop, "stop",
            tint = IllusionTokens.danger,
            size = 32.dp,
        ) {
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
