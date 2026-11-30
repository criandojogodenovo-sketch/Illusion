package vv.goni.editor

import android.graphics.Rect
import android.util.Log
import android.view.ViewTreeObserver
import android.view.WindowManager
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.ime
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawing
import androidx.compose.foundation.layout.union
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.windowInsetsPadding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.SideEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.clipToBounds
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.isCtrlPressed
import androidx.compose.ui.input.key.isShiftPressed
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalSoftwareKeyboardController
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.TextLayoutResult
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.buildAnnotatedString
import androidx.compose.ui.text.drawText
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.input.OffsetMapping
import androidx.compose.ui.text.input.TransformedText
import androidx.compose.ui.text.input.VisualTransformation
import androidx.compose.ui.text.rememberTextMeasurer
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import androidx.compose.ui.window.DialogWindowProvider
import kotlin.math.ceil
import kotlin.math.floor
import kotlinx.coroutines.launch

private val scriptShape = RoundedCornerShape(12.dp)
private val controlShape = RoundedCornerShape(6.dp)
private val codeFont = TextStyle(
    color = IllusionTokens.textPrimary, fontFamily = FontFamily.Monospace,
    fontSize = 13.sp, lineHeight = 20.sp,
)

private inline fun scriptEvent(block: () -> Unit) {
    runCatching(block).onFailure {
        Log.w("IllusionScript", "Acção da janela de script recusada: ${it.javaClass.simpleName}")
    }
}

/** Separate window: IME insets never remeasure the editor/3D viewport behind it. */
@Composable
internal fun ScriptWorkspace(workspace: ScriptWorkspaceState) {
    if (!workspace.visible) return
    val dismiss = {
        when {
            workspace.discard != null -> workspace.discardTab(false)
            workspace.find -> workspace.find = false
            workspace.picker != null -> if (workspace.busy) workspace.hide() else workspace.cancelPicker()
            else -> workspace.hide()
        }
    }
    Dialog(
        onDismissRequest = { scriptEvent { dismiss() } },
        properties = DialogProperties(
            usePlatformDefaultWidth = false, decorFitsSystemWindows = false, dismissOnClickOutside = false,
        ),
    ) {
        val view = LocalView.current
        val density = LocalDensity.current
        val visibleBottomInset = rememberDialogOcclusion()
        val imeVisible = WindowInsets.ime.getBottom(density) > 0 ||
            visibleBottomInset > WindowInsets.safeDrawing.getBottom(density)
        SideEffect {
            scriptEvent {
                // Vidro: só a superfície translúcida, sem blur nem dim nativo por cima da cena.
                (view.parent as? DialogWindowProvider)?.window?.let { window ->
                    window.clearFlags(WindowManager.LayoutParams.FLAG_DIM_BEHIND)
                    window.setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE)
                    OverlayHost.styleNavigationBar(window)
                }
            }
        }
        BoxWithConstraints(
            Modifier.fillMaxSize()
                .windowInsetsPadding(WindowInsets.safeDrawing.union(WindowInsets(bottom = visibleBottomInset)))
                .padding(horizontal = 7.dp),
            contentAlignment = Alignment.Center,
        ) {
            val compact = imeVisible || maxHeight < 196.dp
            val tight = maxHeight < 116.dp
            Surface(
                Modifier.fillMaxWidth(if (compact) 1f else .97f)
                    .height(if (imeVisible) maxHeight else maxHeight * .90f)
                    .border(1.dp, IllusionTokens.glassBorder, scriptShape),
                shape = scriptShape, color = IllusionTokens.glassStrong,
            ) {
                ScriptWorkspaceContent(workspace, compact, tight)
            }
        }
    }
}

/**
 * Some API 33 IMEs cover an edge-to-edge Dialog without publishing
 * the matching Compose IME inset. Read the Android window's visible
 * bottom relative to this view, so an already resized view pays no
 * second keyboard inset. The union above also avoids counting nav twice.
 */
