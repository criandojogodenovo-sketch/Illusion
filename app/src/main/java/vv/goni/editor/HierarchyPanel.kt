package vv.goni.editor

// ILLUSION 1.0.0 (STAGE 1) — A HIERARQUIA (a árvore de TICs).
//
// A unidade é o TIC (o vocabulário da casa — nunca Node/GameObject). A
// árvore vem do SNAPSHOT (a engine publica; a UI nunca adivinha): cada
// linha seleciona (bridge select), o olho alterna a visibilidade
// (setTicVisible), o ⋮ abre as ações (renomear/apagar com CONFIRMAÇÃO —
// o delete da engine é undoável, o mesmo caminho do menu C++), o +
// cria pelos PRESETS da engine (o mesmo menu «+» do editor C++).

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.unit.dp
import androidx.compose.foundation.clickable as clickableDep

/** O painel da hierarquia (o drawer esquerdo). */
@Composable
fun HierarchyPanel(snap: EditorSnapshot, modifier: Modifier = Modifier) {
    var actionTic by remember { mutableStateOf<TicNode?>(null) }
    var confirmDelete by remember { mutableStateOf<TicNode?>(null) }
    var renaming by remember { mutableStateOf<TicNode?>(null) }
    var renameText by remember { mutableStateOf("") }
    var showPresets by remember { mutableStateOf(false) }

    Column(modifier) {
        // o cabeçalho
        Row(
            Modifier
                .fillMaxWidth()
                .height(IllusionDims.rowH)
                .padding(horizontal = 12.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Text(
                "Hierarquia",
                style = androidx.compose.material3.MaterialTheme.typography.labelLarge,
                color = IllusionTokens.textPrimary,
                modifier = Modifier.weight(1f),
            )
            IconButton(
                onClick = { showPresets = true },
                modifier = Modifier.size(32.dp),
            ) {
                Icon(
                    IllusionIcons.plus,
                    contentDescription = "criar TIC",
                    tint = IllusionTokens.sapphire,
                )
            }
        }

        HorizontalDividerColor()

        // a árvore (ou o vazio honesto)
        if (snap.hierarchy.isEmpty()) {
            EmptyState(
                icon = IllusionIcons.hierarchy,
                title = "Cena vazia",
                hint = "Toque em + para criar o primeiro TIC",
                modifier = Modifier.weight(1f),
            )
        } else {
            LazyColumn(Modifier.weight(1f)) {
                items(snap.hierarchy, key = { it.handle }) { tic ->
                    TicRow(
                        tic = tic,
                        depth = 0,
                        selectedHandle = snap.selection,
                        onSelect = {
                            EditorClient.send("select", "handle" to it)
                        },
                        onToggleVisible = {
                            EditorClient.send(
                                "setTicVisible", "handle" to it, "visible" to null,
                            )
                        },
                        onAction = { actionTic = ticOf(snap, it) },
                    )
                }
            }
        }
    }

    // as ações do TIC (renomear/apagar)
    actionTic?.let { tic ->
        AlertDialog(
            onDismissRequest = { actionTic = null },
            containerColor = IllusionTokens.elevated,
            title = { Text(tic.name) },
            text = { Text("Que operação fazer com este TIC?") },
            confirmButton = {
                TextButton(onClick = {
                    renaming = tic
                    renameText = tic.name
                    actionTic = null
                }) { Text("Renomear") }
            },
            dismissButton = {
                TextButton(onClick = {
                    confirmDelete = tic
                    actionTic = null
                }) { Text("Apagar", color = IllusionTokens.danger) }
            },
        )
    }

    // renomear
    renaming?.let { tic ->
        AlertDialog(
            onDismissRequest = { renaming = null },
            containerColor = IllusionTokens.elevated,
            title = { Text("Renomear TIC") },
            text = {
                OutlinedTextField(
                    value = renameText,
                    onValueChange = { renameText = it },
                    singleLine = true,
                )
            },
            confirmButton = {
                TextButton(onClick = {
                    if (renameText.isNotBlank()) {
                        EditorClient.send(
                            "renameTic",
                            "handle" to tic.handle,
                            "name" to renameText.trim(),
                        )
                    }
                    renaming = null
                }) { Text("Guardar") }
            },
            dismissButton = {
                TextButton(onClick = { renaming = null }) { Text("Cancelar") }
            },
        )
    }

    // apagar COM CONFIRMAÇÃO (a regra da casa: nunca sem o 2.º toque)
    confirmDelete?.let { tic ->
        AlertDialog(
            onDismissRequest = { confirmDelete = null },
            containerColor = IllusionTokens.elevated,
            title = { Text("Apagar «${tic.name}»?") },
            text = { Text("O TIC sai da cena (há desfazer no motor).") },
            confirmButton = {
                TextButton(onClick = {
                    EditorClient.send("deleteTic", "handle" to tic.handle)
                    confirmDelete = null
                }) { Text("Apagar", color = IllusionTokens.danger) }
            },
            dismissButton = {
                TextButton(onClick = { confirmDelete = null }) { Text("Cancelar") }
            },
        )
    }

    // o menu «+» — os PRESETS da engine (o mesmo do editor C++)
    if (showPresets) {
        AlertDialog(
            onDismissRequest = { showPresets = false },
            containerColor = IllusionTokens.elevated,
            title = { Text("Criar TIC") },
            text = {
                Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
                    presetList().forEach { (label, preset, icon) ->
                        Row(
                            Modifier
                                .fillMaxWidth()
                                .clip(CircleShape)
                                .clickableDep {
                                    EditorClient.send("createTic", "preset" to preset)
                                    showPresets = false
                                }
                                .padding(10.dp),
                            verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.spacedBy(12.dp),
                        ) {
                            Icon(
                                icon,
                                contentDescription = label,
                                tint = IllusionTokens.sapphire,
                                modifier = Modifier.size(20.dp),
                            )
                            Text(label)
                        }
                    }
                }
            },
            confirmButton = {},
            dismissButton = {
                TextButton(onClick = { showPresets = false }) { Text("Cancelar") }
            },
        )
    }
}

