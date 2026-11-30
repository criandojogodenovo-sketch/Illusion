package vv.goni.editor

// ILLUSION 1.0.0 (STAGE 1) — O BROWSER DE ASSETS (A PRIORIDADE MÁXIMA).
//
// Um gestor de assets DE ENGINE (não um file picker Android):
//   · NAVEGAÇÃO por árvore do PROJETO (as pastas canónicas: scenes/meshes/
//     textures/audio/thumbs/source/extracted/assets) + breadcrumb;
//   · LISTA e GRELHA com miniaturas (as thumbs da engine — ThumbIndex por
//     blob; o placeholder é o glifo do tipo quando não há);
//   · PESQUISA, FILTRO por tipo e ORDENAÇÃO (nome/tamanho/data);
//   · METADADOS por ficheiro (tamanho em bytes REAL do storage; a data é
//     «—» quando o SAF não expõe — o desconhecido honesto da casa);
//   · OPERAÇÕES REAIS pela bridge (o MESMO ProjectStorage do editor C++):
//     criar pasta, renomear, mover, copiar, apagar COM CONFIRMAÇÃO —
//     cada falha vem com a CAUSA (nunca um sucesso fingido);
//   · IMPORTAR pelo seletor Android (SAF), com o job de import da engine;
//   · os ESTADOS de carregamento/erro/vazio de cada operação.
//
// O scoped storage é respeitado POR CONSTRUÇÃO: tudo passa pelo
// ProjectStorage da engine (SAF no device) — a UI nunca toca no disco.

import android.content.Context
import android.content.ContextWrapper
import android.graphics.BitmapFactory
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.grid.GridCells
import androidx.compose.foundation.lazy.grid.LazyVerticalGrid
import androidx.compose.foundation.lazy.grid.items
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items as listItems
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.rememberScrollState
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.foundation.clickable as clickableDep
import vv.goni.VvActivity

private enum class ViewMode { LIST, GRID }
private enum class SortMode { NAME, SIZE, KIND }

private tailrec fun Context.editorActivity(): VvActivity? = when (this) {
    is VvActivity -> this
    is ContextWrapper -> baseContext?.takeUnless { it === this }?.editorActivity()
    else -> null
}

