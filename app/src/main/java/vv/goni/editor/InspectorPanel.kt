package vv.goni.editor

// ILLUSION 1.1.0 (STAGE 1.1) — O INSPECTOR (as propriedades do TIC).
//
// O que é EDITÁVEL é REAL (a regra da casa: sem botões fingidos):
//   · o NOME (renameTic) e a VISIBILIDADE (setTicVisible);
//   · o TRANSFORM3D (pos/rot/escala — a convenção YXZ em GRAUS do
//     Inspector C++; cada commit manda o campo à engine e o mundo
//     recompõe no MESMO frame);
//   · OS COMPONENTES (a 1.1.0 — a EDIÇÃO REAL): cada secção colapsa,
//     cada propriedade EDITÁVEL traz os limites da engine (min/max/step
//     — as MESMAS clamps do Inspector C++; o commit manda o
//     setComponentProp e o snapshot seguinte CONFIRMA), o botão − remove
//     o componente (o detachComponent — o Transform é o corpo do TIC e a
//     engine recusa-o) e o «+ componente» abre o diálOGO DE DESCOBERTA
//     (as regras de dependência/uniqueness vivem NA ENGINE);
//   · as propriedades SÓ LEITURA vêm MARCADAS pela engine (w=0 — a UI
//     nunca finge edição; o mesh/textura/os scripts vivem nos fluxos
//     próprios das próximas etapas do ROADMAP).
//
// O vazio (sem seleção) é o estado HONESTO com convite.

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.dp
import java.util.Locale

/** O mesmo painel no dock, na gaveta ou na vista expandida. */
@Composable
internal fun InspectorPanel(
    snap: EditorSnapshot,
    modifier: Modifier = Modifier,
    onExpand: (() -> Unit)? = null,
    onCollapse: (() -> Unit)? = null,
    scripts: ScriptWorkspaceState? = null,
    onAnimation: (() -> Unit)? = null,
) {
    // As secções colapsadas (por nome) sobrevivem à seleção.
    var collapsed by rememberSaveable { mutableStateOf(setOf<String>()) }

    Column(modifier.fillMaxSize()) {
        // A ação de expandir/recolher não desaparece ao rolar propriedades.
        val action = onCollapse ?: onExpand
        PanelHeader(
            "Inspector",
            action = if (action != null) {
                {
                    TextButton(onClick = { runCatching(action) }) {
                        Text(if (onCollapse != null) "Recolher" else "Expandir")
                    }
                }
            } else null,
        )
        Column(
            modifier = Modifier
                .weight(1f)
                .fillMaxWidth()
                .verticalScroll(rememberScrollState())
                .padding(bottom = 12.dp),
        ) {
            val insp = snap.inspector
            if (insp == null) {
                HorizontalDividerColor()
                EmptyState(
                    icon = IllusionIcons.inspector,
                    title = "Sem seleção",
                    hint = "Escolha um TIC na Hierarquia",
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(horizontal = 12.dp, vertical = 16.dp),
                )
            } else {
                key(insp.handle) {
                    InspectorContents(
                        insp = insp,
                        catalog = snap.catalogComponents,
                        collapsed = collapsed,
                        scripts = scripts,
                        onAnimation = onAnimation,
                        onToggleComponent = { name ->
                            collapsed = if (name in collapsed) collapsed - name else collapsed + name
                        },
                    )
                }
            }
        }
    }
}

@Composable
private fun InspectorContents(
    insp: InspectorState,
    catalog: List<CompInfo>,
    collapsed: Set<String>,
    scripts: ScriptWorkspaceState?,
    onAnimation: (() -> Unit)?,
    onToggleComponent: (String) -> Unit,
) {
    var name by remember(insp.name) { mutableStateOf(insp.name) }
    Column(
        Modifier.fillMaxWidth().padding(horizontal = 12.dp, vertical = 6.dp),
        verticalArrangement = Arrangement.spacedBy(4.dp),
    ) {
        FieldCaption("nome")
        InspectorField(
            label = "nome",
            value = name,
            onValueChange = { name = it },
            onApply = if (name.isNotBlank() && name.trim() != insp.name) {
                {
                    EditorClient.send("renameTic", "handle" to insp.handle, "name" to name.trim())
                }
            } else null,
        )
    }

    Column(Modifier.fillMaxWidth().padding(horizontal = 12.dp, vertical = 6.dp)) {
        FieldCaption("visível")
        OutlinedButton(
            onClick = {
                EditorClient.send(
                    "setTicVisible",
                    "handle" to insp.handle,
                    "visible" to !insp.visible,
                )
            },
            modifier = Modifier.fillMaxWidth(),
        ) {
            Text(
                if (insp.visible) "sim" else "não",
                modifier = Modifier.semantics { contentDescription = "visível" },
            )
        }
    }

    SectionTitle("Componentes")
    AddComponentAction(insp, catalog)
    insp.components.forEach { comp ->
        key(comp.name) {
            ComponentSection(
                comp = comp,
                handle = insp.handle,
                scripts = scripts,
                onAnimation = onAnimation,
                collapsed = comp.name in collapsed,
                onToggle = { onToggleComponent(comp.name) },
                onRemove = {
                    EditorClient.detachComponent(insp.handle, comp.name)
                },
            )
        }
    }

    // O motor publica o Transform em inspector.t, fora da lista de componentes.
    // Um TIC sem Transform não oferece a edição de valores de fallback.
    if (insp.hasTransform) {
        SectionTitle("Transform")
        TransformFields("posição", listOf(
            "px" to insp.px, "py" to insp.py, "pz" to insp.pz,
        ), insp.handle)
        TransformFields("rotação °", listOf(
            "rx" to insp.rx, "ry" to insp.ry, "rz" to insp.rz,
        ), insp.handle)
        TransformFields("escala", listOf(
            "sx" to insp.sx, "sy" to insp.sy, "sz" to insp.sz,
        ), insp.handle)
    }
}

