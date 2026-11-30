package vv.goni.editor

import android.content.Context
import android.os.SystemClock
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.TextRange
import androidx.compose.ui.text.input.TextFieldValue
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.launch

internal fun scriptFailure(t: Throwable): String {
    if (t is CancellationException) throw t
    // Não expor paths absolutos nem o código do utilizador nos logs.
    return "Não foi possível concluir a operação de script."
}

internal data class ScriptPicker(val handle: Long?, val creating: Boolean, val dir: String = "")

internal class ScriptDocument(
    val id: String,
    val rel: String,
    var handle: Long?,
    initialText: String,
) {
    val title: String get() = rel.substringAfterLast('/').ifEmpty { "Script interno" }
    var value by mutableStateOf(TextFieldValue(initialText))
        private set
    var saved by mutableStateOf(initialText)
    val dirty: Boolean get() = value.text != saved
    var diagnostic by mutableStateOf<ScriptDiagnostic?>(null)
    var jump by mutableStateOf(0)
        private set
    private val undoStack = mutableStateListOf<TextFieldValue>()
    private val redoStack = mutableStateListOf<TextFieldValue>()
    private var lastEditAt = 0L
    private var editKind = 0
    private var compositionChangedText = false
    val canUndo: Boolean get() = undoStack.isNotEmpty()
    val canRedo: Boolean get() = redoStack.isNotEmpty()

    private fun rememberEdit(stack: MutableList<TextFieldValue>, item: TextFieldValue) {
        stack.add(item.copy(composition = null))
        // Limita as cópias de buffers grandes; privilégio ao undo mais recente.
        while (stack.size > 1 && (stack.size > 48 || stack.sumOf { it.text.length } > 512_000)) {
            stack.removeAt(0)
        }
    }

    fun edit(next: TextFieldValue, isolated: Boolean = false) {
        val old = value
        if (old.text != next.text) {
            val now = SystemClock.uptimeMillis()
            val lengthChange = next.text.length - old.text.length
            val kind = if (!isolated && old.selection.collapsed && next.selection.collapsed &&
                next.selection.end - old.selection.end == lengthChange && lengthChange in -1..1
            ) lengthChange else 0
            val composing = !isolated && old.composition != null && compositionChangedText
            if (!composing && (kind == 0 || kind != editKind || now - lastEditAt > 700)) {
                rememberEdit(undoStack, old)
            }
            editKind = kind
            lastEditAt = now
            redoStack.clear()
            diagnostic = null
            compositionChangedText = next.composition != null
        } else if (old.selection != next.selection) {
            editKind = 0
        }
        if (next.composition == null) compositionChangedText = false
        value = next
    }

    fun undo() = moveHistory(undoStack, redoStack)
    fun redo() = moveHistory(redoStack, undoStack)

    private fun moveHistory(from: MutableList<TextFieldValue>, to: MutableList<TextFieldValue>) {
        if (from.isEmpty()) return
        rememberEdit(to, value)
        value = from.removeAt(from.lastIndex)
        editKind = 0
        compositionChangedText = false
        diagnostic = null
        jump++
    }

    fun insert(symbol: String) {
        val range = value.selection
        val replacement = value.text.replaceRange(range.min, range.max, symbol)
        edit(TextFieldValue(replacement, TextRange(range.min + symbol.length)), isolated = true)
        jump++
    }

    fun select(range: TextRange) {
        edit(value.copy(selection = range, composition = null))
        jump++
    }

    fun goToLine(line: Int) {
        if (line < 1) return
        var start = 0
        for (i in 1 until line) {
            val end = value.text.indexOf('\n', start)
            if (end < 0) return
            start = end + 1
        }
        select(TextRange(start))
    }

    fun refresh(source: String, knownDiagnostic: ScriptDiagnostic?) {
        if (dirty) return
        if (source != saved) {
            value = TextFieldValue(source, TextRange(value.selection.end.coerceIn(0, source.length)))
            saved = source
            undoStack.clear()
            redoStack.clear()
            editKind = 0
            diagnostic = knownDiagnostic
        }
        if (knownDiagnostic != null) diagnostic = knownDiagnostic
    }
}

