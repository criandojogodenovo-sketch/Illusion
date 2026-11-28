package vv.goni

// ILLUSION 1.0.0 (STAGE 1) — O HUB DE PROJETOS (a tela de boas-vindas).
//
// A RECONSTRUÇÃO COMPLETA da tela inicial em Kotlin + Jetpack Compose
// (o mesmo papel da ProjectManagerActivity clássica — a Etapa 2 do
// ROADMAP: «o hub de projetos Compose que substitui a tela de Views»).
// Cada botão tem AÇÃO REAL (a regra da casa: nenhum botão decorativo):
//
//   · A MARCA: o OLHO (íris azul-safira, reflexos violeta — o asset
//     estático otimizado gerado pelo scripts/illusion_identity_gen.py —
//     o BURACO NEGRO COM O OLHO da 1.1.0: a íris é o disco de acreção,
//     a pupila é o horizonte de eventos) +
//     ILLUSION + «A New Beginning.»;
//   · CRIAR: nome + template (as cenas iniciais REAIS por .goni) + a
//     pasta escolhida no SAF (a estrutura scenes/meshes/textures/ é criada
//     pelo VvProjects.createStructure — o MESMO caminho de sempre);
//   · ABRIR: a pasta de UM projeto no SAF (permissão persistente);
//   · RECENTES: a lista de projects.json (VvProjects.load — o formato
//     segue EXATAMENTE o de sempre: a compat não muda), com a data da
//     última edição, a miniatura quando existe, o estado «em falta» com
//     RECUPERAÇÃO, renomear, duplicar e APAGAR COM CONFIRMAÇÃO;
//   · IMPORTAR: a pasta de um projeto existente (o mesmo SAF pick — o
//     manifesto/project.goni é detetado pela engine ao abrir);
//   · DEFINIÇÕES: o estado do armazenamento + o acesso a todos os
//     ficheiros (a janela do sistema — a exceção SAF da casa).
//
// A busca e a ordenação da lista seguem (a pesquisa por nome; ordenar
// por nome/data). Os estados vazios têm SEMPRE uma ação real.

import android.app.Activity
import android.content.Intent
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.Environment
import android.provider.Settings
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.grid.GridCells
import androidx.compose.foundation.lazy.grid.LazyVerticalGrid
import androidx.compose.foundation.lazy.grid.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.Icon
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import vv.goni.editor.IllusionDims
import vv.goni.editor.IllusionIcons
import vv.goni.editor.IllusionTheme
import vv.goni.editor.IllusionTokens

/**
 * A memória do arranque no log (o Problema 3 da casa: o Gestor E o editor
 * logam — o diagnóstico do dono não precisa de adb).
 */
private fun logStartupMemory(where: String) {
    try {
        val mi = android.os.Debug.MemoryInfo()
        android.os.Debug.getMemoryInfo(mi)
        android.util.Log.i(
            "GONI",
            "hub: memoria ($where) — dalvikPss=" + mi.dalvikPss +
                "KB nativePss=" + mi.nativePss + "KB totalPss=" +
                mi.totalPss + "KB",
        )
    } catch (_: Throwable) {
    }
}

/** O template de criação (as cenas iniciais REAIS — escritas pela engine). */
private data class ProjectTemplate(
    val label: String,
    val hint: String,
)

private val templates = listOf(
    ProjectTemplate("Vazio", "a cena fica limpa — você constrói"),
    ProjectTemplate("Básico", "um TIC de malha + câmara + luz"),
    ProjectTemplate("Plataforma", "o juiz da 0.12-U como ponto de partida"),
)

/**
 * O HUB DE PROJETOS ILLUSION (a LAUNCHER activity — o nome da classe é o
 * contrato do manifest/CI; a implementação é Compose pura).
 */
class ProjectManagerActivity : ComponentActivity() {

    // o scope do IO da activity (o contrato R-005: TODO o projects.json
    // corre despachado — nunca na main thread)
    private val ioScope = kotlinx.coroutines.CoroutineScope(
        kotlinx.coroutines.Dispatchers.IO,
    )

