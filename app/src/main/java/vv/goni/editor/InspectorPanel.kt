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
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Icon
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.foundation.clickable

/** o painel do Inspector (o dock direito / o drawer do estreito). */
@Composable
fun InspectorPanel(snap: EditorSnapshot, modifier: Modifier = Modifier) {
    val insp = snap.inspector

    // O viewport é a altura do dock/gaveta; tanto os campos como o vazio
    // podem crescer e fazer scroll sem encolher com o painel.
    Column(
        modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState())
            .padding(bottom = 12.dp),
    ) {
        PanelHeader("Inspector")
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
            return@Column
        }

        var name by remember(insp.handle) { mutableStateOf(insp.name) }
        // as secções de componente COLAPSADAS (por nome — sobrevive à seleção)
        var collapsed by rememberSaveable { mutableStateOf(setOf<String>()) }

        // o NOME (editável — a engine renomeia de verdade)
        OutlinedTextField(
            value = name,
            onValueChange = { name = it },
            singleLine = true,
            label = { Text("nome") },
            modifier = Modifier
                .fillMaxWidth()
                .padding(horizontal = 12.dp, vertical = 6.dp),
            keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Text),
            trailingIcon = {
                if (name.isNotBlank() && name != insp.name) {
                    Icon(
                        IllusionIcons.rename,
                        contentDescription = "aplicar nome",
                        tint = IllusionTokens.sapphire,
                        modifier = Modifier
                            .size(32.dp)
                            .clip(CircleShape)
                            .clickable {
                                EditorClient.send(
                                    "renameTic",
                                    "handle" to insp.handle,
                                    "name" to name.trim(),
                                )
                            }
                            .padding(6.dp),
                    )
                }
            },
        )

        // a VISIBILIDADE (o toggle real do TIC)
        Row(
            Modifier
                .fillMaxWidth()
                .height(IllusionDims.rowH)
                .padding(horizontal = 12.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Text(
                "visível",
                style = androidx.compose.material3.MaterialTheme.typography.bodyMedium,
                modifier = Modifier.weight(1f),
            )
            Icon(
                if (insp.visible) IllusionIcons.eye else IllusionIcons.eyeOff,
                contentDescription = "visível",
                tint = if (insp.visible) IllusionTokens.sapphire
                else IllusionTokens.textDisabled,
                modifier = Modifier
                    .size(34.dp)
                    .clip(CircleShape)
                    .clickable {
                        EditorClient.send(
                            "setTicVisible",
                            "handle" to insp.handle,
                            "visible" to !insp.visible,
                        )
                    }
                    .padding(7.dp),
            )
        }

        // o TRANSFORM (os 9 campos reais — commit por campo)
        SectionTitle("Transform")
        TransformRow("posição", listOf(
            "px" to insp.px, "py" to insp.py, "pz" to insp.pz,
        ), insp.handle)
        TransformRow("rotação °", listOf(
            "rx" to insp.rx, "ry" to insp.ry, "rz" to insp.rz,
        ), insp.handle)
        TransformRow("escala", listOf(
            "sx" to insp.sx, "sy" to insp.sy, "sz" to insp.sz,
        ), insp.handle)

        // os COMPONENTES (a edição real da 1.1.0)
        SectionTitle("Componentes")
        insp.components.forEach { comp ->
            ComponentSection(
                comp = comp,
                handle = insp.handle,
                collapsed = collapsed.contains(comp.name),
                onToggle = {
                    collapsed =
                        if (collapsed.contains(comp.name)) collapsed - comp.name
                        else collapsed + comp.name
                },
                onRemove = {
                    EditorClient.detachComponent(insp.handle, comp.name)
                },
            )
        }

        // o «+ componente» — o diálogo de DESCOBERTA (o catálogo da engine)
        var openAdd by remember { mutableStateOf(false) }
        Row(
            Modifier
                .fillMaxWidth()
                .height(44.dp)
                .padding(horizontal = 12.dp)
                .clip(CircleShape)
                .clickable { openAdd = true },
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(10.dp),
        ) {
            Icon(
                IllusionIcons.addTo,
                contentDescription = "adicionar componente",
                tint = IllusionTokens.sapphire,
                modifier = Modifier.size(22.dp),
            )
            Text(
                "Adicionar componente",
                style = androidx.compose.material3.MaterialTheme.typography.labelLarge,
                color = IllusionTokens.sapphire,
            )
        }
        if (openAdd) {
            AddComponentDialog(
                catalog = snap.catalogComponents,
                present = insp.components.map { it.name }.toSet(),
                handle = insp.handle,
                onDismiss = { openAdd = false },
            )
        }
    }
}

