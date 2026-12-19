package vv.goni.editor

// ILLUSION REDESIGN UX/UI — O ESPAÇO DE TRABALHO DO EDITOR (v5 — o
// MOBILE-FIRST da missão; a FASE 15 aferiu a implementação e corrigiu
// os desvios: docs/AUDITORIA-REDESIGN-FASE-15.md tem o ciclo completo).
//
// O REDESIGN troca a decisão BINÁRIA (dock cabe / gavetas) da 1.2.1 por
// TRÊS CLASSES DE APRESENTAÇÃO pela ÁREA ÚTIL do corpo (a FASE 3 do
// briefing: «não adaptar simplesmente o layout desktop através de
// redução de dimensões»; os breakpoints nascem das dimensões
// DISPONÍVEIS — largura do corpo após os insets — e não do modelo do
// dispositivo):
//
//   TELEMÓVEL (corpo < 600dp): a experiência PRÓPRIA do briefing §5.1 —
//     · a BARRA DE TOPO COMPACTA (menu principal · estado do projeto ·
//       guardar/undo/redo · play/stop — as acções secundárias vivem no
//       menu ☰, NÃO na barra);
//     · a VIEWPORT é o ecrã: TODO o corpo quando nenhum painel está
//       aberto (a prioridade espacial da missão);
//     · um PAINEL DE CADA VEZ, em FOLHA que ocupa temporariamente o
//       espaço principal (o briefing §5.5: «deve poder ocupar
//       temporariamente o espaço principal sem destruir o estado da
//       Viewport» — a selecção/câmara/rect seguem no motor; a folha
//       fecha e o buraco volta ao tamanho de sempre);
//     · a NAVEGAÇÃO INFERIOR (52dp) com as ferramentas principais e o
//       «Mais» para as restantes — ADAPTADA à largura (o briefing: «a
//       navegação deve adaptar-se à largura disponível»): cabem 7 →
//       todas directas; senão as primeiras + Mais. FASE 15 (§3.3): o
//       slot conta pela largura EFECTIVA da aba (64dp — IllusionDims.
//       navTabW) — o 56dp herdado prometia abas que NÃO cabiam e o
//       «Mais» ficava fora do ecrã no corpo de 360dp.
//
//   TABLET (600–840dp): as GAVETAS de sempre da 1.2.1 (uma de cada lado
//     por painel lateral, SEM scrim — o toque na viewport é da engine)
//     + as ferramentas na região inferior com abas.
//
//   DESKTOP (≥840dp E o dock cabe): o DOCK profissional (hierarquia à
//     esquerda · viewport ao centro · inspector à direita · ferramentas
//     em baixo, com as PEGAS e os tectos dinâmicos de sempre).
//
// O QUE SE MANTEVE (a regra «engine-preserving»):
//   · o MODELO DE MEDIDA EditorMeasure 1.2.1 INTACTO (hier 20%/160dp ·
//     insp 24%/280dp · viewport NUNCA <50% no dock) — a lei da casa e a
//     prioridade espacial da missão;
//   · o ViewportHole/ViewportGeometry (os toques e o rect AUTORITATIVO
//     publicados à engine) — a espinha dorsal;
//   · OS INSETS UMA VEZ na raiz (o gate A5 aferra);
//   · o estado SOBREVIVE à rotação e À TROCA DE CLASSE: os MESMOS
//     booleans (hierarchyOpen/inspectorOpen) desenham GAVETA no tablet
//     e FOLHA no telemóvel — a rotação do C33 (portrait 360dp ↔
//     landscape 800dp) troca a apresentação SEM perder a escolha;
//   · a instrumentação OverlayDiag (a cadeia de medida no logcat).
//
// A INSTRUMENTAÇÃO ganha a CLASSE (o modo escolhido com as dimensões
// reais — o diagnóstico do dono vê a decisão no logcat ILLUSION/OVERLAY)
// e a APRESENTAÇÃO DO PLAY (FASE 15 §5: o estado real da engine decide —
// em play o ecrã é TODO do jogo e a chrome do editor sai por inteiros;
// o rect agora mede-se DEPOIS dos insets (§3.2), a FOLHA abre com a
// VIEWPORT como 1.º ecrã no telemóvel (§3.1) e os alvos do fecho/aba
// honram os 40dp da casa).

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.ui.draw.clip
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawing
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.windowInsetsPadding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.Text
import androidx.compose.material3.VerticalDivider
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.SideEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.input.pointer.PointerId
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.ui.layout.positionInWindow
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalLayoutDirection
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.unit.dp
import kotlin.math.roundToInt

/** A aba do conjunto de ferramentas (NONE = recolhido). */
enum class BottomTab {
    NONE, ASSETS, CONSOLE, ANIMATION, DEBUGGER, PERFORMANCE,
}

/**
 * O REDESIGN — a classificação pela ÁREA ÚTIL (a FASE 3 do briefing:
 * os breakpoints pelas DIMENSÕES DISPONÍVEIS, não pelo modelo):
 *   · TELEMÓVEL: corpo < 600dp — a folha única + a navegação inferior;
 *   · TABLET: 600–840dp — as gavetas laterais + as ferramentas em baixo;
 *   · DESKTOP: ≥840dp E o dock cabe — o dock profissional com pegas.
 * A ALTURA entra nas DECISÕES de cada classe (a folha usa o corpo que
 * sobra; a gaveta é tão alta quanto o corpo) — a largura DECIDE a
 * classe porque é ela que paga os pisos dos painéis laterais.
 */
object EditorAdaptive {
    const val PHONE_MAX_W = 600f
    const val DESKTOP_MIN_W = 840f

    enum class Mode { PHONE, TABLET, DESKTOP }

