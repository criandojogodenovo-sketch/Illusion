package vv.goni.editor

// ILLUSION 1.1.0 (STAGE 1.1) — O DIÁLOGO «ADICIONAR COMPONENTE».
//
// A DESCOBERTA REAL: a lista vem do CATÁLOGO publicado pela ENGINE (CADA
// entrada do ComponentRegistry — 17 hoje; uma futura APARECE sozinha no
// próximo snapshot), com as REGRAS DA PRÓPRIA ENGINE:
//   · attachable=false → FORA DE AÇÃO com o MOTIVO visível (o UiCanvas
//     deprecado, o Skeleton do import, a árvore de UI) — a UI não esconde,
//     EXPLICA;
//   · requires → a dependência (o TouchControls exige InputMap no MESMO
//     TIC — o chip acende se falta e o attach continua POSSÍVEL pela
//     engine que o RECUSA com o motivo na consola; a UI marca);
//   · já presente no TIC → DESABILITADO (a unicidade é do storage; o
//     attach duplicado é recusado pela engine — a UI previne).
//
// Tudo pela bridge (attachComponent) — NUNCA um componente só-de-UI.

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Icon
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
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp

/**
 * O diálogo de DESCOBERTA de componentes: pesquisa + categorias + as
 * regras da engine (attachable/requires/presente) — alimentado pelo
 * catálogo do snapshot.
 */
@Composable
fun AddComponentDialog(
    catalog: List<CompInfo>,
    present: Set<String>,
    handle: Long,
    onDismiss: () -> Unit,
) {
    var query by remember { mutableStateOf("") }

    val order = listOf(
        "essencial", "render", "física", "gameplay", "cena",
        "animação", "áudio", "ambiente", "efeitos", "ui", "outros",
    )
    val filtered = catalog.distinctBy { it.name }.filter { c ->
        query.isEmpty() ||
            c.name.contains(query, true) ||
            c.label.contains(query, true) ||
            c.desc.contains(query, true)
    }
    val groups = filtered
        .groupBy { it.cat }
        .toList()
        .sortedBy { (cat, _) -> order.indexOf(cat).let { if (it < 0) 99 else it } }

    AlertDialog(
        onDismissRequest = onDismiss,
        containerColor = IllusionTokens.elevated,
        title = { Text("Adicionar componente") },
        text = {
            Column {
                OutlinedTextField(
                    value = query,
                    onValueChange = { query = it },
                    singleLine = true,
                    label = { Text("pesquisar (${catalog.size} no registo)") },
                    leadingIcon = {
                        Icon(
                            IllusionIcons.search,
                            contentDescription = null,
                            modifier = Modifier.size(17.dp),
                        )
                    },
                    textStyle = androidx.compose.material3.MaterialTheme.typography.labelMedium,
                    modifier = Modifier.fillMaxWidth(),
                )
                if (filtered.isEmpty()) {
                    Text(
                        "nenhum componente casa com «$query»",
                        style = androidx.compose.material3.MaterialTheme.typography.bodySmall,
                        color = IllusionTokens.textDisabled,
                        modifier = Modifier.padding(vertical = 16.dp),
                    )
                }
                LazyColumn(
                    Modifier
                        .heightIn(max = 420.dp)
                        .padding(top = 6.dp),
                ) {
                    groups.forEach { (cat, list) ->
                        item(key = EditorRowType.ComponentCategory.key(cat)) {
                            Text(
                                cat.uppercase(),
                                style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                                color = IllusionTokens.textSecondary,
                                modifier = Modifier.padding(
                                    top = 10.dp, bottom = 2.dp, start = 2.dp,
                                ),
                            )
                        }
                        items(list, key = { EditorRowType.Component.key(it.name) }) { c ->
                            CompRow(
                                info = c,
                                alreadyPresent = present.contains(c.name),
                                depSatisfied = c.requires == null ||
                                    present.contains(c.requires),
                                onAdd = {
                                    EditorClient.attachComponent(handle, c.name)
                                    onDismiss()
                                },
                            )
                        }
                    }
                }
            }
        },
        confirmButton = {},
        dismissButton = {
            TextButton(onClick = onDismiss) { Text("Cancelar") }
        },
    )
}

/** Uma linha de componente (o nome + a descrição + as regras da engine). */
@Composable
private fun CompRow(
    info: CompInfo,
    alreadyPresent: Boolean,
    depSatisfied: Boolean,
    onAdd: () -> Unit,
) {
    val blocked = !info.attachable
    val missingDep = !depSatisfied

    // os três estados: ok (adiciona) · presente (desabilitado — a
    // unicidade é do storage) · bloqueado (o motivo da engine)
    val enabled = !blocked && !alreadyPresent
    Row(
        Modifier
            .fillMaxWidth()
            .height(56.dp)
            .clip(CircleShape)
            .clickable(enabled = enabled, onClick = onAdd)
            .padding(horizontal = 4.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        Icon(
            if (alreadyPresent) IllusionIcons.check
            else if (blocked) IllusionIcons.lock
            else IllusionIcons.addTo,
            contentDescription = info.name,
            tint = when {
                alreadyPresent -> IllusionTokens.ok
                blocked -> IllusionTokens.textDisabled
                else -> IllusionTokens.sapphire
            },
            modifier = Modifier.size(19.dp),
        )
        Column(Modifier.weight(1f)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(
                    info.label,
                    style = androidx.compose.material3.MaterialTheme.typography.labelLarge,
                    color = if (enabled) IllusionTokens.textPrimary
                    else IllusionTokens.textDisabled,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
                // a DEPENDÊNCIA visível (o TouchControls→InputMap)
                if (info.requires != null && enabled) {
                    Text(
                        " · requer ${depLabel(info.requires)}",
                        style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                        color = if (missingDep) IllusionTokens.warn
                        else IllusionTokens.textSecondary,
                        maxLines = 1,
                    )
                }
            }
            Text(
                when {
                    alreadyPresent -> "já presente neste TIC"
                    blocked -> (info.reason ?: "não attachable")
                    else -> info.desc
                },
                style = androidx.compose.material3.MaterialTheme.typography.bodySmall,
                color = if (enabled) IllusionTokens.textSecondary
                else IllusionTokens.textDisabled,
                maxLines = 2,
                overflow = TextOverflow.Ellipsis,
            )
        }
    }
}

/** o rótulo curto da dependência (o nome do registo → o da casa). */
private fun depLabel(dep: String): String = when (dep) {
    "InputMap" -> "Input"
    else -> dep
}

// a dependência lê-se do PRESENT real (os componentes DO TIC — o snapshot
// do inspector); a verificação FINAL é da engine, que recusa com o motivo
// na consola (a defesa em camadas da casa: a UI previne, a engine garante)