// ---------------------------------------------------------------------------
// UMA SECÇÃO DE COMPONENTE (o cabeçalho colapsa + as props editáveis)
// ---------------------------------------------------------------------------
@Composable
private fun ComponentSection(
    comp: TicComponent,
    handle: Long,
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
        // o cabeçalho: a seta + o rótulo + o − da remoção
        Row(
            Modifier
                .fillMaxWidth()
                .height(30.dp),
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
                style = androidx.compose.material3.MaterialTheme.typography.labelMedium,
                color = IllusionTokens.sapphireSoft,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
                modifier = Modifier.weight(1f),
            )
            // o − da remoção (o Transform NÃO sai — o corpo do TIC)
            if (comp.name != "Transform3D") {
                Text(
                    "−",
                    color = IllusionTokens.textSecondary,
                    modifier = Modifier
                        .size(28.dp)
                        .clip(CircleShape)
                        .clickable { confirmRemove = true }
                        .padding(horizontal = 10.dp, vertical = 4.dp),
                )
            }
        }
        if (!collapsed) {
            comp.props.forEach { p -> PropRow(prop = p, handle = handle, comp = comp.name) }
        }
    }

    // a remoção COM CONFIRMAÇÃO (a regra da casa)
    if (confirmRemove) {
        androidx.compose.material3.AlertDialog(
            onDismissRequest = { confirmRemove = false },
            containerColor = IllusionTokens.elevated,
            title = { Text("Remover «${comp.label}»?") },
            text = { Text("O componente sai do TIC (há desfazer no motor).") },
            confirmButton = {
                androidx.compose.material3.TextButton(onClick = {
                    onRemove()
                    confirmRemove = false
                }) { Text("Remover", color = IllusionTokens.danger) }
            },
            dismissButton = {
                androidx.compose.material3.TextButton(onClick = {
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
private fun PropRow(prop: PropInfo, handle: Long, comp: String) {
    Row(
        Modifier
            .fillMaxWidth()
            .height(30.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(
            prop.key,
            style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
            color = IllusionTokens.textSecondary,
            modifier = Modifier
                .width(96.dp)
                .padding(end = 6.dp),
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
        )
        if (!prop.writable) {
            // a LEITURA honesta (o valor + o selo «ro»)
            Text(
                prop.value,
                style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                color = IllusionTokens.textDisabled,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
                modifier = Modifier.weight(1f),
            )
            Text(
                "ro",
                style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                color = IllusionTokens.textDisabled.copy(alpha = 0.6f),
            )
        } else if (prop.type == "b") {
            // o BOOLEANO (o toggle sim/não)
            Text(
                prop.value,
                style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                color = if (prop.value == "sim") IllusionTokens.ok
                else IllusionTokens.textPrimary,
                modifier = Modifier
                    .weight(1f)
                    .clip(CircleShape)
                    .clickable {
                        EditorClient.setComponentProp(
                            handle, comp, prop.id,
                            prop.value != "sim",
                        )
                    }
                    .padding(vertical = 4.dp),
            )
        } else if (prop.type == "s") {
            // o TEXTO (o commit por campo — o trailing aplica)
            var text by remember(prop.value) { mutableStateOf(prop.value) }
            OutlinedTextField(
                value = text,
                onValueChange = { text = it },
                singleLine = true,
                textStyle = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Text),
                modifier = Modifier.weight(1f),
                trailingIcon = if (text != prop.value && text.isNotBlank()) {
                    {
                        Icon(
                            IllusionIcons.chevronRight,
                            contentDescription = "aplicar",
                            tint = IllusionTokens.sapphire,
                            modifier = Modifier
                                .size(24.dp)
                                .clip(CircleShape)
                                .clickable {
                                    EditorClient.setComponentProp(
                                        handle, comp, prop.id, text.trim(),
                                    )
                                }
                                .padding(4.dp),
                        )
                    }
                } else {
                    null
                },
            )
        } else if (prop.type == "a") {
            // o ARRAY (vec2/3/4: "a,b,c"): um mini-campo por componente
            ArrayField(prop = prop, handle = handle, comp = comp)
        } else {
            // o NÚMERO (o campo com o commit + os limites da engine)
            NumField(prop = prop, handle = handle, comp = comp)
        }
    }
}

/** o campo numérico (o commit por enter/trailing; os limites da engine). */
@Composable
private fun NumField(
    prop: PropInfo,
    handle: Long,
    comp: String,
    modifier: Modifier = Modifier,
) {
    var text by remember(prop.value) { mutableStateOf(prop.value) }
    var edited by remember(prop.id, handle) { mutableStateOf(false) }
    val parsed = text.trim().toDoubleOrNull()
    val invalid = edited && parsed == null
    val outOfRange = edited && parsed != null &&
        (parsed < prop.min - 1e-9 || parsed > prop.max + 1e-9)

    fun commitNow() {
        val v = text.trim().toDoubleOrNull() ?: return
        // a CLAMP visível (a engine RE-aplica clampFields na escrita — a
        // defesa vive nos dois lados; aqui é o feedback imediato)
        val clamped = v.coerceIn(prop.min, prop.max)
        EditorClient.setComponentProp(handle, comp, prop.id, clamped)
        edited = false
    }

    OutlinedTextField(
        value = text,
        onValueChange = {
            text = it
            edited = true
        },
        singleLine = true,
        isError = invalid || outOfRange,
        textStyle = androidx.compose.material3.MaterialTheme.typography.labelSmall,
        keyboardOptions = KeyboardOptions(
            keyboardType = KeyboardType.Number,
        ),
        modifier = modifier,
        placeholder = {
            if (invalid) {
                Text(
                    "número?",
                    style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                )
            }
        },
        trailingIcon = if (edited && !invalid) {
            {
                Icon(
                    IllusionIcons.chevronRight,
                    contentDescription = "aplicar",
                    // FORA DO INTERVALO: o âmbar avisa ANTES do commit (a
                    // engine clampa na escrita — aqui é o feedback imediato)
                    tint = if (outOfRange) IllusionTokens.warn
                    else IllusionTokens.sapphire,
                    modifier = Modifier
                        .size(24.dp)
                        .clip(CircleShape)
                        .clickable { commitNow() }
                        .padding(4.dp),
                )
            }
        } else {
            null
        },
    )
}

/** o campo de ARRAY (vec3/vec4): um mini-campo por componente; o commit
 *  viaja com o vetor INTEIRO (o contrato do setComponentProp). */
@Composable
private fun ArrayField(
    prop: PropInfo,
    handle: Long,
    comp: String,
    modifier: Modifier = Modifier,
) {
    val nums = prop.numbers()
    var texts by remember(prop.value) {
        mutableStateOf(nums.map { "%.3g".format(it) })
    }
    var edited by remember(prop.id, handle) { mutableStateOf(false) }

    fun commitNow() {
        val values = texts.mapNotNull { it.trim().toDoubleOrNull() }
        if (values.size == texts.size && values.isNotEmpty()) {
            // a clamp por componente (a engine RE-aplica as suas próprias)
            EditorClient.setComponentProp(
                handle, comp, prop.id,
                values.map { it.coerceIn(prop.min, prop.max) },
            )
            edited = false
        }
    }

    Row(
        modifier,
        horizontalArrangement = Arrangement.spacedBy(4.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        // o chip da cor (as props hex — o swatch do valor atual)
        if (prop.hex && nums.size >= 3) {
            Box(
                Modifier
                    .size(15.dp)
                    .clip(CircleShape)
                    .background(
                        androidx.compose.ui.graphics.Color(
                            nums[0].coerceIn(0.0, 1.0).toFloat(),
                            nums[1].coerceIn(0.0, 1.0).toFloat(),
                            nums[2].coerceIn(0.0, 1.0).toFloat(),
                            if (nums.size > 3) nums[3].coerceIn(0.0, 1.0).toFloat() else 1f,
                        ),
                    ),
            )
        }
        texts.forEachIndexed { i, t ->
            OutlinedTextField(
                value = t,
                onValueChange = { v ->
                    texts = texts.toMutableList().also { list -> list[i] = v }
                    edited = true
                },
                singleLine = true,
                textStyle = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                keyboardOptions = KeyboardOptions(
                    keyboardType = KeyboardType.Number,
                ),
                modifier = Modifier.weight(1f),
                trailingIcon = if (edited && i == texts.size - 1 &&
                    texts.all { it.trim().toDoubleOrNull() != null }) {
                    {
                        Icon(
                            IllusionIcons.chevronRight,
                            contentDescription = "aplicar",
                            tint = IllusionTokens.sapphire,
                            modifier = Modifier
                                .size(22.dp)
                                .clip(CircleShape)
                                .clickable { commitNow() }
                                .padding(4.dp),
                        )
                    }
                } else {
                    null
                },
            )
        }
    }
}

@Composable
internal fun PanelHeader(title: String) {
    // 1.2.0 — O CABEÇALHO FORTE: a barra de acento + o título em CAIXA com
    // o peso certo (a 1.1.0 era UM rótulo despido de 13sp na cor do painel
    // — «o título do inspector sem contraste» do dono; a barra de 3dp do
    // safira liga o painel à identidade e separa a REGIÃO da toolbar)
    Row(
        Modifier
            .fillMaxWidth()
            .height(IllusionDims.rowH)
            .background(IllusionTokens.panelAlt)
            .padding(horizontal = 12.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Box(
            Modifier
                .size(width = 3.dp, height = 16.dp)
                .clip(androidx.compose.foundation.shape.RoundedCornerShape(2.dp))
                .background(IllusionTokens.sapphire),
        )
        Text(
            title.uppercase(),
            style = androidx.compose.material3.MaterialTheme.typography.labelMedium,
            color = IllusionTokens.textPrimary,
            modifier = Modifier.padding(start = 8.dp),
        )
    }
}

@Composable
internal fun SectionTitle(title: String) {
    Text(
        title.uppercase(),
        style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
        color = IllusionTokens.textSecondary,
        modifier = Modifier
            .fillMaxWidth()
            .padding(horizontal = 12.dp, vertical = 6.dp),
    )
}

/**
 * UMA linha de transform (X/Y/Z): os três campos com commit por campo (o
 * foco perdido OU o enter manda o valor à engine; o snapshot seguinte
 * confirma — nunca um sucesso fingido).
 */
@Composable
private fun TransformRow(
    label: String,
    fields: List<Pair<String, Float>>,
    handle: Long,
) {
    Column(Modifier.padding(horizontal = 12.dp, vertical = 2.dp)) {
        Text(
            label,
            style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
            color = IllusionTokens.textSecondary,
        )
        Row(
            horizontalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            fields.forEach { (field, value) ->
                val text = remember(value) { mutableStateOf(fmt(value)) }
                var committed by remember(field, handle) { mutableStateOf(false) }
                OutlinedTextField(
                    value = text.value,
                    onValueChange = {
                        text.value = it
                        committed = false
                    },
                    singleLine = true,
                    label = { Text(field) },
                    textStyle = androidx.compose.material3.MaterialTheme
                        .typography.labelSmall,
                    keyboardOptions = KeyboardOptions(
                        keyboardType = KeyboardType.Number,
                    ),
                    modifier = Modifier.weight(1f),
                    trailingIcon = if (!committed &&
                        text.value.toFloatOrNull() != null &&
                        text.value.toFloatOrNull() != value
                    ) {
                        {
                            Icon(
                                IllusionIcons.chevronRight,
                                contentDescription = "aplicar",
                                tint = IllusionTokens.sapphire,
                                modifier = Modifier
                                    .size(26.dp)
                                    .clip(CircleShape)
                                    .clickable {
                                        commit(handle, field, text.value)
                                        committed = true
                                    }
                                    .padding(5.dp),
                            )
                        }
                    } else {
                        null
                    },
                )
            }
        }
    }
}

private fun commit(handle: Long, field: String, raw: String) {
    val v = raw.toFloatOrNull() ?: return
    EditorClient.send(
        "setTransform",
        "handle" to handle,
        "field" to field,
        "value" to v,
    )
}

private fun fmt(v: Float): String =
    if (v == v.toLong().toFloat()) "${v.toLong()}" else "%.2f".format(v)
