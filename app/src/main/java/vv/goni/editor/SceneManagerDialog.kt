package vv.goni.editor

// ILLUSION 1.3.0 (AUDITORIA-TPS §6/§15) — O GESTOR DE CENAS DA UI COMPOSE.
//
// A MAIOR LACUNA de fluxo para um TPS multi-nível fechou: o MOTOR já tinha
// tudo (criar/trocar/renomear/duplicar/apagar — os MESMOS motores dos
// menus C++ do editor clássico) e a bridge Compose só tinha o saveScene.
// Este diálogo fala por ops (sceneCreate/sceneRename/sceneDuplicate/
// sceneDelete/sceneSwitch — por ÍNDICE do manifesto) e lê a lista do
// campo ADITIVO "scenes" do snapshot (a ENGINE é a fonte única; a bridge
// velha não o publica e o diálogo não abre).
//
// O CONTRATO DA TROCA (o motor de sempre, doSwitchScene): trocar de cena
// GRAVA a atual no ficheiro dela ANTES — nada se perde na troca (a
// pergunta «pergunta ou guarda» do dono é satisfeita pelo guarda).
// O APAGAR da cena ATIVA é recusado pela ENGINE («ative outra primeiro»)
// — a UI desliga o botão com o motivo à vista (a defesa vive nos DOIS
// lados, como o WorldEnvironment do catálogo).
// O 2.º TOQUE de confirmação do apagar é DA UI (o 1.º arma a linha, o
// 2.º envia — o MESMO padrão do menu C++).

import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.itemsIndexed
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
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties

/**
 * O diálogo «Cenas» — a lista do manifesto (o snapshot "scenes") com as
 * ações por linha (abrir/renomear/duplicar/apagar com 2.º toque) e a
 * criação de cena nova no rodapé. Toda a semântica vive NA ENGINE; a UI
 * manda o op e o eco do snapshot refresca a lista (nunca estado local a
 * adivinhar o resultado).
 */
@Composable
fun SceneManagerDialog(
    scenes: ScenesState,
    onDismiss: () -> Unit,
) {
    var novaCena by remember { mutableStateOf("") }
    var criarFalhou by remember { mutableStateOf(false) }
    // o renomear INLINE (a linha em edição troca o rótulo pelo campo)
    var renomearIdx by remember { mutableStateOf(-1) }
    var renomearTxt by remember { mutableStateOf("") }
    // o APAGAR armado (o 1.º toque arma a linha; o 2.º confirma)
    var armarApagarIdx by remember { mutableStateOf(-1) }

    // a lista mudou (a engine tratou um op): o armar do apagar e o
    // renomear em curso desfazem-se — nunca um rótulo armado órfão
    LaunchedEffect(scenes.list, scenes.active) {
        if (armarApagarIdx >= scenes.list.size) armarApagarIdx = -1
        if (renomearIdx >= scenes.list.size) renomearIdx = -1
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
                .editorFloatingHeight()
                .imePadding()
                .widthIn(max = 620.dp)
                .fillMaxWidth(.95f)
                .fillMaxHeight(),
            shape = RoundedCornerShape(16.dp),
            color = IllusionTokens.glassStrong,
            border = BorderStroke(1.dp, IllusionTokens.glassBorder),
        ) {
            Column(Modifier.padding(horizontal = 16.dp, vertical = 6.dp)) {
                Text(
                    "Cenas",
                    style = MaterialTheme.typography.titleMedium,
                    color = IllusionTokens.sapphireSoft,
                )
                Text(
                    "trocar guarda a cena atual antes (nada se perde)",
                    style = MaterialTheme.typography.bodySmall,
                    color = IllusionTokens.textSecondary,
                )
                LazyColumn(
                    Modifier
                        .fillMaxWidth()
                        .weight(1f, fill = true)
                        .heightIn(min = 140.dp),
                ) {
                    itemsIndexed(scenes.list) { idx, nome ->
                        SceneRow(
                            nome = nome,
                            ativa = idx == scenes.active,
                            emRenomear = renomearIdx == idx,
                            textoRenomear = renomearTxt,
                            apagarArmado = armarApagarIdx == idx,
                            onRenomearTexto = { renomearTxt = it },
                            onAbrir = {
                                runCatching {
                                    EditorClient.send("sceneSwitch", "idx" to idx)
                                    armarApagarIdx = -1
                                }
                            },
                            onEditar = {
                                renomearIdx = idx
                                renomearTxt = nome
                                armarApagarIdx = -1
                            },
                            onConfirmarRenomear = {
                                val txt = renomearTxt.trim()
                                if (txt.isNotEmpty()) {
                                    runCatching {
                                        EditorClient.send(
                                            "sceneRename", "idx" to idx, "name" to txt,
                                        )
                                    }
                                }
                                renomearIdx = -1
                                renomearTxt = ""
                            },
                            onDuplicar = {
                                runCatching {
                                    EditorClient.send("sceneDuplicate", "idx" to idx)
                                    armarApagarIdx = -1
                                }
                            },
                            onApagar = {
                                if (armarApagarIdx == idx) {
                                    runCatching {
                                        EditorClient.send("sceneDelete", "idx" to idx)
                                    }
                                    armarApagarIdx = -1
                                } else {
                                    armarApagarIdx = idx   // o 1.º toque ARMA
                                    renomearIdx = -1
                                }
                            },
                        )
                    }
                }
                // a CRIAÇÃO no rodapé fixo (o teclado nunca a cobre — imePadding)
                OutlinedTextField(
                    value = novaCena,
                    onValueChange = {
                        novaCena = it
                        criarFalhou = false
                    },
                    singleLine = true,
                    label = { Text("nova cena (${scenes.list.size} no projeto)") },
                    textStyle = MaterialTheme.typography.labelMedium,
                    modifier = Modifier.fillMaxWidth(),
                )
                if (criarFalhou) {
                    Text(
                        "Não foi possível enviar o pedido à engine.",
                        style = MaterialTheme.typography.bodySmall,
                        color = IllusionTokens.warn,
                    )
                }
                Row(
                    Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.End,
                ) {
                    TextButton(
                        onClick = {
                            val nome = novaCena.trim()
                            if (nome.isEmpty()) return@TextButton
                            runCatching {
                                criarFalhou =
                                    !EditorClient.sendChecked("sceneCreate", "name" to nome)
                                if (!criarFalhou) novaCena = ""
                            }.onFailure { criarFalhou = true }
                        },
                        enabled = novaCena.isNotBlank(),
                    ) { Text("Criar") }
                    TextButton(onClick = { runCatching(onDismiss) }) { Text("Fechar") }
                }
            }
        }
    }
}

