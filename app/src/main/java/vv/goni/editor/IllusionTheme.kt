package vv.goni.editor

// ILLUSION 1.0.0 (STAGE 1) — O DESIGN SYSTEM ILLUSION.
//
// Os tokens da identidade (ROADMAP Etapa 2 §2): grafite profundo/preto,
// azul-safira, azul-elétrico sutil, reflexos violeta. A FONTE ÚNICA das
// cores da UI Compose vive AQUI (o gate theme_hex_check.py aferra os
// literais fora deste ficheiro — o mesmo contrato do ui/Theme.h do C++).
//
// Os grafites seguem a ESCADA da casa (0.12-C C-3: fundo #0B0B0D · painel
// #121215 · elementos #1B1B20 · elevado #26262C) — a UI nova HERDA o chão
// do editor C++ (o modo «UI clássica» convive sem estranheza); o ACENTO
// muda da brasa para o azul-safira da marca ILLUSION (o olho).

import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.ColorScheme
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Shapes
import androidx.compose.material3.Typography
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

/** Os tokens ILLUSION (a fonte única — nenhum hex fora daqui). */
object IllusionTokens {
    // ---- a escada de superfícies — 1.2.10 (FASE 3.2): A ESCADA AZUL-ESCURA
    // dos 2 mockups do dono («fundo azul-escuro quase preto, destaque
    // azul-elétrico, painéis com bordas finas, cantos pequenos»). A
    // família grafite NEUTRA muda para azul-preto; os NOMES mantêm-se —
    // TODA a UI existente herda a nova família sem tocar em mais nada
    // (a escada antiga 0.12-C era #0B0B0D/#121215/#1A1A1E/#1B1B20/#26262C)
    val bg = Color(0xFF07090F)          // o fundo azul-preto profundo
    val panel = Color(0xFF0D1118)       // painéis azul-escuros
    val panelAlt = Color(0xFF131826)    // superfície alternativa
    val element = Color(0xFF151B2A)     // elementos (linhas da lista)
    val elevated = Color(0xFF1B2334)    // elevado (cards/sheets)

    // ---- os azuis da marca (a íris do olho) ------------------------------
    val sapphire = Color(0xFF3E7BFA)    // o azul-safira do olho (ACENTO)
    val sapphireDeep = Color(0xFF1D4ED8)
    val sapphireSoft = Color(0xFFA9C4FF)
    val electric = Color(0xFF5EA0FF)    // o azul-elétrico sutil (foco)

    // ---- os reflexos violeta (a assinatura) ------------------------------
    val violet = Color(0xFF8B6CF0)
    val violetDeep = Color(0xFF6D4DE8)

    // ---- os textos --------------------------------------------------------
    val textPrimary = Color(0xFFE8E6E3)
    val textSecondary = Color(0xFF8A8A93)
    val textDisabled = Color(0xFF5A5A63)

    // ---- os estados -------------------------------------------------------
    val danger = Color(0xFFE5484D)
    val ok = Color(0xFF46A758)
    val warn = Color(0xFFFFB020)

    // ---- o traço ----------------------------------------------------------
    val border = Color(0xFF232B3D)      // o divisor fino AZULADO (1.2.10)
    val borderActive = Color(0xFF3E7BFA)

    // ---- os tokens da 1.2.11 (FASE 4 · o Canva) ------------------------------
    // as CORES DOS KINDS do canvas (a identidade visual de cada elemento:
    // o botão azul-elétrico, o joystick violeta da íris, o botão de ação
    // verde — a família da marca; nenhuma cor fora daqui — o gate R-030)
    val canvaButton = Color(0xFF3D7BFA)     // o herói do mockup (o sapphire)
    val canvaJoystick = Color(0xFF8B6CF0)   // o reflexo violeta (a íris)
    val canvaAction = Color(0xFF46A758)     // o verde de OK (o acao/acao2)

    // ---- os tokens da 1.2.10 (FASE 3.2 — os 2 mockups do dono) -------------
    // a BORDA FINA dos painéis («painéis com bordas finas, cantos
    // pequenos»): o traço de 1dp que desenha o contorno dos painéis dokados
    // e o contorno suave dos elementos flutuantes
    val hairline = Color(0xFF2A3450)        // o contorno dos painéis
    val hairlineSoft = Color(0xFF1C2436)    // o contorno dos sub-painéis
    // o DESTAQUE AZUL-ELÉCTRICO do mockup (mais saturado que o electric
    // de foco — é o de SELECTED/ATIVO de toolbar e separadores)
    val electricAccent = Color(0xFF4D9AFF)
    // a faixa da SELECÇÃO na hierarquia/listas (o azul do mockup com o
    // peso de fundo que não come o texto)
    val selectedRow = Color(0xFF16223C)

    // ---- os tokens da 1.2.0 ------------------------------------------------
    // a TOOLBAR ganha SUPERFÍCIE PRÓPRIA + divisor (a 1.1.0 fundia a barra
    // com o inspector — a mesma cor de painel sem fronteira nenhuma)
    val toolbarBg = Color(0xFF0F1420)
    // o SCRIM dos drawers da 1.2.0 (RETIADO do layout 1.2.1: NENHUM scrim
    // por cima da viewport 3D — o toque na zona é da engine; o token fica
    // pela história das gavetas da 1.2.0)
    val scrim = Color(0xFF000000).copy(alpha = 0.55f)
    // o VIDRO do hub (Parte D: os painéis translúcidos sobre o olho — o
    // contraste vem do border fino + o degrau de alpha, NUNCA de blur
    // caro por frame; a legibilidade manda sobre o efeito)
    val glass = Color(0xFF121215).copy(alpha = 0.72f)
    val glassBorder = Color(0xFF3E7BFA).copy(alpha = 0.22f)
    val glassStrong = Color(0xFF0B0B0D).copy(alpha = 0.88f)

