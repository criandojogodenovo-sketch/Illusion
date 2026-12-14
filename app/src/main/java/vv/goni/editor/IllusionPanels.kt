package vv.goni.editor

// 1.2.10 (FASE 3.2): os componentes reutilizáveis dos mockups do dono —
// a fonte única dos painéis com borda fina e secções recolhíveis.
//
// O VOCABULÁRIO VISUAL dos 2 mockups (o dono descreveu-os em texto):
// fundo azul-escuro quase preto, destaque azul-elétrico, painéis com
// BORDAS FINAS (1dp) e CANTOS PEQUENOS (4dp). Os três componentes daqui
// são a FONTE ÚNICA desse vocabulário para o resto da editora:
//   · PanelShell — o painel dokado (fundo panel + contorno hairline; o
//     canto pequeno SÓ no lado que encara a viewport);
//   · CollapsibleSection — o cabeçalho de 32dp com o chevron rodável e a
//     barra de acento elétrico quando expandido (o Inspector vive dela);
//   · MiniTabRow — a fila de separadores compacta (30dp) com o traço
//     elétrico de 2dp sob o ativo (o dock inferior usa-a e a toolbar do
//     viewport segue o MESMO padrão — a coerência visual dos mockups).
// Tudo em TOKENS (IllusionTheme.kt) — nenhum hex aqui (o contrato R-030);
// zero blur/RenderEffect (a regra «sem blur por frame» do hub).

import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.tween
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.defaultMinSize
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.unit.dp

/**
 * Os cantos VIVOS de um painel dokado — só os que ENCARA A VIEWPORT são
 * arredondados (o canto pequeno de 4dp dos mockups); os lados que
 * encostam à janela ficam RETOS, como um dock que é.
 */
data class CornerSet(
    val topStart: Boolean = false,
    val topEnd: Boolean = false,
    val bottomStart: Boolean = false,
    val bottomEnd: Boolean = false,
) {
    companion object {
        /** nenhum canto vivo (o painel encosta em todos os lados). */
        val None = CornerSet()

        /** a HIERARQUIA dokada à esquerda: o lado DIREITO encara a viewport. */
        val Right = CornerSet(topEnd = true, bottomEnd = true)

        /** o INSPECTOR dokado à direita: o lado ESQUERDO encara a viewport. */
        val Left = CornerSet(topStart = true, bottomStart = true)

        /** o DOCK INFERIOR: os cantos de CIMA encaram a viewport. */
        val Top = CornerSet(topStart = true, topEnd = true)
    }
}

/**
 * O PAINEL DOKADO dos mockups: fundo `IllusionTokens.panel`, contorno
 * fino de `IllusionDims.hairline` (1dp) em `IllusionTokens.hairline` e o
 * canto pequeno (`IllusionDims.cornerSm`, 4dp) APENAS nos cantos do
 * [corners] — os que encaram a viewport.
 */
@Composable
fun PanelShell(
    modifier: Modifier = Modifier,
    corners: CornerSet = CornerSet.None,
    content: @Composable () -> Unit,
) {
    val shape = RoundedCornerShape(
        topStart = if (corners.topStart) IllusionDims.cornerSm else 0.dp,
        topEnd = if (corners.topEnd) IllusionDims.cornerSm else 0.dp,
        bottomStart = if (corners.bottomStart) IllusionDims.cornerSm else 0.dp,
        bottomEnd = if (corners.bottomEnd) IllusionDims.cornerSm else 0.dp,
    )
    Box(
        modifier
            .background(IllusionTokens.panel, shape)
            .border(IllusionDims.hairline, IllusionTokens.hairline, shape),
    ) {
        content()
    }
}

/**
 * A SECÇÃO RECOLHÍVEL dos mockups (o Inspector: Transform, Mesh Filter,
 * Material, Visibilidade): o cabeçalho de 32dp com o chevron ▸/▾ RODÁVEL
 * (animateFloatAsState — sem blur, sem salto), o título em labelMedium
 * CAIXA na cor secundária e a BARRA DE ACENTO 2×14dp em azul-elétrico
 * quando EXPANDIDO. A LINHA INTEIRA do cabeçalho é clicável — o alvo de
 * toque ≥ 40dp ganha-se pela LARGURA total (a lei do toque da casa).
 */
