package vv.goni.editor

// ILLUSION 1.0.0 (STAGE 1) — A CONSOLA.
//
// A CONSOLA é o engine.log REAL (o tail publicado pela bridge): níveis
// I/W/E com cor própria, PESQUISA por texto, FILTRO por nível, o LIMPAR
// da vista (as linhas vivem no ficheiro da engine — o clear é da UI, o
// contador segue honesto) e o VAZIO de arranque. As mensagens de erro são
// as LEGÍVEIS da engine (a regra da casa: a causa chega ao dono).
//
// 1.3.5 (o print do dono 1.3.4: «215 erro(s)» a vermelho e ninguém sabe
// QUAIS): o DEDUP «×N» — a linha REPETIDA colapsa numa só com o contador
// (o spam vira UMA linha; a chave é a MENSAGEM sem o timestamp); o CHIP
// do contador FILTRA (1.º toque = só erros; 2.º = tudo de novo — o botão
// do contador filtra os erros); o corpo da Consola NO ECRÃ come o ACK dos
// erros que o dono VIU (o ponto vermelho da barra de topo acende só com
// erros NOVOS — o MESMO contrato do BottomPanel C++ · BottomPanel.h:124).
//
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.defaultMinSize
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size

import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.material3.Icon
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
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.unit.dp

private enum class LogLevel { ALL, INFO, WARN, ERROR }

/**
 * O painel da CONSOLA (a folha de baixo — a JANELA FLUTUANTE da editora).
 * 1.2.10 (FASE 3.2): o corpo vive em [ConsoleBody] — a janela flutuante E
 * o separador «Consola» do dock inferior usam O MESMO corpo (a fonte
 * única; o painel flutuante fica intocado para quem o usa).
 */
@Composable
fun ConsolePanel(snap: EditorSnapshot, modifier: Modifier = Modifier) {
    ConsoleBody(snap, modifier)
}

/**
 * 1.3.5 — A LINHA DEDUPADA: as repetidas CONSECUTIVAS da MESMA mensagem
 * contam-se («×N» — o spam do print do dono fica LEGÍVEL: uma linha com
 * o número em vez de um muro de 200 iguais). A chave de normalização é o
 * NÍVEL + a MENSAGEM (o timestamp corta — a repetição de spam é por
 * mensagem, não por momento).
 */
internal data class DedupLine(
    val line: ConsoleLine,
    val count: Int,
)

/** corta o cabeçalho «<ts> <nivel>/GONI: » da linha crua (a MENSAGEM nua). */
internal fun consoleMessage(raw: String): String {
    val cut = raw.indexOf("GONI: ")
    return if (cut >= 0) raw.substring(cut + 6) else raw
}

/** 1.3.5 — o DEDUP: colapsa as CONSECUTIVAS da mesma (nível + mensagem). */
internal fun dedupConsole(tail: List<ConsoleLine>): List<DedupLine> {
    val out = ArrayList<DedupLine>(tail.size)
    for (l in tail) {
        val last = out.lastOrNull()
        if (last != null && last.line.level == l.level &&
            consoleMessage(last.line.raw) == consoleMessage(l.raw)
        ) {
            out[out.size - 1] = last.copy(count = last.count + 1)
        } else {
            out.add(DedupLine(l, 1))
        }
    }
    return out
}

/**
 * 1.2.10 (FASE 3.2) — O CORPO da consola (o filtro + a lista do engine.log
 * REAL): partilhado entre a janela flutuante e o separador do dock.
 * 1.3.5 — o corpo VISTO come o ACK (o ponto vermelho honesto).
 */