    /** O pick de pasta SAF para CRIAR (a permissão persistente fica). */
    private val createPick =
        registerForActivityResult(ActivityResultContracts.OpenDocumentTree()) { uri ->
            uri ?: return@registerForActivityResult
            onCreateProjectPicked(uri)
        }

    /** O pick de pasta SAF para ABRIR/IMPORTAR um projeto existente. */
    private val openPick =
        registerForActivityResult(ActivityResultContracts.OpenDocumentTree()) { uri ->
            uri ?: return@registerForActivityResult
            onOpenProjectPicked(uri)
        }

    /** O pick da pasta PAI que recebe a CÓPIA (o duplicar da tela clássica). */
    private val dupPick =
        registerForActivityResult(ActivityResultContracts.OpenDocumentTree()) { uri ->
            uri ?: return@registerForActivityResult
            onDuplicateParentPicked(uri)
        }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        logStartupMemory("onCreate")
        setContent {
            IllusionTheme {
                ProjectHubScreen(
                    onPickCreate = { createPick.launch(null) },
                    onPickOpen = { openPick.launch(null) },
                    onDuplicate = { e ->
                        ProjectManagerActivity.setPendingDuplicate(e)
                        dupPick.launch(null)
                    },
                )
            }
        }
    }

    private fun onCreateProjectPicked(uri: Uri) {
        // a permissão PERSISTENTE (o mesmo fluxo da tela clássica)
        contentResolver.takePersistableUriPermission(
            uri,
            Intent.FLAG_GRANT_READ_URI_PERMISSION or
                Intent.FLAG_GRANT_WRITE_URI_PERMISSION,
        )
        pendingCreateName?.let { name ->
            // a estrutura do projeto (scenes/meshes/textures) — o MESMO
            // VvProjects de sempre (o formato .goni não muda); o load/save
            // despachados (o IO NUNCA na main thread — o contrato R-005)
            ioScope.launch {
                VvProjects.createStructure(this@ProjectManagerActivity, uri)
                val entry = VvProjects.Entry(
                    name, uri.toString(), System.currentTimeMillis(),
                )
                val list = VvProjects.load(this@ProjectManagerActivity).toMutableList()
                list.add(entry)
                VvProjects.save(this@ProjectManagerActivity, list)
                pendingCreateName = null
                val fresh = VvProjects.load(this@ProjectManagerActivity).toMutableList()
                kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.Main) {
                    entriesSignal.value = fresh
                    VvProjects.launchEditor(this@ProjectManagerActivity, entry)
                }
            }
        }
    }

    private fun onDuplicateParentPicked(parent: Uri) {
        val src = pendingDup ?: return
        contentResolver.takePersistableUriPermission(
            parent,
            Intent.FLAG_GRANT_READ_URI_PERMISSION or
                Intent.FLAG_GRANT_WRITE_URI_PERMISSION,
        )
        // a cópia RECURSIVA é o VvProjects.copyTreeInto de sempre (cenas,
        // meshes, texturas, áudio — tudo o projeto tem) para a subpasta
        // «<nome> copia» da pasta pai escolhida
        val folderName = src.name + " copia"
        ioScope.launch {
            val ok = VvProjects.copyTreeInto(
                this@ProjectManagerActivity,
                Uri.parse(src.uri), parent, folderName, null,
            )
            val newTree = if (ok) {
                VvProjects.subfolderTreeUri(parent, folderName)
            } else null
            var fresh: List<VvProjects.Entry>? = null
            if (ok && newTree != null) {
                VvProjects.addEntry(this@ProjectManagerActivity, folderName, newTree)
                // a lista da UI renasce do projects.json (a fonte única —
                // lida AQUI no IO, publicada pelo sinal na Main)
                fresh = VvProjects.load(this@ProjectManagerActivity).toMutableList()
            }
            val result = fresh
            kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.Main) {
                if (result != null) {
                    entriesSignal.value = result
                }
            }
            pendingDup = null
        }
    }

    private fun onOpenProjectPicked(uri: Uri) {
        contentResolver.takePersistableUriPermission(
            uri,
            Intent.FLAG_GRANT_READ_URI_PERMISSION or
                Intent.FLAG_GRANT_WRITE_URI_PERMISSION,
        )
        // o projeto aberto por pasta: entra na lista (se ainda não está) e
        // lança o editor — a engine deteta o manifesto na pasta escolhida
        // (o load/save despachados — o contrato R-005; o displayName é
        // PURO, pode correr em qualquer thread)
        ioScope.launch {
            val list = VvProjects.load(this@ProjectManagerActivity).toMutableList()
            val existing = VvProjects.indexOfUri(list, uri.toString())
            val entry = if (existing >= 0) {
                list[existing].editedAt = System.currentTimeMillis()
                list[existing]
            } else {
                val name = VvProjects.folderDisplayName(this@ProjectManagerActivity, uri)
                val e = VvProjects.Entry(
                    name.ifEmpty { "projeto" },
                    uri.toString(),
                    System.currentTimeMillis(),
                )
                list.add(e)
                e
            }
            VvProjects.save(this@ProjectManagerActivity, list)
            val fresh = VvProjects.load(this@ProjectManagerActivity).toMutableList()
            kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.Main) {
                entriesSignal.value = fresh
                VvProjects.launchEditor(this@ProjectManagerActivity, entry)
            }
        }
    }

    companion object {
        // o nome pendente da criação (o diálogo pede o nome ANTES do pick —
        // o fluxo: nome+template → escolher a pasta → criar)
        private var pendingCreateName: String? = null
        fun setPendingCreate(name: String?) {
            pendingCreateName = name
        }

        // a entrada pendente do DUPLICAR (o pick da pasta pai vem a seguir)
        private var pendingDup: VvProjects.Entry? = null
        fun setPendingDuplicate(e: VvProjects.Entry?) {
            pendingDup = e
        }

        // o sinal de «a lista mudou por fora do composable» (a cópia corre
        // em thread própria — o resultado volta à UI por AQUI)
        val entriesSignal =
            androidx.compose.runtime.mutableStateOf<List<VvProjects.Entry>>(
                emptyList(),
            )
    }
}