@Composable
fun CollapsibleSection(
    title: String,
    collapsed: Boolean,
    onToggle: () -> Unit,
    content: @Composable () -> Unit,
) {
    val chevron by animateFloatAsState(
        targetValue = if (collapsed) -90f else 0f,
        animationSpec = tween(durationMillis = 140),
        label = "secção $title",
    )
    Column(Modifier.fillMaxWidth()) {
        Row(
            Modifier
                .fillMaxWidth()
                .height(32.dp)
                .clickable(role = Role.Button) { runCatching(onToggle) }
                .padding(horizontal = 12.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Icon(
                IllusionIcons.chevronDown,
                contentDescription = if (collapsed) "expandir $title" else "recolher $title",
                tint = IllusionTokens.textSecondary,
                modifier = Modifier
                    .size(24.dp)
                    .graphicsLayer { rotationZ = chevron },
            )
            Text(
                title.uppercase(),
                style = MaterialTheme.typography.labelMedium,
                color = IllusionTokens.textSecondary,
                modifier = Modifier
                    .weight(1f)
                    .padding(start = 6.dp),
            )
            // a barra de acento 2×14dp: azul-elétrico quando EXPANDIDO
            if (!collapsed) {
                Box(
                    Modifier
                        .size(width = 2.dp, height = 14.dp)
                        .background(IllusionTokens.electricAccent),
                )
            }
        }
        if (!collapsed) {
            content()
        }
    }
}

/**
 * 1.3.6 — O SEPARADOR do dock: GLIFO + RÓTULO CURTO (o print 1.3.4: os
 * rótulos longos truncavam a «Á…» na fila de 30dp — «Consola/Definições
 * do Projeto/Desempenho…» não cabem no 800×360dp). O [label] é o curto
 * (o que VIVE na fila); o [fullName] (contentDescription) é o nome
 * inteiro para a acessibilidade.
 */
data class MiniTab(
    val icon: androidx.compose.ui.graphics.vector.ImageVector,
    val label: String,
    val fullName: String = label,
)

/**
 * A FILA DE SEPARADORES compacta (30dp de ALTURA TOTAL): o ATIVO ganha o
 * fundo `selectedRow`, o glifo+rótulo azul-elétrico e o TRAÇO DE 2dp por
 * baixo (o INDICADOR — o padrão que a toolbar do viewport replica); os
 * outros ficam na cor secundária. A fila FAZ SCROLL HORIZONTAL (a ordem
 * 1.3.6: ícone + rótulo curto + rolagem + indicador); cada separador tem
 * ≥ 40dp de largura de toque (o token touchMin — a LARGURA compensa a
 * altura compacta; a fila de 30dp é o chrome DOCK_CHROME do espelho C++).
 * O [trailing] é o RODA DENTRO (a 1.3.6: o «Definições do Projeto» SAIU
 * da fila — vive na engrenagem que abre o PAINEL flutuante).
 */
@Composable
fun MiniTabRow(
    tabs: List<MiniTab>,
    selected: Int,
    onSelect: (Int) -> Unit,
    modifier: Modifier = Modifier,
    trailing: (@Composable () -> Unit)? = null,
) {
    Row(
        modifier
            .fillMaxWidth()
            .height(IllusionDims.dockPeek)
            .horizontalScroll(rememberScrollState()),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        tabs.forEachIndexed { index, tab ->
            key("MiniTabRow/$index") {
                Box(
                    Modifier
                        .fillMaxHeight()
                        .defaultMinSize(minWidth = IllusionDims.touchMin)
                        .clickable(role = Role.Button, onClickLabel = tab.fullName) {
                            runCatching { onSelect(index) }
                        }
                        .then(
                            if (index == selected) {
                                Modifier.background(IllusionTokens.selectedRow)
                            } else {
                                Modifier
                            }
                        ),
                ) {
                    Row(
                        Modifier.align(Alignment.Center),
                        verticalAlignment = Alignment.CenterVertically,
                        // 1.3.6 — o token spaceXs: o glifo (iconSm/20dp) e o
                        // rótulo separados pela ESCALA de densidade
                        horizontalArrangement = androidx.compose.foundation.layout
                            .Arrangement.spacedBy(IllusionDims.spaceXs),
                    ) {
                        androidx.compose.material3.Icon(
                            tab.icon,
                            contentDescription = null,
                            tint = if (index == selected) IllusionTokens.electricAccent
                            else IllusionTokens.textSecondary,
                            modifier = Modifier.size(IllusionDims.iconSm),
                        )
                        Text(
                            tab.label,
                            style = MaterialTheme.typography.labelMedium,
                            color = if (index == selected) IllusionTokens.electricAccent
                            else IllusionTokens.textSecondary,
                            // 1.2.21 (Bloco B · «sem rótulos dobrados»): uma
                            // linha SÓ — o separador tem 30dp e um rótulo que
                            // dobra saía CORTADO (a fila faz o scroll na largura)
                            maxLines = 1,
                            softWrap = false,
                        )
                    }
                    // o TRAÇO DE 2dp por baixo do separador ATIVO (o
                    // INDICADOR — desenhado sempre, o alpha desliga, para o
                    // texto não tremer)
                    Box(
                        Modifier
                            .align(Alignment.BottomCenter)
                            .fillMaxWidth()
                            .height(2.dp)
                            .background(
                                IllusionTokens.electricAccent.copy(
                                    alpha = if (index == selected) 1f else 0f,
                                ),
                            ),
                    )
                }
                if (index != tabs.lastIndex) {
                    Box(
                        Modifier
                            .width(IllusionDims.hairline)
                            .height(16.dp)
                            .background(IllusionTokens.hairlineSoft),
                    )
                }
            }
        }
        // 1.3.6 — o RODA no FIM da fila (o separador de sempre + a
        // engrenagem: as Definições do Projeto ABREM EM PAINEL, o cabeçalho
        // gigante que comia o dock MORRE)
        if (trailing != null) {
            Box(
                Modifier
                    .fillMaxHeight()
                    .width(IllusionDims.touchMin + IllusionDims.iconMd),
            ) {
                trailing()
            }
        }
    }
}