    /** a classe do corpo (a largura disponível + o teste do dock). */
    fun mode(bodyW: Float, dockFits: Boolean): Mode = when {
        bodyW < PHONE_MAX_W -> Mode.PHONE
        bodyW >= DESKTOP_MIN_W && dockFits -> Mode.DESKTOP
        else -> Mode.TABLET
    }

    fun label(m: Mode): String = when (m) {
        Mode.PHONE -> "telemóvel"
        Mode.TABLET -> "tablet"
        Mode.DESKTOP -> "desktop"
    }
}

/**
 * As ferramentas da navegação inferior do telemóvel (a ordem do
 * briefing §5.1: Hierarchy · Inspector · Assets · Console · Debugger ·
 * Performance — a Animação entra pela largura quando cabe, senão no
 * menu «Mais»).
 */
enum class NavTool(val label: String) {
    HIERARCHY("Hierarquia"),
    INSPECTOR("Inspector"),
    ASSETS("Assets"),
    CONSOLE("Consola"),
    ANIMATION("Animação"),
    DEBUGGER("Debugger"),
    PERFORMANCE("Performance"),
}

/**
 * O MODELO DE MEDIDA 1.2.1 — os números do briefing, num sítio só
 * (INTACTO no redesign: os tetos/pisos continuam a preserving o
 * INVARIANTE da viewport no dock).
 */
object EditorMeasure {
    /** a Hierarquia: ~20% do corpo, piso 160dp (o briefing do dono). */
    const val HIER_PCT = 0.20f
    const val HIER_MIN = 160f
    const val HIER_MAX = 300f

    /** o Inspector: ~24% do corpo, teto 280dp (o briefing do dono). */
    const val INSP_PCT = 0.24f
    const val INSP_MIN = 180f
    const val INSP_MAX = 280f

    /** a viewport: TODO o resto, NUNCA abaixo de 50% da largura. */
    const val VIEWPORT_MIN_PCT = 0.50f

    /** as duas pegas de arrasto (10dp cada). */
    const val HANDLES_DP = 20f

    /** a largura INICIAL da Hierarquia para um corpo de screenW dp. */
    fun hierDefault(screenW: Float): Float =
        (screenW * HIER_PCT).coerceIn(HIER_MIN, HIER_MAX)

    /** a largura INICIAL do Inspector para um corpo de screenW dp. */
    fun inspDefault(screenW: Float): Float =
        (screenW * INSP_PCT).coerceIn(INSP_MIN, INSP_MAX)

    /** o TESTE DO DOCK: com os defaults, a viewport ainda honra os 50%? */
    fun dockFits(screenW: Float): Boolean =
        screenW - hierDefault(screenW) - inspDefault(screenW) -
            HANDLES_DP >= VIEWPORT_MIN_PCT * screenW

    /** o TETO dinâmico da Hierarquia (preserva o invariante da viewport). */
    fun hierCeil(screenW: Float, inspW: Float): Float =
        (screenW - inspW - HANDLES_DP - VIEWPORT_MIN_PCT * screenW)
            .coerceAtLeast(HIER_MIN).coerceAtMost(HIER_MAX)

    /** o TETO dinâmico do Inspector (preserva o invariante da viewport). */
    fun inspCeil(screenW: Float, hierW: Float): Float =
        (screenW - hierW - HANDLES_DP - VIEWPORT_MIN_PCT * screenW)
            .coerceAtLeast(INSP_MIN).coerceAtMost(INSP_MAX)

    /** a largura da gaveta da Hierarquia (≤ metade do corpo). */
    fun drawerHier(screenW: Float): Float =
        (screenW * 0.50f).coerceAtMost(320f).coerceAtLeast(HIER_MIN)

    /** a largura da gaveta do Inspector (≤ metade do corpo). */
    fun drawerInsp(screenW: Float): Float =
        (screenW * 0.50f).coerceAtMost(300f).coerceAtLeast(INSP_MIN)
}

/**
 * O PUBLISHER do rect do viewport — o ÚLTIMO rect fica AQUI porque a
 * bridge pode acordar DEPOIS do primeiro layout (o boot da engine é
 * assíncrono): o 1.º comando morre no vazio e a engine seguiria no rect
 * LEGADO do editor C++. O eco do snapshot (viewportEcho.ok=false) dispara
 * o REPUBLISH — a engine nunca fica presa ao fallback por um comando
 * perdido no arranque.
 */
internal object ViewportGeometry {
    @Volatile
    private var last: IntArray? = null

    fun publish(x: Int, y: Int, w: Int, h: Int) {
        if (w < 1 || h < 1) return
        val r = intArrayOf(x, y, w, h)
        last?.let { if (it contentEquals r) return }
        last = r
        OverlayDiag.viewportSent(x, y, w, h, again = false)
        EditorClient.send(
            "viewportRect",
            "x" to x.toFloat(), "y" to y.toFloat(),
            "w" to w.toFloat(), "h" to h.toFloat(),
        )
    }

    /** re-publica o ÚLTIMO rect (a bridge acordou tarde / reconectou). */
    fun republish() {
        last?.let { r ->
            OverlayDiag.viewportSent(r[0], r[1], r[2], r[3], again = true)
            EditorClient.send(
                "viewportRect",
                "x" to r[0].toFloat(), "y" to r[1].toFloat(),
                "w" to r[2].toFloat(), "h" to r[3].toFloat(),
            )
        }
    }
}

/**
 * O estado de layout — as escolhas do dono (painéis abertos + as medidas
 * das pegas) SOBREVIVEM à rotação e à TROCA DE CLASSE (os MESMOS
 * booleans desenham gaveta no tablet e folha no telemóvel: a rotação do
 * C33 portrait↔landscape não perde a escolha).
 */