@Composable
private fun rememberDialogOcclusion(): Int {
    val view = LocalView.current
    var bottom by remember(view) { mutableIntStateOf(0) }
    DisposableEffect(view) {
        val frame = Rect()
        val origin = IntArray(2)
        val observer = view.viewTreeObserver
        val listener = ViewTreeObserver.OnPreDrawListener {
            scriptEvent {
                if (view.height > 0 && view.isAttachedToWindow) {
                    view.getWindowVisibleDisplayFrame(frame)
                    view.getLocationOnScreen(origin)
                    if (!frame.isEmpty) bottom = (origin[1] + view.height - frame.bottom)
                        .coerceIn(0, view.height)
                }
            }
            true
        }
        observer.addOnPreDrawListener(listener)
        onDispose {
            if (observer.isAlive) observer.removeOnPreDrawListener(listener)
            else view.viewTreeObserver.removeOnPreDrawListener(listener)
        }
    }
    return bottom
}

@Composable
private fun ScriptWorkspaceContent(workspace: ScriptWorkspaceState, compact: Boolean, tight: Boolean) {
    val tab = workspace.active
    val picker = workspace.picker
    Column(
        Modifier.fillMaxSize().onPreviewKeyEvent { event ->
            if (event.type != KeyEventType.KeyDown || !event.isCtrlPressed || picker != null) {
                return@onPreviewKeyEvent false
            }
            when (event.key) {
                Key.S -> { scriptEvent { workspace.save() }; true }
                Key.F -> { workspace.find = true; true }
                Key.Z -> {
                    if (workspace.find) false else {
                        scriptEvent { if (event.isShiftPressed) tab?.redo() else tab?.undo() }
                        true
                    }
                }
                Key.Y -> if (workspace.find) false else { scriptEvent { tab?.redo() }; true }
                else -> false
            }
        },
    ) {
        Row(Modifier.fillMaxWidth().background(IllusionTokens.glassBorder), verticalAlignment = Alignment.CenterVertically) {
            Row(
                Modifier.weight(1f).horizontalScroll(rememberScrollState()).padding(horizontal = 8.dp),
                verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(3.dp),
            ) {
                if (workspace.find && tab != null && picker == null) {
                    // A procura ocupa a mesma faixa da toolbar em vez de tapar o código com IME.
                    ScriptFind(workspace)
                } else {
                    Text(
                        "Elegen Script",
                        color = IllusionTokens.sapphireSoft, fontSize = 13.sp, fontWeight = FontWeight.SemiBold,
                        modifier = Modifier.padding(end = 8.dp),
                    )
                    if (!compact || tab == null || picker != null) {
                        ScriptControl("Assets", enabled = !workspace.busy) { workspace.choose(picker?.handle) }
                        ScriptControl("Novo", enabled = !workspace.busy) { workspace.create() }
                    }
                    if (tab != null && picker == null) ScriptTools(workspace, tab)
                }
            }
            ScriptControl("×", label = "Fechar editor de script") { workspace.hide() }
        }
        when {
            workspace.discard != null -> {
                Column(Modifier.weight(1f).verticalScroll(rememberScrollState()).padding(10.dp)) {
                    Text("Descartar as alterações de ${workspace.discard?.title}?", color = IllusionTokens.textPrimary)
                    Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                        ScriptControl("Continuar a editar") { workspace.discardTab(false) }
                        ScriptControl("Descartar") { workspace.discardTab(true) }
                    }
                }
            }
            picker != null -> ScriptFilePicker(workspace, picker, Modifier.weight(1f), compact)
            tab != null -> {
                if (!compact) ScriptTabs(workspace, tab)
                key(tab.id) {
                    ScriptCodeEditor(
                        tab, if (workspace.find) workspace.query else "", Modifier.weight(1f),
                        showDiagnostic = workspace.errors && !tight,
                        compactStatus = workspace.status.takeIf { tight }.orEmpty(),
                    )
                }
            }
            else -> Box(Modifier.weight(1f).padding(10.dp), contentAlignment = Alignment.Center) {
                Text(if (workspace.busy) "A carregar script…" else "Abra um ficheiro de Assets ou crie um script.",
                    color = IllusionTokens.textPrimary)
            }
        }
        if (workspace.status.isNotBlank() && !tight) {
            Text(
                workspace.status, color = IllusionTokens.sapphireSoft, fontSize = 11.sp,
                modifier = Modifier.fillMaxWidth().horizontalScroll(rememberScrollState())
                    .padding(start = 10.dp, end = 10.dp, bottom = 2.dp),
            )
        }
    }
}