/** O painel de ASSETS (a folha de baixo). */
@Composable
internal fun AssetsPanel(
    snap: EditorSnapshot,
    modifier: Modifier = Modifier,
    onChooseScript: (String) -> Unit,
    onOpenScript: (String) -> Unit,
) {
    val context = LocalContext.current
    var dir by remember { mutableStateOf("") } // relativo à pasta do projeto
    var entries by remember { mutableStateOf<List<FsEntry>?>(null) }
    var loading by remember { mutableStateOf(true) }
    var error by remember { mutableStateOf<String?>(null) }
    var viewMode by remember { mutableStateOf(ViewMode.GRID) }
    var sortMode by remember { mutableStateOf(SortMode.NAME) }
    var query by remember { mutableStateOf("") }
    var typeFilter by remember { mutableStateOf<String?>(null) }

    var actionEntry by remember { mutableStateOf<FsEntry?>(null) }
    var confirmDelete by remember { mutableStateOf<FsEntry?>(null) }
    var renameEntry by remember { mutableStateOf<FsEntry?>(null) }
    var renameText by remember { mutableStateOf("") }
    var moveEntry by remember { mutableStateOf<FsEntry?>(null) }
    var moveText by remember { mutableStateOf("") }
    var copyEntry by remember { mutableStateOf<FsEntry?>(null) }
    var copyText by remember { mutableStateOf("") }
    var mkdirOpen by remember { mutableStateOf(false) }
    var mkdirText by remember { mutableStateOf("") }
    var importPicking by remember { mutableStateOf(false) }
    var importError by remember { mutableStateOf<String?>(null) }
    var importFile by remember { mutableStateOf<Pair<String, String>?>(null) }
    val importBusy = importPicking || importFile != null || snap.importState.active

    var revision by remember { mutableStateOf(0) }
    var rootDirs by remember { mutableStateOf<List<FsEntry>>(emptyList()) }

    LaunchedEffect(dir, revision) {
        loading = true
        error = null
        entries = null
        val r = EditorClient.listProject(context, "Assets", dir)
        loading = false
        if (r.ok) {
            entries = r.entries
        }
        if (dir.isEmpty()) rootDirs = entries.orEmpty().filter { it.isDir }.distinctBy { it.rel }
        if (!r.ok) error = "Não foi possível abrir esta pasta do projeto."
    }

    fun refresh() { revision++ }

    fun pickImport() {
        if (importBusy) return
        val activity = context.editorActivity()
        if (activity == null) {
            importError = "Não foi possível abrir o seletor de ficheiros."
            return
        }
        importError = null
        importPicking = true
        activity.pickProjectImport { path, name, failure ->
            importPicking = false
            when {
                failure != null -> importError = failure
                path != null && name != null -> importFile = path to name
                else -> Unit // o utilizador cancelou o seletor
            }
        }
    }

    LaunchedEffect(importFile) {
        val (path, name) = importFile ?: return@LaunchedEffect
        val result = EditorClient.requestFs("fsImport", "src" to path, "name" to name)
        // Áudio pode terminar antes deste ACK. Para jobs em curso, voltamos
        // a listar quando o motor reporta que o trabalho deixou de estar ativo.
        if (result.ok) refresh()
        else importError = "Não foi possível iniciar a importação. Verifique o formato e tente novamente."
        importFile = null
    }
    var wasImporting by remember { mutableStateOf(false) }
    LaunchedEffect(snap.importState.active) {
        if (wasImporting && !snap.importState.active) refresh()
        wasImporting = snap.importState.active
    }

    Column(modifier) {
        // ---- o cabeçalho: breadcrumb + ações (o estilo FORTE da 1.2.0 —
        // a barra de acento partilhada com o Inspector/Hierarquia) -------
        Row(
            Modifier
                .fillMaxWidth()
                .height(40.dp)
                .background(IllusionTokens.panelAlt)
                .padding(horizontal = 4.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Box(
                Modifier
                    .padding(start = 8.dp)
                    .size(width = 3.dp, height = 16.dp)
                    .clip(androidx.compose.foundation.shape.RoundedCornerShape(2.dp))
                    .background(IllusionTokens.sapphire),
            )
            // o breadcrumb (as pastas do caminho atual)
            Row(
                Modifier
                    .weight(1f)
                    .padding(start = 8.dp)
                    .horizontalScroll(rememberScrollState()),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Breadcrumb(dir) { dir = it }
            }
            IconButton(
                onClick = { pickImport() },
                enabled = !importBusy,
                modifier = Modifier.size(34.dp),
            ) {
                Icon(
                    IllusionIcons.importIcon,
                    contentDescription = "importar",
                    tint = IllusionTokens.sapphire,
                )
            }
            IconButton(
                onClick = { onChooseScript(dir) },
                modifier = Modifier.size(34.dp),
            ) {
                Icon(IllusionIcons.script, "Elegen Script", tint = IllusionTokens.sapphire)
            }
            IconButton(
                onClick = { mkdirOpen = true },
                modifier = Modifier.size(34.dp),
            ) {
                Icon(
                    IllusionIcons.folder,
                    contentDescription = "criar pasta",
                    tint = IllusionTokens.sapphire,
                )
            }
            IconButton(
                onClick = {
                    viewMode =
                        if (viewMode == ViewMode.GRID) ViewMode.LIST else ViewMode.GRID
                },
                modifier = Modifier.size(34.dp),
            ) {
                Icon(
                    if (viewMode == ViewMode.GRID) IllusionIcons.listView
                    else IllusionIcons.gridView,
                    contentDescription = "vista",
                )
            }
            IconButton(
                onClick = {
                    sortMode = when (sortMode) {
                        SortMode.NAME -> SortMode.SIZE
                        SortMode.SIZE -> SortMode.KIND
                        SortMode.KIND -> SortMode.NAME
                    }
                },
                modifier = Modifier.size(34.dp),
            ) {
                Icon(IllusionIcons.sort, contentDescription = "ordenar")
            }
        }

        // ---- a pesquisa + o filtro --------------------------------------
        Row(
            Modifier
                .fillMaxWidth()
                .padding(horizontal = 10.dp, vertical = 2.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            OutlinedTextField(
                value = query,
                onValueChange = { query = it },
                singleLine = true,
                label = { Text("pesquisar") },
                textStyle = androidx.compose.material3.MaterialTheme.typography.labelMedium,
                leadingIcon = {
                    Icon(
                        IllusionIcons.search,
                        contentDescription = null,
                        modifier = Modifier.size(18.dp),
                    )
                },
                modifier = Modifier.weight(1f),
            )
            // o filtro por tipo (cicla: tudo → malhas → texturas → cenas)
            Box(
                Modifier
                    .size(36.dp)
                    .clip(CircleShape)
                    .clickableDep {
                        typeFilter = when (typeFilter) {
                            null -> "mesh"
                            "mesh" -> "texture"
                            "texture" -> "scene"
                            "scene" -> "audio"
                            "audio" -> null
                            else -> null
                        }
                    },
                contentAlignment = Alignment.Center,
            ) {
                Text(
                    typeFilter ?: "tudo",
                    style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                    color = if (typeFilter != null) IllusionTokens.sapphire
                    else IllusionTokens.textSecondary,
                )
            }
        }

        HorizontalDividerColor()
        if (importFile != null || snap.importState.active) {
            val progress = snap.importState
            val percent = if (progress.bytesTotal > 0) {
                " ${(100.0 * progress.bytesDone / progress.bytesTotal).toInt().coerceIn(0, 100)}%"
            } else ""
            Text("A importar…$percent", modifier = Modifier.padding(horizontal = 8.dp))
        }
        importError?.let { message ->
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(message, Modifier.weight(1f).padding(horizontal = 8.dp))
                TextButton(onClick = { pickImport() }, enabled = !importBusy) { Text("Tentar de novo") }
                TextButton(onClick = { importError = null }) { Text("Fechar") }
            }
        }

        // ---- o conteúdo: a ÁRVORE de pastas (nos ecrãs com espaço) +
        // o loading/erro/vazio/lista de sempre --------------------------------
        androidx.compose.foundation.layout.BoxWithConstraints(
            Modifier.weight(1f).fillMaxWidth(),
        ) {
            if (maxWidth >= 560.dp) {
                Row(Modifier.fillMaxSize()) {
                    FolderTree(
                        rootDirs = rootDirs,
                        currentDirs = entries?.filter { it.isDir } ?: emptyList(),
                        dir = dir,
                        onNavigate = { dir = it },
                        modifier = Modifier
                            .width(158.dp)
                            .fillMaxHeight(),
                    )
                    Box(
                        Modifier
                            .width(1.dp)
                            .fillMaxHeight()
                            .background(IllusionTokens.border),
                    )
                    Box(Modifier.weight(1f)) {
                        AssetsContent(
                            loading = loading,
                            entries = entries,
                            error = error,
                            query = query,
                            typeFilter = typeFilter,
                            sortMode = sortMode,
                            viewMode = viewMode,
                            dir = dir,
                            onRetry = { refresh() },
                            onDir = { newDir -> dir = newDir },
                            onAction = { e -> actionEntry = e },
                        )
                    }
                }
            } else {
                AssetsContent(
                    loading = loading,
                    entries = entries,
                    error = error,
                    query = query,
                    typeFilter = typeFilter,
                    sortMode = sortMode,
                    viewMode = viewMode,
                    dir = dir,
                    onRetry = { refresh() },
                    onDir = { newDir -> dir = newDir },
                    onAction = { e -> actionEntry = e },
                )
            }
        }
    }

    // ---- os DIÁLOGOS das operações ---------------------------------------

    // as ações (renomear/mover/copiar/apagar/metadata)
    actionEntry?.let { e ->
        EditorAlertDialog(
            onDismissRequest = { actionEntry = null },
            containerColor = IllusionTokens.elevated,
            title = { Text(e.name) },
            text = {
                Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
                    Text(
                        "tipo: ${kindLabel(e.kind)}",
                        style = androidx.compose.material3.MaterialTheme.typography.bodySmall,
                    )
                    if (e.mtime >= 0) {
                        Text(
                            "modificado: ${formatDate(e.mtime)}",
                            style = androidx.compose.material3.MaterialTheme.typography.bodySmall,
                            color = IllusionTokens.textSecondary,
                        )
                    }
                    Text(
                        "caminho: ${e.rel}",
                        style = androidx.compose.material3.MaterialTheme.typography.bodySmall,
                    )
                    Text(
                        "tamanho: " + if (e.bytes >= 0) formatBytes(e.bytes) else "—",
                        style = androidx.compose.material3.MaterialTheme.typography.bodySmall,
                    )
                }
            },
            confirmButton = {
                Row {
                    if (e.kind == "script") {
                        TextButton(onClick = { actionEntry = null; onOpenScript(e.rel) }) {
                            Text("Abrir")
                        }
                    }
                    TextButton(onClick = {
                        renameEntry = e; renameText = e.name; actionEntry = null
                    }) { Text("Renomear") }
                    TextButton(onClick = {
                        moveEntry = e; moveText = e.rel; actionEntry = null
                    }) { Text("Mover") }
                    TextButton(onClick = {
                        copyEntry = e; copyText = e.rel; actionEntry = null
                    }) { Text("Copiar") }
                    TextButton(onClick = {
                        confirmDelete = e; actionEntry = null
                    }) { Text("Apagar", color = IllusionTokens.danger) }
                }
            },
            dismissButton = {
                TextButton(onClick = { actionEntry = null }) { Text("Fechar") }
            },
        )
    }

    // renomear (o mesmo destino + o nome novo)
    renameEntry?.let { e ->
        TextInputDialog(
            title = "Renomear",
            initial = renameText,
            label = "novo nome",
            onDismiss = { renameEntry = null },
        ) { newName ->
            if (newName.isNotBlank()) {
                val parent = e.rel.substringBeforeLast('/', "")
                val to = if (parent.isEmpty()) newName else "$parent/$newName"
                EditorClient.sendFs("fsRename", "from" to e.rel, "to" to to)
            }
            renameEntry = null
            refresh()
        }
    }

    // mover (o caminho relativo COMPLETO do destino)
    moveEntry?.let { e ->
        TextInputDialog(
            title = "Mover para",
            initial = moveText,
            label = "caminho relativo do destino",
            onDismiss = { moveEntry = null },
        ) { to ->
            if (to.isNotBlank()) {
                EditorClient.sendFs("fsMove", "from" to e.rel, "to" to to.trim())
            }
            moveEntry = null
            refresh()
        }
    }

    // copiar (o caminho relativo COMPLETO do destino)
    copyEntry?.let { e ->
        TextInputDialog(
            title = "Copiar para",
            initial = copyText,
            label = "caminho relativo do destino",
            onDismiss = { copyEntry = null },
        ) { to ->
            if (to.isNotBlank()) {
                EditorClient.sendFs("fsCopy", "from" to e.rel, "to" to to.trim())
            }
            copyEntry = null
            refresh()
        }
    }

    // apagar COM CONFIRMAÇÃO
    confirmDelete?.let { e ->
        EditorAlertDialog(
            onDismissRequest = { confirmDelete = null },
            containerColor = IllusionTokens.elevated,
            title = { Text("Apagar «${e.name}»?") },
            text = { Text("O ficheiro sai do projeto — não há desfazer.") },
            confirmButton = {
                TextButton(onClick = {
                    EditorClient.sendFs("fsDelete", "rel" to e.rel)
                    confirmDelete = null
                    refresh()
                }) { Text("Apagar", color = IllusionTokens.danger) }
            },
            dismissButton = {
                TextButton(onClick = { confirmDelete = null }) { Text("Cancelar") }
            },
        )
    }

    // criar pasta
    if (mkdirOpen) {
        TextInputDialog(
            title = "Criar pasta",
            initial = "",
            label = "nome da pasta",
            onDismiss = { mkdirOpen = false },
        ) { name ->
            if (name.isNotBlank()) {
                val rel = if (dir.isEmpty()) name.trim() else "$dir/${name.trim()}"
                EditorClient.sendFs("fsMkdir", "dir" to rel)
            }
            mkdirOpen = false
            refresh()
        }
    }
}

