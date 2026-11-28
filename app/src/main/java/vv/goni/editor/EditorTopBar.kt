package vv.goni.editor

// ILLUSION 1.0.0 (STAGE 1) — A TOOLBAR E A BARRA DE ESTADO DO EDITOR.
//
// A TOOLBAR (46dp): [☰ hub] [ILLUSION · projeto/cena] | [mover/rodar/
// escalar] [repor câmara] | [▶︎/⏸/■] | [hierarquia] [inspector] [assets]
// [consola] [animação] | [sair]. CADA botão tem AÇÃO REAL (a regra da
// casa: nenhum botão decorativo — play/pause/stop e os gizmos falam com
// a engine pela bridge; os painéis alternam; sair volta ao hub).
//
// A BARRA DE ESTADO (22dp): fps · TICs · verts · draw calls · instâncias —
// a FONTE ÚNICA DrawStats da engine (os MESMOS números da barra C++).

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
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
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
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
    side: SidePanel,
    bottom: BottomPanel,
    onToggleSide: (SidePanel) -> Unit,
    onToggleBottom: (BottomPanel) -> Unit,
    onExitEditor: () -> Unit,
) {
    Column(
        Modifier
            .fillMaxWidth()
            .background(IllusionTokens.panel.copy(alpha = 0.98f))
            .statusBarsPadding(),
    ) {
        Row(
            Modifier
                .fillMaxWidth()
                .height(IllusionDims.topBarH)
                .padding(horizontal = 4.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            // [☰] sair para o hub
            IconButton(onClick = onExitEditor, modifier = Modifier.size(40.dp)) {
                Icon(IllusionIcons.home, contentDescription = "projetos")
            }

            // a marca + o projeto/cena
            Column(
                Modifier
                    .weight(1f)
                    .padding(horizontal = 8.dp),
            ) {
                Text(
                    text = "ILLUSION",
                    style = androidx.compose.material3.MaterialTheme.typography.labelMedium,
                    color = IllusionTokens.sapphire,
                    maxLines = 1,
                )
                Text(
                    text = projectLine(snap),
                    style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                    color = IllusionTokens.textSecondary,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
            }

            // o indicador da bridge (o honesto: verde/âmbar — nunca verde falso)
            Box(
                Modifier
                    .padding(end = 6.dp)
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

            // os gizmos (mover/rodar/escalar) — o modo vive NA ENGINE
            GizmoButton(IllusionIcons.gizmoMove, "mover", snap.gizmoMode == 0) {
                EditorClient.send("setGizmoMode", "mode" to 0)
            }
            GizmoButton(IllusionIcons.gizmoRotate, "rodar", snap.gizmoMode == 1) {
                EditorClient.send("setGizmoMode", "mode" to 1)
            }
            GizmoButton(IllusionIcons.gizmoScale, "escalar", snap.gizmoMode == 2) {
                EditorClient.send("setGizmoMode", "mode" to 2)
            }
            IconButton(
                onClick = { EditorClient.send("resetCamera") },
                modifier = Modifier.size(40.dp),
            ) {
                Icon(IllusionIcons.resetCam, contentDescription = "repor camara")
            }

            // o separador sutil
            Box(
                Modifier
                    .padding(horizontal = 4.dp)
                    .width(1.dp)
                    .height(22.dp)
                    .background(IllusionTokens.border),
            )

            // play / pause / stop (os MESMOS modos da engine)
            PlayControls(snap)

            // o separador sutil
            Box(
                Modifier
                    .padding(horizontal = 4.dp)
                    .width(1.dp)
                    .height(22.dp)
                    .background(IllusionTokens.border),
            )

            // os painéis
            PanelButton(IllusionIcons.hierarchy, "hierarquia", side == SidePanel.HIERARCHY) {
                onToggleSide(SidePanel.HIERARCHY)
            }
            PanelButton(IllusionIcons.inspector, "inspector", side == SidePanel.INSPECTOR) {
                onToggleSide(SidePanel.INSPECTOR)
            }
            PanelButton(IllusionIcons.assets, "assets", bottom == BottomPanel.ASSETS) {
                onToggleBottom(BottomPanel.ASSETS)
            }
            PanelButton(IllusionIcons.console, "consola", bottom == BottomPanel.CONSOLE) {
                onToggleBottom(BottomPanel.CONSOLE)
            }
            PanelButton(IllusionIcons.timeline, "animacao", bottom == BottomPanel.ANIMATION) {
                onToggleBottom(BottomPanel.ANIMATION)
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
private fun GizmoButton(
    icon: androidx.compose.ui.graphics.vector.ImageVector,
    label: String,
    active: Boolean,
    onClick: () -> Unit,
) {
    Icon(
        imageVector = icon,
        contentDescription = label,
        modifier = Modifier
            .size(40.dp)
            .clip(androidx.compose.foundation.shape.CircleShape)
            .clickable(onClick = onClick)
            .padding(9.dp),
        tint = if (active) IllusionTokens.sapphire else IllusionTokens.textSecondary,
    )
}

@Composable
private fun PanelButton(
    icon: androidx.compose.ui.graphics.vector.ImageVector,
    label: String,
    active: Boolean,
    onClick: () -> Unit,
) {
    Icon(
        imageVector = icon,
        contentDescription = label,
        modifier = Modifier
            .size(40.dp)
            .clip(androidx.compose.foundation.shape.CircleShape)
            .clickable(onClick = onClick)
            .padding(9.dp),
        tint = if (active) IllusionTokens.sapphire else IllusionTokens.textSecondary,
    )
}

/** O trio ▶︎/⏸/■ — o estado vem do snapshot (a fonte é a engine). */
@Composable
private fun PlayControls(snap: EditorSnapshot) {
    if (!snap.play.mode) {
        IconButton(
            onClick = { EditorClient.send("play") },
            modifier = Modifier.size(40.dp),
        ) {
            Icon(
                IllusionIcons.play,
                contentDescription = "play",
                tint = IllusionTokens.ok,
            )
        }
    } else {
        IconButton(
            onClick = { EditorClient.send("pause") },
            modifier = Modifier.size(40.dp),
        ) {
            Icon(
                if (snap.play.paused) IllusionIcons.play else IllusionIcons.pause,
                contentDescription = if (snap.play.paused) "retomar" else "pausa",
                tint = IllusionTokens.warn,
            )
        }
        IconButton(
            onClick = { EditorClient.send("stop") },
            modifier = Modifier.size(40.dp),
        ) {
            Icon(
                IllusionIcons.stop,
                contentDescription = "stop",
                tint = IllusionTokens.danger,
            )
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