@Composable
private fun ScriptTabs(workspace: ScriptWorkspaceState, active: ScriptDocument) {
    Row(
        Modifier.fillMaxWidth().background(IllusionTokens.glass)
            .horizontalScroll(rememberScrollState()).padding(horizontal = 5.dp),
        horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically,
    ) {
        for (tab in workspace.documents) key(tab.id) {
            Row(
                Modifier.clip(controlShape).background(
                    if (tab == active) IllusionTokens.glassBorder else Color.Transparent,
                ),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                ScriptControl(if (tab.dirty) "${tab.title} •" else tab.title, enabled = !workspace.busy,
                    label = tab.rel.ifEmpty { tab.title }) { workspace.activate(tab) }
                ScriptControl("×", label = "Fechar ${tab.title}", enabled = !workspace.busy) { workspace.closeTab(tab) }
            }
        }
    }
}

@Composable
private fun ScriptTools(workspace: ScriptWorkspaceState, tab: ScriptDocument) {
    val keyboard = LocalSoftwareKeyboardController.current
    val imeVisible = WindowInsets.ime.getBottom(LocalDensity.current) > 0
    ScriptControl("Guardar", enabled = !workspace.busy) { workspace.save() }
    ScriptControl("Desfazer", enabled = tab.canUndo) { tab.undo() }
    ScriptControl("Refazer", enabled = tab.canRedo) { tab.redo() }
    ScriptControl("Procurar") { workspace.find = true }
    ScriptControl("Verificar", enabled = !workspace.busy) { workspace.check() }
    ScriptControl(if (tab.diagnostic != null) "Erros · 1" else "Erros · 0") {
        workspace.errors = imeVisible || !workspace.errors
        if (imeVisible) keyboard?.hide()
    }
    if (tab.rel.isNotEmpty()) {
        Text(tab.rel, modifier = Modifier.padding(start = 5.dp), color = IllusionTokens.sapphireSoft, fontSize = 11.sp)
    }
}

@Composable
private fun ScriptFind(workspace: ScriptWorkspaceState) {
    val focus = remember { FocusRequester() }
    LaunchedEffect(focus) { scriptEvent { focus.requestFocus() } }
    ScriptInput(
        workspace.query, { workspace.query = it }, "Procurar no script", Modifier.width(165.dp).focusRequester(focus),
        keyboardOptions = KeyboardOptions(imeAction = ImeAction.Search),
        keyboardActions = KeyboardActions(onSearch = { scriptEvent { workspace.matchNext() } }),
    )
    ScriptControl("Anterior") { workspace.matchNext(reversed = true) }
    ScriptControl("Seguinte") { workspace.matchNext() }
    ScriptControl("Fechar procura") { workspace.find = false }
}