class EditorLayoutState(
    hierarchyOpen: androidx.compose.runtime.MutableState<Boolean>,
    inspectorOpen: androidx.compose.runtime.MutableState<Boolean>,
    bottomTab: androidx.compose.runtime.MutableState<BottomTab>,
    hierWidth: androidx.compose.runtime.MutableFloatState,
    inspWidth: androidx.compose.runtime.MutableFloatState,
    bottomHeight: androidx.compose.runtime.MutableFloatState,
) {
    var hierarchyOpen by hierarchyOpen
    var inspectorOpen by inspectorOpen
    var bottomTab by bottomTab
    // as medidas ajustáveis pelas pegas (dp)
    var hierWidth by hierWidth
    var inspWidth by inspWidth
    var bottomHeight by bottomHeight

    companion object {
        /**
         * o construtor saveable — os defaults vêm do CORPO REAL (dp) e da
         * decisão de dock que O MESMO corpo produz (uma só fonte de
         * verdade; a rotação não perde NADA).
         *
         * FASE 15 (§3.1): o default da Hierarquia pela CLASSE — no
         * TELEMÓVEL fecha (a VIEWPORT é a 1.ª apresentação do ecrã; a
         * folha abria sozinha e escondia a cena); no TABLET/DESKTOP
         * mantém o comportamento 1.2.1 (gaveta/dock abertos de partida).
         * O default só vale na 1.ª composição: a ROTAÇÃO preserva a
         * ESCOLHA do dono (o rememberSaveable devolve o estado guardado)
         * e a TROCA DE CLASSE nunca destrói nada (os MESMOS booleans).
         */
        @Composable
        fun remember(bodyWidthDp: Float): EditorLayoutState {
            val docked = EditorMeasure.dockFits(bodyWidthDp)
            val phone =
                EditorAdaptive.mode(bodyWidthDp, docked) == EditorAdaptive.Mode.PHONE
            return EditorLayoutState(
                androidx.compose.runtime.saveable.rememberSaveable { mutableStateOf(!phone) },
                androidx.compose.runtime.saveable.rememberSaveable { mutableStateOf(docked) },
                androidx.compose.runtime.saveable.rememberSaveable { mutableStateOf(BottomTab.NONE) },
                androidx.compose.runtime.saveable.rememberSaveable {
                    mutableFloatStateOf(EditorMeasure.hierDefault(bodyWidthDp))
                },
                androidx.compose.runtime.saveable.rememberSaveable {
                    mutableFloatStateOf(EditorMeasure.inspDefault(bodyWidthDp))
                },
                androidx.compose.runtime.saveable.rememberSaveable {
                    mutableFloatStateOf(150f)
                },
            )
        }
    }
}

/**
 * A RAIZ do editor: o viewport NATIVO da engine por trás (o surface é
 * dela) e o esqueleto de painéis por cima — TELEMÓVEL (folha+navegação
 * inferior) · TABLET (gavetas) · DESKTOP (dock), UMA decisão pela
 * área útil, UMA largura, UM sítio de insets.
 */
