package vv.goni.editor

// ILLUSION 1.0.0 (STAGE 1) — A CONSOLA E A ANIMAÇÃO.
//
// REDESIGN UX/UI (a FASE 8 do briefing): os FILTROS DE NÍVEL ganham CHIPS
// directos (tudo | I | W | E — o ciclo invisível da 1.0.0 obrigava a tocar
// às cegas) e a LIMPEZA DA VISTA chega (a regra honesta da casa: as linhas
// vivem NO FICHEIRO da engine — o clear apaga A VISTA, o contador global
// segue honesto e as linhas NOVAS continuam a chegar).
//
// A CONSOLA é o engine.log REAL (o tail publicado pela bridge): níveis
// I/W/E com cor própria, PESQUISA por texto, FILTRO por nível, o LIMPAR
// da vista e o VAZIO de arranque. As mensagens de erro são as LEGÍVEIS
// da engine (a regra da casa: a causa chega ao dono).
//
// A ANIMAÇÃO mostra o estado REAL dos players do TIC selecionado (a
// leitura da bridge — o AnimationPlayer do motor); a edição de keyframes
// fica para a Etapa 5 do ROADMAP (sem timeline fingida, a regra: «Do not
// implement a fake animation system»).

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.unit.dp

private enum class LogLevel { ALL, INFO, WARN, ERROR }