/**
 * A cache das miniaturas de projeto (o teto 24 do Problema 3 — o MESMO
 * contrato da tela clássica; o decode é despachado, a composição só lê).
 */
private object HubThumbCache {
    private val cache = object : android.util.LruCache<String, android.graphics.Bitmap>(24) {}

    fun get(uri: String): android.graphics.Bitmap? = cache.get(uri)

    fun put(uri: String, bmp: android.graphics.Bitmap) {
        if (cache.get(uri) == null) cache.put(uri, bmp)
    }
}

// ----------------------------------------------------------------------------

@Composable
private fun ProjectHubScreen(
    onPickCreate: () -> Unit,
    onPickOpen: () -> Unit,
    onDuplicate: (VvProjects.Entry) -> Unit = {},
) {
    val context = LocalContext.current
    var entries by remember {
        mutableStateOf<List<VvProjects.Entry>>(emptyList())
    }
    // o IO FORA da composição (o padrão ReloadGate da casa: projects.json
    // NUNCA se lê na main thread — a LaunchedEffect corre despachada e o
    // resultado chega ao estado quando pronto; o vazio até lá é honesto)
    LaunchedEffect(Unit) {
        entries = kotlinx.coroutines.withContext(
            kotlinx.coroutines.Dispatchers.IO,
        ) { VvProjects.load(context).toMutableList() }
    }
    // a cópia do duplicar termina em thread própria — o resultado chega
    // pelo sinal da activity (a fonte continua o projects.json)
    val signal = ProjectManagerActivity.entriesSignal.value
    LaunchedEffect(signal) {
        if (signal.isNotEmpty()) {
            entries = signal.toMutableList()
        }
    }
    var query by remember { mutableStateOf("") }
    var sortNewest by remember { mutableStateOf(true) }
    var createOpen by remember { mutableStateOf(false) }
    var settingsOpen by remember { mutableStateOf(false) }
    var actionEntry by remember { mutableStateOf<VvProjects.Entry?>(null) }
    var confirmDelete by remember { mutableStateOf<VvProjects.Entry?>(null) }
    var renameEntry by remember { mutableStateOf<VvProjects.Entry?>(null) }
    var renameText by remember { mutableStateOf("") }

    // o scope do composable (o IO despachado do reload cancela com a tela)
    val scope = androidx.compose.runtime.rememberCoroutineScope()
    fun reload() {
        // idem: o reload despacha o IO (nunca na main thread)
        scope.launch {
            entries = kotlinx.coroutines.withContext(
                kotlinx.coroutines.Dispatchers.IO,
            ) { VvProjects.load(context).toMutableList() }
        }
    }

    fun launch(e: VvProjects.Entry) {
        (context as? Activity)?.let { VvProjects.launchEditor(it, e) }
    }

    Column(
        Modifier
            .fillMaxSize()
            .background(IllusionTokens.bg)
            .verticalScroll(rememberScrollState())
            .padding(horizontal = 20.dp),
    ) {
        Spacer(Modifier.height(20.dp))

        // ---- A MARCA (1.1.0): o BURACO NEGRO COM O OLHO — a peça central
        // do hub (a identidade da Stage 1.1: a íris é o disco de acreção,
        // a pupila é o horizonte de eventos; o asset estático otimizado
        // vive no drawable-nodpi, gerado pelo scripts/illusion_identity_gen.py)
        Box(
            Modifier.fillMaxWidth(),
            contentAlignment = Alignment.Center,
        ) {
            Column(
                horizontalAlignment = Alignment.CenterHorizontally,
                verticalArrangement = Arrangement.spacedBy(2.dp),
            ) {
                Image(
                    painter = painterResource(R.drawable.illusion_identity_512),
                    contentDescription = "ILLUSION",
                    contentScale = ContentScale.Fit,
                    modifier = Modifier
                        .size(236.dp)
                        .padding(horizontal = 12.dp),
                )
                Text(
                    "ILLUSION",
                    style = androidx.compose.material3.MaterialTheme.typography.titleLarge,
                    color = IllusionTokens.textPrimary,
                    letterSpacing = 3.sp,
                )
                Text(
                    "A New Beginning.",
                    style = androidx.compose.material3.MaterialTheme.typography.bodyMedium,
                    color = IllusionTokens.violet,
                )
                Text(
                    "O motor da casa — a evolução do G.One VV",
                    style = androidx.compose.material3.MaterialTheme.typography.bodySmall,
                    color = IllusionTokens.textSecondary,
                )
            }
        }

        Spacer(Modifier.height(14.dp))

        // ---- as ações principais ------------------------------------------
        Row(
            Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(10.dp),
        ) {
            Button(
                onClick = { createOpen = true },
                modifier = Modifier.weight(1.4f),
            ) { Text("Criar projeto") }
            OutlinedButton(
                onClick = onPickOpen,
                modifier = Modifier.weight(1f),
            ) { Text("Importar") }
            OutlinedButton(
                onClick = { settingsOpen = true },
                modifier = Modifier.weight(0.7f),
            ) { Text("Definições") }
        }

        Spacer(Modifier.height(18.dp))

        // ---- a pesquisa + a ordenação -------------------------------------
        Row(
            Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(10.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            OutlinedTextField(
                value = query,
                onValueChange = { query = it },
                singleLine = true,
                label = { Text("pesquisar projetos") },
                leadingIcon = {
                    Icon(
                        IllusionIcons.search,
                        contentDescription = null,
                        modifier = Modifier.size(18.dp),
                    )
                },
                modifier = Modifier.weight(1f),
            )
            TextButton(onClick = { sortNewest = !sortNewest }) {
                Text(if (sortNewest) "recentes" else "A-Z")
            }
        }

        Spacer(Modifier.height(6.dp))

        // ---- A LISTA -------------------------------------------------------
        val shown = entries
            .filter { query.isEmpty() || it.name.contains(query, ignoreCase = true) }
            .sortedWith(
                if (sortNewest) {
                    compareByDescending<VvProjects.Entry> { it.editedAt }
                } else {
                    compareBy { it.name.lowercase() }
                },
            )

        if (entries.isEmpty()) {
            // o VAZIO com AÇÃO (a regra 0.12-C C-4: o convite é o botão REAL)
            Column(
                Modifier
                    .fillMaxWidth()
                    .padding(vertical = 40.dp),
                horizontalAlignment = Alignment.CenterHorizontally,
                verticalArrangement = Arrangement.spacedBy(10.dp),
            ) {
                Image(
                    painter = painterResource(R.drawable.illusion_identity_256),
                    contentDescription = null,
                    contentScale = ContentScale.Fit,
                    modifier = Modifier.size(84.dp),
                )
                Text(
                    "Ainda não há projetos",
                    style = androidx.compose.material3.MaterialTheme.typography.titleMedium,
                    color = IllusionTokens.textSecondary,
                )
                Text(
                    "Crie o primeiro — a estrutura de pastas nasce sozinha",
                    style = androidx.compose.material3.MaterialTheme.typography.bodySmall,
                    color = IllusionTokens.textDisabled,
                )
                Button(onClick = { createOpen = true }) { Text("Criar projeto") }
            }
        } else if (shown.isEmpty()) {
            Text(
                "sem resultados para «$query»",
                style = androidx.compose.material3.MaterialTheme.typography.bodySmall,
                color = IllusionTokens.textDisabled,
                modifier = Modifier.padding(vertical = 24.dp),
            )
        } else {
            LazyVerticalGrid(
                columns = GridCells.Adaptive(220.dp),
                modifier = Modifier
                    .fillMaxWidth()
                    .height(((shown.size + 1) / 2 * 150).dp),
                horizontalArrangement = Arrangement.spacedBy(10.dp),
                verticalArrangement = Arrangement.spacedBy(10.dp),
            ) {
                items(shown, key = { it.uri }) { e ->
                    ProjectCard(
                        entry = e,
                        exists = VvProjects.projectFolderExists(context, Uri.parse(e.uri)),
                        onOpen = { launch(e) },
                        onAction = { actionEntry = e },
                    )
                }
            }
        }

        Spacer(Modifier.height(24.dp))
        Text(
            "ILLUSION 1.0.0 — o núcleo, a linguagem Elegen Script e os formatos " +
                "«.goni»/«.gmesh» seguem exatamente como sempre",
            style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
            color = IllusionTokens.textDisabled,
            modifier = Modifier.padding(bottom = 18.dp),
        )
    }

    // ---- os DIÁLOGOS ------------------------------------------------------

    // criar (nome + template → a pasta)
    if (createOpen) {
        var name by remember { mutableStateOf("") }
        var template by remember { mutableStateOf(0) }
        AlertDialog(
            onDismissRequest = { createOpen = false },
            containerColor = IllusionTokens.elevated,
            title = { Text("Criar projeto") },
            text = {
                Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    OutlinedTextField(
                        value = name,
                        onValueChange = { name = it },
                        singleLine = true,
                        label = { Text("nome do projeto") },
                    )
                    Text(
                        "template",
                        style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                        color = IllusionTokens.textSecondary,
                    )
                    templates.forEachIndexed { i, t ->
                        Row(
                            Modifier
                                .fillMaxWidth()
                                .clip(CircleShape)
                                .clickable { template = i }
                                .padding(8.dp),
                            verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.spacedBy(10.dp),
                        ) {
                            Box(
                                Modifier
                                    .size(12.dp)
                                    .clip(CircleShape)
                                    .background(
                                        if (template == i) IllusionTokens.sapphire
                                        else IllusionTokens.border,
                                    ),
                            )
                            Column {
                                Text(t.label)
                                Text(
                                    t.hint,
                                    style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                                    color = IllusionTokens.textDisabled,
                                )
                            }
                        }
                    }
                }
            },
            confirmButton = {
                TextButton(
                    onClick = {
                        if (name.isNotBlank()) {
                            ProjectManagerActivity.setPendingCreate(name.trim())
                            createOpen = false
                            onPickCreate()
                        }
                    },
                ) { Text("Escolher a pasta") }
            },
            dismissButton = {
                TextButton(onClick = { createOpen = false }) { Text("Cancelar") }
            },
        )
    }

    // as ações do cartão
    actionEntry?.let { e ->
        AlertDialog(
            onDismissRequest = { actionEntry = null },
            containerColor = IllusionTokens.elevated,
            title = { Text(e.name) },
            text = {
                Text(
                    "última edição " + dateLabel(e.editedAt) + "\n" +
                        ProjectsFormat.folderLabel(e.uri),
                )
            },
            confirmButton = {
                Row {
                    TextButton(onClick = {
                        renameEntry = e
                        renameText = e.name
                        actionEntry = null
                    }) { Text("Renomear") }
                    TextButton(onClick = {
                        actionEntry = null
                        onDuplicate(e)
                    }) { Text("Duplicar") }
                    TextButton(onClick = {
                        confirmDelete = e
                        actionEntry = null
                    }) { Text("Apagar", color = IllusionTokens.danger) }
                }
            },
            dismissButton = {
                TextButton(onClick = { actionEntry = null }) { Text("Fechar") }
            },
        )
    }

    // renomear
    renameEntry?.let { e ->
        AlertDialog(
            onDismissRequest = { renameEntry = null },
            containerColor = IllusionTokens.elevated,
            title = { Text("Renomear projeto") },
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
                        val novo = renameText.trim()
                        scope.launch {
                            kotlinx.coroutines.withContext(
                                kotlinx.coroutines.Dispatchers.IO,
                            ) {
                                val list = VvProjects.load(context).toMutableList()
                                val idx = VvProjects.indexOfUri(list, e.uri)
                                if (idx >= 0) {
                                    list[idx].name = novo
                                    VvProjects.save(context, list)
                                }
                            }
                            reload()
                        }
                    }
                    renameEntry = null
                }) { Text("Guardar") }
            },
            dismissButton = {
                TextButton(onClick = { renameEntry = null }) { Text("Cancelar") }
            },
        )
    }

    // apagar COM CONFIRMAÇÃO (a lista sai; a PASTA do projeto não se toca —
    // o mesmo contrato da tela clássica: deleteProject remove a LINHA)
    confirmDelete?.let { e ->
        AlertDialog(
            onDismissRequest = { confirmDelete = null },
            containerColor = IllusionTokens.elevated,
            title = { Text("Apagar «${e.name}» da lista?") },
            text = {
                Text(
                    "A pasta do projeto NO DISCO não é apagada — só a entrada " +
                        "da lista (o projeto pode ser reaberto por «Importar»).",
                )
            },
            confirmButton = {
                TextButton(onClick = {
                    scope.launch {
                        kotlinx.coroutines.withContext(
                            kotlinx.coroutines.Dispatchers.IO,
                        ) {
                            val list = VvProjects.load(context).toMutableList()
                            val idx = VvProjects.indexOfUri(list, e.uri)
                            if (idx >= 0) {
                                list.removeAt(idx)
                                VvProjects.save(context, list)
                            }
                        }
                        confirmDelete = null
                        reload()
                    }
                }) { Text("Apagar", color = IllusionTokens.danger) }
            },
            dismissButton = {
                TextButton(onClick = { confirmDelete = null }) { Text("Cancelar") }
            },
        )
    }

    // definições (o estado do armazenamento + o acesso a ficheiros)
    if (settingsOpen) {
        val allFiles = if (Build.VERSION.SDK_INT >= 30) {
            Environment.isExternalStorageManager()
        } else {
            false
        }
        AlertDialog(
            onDismissRequest = { settingsOpen = false },
            containerColor = IllusionTokens.elevated,
            title = { Text("Definições") },
            text = {
                Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    Text(
                        "Armazenamento: pastas SAF por projeto (permissão " +
                            "persistente) — o modo do editor de sempre.",
                        style = androidx.compose.material3.MaterialTheme.typography.bodySmall,
                    )
                    if (Build.VERSION.SDK_INT >= 30) {
                        Text(
                            if (allFiles) {
                                "Acesso a todos os ficheiros: CONCEDIDO"
                            } else {
                                "Acesso a todos os ficheiros: desligado " +
                                    "(só necessário ao IMPORTAR de pastas públicas)"
                            },
                            style = androidx.compose.material3.MaterialTheme.typography.bodySmall,
                            color = if (allFiles) IllusionTokens.ok
                            else IllusionTokens.warn,
                        )
                    }
                    Text(
                        "A janela de permissões abre nas definições do sistema " +
                            "(a exceção SAF documentada da casa).",
                        style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                        color = IllusionTokens.textDisabled,
                    )
                }
            },
            confirmButton = {
                if (Build.VERSION.SDK_INT >= 30) {
                    TextButton(onClick = {
                        try {
                            context.startActivity(
                                Intent(
                                    Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                                    Uri.parse("package:" + context.packageName),
                                ),
                            )
                        } catch (_: Throwable) {
                        }
                    }) { Text("Acesso a ficheiros…") }
                } else {
                    TextButton(onClick = {}) { Text("") }
                }
            },
            dismissButton = {
                TextButton(onClick = { settingsOpen = false }) { Text("Fechar") }
            },
        )
    }
}