@Composable
internal fun rememberScriptWorkspace(): ScriptWorkspaceState {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    return remember(scope, context) { ScriptWorkspaceState(scope, context) }
}

/** Tabs are drafts owned by this overlay; file I/O and compiler errors are engine results only. */
internal class ScriptWorkspaceState(private val scope: CoroutineScope, private val context: Context) {
    val documents = mutableStateListOf<ScriptDocument>()
    var visible by mutableStateOf(false)
        private set
    private var activeId by mutableStateOf<String?>(null)
    val active: ScriptDocument? get() = documents.firstOrNull { it.id == activeId }
    var picker by mutableStateOf<ScriptPicker?>(null)
        private set
    var entries by mutableStateOf<List<FsEntry>>(emptyList())
        private set
    var listingFailed by mutableStateOf(false)
        private set
    var status by mutableStateOf("")
        private set
    var busy by mutableStateOf(false)
        private set
    var find by mutableStateOf(false)
    var query by mutableStateOf("")
    var errors by mutableStateOf(false)
    var discard by mutableStateOf<ScriptDocument?>(null)
        private set

    fun open() {
        visible = true
        if (active == null && picker == null && !busy) choose()
    }

    fun openFor(handle: Long, diagnostic: ScriptDiagnostic? = null) {
        visible = true
        readDocument("scriptOpen", handle, knownDiagnostic = diagnostic)
    }

    fun openFile(rel: String) {
        if (busy) return
        visible = true
        picker = null
        find = false
        readDocument("scriptOpen", handle = null, rel = rel)
    }

    fun hide() {
        visible = false
        find = false
        discard = null
    }

    fun activate(tab: ScriptDocument) {
        activeId = tab.id
        picker = null
        errors = tab.diagnostic != null
        status = ""
    }

    fun closeTab(tab: ScriptDocument) {
        if (busy) return
        if (tab.dirty) discard = tab else removeTab(tab)
    }

    fun discardTab(confirm: Boolean) {
        val tab = discard
        discard = null
        if (confirm && tab != null) removeTab(tab)
    }

    private fun removeTab(tab: ScriptDocument) {
        val index = documents.indexOf(tab)
        if (index == -1) return
        documents.removeAt(index)
        if (activeId == tab.id) {
            val remaining = documents.getOrNull(index) ?: documents.lastOrNull()
            if (remaining == null) {
                activeId = null
                choose()
            } else activate(remaining)
        }
    }

    fun choose(handle: Long? = null, dir: String = "") {
        if (busy) return
        visible = true
        picker = ScriptPicker(handle, creating = false, dir = dir)
        entries = emptyList()
        listingFailed = false
        find = false
        request("A ler Assets…") {
            val result = EditorClient.listProject(context, "Elegen Script", dir)
            if (result.ok) {
                entries = result.entries.filter { it.isDir || it.rel.endsWith(".voni") }
                    .distinctBy { it.rel }.sortedWith(compareBy<FsEntry> { !it.isDir }.thenBy { it.name })
            }
            listingFailed = !result.ok
            status = ""
        }
    }

    fun create(handle: Long? = picker?.handle) {
        if (busy) return
        visible = true
        picker = ScriptPicker(handle, creating = true, dir = picker?.dir.orEmpty())
        find = false
        status = ""
    }

    fun cancelPicker() {
        if (busy) return
        picker = null
        status = ""
        if (active == null) hide()
    }

    fun pick(rel: String) {
        val handle = picker?.handle
        readDocument(if (handle == null) "scriptOpen" else "scriptAttach", handle, rel)
    }

    fun createFile(rel: String) {
        val path = rel.trim()
        if (path.isEmpty()) return
        val normalized = if (path.endsWith(".voni", ignoreCase = true)) path.dropLast(5) + ".voni" else "$path.voni"
        readDocument("scriptCreate", picker?.handle, normalized)
    }