// ---- helpers -------------------------------------------------------------

private fun filtered(
    entries: List<FsEntry>?,
    query: String,
    typeFilter: String?,
    sort: SortMode,
): List<FsEntry> {
    val list = entries.orEmpty().distinctBy { it.rel }.filter { e ->
        (query.isEmpty() || e.name.contains(query, ignoreCase = true)) &&
            (typeFilter == null || e.kind == typeFilter || e.isDir)
    }
    return when (sort) {
        SortMode.NAME -> list.sortedWith(
            compareByDescending<FsEntry> { it.isDir }.thenBy { it.name.lowercase() },
        )
        SortMode.SIZE -> list.sortedWith(
            compareByDescending<FsEntry> { it.isDir }.thenByDescending { it.bytes },
        )
        SortMode.KIND -> list.sortedWith(
            compareByDescending<FsEntry> { it.isDir }.thenBy { it.kind }.thenBy {
                it.name.lowercase()
            },
        )
    }
}

private fun kindLabel(kind: String) = when (kind) {
    "folder" -> "pasta"
    "scene" -> "cena (.goni)"
    "mesh" -> "malha (.gmesh)"
    "mesh-src" -> "malha fonte (obj/gltf)"
    "texture" -> "textura (.gtex)"
    "image" -> "imagem"
    "audio" -> "áudio (.gi)"
    "audio-src" -> "áudio fonte"
    "script" -> "script (Elegen Script)"
    "archive" -> "arquivo (zip)"
    "data" -> "dados (json)"
    else -> "ficheiro"
}