@Composable
fun EditorOverlayScreen(modifier: Modifier = Modifier) {
    val snap by EditorClient.snapshot.collectAsState()
    val bridgeOk by EditorClient.bridgeOk.collectAsState()
    val view = LocalView.current
    val density = LocalDensity.current
    val layoutDir = LocalLayoutDirection.current

    // ---- OS INSETS UMA VEZ SÓ (safeDrawing NUM sítio — a raiz; 1.2.1: a
    //      janela já NÃO os consume — OverlayHost): nenhum painel, gaveta
    //      ou barra volta a aplicá-los. A FASE 15 (§3.2) põe os insets
    //      ANTES da medida: o BoxWithConstraints vive DENTRO do contentor
    //      com o padding aplicado — o maxWidth/maxHeight são o CORPO ÚTIL
    //      (a 1.ª versão media a JANELA INTEIRA: um corpo de 590dp num
    //      telemóvel landscape com cutout/gestos dizia TABLET pela janela
    //      de 620dp — os breakpoints «pela área útil» ficavam mentira).
    val insTop = WindowInsets.safeDrawing.getTop(density)
    val insBottom = WindowInsets.safeDrawing.getBottom(density)
    val insLeft = WindowInsets.safeDrawing.getLeft(density, layoutDir)
    val insRight = WindowInsets.safeDrawing.getRight(density, layoutDir)
    SideEffect {
        OverlayDiag.composeInsets("raiz", insTop, insBottom, insLeft, insRight)
    }

    Box(modifier = modifier.background(IllusionTokens.bg)) {
        Box(
            Modifier
                .fillMaxSize()
                .windowInsetsPadding(WindowInsets.safeDrawing),
        ) {
            BoxWithConstraints(Modifier.fillMaxSize()) {
                // ---- O MODELO DE MEDIDA sobre o CORPO REAL (PÓS-INSETS) ---
                val maxW = maxWidth.value
                val maxH = maxHeight.value
                val layout = EditorLayoutState.remember(maxW)

                // os TETOS dinâmicos preservam o INVARIANTE (viewport ≥ 50%):
                // as pegas NUNCA deixam os painéis comer o corpo
                val hierW = layout.hierWidth.coerceIn(
                    EditorMeasure.HIER_MIN,
                    EditorMeasure.hierCeil(maxW, layout.inspWidth),
                )
                val inspW = layout.inspWidth.coerceIn(
                    EditorMeasure.INSP_MIN,
                    EditorMeasure.inspCeil(maxW, hierW),
                )
                val viewportW = maxW - hierW - inspW - EditorMeasure.HANDLES_DP
                // o DOCK só quando a viewport HONRA os 50% — senão GAVETAS (as
                // gavetas por cima da viewport: o espaço 3D é sagrado, o dono
                // nunca o perde de vista)
                val wide = viewportW >= EditorMeasure.VIEWPORT_MIN_PCT * maxW

                // ---- A CLASSE pela ÁREA ÚTIL (o REDESIGN §5.4) -------------
                val mode = EditorAdaptive.mode(maxW, wide)
                val compact = mode == EditorAdaptive.Mode.PHONE

                // FASE 15 §5 — o estado REAL da engine decide a APRESENTAÇÃO
                // (o snapshot é a fonte única; o play/pause/stop da engine
                // muda-o e a recomposição troca o ecrã inteiro)
                val playing = snap.play.mode

                // A INSTRUMENTAÇÃO do layout (on-change): o corpo, a decisão e as
                // larguras REAIS — o modelo de medida em números no logcat
                SideEffect {
                    OverlayDiag.layout(
                        maxW, maxH, wide, hierW, inspW, viewportW,
                        layout.hierarchyOpen, layout.inspectorOpen,
                    )
                    OverlayDiag.paneMode(EditorAdaptive.label(mode))
                    OverlayDiag.playPresentation(playing)
                }

                // A DEFESA do comando perdido: a bridge acorda DEPOIS do primeiro
                // layout (o boot da engine é assíncrono) — o 1.º viewportRect
                // morre no vazio e a engine seguiria no rect LEGADO. O eco diz
                // ok=false → REPUBLICA o último rect (o par comando→eco da bridge)
                LaunchedEffect(snap.viewportEcho) {
                    val e = snap.viewportEcho
                    OverlayDiag.viewportEcho(e.ok, e.x, e.y, e.w, e.h)
                    if (!e.ok) {
                        kotlinx.coroutines.delay(150)
                        ViewportGeometry.republish()
                    }
                }


                // ---- FASE 15 §5 — O PLAY: A APRESENTAÇÃO EXCLUSIVA DO JOGO
                // A engine renderiza o jogo no ECRÃ INTEIRO (sem scissor no
                // play — main.cpp) e a SUA barra (pausar/stop — a UI do
                // JOGO, não a de edição) desenha na safe-area POR BAIXO
                // desta janela; o buraco encaminha os toques à engine pelo
                // MESMO InputState — a barra e os TouchControls respondem.
                // NADA do editor Compose fica no ecrã (a barra de topo, a
                // navegação, a barra de estado, as folhas: tudo sai por
                // inteiros); o STOP repõe o editor EXACTO (o estado segue
                // nos rememberSaveable e na engine — a selecção/câmara/rect
                // nunca foram tocados). O PAUSE congela o mundo mantendo o
                // estado (a barra da engine diz «em pausa»).
                if (playing) {
                    Box(Modifier.fillMaxSize()) {
                        ViewportHole(Modifier.fillMaxSize())
                    }
                    return@BoxWithConstraints
                }

                Column(Modifier.fillMaxSize()) {
                    // ---- A TOOLBAR (a SUA região, com o divisor) -----
                    // COMPACTA no telemóvel (o briefing §5.1: o menu · o
                    // estado · guardar/undo/redo · play/stop — o resto no ☰)
                    EditorTopBar(
                        snap = snap,
                        bridgeOk = bridgeOk,
                        layout = layout,
                        wide = wide,
                        compact = compact,
                        onExitEditor = {
                            (view.context as? android.app.Activity)?.finish()
                        },
                        onClassicUi = {
                            // o FALLBACK da UI clássica C++ (o briefing: «do
                            // not remove the classic editor fallback»): os painéis
                            // C++ voltam e o overlay DESLIGA-SE (a janela morre
                            // para os toques chegarem ao editor C++; voltar =
                            // reabrir a app — o onResume religa)
                            EditorClient.send("setOverlay", "on" to false)
                            (view.context as? android.app.Activity)?.let { act ->
                                OverlayHost.detach(act)
                            }
                        },
                    )

                    // ---- O CORPO: dock OU gavetas OU folha — UMA decisão ----
                    Box(Modifier.weight(1f).fillMaxWidth()) {
                        if (compact) {
                            // ---- O TELEMÓVEL: a viewport é o ecrã; um
                            //      painel de cada vez em FOLHA ---------------
                            val phoneSheet: NavTool? = when {
                                layout.hierarchyOpen -> NavTool.HIERARCHY
                                layout.inspectorOpen -> NavTool.INSPECTOR
                                layout.bottomTab == BottomTab.ASSETS -> NavTool.ASSETS
                                layout.bottomTab == BottomTab.CONSOLE -> NavTool.CONSOLE
                                layout.bottomTab == BottomTab.ANIMATION -> NavTool.ANIMATION
                                layout.bottomTab == BottomTab.DEBUGGER -> NavTool.DEBUGGER
                                layout.bottomTab == BottomTab.PERFORMANCE ->
                                    NavTool.PERFORMANCE
                                else -> null
                            }
                            if (phoneSheet == null) {
                                Box(Modifier.fillMaxSize()) {
                                    ViewportHole(Modifier.fillMaxSize())
                                    ViewportToolbar(snap = snap)
                                }
                            } else {
                                PanelSheet(
                                    tool = phoneSheet,
                                    snap = snap,
                                    onClose = { closeAllPhone(layout) },
                                )
                            }
                        } else {
                            // ---- TABLET/DESKTOP: o corpo de sempre -----------
                            Row(Modifier.fillMaxSize()) {
                                if (wide && layout.hierarchyOpen) {
                                    // 1. a HIERARQUIA À ESQUERDA — ANCORADA à borda
                                    Box(
                                        Modifier
                                            .width(hierW.dp)
                                            .fillMaxHeight()
                                            .background(IllusionTokens.panel),
                                    ) {
                                        HierarchyPanel(snap = snap, modifier = Modifier.fillMaxSize())
                                    }
                                    // a PEGA da largura (o teto preserva os 50%)
                                    VDragHandle { delta ->
                                        layout.hierWidth =
                                            (layout.hierWidth + delta).coerceIn(
                                                EditorMeasure.HIER_MIN,
                                                EditorMeasure.hierCeil(maxW, inspW),
                                            )
                                    }
                                }

                                // 2. o VIEWPORT AO CENTRO — TODO o espaço
                                //    restante (weight 1f); o rect é PUBLICADO à
                                //    engine e as ferramentas flutuam na borda de
                                //    CIMA do buraco
                                Box(Modifier.weight(1f).fillMaxHeight()) {
                                    ViewportHole(Modifier.fillMaxSize())
                                    ViewportToolbar(snap = snap)
                                }

                                if (wide && layout.inspectorOpen) {
                                    // 3. o INSPECTOR À DIREITA — ANCORADO à borda
                                    VDragHandle { delta ->
                                        layout.inspWidth =
                                            (layout.inspWidth - delta).coerceIn(
                                                EditorMeasure.INSP_MIN,
                                                EditorMeasure.inspCeil(maxW, hierW),
                                            )
                                    }
                                    Box(
                                        Modifier
                                            .width(inspW.dp)
                                            .fillMaxHeight()
                                            .background(IllusionTokens.panel),
                                    ) {
                                        InspectorPanel(snap = snap, modifier = Modifier.fillMaxSize())
                                    }
                                }
                            }

                            // ---- AS GAVETAS do estreito (1.2.1: SEM scrim — o
                            //      toque na viewport é da ENGINE, nenhum
                            //      composable opaco cobre o buraco; fecha-se pelo
                            //      toggle da toolbar, sempre visível no alto) ----
                            if (!wide && layout.hierarchyOpen) {
                                Box(
                                    Modifier
                                        .align(Alignment.CenterStart)
                                        .fillMaxHeight()
                                        .width(EditorMeasure.drawerHier(maxW).dp)
                                        .background(IllusionTokens.panel),
                                ) {
                                    HierarchyPanel(snap = snap, modifier = Modifier.fillMaxSize())
                                    VerticalDivider(
                                        Modifier
                                            .align(Alignment.CenterEnd)
                                            .fillMaxHeight(),
                                    )
                                }
                            }
                            if (!wide && layout.inspectorOpen) {
                                Box(
                                    Modifier
                                        .align(Alignment.CenterEnd)
                                        .fillMaxHeight()
                                        .width(EditorMeasure.drawerInsp(maxW).dp)
                                        .background(IllusionTokens.panel),
                                ) {
                                    InspectorPanel(snap = snap, modifier = Modifier.fillMaxSize())
                                    VerticalDivider(
                                        Modifier
                                            .align(Alignment.CenterStart)
                                            .fillMaxHeight(),
                                    )
                                }
                            }
                        }
                    }

                    // ---- o CONJUNTO DE FERRAMENTAS INFERIOR (tablet/desktop;
                    //      no telemóvel as ferramentas vivem na FOLHA) --------
                    if (!compact) {
                        val maxBottomH = (maxH * 0.55f).coerceAtLeast(120f)
                        if (layout.bottomTab != BottomTab.NONE) {
                            Column(
                                Modifier
                                    .fillMaxWidth()
                                    .height(layout.bottomHeight.coerceIn(120f, maxBottomH).dp)
                                    .background(IllusionTokens.panel),
                            ) {
                                HDragHandle { delta ->
                                    layout.bottomHeight =
                                        (layout.bottomHeight - delta).coerceIn(120f, maxBottomH)
                                }
                                BottomTabsHeader(layout)
                                when (layout.bottomTab) {
                                    BottomTab.ASSETS -> AssetsPanel(
                                        snap = snap,
                                        modifier = Modifier.weight(1f),
                                    )
                                    BottomTab.CONSOLE -> ConsolePanel(
                                        snap = snap,
                                        modifier = Modifier.weight(1f),
                                    )
                                    BottomTab.ANIMATION -> AnimationPanel(
                                        snap = snap,
                                        modifier = Modifier.weight(1f),
                                    )
                                    BottomTab.DEBUGGER -> DebuggerPanel(
                                        snap = snap,
                                        modifier = Modifier.weight(1f),
                                    )
                                    BottomTab.PERFORMANCE -> PerformancePanel(
                                        snap = snap,
                                        modifier = Modifier.weight(1f),
                                    )
                                    BottomTab.NONE -> {}
                                }
                            }
                        }
                    }

                    // ---- A NAVEGAÇÃO INFERIOR do telemóvel (o briefing §5.1) --
                    if (compact) {
                        BottomNavigationTools(
                            snap = snap,
                            layout = layout,
                            bodyW = maxW,
                        )
                    }

                    // a BARRA DE ESTADO (a barra inferior fina do briefing)
                    StatusBar(snap = snap, bridgeOk = bridgeOk)
                }
            }
        }
    }
}

