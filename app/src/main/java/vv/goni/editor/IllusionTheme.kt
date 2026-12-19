package vv.goni.editor

// ILLUSION REDESIGN UX/UI — O DESIGN SYSTEM 2.0 (a identidade do briefing).
//
// A FONTE ÚNICA das cores da UI Compose vive AQUI (o gate theme_hex_check.py
// aferra os literais fora deste ficheiro — o mesmo contrato do ui/Theme.h
// do C++). A PALETA vem da referência da missão:
//   · azul principal   #00A8FF  (o ACÇÃO — botões, focos, selecção)
//   · azul secundário  #0066FF  (a profundidade — contêineres activos)
//   · fundo escuro     #1A1F2E  (o chão de tudo)
//   · branco           #FFFFFF  (o texto primário)
// As tonalidades secundárias (painéis/bordas/texto 2.º) são DERIVADAS da
// mesma família azul-frio para contraste e estados (o briefing permite o
// ajuste); o CÁLCULO de contraste está no docs/REDESIGN-UX-UI.md §2.
// O editor C++ clássico MANTÉM o seu ui/Theme.h (o fallback por contrato
// — a coexistência; só o overlay Compose muda de identidade).
//
// A linguagem visual (FASE 4.3 do briefing): fundo escuro, azul como cor
// de acção, painéis discretos, bordas subtis, separadores consistentes,
// tipografia compacta, SEM gradientes excessivos nem botões gigantes.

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

/** Os tokens ILLUSION 2.0 (a fonte única — nenhum hex fora daqui). */
object IllusionTokens {
    // ---- a escada de superfícies (a família #1A1F2E, +luminosidade) ------
    val bg = Color(0xFF1A1F2E)          // o fundo escuro da referência
    val panel = Color(0xFF1F2537)       // painéis discretos (+1 passo)
    val panelAlt = Color(0xFF232B41)   // superfície alternativa
    val element = Color(0xFF202839)     // elementos (linhas da lista)
    val elevated = Color(0xFF293348)    // elevado (cards/sheets)

    // ---- os azuis da marca (a referência da missão) ----------------------
    val sapphire = Color(0xFF00A8FF)    // o azul PRINCIPAL (o ACENTO/acção)
    val sapphireDeep = Color(0xFF0066FF) // o azul SECUNDÁRIO (a profundidade)
    val sapphireSoft = Color(0xFF8FD5FF) // o azul claro (texto sobre escuro)
    val electric = Color(0xFF36C6FF)    // o azul-elétrico (o foco sutil)

    // ---- os textos --------------------------------------------------------
    val textPrimary = Color(0xFFFFFFFF) // o branco da referência
    val textSecondary = Color(0xFF9AA6C0)
    val textDisabled = Color(0xFF5A6683)

    // ---- os estados (funcionais — herdados: são honestos) -----------------
    val danger = Color(0xFFE5484D)
    val ok = Color(0xFF46A758)
    val warn = Color(0xFFFFB020)

    // ---- o traço (subtil, da família do fundo) ----------------------------
    val border = Color(0xFF2A3450)      // o divisor dos INATIVOS
    val borderActive = Color(0xFF00A8FF)

    // ---- superfície própria da toolbar + divisor ---------------------------
    val toolbarBg = Color(0xFF1C2232)

    // ---- o SCRIM histórico (RETIADO do layout 1.2.1: NENHUM scrim por
    //      cima da viewport 3D — o token fica pelo contrato do gate) ---------
    val scrim = Color(0xFF000000).copy(alpha = 0.55f)

    // ---- o VIDRO do hub (os painéis translúcidos sobre o triângulo — o
    //      contraste vem do border fino + o degrau de alpha, NUNCA de blur
    //      caro por frame; a legibilidade manda sobre o efeito) --------------
    val glass = Color(0xFF1F2537).copy(alpha = 0.72f)
    val glassBorder = Color(0xFF00A8FF).copy(alpha = 0.22f)
    val glassStrong = Color(0xFF131828).copy(alpha = 0.88f)

    // ---- o gradiente HORIZONTAL do hub: SÓLIDO na coluna da marca/acções
    //      e a ABRIR para o lado da lista (o triângulo respira por trás do
    //      vidro; o texto ganha sempre o contraste de leitura) ---------------
    val hubScrimSolid = Color(0xFF0A0F1A).copy(alpha = 0.82f)
    val hubScrimFade = Color(0xFF0A0F1A).copy(alpha = 0.42f)
    val hubScrimClear = Color(0xFF0A0F1A).copy(alpha = 0.10f)
    // o FUNDO por baixo do triângulo (o quadrado não cobre o ecrã — as
    // margens são desta cor da família)
    val hubEyeBack = Color(0xFF0B101C)
}

/** O esquema material3 ILLUSION 2.0 (dark #1A1F2E + azul #00A8FF). */
private val IllusionScheme: ColorScheme = darkColorScheme(
    primary = IllusionTokens.sapphire,
    onPrimary = Color(0xFFFFFFFF),
    primaryContainer = IllusionTokens.sapphireDeep,
    onPrimaryContainer = Color(0xFFD6EBFF),
    secondary = IllusionTokens.electric,
    onSecondary = Color(0xFF06121F),
    tertiary = IllusionTokens.sapphireSoft,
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
    // o REDESIGN mobile-first: a barra de navegação inferior do telemóvel
    val bottomNavH = 52.dp
    // FASE 15 (§3.3): a largura EFECTIVA da aba da navegação inferior — a
    // fonte ÚNICA (o BottomNavigationTools AFERE os slots por ESTE número e
    // o NavTabRaw desenha por ESTE número; os 56dp/64dp díspares da 1.ª
    // versão deixavam o «Mais» cortado no corpo de 360dp)
    val navTabW = 64.dp
    val touchMin = 40.dp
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
