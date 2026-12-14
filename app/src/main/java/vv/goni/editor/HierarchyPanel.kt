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
import androidx.compose.foundation.gestures.detectDragGesturesAfterLongPress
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
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.boundsInRoot
import androidx.compose.ui.layout.onGloballyPositioned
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

    // 1.3.2 (AUDITORIA-TPS §0 · PARTE C) — A MULTI-SELEÇÃO (o conjunto
    // ≤16 da EditorState C++ · ui/EditorUi.cpp:1298): o toque no ÍCONE DE
    // TIPO alterna no conjunto (o MESMO gesto do C++); o chip «N ×» do
    // cabeçalho LIMPA (volta à seleção simples). Os handles mortos saem
    // por COMPACÇÃO (a vista derivada embaixo); a troca de cena recomeça
    // (o conjunto da cena velha não atravessa — o contrato do C++).
    val multi = remember { mutableStateOf(setOf<Long>()) }
    val allHandles = remember(snap.hierarchy) { collectHandles(snap.hierarchy) }
    val multiLive = multi.value.filterTo(LinkedHashSet()) { it in allHandles }

    // 1.3.2 — O REPARENT POR DRAG (a EditorUi.cpp:1222 do C++ com o
    // fantasma): o arrasto ARRANCA NA LONGA-PRENSÃO (não rouba o scroll);
    // o alvo LEGAL acende (descendente de si próprio não é); o drop no
    // VAZIO da lista é a RAIZ (o MESMO «Mover para a raiz»); o fora da
    // lista CANCELA (o release de nunca aplicar a meio gesto).
    var dragSrc by remember { mutableStateOf<Long?>(null) }
    // null = nenhum (fora da lista — CANCELA) · -1 = o VAZIO da lista (raiz)
    var dropTgt by remember { mutableStateOf<Long?>(null) }
    val rowRects = remember { java.util.HashMap<Long, androidx.compose.ui.geometry.Rect>() }
    var panelRect by remember {
        mutableStateOf(androidx.compose.ui.geometry.Rect(0f, 0f, 0f, 0f))
    }
    fun hitRow(rootX: Float, rootY: Float): Long? {
        var best: Long? = null
        var bestArea = Float.MAX_VALUE
        for ((h, r) in rowRects) {
            if (h !in allHandles) continue          // o rect de uma linha morta
            if (rootX >= r.left && rootX <= r.right && rootY >= r.top && rootY <= r.bottom) {
                val area = r.width * r.height
                if (area < bestArea) { best = h; bestArea = area }
            }
        }
        return best
    }
    fun dropAt(pos: androidx.compose.ui.geometry.Offset): Long? {
        if (dragSrc == null) return null
        val x = panelRect.left + pos.x
        val y = panelRect.top + pos.y
        val inside = x >= panelRect.left && x <= panelRect.right &&
            y >= panelRect.top && y <= panelRect.bottom
        if (!inside) return null          // FORA da lista CANCELA (o release não aplica)
        return hitRow(x, y) ?: -1L       // o VÃO da lista é a RAIZ (o drop no vazio)
    }
    fun dropLegal(src: Long, tgt: Long?): Boolean = when (tgt) {
        null -> false
        -1L -> hasParent(snap.hierarchy, src)   // o vazio só sobe QUEM tem pai
        src -> false
        else -> !isDescendantHandle(snap.hierarchy, ancestor = src, maybeChild = tgt)
    }
    fun applyDrop() {
        val src = dragSrc
        val tgt = dropTgt
        if (src == null || tgt == null || !dropLegal(src, tgt)) return
        EditorClient.send(
            "reparentTic",
            "handle" to src,
            "parent" to (if (tgt == -1L) 0L else tgt),   // 0 = a raiz (o drop no vazio)
        )
    }

    // Uma única área de scroll: mesmo numa gaveta baixa, a pesquisa e o +
    // não ocupam todo o espaço disponível para a árvore.
    LazyColumn(
        modifier
            .fillMaxSize()
            .onGloballyPositioned { panelRect = it.boundsInRoot() }
            .pointerInput(flat) {
                detectDragGesturesAfterLongPress(
                    onDragStart = { pos ->
                        val h = hitRow(panelRect.left + pos.x, panelRect.top + pos.y)
                        dragSrc = h
                        dropTgt = h
                    },
                    onDrag = { ch, _ -> dropTgt = dropAt(ch.position) },
                    onDragEnd = { applyDrop(); dragSrc = null; dropTgt = null },
                    onDragCancel = { dragSrc = null; dropTgt = null },
                )
            },
    ) {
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
                    // 1.3.5 (o print do dono 1.3.4: «HIERARQU / IA» com o chip
                    // «1 ×»): o título NÃO DOBRA — uma linha com reticências
                    // (o chip morre no fim da linha que sobrar; nunca empurra)
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
                // o chip da MULTI-SELEÇÃO («N ×» limpa — o MESMO do cabeçalho
                // C++); só nasce com ≥1 no conjunto VIVO (sem espaço, não
                // desenha — o contrato do hierChipSlot)
                if (multiLive.isNotEmpty()) {
                    Text(
                        "${multiLive.size} ×",
                        style = androidx.compose.material3.MaterialTheme.typography.labelMedium,
                        color = IllusionTokens.sapphire,
                        modifier = Modifier
                            .padding(horizontal = 8.dp)
                            .clip(androidx.compose.foundation.shape.RoundedCornerShape(8.dp))
                            .clickableDep { multi.value = emptySet() }
                            .padding(horizontal = 8.dp, vertical = 4.dp)
                            .semantics { contentDescription = "limpar a multi-seleção" },
                    )
                }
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
                    inMulti = row.node.handle in multiLive,
                    multiEmpty = multiLive.isEmpty(),
                    isDragSrc = dragSrc == row.node.handle,
                    isDropTarget = dropTgt == row.node.handle &&
                        dropLegal(dragSrc ?: row.node.handle, dropTgt),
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
                    onToggleMulti = {
                        // o ALTERNAR no conjunto (≤16 — o teto da EditorState
                        // C++); o conjunto VIVO é a vista derivada em cima
                        val h = row.node.handle
                        multi.value =
                            if (h in multi.value) multi.value - h
                            else if (multi.value.size < 16) multi.value + h
                            else multi.value   // o tete cheio recusa calado
                    },
                    onToggleVisible = {
                        EditorClient.send(
                            "setTicVisible", "handle" to it, "visible" to null,
                        )
                    },
                    onAction = { actionTic = row.node },
                    onReportBounds = { r -> rowRects[row.node.handle] = r },
                )
            }
        }
    }

    // as ações do TIC (renomear/duplicar/colar/reparent à raiz/apagar)
    actionTic?.let { tic ->
        EditorAlertDialog(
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
                    // 1.3.2 — o COLAR DO CLIPBOARD (o choice 11 do menu ≡ do
                    // C++): o duplicateTic ARMA o clipboard (o contrato do
                    // C++ — duplicar E armazenar); o pasteTic cola com undo.
                    // O botão DESLIGADO honesto quando não há nada (o eco
                    // «editor.clip» — nunca um botão fingido)
                    TextButton(
                        onClick = {
                            EditorClient.send("pasteTic")
                            actionTic = null
                        },
                        enabled = snap.editor.clip,
                    ) { Text(if (snap.editor.clip) "Colar TIC" else "Colar (clipboard vazio)") }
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
        EditorAlertDialog(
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
        EditorAlertDialog(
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

/** 1.3.2 — todos os handles VIVOS da árvore (a COMPACÇÃO da multi-seleção
 *  e a vista derivada do conjunto — o MESMO contrato da EditorState C++). */
private fun collectHandles(roots: List<TicNode>): Set<Long> {
    val out = HashSet<Long>()
    fun walk(list: List<TicNode>) {
        for (n in list) {
            out.add(n.handle)
            walk(n.children)
        }
    }
    walk(roots)
    return out
}

/** 1.3.2 — o maybeChild é descendente do ancestor? (a regra canReparentTo
 *  do C++: o drop NO PRÓPRIO FILHO recusa — o ciclo nunca se monta). */
private fun isDescendantHandle(
    roots: List<TicNode>,
    ancestor: Long,
    maybeChild: Long,
): Boolean {
    // DECLARADO ANTES do uso (as funções LOCAIS do Kotlin só são visíveis
    // a partir da linha da declaração — o under precisa do anyIn)
    fun anyIn(list: List<TicNode>): Boolean {
        for (n in list) {
            if (n.handle == maybeChild) return true
            if (anyIn(n.children)) return true
        }
        return false
    }
    fun under(list: List<TicNode>): Boolean {
        for (n in list) {
            if (n.handle == ancestor) {
                return anyIn(n.children)
            }
            if (under(n.children)) return true
        }
        return false
    }
    return under(roots)
}

/** Uma linha da árvore (achatada — a profundidade indenta).
 *  1.3.2 — os estados NOVOS: a MULTI (o conjunto conta como seleção — o
 *  MESMO ink da EditorState C++), a ORIGEM do drag (o tom premido) e o
 *  ALVO LEGAL (acende — o drop aplica no LARGAR, nunca a meio gesto).
 *  1.3.5 (o print do dono 1.3.4: «o toque só selecciona à 2.ª ou 3.ª
 *  vez») — O CONTRATO FASE UI C DO C++ (EditorUi.cpp:1286-1290: «o OLHO
 *  e o ⋮ só respondem na linha SELECIONADA; nas outras a zona é CORPO da
 *  linha — seleciona"): a 1.3.2 desenhou o OLHO/⋮ clicáveis em TODAS as
 *  linhas — o 1.º toque na zona abria o diálogo/trocava a visibilidade
 *  em vez de SELECIONAR (a causa provável da regresão). Agora: na linha
 *  NÃO seleccionada a zona inteira é corpo (o toque SELECIONA — o 1.º
 *  toque cumpre a regra do dono); na seleccionada os controlos existem.
 *  O NOME ganha reticências (o print: nomes cortados a UMA letra no painel
 *  de 160dp — o texto diz o que couber + «…», nunca um recorte seco). */
@Composable
private fun TicRow(
    row: FlatRow,
    selectedHandle: Long,
    inMulti: Boolean,
    multiEmpty: Boolean,
    isDragSrc: Boolean,
    isDropTarget: Boolean,
    hasChildren: Boolean,
    collapsed: Boolean,
    onToggleCollapse: () -> Unit,
    onSelect: (Long) -> Unit,
    onToggleMulti: () -> Unit,
    onToggleVisible: (Long) -> Unit,
    onAction: (Long) -> Unit,
    onReportBounds: (androidx.compose.ui.geometry.Rect) -> Unit,
) {
    val tic = row.node
    val selected = tic.handle == selectedHandle
    // o ink da linha (o MESMO da EditorState C++: a selecionada conta só
    // com o conjunto VAZIO; o membro do conjunto acende SEMPRE)
    val lit = (selected && multiEmpty) || inMulti
    // 1.3.5 — o FASE UI C do C++: os controlos de linha (OLHO/⋮) só existem
    // na SELECIONADA; nas outras as zonas são CORPO (toque = selecção)
    val controlsRow = selected
    Row(
        Modifier
            .fillMaxWidth()
            .height(IllusionDims.rowH)
            .onGloballyPositioned { onReportBounds(it.boundsInRoot()) }
            .background(
                when {
                    isDropTarget -> IllusionTokens.sapphire.copy(alpha = 0.24f)
                    lit -> IllusionTokens.sapphire.copy(alpha = 0.16f)
                    isDragSrc -> IllusionTokens.sapphire.copy(alpha = 0.08f)
                    else -> androidx.compose.ui.graphics.Color.Transparent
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
        // o ÍCONE DE TIPO é a ALAVANCA da MULTI-SELEÇÃO (o gesto do C++:
        // o toque na zona do ícone alterna no conjunto ≤16) — o alvo é a
        // zona de 40dp da casa, o desenho segue 20dp
        Box(
            Modifier
                .size(40.dp)
                .clickableDep { onToggleMulti() }
                .semantics { contentDescription = "alternar na multi-seleção" },
            contentAlignment = Alignment.Center,
        ) {
            Icon(
                kindIcon(tic.kind),
                contentDescription = tic.kind,
                tint = when {
                    lit -> IllusionTokens.sapphireSoft
                    isDropTarget -> IllusionTokens.sapphire
                    else -> IllusionTokens.textSecondary
                },
                modifier = Modifier.size(18.dp),
            )
        }
        Text(
            tic.name,
            style = androidx.compose.material3.MaterialTheme.typography.bodyMedium,
            color = when {
                lit || isDropTarget -> IllusionTokens.textPrimary
                else -> IllusionTokens.textPrimary.copy(alpha = 0.86f)
            },
            maxLines = 1,
            // 1.3.5 — as RETICÊNCIAS (o print do dono: nomes a UMA letra no
            // painel de 160dp): o texto mostra o que couber + «…» — o corte
            // seco MORRE; o nome COMPLETO vive na linha de acessibilidade
            overflow = TextOverflow.Ellipsis,
            modifier = Modifier
                .weight(1f)
                .semantics { contentDescription = tic.name },
        )
        // 1.3.5 — o FASE UI C (o print: o 1.º toque tinha de seleccionar):
        // o OLHO e o ⋮ EXISTEM só na linha SELECIONADA (EditorUi.cpp:1286
        // «o OLHO e o ⋮ só respondem na linha SELECIONADA; nas outras a zona
        // é corpo da linha — seleciona»); nas outras, o ESPAÇO volta ao
        // NOME (o painel estreito do C33 ganha a largura TODA — os nomes
        // deixam de cair a uma letra)
        if (controlsRow) {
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
    "world", "light" -> IllusionIcons.light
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