/**
 * fecha TODOS os painéis do telemóvel (a folha devolve o espaço à
 * viewport — o estado da engine segue intacto: selecção/câmara/rect).
 */
internal fun closeAllPhone(layout: EditorLayoutState) {
    layout.hierarchyOpen = false
    layout.inspectorOpen = false
    layout.bottomTab = BottomTab.NONE
}

/**
 * abre UMA ferramenta no telemóvel (a exclusividade da folha única: o
 * briefing — os painéis NÃO ficam abertos em simultâneo no estreito).
 */
internal fun openPhoneTool(layout: EditorLayoutState, tool: NavTool) {
    // o toggle: a MESMA ferramenta fecha ao tocar de novo
    val already = when (tool) {
        NavTool.HIERARCHY -> layout.hierarchyOpen
        NavTool.INSPECTOR -> layout.inspectorOpen
        NavTool.ASSETS -> layout.bottomTab == BottomTab.ASSETS
        NavTool.CONSOLE -> layout.bottomTab == BottomTab.CONSOLE
        NavTool.ANIMATION -> layout.bottomTab == BottomTab.ANIMATION
        NavTool.DEBUGGER -> layout.bottomTab == BottomTab.DEBUGGER
        NavTool.PERFORMANCE -> layout.bottomTab == BottomTab.PERFORMANCE
    }
    closeAllPhone(layout)
    if (!already) {
        when (tool) {
            NavTool.HIERARCHY -> layout.hierarchyOpen = true
            NavTool.INSPECTOR -> layout.inspectorOpen = true
            NavTool.ASSETS -> layout.bottomTab = BottomTab.ASSETS
            NavTool.CONSOLE -> layout.bottomTab = BottomTab.CONSOLE
            NavTool.ANIMATION -> layout.bottomTab = BottomTab.ANIMATION
            NavTool.DEBUGGER -> layout.bottomTab = BottomTab.DEBUGGER
            NavTool.PERFORMANCE -> layout.bottomTab = BottomTab.PERFORMANCE
        }
    }
}

