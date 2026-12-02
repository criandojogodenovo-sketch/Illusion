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
// 1.2.4.2 (A LISTA QUE NÃO APARECIA NO C33 PAISAGEM 800x360dp): o diálogo
// deixou de viver no AlertDialog do M3 — o slot `text` dele pesa
// weight(1f, fill=false) e o conteúdo wrap-content dentro media a
// LazyColumn a 0dp quando a sobra depois do chrome era ≤ 0 (o
// «heightIn(max=420)» da 1.2.3 e o «weight(fill=false)» da 1.2.4.1 eram
// ESTRUTURALMENTE INERTES: um último filho com weight(fill=false) mede o
// mesmo que sem weight nenhum). A estrutura passa a ser a do gémeo que
// sempre funcionou (AddComponentDialog): o Dialog próprio com Surface de
// ALTURA DEFINIDA (fillMaxHeight dentro do sheetMax) e a lista com
// weight(1f, fill=true) — a fatia garantida — mais o chão
// heightIn(min=140dp) e imePadding (o teclado nunca cobre o diálogo). As
// medidas vão para o logcat (tag GoniDialog) dentro de runCatching — e
// o marcador ILLUSION-GATE-LISTA-0PX grita se alguma vez voltar a haver
// N itens numa lista de 0px.

import android.util.Log
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.ime
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import kotlin.math.roundToInt

/**
 * O diálogo «Criar TIC» — pesquisa + categorias + descrições, alimentado
 * PELO CATÁLOGO DA ENGINE (a fonte única: se a engine ganha um preset, a
 * UI mostra-o NO PRÓXIMO SNAPSHOT sem tocar em código da UI). A altura da
 * lista é garantida POR ESTRUTURA (Surface de altura definida +
 * weight(fill=true) + o chão heightIn(min=140dp)): nunca mais um
 * wrap-content a medir 0dp no C33 paisagem (800x360dp). As medidas vão
 * para o logcat (tag GoniDialog) dentro de runCatching.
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
    val itemCount = groups.sumOf { it.second.size }
    val density = LocalDensity.current

    // o IME lido NO CONTEXTO COMPOSABLE (o getter de WindowInsets.ime é
    // @Composable — dentro do onSizeChanged não compila); a recomposição
    // ao abrir/fechar o teclado refresca o valor capturado
    val imePx = WindowInsets.ime.getBottom(density)

    // A VIGIA (as contagens): o logcat diz SEMPRE quantos presets entraram
    // e quantos sobreviveram ao filtro — mesmo quando a altura não muda,
    // a contagem revela se os itens se perdem no filtro (runCatching:
    // logar nunca pode partir o diálogo).
    LaunchedEffect(presets.size, filtered.size, itemCount) {
        runCatching {
            Log.i(
                "GoniDialog",
                "criarTIC contagem presets=${presets.size} filtrados=${filtered.size} " +
                    "grupos=${groups.size} itens=$itemCount",
            )
        }
    }

    Dialog(
        onDismissRequest = { runCatching(onDismiss) },
        properties = DialogProperties(
            usePlatformDefaultWidth = false,
            decorFitsSystemWindows = false,
        ),
    ) {
        Surface(
            modifier = Modifier
                // a regra da casa: a folga da barra de topo + o teto sheetMax
                .editorFloatingHeight()
                // o teclado NUNCA cobre o diálogo (o IME entra no orçamento)
                .imePadding()
                .widthIn(max = 620.dp)
                .fillMaxWidth(.95f)
                // a ALTURA DEFINIDA — sem isto o weight da lista não trabalha
                .fillMaxHeight()
                .onSizeChanged { px ->
                    runCatching {
                        Log.i(
                            "GoniDialog",
                            "criarTIC dialogo ${px.width}x${px.height}px ime=${imePx}px",
                        )
                    }
                },
            shape = RoundedCornerShape(16.dp),
            color = IllusionTokens.glassStrong,
            border = BorderStroke(1.dp, IllusionTokens.glassBorder),
        ) {
            Column(Modifier.padding(horizontal = 16.dp, vertical = 6.dp)) {
                Text(
                    "Criar TIC",
                    style = MaterialTheme.typography.titleMedium,
                    color = IllusionTokens.sapphireSoft,
                )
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
                        .fillMaxWidth()
                        // A CURA: a fatia GARANTIDA da altura definida do
                        // Surface — nunca mais um wrap-content a medir 0dp
                        .weight(1f, fill = true)
                        // o chão: com N itens a lista EXIGE pelo menos 140dp
                        .heightIn(min = 140.dp)
                        .onSizeChanged { px ->
                            runCatching {
                                val listDp = (px.height / density.density).roundToInt()
                                Log.i(
                                    "GoniDialog",
                                    "criarTIC lista ${px.height}px/${listDp}dp itens=$itemCount " +
                                        "filtrados=${filtered.size} presets=${presets.size} ime=${imePx}px",
                                )
                                if (px.height == 0 && itemCount > 0) {
                                    Log.e(
                                        "GoniDialog",
                                        "ILLUSION-GATE-LISTA-0PX criarTIC altura=0 " +
                                            "itens=$itemCount filtrados=${filtered.size} " +
                                            "presets=${presets.size}",
                                    )
                                }
                            }
                        },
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
                                // 1.2.4.3 — o GUARD do WorldEnvironment chega
                                // pelo CATALOGO (reason): a linha bloqueada NÃO
                                // envia (a engine recusa às escuras também — a
                                // defesa vive nos DOIS lados, nunca silêncio)
                                if (p.reason != null) return@PresetRow
                                runCatching {
                                    sendFailed = !EditorClient.sendChecked("createTic", "preset" to p.name)
                                    if (!sendFailed) onDismiss()
                                }.onFailure { sendFailed = true }
                            })
                        }
                    }
                }
                // os botões FIXOS no fundo (nunca dentro da área flexível)
                Row(
                    Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.End,
                ) {
                    TextButton(onClick = { runCatching(onDismiss) }) { Text("Cancelar") }
                }
            }
        }
    }
}

/** Uma linha de preset (o ícone + o nome + a descrição do que cria). */
@Composable
private fun PresetRow(preset: PresetInfo, onClick: () -> Unit) {
    // 1.2.4.3 — o BLOQUEADO (o reason do catálogo: o WorldEnvironment é um
    // singleton LÓGICO da cena — quando já existe um, a linha DESLIGA e o
    // MOTIVO fica à vista em vez do silêncio de um clique que não cria nada)
    val blocked = preset.reason != null
    Row(
        Modifier
            .fillMaxWidth()
            .heightIn(min = 54.dp)
            .clip(RoundedCornerShape(12.dp))
            .then(if (blocked) Modifier else Modifier.clickable(onClick = onClick))
            .padding(horizontal = 6.dp, vertical = 6.dp)
            .alpha(if (blocked) 0.55f else 1f),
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
            if (blocked) {
                Text(
                    preset.reason.orEmpty(),
                    style = MaterialTheme.typography.bodySmall,
                    color = IllusionTokens.warn,
                )
            }
        }
    }
}