@Composable
private fun ScriptCodeEditor(
    tab: ScriptDocument,
    query: String,
    modifier: Modifier,
    showDiagnostic: Boolean,
    compactStatus: String,
) {
    val focus = remember { FocusRequester() }
    val keyboard = LocalSoftwareKeyboardController.current
    var layout by remember { mutableStateOf<TextLayoutResult?>(null) }
    var focused by remember { mutableStateOf(false) }
    val scroll = rememberScrollState()
    val text = tab.value.text
    val lineStarts = remember(text) {
        buildList { add(0); text.forEachIndexed { i, char -> if (char == '\n') add(i + 1) } }
    }
    val highlight = remember(query) { VisualTransformation { input -> scriptSyntax(input.text, query) } }
    Column(modifier) {
        // Ancorada acima do código: nunca depende da última linha visível
        // do diálogo, que pode ficar sob um teclado alto em landscape.
        Row(
            Modifier.fillMaxWidth().background(IllusionTokens.glassBorder)
                .horizontalScroll(rememberScrollState()).padding(horizontal = 5.dp),
            horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically,
        ) {
            for (symbol in listOf("{", "}", "(", ")", ";", "=", ".")) key(symbol) {
                ScriptControl(symbol, modifier = Modifier.width(37.dp), label = "Inserir $symbol") {
                    tab.insert(symbol)
                    if (!focused) {
                        focus.requestFocus()
                        keyboard?.show()
                    }
                }
            }
            if (focused) ScriptControl("Ocultar teclado") { keyboard?.hide() }
            if (compactStatus.isNotBlank()) {
                Text(compactStatus, color = IllusionTokens.sapphireSoft, fontSize = 11.sp)
            }
        }
        BoxWithConstraints(Modifier.weight(1f).fillMaxWidth().clipToBounds().background(IllusionTokens.glass)) {
            val density = LocalDensity.current
            val viewportHeight = maxHeight
            val height = with(density) { viewportHeight.toPx() }
            val selection = tab.value.selection
            val jump = tab.jump
            LaunchedEffect(selection, height, layout, focused, jump) {
                val measured = layout ?: return@LaunchedEffect
                if ((!focused && jump == 0) || measured.layoutInput.text.text != tab.value.text || height <= 0) {
                    return@LaunchedEffect
                }
                runCatching {
                    val caret = measured.getCursorRect(selection.end.coerceIn(0, measured.layoutInput.text.length))
                    val current = scroll.value.toFloat()
                    val target = when {
                        caret.top < current -> floor(caret.top).toInt()
                        caret.bottom > current + height -> ceil(caret.bottom - height).toInt()
                        else -> scroll.value
                    }
                    if (target != scroll.value) scroll.scrollTo(target.coerceIn(0, scroll.maxValue))
                }.onFailure { scriptFailure(it) }
            }
            Row(Modifier.fillMaxSize()) {
                ScriptGutter(layout, lineStarts, { scroll.value }, tab.diagnostic?.line)
                Column(Modifier.weight(1f).fillMaxHeight().verticalScroll(scroll)) {
                    BasicTextField(
                        value = tab.value, onValueChange = { scriptEvent { tab.edit(it) } },
                        modifier = Modifier.fillMaxWidth().heightIn(min = viewportHeight)
                            .padding(horizontal = 8.dp).focusRequester(focus)
                            .onFocusChanged { focused = it.isFocused }
                            .semantics { contentDescription = "Código de ${tab.title}" },
                        textStyle = codeFont, cursorBrush = SolidColor(IllusionTokens.electric),
                        keyboardOptions = KeyboardOptions(autoCorrectEnabled = false),
                        visualTransformation = highlight, onTextLayout = { layout = it },
                    )
                }
            }
        }
        if (showDiagnostic) {
            val error = tab.diagnostic
            if (error == null) {
                Text("Sem diagnóstico para este texto. Use Verificar.", color = IllusionTokens.sapphireSoft,
                    fontSize = 11.sp, modifier = Modifier.padding(horizontal = 10.dp, vertical = 2.dp))
            } else {
                val location = if (error.line > 0) "Linha ${error.line} · " else ""
                val jumpModifier = if (error.line > 0) Modifier.clickable(role = Role.Button) {
                    scriptEvent { tab.goToLine(error.line) }
                } else Modifier
                Box(Modifier.fillMaxWidth().heightIn(max = 58.dp).background(IllusionTokens.danger.copy(alpha = .17f))
                    .then(jumpModifier).verticalScroll(rememberScrollState())) {
                    Text("$location${error.message}", color = IllusionTokens.textPrimary, fontSize = 12.sp,
                        modifier = Modifier.padding(horizontal = 10.dp, vertical = 4.dp))
                }
            }
        }

    }
}

