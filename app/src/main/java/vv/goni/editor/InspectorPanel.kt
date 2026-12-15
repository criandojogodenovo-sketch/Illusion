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
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.defaultMinSize
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Slider
import androidx.compose.material3.SliderDefaults
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.dp
import androidx.compose.runtime.rememberCoroutineScope
import kotlinx.coroutines.launch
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
                        // 1.2.19 (Bloco G) — o CATÁLOGO DE ASSETS do picker
                        // (a MESMA lista do seletor C++, publicada pela engine)
                        assets = snap.assets,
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
    assets: AssetsCatalog,
    collapsed: Set<String>,
    scripts: ScriptWorkspaceState?,
    onAnimation: (() -> Unit)?,
    onToggleComponent: (String) -> Unit,
) {
    var name by remember(insp.name) { mutableStateOf(insp.name) }
    Column(
        Modifier.fillMaxWidth().padding(horizontal = 12.dp, vertical = 4.dp),
        verticalArrangement = Arrangement.spacedBy(3.dp),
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

    // 1.2.10 (FASE 3.2) — a VISIBILIDADE como SECÇÃO RECOLHÍVEL no TOPO do
    // corpo (a ordem do mockup: Visibilidade antes dos componentes; o
    // toggle Sim/Não continua o MESMO comando setTicVisible de sempre)
    CollapsibleSection(
        title = "Visibilidade",
        collapsed = "Visibilidade" in collapsed,
        onToggle = { onToggleComponent("Visibilidade") },
    ) {
        Column(Modifier.fillMaxWidth().padding(horizontal = 12.dp, vertical = 2.dp)) {
            OutlinedButton(
                onClick = {
                    runCatching {
                        EditorClient.send(
                            "setTicVisible",
                            "handle" to insp.handle,
                            "visible" to !insp.visible,
                        )
                    }
                },
                modifier = Modifier.fillMaxWidth(),
            ) {
                Text(
                    if (insp.visible) "sim" else "não",
                    modifier = Modifier.semantics { contentDescription = "visível" },
                )
            }
        }
    }

    SectionTitle("Componentes")
    AddComponentAction(insp, catalog)
    insp.components.forEach { comp ->
        key(comp.name) {
            ComponentSection(
                comp = comp,
                handle = insp.handle,
                assets = assets,
                scripts = scripts,
                onAnimation = onAnimation,
                collapsed = comp.name in collapsed,
                onToggle = { onToggleComponent(comp.name) },
                // 1.2.10 — o estado das SUB-SECÇÕES (a «Material» vive na
                // MESMA tabela `collapsed` do painel: sobrevive à seleção)
                sectionsCollapsed = collapsed,
                onToggleSection = onToggleComponent,
                onRemove = {
                    EditorClient.detachComponent(insp.handle, comp.name)
                },
            )
        }
    }

    // 1.2.4.4 — o pedido do dono: a secção Script TEM de existir para o
    // Player e o TIC vazio (PROVADO no código: o scriptAttach RECUSA sem o
    // componente — «Escolhe um TIC com componente Script», ScriptBridge —
    // e a secção só nascia COM o componente: um TIC fresco ficava sem a
    // porta em silêncio). Quando falta o componente, a secção nasce com a
    // PORTA (o attach); anexado, o fluxo inteiro (Escolher/Criar/Abrir)
    // aparece no sítio de sempre, na recomposição seguinte.
    if (insp.components.none { it.name == "Script" }) {
        key("script-attach") {
            val scope = rememberCoroutineScope()
            Column(
                Modifier.fillMaxWidth().padding(horizontal = 12.dp, vertical = 2.dp),
                verticalArrangement = Arrangement.spacedBy(3.dp),
            ) {
                FieldCaption("V.ONI")
                OutlinedButton(
                    onClick = {
                        // o attachComponent é SUSPEND (o mesmo caminho do
                        // «Adicionar componente» — o resultado volta pelo
                        // attachResults); o scope do compose local resolve
                        scope.launch {
                            runCatching {
                                EditorClient.attachComponent(insp.handle, "Script")
                            }
                        }
                    },
                    modifier = Modifier.fillMaxWidth(),
                ) { Text("Anexar componente Script") }
            }
        }
    }

    // O motor publica o Transform em inspector.t, fora da lista de componentes.
    // Um TIC sem Transform não oferece a edição de valores de fallback.
    if (insp.hasTransform) {
        // 1.2.10 (FASE 3.2) — o TRANSFORM como SECÇÃO RECOLHÍVEL NO FIM (a
        // ordem do mockup: Visibilidade → componentes → Transform; o estado
        // persiste na tabela `collapsed` com a chave «Transform»)
        CollapsibleSection(
            title = "Transform",
            collapsed = "Transform" in collapsed,
            onToggle = { onToggleComponent("Transform") },
        ) {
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
    assets: AssetsCatalog,
    scripts: ScriptWorkspaceState?,
    onAnimation: (() -> Unit)?,
    collapsed: Boolean,
    onToggle: () -> Unit,
    sectionsCollapsed: Set<String>,
    onToggleSection: (String) -> Unit,
    onRemove: () -> Unit,
) {
    var confirmRemove by remember { mutableStateOf(false) }

    Column(
        Modifier
            .fillMaxWidth()
            .padding(horizontal = 12.dp, vertical = 2.dp),
    ) {
        // O cabeçalho cresce com o nome; não o reduz a uma linha.
        Row(
            Modifier
                .fillMaxWidth()
                .heightIn(min = 32.dp),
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
            // 1.2.19 (Bloco G · a fase de paridade) — O IMPORT DO HEIGHTMAP
            // do TerrenoComp (o print do dono «não dá para importar
            // terreno»): o seletor SAF → o PNG decodifica e aplica à grelha
            // pela engine (o resample bilinear; a amplitude em unidades de
            // mundo; o undo entra pelo TicSnap do terreno)
            if (comp.name == "TerrenoComp") {
                TerrainHeightmapActions(handle)
            }
            // 1.3.2 (AUDITORIA-TPS §4 · «o gap real: o HDRI») — O IMPORT DO
            // HDRI do WorldEnvironment no Compose: o prop «hdri» da reflexão
            // continua SÓ DE LEITURA (a amostra mostra o ref); o IMPORT é
            // que faltava (vivia só no navegador do editor C++)
            if (comp.name == "Environment") {
                EnvHdriActions(handle)
            }
            // 1.2.10 (FASE 3.2) — a SUB-SECÇÃO «MATERIAL» do MeshRenderer: o
            // caption «Material» da 1.2.4.3 promove-se a secção recolhível
            // (o MESMO agrupamento do mockup do dono — os 5 SLOTS de
            // textura debaixo do componente; NENHUMA prop sai, o estado
            // persiste na tabela `collapsed` com a chave «Material»)
            if (comp.name == "MeshRenderer") {
                comp.props.filter { it.id !in MeshMaterialPropIds }.forEach { p ->
                    key(p.id) {
                        ComponentProperty(
                            prop = p,
                            handle = handle,
                            comp = comp.name,
                            assets = assets,
                            // 1.2.4.3 — o AVISO honesto do campo RUNTIME (não
                            // grava por DESENHO: o estado de reprodução não é
                            // trabalho; a UI nunca mais falha em silêncio)
                            runtime = runtimeProp(comp.name, p.id),
                        )
                    }
                }
                val materialProps = comp.props.filter { it.id in MeshMaterialPropIds }
                if (materialProps.isNotEmpty()) {
                    CollapsibleSection(
                        title = "Material",
                        collapsed = "Material" in sectionsCollapsed,
                        onToggle = { onToggleSection("Material") },
                    ) {
                        Column(
                            Modifier.fillMaxWidth().padding(horizontal = 12.dp, vertical = 2.dp),
                            verticalArrangement = Arrangement.spacedBy(3.dp),
                        ) {
                            materialProps.forEach { p ->
                                key(p.id) {
                                    ComponentProperty(
                                        prop = p,
                                        handle = handle,
                                        comp = comp.name,
                                        assets = assets,
                                        runtime = runtimeProp(comp.name, p.id),
                                    )
                                }
                            }
                        }
                    }
                }
            } else {
                comp.props.forEach { p ->
                    key(p.id) {
                        ComponentProperty(
                            prop = p,
                            handle = handle,
                            comp = comp.name,
                            assets = assets,
                            // 1.2.4.3 — o AVISO honesto do campo RUNTIME (não
                            // grava por DESENHO: o estado de reprodução não é
                            // trabalho; a UI nunca mais falha em silêncio)
                            runtime = runtimeProp(comp.name, p.id),
                        )
                    }
                }
            }
        }
    }

    // a remoção COM CONFIRMAÇÃO (a regra da casa)
    if (confirmRemove) {
        EditorAlertDialog(
            onDismissRequest = { confirmRemove = false },
            containerColor = IllusionTokens.elevated,
            title = { Text("Remover «${comp.label}»?") },
            text = { Text("O componente será removido deste TIC.") },
            confirmButton = {
                TextButton(onClick = {
                    runCatching {
                        onRemove()
                        confirmRemove = false
                    }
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
// 1.3.4 (a linha TPS): o «hp agora» da VIDA junta-se ao playing da
// Animação no selo RUNTIME (não grava por desenho — o aviso honesto
// na legenda; o gate R-078 afere o par)
private fun runtimeProp(compName: String, id: String): Boolean =
    (compName == "AnimationPlayer" && id == "playing") ||
    (compName == "HealthComp" && id == "hp")

@Composable
private fun ComponentProperty(
    prop: PropInfo,
    handle: Long,
    comp: String,
    assets: AssetsCatalog,
    runtime: Boolean = false,
) {
    var sendFailed by remember(prop.value) { mutableStateOf(false) }
    fun commit(value: Any): Boolean {
        val queued = runCatching { EditorClient.setComponentProp(handle, comp, prop.id, value) }
            .getOrDefault(false)
        sendFailed = !queued
        return queued
    }
    Column(
        Modifier
            .fillMaxWidth()
            .padding(vertical = 2.dp),
        verticalArrangement = Arrangement.spacedBy(3.dp),
    ) {
        // 1.2.4.3 — o selo RUNTIME (não grava por desenho) na legenda:
        // o dono SABE antes de editar, nunca depois à sorte
        FieldCaption(
            when {
                !prop.writable -> "${prop.key} · só leitura"
                runtime -> "${prop.key} · runtime (não grava)"
                else -> prop.key
            }
        )
        when {
            !prop.writable -> Text(
                text = prop.choices.firstOrNull { it.id == prop.value }?.label ?: prop.value,
                style = MaterialTheme.typography.bodySmall,
                color = IllusionTokens.textPrimary,
                modifier = Modifier.fillMaxWidth(),
            )
            prop.type == "b" -> OutlinedButton(
                onClick = { commit(prop.value != "sim") },
                modifier = Modifier.fillMaxWidth(),
            ) {
                Text(
                    prop.value,
                    color = if (prop.value == "sim") IllusionTokens.ok else IllusionTokens.textPrimary,
                    modifier = Modifier.semantics { contentDescription = prop.key },
                )
            }
            prop.type == "e" -> ChoiceField(prop, ::commit)
            // 1.2.19 (Bloco G · a fase de paridade): o ASSET é UM PICKER —
            // o print do dono «não consigo atribuir a malha importada ao
            // Player» morre aqui: a lista vem da ENGINE (o catálogo do
            // seletor C++) e a atribuição vai pela FONTE ÚNICA (o
            // applyAssetPick da engine — bind + fit + slots + undo)
            prop.type == "t" && assetPickSemantics(comp, prop.id) != null ->
                AssetField(prop, handle, comp, assets)
            prop.type == "t" || prop.type == "s" -> {
                var text by remember(prop.value) { mutableStateOf(prop.value) }
                InspectorField(
                    label = prop.key,
                    value = text,
                    onValueChange = { text = it },
                    onApply = if (text.isNotBlank() && text.trim() != prop.value) {
                        { commit(text.trim()) }
                    } else null,
                )
            }
            prop.type == "a" -> ArrayField(prop, linearRgb = prop.linear, commit = ::commit)
            else -> NumField(prop, ::commit)
        }
        if (sendFailed) {
            Text(
                "Não foi possível enviar à engine.",
                style = MaterialTheme.typography.bodySmall,
                color = IllusionTokens.warn,
            )
        }
    }
}

@Composable
private fun ChoiceField(prop: PropInfo, commit: (Any) -> Boolean) {
    var open by remember { mutableStateOf(false) }
    Box(Modifier.fillMaxWidth()) {
        OutlinedButton(
            onClick = { runCatching { open = true } },
            modifier = Modifier.fillMaxWidth().semantics { contentDescription = prop.key },
        ) {
            Text(
                prop.choices.firstOrNull { it.id == prop.value }?.label ?: prop.value,
                modifier = Modifier.weight(1f),
                color = IllusionTokens.sapphireSoft,
            )
            Icon(IllusionIcons.chevronDown, contentDescription = null, modifier = Modifier.size(16.dp))
        }
        DropdownMenu(expanded = open, onDismissRequest = { open = false }) {
            prop.choices.forEach { choice ->
                key(choice.id) {
                    DropdownMenuItem(
                        text = { Text(choice.label) },
                        enabled = choice.id != prop.value,
                        onClick = {
                            runCatching {
                                commit(choice.id)
                                open = false
                            }
                        },
                    )
                }
            }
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

/** Sem ícone no interior: o valor fica com toda a largura e pode quebrar linhas.
 * 1.3.6 — O CAMPO COMPACTO: o contentPadding denso (6dp vertical — o M3
 * empurrava ~56dp por campo) e o defaultMinSize de 32dp trazem o campo
 * para a BANDA 32-36dp da escala de densidade (o print do dono 1.3.4:
 * «os campos demasiado grandes» — o M3 empurrava ~56dp por campo e o
 * Inspector de 800×360dp mostrava UMA propriedade e meia). O M3 da casa
 * (1.3.0) NÃO expõe contentPadding no OutlinedTextField (o parâmetro
 * nasceria na M3 1.4+ — o run 49513747471 provou): o campo segue o MOLDE
 * da casa (o CanvaField da 1.2.22 — o BasicTextField no vidro). */
@Composable
private fun InspectorField(
    label: String,
    value: String,
    onValueChange: (String) -> Unit,
    keyboardType: KeyboardType = KeyboardType.Text,
    invalid: Boolean = false,
    onApply: (() -> Unit)? = null,
    modifier: Modifier = Modifier,
) {
    val contentPadding = PaddingValues(
        horizontal = IllusionDims.spaceSm,
        vertical = IllusionDims.spaceXs + 2.dp,
    )
    Box(
        modifier
            .fillMaxWidth()
            .defaultMinSize(minHeight = IllusionDims.rowCompact)
            .clip(RoundedCornerShape(IllusionDims.cornerSm))
            .background(
                if (invalid) IllusionTokens.danger.copy(alpha = 0.10f)
                else IllusionTokens.panelAlt,
            )
            .border(
                IllusionDims.hairline,
                if (invalid) IllusionTokens.danger else IllusionTokens.hairline,
                RoundedCornerShape(IllusionDims.cornerSm),
            ),
        contentAlignment = Alignment.CenterStart,
    ) {
        BasicTextField(
            value = value,
            onValueChange = onValueChange,
            singleLine = true,
            textStyle = MaterialTheme.typography.bodySmall.copy(
                color = IllusionTokens.textPrimary,
            ),
            keyboardOptions = KeyboardOptions(keyboardType = keyboardType, imeAction = ImeAction.Done),
            modifier = Modifier
                .fillMaxWidth()
                .padding(contentPadding)
                .semantics { contentDescription = label },
        )
    }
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
    commit: (Any) -> Boolean,
) {
    var text by remember(prop.value) { mutableStateOf(prop.value) }
    val edited = text != prop.value
    val parsed = inspectorDecimal(text)
    val invalid = edited && (parsed == null || parsed !in prop.min..prop.max)

    InspectorField(
        label = prop.key,
        value = text,
        onValueChange = { text = it },
        keyboardType = KeyboardType.Decimal,
        invalid = invalid,
        onApply = if (edited && parsed != null) {
            {
                val clamped = parsed.coerceIn(prop.min, prop.max)
                if (commit(clamped) && clamped == prop.value.toDoubleOrNull()) text = prop.value
            }
        } else null,
    )
}

/** O commit viaja com o vetor inteiro (o contrato do setComponentProp). */
@Composable
private fun ArrayField(prop: PropInfo, linearRgb: Boolean, commit: (Any) -> Boolean) {
    // 1.2.18 (Bloco F · a fase de paridade): a prop HEX é O SELETOR DE COR —
    // a amostra + os sliders Matiz/Saturação/Luminosidade/Opacidade + o hex
    // compacto (os 4 campos RGBA de largura inteira do print do dono «os
    // campos de cor são GIGANTES» morrem aqui)
    if (prop.hex && prop.numbers().size >= 3) {
        ColorField(prop, linearRgb, commit)
        return
    }
    val original = remember(prop.value) { prop.value.split(",").map(String::trim) }
    var texts by remember(original) { mutableStateOf(original) }
    var edited by remember(original) { mutableStateOf(false) }

    texts.forEachIndexed { i, text ->
        val axis = (if (prop.hex) "RGBA" else "XYZW").getOrNull(i)?.toString() ?: "${i + 1}"
        key(i) {
            FieldCaption(axis)
            InspectorField(
                label = "${prop.key} $axis",
                value = text,
                onValueChange = { v ->
                    texts = texts.toMutableList().also { it[i] = v }
                    edited = true
                },
                keyboardType = KeyboardType.Decimal,
                invalid = edited && inspectorDecimal(text)?.let { it in prop.min..prop.max } != true,
            )
        }
    }
    if (edited && texts != original) {
        val values = texts.mapNotNull(::inspectorDecimal)
        if (values.isNotEmpty() && values.size == texts.size) {
            ApplyInspectorField(prop.key, onApply = {
                if (commit(values.map { it.coerceIn(prop.min, prop.max) })) edited = false
            })
        }
    }
}

// ---------------------------------------------------------------------------
// 1.2.18 (Bloco F) — O SELETOR DE COR COMPACTO: a amostra grande + o hex
// num campo só + os 4 sliders (o ESPAÇO dos sliders é o sRGB de EXIBIÇÃO;
// a prop `linear` diz que a ENGINE guarda LINEAR — a ponte vive no ColorMath
// com a curva sRGB exata). O commit viaja SÓ no fim do arrasto/Apply (o
// molde do PropSlider da aba Áudio — nunca um spam à bridge por frame).
// ---------------------------------------------------------------------------

/** o estado do seletor: o HSL + o alfa no espaço de EXIBIÇÃO (sRGB). */
private data class ColorPick(val h: Float, val s: Float, val l: Float, val a: Float)

/** os bytes sRGB de exibição duma prop (a ponte linear→sRGB quando calha). */
private fun displayOf(nums: List<Double>, linear: Boolean): FloatArray = floatArrayOf(
    (if (linear) linearToSrgb(nums.getOrElse(0) { 1.0 }.toFloat())
     else nums.getOrElse(0) { 1.0 }.toFloat()).coerceIn(0f, 1f),
    (if (linear) linearToSrgb(nums.getOrElse(1) { 1.0 }.toFloat())
     else nums.getOrElse(1) { 1.0 }.toFloat()).coerceIn(0f, 1f),
    (if (linear) linearToSrgb(nums.getOrElse(2) { 1.0 }.toFloat())
     else nums.getOrElse(2) { 1.0 }.toFloat()).coerceIn(0f, 1f),
)

@Composable
private fun ColorField(prop: PropInfo, linearRgb: Boolean, commit: (Any) -> Boolean) {
    val nums = prop.numbers()
    // o alfa existe quando o VALOR publica 4 componentes (a tabela da
    // bridge lê vec3/vec4 SEMPRE completos — o tamanho é autoritativo)
    val hasAlpha = nums.size > 3
    var pick by remember(prop.value) {
        val d = displayOf(nums, linearRgb)
        val hsl = rgbToHsl(d[0], d[1], d[2])
        val a = nums.getOrElse(3) { 1.0 }.toFloat().coerceIn(0f, 1f)
        mutableStateOf(ColorPick(hsl[0], hsl[1], hsl[2], a))
    }
    var hexText by remember(prop.value) {
        val d = displayOf(nums, linearRgb)
        mutableStateOf(formatHexColor(d[0], d[1], d[2],
            nums.getOrElse(3) { 1.0 }.toFloat().coerceIn(0f, 1f)))
    }
    var hexEdited by remember(prop.value) { mutableStateOf(false) }
    var hexInvalid by remember(prop.value) { mutableStateOf(false) }

    // o vetor do COMMIT de um pick (a engine guarda LINEAR quando a prop
    // diz; o tamanho honra o da prop — 3 sem alfa, 4 com) — PURO para o
    // callback ler o estado VIVO na hora do commit
    fun engineValuesOf(p: ColorPick): List<Double> {
        val rgbNow = hslToRgb(p.h, p.s, p.l)
        val base: List<Double> = if (linearRgb) {
            rgbNow.map { srgbToLinear(it).toDouble() }
        } else {
            rgbNow.map { it.toDouble() }
        }
        return if (hasAlpha) base + p.a.toDouble() else base
    }
    fun commitPick() {
        runCatching { commit(engineValuesOf(pick)) }
    }
    fun hexOf(p: ColorPick): String {
        val r = hslToRgb(p.h, p.s, p.l)
        return formatHexColor(r[0], r[1], r[2], if (hasAlpha) p.a else 1f)
    }

    // a cor de EXIBIÇÃO corrente (sRGB — o que a amostra mostra)
    val rgb = hslToRgb(pick.h, pick.s, pick.l)
    val display = Color(rgb[0], rgb[1], rgb[2], if (hasAlpha) pick.a else 1f)
    // o MATIZ puro (a faixa do slider «caminha o arco-íris»)
    val hue = hslToRgb(pick.h, 1f, 0.5f)

    Column(Modifier.fillMaxWidth()) {
        // a AMOSTRA + o HEX compacto (uma linha — o print «campos enormes»)
        Row(
            Modifier.fillMaxWidth(),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Box(
                Modifier
                    .size(28.dp)
                    .clip(CircleShape)
                    .background(display)
                    .semantics { contentDescription = "cor ${prop.key}" },
            )
            Spacer(Modifier.width(8.dp))
            InspectorField(
                label = "hex ${prop.key}",
                value = hexText,
                onValueChange = { v ->
                    hexText = v
                    hexEdited = v.trim() != hexOf(pick)
                    hexInvalid = false
                },
                keyboardType = KeyboardType.Text,
                invalid = hexInvalid,
                onApply = if (hexEdited) {
                    {
                        val p = parseHexColor(hexText)
                        if (p == null) {
                            hexInvalid = true
                        } else {
                            hexInvalid = false
                            hexEdited = false
                            val hsl = rgbToHsl(p[0], p[1], p[2])
                            pick = ColorPick(hsl[0], hsl[1], hsl[2], p[3])
                            hexText = formatHexColor(p[0], p[1], p[2], p[3])
                            commitPick()
                        }
                    }
                } else null,
                modifier = Modifier.weight(1f),
            )
        }
        if (hexInvalid) {
            Text(
                "Hex inválido — usa #RRGGBB ou #RRGGBBAA.",
                style = MaterialTheme.typography.labelSmall,
                color = IllusionTokens.warn,
            )
        }
        // os 4 SLIDERS (o commit SÓ no fim do arrasto — o molde do
        // PropSlider da aba Áudio; nunca um spam à bridge por frame)
        ColorSliderRow("Matiz", pick.h, 0f..360f, "%.0f°",
            track = Color(hue[0], hue[1], hue[2]), onDone = { commitPick() }) { v ->
            pick = pick.copy(h = v)
            hexText = hexOf(pick)
            hexEdited = false
        }
        ColorSliderRow("Saturação", pick.s, 0f..1f, "%.0f%%",
            track = display, onDone = { commitPick() }) { v ->
            pick = pick.copy(s = v)
            hexText = hexOf(pick)
            hexEdited = false
        }
        ColorSliderRow("Luminosidade", pick.l, 0f..1f, "%.0f%%",
            track = display, onDone = { commitPick() }) { v ->
            pick = pick.copy(l = v)
            hexText = hexOf(pick)
            hexEdited = false
        }
        if (hasAlpha) {
            ColorSliderRow("Opacidade", pick.a, 0f..1f, "%.0f%%",
                track = display, onDone = { commitPick() }) { v ->
                pick = pick.copy(a = v)
                hexText = hexOf(pick)
                hexEdited = false
            }
        }
    }
}

/** uma linha do seletor: o rótulo fixo + o slider + o valor (o commit no
 * fim do arrasto vive NO CHAMADOR — o onDone; a lambda FINAL é o onChange). */
@Composable
private fun ColorSliderRow(
    label: String,
    value: Float,
    range: ClosedFloatingPointRange<Float>,
    fmt: String,
    track: Color,
    onDone: () -> Unit,
    onChange: (Float) -> Unit,
) {
    Row(
        Modifier.fillMaxWidth(),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(
            label,
            style = MaterialTheme.typography.labelSmall,
            color = IllusionTokens.textSecondary,
            modifier = Modifier.width(76.dp),
        )
        Slider(
            value = value.coerceIn(range.start, range.endInclusive),
            onValueChange = { v -> runCatching { onChange(v) } },
            onValueChangeFinished = { runCatching(onDone) },
            valueRange = range,
            colors = SliderDefaults.colors(
                activeTrackColor = track,
                inactiveTrackColor = IllusionTokens.panelAlt,
            ),
            modifier = Modifier
                .weight(1f)
                .defaultMinSize(minHeight = 32.dp),
        )
        Text(
            String.format(Locale.ROOT, fmt, value),
            style = MaterialTheme.typography.labelSmall,
            color = IllusionTokens.textPrimary,
            modifier = Modifier.width(40.dp),
        )
    }
}

private fun inspectorDecimal(text: String): Double? =
    text.trim().replace(',', '.').toDoubleOrNull()?.takeIf(Double::isFinite)

/**
 * 1.2.10 (FASE 3.2) — os SLOTS DE TEXTURA da sub-secção «Material» do
 * MeshRenderer (os 5 que a bridge publica sob o caption da 1.2.4.3: o
 * albedo/normal/rugosidade/emissivo/oclusão — NENHUMA prop sai do
 * Inspector; o agrupamento é o do mockup do dono).
 */
private val MeshMaterialPropIds = setOf(
    "tex", "texNormal", "texMetalRough", "texEmissive", "texOcclusion",
)

@Composable
internal fun PanelHeader(title: String, action: (@Composable () -> Unit)? = null) {
    // 1.2.0 — O CABEÇALHO FORTE: a barra de acento + o título em CAIXA com
    // o peso certo (a 1.1.0 era UM rótulo despido de 13sp na cor do painel
    // — «o título do inspector sem contraste» do dono; a barra de 3dp do
    // safira liga o painel à identidade e separa a REGIÃO da toolbar)
    // 1.3.6 — a altura mínima desce ao rowStd (34dp — a banda 32-36 da
    // escala de densidade; era o rowH de 40 do print «grande demais»)
    Row(
        Modifier
            .fillMaxWidth()
            .heightIn(min = IllusionDims.rowStd)
            .background(IllusionTokens.panelAlt)
            .padding(horizontal = IllusionDims.spaceMd),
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
            .padding(horizontal = 12.dp, vertical = 2.dp),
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
        Modifier.fillMaxWidth().padding(horizontal = 12.dp, vertical = 4.dp),
        verticalArrangement = Arrangement.spacedBy(3.dp),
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

// ---------------------------------------------------------------------------
// 1.2.19 (Bloco G · a fase de paridade) — O PICKER DE ASSETS DO INSPECTOR
//
// O print do dono (C33 1.2.9): «não consigo atribuir a malha importada ao
// Player» — a prop de asset era UM CAMPO DE TEXTO desde a 1.2.13. Agora:
//   · a LISTA vem da ENGINE (o objeto aditivo "assets" do snapshot — a
//     MESMA do seletor C++; a UI nunca hardcodifica);
//   · o MeshRenderer atribui pela FONTE ÚNICA (o op assetAssign → o
//     applyAssetPick da engine: o bind REAL + o fit + os 5 slots GTB1 +
//     o undo — nunca um caminho escrito às escondidas);
//   · o TerrenoComp escreve a REF pela tabela de reflexão (o renderer
//     resolve texPath por frame — o caminho É o dado);
//   · o clip de áudio FICA no texto honesto (a aba Áudio é a porta dele).
// ---------------------------------------------------------------------------

/** A semântica de pick de UMA prop de asset (null = sem picker). */
private data class AssetPick(
    val kind: String,        // "mesh" | "texture"
    val slot: Int,           // 0..4 (só texture)
    val viaAssign: Boolean,  // true = assetAssign (FONTE ÚNICA); false = setComponentProp
)

private fun assetPickSemantics(comp: String, propId: String): AssetPick? = when {
    comp == "MeshRenderer" && propId == "mesh" -> AssetPick("mesh", 0, true)
    comp == "MeshRenderer" && propId == "tex" -> AssetPick("texture", 0, true)
    comp == "MeshRenderer" && propId == "texNormal" -> AssetPick("texture", 1, true)
    comp == "MeshRenderer" && propId == "texMetalRough" -> AssetPick("texture", 2, true)
    comp == "MeshRenderer" && propId == "texEmissive" -> AssetPick("texture", 3, true)
    comp == "MeshRenderer" && propId == "texOcclusion" -> AssetPick("texture", 4, true)
    // o renderer do terreno resolve texPath AO DESENHAR (main.cpp:450) —
    // o caminho É o dado; o setComponentProp da tabela de reflexão basta
    comp == "TerrenoComp" &&
        (propId == "tex" || propId == "tex2" || propId == "tex3" || propId == "tex4") ->
        AssetPick("texture", 0, false)
    else -> null
}

@Composable
private fun AssetField(
    prop: PropInfo,
    handle: Long,
    comp: String,
    assets: AssetsCatalog,
) {
    val pick = assetPickSemantics(comp, prop.id) ?: return
    val scope = rememberCoroutineScope()
    var open by remember(prop.id) { mutableStateOf(false) }
    var feedback by remember(prop.id, prop.value) { mutableStateOf<String?>(null) }
    var busy by remember(prop.id, prop.value) { mutableStateOf(false) }

    fun apply(rel: String) {
        open = false
        busy = true
        feedback = null
        scope.launch {
            runCatching {
                if (pick.viaAssign) {
                    EditorClient.assignAsset(handle, pick.kind, pick.slot, rel)
                } else {
                    val queued = EditorClient.setComponentProp(handle, comp, prop.id, rel)
                    if (!queued) "A ponte não aceitou o pedido." else null
                }
            }.onSuccess { err -> feedback = err }
                .onFailure { feedback = "Não foi possível comunicar com a engine." }
            busy = false
        }
    }

    Column(Modifier.fillMaxWidth()) {
        OutlinedButton(
            onClick = { runCatching { open = true } },
            enabled = !busy,
            modifier = Modifier.fillMaxWidth().semantics { contentDescription = prop.key },
        ) {
            Text(
                prop.value,
                modifier = Modifier.weight(1f),
                color = IllusionTokens.sapphireSoft,
            )
            Icon(IllusionIcons.chevronDown, contentDescription = null, modifier = Modifier.size(16.dp))
        }
        feedback?.let {
            Text(
                it,
                style = MaterialTheme.typography.bodySmall,
                color = IllusionTokens.warn,
            )
        }
    }

    if (open) {
        val entries = buildList {
            if (pick.kind == "mesh") {
                add("(nenhum)" to "")
                add("cubo" to "cube")
                assets.meshes.forEach { add(it to it) }
            } else {
                add("(sem)" to "")
                assets.textures.forEach { add(it to it) }
            }
        }
        AssetPickerDialog(
            title = prop.key,
            entries = entries,
            current = prop.value,
            emptyHint = if (pick.kind == "mesh") {
                "Sem malhas importadas — importe um glb/fbx/obj na aba Assets."
            } else {
                "Sem texturas importadas — importe um png/jpg na aba Assets."
            },
            onPick = ::apply,
            onDismiss = { open = false },
        )
    }
}

@Composable
private fun AssetPickerDialog(
    title: String,
    entries: List<Pair<String, String>>,
    current: String,
    emptyHint: String,
    onPick: (String) -> Unit,
    onDismiss: () -> Unit,
) {
    EditorAlertDialog(
        onDismissRequest = { runCatching(onDismiss) },
        title = { Text(title) },
        text = {
            Column(
                Modifier
                    .fillMaxWidth()
                    .heightIn(max = 360.dp)
                    .verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(4.dp),
            ) {
                if (entries.size <= 1) {
                    Text(
                        emptyHint,
                        style = MaterialTheme.typography.bodySmall,
                        color = IllusionTokens.textSecondary,
                    )
                }
                entries.forEach { (label, rel) ->
                    key(rel) {
                        OutlinedButton(
                            onClick = { runCatching { onPick(rel) } },
                            modifier = Modifier.fillMaxWidth(),
                        ) {
                            Text(
                                label,
                                modifier = Modifier.weight(1f),
                                color = if (rel.isNotEmpty() && rel == current) {
                                    IllusionTokens.ok
                                } else {
                                    IllusionTokens.textPrimary
                                },
                            )
                        }
                    }
                }
            }
        },
        confirmButton = {},
        dismissButton = {
            TextButton(onClick = { runCatching(onDismiss) }) { Text("Fechar") }
        },
    )
}

// ---------------------------------------------------------------------------
// 1.3.2 (AUDITORIA-TPS §4 · «o gap real: o HDRI») — O IMPORT DO HDRI do
// WorldEnvironment: o seletor SAF (o MESMO pickProjectImport das abas) →
// o op envHdri (o NÚCLEO PARTILHADO do browserImportHdri da engine: copia
// para textures/hdri_*.png, escreve o hdriPath + o ambient da MÉDIA CPU —
// «no Compose não se conseguia importar um HDRI»)
// ---------------------------------------------------------------------------
@Composable
private fun EnvHdriActions(handle: Long) {
    val ctx = LocalContext.current
    val scope = rememberCoroutineScope()
    var msg by remember(handle) { mutableStateOf<String?>(null) }
    var busy by remember(handle) { mutableStateOf(false) }

    Column(
        Modifier.fillMaxWidth().padding(vertical = 2.dp),
        verticalArrangement = Arrangement.spacedBy(3.dp),
    ) {
        OutlinedButton(
            onClick = {
                runCatching {
                    val activity = ctx.animEditorActivity()
                    when {
                        activity == null ->
                            msg = "Não foi possível abrir o seletor de ficheiros."
                        else -> {
                            busy = true
                            msg = null
                            activity.pickProjectImport { path, _, failure ->
                                when {
                                    failure != null -> { msg = failure; busy = false }
                                    path != null -> scope.launch {
                                        runCatching {
                                            EditorClient.importEnvHdri(handle, path)
                                        }.onSuccess { err -> msg = err }
                                            .onFailure {
                                                msg = "Não foi possível comunicar com a engine."
                                            }
                                        busy = false
                                    }
                                    else -> busy = false
                                }
                            }
                        }
                    }
                }.onFailure { msg = "Não foi possível abrir o seletor." }
            },
            enabled = !busy,
            modifier = Modifier.fillMaxWidth(),
        ) { Text(if (busy) "A importar…" else "Importar HDRI (PNG equirect)…") }
        msg?.let {
            Text(
                it,
                style = MaterialTheme.typography.bodySmall,
                color = IllusionTokens.warn,
            )
        }
    }
}

// ---------------------------------------------------------------------------
// 1.2.19 (Bloco G) — O IMPORT DO HEIGHTMAP do TerrenoComp: o seletor SAF
// (o MESMO pickProjectImport das abas) → o op terrainHeightmap (o PNG
// decodifica e aplica à grelha pela engine; a amplitude em unidades de
// mundo; o undo entra pelo TicSnap do terreno)
// ---------------------------------------------------------------------------
@Composable
private fun TerrainHeightmapActions(handle: Long) {
    val ctx = LocalContext.current
    val scope = rememberCoroutineScope()
    var amp by rememberSaveable { mutableStateOf("8") }
    var msg by remember(handle) { mutableStateOf<String?>(null) }
    var busy by remember(handle) { mutableStateOf(false) }
    val ampVal = amp.trim().toFloatOrNull()?.takeIf { it.isFinite() && it > 0f }

    Column(
        Modifier.fillMaxWidth().padding(vertical = 2.dp),
        verticalArrangement = Arrangement.spacedBy(3.dp),
    ) {
        FieldCaption("amplitude do heightmap")
        InspectorField(
            label = "amplitude",
            value = amp,
            onValueChange = { amp = it },
            keyboardType = KeyboardType.Number,
            invalid = amp.isNotBlank() && ampVal == null,
            onApply = null,
        )
        OutlinedButton(
            onClick = {
                runCatching {
                    val activity = ctx.animEditorActivity()
                    when {
                        activity == null ->
                            msg = "Não foi possível abrir o seletor de ficheiros."
                        ampVal == null ->
                            msg = "A amplitude tem de ser um número maior que zero."
                        else -> {
                            busy = true
                            msg = null
                            activity.pickProjectImport { path, _, failure ->
                                when {
                                    failure != null -> { msg = failure; busy = false }
                                    path != null -> scope.launch {
                                        runCatching {
                                            EditorClient.importTerrainHeightmap(
                                                handle, path, ampVal)
                                        }.onSuccess { err -> msg = err }
                                            .onFailure {
                                                msg = "Não foi possível comunicar com a engine."
                                            }
                                        busy = false
                                    }
                                    else -> busy = false
                                }
                            }
                        }
                    }
                }.onFailure { msg = "Não foi possível abrir o seletor." }
            },
            enabled = !busy,
            modifier = Modifier.fillMaxWidth(),
        ) { Text(if (busy) "A importar…" else "Importar heightmap…") }
        msg?.let {
            Text(
                it,
                style = MaterialTheme.typography.bodySmall,
                color = IllusionTokens.warn,
            )
        }
    }
}