/** Uma linha de cena: o nome (a ATIVA marcada) + as ações por ícone. */
@Composable
private fun SceneRow(
    nome: String,
    ativa: Boolean,
    emRenomear: Boolean,
    textoRenomear: String,
    apagarArmado: Boolean,
    onRenomearTexto: (String) -> Unit,
    onAbrir: () -> Unit,
    onEditar: () -> Unit,
    onConfirmarRenomear: () -> Unit,
    onDuplicar: () -> Unit,
    onApagar: () -> Unit,
) {
    Column(
        Modifier
            .fillMaxWidth()
            .padding(vertical = 2.dp)
            .clip(RoundedCornerShape(12.dp))
            .padding(horizontal = 6.dp, vertical = 4.dp),
    ) {
        if (emRenomear) {
            // a linha em EDIÇÃO: o campo + o confirmar (Enter visual)
            Row(verticalAlignment = Alignment.CenterVertically) {
                OutlinedTextField(
                    value = textoRenomear,
                    onValueChange = onRenomearTexto,
                    singleLine = true,
                    textStyle = MaterialTheme.typography.labelLarge,
                    modifier = Modifier.weight(1f),
                )
                TextButton(onClick = onConfirmarRenomear) { Text("Guardar") }
            }
            return@Column
        }
        Row(
            Modifier.fillMaxWidth(),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(6.dp),
        ) {
            Icon(
                IllusionIcons.sceneIcon,
                contentDescription = null,
                tint = if (ativa) IllusionTokens.sapphire else IllusionTokens.textSecondary,
                modifier = Modifier.size(18.dp),
            )
            Text(
                if (ativa) "$nome · ativa" else nome,
                style = MaterialTheme.typography.labelLarge,
                color = if (ativa) IllusionTokens.sapphire else IllusionTokens.textPrimary,
                modifier = Modifier.weight(1f),
            )
            if (!ativa) {
                TextButton(onClick = onAbrir) { Text("Abrir") }
            }
            TextButton(onClick = onEditar) { Text("Renomear") }
            TextButton(onClick = onDuplicar) { Text("Duplicar") }
            // o APAGAR: a cena ATIVA não se apaga (ative outra primeiro —
            // a ENGINE recusa também; o motivo fica à vista, nunca silêncio)
            TextButton(
                onClick = onApagar,
                enabled = !ativa,
            ) {
                Text(
                    if (apagarArmado) "Confirmar?" else "Apagar",
                    color = if (apagarArmado || !ativa) {
                        IllusionTokens.danger
                    } else {
                        IllusionTokens.textDisabled
                    },
                )
            }
        }
        if (ativa) {
            Text(
                "para apagar esta cena, abra outra primeiro",
                style = MaterialTheme.typography.bodySmall,
                color = IllusionTokens.textSecondary,
                modifier = Modifier
                    .alpha(0.8f)
                    .padding(start = 24.dp),
            )
        }
    }
}