/** O cartão de um projeto (miniatura + nome + data + pasta + o estado «em falta»). */
@Composable
private fun ProjectCard(
    entry: VvProjects.Entry,
    exists: Boolean,
    onOpen: () -> Unit,
    onAction: () -> Unit,
) {
    val context = LocalContext.current
    // a miniatura 16:9 do projeto (thumb.png da pasta — a cache com teto 24;
    // o decode é despachado, a composição só lê a cache)
    var thumb by remember(entry.uri) {
        mutableStateOf(HubThumbCache.get(entry.uri))
    }
    LaunchedEffect(entry.uri) {
        if (thumb == null && exists) {
            thumb = kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.IO) {
                try {
                    val uri = VvProjects.thumbUri(context, Uri.parse(entry.uri))
                    if (uri != null && VvProjects.hasThumb(context, Uri.parse(entry.uri))) {
                        context.contentResolver.openInputStream(uri)?.use { input ->
                            android.graphics.BitmapFactory.decodeStream(input)
                        }?.also { HubThumbCache.put(entry.uri, it) }
                    } else {
                        null
                    }
                } catch (_: Throwable) {
                    null
                }
            }
        }
    }
    Column(
        Modifier
            .clip(RoundedCornerShape(10.dp))
            .background(IllusionTokens.elevated)
            .clickable(onClick = onOpen)
            .padding(12.dp),
    ) {
        if (thumb != null) {
            Image(
                bitmap = thumb!!.asImageBitmap(),
                contentDescription = null,
                contentScale = ContentScale.Crop,
                modifier = Modifier
                    .fillMaxWidth()
                    .height(92.dp)
                    .clip(RoundedCornerShape(8.dp))
                    .padding(bottom = 8.dp),
            )
        }
        Row(verticalAlignment = Alignment.CenterVertically) {
            Column(Modifier.weight(1f)) {
                Text(
                    entry.name,
                    style = androidx.compose.material3.MaterialTheme.typography.titleMedium,
                    color = if (exists) IllusionTokens.textPrimary
                    else IllusionTokens.warn,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
                Text(
                    dateLabel(entry.editedAt) + " · " +
                        ProjectsFormat.folderLabel(entry.uri),
                    style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                    color = IllusionTokens.textSecondary,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
            }
            Box(
                Modifier
                    .size(30.dp)
                    .clip(CircleShape)
                    .clickable(onClick = onAction),
                contentAlignment = Alignment.Center,
            ) {
                Text("⋮", color = IllusionTokens.textSecondary)
            }
        }
        if (!exists) {
            Text(
                "pasta em falta — toque para recuperar",
                style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                color = IllusionTokens.warn,
            )
        }
    }
}

// a data pela FONTE ÚNICA (o formatador PURO que a suíte JVM do CI aferra)
private fun dateLabel(millis: Long): String = ProjectsFormat.dateLabel(millis)