@Composable
private fun ScriptGutter(
    layout: TextLayoutResult?, starts: List<Int>, offset: () -> Int, errorLine: Int?,
) {
    val measure = rememberTextMeasurer()
    Canvas(Modifier.width((22 + starts.size.toString().length * 7).dp).fillMaxHeight()
        .background(IllusionTokens.glassBorder).clipToBounds()) {
        val result = layout ?: return@Canvas
        if (result.lineCount == 0) return@Canvas
        val y = offset().toFloat()
        val from = result.getLineForVerticalPosition(y)
        val until = result.getLineForVerticalPosition(y + size.height)
        for (line in from..until) {
            val logical = starts.binarySearch(result.getLineStart(line))
            if (logical < 0) continue  // Só numera inícios de linha; wraps alinham sem duplicar números.
            val number = logical + 1
            val label = measure.measure(number.toString(), codeFont.copy(
                color = if (number == errorLine) IllusionTokens.warn else IllusionTokens.sapphireSoft,
                fontSize = 11.sp,
            ))
            drawText(label, topLeft = Offset(
                size.width - label.size.width - 6.dp.toPx(),
                result.getLineBaseline(line) - y - label.firstBaseline,
            ))
        }
    }
}

// Apresentação compatível com VoniHighlight.cpp; o parser e os diagnósticos ficam no motor.
private val scriptKeywords = setOf(
    "exist", "notexist", "option", "and", "stopand", "notoption", "repeat", "last", "with", "continue",
    "resume", "move", "linker", "to", "tyker", "central", "main", "on", "moment", "allmoments",
    "every", "after", "when", "v", "fn", "return", "true", "false", "@+",
)
private val scriptTokens = Regex("""//[^\r\n]*|/\*[\s\S]*?(?:\*/|\z)|"(?:\\[^\r\n]|[^"\\\r\n])*"?|[0-9]+(?:\.[0-9]+)?|[a-zA-Z_][a-zA-Z0-9_]*|@\+""")

private fun scriptSyntax(text: String, query: String): TransformedText = TransformedText(
    buildAnnotatedString {
        append(text)
        for (match in scriptTokens.findAll(text)) {
            val raw = match.value
            val color = when {
                raw.startsWith("/") -> IllusionTokens.textSecondary
                raw.startsWith('"') -> IllusionTokens.ok
                raw[0].isDigit() -> IllusionTokens.warn
                raw in scriptKeywords -> IllusionTokens.sapphireSoft
                raw[0] in 'A'..'Z' -> IllusionTokens.electric
                else -> continue
            }
            addStyle(SpanStyle(color = color), match.range.first, match.range.last + 1)
        }
        if (query.isNotEmpty()) {
            var start = 0
            repeat(512) {
                val next = text.indexOf(query, start, ignoreCase = true)
                if (next < 0) return@buildAnnotatedString
                start = next + query.length
                addStyle(SpanStyle(background = IllusionTokens.electric.copy(alpha = .27f)), next, start)
            }
        }
    },
    OffsetMapping.Identity,
)

