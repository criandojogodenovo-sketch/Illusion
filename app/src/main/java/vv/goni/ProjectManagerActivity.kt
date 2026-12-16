package vv.goni

// ILLUSION 1.2.10 (FASE 3.2) — O HUB DE PROJETOS (a tela de boas-vindas).
//
// O HUB DO MOCKUP DO DONO: barra lateral (Projetos/Instalar/Definições/
// Ajuda — o olho pequeno + «ILLUSION» espaçado), cabeçalho fino com o
// título da página + «Add» e «Novo projeto», a pesquisa da lista, o
// corpo da página e o rodapé com a versão. SEM fundo animado (o olho
// full-bleed saiu — ver hub/HubPortal.kt). Cada botão tem AÇÃO REAL
// (a regra da casa: nenhum botão decorativo):
//
//   · CRIAR: nome + template (as cenas iniciais REAIS por .goni) + a
//     pasta escolhida no SAF (a estrutura scenes/meshes/textures/ é criada
//     pelo VvProjects.createStructure — o MESMO caminho de sempre);
//   · ABRIR/ADD: a pasta de UM projeto existente no SAF (permissão
//     persistente; o manifesto/project.goni é detetado pela engine);
//   · PROJETOS: a lista de projects.json (VvProjects.load — o formato
//     segue EXATAMENTE o de sempre: a compat não muda), com a miniatura,
//     o caminho da pasta, o tempo relativo da última edição
//     (ProjectsFormat.relativeTime — 1.2.10 liga-o), o estado «em falta»
//     com RECUPERAÇÃO, renomear, duplicar e APAGAR COM CONFIRMAÇÃO;
//   · DEFINIÇÕES: página partilhada com o editor, com preferências de
//     render, movimento e acesso a ficheiros.
//
// A busca e a ordenação da lista seguem (a pesquisa por nome; ordenar
// por nome/data). Os estados vazios têm SEMPRE uma ação real.

import android.app.Activity
import android.content.Intent
import android.net.Uri
import android.os.Build
import android.os.Bundle

import android.view.WindowManager
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.result.ActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.Image
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalFocusManager
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.core.view.WindowCompat
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import vv.goni.editor.IllusionIcons
import vv.goni.editor.IllusionTheme
import vv.goni.editor.IllusionTokens
import vv.goni.hub.*
import vv.goni.settings.SettingsPage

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