private fun formatDate(epoch: Double): String {
    if (epoch <= 0) return "—"
    val sdf = java.text.SimpleDateFormat("yyyy-MM-dd HH:mm", java.util.Locale.ROOT)
    return sdf.format(java.util.Date((epoch * 1000).toLong()))
}

private fun formatBytes(b: Long): String = when {
    b >= 1024 * 1024 -> "%.1f MB".format(b / (1024.0 * 1024.0))
    b >= 1024 -> "%.1f KB".format(b / 1024.0)
    else -> "$b B"
}


/** o CONTEÚDO do browser (loading/erro/vazio/grelha/lista) — extraído para
 *  viver AO LADO da árvore de pastas nos ecrãs largos (a 1.1.0). */
@Composable
private fun AssetsContent(
    loading: Boolean,
    entries: List<FsEntry>?,
    error: String?,
    query: String,
    typeFilter: String?,
    sortMode: SortMode,
    viewMode: ViewMode,
    dir: String,
    onRetry: () -> Unit,
    onDir: (String) -> Unit,
    onAction: (FsEntry) -> Unit,
) {
    Column(Modifier.fillMaxSize()) {
        when {
            loading && entries == null -> {
                EmptyState(
                    icon = IllusionIcons.assets,
                    title = "a carregar…",
                    hint = dir.ifEmpty { "raiz do projeto" },
                    modifier = Modifier.weight(1f).fillMaxWidth(),
                )
            }
            error != null -> {
                Box(Modifier.weight(1f).fillMaxWidth(), contentAlignment = Alignment.Center) {
                    Column(
                        horizontalAlignment = Alignment.CenterHorizontally,
                        verticalArrangement = Arrangement.spacedBy(6.dp),
                    ) {
                        Text(
                            error,
                            color = IllusionTokens.danger,
                            style = androidx.compose.material3.MaterialTheme.typography.bodySmall,
                        )
                        TextButton(onClick = { onRetry() }) { Text("tentar de novo") }
                    }
                }
            }
            filtered(entries, query, typeFilter, sortMode).isEmpty() -> {
                val emptyFolder = query.isEmpty() && typeFilter == null
                EmptyState(
                    icon = IllusionIcons.folder,
                    title = if (emptyFolder) {
                        "pasta vazia"
                    } else {
                        "sem resultados"
                    },
                    hint = if (emptyFolder) {
                        "Importe um ficheiro ou crie uma pasta"
                    } else {
                        "Ajuste a pesquisa ou o filtro"
                    },
                    modifier = Modifier.weight(1f).fillMaxWidth(),
                )
                if (emptyFolder) {
                    TextButton(onClick = onRetry, modifier = Modifier.align(Alignment.CenterHorizontally)) {
                        Text("Tentar de novo")
                    }
                }
            }
            viewMode == ViewMode.GRID -> {
                LazyVerticalGrid(
                    columns = GridCells.Adaptive(IllusionDims.thumbSize + 16.dp),
                    modifier = Modifier.weight(1f),
                    contentPadding = androidx.compose.foundation.layout.PaddingValues(8.dp),
                ) {
                    items(filtered(entries, query, typeFilter, sortMode),
                        key = { EditorRowType.Asset.key(it.rel) }) { e ->
                        AssetGridCell(e, onDir, onAction)
                    }
                }
            }
            else -> {
                LazyColumn(Modifier.weight(1f)) {
                    listItems(filtered(entries, query, typeFilter, sortMode),
                        key = { EditorRowType.Asset.key(it.rel) }) { e ->
                        AssetListRow(e, onDir, onAction)
                    }
                }
            }
        }
    }
}

