package vv.goni.editor

// ILLUSION 1.1.0 (STAGE 1.1) — A HIERARQUIA (a árvore de TICs).
//
// A unidade é o TIC (o vocabulário da casa — nunca Node/GameObject). A
// árvore vem do SNAPSHOT (a engine publica; a UI nunca adivinha):
//   · a PESQUISA filtra por nome (os pais dos achados ficam abertos);
//   · o COLAPSO por nó (a seta — a árvore grande deixa de ser um muro);
//   · cada linha seleciona (select), o OLHO alterna a visibilidade, o ⋮
//     abre as ações (renomear/duplicar/apagar COM CONFIRMAÇÃO/reparent
//     à raiz — tudo pela bridge, tudo undoável na engine);
//   · o + abre o DIÁLOGO DE CRIAÇÃO — os presets vêm do CATÁLOGO DA
//     ENGINE (a 1.0.0 hardcodava 11 dos 14 e o «Camera» estava PARTIDO;
//     agora a descoberta é real: pesquisa, categorias, descrições).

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
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.foundation.clickable as clickableDep

/** o painel da hierarquia (o dock esquerdo / o drawer do estreito). */
@Composable
fun HierarchyPanel(snap: EditorSnapshot, modifier: Modifier = Modifier) {
    var actionTic by remember { mutableStateOf<TicNode?>(null) }
    var confirmDelete by remember { mutableStateOf<TicNode?>(null) }
    var renaming by remember { mutableStateOf<TicNode?>(null) }
    var renameText by remember { mutableStateOf("") }
    var showPresets by remember { mutableStateOf(false) }
    var query by remember { mutableStateOf("") }
    // os nós COLAPSADOS (a árvore aberta por defeito; o conjunto de
    // handles fechados sobrevive à recomposição)
    val collapsed = remember { mutableStateOf(setOf<Long>()) }
    val flat = remember(snap.hierarchy, query, collapsed.value) {
        flattenTree(snap.hierarchy, query, collapsed.value).distinctBy { it.node.handle }
    }

    // Uma única área de scroll: mesmo numa gaveta baixa, a pesquisa e o +
    // não ocupam todo o espaço disponível para a árvore.
    LazyColumn(modifier.fillMaxSize()) {
        item(key = EditorRowType.HierarchyChrome.key("header")) {
            // o cabeçalho + o + DA CRIAÇÃO (o catálogo da engine)
            Row(
                Modifier
                    .fillMaxWidth()
                    .height(IllusionDims.rowH)
                    .background(IllusionTokens.panelAlt)
                    .padding(start = 12.dp, end = 4.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Box(
                    Modifier
                        .size(width = 3.dp, height = 16.dp)
                        .clip(androidx.compose.foundation.shape.RoundedCornerShape(2.dp))
                        .background(IllusionTokens.sapphire),
                )
                Text(
                    "HIERARQUIA",
                    style = androidx.compose.material3.MaterialTheme.typography.labelMedium,
                    color = IllusionTokens.textPrimary,
                    modifier = Modifier
                        .weight(1f)
                        .padding(start = 8.dp),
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
        }

        item(key = EditorRowType.HierarchyChrome.key("search")) {
            OutlinedTextField(
                value = query,
                onValueChange = { query = it },
                singleLine = true,
                placeholder = {
                    Text("Pesquisar", maxLines = 1, overflow = TextOverflow.Ellipsis)
                },
                leadingIcon = {
                    Icon(
                        IllusionIcons.search,
                        contentDescription = null,
                        modifier = Modifier.size(17.dp),
                    )
                },
                textStyle = androidx.compose.material3.MaterialTheme.typography.labelMedium,
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(horizontal = 10.dp, vertical = 2.dp)
                    .semantics { contentDescription = "Pesquisar TIC" },
            )
            HorizontalDividerColor()
        }

        if (flat.isEmpty()) {
            item(key = EditorRowType.HierarchyChrome.key("empty")) {
                val sceneEmpty = snap.hierarchy.isEmpty()
                EmptyState(
                    icon = IllusionIcons.hierarchy,
                    title = if (sceneEmpty) "Cena vazia" else "Sem resultados",
                    hint = if (sceneEmpty) "Toque em + para criar o primeiro TIC"
                    else "Ajuste a pesquisa",
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(horizontal = 12.dp, vertical = 16.dp),
                )
            }
        } else {
            items(flat, key = { EditorRowType.Tic.ticKey(it.node.handle) }) { row ->
                TicRow(
                    row = row,
                    selectedHandle = snap.selection,
                    hasChildren = row.node.children.isNotEmpty(),
                    collapsed = collapsed.value.contains(row.node.handle),
                    onToggleCollapse = {
                        collapsed.value =
                            if (collapsed.value.contains(row.node.handle)) {
                                collapsed.value - row.node.handle
                            } else {
                                collapsed.value + row.node.handle
                            }
                    },
                    onSelect = {
                        EditorClient.send("select", "handle" to it)
                    },
                    onToggleVisible = {
                        EditorClient.send(
                            "setTicVisible", "handle" to it, "visible" to null,
                        )
                    },
                    onAction = { actionTic = row.node },
                )
            }
        }
    }

    // as ações do TIC (renomear/duplicar/reparent à raiz/apagar)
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
                Column {
                    TextButton(onClick = {
                        EditorClient.send("duplicateTic", "handle" to tic.handle)
                        actionTic = null
                    }) { Text("Duplicar") }
                    if (hasParent(snap.hierarchy, tic.handle)) {
                        TextButton(onClick = {
                            // o reparent À RAIZ (o drop no vazio do editor C++)
                            EditorClient.send(
                                "reparentTic",
                                "handle" to tic.handle,
                                "parent" to 0L,
                            )
                            actionTic = null
                        }) { Text("Mover para a raiz") }
                    }
                    TextButton(onClick = {
                        confirmDelete = tic
                        actionTic = null
                    }) { Text("Apagar", color = IllusionTokens.danger) }
                }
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

    // o DIÁLOGO DE CRIAÇÃO — os presets do CATÁLOGO DA ENGINE (1.1.0)
    if (showPresets) {
        CreateTicDialog(
            presets = snap.catalogPresets,
            onDismiss = { showPresets = false },
        )
    }
}

// ---- a árvore achatada (a LazyColumn com a profundidade) ----------------

private data class FlatRow(val node: TicNode, val depth: Int)

private fun flattenTree(
    roots: List<TicNode>,
    query: String,
    collapsed: Set<Long>,
): List<FlatRow> {
    val out = ArrayList<FlatRow>()
    fun walk(list: List<TicNode>, depth: Int) {
        for (n in list) {
            // SEM pesquisa: a árvore inteira, os nós colapsados dobram os
            // filhos. COM pesquisa: só o que casa + os PAIS do achado (os
            // filhos do pai seguem abertos — o achado nunca fica escondido)
            val selfHit = query.isEmpty() || n.name.contains(query, true)
            val subHit = query.isNotEmpty() && anyDescendant(n, query)
            if (selfHit || subHit) {
                out.add(FlatRow(n, depth))
            }
            if (query.isEmpty()) {
                if (!collapsed.contains(n.handle)) walk(n.children, depth + 1)
            } else if (subHit) {
                walk(n.children, depth + 1)
            }
        }
    }
    walk(roots, 0)
    return out
}

private fun anyDescendant(n: TicNode, query: String): Boolean {
    for (c in n.children) {
        if (c.name.contains(query, ignoreCase = true) || anyDescendant(c, query)) {
            return true
        }
    }
    return false
}

private fun hasParent(roots: List<TicNode>, handle: Long): Boolean {
    // o reparent à raiz só faz sentido a quem TEM pai (a profundidade > 0)
    fun depthOf(list: List<TicNode>, depth: Int): Int {
        for (n in list) {
            if (n.handle == handle) return depth
            val d = depthOf(n.children, depth + 1)
            if (d >= 0) return d
        }
        return -1
    }
    return depthOf(roots, 0) > 0
}

/** Uma linha da árvore (achatada — a profundidade indenta). */
@Composable
private fun TicRow(
    row: FlatRow,
    selectedHandle: Long,
    hasChildren: Boolean,
    collapsed: Boolean,
    onToggleCollapse: () -> Unit,
    onSelect: (Long) -> Unit,
    onToggleVisible: (Long) -> Unit,
    onAction: (Long) -> Unit,
) {
    val tic = row.node
    val selected = tic.handle == selectedHandle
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
            .padding(start = (6 + row.depth * 14).dp, end = 4.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(4.dp),
    ) {
        // a seta do colapso (os filhos dobram; o nó sem filhos alinha)
        if (hasChildren) {
            Icon(
                IllusionIcons.chevronDown,
                contentDescription = if (collapsed) "expandir" else "colapsar",
                tint = IllusionTokens.textSecondary,
                modifier = Modifier
                    .size(26.dp)
                    .clip(CircleShape)
                    .clickableDep { onToggleCollapse() }
                    .padding(6.dp)
                    .graphicsLayer {
                        rotationZ = if (collapsed) -90f else 0f
                    },
            )
        } else {
            Box(Modifier.size(26.dp))
        }
        Icon(
            kindIcon(tic.kind),
            contentDescription = tic.kind,
            tint = if (selected) IllusionTokens.sapphireSoft
            else IllusionTokens.textSecondary,
            modifier = Modifier.size(16.dp),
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
            contentDescription = "visível",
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
}

/** O ícone por tipo de TIC (o espelho do hierIconFor do C++). */
@Composable
fun kindIcon(kind: String) = when (kind) {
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