private fun ticOf(snap: EditorSnapshot, handle: Long): TicNode? {
    fun find(list: List<TicNode>): TicNode? {
        for (t in list) {
            if (t.handle == handle) return t
            find(t.children)?.let { return it }
        }
        return null
    }
    return find(snap.hierarchy)
}

/** Os presets da engine (PresetKind — o MESMO menu «+» do editor C++). */
private fun presetList() = listOf(
    Triple("Malha (cubo)", "Mesh", IllusionIcons.mesh),
    Triple("Corpo 3D", "RigidBody3D", IllusionIcons.body),
    Triple("Câmara", "Camera", IllusionIcons.camera),
    Triple("Áudio", "Audio", IllusionIcons.audio),
    Triple("WorldEnvironment", "WorldEnvironment", IllusionIcons.light),
    Triple("Emissor de partículas", "ParticleEmitter", IllusionIcons.particles),
    Triple("Vento", "Wind", IllusionIcons.wind),
    Triple("Chuva", "Rain", IllusionIcons.weather),
    Triple("Neve", "Snow", IllusionIcons.weather),
    Triple("Trovoada", "Storm", IllusionIcons.weather),
    Triple("WeatherController", "WeatherController", IllusionIcons.weather),
)

/** Uma linha da árvore (recursiva — os filhos indentam). */
@Composable
private fun TicRow(
    tic: TicNode,
    depth: Int,
    selectedHandle: Long,
    onSelect: (Long) -> Unit,
    onToggleVisible: (Long) -> Unit,
    onAction: (Long) -> Unit,
) {
    val selected = tic.handle == selectedHandle
    Column {
        Row(
            Modifier
                .fillMaxWidth()
                .height(IllusionDims.rowH)
                .background(
                    if (selected) {
                        IllusionTokens.sapphire.copy(alpha = 0.16f)
                    } else {
                        androidx.compose.ui.graphics.Color.Transparent
                    },
                )
                .clickable { onSelect(tic.handle) }
                .padding(start = (10 + depth * 16).dp, end = 4.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            Icon(
                kindIcon(tic.kind),
                contentDescription = tic.kind,
                tint = if (selected) IllusionTokens.sapphireSoft
                else IllusionTokens.textSecondary,
                modifier = Modifier.size(17.dp),
            )
            Text(
                tic.name,
                style = androidx.compose.material3.MaterialTheme.typography.bodyMedium,
                color = if (selected) IllusionTokens.textPrimary
                else IllusionTokens.textPrimary.copy(alpha = 0.86f),
                maxLines = 1,
                modifier = Modifier.weight(1f),
            )
            Icon(
                if (tic.visible) IllusionIcons.eye else IllusionIcons.eyeOff,
                contentDescription = "visivel",
                tint = if (tic.visible) IllusionTokens.textSecondary
                else IllusionTokens.textDisabled,
                modifier = Modifier
                    .size(30.dp)
                    .clip(CircleShape)
                    .clickableDep { onToggleVisible(tic.handle) }
                    .padding(6.dp),
            )
            Box(
                Modifier
                    .size(30.dp)
                    .clip(CircleShape)
                    .clickableDep { onAction(tic.handle) },
                contentAlignment = Alignment.Center,
            ) {
                Text(
                    "⋮",
                    color = IllusionTokens.textSecondary,
                )
            }
        }
        tic.children.forEach { child ->
            TicRow(
                tic = child,
                depth = depth + 1,
                selectedHandle = selectedHandle,
                onSelect = onSelect,
                onToggleVisible = onToggleVisible,
                onAction = onAction,
            )
        }
    }
}

/** O ícone por tipo de TIC (o espelho do hierIconFor do C++). */
@Composable
private fun kindIcon(kind: String) = when (kind) {
    "camera" -> IllusionIcons.camera
    "mesh" -> IllusionIcons.mesh
    "script" -> IllusionIcons.script
    "particles" -> IllusionIcons.particles
    "weather" -> IllusionIcons.weather
    "wind" -> IllusionIcons.wind
    "audio" -> IllusionIcons.audio
    "world" -> IllusionIcons.light
    "anim" -> IllusionIcons.timeline
    "body" -> IllusionIcons.body
    "control", "uiroot" -> IllusionIcons.ui
    else -> IllusionIcons.tic
}

@Composable
internal fun HorizontalDividerColor() {
    androidx.compose.material3.HorizontalDivider(
        color = IllusionTokens.border,
        thickness = 1.dp,
    )
}

/** O estado vazio com AÇÃO (a regra 0.12-C C-4: o vazio convida a fazer). */
@Composable
internal fun EmptyState(
    icon: androidx.compose.ui.graphics.vector.ImageVector,
    title: String,
    hint: String,
    modifier: Modifier = Modifier,
) {
    Box(modifier, contentAlignment = Alignment.Center) {
        Column(
            horizontalAlignment = Alignment.CenterHorizontally,
            verticalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            Icon(
                icon,
                contentDescription = null,
                tint = IllusionTokens.textDisabled,
                modifier = Modifier.size(34.dp),
            )
            Text(
                title,
                style = androidx.compose.material3.MaterialTheme.typography.labelLarge,
                color = IllusionTokens.textSecondary,
            )
            Text(
                hint,
                style = androidx.compose.material3.MaterialTheme.typography.bodySmall,
                color = IllusionTokens.textDisabled,
            )
        }
    }
}