    // ---- os tokens da 1.2.1 (o scrim do hub — a legibilidade sob o texto)
    // o gradiente HORIZONTAL do hub: SOLIDO na coluna da marca/acções e a
    // ABRIR para o lado da lista (o olho respira por trás do vidro). A
    // íris vive por trás — o texto ganha sempre o contraste de leitura.
    val hubScrimSolid = Color(0xFF05060A).copy(alpha = 0.82f)
    val hubScrimFade = Color(0xFF05060A).copy(alpha = 0.42f)
    val hubScrimClear = Color(0xFF05060A).copy(alpha = 0.10f)
    // o FUNDO por baixo do olho do modo reduzido (o quadrado do olho não
    // cobre o ecrã — as margens são desta cor da escada)
    val hubEyeBack = Color(0xFF07080C)
}

/** O esquema material3 ILLUSION (dark, grafite + safira). */
private val IllusionScheme: ColorScheme = darkColorScheme(
    primary = IllusionTokens.sapphire,
    onPrimary = Color(0xFFFFFFFF),
    primaryContainer = IllusionTokens.sapphireDeep,
    onPrimaryContainer = Color(0xFFDCE7FF),
    secondary = IllusionTokens.violet,
    onSecondary = Color(0xFFFFFFFF),
    tertiary = IllusionTokens.electric,
    background = IllusionTokens.bg,
    onBackground = IllusionTokens.textPrimary,
    surface = IllusionTokens.panel,
    onSurface = IllusionTokens.textPrimary,
    surfaceVariant = IllusionTokens.panelAlt,
    onSurfaceVariant = IllusionTokens.textSecondary,
    surfaceContainer = IllusionTokens.panel,
    surfaceContainerHigh = IllusionTokens.elevated,
    surfaceContainerHighest = IllusionTokens.elevated,
    outline = IllusionTokens.border,
    outlineVariant = IllusionTokens.border,
    error = IllusionTokens.danger,
    onError = Color(0xFFFFFFFF),
)

/** A tipografia do editor (densa, profissional — painéis de ferramenta). */
private val IllusionType = Typography(
    titleLarge = TextStyle(
        fontFamily = FontFamily.SansSerif,
        fontWeight = FontWeight.SemiBold,
        fontSize = 20.sp,
        letterSpacing = 0.2.sp,
    ),
    titleMedium = TextStyle(
        fontFamily = FontFamily.SansSerif,
        fontWeight = FontWeight.SemiBold,
        fontSize = 16.sp,
    ),
    bodyMedium = TextStyle(
        fontFamily = FontFamily.SansSerif,
        fontSize = 13.sp,
        lineHeight = 18.sp,
    ),
    bodySmall = TextStyle(
        fontFamily = FontFamily.SansSerif,
        fontSize = 11.sp,
        lineHeight = 14.sp,
    ),
    labelLarge = TextStyle(
        fontFamily = FontFamily.SansSerif,
        fontWeight = FontWeight.Medium,
        fontSize = 13.sp,
    ),
    labelMedium = TextStyle(
        fontFamily = FontFamily.SansSerif,
        fontWeight = FontWeight.Medium,
        fontSize = 11.sp,
    ),
    labelSmall = TextStyle(
        fontFamily = FontFamily.Monospace,
        fontWeight = FontWeight.Normal,
        fontSize = 10.sp,
    ),
)

/** As formas (cantos contidos — nada de cartas oversized). */
private val IllusionShapes = Shapes(
    extraSmall = RoundedCornerShape(6.dp),
    small = RoundedCornerShape(8.dp),
    medium = RoundedCornerShape(10.dp),
    large = RoundedCornerShape(12.dp),
    extraLarge = RoundedCornerShape(14.dp),
)

/** Dimensões do layout do editor (dp — a densidade resolve o Compose). */
object IllusionDims {
    val topBarH = 46.dp
    val statusH = 22.dp
    val drawerW = 272.dp
    val sheetPeek = 200.dp
    val rowH = 40.dp
    val thumbSize = 92.dp
    // 1.2.10 (FASE 3.2 — os mockups do dono): cantos PEQUENOS e traço fino
    val cornerSm = 4.dp       // o canto pequeno dos painéis/linhas
    val cornerMd = 6.dp       // o canto dos cards/elements
    val hairline = 1.dp       // a espessura da borda fina
    // o PAINEL INFERIOR do editor (separadores recolhíveis do mockup)
    val dockPeek = 30.dp      // a fila de separadores recolhida
    val dockOpen = 188.dp     // o painel aberto (o viewport fica ≥50%)
    // a BARRA LATERAL do hub (Projects/Install/Settings/Help do mockup)
    val sideRailW = 168.dp
    val sideRailWCompact = 56.dp   // só ícones (ecrãs estreitos)
}

/** O tema ILLUSION — a raiz de TODO o conteúdo Compose da app. */
@Composable
fun IllusionTheme(content: @Composable () -> Unit) {
    MaterialTheme(
        colorScheme = IllusionScheme,
        typography = IllusionType,
        shapes = IllusionShapes,
        content = content,
    )
}