@Composable
fun ConsoleBody(snap: EditorSnapshot, modifier: Modifier = Modifier) {
    var query by remember { mutableStateOf("") }
    var level by remember { mutableStateOf(LogLevel.ALL) }
    // 1.3.5 — o CHIP DO CONTADOR FILTRA: true = só os E/ (o 1.º toque no
    // «N erro(s)»; o 2.º devolve tudo — o pedido literal do dono)
    var onlyErrors by remember { mutableStateOf(false) }

    // 1.3.5 — O ACK: a Consola NO ECRÃ (este corpo está composto) = o
    // dono VIU os erros atuais; o ponto vermelho da barra de topo acende
    // SÓ com o que vier DEPOIS (o contrato do BottomPanel C++:124-126).
    LaunchedEffect(snap.consoleErrors) {
        runCatching { EditorClient.ackConsoleErrors(snap.consoleErrors) }
    }

    // 1.3.5 — o DEDUP «×N» sobre o tail (repetidas CONSECUTIVAS colapsam)
    val dedup = remember(snap.consoleTail) { dedupConsole(snap.consoleTail) }
    val lines = remember(dedup, query, level, onlyErrors) {
        dedup.filter { d ->
            (query.isEmpty() || d.line.raw.contains(query, ignoreCase = true) ||
                (d.count > 1 && "×${d.count}".contains(query))) &&
                (if (onlyErrors) d.line.level == 'E' else true) &&
                when (level) {
                    LogLevel.ALL -> true
                    LogLevel.INFO -> d.line.level == 'I'
                    LogLevel.WARN -> d.line.level == 'W'
                    LogLevel.ERROR -> d.line.level == 'E'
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
                .padding(horizontal = 10.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            // 1.3.5 — O CHIP DO CONTADOR (o pedido: «deixa o botão do
            // contador filtrar os erros»): o 1.º toque filtra SÓ os E/; o
            // 2.º devolve tudo. O contorno acende quando o filtro está ON.
            if (snap.consoleErrors > 0) {
                Text(
                    "${snap.consoleErrors} erro(s)",
                    style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                    color = IllusionTokens.danger,
                    modifier = Modifier
                        .clip(RoundedCornerShape(8.dp))
                        .background(
                            if (onlyErrors) IllusionTokens.danger.copy(alpha = 0.18f)
                            else IllusionTokens.element
                        )
                        .clickable { onlyErrors = !onlyErrors }
                        .padding(horizontal = 8.dp, vertical = 4.dp)
                        .semantics { contentDescription = "filtrar só os erros" },
                )
            }
            // 1.3.6 — O FILTRO COMPACTO (o print do dono 1.3.4: os campos
            // «demasiado grandes» no dock de 800×360dp): o label SAI (o
            // placeholder ocupa o LUGAR sem ALTURA extra), o contentPadding
            // desce à escala de densidade e o minHeight é o rowStd — o
            // campo deixa de comer a fila do filtro. O M3 da casa (1.3.0)
            // NÃO expõe contentPadding no OutlinedTextField (o parâmetro
            // nasceria na M3 1.4+ — o run 49513747471 provou): o campo
            // segue o MOLDE da casa (o CanvaField da 1.2.22 — o
            // BasicTextField no vidro, NADA se corta na banda 32-36dp)
            CompactFilterField(
                query = query,
                onQuery = { query = it },
                modifier = Modifier.weight(1f),
                contentPadding = PaddingValues(
                    horizontal = IllusionDims.spaceSm,
                    vertical = IllusionDims.spaceXs + 2.dp,
                ),
                placeholder = { Text("filtrar") },
            )
            // o ciclo de nível: tudo → I → W → E
            Box(
                Modifier
                    .size(32.dp)
                    .clip(CircleShape)
                    .clickable {
                        level = when (level) {
                            LogLevel.ALL -> LogLevel.INFO
                            LogLevel.INFO -> LogLevel.WARN
                            LogLevel.WARN -> LogLevel.ERROR
                            LogLevel.ERROR -> LogLevel.ALL
                        }
                    },
                contentAlignment = Alignment.Center,
            ) {
                Text(
                    when (level) {
                        LogLevel.ALL -> "tudo"
                        LogLevel.INFO -> "I"
                        LogLevel.WARN -> "W"
                        LogLevel.ERROR -> "E"
                    },
                    style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                    color = when (level) {
                        LogLevel.ERROR -> IllusionTokens.danger
                        LogLevel.WARN -> IllusionTokens.warn
                        else -> IllusionTokens.textSecondary
                    },
                )
            }
        }

        if (lines.isEmpty()) {
            EmptyState(
                icon = IllusionIcons.console,
                title = if (snap.consoleTail.isEmpty()) "sem registos" else "sem resultados",
                hint = if (snap.consoleTail.isEmpty()) {
                    "As linhas da engine aparecem aqui"
                } else {
                    if (onlyErrors) "Sem erros nas últimas linhas (o contador é desde o arranque)" else "Ajuste o filtro"
                },
                modifier = Modifier.weight(1f).fillMaxWidth(),
            )
        } else {
            LazyColumn(
                modifier = Modifier
                    .weight(1f)
                    .fillMaxWidth()
                    // 1.2.28 (R-086 · o print do dono 1.2.27): o CHÃO
                    // estrutural das 6 LINHAS de log — a lista NUNCA mais
                    // mede 1-2 linhas com o filtro a comer o resto (o
                    // CHÃO do dock vive na dockClamp console=true; ESTE
                    // heightIn é a afirmação estrutural que o gate lê)
                    .heightIn(min = 96.dp)
                    .padding(horizontal = 10.dp),
                state = listState,
            ) {
                items(lines, key = { EditorRowType.Console.key(it.line.id) }) { d ->
                    // 1.3.5 — a linha com o «×N»: a mensagem + o contador
                    // quando ela REPETIU (o spam do dono fica UMA linha
                    // legível com o número à direita — 200 iguais = «×200»)
                    Text(
                        if (d.count > 1) "${d.line.raw}  ×${d.count}" else d.line.raw,
                        style = androidx.compose.material3.MaterialTheme.typography.labelSmall.copy(
                            fontFamily = FontFamily.Monospace,
                        ),
                        color = when (d.line.level) {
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

/** 1.3.6 — O FILTRO COMPACTO da Consola (o MOLDE da casa 1.2.22 — o
 * CanvaField: o BasicTextField no vidro com a lupa e o placeholder por
 * cima; o label do M3 que engordava o campo saiu — o campo vive no
 * rowStd da banda 32-36dp, com o contentPadding da escala de densidade). */
@Composable
private fun CompactFilterField(
    query: String,
    onQuery: (String) -> Unit,
    modifier: Modifier = Modifier,
    contentPadding: PaddingValues = PaddingValues(
        horizontal = IllusionDims.spaceSm,
        vertical = IllusionDims.spaceXs + 2.dp,
    ),
    placeholder: @Composable () -> Unit = {},
) {
    Row(
        modifier
            .defaultMinSize(minHeight = IllusionDims.rowStd)
            .clip(RoundedCornerShape(IllusionDims.cornerSm))
            .background(IllusionTokens.panelAlt)
            .border(
                IllusionDims.hairline,
                IllusionTokens.hairline,
                RoundedCornerShape(IllusionDims.cornerSm),
            ),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Icon(
            IllusionIcons.search,
            contentDescription = null,
            modifier = Modifier
                .padding(start = IllusionDims.spaceSm)
                .size(IllusionDims.iconSm),
        )
        Box(
            Modifier
                .weight(1f)
                .padding(end = IllusionDims.spaceXs),
        ) {
            BasicTextField(
                value = query,
                onValueChange = onQuery,
                singleLine = true,
                textStyle = androidx.compose.material3.MaterialTheme.typography.labelSmall.copy(
                    color = IllusionTokens.textPrimary,
                ),
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(contentPadding),
            )
            if (query.isEmpty()) {
                Box(Modifier.padding(contentPadding)) {
                    placeholder()
                }
            }
        }
    }
}