@Composable
private fun AddComponentAction(insp: InspectorState, catalog: List<CompInfo>) {
    // O catálogo continua com as regras de descoberta da engine.
    var openAdd by remember { mutableStateOf(false) }
    TextButton(
        onClick = { openAdd = true },
        modifier = Modifier.fillMaxWidth().padding(horizontal = 12.dp),
    ) {
        Icon(
            IllusionIcons.addTo,
            contentDescription = null,
            tint = IllusionTokens.sapphire,
            modifier = Modifier.size(22.dp),
        )
        Text(
            "Adicionar componente",
            style = MaterialTheme.typography.labelLarge,
            color = IllusionTokens.sapphire,
            modifier = Modifier.padding(start = 10.dp),
        )
    }
    if (openAdd) {
        AddComponentDialog(
            catalog = catalog,
            present = buildSet {
                insp.components.forEach { add(it.name) }
                if (insp.hasTransform) add("Transform3D")
            },
            handle = insp.handle,
            onDismiss = { openAdd = false },
        )
    }
}

// ---------------------------------------------------------------------------
// UMA SECÇÃO DE COMPONENTE (o cabeçalho colapsa + as props editáveis)
// ---------------------------------------------------------------------------
@Composable
private fun ComponentSection(
    comp: TicComponent,
    handle: Long,
    scripts: ScriptWorkspaceState?,
    onAnimation: (() -> Unit)?,
    collapsed: Boolean,
    onToggle: () -> Unit,
    onRemove: () -> Unit,
) {
    var confirmRemove by remember { mutableStateOf(false) }

    Column(
        Modifier
            .fillMaxWidth()
            .padding(horizontal = 12.dp, vertical = 3.dp),
    ) {
        // O cabeçalho cresce com o nome; não o reduz a uma linha.
        Row(
            Modifier
                .fillMaxWidth()
                .heightIn(min = 36.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(4.dp),
        ) {
            Icon(
                IllusionIcons.chevronDown,
                contentDescription = if (collapsed) "expandir" else "colapsar",
                tint = IllusionTokens.textSecondary,
                modifier = Modifier
                    .size(26.dp)
                    .clip(CircleShape)
                    .clickable(onClick = onToggle)
                    .padding(6.dp)
                    .graphicsLayer { rotationZ = if (collapsed) -90f else 0f },
            )
            Text(
                comp.label,
                style = MaterialTheme.typography.labelMedium,
                color = IllusionTokens.sapphireSoft,
                modifier = Modifier.weight(1f),
            )
            // O Transform NÃO sai: é o corpo do TIC.
            if (comp.name != "Transform3D") {
                IconButton(onClick = { confirmRemove = true }) {
                    Icon(
                        IllusionIcons.trash,
                        contentDescription = "Remover ${comp.label}",
                        tint = IllusionTokens.textSecondary,
                        modifier = Modifier.size(18.dp),
                    )
                }
            }
        }
        if (!collapsed) {
            if (comp.name == "Script" && scripts != null) {
                ScriptInspectorActions(handle, comp, scripts)
            }
            if (comp.name == "AnimationPlayer" && onAnimation != null) {
                OutlinedButton(
                    onClick = { runCatching(onAnimation) },
                    modifier = Modifier.fillMaxWidth(),
                ) { Text("Abrir timeline") }
            }
            comp.props.forEach { p ->
                key(p.id) { ComponentProperty(prop = p, handle = handle, comp = comp.name) }
            }
        }
    }

    // a remoção COM CONFIRMAÇÃO (a regra da casa)
    if (confirmRemove) {
        AlertDialog(
            onDismissRequest = { confirmRemove = false },
            containerColor = IllusionTokens.elevated,
            title = { Text("Remover «${comp.label}»?") },
            text = { Text("O componente sai do TIC (há desfazer no motor).") },
            confirmButton = {
                TextButton(onClick = {
                    onRemove()
                    confirmRemove = false
                }) { Text("Remover", color = IllusionTokens.danger) }
            },
            dismissButton = {
                TextButton(onClick = {
                    confirmRemove = false
                }) { Text("Cancelar") }
            },
        )
    }
}

// ---------------------------------------------------------------------------
// UMA PROPRIEDADE (número/bool/texto/array — o editável COM validação,
// o só-leitura MARCADO — a engine disse w=0, a UI não finge)
// ---------------------------------------------------------------------------
@Composable
private fun ComponentProperty(prop: PropInfo, handle: Long, comp: String) {
    Column(
        Modifier
            .fillMaxWidth()
            .padding(vertical = 4.dp),
        verticalArrangement = Arrangement.spacedBy(4.dp),
    ) {
        FieldCaption(if (prop.writable) prop.key else "${prop.key} · só leitura")
        when {
            !prop.writable -> Text(
                text = prop.value,
                style = MaterialTheme.typography.bodySmall,
                color = IllusionTokens.textPrimary,
                modifier = Modifier.fillMaxWidth(),
            )
            prop.type == "b" -> OutlinedButton(
                onClick = {
                    EditorClient.setComponentProp(handle, comp, prop.id, prop.value != "sim")
                },
                modifier = Modifier.fillMaxWidth(),
            ) {
                Text(
                    prop.value,
                    color = if (prop.value == "sim") IllusionTokens.ok else IllusionTokens.textPrimary,
                    modifier = Modifier.semantics { contentDescription = prop.key },
                )
            }
            prop.type == "s" -> {
                var text by remember(prop.value) { mutableStateOf(prop.value) }
                InspectorField(
                    label = prop.key,
                    value = text,
                    onValueChange = { text = it },
                    onApply = if (text.isNotBlank() && text.trim() != prop.value) {
                        { EditorClient.setComponentProp(handle, comp, prop.id, text.trim()) }
                    } else null,
                )
            }
            prop.type == "a" -> ArrayField(prop = prop, handle = handle, comp = comp)
            else -> NumField(prop = prop, handle = handle, comp = comp)
        }
    }
}

@Composable
private fun FieldCaption(label: String) {
    Text(
        label,
        style = MaterialTheme.typography.labelSmall,
        color = IllusionTokens.textSecondary,
        modifier = Modifier.fillMaxWidth(),
    )
}

/** Sem ícone no interior: o valor fica com toda a largura e pode quebrar linhas. */
@Composable
private fun InspectorField(
    label: String,
    value: String,
    onValueChange: (String) -> Unit,
    keyboardType: KeyboardType = KeyboardType.Text,
    invalid: Boolean = false,
    onApply: (() -> Unit)? = null,
) {
    OutlinedTextField(
        value = value,
        onValueChange = onValueChange,
        isError = invalid,
        textStyle = MaterialTheme.typography.bodySmall,
        keyboardOptions = KeyboardOptions(keyboardType = keyboardType, imeAction = ImeAction.Done),
        modifier = Modifier
            .fillMaxWidth()
            .semantics { contentDescription = label },
    )
    if (onApply != null) {
        ApplyInspectorField(label, onApply, warn = invalid)
    }
}

@Composable
private fun ApplyInspectorField(label: String, onApply: () -> Unit, warn: Boolean = false) {
    TextButton(
        onClick = onApply,
        modifier = Modifier.fillMaxWidth().semantics { contentDescription = "Aplicar $label" },
    ) {
        Text("Aplicar", color = if (warn) IllusionTokens.warn else IllusionTokens.sapphire)
    }
}

/** Campo numérico com escrita limitada ao intervalo indicado pela engine. */
@Composable
private fun NumField(
    prop: PropInfo,
    handle: Long,
    comp: String,
) {
    var text by remember(prop.value) { mutableStateOf(prop.value) }
    val edited = text != prop.value
    val parsed = text.trim().toDoubleOrNull()?.takeIf { it.isFinite() }
    val invalid = edited && (parsed == null || parsed !in prop.min..prop.max)

    InspectorField(
        label = prop.key,
        value = text,
        onValueChange = { text = it },
        keyboardType = KeyboardType.Number,
        invalid = invalid,
        onApply = if (edited && parsed != null) {
            {
                val clamped = parsed.coerceIn(prop.min, prop.max)
                EditorClient.setComponentProp(handle, comp, prop.id, clamped)
                if (clamped == prop.value.toDoubleOrNull()) text = prop.value
            }
        } else null,
    )
}

/** O commit viaja com o vetor inteiro (o contrato do setComponentProp). */
@Composable
private fun ArrayField(prop: PropInfo, handle: Long, comp: String) {
    val nums = prop.numbers()
    val original = remember(prop.value) { nums.map { "%.3g".format(Locale.ROOT, it) } }
    var texts by remember(original) { mutableStateOf(original) }
    var edited by remember(original) { mutableStateOf(false) }

    // o chip da cor (as props hex — o swatch do valor atual)
    if (prop.hex && nums.size >= 3) {
        Box(
            Modifier
                .size(15.dp)
                .clip(CircleShape)
                .background(
                    Color(
                        nums[0].coerceIn(0.0, 1.0).toFloat(),
                        nums[1].coerceIn(0.0, 1.0).toFloat(),
                        nums[2].coerceIn(0.0, 1.0).toFloat(),
                        if (nums.size > 3) nums[3].coerceIn(0.0, 1.0).toFloat() else 1f,
                    ),
                ),
        )
    }
    texts.forEachIndexed { i, text ->
        val axis = (if (prop.hex) "RGBA" else "XYZW").getOrNull(i)?.toString() ?: "${i + 1}"
        FieldCaption(axis)
        InspectorField(
            label = "${prop.key} $axis",
            value = text,
            onValueChange = { v ->
                texts = texts.toMutableList().also { it[i] = v }
                edited = true
            },
            keyboardType = KeyboardType.Number,
        )
    }
    if (edited && texts != original) {
        val values = texts.mapNotNull { it.trim().toDoubleOrNull()?.takeIf { v -> v.isFinite() } }
        if (values.isNotEmpty() && values.size == texts.size) {
            ApplyInspectorField(prop.key, onApply = {
                EditorClient.setComponentProp(handle, comp, prop.id, values.map {
                    it.coerceIn(prop.min, prop.max)
                })
                edited = false
            })
        }
    }
}

@Composable
internal fun PanelHeader(title: String, action: (@Composable () -> Unit)? = null) {
    // 1.2.0 — O CABEÇALHO FORTE: a barra de acento + o título em CAIXA com
    // o peso certo (a 1.1.0 era UM rótulo despido de 13sp na cor do painel
    // — «o título do inspector sem contraste» do dono; a barra de 3dp do
    // safira liga o painel à identidade e separa a REGIÃO da toolbar)
    Row(
        Modifier
            .fillMaxWidth()
            .heightIn(min = IllusionDims.rowH)
            .background(IllusionTokens.panelAlt)
            .padding(horizontal = 12.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Box(
            Modifier
                .size(width = 3.dp, height = 16.dp)
                .clip(RoundedCornerShape(2.dp))
                .background(IllusionTokens.sapphire),
        )
        Text(
            title.uppercase(),
            style = MaterialTheme.typography.labelMedium,
            color = IllusionTokens.textPrimary,
            modifier = Modifier.weight(1f).padding(start = 8.dp),
        )
        action?.invoke()
    }
}

@Composable
internal fun SectionTitle(title: String) {
    Text(
        title.uppercase(),
        style = MaterialTheme.typography.labelSmall,
        color = IllusionTokens.textSecondary,
        modifier = Modifier
            .fillMaxWidth()
            .padding(horizontal = 12.dp, vertical = 6.dp),
    )
}

/** Os eixos ficam empilhados, sem disputar largura ou ocultar dígitos. */
@Composable
private fun TransformFields(
    label: String,
    fields: List<Pair<String, Float>>,
    handle: Long,
) {
    Column(
        Modifier.fillMaxWidth().padding(horizontal = 12.dp, vertical = 6.dp),
        verticalArrangement = Arrangement.spacedBy(4.dp),
    ) {
        fields.forEach { (field, value) ->
            val caption = "$label ${field.last().uppercaseChar()}"
            FieldCaption(caption)
            var text by remember(value) { mutableStateOf(fmt(value)) }
            var edited by remember(value) { mutableStateOf(false) }
            val parsed = text.trim().toFloatOrNull()?.takeIf { it.isFinite() }
            InspectorField(
                label = caption,
                value = text,
                onValueChange = {
                    text = it
                    edited = true
                },
                keyboardType = KeyboardType.Number,
                invalid = edited && parsed == null,
                onApply = if (edited && parsed != null && parsed != value) {
                    {
                        EditorClient.send("setTransform", "handle" to handle, "field" to field, "value" to parsed)
                        edited = false
                    }
                } else null,
            )
        }
    }
}

private fun fmt(v: Float): String =
    if (v == v.toLong().toFloat()) "${v.toLong()}" else "%.2f".format(Locale.ROOT, v)