@Composable
private fun ScriptFilePicker(workspace: ScriptWorkspaceState, picker: ScriptPicker, modifier: Modifier, compact: Boolean) {
    if (picker.creating) {
        val initial = listOf(picker.dir, "novo.voni").filter { it.isNotBlank() }.joinToString("/")
        var path by remember(initial) { mutableStateOf(initial) }
        val keyboard = LocalSoftwareKeyboardController.current
        val create = { keyboard?.hide(); workspace.createFile(path) }
        Column(modifier.fillMaxWidth().verticalScroll(rememberScrollState()).padding(horizontal = 10.dp)) {
            if (!compact) Text("Novo script · caminho no projeto", color = IllusionTokens.textPrimary,
                modifier = Modifier.padding(vertical = 5.dp))
            Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                ScriptInput(path, { path = it }, "Caminho do novo script", Modifier.weight(1f),
                    keyboardOptions = KeyboardOptions(imeAction = ImeAction.Done, autoCorrectEnabled = false),
                    keyboardActions = KeyboardActions(onDone = { scriptEvent { create() } }))
                ScriptControl("Criar e abrir", enabled = path.isNotBlank() && !workspace.busy, action = create)
                ScriptControl("Voltar", enabled = !workspace.busy) { workspace.choose(picker.handle, picker.dir) }
            }
        }
        return
    }
    Column(modifier.fillMaxWidth().padding(horizontal = 10.dp)) {
        Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
            Text(
                if (picker.dir.isEmpty()) "Projeto" else "Projeto / ${picker.dir}",
                modifier = Modifier.weight(1f).horizontalScroll(rememberScrollState()),
                color = IllusionTokens.sapphireSoft, fontSize = 12.sp,
            )
            if (picker.dir.isNotEmpty()) {
                ScriptControl("Pasta superior", enabled = !workspace.busy) {
                    workspace.choose(picker.handle, picker.dir.substringBeforeLast('/', ""))
                }
            }
            ScriptControl("Voltar", enabled = !workspace.busy) { workspace.cancelPicker() }
        }
        if (!workspace.busy && workspace.entries.isEmpty()) {
            val failed = workspace.listingFailed
            Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                Text(
                    if (failed) "Não foi possível abrir esta pasta do projeto." else "Sem pastas ou ficheiros .voni.",
                    color = if (failed) IllusionTokens.danger else IllusionTokens.textPrimary,
                    fontSize = 13.sp,
                    modifier = Modifier.weight(1f),
                )
                ScriptControl("Tentar de novo") { workspace.choose(picker.handle, picker.dir) }
            }
        }
        LazyColumn(Modifier.fillMaxWidth().weight(1f)) {
            items(workspace.entries, key = { it.rel }) { entry ->
                val title = if (entry.isDir) "${entry.name} /" else entry.name
                ScriptControl(title, modifier = Modifier.fillMaxWidth(), enabled = !workspace.busy) {
                    if (entry.isDir) workspace.choose(picker.handle, entry.rel) else workspace.pick(entry.rel)
                }
            }
        }
    }
}

/** Script portion of the TIC inspector; keep the generic component props below it. */
@Composable
internal fun ScriptInspectorActions(handle: Long, component: TicComponent, workspace: ScriptWorkspaceState) {
    Column(Modifier.fillMaxWidth(), verticalArrangement = Arrangement.spacedBy(4.dp)) {
        Text("Ficheiro", fontSize = 12.sp, color = IllusionTokens.sapphireSoft)
        Text(component.scriptFile.ifEmpty {
            if (component.scriptHasSource) "Fonte interno na cena" else "Sem ficheiro associado"
        },
            fontSize = 13.sp, color = IllusionTokens.textPrimary)
        ScriptControl("Abrir no editor", Modifier.fillMaxWidth()) {
            workspace.openFor(handle, component.scriptDiagnostic)
        }
        ScriptControl("Escolher de Assets", Modifier.fillMaxWidth()) { workspace.choose(handle) }
        ScriptControl("Criar novo", Modifier.fillMaxWidth()) { workspace.create(handle) }
        if (component.scriptHasSource || component.scriptRunning) {
            key(handle) { ScriptRuntimeControl(handle, component.scriptRunning) }
        }
        Text("Variáveis exportadas", fontSize = 12.sp, color = IllusionTokens.sapphireSoft)
        if (component.scriptExports.isEmpty()) {
            Text("Nenhuma variável publicada.", color = IllusionTokens.textPrimary, fontSize = 12.sp)
        } else for (item in component.scriptExports) key(handle, item.name) {
            ScriptExportField(handle, item)
        }
    }
}

@Composable
private fun ScriptRuntimeControl(handle: Long, running: Boolean) {
    val scope = rememberCoroutineScope()
    var pending by remember { mutableStateOf(false) }
    var status by remember { mutableStateOf("") }
    ScriptControl(
        if (running) "Parar script" else "Executar fonte guardado",
        Modifier.fillMaxWidth(), enabled = !pending,
    ) {
        pending = true
        status = ""
        scope.launch {
            try {
                runCatching {
                    val result = EditorClient.requestFs(if (running) "scriptStop" else "scriptRun", "handle" to handle)
                    status = if (result.ok) {
                        result.data?.scriptDiagnostic()?.let { error ->
                            if (error.line > 0) "Linha ${error.line} · ${error.message}" else error.message
                        }.orEmpty()
                    } else result.err.orEmpty().ifBlank { "O motor recusou o pedido." }
                }.onFailure { status = scriptFailure(it) }
            } finally {
                pending = false
            }
        }
    }
    if (status.isNotEmpty()) Text(status, color = IllusionTokens.warn, fontSize = 12.sp)
}