/** O painel da CONSOLA (a folha de baixo). */
@Composable
fun ConsolePanel(snap: EditorSnapshot, modifier: Modifier = Modifier) {
    var query by remember { mutableStateOf("") }
    var level by remember { mutableStateOf(LogLevel.ALL) }
    // a LIMPEZA DA VISTA (o honesto: esconde o PRESENTE — o índice global
    // da 1.ª linha visível fica guardado; as linhas NOVAS continuam a
    // chegar por cima do corte; o ficheiro da engine nunca é tocado)
    // FASE 15 (§3.6): a fronteira é base + i >= clearAfter — o '>' da 1.ª
    // versão escondia a PRIMEIRA linha nova (o seu índice global é
    // EXACTAMENTE clearAfter; o '>' só a deixava entrar a partir da
    // segunda)
    var clearAfter by remember { mutableLongStateOf(-1L) }

    // o índice GLOBAL da linha i do tail = total − tamanho + i (a janela
    // desliza à medida que a engine escreve — o corte sobrevive-lhe)
    val visible = remember(snap.consoleTail, snap.consoleLines, clearAfter) {
        val base = snap.consoleLines - snap.consoleTail.size
        snap.consoleTail.withIndex()
            .filter { (i, _) -> base + i >= clearAfter }
            .map { it.value }
    }
    val lines = remember(visible, query, level) {
        visible.filter { l ->
            (query.isEmpty() || l.text.contains(query, ignoreCase = true)) &&
                when (level) {
                    LogLevel.ALL -> true
                    LogLevel.INFO -> l.level == 'I'
                    LogLevel.WARN -> l.level == 'W'
                    LogLevel.ERROR -> l.level == 'E'
                }
        }
    }
    val listState = rememberLazyListState()
    // o auto-scroll para o FIM quando chegam linhas novas (o viewer C++ faz
    // o mesmo ao abrir — as últimas são as que interessam)
    LaunchedEffect(snap.consoleLines) {
        if (lines.isNotEmpty()) {
            listState.scrollToItem(lines.size - 1)
        }
    }

    Column(modifier) {
        Row(
            Modifier
                .fillMaxWidth()
                .height(38.dp)
                .padding(horizontal = 10.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            Text(
                "Consola",
                style = androidx.compose.material3.MaterialTheme.typography.labelLarge,
            )
            if (snap.consoleErrors > 0) {
                Text(
                    "${snap.consoleErrors} erro(s)",
                    style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                    color = IllusionTokens.danger,
                )
            }
            Box(Modifier.weight(1f))
            OutlinedTextField(
                value = query,
                onValueChange = { query = it },
                singleLine = true,
                label = { Text("filtrar") },
                textStyle = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                leadingIcon = {
                    Icon(
                        IllusionIcons.search,
                        contentDescription = null,
                        modifier = Modifier.size(16.dp),
                    )
                },
                modifier = Modifier.width(150.dp),
            )
        }

        // ---- os CHIPS DE NÍVEL (o REDESIGN: o filtro VISÍVEL — o ciclo às
        //      cegas da 1.0.0 sai) + a LIMPEZA DA VISTA ----------------------
        Row(
            Modifier
                .fillMaxWidth()
                .padding(horizontal = 10.dp, vertical = 2.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(6.dp),
        ) {
            LevelChip("tudo", level == LogLevel.ALL, IllusionTokens.textPrimary) {
                level = LogLevel.ALL
            }
            LevelChip("I", level == LogLevel.INFO, IllusionTokens.textPrimary) {
                level = LogLevel.INFO
            }
            LevelChip("W", level == LogLevel.WARN, IllusionTokens.warn) {
                level = LogLevel.WARN
            }
            LevelChip("E", level == LogLevel.ERROR, IllusionTokens.danger) {
                level = LogLevel.ERROR
            }
            Box(Modifier.weight(1f))
            // o LIMPAR da vista (as linhas NOVAS continuam a chegar; o
            // ficheiro da engine nunca é tocado — o honesto da casa;
            // FASE 15: o alvo mínimo de 40dp — a lei do toque)
            Text(
                "limpar vista",
                style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                color = IllusionTokens.sapphire,
                modifier = Modifier
                    .heightIn(min = IllusionDims.touchMin)
                    .clip(CircleShape)
                    .clickable {
                        // corta NO índice global da ÚLTIMA linha actual — o
                        // futuro entra, o presente sai da vista (a 1.ª linha
                        // nova tem índice global == consoleLines e ENTRA —
                        // o filtro é >=, FASE 15 §3.6)
                        clearAfter = snap.consoleLines
                    }
                    .padding(horizontal = 10.dp, vertical = 5.dp),
            )
        }

        if (lines.isEmpty()) {
            EmptyState(
                icon = IllusionIcons.console,
                title = if (visible.isEmpty() && clearAfter >= 0) {
                    "vista limpa"
                } else if (snap.consoleTail.isEmpty()) {
                    "sem registos"
                } else {
                    "sem resultados"
                },
                hint = when {
                    visible.isEmpty() && clearAfter >= 0 ->
                        "As linhas novas chegam por cima do corte"
                    snap.consoleTail.isEmpty() -> "As linhas da engine aparecem aqui"
                    else -> "Ajuste o filtro"
                },
                modifier = Modifier.weight(1f).fillMaxWidth(),
            )
        } else {
            LazyColumn(
                modifier = Modifier
                    .weight(1f)
                    .fillMaxWidth()
                    .padding(horizontal = 10.dp),
                state = listState,
            ) {
                items(lines) { l ->
                    Text(
                        l.text,
                        style = androidx.compose.material3.MaterialTheme.typography.labelSmall.copy(
                            fontFamily = FontFamily.Monospace,
                        ),
                        color = when (l.level) {
                            'E' -> IllusionTokens.danger
                            'W' -> IllusionTokens.warn
                            else -> IllusionTokens.textPrimary.copy(alpha = 0.85f)
                        },
                        modifier = Modifier.padding(vertical = 1.dp),
                    )
                }
            }
        }
    }
}

/** um chip de nível do filtro (o REDESIGN: o estado VISÍVEL — FASE 15:
 * a altura mínima de 40dp, a lei do toque da casa que a doc promete). */
@Composable
private fun LevelChip(
    text: String,
    active: Boolean,
    color: androidx.compose.ui.graphics.Color,
    onClick: () -> Unit,
) {
    Text(
        text,
        style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
        color = if (active) color else IllusionTokens.textDisabled,
        modifier = Modifier
            .heightIn(min = IllusionDims.touchMin)
            .clip(CircleShape)
            .background(
                if (active) IllusionTokens.sapphire.copy(alpha = 0.16f)
                else IllusionTokens.element,
            )
            .clickable(onClick = onClick)
            .padding(horizontal = 12.dp, vertical = 5.dp),
    )
}

/**
 * O painel de ANIMAÇÃO: o estado REAL do AnimationPlayer do TIC
 * selecionado (a leitura da bridge — os campos do motor). A TIMELINE de
 * edição de keyframes é a Etapa 5 do ROADMAP (nada de sistema fingido).
 */
@Composable
fun AnimationPanel(snap: EditorSnapshot, modifier: Modifier = Modifier) {
    Column(modifier) {
        // o cabeçalho FORTE da 1.2.0 (o estilo partilhado — a barra de
        // acento + o título em caixa; a 1.1.0 era o rótulo despido)
        Row(
            Modifier
                .fillMaxWidth()
                .height(IllusionDims.rowH)
                .background(IllusionTokens.panelAlt)
                .padding(horizontal = 10.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Box(
                Modifier
                    .size(width = 3.dp, height = 16.dp)
                    .clip(androidx.compose.foundation.shape.RoundedCornerShape(2.dp))
                    .background(IllusionTokens.sapphire),
            )
            Text(
                "ANIMAÇÃO",
                style = androidx.compose.material3.MaterialTheme.typography.labelMedium,
                color = IllusionTokens.textPrimary,
                modifier = Modifier.padding(start = 8.dp),
            )
        }
        HorizontalDividerColor()

        val insp = snap.inspector
        val anim = insp?.components?.firstOrNull {
            it.name == "AnimationPlayer"
        }
        if (insp == null) {
            EmptyState(
                icon = IllusionIcons.timeline,
                title = "Sem seleção",
                hint = "Escolha um TIC com AnimationPlayer",
                modifier = Modifier.weight(1f).fillMaxWidth(),
            )
        } else if (anim == null) {
            EmptyState(
                icon = IllusionIcons.timeline,
                title = "«${insp.name}» sem AnimationPlayer",
                hint = "Adicione o componente no Inspector (+ componente)",
                modifier = Modifier.weight(1f).fillMaxWidth(),
            )
        } else {
            // o estado REAL do player (a leitura da bridge)
            Column(
                Modifier
                    .fillMaxWidth()
                    .padding(12.dp),
                verticalArrangement = Arrangement.spacedBy(6.dp),
            ) {
                anim.props.forEach { p ->
                    Row(Modifier.fillMaxWidth()) {
                        Text(
                            p.key,
                            style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                            color = IllusionTokens.textSecondary,
                            modifier = Modifier.padding(end = 12.dp),
                        )
                        Text(
                            p.value,
                            style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                            color = IllusionTokens.textPrimary,
                        )
                    }
                }
                Text(
                    "A edição de keyframes chega na Etapa 5 do ROADMAP — " +
                        "a timeline do editor C++ continua disponível (UI clássica).",
                    style = androidx.compose.material3.MaterialTheme.typography.bodySmall,
                    color = IllusionTokens.textDisabled,
                )
            }
        }
    }
}
