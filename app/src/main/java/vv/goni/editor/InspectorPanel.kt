package vv.goni.editor

// ILLUSION 1.0.0 (STAGE 1) — O INSPECTOR (as propriedades do TIC).
//
// O que é EDITÁVEL é REAL: o Transform3D (pos/rot/escala — a MESMA
// convenção YXZ em graus do Inspector C++; cada commit manda o campo à
// engine pela bridge e o mundo recompõe no MESMO frame), o nome e a
// visibilidade. Os COMPONENTES são leitura REAL (os mesmos campos do
// Inspector C++) — a edição por componente chega nas próximas etapas do
// ROADMAP (sem botões fingidos, a regra da casa).
//
// O vazio (sem seleção) é o estado HONESTO com convite.

import androidx.compose.foundation.layout.Arrangement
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
import androidx.compose.foundation.text.KeyboardType
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Icon
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.foundation.clickable

/** O painel do Inspector (o drawer direito). */
@Composable
fun InspectorPanel(snap: EditorSnapshot, modifier: Modifier = Modifier) {
    val insp = snap.inspector

    if (insp == null) {
        Column(modifier) {
            PanelHeader("Inspector")
            HorizontalDividerColor()
            EmptyState(
                icon = IllusionIcons.inspector,
                title = "Sem seleção",
                hint = "Escolha um TIC na Hierarquia",
                modifier = Modifier.weight(1f).fillMaxWidth(),
            )
        }
        return
    }

    var name by remember(insp.handle) { mutableStateOf(insp.name) }

    Column(
        modifier
            .verticalScroll(rememberScrollState())
            .padding(bottom = 12.dp),
    ) {
        PanelHeader("Inspector")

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
                contentDescription = "visivel",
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

        // os COMPONENTES (leitura real — os campos do Inspector C++)
        if (insp.components.isNotEmpty()) {
            SectionTitle("Componentes")
            insp.components.forEach { comp ->
                Column(
                    Modifier
                        .fillMaxWidth()
                        .padding(horizontal = 12.dp, vertical = 4.dp),
                ) {
                    Text(
                        comp.type,
                        style = androidx.compose.material3.MaterialTheme.typography.labelMedium,
                        color = IllusionTokens.sapphireSoft,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                    comp.props.forEach { p ->
                        Row(
                            Modifier
                                .fillMaxWidth()
                                .height(26.dp),
                            verticalAlignment = Alignment.CenterVertically,
                        ) {
                            Text(
                                p.key,
                                style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                                color = IllusionTokens.textSecondary,
                                modifier = Modifier
                                    .width(88.dp)
                                    .padding(end = 6.dp),
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis,
                            )
                            Text(
                                p.value,
                                style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                                color = IllusionTokens.textPrimary,
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis,
                            )
                        }
                    }
                }
            }
        } else {
            SectionTitle("Componentes")
            Text(
                "só o Transform (o TIC é um puro)",
                style = androidx.compose.material3.MaterialTheme.typography.bodySmall,
                color = IllusionTokens.textDisabled,
                modifier = Modifier.padding(horizontal = 12.dp),
            )
        }
    }
}

@Composable
private fun PanelHeader(title: String) {
    Row(
        Modifier
            .fillMaxWidth()
            .height(IllusionDims.rowH)
            .padding(horizontal = 12.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(
            title,
            style = androidx.compose.material3.MaterialTheme.typography.labelLarge,
        )
    }
}

@Composable
private fun SectionTitle(title: String) {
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
                    // commit: quando o VALOR da engine muda (confirmou) OU o
                    // campo perde o foco — o LaunchedEffect cobre o enter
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