@Composable
private fun ScriptExportField(handle: Long, item: ScriptExport) {
    val scope = rememberCoroutineScope()
    var draft by remember(item.value) { mutableStateOf(item.value) }
    var pending by remember { mutableStateOf(false) }
    var status by remember { mutableStateOf("") }
    val apply: (Any) -> Unit = { value ->
        pending = true
        status = ""
        scope.launch {
            try {
                runCatching {
                    val result = EditorClient.requestFs("scriptSetExport", "handle" to handle,
                        "name" to item.name, "value" to value)
                    if (!result.ok) status = result.err.orEmpty().ifBlank { "O motor recusou a alteração." }
                }.onFailure { status = scriptFailure(it) }
            } finally {
                pending = false
            }
        }
    }
    Text(item.name, color = IllusionTokens.textPrimary, fontSize = 12.sp)
    if (!item.writable || item.type !in listOf("bool", "number", "string")) {
        Text(item.value.ifEmpty { "—" } + " · só leitura", color = IllusionTokens.sapphireSoft, fontSize = 12.sp)
    } else if (item.type == "bool") {
        Switch(item.value.equals("true", true), onCheckedChange = { value -> scriptEvent { apply(value) } },
            enabled = !pending, modifier = Modifier.semantics { contentDescription = item.name })
    } else {
        ScriptInput(draft, { draft = it }, item.name, Modifier.fillMaxWidth(),
            keyboardOptions = KeyboardOptions(
                keyboardType = if (item.type == "number") KeyboardType.Decimal else KeyboardType.Text,
                autoCorrectEnabled = false,
            ))
        ScriptControl("Aplicar", modifier = Modifier.fillMaxWidth(), enabled = !pending && draft != item.value) {
            if (item.type == "number") {
                val number = draft.trim().replace(',', '.').toDoubleOrNull()?.takeIf(Double::isFinite)
                if (number == null) status = "Introduza um número válido." else apply(number)
            } else apply(draft)
        }
    }
    if (status.isNotEmpty()) Text(status, color = IllusionTokens.warn, fontSize = 12.sp)
}

@Composable
private fun ScriptControl(
    text: String,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
    label: String? = null,
    action: () -> Unit,
) {
    Box(
        modifier.heightIn(min = 30.dp).clip(controlShape).background(IllusionTokens.glass)
            .then(if (label != null) Modifier.semantics { contentDescription = label } else Modifier)
            .clickable(enabled = enabled, role = Role.Button) { scriptEvent(action) }
            .padding(horizontal = 7.dp, vertical = 4.dp),
        contentAlignment = Alignment.Center,
    ) {
        Text(text, fontSize = 12.sp, color = if (enabled) IllusionTokens.textPrimary else IllusionTokens.textSecondary)
    }
}

@Composable
private fun ScriptInput(
    value: String,
    onChange: (String) -> Unit,
    label: String,
    modifier: Modifier,
    keyboardOptions: KeyboardOptions = KeyboardOptions.Default,
    keyboardActions: KeyboardActions = KeyboardActions.Default,
) {
    BasicTextField(
        value, { scriptEvent { onChange(it) } },
        modifier.heightIn(min = 30.dp).clip(controlShape).background(IllusionTokens.glass)
            .border(1.dp, IllusionTokens.glassBorder, controlShape).semantics { contentDescription = label },
        textStyle = codeFont, singleLine = true, cursorBrush = SolidColor(IllusionTokens.electric),
        keyboardOptions = keyboardOptions, keyboardActions = keyboardActions,
        decorationBox = { inner ->
            Box(Modifier.fillMaxWidth().padding(horizontal = 7.dp, vertical = 4.dp), contentAlignment = Alignment.CenterStart) {
                if (value.isEmpty()) Text(label, color = IllusionTokens.textSecondary, fontSize = 12.sp)
                inner()
            }
        },
    )
}