/**
 * A FOLHA do telemóvel: o cabeçalho (o título + o fechar) + o painel
 * REAL por trás (os composables de sempre — a folha é só o CONTÊINER).
 */
@Composable
private fun PanelSheet(
    tool: NavTool,
    snap: EditorSnapshot,
    onClose: () -> Unit,
) {
    Column(Modifier.fillMaxSize().background(IllusionTokens.panel)) {
        // o cabeçalho da folha: a barra de acento + o título + o X
        Row(
            Modifier
                .fillMaxWidth()
                .height(IllusionDims.rowH)
                .background(IllusionTokens.panelAlt)
                .padding(start = 12.dp, end = 4.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            androidx.compose.foundation.layout.Box(
                Modifier
                    .size(width = 3.dp, height = 16.dp)
                    .background(IllusionTokens.sapphire),
            )
            Text(
                tool.label.uppercase(),
                style = androidx.compose.material3.MaterialTheme.typography.labelMedium,
                color = IllusionTokens.textPrimary,
                modifier = Modifier
                    .weight(1f)
                    .padding(start = 8.dp),
            )
            androidx.compose.material3.Icon(
                IllusionIcons.close,
                contentDescription = "fechar o painel",
                tint = IllusionTokens.textSecondary,
                modifier = Modifier
                    .size(IllusionDims.touchMin)
                    .clickable(onClick = onClose)
                    .padding(8.dp),
            )
        }
        HorizontalDividerColor()
        when (tool) {
            NavTool.HIERARCHY -> HierarchyPanel(snap = snap, modifier = Modifier.weight(1f))
            NavTool.INSPECTOR -> InspectorPanel(snap = snap, modifier = Modifier.weight(1f))
            NavTool.ASSETS -> AssetsPanel(snap = snap, modifier = Modifier.weight(1f))
            NavTool.CONSOLE -> ConsolePanel(snap = snap, modifier = Modifier.weight(1f))
            NavTool.ANIMATION -> AnimationPanel(snap = snap, modifier = Modifier.weight(1f))
            NavTool.DEBUGGER -> DebuggerPanel(snap = snap, modifier = Modifier.weight(1f))
            NavTool.PERFORMANCE -> PerformancePanel(snap = snap, modifier = Modifier.weight(1f))
        }
    }
}

/**
 * A NAVEGAÇÃO INFERIOR do telemóvel (52dp): as ferramentas principais
 * directas + o «Mais» para as restantes — ADAPTADA à largura (o
 * briefing §5.1: «a navegação deve adaptar-se à largura disponível»):
 * a 360dp cabem 4 abas + Mais; mais largas ganham mais abas directas.
 */
@Composable
private fun BottomNavigationTools(
    snap: EditorSnapshot,
    layout: EditorLayoutState,
    bodyW: Float,
) {
    val all = NavTool.entries
    // FASE 15 (§3.3): o slot pela largura EFECTIVA da aba (64dp — o MESMO
    // número que o NavTabRaw desenha; o 56dp herdado da fase anterior
    // prometia abas que NÃO cabiam: no corpo de 360dp saíam 6 slots →
    // 5 abas + Mais = 6×64 = 384dp > 360dp e o «Mais» ficava cortado)
    val slots = (bodyW / IllusionDims.navTabW.value).toInt().coerceAtLeast(2)
    val direct: List<NavTool> =
        if (slots >= all.size) all else all.take(slots - 1)
    val hidden: List<NavTool> = all.filter { it !in direct }

    Row(
        Modifier
            .fillMaxWidth()
            .height(IllusionDims.bottomNavH)
            .background(IllusionTokens.toolbarBg.copy(alpha = 0.99f))
            .horizontalScroll(rememberScrollState()),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        direct.forEach { tool ->
            NavTab(
                tool = tool,
                active = isToolActive(layout, tool),
            ) {
                openPhoneTool(layout, tool)
            }
        }
        if (hidden.isNotEmpty()) {
            // o «Mais»: o menu com as ferramentas que não couberam
            var open by remember { mutableStateOf(false) }
            Box {
                NavTabRaw(
                    label = "Mais",
                    icon = IllusionIcons.more,
                    active = false,
                    onOpen = { open = true },
                )
                DropdownMenu(
                    expanded = open,
                    onDismissRequest = { open = false },
                    containerColor = IllusionTokens.elevated,
                ) {
                    hidden.forEach { tool ->
                        DropdownMenuItem(
                            text = {
                                Text(
                                    tool.label,
                                    color = IllusionTokens.textPrimary,
                                )
                            },
                            leadingIcon = {
                                androidx.compose.material3.Icon(
                                    navIcon(tool),
                                    contentDescription = tool.label,
                                    tint = if (isToolActive(layout, tool)) {
                                        IllusionTokens.sapphire
                                    } else {
                                        IllusionTokens.textSecondary
                                    },
                                    modifier = Modifier.size(20.dp),
                                )
                            },
                            onClick = {
                                open = false
                                openPhoneTool(layout, tool)
                            },
                        )
                    }
                }
            }
        }
    }
}

/** o ícone de cada ferramenta da navegação (o vocabulário da casa). */
private fun navIcon(tool: NavTool) = when (tool) {
    NavTool.HIERARCHY -> IllusionIcons.hierarchy
    NavTool.INSPECTOR -> IllusionIcons.inspector
    NavTool.ASSETS -> IllusionIcons.assets
    NavTool.CONSOLE -> IllusionIcons.console
    NavTool.ANIMATION -> IllusionIcons.timeline
    NavTool.DEBUGGER -> IllusionIcons.bug
    NavTool.PERFORMANCE -> IllusionIcons.gauge
}

/** a ferramenta está aberta (a folha do telemóvel)? */
private fun isToolActive(layout: EditorLayoutState, tool: NavTool): Boolean = when (tool) {
    NavTool.HIERARCHY -> layout.hierarchyOpen
    NavTool.INSPECTOR -> layout.inspectorOpen
    NavTool.ASSETS -> layout.bottomTab == BottomTab.ASSETS
    NavTool.CONSOLE -> layout.bottomTab == BottomTab.CONSOLE
    NavTool.ANIMATION -> layout.bottomTab == BottomTab.ANIMATION
    NavTool.DEBUGGER -> layout.bottomTab == BottomTab.DEBUGGER
    NavTool.PERFORMANCE -> layout.bottomTab == BottomTab.PERFORMANCE
}

/** UMA aba da navegação (o alvo de 40dp da casa + o rótulo compacto). */
@Composable
private fun NavTab(
    tool: NavTool,
    active: Boolean,
    onOpen: () -> Unit,
) {
    NavTabRaw(
        label = tool.label,
        icon = navIcon(tool),
        active = active,
        onOpen = onOpen,
    )
}

@Composable
private fun NavTabRaw(
    label: String,
    icon: androidx.compose.ui.graphics.vector.ImageVector,
    active: Boolean,
    onOpen: () -> Unit,
) {
    Column(
        Modifier
            .width(IllusionDims.navTabW)
            .fillMaxHeight()
            .clickable(onClick = onOpen)
            .padding(vertical = 4.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = androidx.compose.foundation.layout.Arrangement.Center,
    ) {
        androidx.compose.material3.Icon(
            icon,
            contentDescription = label,
            tint = if (active) IllusionTokens.sapphire else IllusionTokens.textSecondary,
            modifier = Modifier.size(22.dp),
        )
        Text(
            label,
            style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
            color = if (active) IllusionTokens.sapphire else IllusionTokens.textSecondary,
            maxLines = 1,
        )
    }
}

/**
 * O cabeçalho de abas do conjunto de ferramentas (o desenho da 1.2.0 +
 * o REDESIGN: Debugger e Performance entram na região inferior do
 * tablet/desktop — a fila faz scroll se faltar espaço).
 */
@Composable
private fun BottomTabsHeader(layout: EditorLayoutState) {
    Row(
        Modifier
            .fillMaxWidth()
            .height(IllusionDims.rowH)
            .background(IllusionTokens.panelAlt)
            .padding(horizontal = 6.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        TabLabel("Assets", layout.bottomTab == BottomTab.ASSETS) {
            layout.bottomTab = BottomTab.ASSETS
        }
        TabLabel("Consola", layout.bottomTab == BottomTab.CONSOLE) {
            layout.bottomTab = BottomTab.CONSOLE
        }
        TabLabel("Animação", layout.bottomTab == BottomTab.ANIMATION) {
            layout.bottomTab = BottomTab.ANIMATION
        }
        TabLabel("Debugger", layout.bottomTab == BottomTab.DEBUGGER) {
            layout.bottomTab = BottomTab.DEBUGGER
        }
        TabLabel("Performance", layout.bottomTab == BottomTab.PERFORMANCE) {
            layout.bottomTab = BottomTab.PERFORMANCE
        }
        Spacer(Modifier.weight(1f))
        androidx.compose.material3.Icon(
            IllusionIcons.close,
            contentDescription = "fechar o painel de ferramentas",
            tint = IllusionTokens.textSecondary,
            modifier = Modifier
                .size(IllusionDims.touchMin)
                .clickable { layout.bottomTab = BottomTab.NONE }
                .padding(8.dp),
        )
    }
}

@Composable
private fun TabLabel(text: String, active: Boolean, onClick: () -> Unit) {
    // UI2-INTEGRAÇÃO (docs/AUDITORIA-CORRECCAO-UI2-INTEGRACAO.md) — a altura mínima de 40dp (a lei do
    // toque da casa, o MESMO remédio da FASE 15 nos chips da consola: o
    // rótulo de texto ficava a ~30dp de alvo no cabeçalho das abas)
    Text(
        text,
        style = androidx.compose.material3.MaterialTheme.typography.labelMedium,
        color = if (active) IllusionTokens.sapphire else IllusionTokens.textSecondary,
        modifier = Modifier
            .heightIn(min = IllusionDims.touchMin)
            .clip(CircleShape)
            .clickable(onClick = onClick)
            .padding(horizontal = 12.dp, vertical = 8.dp),
    )
}

// ---------------------------------------------------------------------------
// AS PEGAS de redimensionamento (a faixa de 10dp; o arrasto devolve o
// DELTA em dp ao dono do painel; os TETOS dinâmicos preservam o
// invariante da viewport — 1.2.1)
// ---------------------------------------------------------------------------
@Composable
private fun VDragHandle(onDrag: (Float) -> Unit) {
    Box(
        Modifier
            .width(10.dp)
            .fillMaxHeight()
            .background(IllusionTokens.bg)
            .pointerInput(Unit) {
                detectDragGestures { change, dragAmount ->
                    change.consume()
                    onDrag(dragAmount.x / density)
                }
            },
    ) {
        Box(
            Modifier
                .width(2.dp)
                .height(44.dp)
                .align(Alignment.Center)
                .background(IllusionTokens.border),
        )
    }
}

@Composable
private fun HDragHandle(onDrag: (Float) -> Unit) {
    Box(
        Modifier
            .fillMaxWidth()
            .height(10.dp)
            .background(IllusionTokens.bg)
            .pointerInput(Unit) {
                detectDragGestures { change, dragAmount ->
                    change.consume()
                    onDrag(dragAmount.y / density)
                }
            },
    ) {
        Box(
            Modifier
                .width(44.dp)
                .height(2.dp)
                .align(Alignment.Center)
                .background(IllusionTokens.border),
        )
    }
}

/**
 * O BURACO do viewport: transparente, encaminha CADA evento de CADA
 * ponteiro à engine pela bridge (o InputState puro — o mesmo caminho do
 * AInputQueue; o orbit, o pinch e o gizmo funcionam por baixo). Os ids de
 * ponteiro do Compose mapeiam a slots 0..7 (o teto do InputState).
 *
 * O MODELO DE MEDIDA AUTORITATIVO em DOIS atos:
 *   · o RECT do buraco é PUBLICADO à engine (`viewportRect`, px, coords
 *     da SUPERFÍCIE) a CADA mudança de layout — a engine recorta o pass
 *     3D/o aspect/o gizmo/o orbit/o pick por ELE;
 *   · os TOQUES viajam em coords da SUPERFÍCIE: a posição do buraco NA
 *     JANELA + a origem da janela NO ECRÃ (getLocationOnScreen) a CADA
 *     evento (a 1.2.1 LOGA a origem — a prova de que a soma bate certo).
 */
@Composable
fun ViewportHole(modifier: Modifier = Modifier) {
    val view = LocalView.current
    // a origem do buraco NO ECRÃ (a superfície da engine nasce em 0,0 —
    // o ecrã É o espaço dela); o PUBLISH passa pelo ViewportGeometry (o
    // dedup + o re-publish do eco vivem LÁ)
    var originOnScreen by remember { mutableStateOf(Offset.Zero) }

    Box(
        modifier = modifier
            .onGloballyPositioned { coords ->
                // a posição do buraco NA JANELA do diálogo + a origem do
                // diálogo NO ECRÃ = a posição NO ECRÃ (o espaço da engine)
                val posInWindow = coords.positionInWindow()
                val viewInWindow = IntArray(2)
                val viewOnScreen = IntArray(2)
                view.getLocationInWindow(viewInWindow)
                view.getLocationOnScreen(viewOnScreen)
                originOnScreen = Offset(
                    posInWindow.x - viewInWindow[0] + viewOnScreen[0],
                    posInWindow.y - viewInWindow[1] + viewOnScreen[1],
                )
                // 1.2.1 — A ORIGEM LOGADA (a soma que produziu o rect)
                OverlayDiag.viewportOrigin(
                    posInWindow.x, posInWindow.y,
                    viewInWindow[0], viewInWindow[1],
                    viewOnScreen[0], viewOnScreen[1],
                    originOnScreen.x, originOnScreen.y,
                )
                ViewportGeometry.publish(
                    originOnScreen.x.roundToInt(),
                    originOnScreen.y.roundToInt(),
                    coords.size.width,
                    coords.size.height,
                )
            }
            .pointerInput(Unit) {
                val slots = HashMap<PointerId, Int>()
                awaitEachGesture {
                    val first = awaitFirstDown(requireUnconsumed = false)
                    val slot = slots.getOrPut(first.id) { slots.size % 8 }
                    val ox = originOnScreen.x
                    val oy = originOnScreen.y
                    EditorClient.send(
                        "touchDown",
                        "x" to first.position.x + ox,
                        "y" to first.position.y + oy,
                        "pointerId" to slot,
                    )
                    while (true) {
                        val event = awaitPointerEvent()
                        var anyPressed = false
                        for (change in event.changes) {
                            val s = slots[change.id] ?: continue
                            if (change.pressed) {
                                anyPressed = true
                                EditorClient.send(
                                    "touchMove",
                                    "x" to change.position.x + ox,
                                    "y" to change.position.y + oy,
                                    "pointerId" to s,
                                )
                            } else if (slots.containsKey(change.id)) {
                                EditorClient.send(
                                    "touchUp",
                                    "x" to change.position.x + ox,
                                    "y" to change.position.y + oy,
                                    "pointerId" to s,
                                )
                                slots.remove(change.id)
                            }
                        }
                        if (!anyPressed) break
                    }
                }
            },
    )
}