/** a ÁRVORE de pastas (a raiz canónica + os filhos da pasta atual — o
 *  dado REAL do storage; as pastas ausentes NÃO aparecem: honesto). */
@Composable
private fun FolderTree(
    rootDirs: List<FsEntry>,
    currentDirs: List<FsEntry>,
    dir: String,
    onNavigate: (String) -> Unit,
    modifier: Modifier = Modifier,
) {
    Column(
        modifier
            .background(IllusionTokens.panelAlt)
            .verticalScroll(rememberScrollState())
            .padding(vertical = 4.dp),
    ) {
        TreeRow(
            label = "Projeto",
            depth = 0,
            selected = dir.isEmpty(),
            onClick = { onNavigate("") },
        )
        rootDirs.forEach { d ->
            TreeRow(
                label = d.name,
                depth = 1,
                selected = dir == d.rel,
                onClick = { onNavigate(d.rel) },
            )
            if (dir == d.rel) {
                currentDirs.forEach { sub ->
                    TreeRow(
                        label = sub.name,
                        depth = 2,
                        selected = false,
                        onClick = { onNavigate(sub.rel) },
                    )
                }
            }
        }
    }
}

@Composable
private fun TreeRow(
    label: String,
    depth: Int,
    selected: Boolean,
    onClick: () -> Unit,
) {
    Row(
        Modifier
            .fillMaxWidth()
            .height(30.dp)
            .background(
                if (selected) IllusionTokens.sapphire.copy(alpha = 0.16f)
                else androidx.compose.ui.graphics.Color.Transparent,
            )
            .clickable(onClick = onClick)
            .padding(start = (8 + depth * 12).dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(6.dp),
    ) {
        Icon(
            IllusionIcons.folder,
            contentDescription = null,
            tint = if (selected) IllusionTokens.sapphireSoft
            else IllusionTokens.textSecondary,
            modifier = Modifier.size(14.dp),
        )
        Text(
            label,
            style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
            color = if (selected) IllusionTokens.textPrimary
            else IllusionTokens.textSecondary,
            maxLines = 1,
        )
    }
}

/** O breadcrumb clicável («raiz / meshes / …»). */
@Composable
private fun Breadcrumb(dir: String, onNavigate: (String) -> Unit) {
    val parts = if (dir.isEmpty()) emptyList() else dir.split('/')
    Text(
        "projeto",
        style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
        color = IllusionTokens.sapphire,
        modifier = Modifier
            .clip(CircleShape)
            .clickableDep { onNavigate("") }
            .padding(horizontal = 6.dp, vertical = 3.dp),
    )
    parts.forEachIndexed { i, part ->
        Text(
            "/",
            style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
            color = IllusionTokens.textDisabled,
        )
        val target = parts.subList(0, i + 1).joinToString("/")
        Text(
            part,
            style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
            color = if (i == parts.lastIndex) IllusionTokens.textPrimary
            else IllusionTokens.sapphireSoft,
            modifier = Modifier
                .clip(CircleShape)
                .clickableDep { onNavigate(target) }
                .padding(horizontal = 6.dp, vertical = 3.dp),
        )
    }
}

/** A célula da GRELHA (a miniatura da engine + o nome). */
@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun AssetGridCell(entry: FsEntry, onOpenDir: (String) -> Unit, onAction: (FsEntry) -> Unit) {
    Column(
        Modifier
            .padding(4.dp)
            .width(IllusionDims.thumbSize)
            .clip(androidx.compose.foundation.shape.RoundedCornerShape(8.dp))
            .combinedClickable(
                onClick = { if (entry.isDir) onOpenDir(entry.rel) else onAction(entry) },
                onLongClick = if (entry.isDir) ({ onAction(entry) }) else null,
                onLongClickLabel = "Ações da pasta",
            )
            .padding(4.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        ThumbOrIcon(entry, Modifier.size(IllusionDims.thumbSize), iconSize = 36.dp)
        Text(
            entry.name,
            style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
            color = IllusionTokens.textPrimary,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
            modifier = Modifier.padding(top = 4.dp),
        )
    }
}

/** A linha da LISTA (ícone/miniatura + nome + tamanho + tipo). */
@Composable
private fun AssetListRow(
    entry: FsEntry,
    onOpenDir: (String) -> Unit,
    onAction: (FsEntry) -> Unit,
) {
    Row(
        Modifier
            .fillMaxWidth()
            .height(46.dp)
            .clickableDep {
                if (entry.isDir) onOpenDir(entry.rel) else onAction(entry)
            }
            .padding(horizontal = 12.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(10.dp),
    ) {
        if (entry.isDir) {
            Icon(
                IllusionIcons.folder,
                contentDescription = "pasta",
                tint = IllusionTokens.sapphireSoft,
                modifier = Modifier.size(22.dp),
            )
        } else {
            ThumbOrIcon(entry, Modifier.size(30.dp), iconSize = 18.dp)
        }
        Column(Modifier.weight(1f)) {
            Text(
                entry.name,
                style = androidx.compose.material3.MaterialTheme.typography.bodyMedium,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
            Text(
                "${kindLabel(entry.kind)}" +
                    if (entry.bytes >= 0) " · ${formatBytes(entry.bytes)}" else "",
                style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                color = IllusionTokens.textSecondary,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
        }
        Icon(
            IllusionIcons.chevronRight,
            contentDescription = "abrir",
            tint = IllusionTokens.textDisabled,
            modifier = Modifier.size(18.dp),
        )
    }
}

/** A miniatura REAL (blob da engine) ou o glifo do tipo (o placeholder). */
@Composable
private fun ThumbOrIcon(
    entry: FsEntry,
    modifier: Modifier = Modifier,
    iconSize: androidx.compose.ui.unit.Dp = 30.dp,
) {
    if (!entry.isDir && (entry.kind == "mesh" || entry.kind == "image" ||
            entry.kind == "texture")
    ) {
        val bytes = EditorClient.thumb(entry.rel)
        val bmp: ImageBitmap? = remember(bytes) {
            bytes?.let {
                BitmapFactory.decodeByteArray(it, 0, it.size)?.asImageBitmap()
            }
        }
        if (bmp != null) {
            Image(
                bitmap = bmp,
                contentDescription = entry.name,
                contentScale = ContentScale.Crop,
                modifier = modifier.clip(
                    androidx.compose.foundation.shape.RoundedCornerShape(8.dp),
                ),
            )
            return
        }
    }
    Box(
        modifier
            .clip(androidx.compose.foundation.shape.RoundedCornerShape(8.dp))
            .background(IllusionTokens.element),
        contentAlignment = Alignment.Center,
    ) {
        Icon(
            kindIconOf(entry),
            contentDescription = entry.kind,
            tint = IllusionTokens.textSecondary,
            modifier = Modifier.size(iconSize),
        )
    }
}

private fun kindIconOf(e: FsEntry) = when (e.kind) {
    "folder" -> IllusionIcons.folder
    "scene" -> IllusionIcons.sceneIcon
    "mesh" -> IllusionIcons.mesh
    "mesh-src" -> IllusionIcons.mesh
    "texture" -> IllusionIcons.texture
    "image" -> IllusionIcons.texture
    "audio" -> IllusionIcons.audio
    "audio-src" -> IllusionIcons.audio
    "script" -> IllusionIcons.script
    "archive" -> IllusionIcons.file
    else -> IllusionIcons.file
}

/** Um diálogo de entrada de texto (os fluxos de renomear/mover/copiar/mkdir). */
@Composable
private fun TextInputDialog(
    title: String,
    initial: String,
    label: String,
    onDismiss: () -> Unit,
    onConfirm: (String) -> Unit,
) {
    var text by remember { mutableStateOf(initial) }
    EditorAlertDialog(
        onDismissRequest = onDismiss,
        containerColor = IllusionTokens.elevated,
        title = { Text(title) },
        text = {
            OutlinedTextField(
                value = text,
                onValueChange = { text = it },
                singleLine = true,
                label = { Text(label) },
            )
        },
        confirmButton = {
            TextButton(onClick = { onConfirm(text) }) { Text("OK") }
        },
        dismissButton = {
            TextButton(onClick = onDismiss) { Text("Cancelar") }
        },
    )
}