private data class PendingProject(val name: String, val starter: VvProjects.StarterModel)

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

    private fun launchHubIo(operation: String, work: suspend () -> Unit) {
        ioScope.launch {
            hubAttempt(operation) { work() }.onFailure {
                withContext(Dispatchers.Main) { hubFailure(this@ProjectManagerActivity) }
            }
        }
    }

    /** O pick de pasta SAF para CRIAR (a permissão persistente fica). */
    private val createPick =
        registerForActivityResult(ActivityResultContracts.StartActivityForResult()) { result ->
            val uri = projectTreeWithPermission(result)
            if (uri == null) {
                pendingCreate = null
                return@registerForActivityResult
            }
            hubAttempt("pasta do novo projeto") { onCreateProjectPicked(uri) }
                .onFailure { hubFailure(this) }
        }

    /** O pick de pasta SAF para ABRIR/IMPORTAR um projeto existente. */
    private val openPick =
        registerForActivityResult(ActivityResultContracts.StartActivityForResult()) { result ->
            val uri = projectTreeWithPermission(result)
            uri ?: return@registerForActivityResult
            hubAttempt("pasta a importar") { onOpenProjectPicked(uri) }
                .onFailure { hubFailure(this) }
        }

    /** O pick da pasta PAI que recebe a CÓPIA (o duplicar da tela clássica). */
    private val dupPick =
        registerForActivityResult(ActivityResultContracts.StartActivityForResult()) { result ->
            val uri = projectTreeWithPermission(result)
            uri ?: return@registerForActivityResult
            hubAttempt("pasta da cópia") { onDuplicateParentPicked(uri) }
                .onFailure { hubFailure(this) }
        }

    private val treeModes = Intent.FLAG_GRANT_READ_URI_PERMISSION or
        Intent.FLAG_GRANT_WRITE_URI_PERMISSION

    private fun treePicker() = Intent(Intent.ACTION_OPEN_DOCUMENT_TREE).addFlags(
        treeModes or Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION or Intent.FLAG_GRANT_PREFIX_URI_PERMISSION,
    )

    private fun projectTreeWithPermission(result: ActivityResult): Uri? {
        if (result.resultCode != Activity.RESULT_OK) return null
        val uri = result.data?.data
        val modes = (result.data?.flags ?: 0) and treeModes
        return hubAttempt("autorizar pasta do projeto") {
            requireNotNull(uri)
            ProjectDocuments.rootDocument(uri)
            if (modes != treeModes) throw SecurityException("Projeto sem acesso de leitura e escrita")
            contentResolver.takePersistableUriPermission(uri, modes)
            uri
        }.onFailure { hubFailure(this) }.getOrNull()
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        logStartupMemory("onCreate")
        hubAttempt("instalar Hub") {
            WindowCompat.setDecorFitsSystemWindows(window, false)
            window.setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE)
            window.navigationBarColor = android.graphics.Color.TRANSPARENT
            if (Build.VERSION.SDK_INT >= 29) window.isNavigationBarContrastEnforced = false
            setContent {
                IllusionTheme {
                    ProjectHubScreen(
                        onPickCreate = { createPick.launch(treePicker()) },
                        onPickOpen = { openPick.launch(treePicker()) },
                        onDuplicate = { e ->
                            ProjectManagerActivity.setPendingDuplicate(e)
                            dupPick.launch(treePicker())
                        },
                    )
                }
            }
        }.getOrThrow() // a falha fatal conserva a stack no capturador da aplicação
        if (savedInstanceState == null) {
            // 1.2.4.4 — o DETECTOR DE TRAVAMENTO no MESMO molde do capturador
            // de crashes: o cartão do crash primeiro e o do TRAVAMENTO
            // (c33-last-freeze.txt) a seguir — cada um com Copiar/Apagar.
            showPreviousCrash { showPreviousFreeze() }
        }
    }

    // 1.3.8 (F4 · ESTUDO-UI-EDITOR §1.6): o refresco ao VOLTAR do editor.
    // O launchEditor GRAVA editedAt=agora ANTES de arrancar (VvProjects.
    // java:217-223) mas a lista composta ANTES da abertura nunca recompõe
    // sozinha (o load inicial, o entriesSignal e o reload() eram os únicos
    // caminhos) — o cartão ficava no «há N d» do print. O onResume RELÊ o
    // projects.json no IO e publica pelo MESMO sinal do criar/importar (o
    // «agora» aparece sem tocar em nada). O 1.º onResume do arranque SALTA
    // (o onCreate já carregou a lista — rele-la seria o load duplo de nada).
    private var resumedOnce = false

    override fun onResume() {
        super.onResume()
        if (!resumedOnce) {
            resumedOnce = true
            return
        }
        launchHubIo("refrescar lista ao voltar") {
            val fresh = VvProjects.load(this@ProjectManagerActivity)
            withContext(Dispatchers.Main) {
                entriesSignal.value = fresh
            }
        }
    }

    private fun showPreviousCrash(onDone: () -> Unit = {}) {
        val report = android.util.AtomicFile(
            java.io.File(filesDir, CrashCaptureApplication.REPORT),
        )
        val stack = try {
            String(report.readFully(), Charsets.UTF_8)
        } catch (_: java.io.FileNotFoundException) {
            onDone()
            return
        } catch (error: java.io.IOException) {
            runCatching { android.util.Log.w("ILLUSION-CRASH", "Não foi possível ler o relatório", error) }
            onDone()
            return
        }
        android.app.AlertDialog.Builder(this)
            .setTitle("Crash anterior do ILLUSION")
            .setMessage(stack)
            .setPositiveButton("Copiar") { _, _ ->
                getSystemService(android.content.ClipboardManager::class.java)
                    ?.setPrimaryClip(android.content.ClipData.newPlainText("ILLUSION crash", stack))
            }
            .setNeutralButton("Apagar") { _, _ -> report.delete() }
            .setNegativeButton("Fechar") { _, _ -> onDone() }
            .setOnCancelListener { onDone() }
            .show()
    }

    /** 1.2.4.4 — o DUMP do detector de travamento (o tick do motor parado
     *  >1 s ou a main bloqueada >3 s escreve c33-last-freeze.txt — o MESMO
     *  AtomicFile do capturador de crashes; o arranque seguinte mostra-o
     *  com o botão de COPIAR, o mesmo ritual do crash de sempre). */
    private fun showPreviousFreeze() {
        val report = android.util.AtomicFile(
            java.io.File(filesDir, "c33-last-freeze.txt"),
        )
        val dump = try {
            String(report.readFully(), Charsets.UTF_8)
        } catch (_: java.io.FileNotFoundException) {
            return
        } catch (error: java.io.IOException) {
            runCatching { android.util.Log.w("GoniPerf", "Não foi possível ler o dump do travamento", error) }
            return
        }
        android.app.AlertDialog.Builder(this)
            .setTitle("Travamento anterior do ILLUSION")
            .setMessage(dump)
            .setPositiveButton("Copiar") { _, _ ->
                getSystemService(android.content.ClipboardManager::class.java)
                    ?.setPrimaryClip(android.content.ClipData.newPlainText("ILLUSION travamento", dump))
            }
            .setNeutralButton("Apagar") { _, _ -> report.delete() }
            .setNegativeButton("Fechar", null)
            .show()
    }

    private fun onCreateProjectPicked(uri: Uri) {
        pendingCreate?.let { request ->
            // a estrutura do projeto (scenes/meshes/textures) — o MESMO
            // VvProjects de sempre (o formato .goni não muda); o load/save
            // despachados (o IO NUNCA na main thread — o contrato R-005)
            launchHubIo("criar projeto") {
                pendingCreate = null
                val list = VvProjects.load(this@ProjectManagerActivity).toMutableList()
                if (VvProjects.indexOfUri(list, uri.toString()) >= 0) {
                    withContext(Dispatchers.Main) {
                        android.widget.Toast.makeText(this@ProjectManagerActivity,
                            "A pasta já pertence a um projeto. Escolha outra.",
                            android.widget.Toast.LENGTH_SHORT).show()
                    }
                    return@launchHubIo
                }
                check(VvProjects.createStructure(this@ProjectManagerActivity, uri))
                val entry = VvProjects.Entry(
                    request.name, uri.toString(), System.currentTimeMillis(),
                )
                list.add(entry)
                VvProjects.save(this@ProjectManagerActivity, list)
                val fresh = VvProjects.load(this@ProjectManagerActivity).toMutableList()
                kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.Main) {
                    entriesSignal.value = fresh
                    VvProjects.launchEditor(this@ProjectManagerActivity, entry, request.starter)
                }
            }
        }
    }

    private fun onDuplicateParentPicked(parent: Uri) {
        val src = pendingDup ?: return
        // a cópia RECURSIVA é o VvProjects.copyTreeInto de sempre (cenas,
        // meshes, texturas, áudio — tudo o projeto tem) para a subpasta
        // «<nome> copia» da pasta pai escolhida
        val folderName = src.name + " copia"
        launchHubIo("copiar projeto") {
            val newTree = VvProjects.copyTreeInto(
                this@ProjectManagerActivity,
                Uri.parse(src.uri), parent, folderName, null,
            )
            var fresh: List<VvProjects.Entry>? = null
            if (newTree != null) {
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
        // o projeto aberto por pasta: entra na lista (se ainda não está) e
        // lança o editor — a engine deteta o manifesto na pasta escolhida
        // (o load/save despachados — o contrato R-005; o displayName é
        // PURO, pode correr em qualquer thread)
        launchHubIo("importar projeto") {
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
        private var pendingCreate: PendingProject? = null
        fun setPendingCreate(name: String, starter: VvProjects.StarterModel) {
            pendingCreate = PendingProject(name, starter)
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
    onDuplicate: (VvProjects.Entry) -> Unit,
) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    var entries by remember { mutableStateOf<List<VvProjects.Entry>?>(null) }
    var loadFailed by remember { mutableStateOf(false) }
    suspend fun load() {
        hubAttempt("ler projetos") { withContext(Dispatchers.IO) { VvProjects.load(context) } }
            .onSuccess { entries = it; loadFailed = false }
            .onFailure { loadFailed = true }
    }
    LaunchedEffect(Unit) { load() }
    val signal = ProjectManagerActivity.entriesSignal.value
    LaunchedEffect(signal) { if (signal.isNotEmpty()) entries = signal.toList() }
    fun reload() { scope.launch { load() } }

    // 1.2.10: a página É o hub (não há mais «landing» sem página — o
    // mockup abre logo nos Projetos; criar/importar chegam pelos botões
    // «Add»/«Novo projeto» do cabeçalho)
    var page by rememberSaveable { mutableStateOf(HubPage.PROJECTS) }
    var actionEntry by remember { mutableStateOf<VvProjects.Entry?>(null) }
    var confirmDelete by remember { mutableStateOf<VvProjects.Entry?>(null) }
    var renameEntry by remember { mutableStateOf<VvProjects.Entry?>(null) }
    var renameText by remember { mutableStateOf("") }

    HubPortal(page, onSelect = { page = it }, settingsPage = { close ->
        SettingsPage(onClose = close, modifier = Modifier.fillMaxSize())
    }) { active, query ->
        when (active) {
            HubPage.CREATE -> CreateProjectPanel { name, model ->
                ProjectManagerActivity.setPendingCreate(name, model)
                onPickCreate()
            }
            HubPage.IMPORT -> Column(
                Modifier.fillMaxWidth().verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(8.dp),
            ) {
                HubLabel("Selecione a pasta de um projeto existente.")
                HubLabel("A permissão da pasta fica guardada; o manifesto do projeto (project.goni) é detetado pela engine ao abrir.")
                HubPill("Importar projeto", IllusionIcons.importIcon, modifier = Modifier.fillMaxWidth(), onClick = onPickOpen)
            }
            HubPage.PROJECTS -> ProjectsPanel(entries, loadFailed, ::reload, query,
                onCreate = { page = HubPage.CREATE },
                onOpen = { e -> (context as? Activity)?.let { VvProjects.launchEditor(it, e) } },
                onAction = { actionEntry = it })
            HubPage.INSTALL -> InstallPanel(Modifier.fillMaxWidth())
            HubPage.HELP -> HelpPanel(Modifier.fillMaxWidth())
            HubPage.SETTINGS -> Unit // a página própria do portal (settingsPage)
        }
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
                        hubAttempt("duplicar projeto") { onDuplicate(e) }.onFailure { hubFailure(context) }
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
                            hubAttempt("renomear projeto") { withContext(
                                kotlinx.coroutines.Dispatchers.IO,
                            ) {
                                val list = VvProjects.load(context).toMutableList()
                                val idx = VvProjects.indexOfUri(list, e.uri)
                                if (idx >= 0) {
                                    list[idx].name = novo
                                    VvProjects.save(context, list)
                                }
                            } }.onFailure { hubFailure(context) }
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
                        hubAttempt("remover projeto da lista") { withContext(
                            kotlinx.coroutines.Dispatchers.IO,
                        ) {
                            val list = VvProjects.load(context).toMutableList()
                            val idx = VvProjects.indexOfUri(list, e.uri)
                            if (idx >= 0) {
                                list.removeAt(idx)
                                VvProjects.save(context, list)
                            }
                        } }.onFailure { hubFailure(context) }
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

}

@Composable
private fun CreateProjectPanel(onCreate: (String, VvProjects.StarterModel) -> Unit) {
    val focus = LocalFocusManager.current
    var mode by rememberSaveable { mutableStateOf(0) }
    var model by rememberSaveable { mutableStateOf(VvProjects.StarterModel.EMPTY) }
    var name by rememberSaveable { mutableStateOf("") }
    Column(Modifier.fillMaxWidth(), verticalArrangement = Arrangement.spacedBy(5.dp)) {
        when (mode) {
            0 -> {
                HubPill("Novo projeto", IllusionIcons.plus, modifier = Modifier.fillMaxWidth()) {
                    model = VvProjects.StarterModel.EMPTY
                    mode = 1
                }
                HubPill("A partir de modelo", IllusionIcons.folder, modifier = Modifier.fillMaxWidth()) { mode = 2 }
            }
            2 -> {
                Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    HubPill("Básico", modifier = Modifier.weight(1f)) {
                        model = VvProjects.StarterModel.BASIC
                        mode = 1
                    }
                    HubPill("Plataforma", modifier = Modifier.weight(1f)) {
                        model = VvProjects.StarterModel.PLATFORM
                        mode = 1
                    }
                }
                HubPill("Voltar", modifier = Modifier.fillMaxWidth()) { mode = 0 }
            }
            else -> {
                // Only the input may scroll with the keyboard. Keep the action row visible.
                Column(Modifier.weight(1f, fill = false).verticalScroll(rememberScrollState())) {
                    OutlinedTextField(name, { name = it }, singleLine = true,
                        label = { HubLabel("Nome do projeto") }, modifier = Modifier.fillMaxWidth(),
                        keyboardOptions = KeyboardOptions(imeAction = ImeAction.Done),
                        keyboardActions = KeyboardActions(onDone = { focus.clearFocus() }))
                }
                Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(5.dp)) {
                    HubPill("Voltar", modifier = Modifier.weight(1f)) {
                        mode = if (model == VvProjects.StarterModel.EMPTY) 0 else 2
                    }
                    HubPill("Escolher pasta", modifier = Modifier.weight(1.45f), enabled = name.isNotBlank()) {
                        onCreate(name.trim(), model)
                    }
                }
            }
        }
    }
}

private enum class ProjectTab(val label: String) { RECENT("Recentes"), OLD("Antigos"), ALL("Todos") }

@Composable
private fun ColumnScope.ProjectsPanel(
    entries: List<VvProjects.Entry>?, failed: Boolean, onRetry: () -> Unit, query: String,
    onCreate: () -> Unit, onOpen: (VvProjects.Entry) -> Unit, onAction: (VvProjects.Entry) -> Unit,
) {
    var tab by rememberSaveable { mutableStateOf(ProjectTab.RECENT) }
    val recentSince = remember { System.currentTimeMillis() - 30L * 24 * 60 * 60 * 1000 }
    val needle = query.trim()
    val shown = remember(entries, tab, needle) {
        val unique = entries.orEmpty().distinctBy { it.uri }
            .filter { needle.isEmpty() || it.name.contains(needle, ignoreCase = true) }
        when (tab) {
            ProjectTab.RECENT -> unique.filter { it.editedAt >= recentSince }.sortedByDescending { it.editedAt }
            ProjectTab.OLD -> unique.filter { it.editedAt < recentSince }.sortedBy { it.editedAt }
            ProjectTab.ALL -> unique.sortedWith(compareBy(String.CASE_INSENSITIVE_ORDER) { it.name })
        }
    }
    Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(5.dp)) {
        ProjectTab.entries.forEach { item ->
            HubPill(item.label, active = tab == item, modifier = Modifier.weight(1f), role = Role.Tab) { tab = item }
        }
    }
    Spacer(Modifier.height(4.dp))
    key(tab) {
        LazyColumn(Modifier.weight(1f, fill = false).fillMaxWidth(), verticalArrangement = Arrangement.spacedBy(3.dp)) {
            if (shown.isEmpty()) item {
                Column(Modifier.padding(vertical = 6.dp), verticalArrangement = Arrangement.spacedBy(3.dp)) {
                    HubLabel(when {
                        failed -> "Não foi possível ler a lista."
                        entries == null -> "A carregar projetos…"
                        needle.isNotEmpty() -> "Nenhum projeto corresponde à pesquisa."
                        entries.isEmpty() -> "Ainda não há projetos."
                        tab == ProjectTab.RECENT -> "Nenhuma edição nos últimos 30 dias."
                        tab == ProjectTab.OLD -> "Não há projetos mais antigos."
                        else -> "Não há projetos nesta lista."
                    })
                    if (failed) HubPill("Tentar novamente", onClick = onRetry)
                    else if (entries?.isEmpty() == true) HubPill("Criar projeto", onClick = onCreate)
                }
            }
            items(shown, key = { it.uri }) { entry ->
                ProjectRow(entry, { onOpen(entry) }, { onAction(entry) })
            }
        }
    }
}


@Composable
private fun ProjectRow(entry: VvProjects.Entry, onOpen: () -> Unit, onAction: () -> Unit) {
    val context = LocalContext.current
    var thumb by remember(entry.uri) { mutableStateOf(HubThumbCache.get(entry.uri)) }
    var exists by remember(entry.uri) { mutableStateOf<Boolean?>(null) }
    LaunchedEffect(entry.uri) {
        hubAttempt("ler pasta do projeto") {
            val tree = Uri.parse(entry.uri)
            exists = withContext(Dispatchers.IO) { VvProjects.projectFolderExists(context, tree) }
            if (exists == true && thumb == null) {
                thumb = withContext(Dispatchers.IO) {
                    val uri = VvProjects.thumbUri(context, tree)
                    if (uri != null) context.contentResolver.openInputStream(uri)?.use {
                        android.graphics.BitmapFactory.decodeStream(it)
                    }?.also { HubThumbCache.put(entry.uri, it) } else null
                }
            }
        }
    }
    // A LINHA do mockup: pasta (miniatura 42×28), NOME, CAMINHO (o rótulo
    // limpo do URI SAF), «há X horas» (o tempo relativo da última edição)
    // e o menu ⋮. O modelo VvProjects.Entry NÃO tem campo de versão (só
    // name/uri/createdAt/editedAt) — o honesto é NÃO a desenhar.
    Row(Modifier.fillMaxWidth().heightIn(min = 48.dp), verticalAlignment = Alignment.CenterVertically) {
        Row(Modifier.weight(1f).heightIn(min = 48.dp).clickable(interactionSource = null, indication = null) {
            hubAttempt("abrir projeto", onOpen).onFailure { hubFailure(context) }
        }.padding(horizontal = 4.dp), verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(7.dp)) {
            thumb?.let { Image(it.asImageBitmap(), contentDescription = null, contentScale = ContentScale.Crop,
                modifier = Modifier.size(width = 42.dp, height = 28.dp).clip(androidx.compose.foundation.shape.RoundedCornerShape(3.dp))) }
            Column(Modifier.weight(1f)) {
                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    HubLabel(entry.name, Modifier.weight(1f, fill = false))
                    Text(
                        ProjectsFormat.relativeTime(entry.editedAt),
                        style = MaterialTheme.typography.labelMedium,
                        color = IllusionTokens.textSecondary,
                        maxLines = 1,
                        softWrap = false,
                    )
                }
                Text(
                    if (exists == false) "Pasta em falta — toque para recuperar" else ProjectsFormat.folderLabel(entry.uri),
                    style = MaterialTheme.typography.labelSmall,
                    color = if (exists == false) IllusionTokens.warn else IllusionTokens.textSecondary,
                    maxLines = 1,
                    softWrap = false,
                    overflow = TextOverflow.Ellipsis,
                )
            }
        }
        HubIconButton(HubIcons.moreVertical, "Ações de ${entry.name}", onClick = onAction)
    }
}

private fun dateLabel(millis: Long): String = ProjectsFormat.dateLabel(millis)