    private fun readDocument(
        op: String, handle: Long?, rel: String? = null, knownDiagnostic: ScriptDiagnostic? = null,
    ) {
        request(if (op == "scriptCreate") "A criar…" else "A abrir…") {
            val args = buildList<Pair<String, Any?>> {
                handle?.let { add("handle" to it) }
                rel?.let { add("rel" to it) }
            }
            val result = EditorClient.requestFs(op, *args.toTypedArray())
            val data = result.data
            if (!result.ok || data == null || !data.has("text") || !data.has("rel")) {
                status = result.err.orEmpty().ifBlank { "O motor não devolveu um ficheiro." }
                return@request
            }
            val path = data.optString("rel")
            val id = if (path.isEmpty()) "tic:$handle" else "file:$path"
            val existing = documents.firstOrNull { it.id == id }
            if (existing != null) {
                if (handle != null) existing.handle = handle
                existing.refresh(data.optString("text"), knownDiagnostic)
                activate(existing)
            } else {
                val tab = ScriptDocument(id, path, handle, data.optString("text"))
                tab.diagnostic = knownDiagnostic
                documents += tab
                activate(tab)
            }
            if (op in listOf("scriptCreate", "scriptAttach") && handle != null) {
                status = "Ficheiro associado ao TIC · guarde a cena"
            }
        }
    }

    fun save() {
        val tab = active ?: return
        if (picker != null) return
        val source = tab.value.text
        request("A guardar…") {
            val args = buildList<Pair<String, Any?>> {
                add("rel" to tab.rel)
                add("text" to source)
                // A tab de um ficheiro é independente do TIC que o abriu.
                // No motor, guardar por path sincroniza todos os TICs ligados.
                if (tab.rel.isEmpty()) tab.handle?.let { add("handle" to it) }
            }
            val result = EditorClient.requestFs("scriptSave", *args.toTypedArray())
            if (result.ok) tab.saved = source
            applyDiagnostic(tab, source, result)
            status = when {
                !result.ok -> result.err.orEmpty().ifBlank { "O motor recusou guardar." }
                tab.dirty -> "Versão anterior guardada · há alterações novas"
                tab.rel.isEmpty() -> "Guardado no TIC · guarde a cena"
                tab.handle != null -> "Ficheiro guardado e TIC atualizado · guarde a cena"
                else -> "Ficheiro guardado"
            }
        }
    }

    fun check() {
        val tab = active ?: return
        if (picker != null) return
        val source = tab.value.text
        request("A verificar…") {
            val result = EditorClient.requestFs("scriptCheck", "text" to source)
            applyDiagnostic(tab, source, result)
            status = when {
                tab.value.text != source -> "O código mudou; verifique novamente."
                tab.diagnostic != null -> "Erro de script"
                !result.ok -> result.err.orEmpty().ifBlank { "O motor recusou verificar." }
                else -> "Sem erros de compilação"
            }
        }
    }

    private fun applyDiagnostic(tab: ScriptDocument, source: String, result: FsResult) {
        if (source != tab.value.text) return
        val data = result.data ?: return
        tab.diagnostic = data.scriptDiagnostic()
        if (tab == active) errors = tab.diagnostic != null
    }

    fun matchNext(reversed: Boolean = false): Boolean {
        val tab = active ?: return false
        if (query.isEmpty()) return false
        val source = tab.value.text
        val selection = tab.value.selection
        val index = if (reversed) {
            source.lastIndexOf(query, selection.min - 1, ignoreCase = true)
                .takeIf { it >= 0 } ?: source.lastIndexOf(query, ignoreCase = true)
        } else {
            source.indexOf(query, selection.max, ignoreCase = true)
                .takeIf { it >= 0 } ?: source.indexOf(query, ignoreCase = true)
        }
        status = if (index >= 0) "" else "Sem correspondências"
        if (index >= 0) tab.select(TextRange(index, index + query.length))
        return index >= 0
    }

    private fun request(progress: String, block: suspend () -> Unit) {
        if (busy) return
        busy = true
        status = progress
        scope.launch {
            try {
                runCatching { block() }.onFailure { status = scriptFailure(it) }
            } finally {
                busy = false
            }
        }
    }
}
