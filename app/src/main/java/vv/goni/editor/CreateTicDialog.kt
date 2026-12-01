package vv.goni.editor

// ILLUSION 1.1.0 (STAGE 1.1) — O DIÁLOGO DE CRIAÇÃO DE TIC.
//
// A DESCOBERTA REAL (o pedido do dono: «the interface must expose all of
// them, provided they are actually registered and creatable»): a lista
// vem do CATÁLOGO publicado pela ENGINE (o snapshot — os PresetKind
// + o especial Camera), NUNCA de uma tabela hardcodada na UI (a 1.0.0
// escondia PlayerBody3D/CharacterBody3D/StaticBody3D e o «Camera» estava
// PARTIDO — mandava um preset inexistente à bridge).
//
//   · a PESQUISA filtra por nome/label/descrição;
//   · as CATEGORIAS (física/render/cena/ambiente/efeitos/clima/…) agrupam;
//   · cada entrada com o ÍCONE, o NOME e a DESCRIÇÃO do que cria;
//   · a criação fala com a MESMA engine (o createTic da bridge).

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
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
import androidx.compose.ui.unit.dp

/**
 * O diálogo «Criar TIC» — pesquisa + categorias + descrições, alimentado
 * PELO CATÁLOGO DA ENGINE (a fonte única: se a engine ganha um preset, a
 * UI mostra-o NO PRÓXIMO SNAPSHOT sem tocar em código da UI).
 */
@Composable
fun CreateTicDialog(
    presets: List<PresetInfo>,
    onDismiss: () -> Unit,
) {
    var query by remember { mutableStateOf("") }
    var sendFailed by remember { mutableStateOf(false) }

    // os grupos por categoria (a ordem de apresentação; as categorias
    // desconhecidas aparecem NO FIM — a engine manda, a UI organiza)
    val order = listOf(
        "física", "render", "iluminação", "cena", "ambiente", "efeitos", "clima",
        "áudio", "animação", "gameplay", "essencial", "ui",
    )
    val needle = query.trim()
    val filtered = presets.distinctBy { it.name }.filter { p ->
        p.name.contains(needle, true) || p.label.contains(needle, true) || p.desc.contains(needle, true)
    }
    val groups = filtered
        .groupBy { it.cat }
        .toList()
        .sortedBy { (cat, _) -> order.indexOf(cat).let { if (it < 0) 99 else it } }

    EditorAlertDialog(
        onDismissRequest = { runCatching(onDismiss) },
        containerColor = IllusionTokens.glassStrong,
        title = { Text("Criar TIC", color = IllusionTokens.sapphireSoft) },
        text = {
            Column {
                OutlinedTextField(
                    value = query,
                    onValueChange = {
                        query = it
                        sendFailed = false
                    },
                    singleLine = true,
                    label = { Text("pesquisar (${presets.size} tipos)") },
                    leadingIcon = {
                        Icon(
                            IllusionIcons.search,
                            contentDescription = null,
                            modifier = Modifier.size(17.dp),
                        )
                    },
                    textStyle = MaterialTheme.typography.labelMedium,
                    modifier = Modifier.fillMaxWidth(),
                )
                // o vazio da pesquisa é HONESTO (não é a cena vazia)
                if (filtered.isEmpty()) {
                    Text(
                        "nenhum tipo de TIC casa com «$query»",
                        style = MaterialTheme.typography.bodySmall,
                        color = IllusionTokens.textDisabled,
                        modifier = Modifier.padding(vertical = 16.dp),
                    )
                }
                if (sendFailed) {
                    Text(
                        "Não foi possível enviar o pedido à engine.",
                        style = MaterialTheme.typography.bodySmall,
                        color = IllusionTokens.warn,
                    )
                }
                LazyColumn(
                    Modifier
                        // 1.2.4.1 (a lista colapsada no C33 paisagem 800x360):
                        // heightIn(max=420) SOZINHO é wrap-content — no slot
                        // `text` do M3 (que o editorFloatingHeight já espreme
                        // para ~288dp: 80% da janela − a folga da barra), a
                        // sobra depois do campo chegava a 0 e a lista não
                        // media NADA. O weight(fill=false) dá à lista TODO o
                        // espaço que sobra (o padrão PROVADO do
                        // AddComponentDialog — a lista gémea nunca colapsou),
                        // com o teto de 420 a manter o look de sempre em
                        // ecrãs altos.
                        .weight(1f, fill = false)
                        .heightIn(max = 420.dp)
                        .padding(top = 6.dp),
                ) {
                    groups.forEach { (cat, list) ->
                        item(key = EditorRowType.PresetCategory.key(cat)) {
                            Text(
                                cat.uppercase(),
                                style = MaterialTheme.typography.labelSmall,
                                color = IllusionTokens.textSecondary,
                                modifier = Modifier.padding(
                                    top = 10.dp, bottom = 2.dp, start = 2.dp,
                                ),
                            )
                        }
                        items(list, key = { EditorRowType.Preset.key(it.name) }) { p ->
                            PresetRow(preset = p, onClick = {
                                runCatching {
                                    sendFailed = !EditorClient.sendChecked("createTic", "preset" to p.name)
                                    if (!sendFailed) onDismiss()
                                }.onFailure { sendFailed = true }
                            })
                        }
                    }
                }
            }
        },
        confirmButton = {},
        dismissButton = {
            TextButton(onClick = { runCatching(onDismiss) }) { Text("Cancelar") }
        },
    )
}

/** Uma linha de preset (o ícone + o nome + a descrição do que cria). */
@Composable
private fun PresetRow(preset: PresetInfo, onClick: () -> Unit) {
    Row(
        Modifier
            .fillMaxWidth()
            .heightIn(min = 54.dp)
            .clip(RoundedCornerShape(12.dp))
            .clickable(onClick = onClick)
            .padding(horizontal = 6.dp, vertical = 6.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        Icon(
            kindIcon(preset.icon),
            contentDescription = preset.name,
            tint = IllusionTokens.sapphire,
            modifier = Modifier.size(20.dp),
        )
        Column(Modifier.weight(1f)) {
            Text(
                if (preset.special) "${preset.label} · especial" else preset.label,
                style = MaterialTheme.typography.labelLarge,
                color = IllusionTokens.textPrimary,
            )
            Text(
                preset.desc,
                style = MaterialTheme.typography.bodySmall,
                color = IllusionTokens.textSecondary,
            )
        }
    }
}
