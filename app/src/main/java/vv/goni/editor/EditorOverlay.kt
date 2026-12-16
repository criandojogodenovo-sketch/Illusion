package vv.goni.editor

// ILLUSION 1.2.1 — O ESPAÇO DE TRABALHO DO EDITOR (v3 — o repair do C33).
//
// O DONO VIU A 1.2.0 FALHAR no Realme C33 (1600×720 px, landscape 800×360
// dp): o Inspector SOLTO NO CENTRO, a viewport 3D em FATIA de ~64px, as
// faixas pretas laterais e a Hierarquia escura. O AUDIT 1.2.1 (com
// ficheiro:linha no RELATORIO-1.2.1.md §1) achou a CADEIA de causas:
//
//   1. A JANELA: o Dialog nascia com o tema POR DEFEITO — FLUTUANTE
//      (apertada à largura-padrão dos diálogos) e com o decor a CONSUMIR
//      os insets; a raiz Compose aplicava-os UMA SEGUNDA vez → painéis
//      desancorados das bordas (a cura vive no OverlayHost 1.2.1 + no
//      styles.xml: tema NÃO-flutuante + decorFitsSystemWindows=false +
//      cutout shortEdges);
//   2. A DECISÃO DO LAYOUT MISTURAVA DUAS LARGURAS: os defaults liam
//      cfg.screenWidthDp (a configuração da ACTIVITY) mas a decisão
//      dock/gaveta media o maxWidth do DIÁLOGO — quando a janela era
//      apertada, os defaults diziam «largo» e o layout desenhava
//      «gavetas»: o drawer do inspector cobria tudo com o scrim e a
//      hierarquia ficava ESCURA (a «hierarquia vazia» do dono);
//   3. O INVARIANTE DA VIEWPORT NÃO EXISTIA: as pegas deixavam os painéis
//      comer o corpo (hier 180-340 + insp 210-380 num ecrã de 800dp
//      podia deixar ~216dp de buraco — a 1.1.0 outra vez).
//
// O MODELO DE MEDIDA 1.2.1 (o briefing do dono, em fórmulas):
//   · BARRA DE TOPO em cima, BARRA DE ESTADO fina em baixo;
//   · HIERARQUIA à esquerda: ~20% do corpo, piso 160dp;
//   · INSPECTOR à direita: ~24% do corpo, teto 280dp;
//   · VIEWPORT ao centro: TODO o espaço restante e NUNCA < 50% da
//     largura — as pegas clampeiam contra o invariante; se nem os pisos
//     couberem (corpo < 720dp), os painéis passam a GAVETAS sobre a
//     viewport (ancoradas às bordas, SEM scrim: o toque na viewport é da
//     engine, nenhum composable opaco cobre o buraco).
//
// A INSTRUMENTAÇÃO (o diagnóstico com evidência) viaja NO MESMO código:
// OverlayDiag publica — SEMPRE NA MUDANÇA — a janela, os insets, o rect
// enviado, o eco da engine e as larguras REAIS dos painéis
// (adb logcat -s ILLUSION/OVERLAY).

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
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
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.VerticalDivider
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.SideEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.saveable.rememberSaveable
import vv.goni.settings.EditorSettingsWindow
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.ui.layout.positionInRoot
import androidx.compose.ui.layout.positionInWindow
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalLayoutDirection
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.unit.dp
import kotlin.math.roundToInt
import vv.goni.hub.HubIconButton

/** O MODELO DE MEDIDA 1.2.1 — os números do briefing, num sítio só. */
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
 *
 * 1.2.1 — cada ENVIO é LOGADO (o par comando→eco da medida: o
 * «viewport-enviado» aqui, o «bridge: viewport Compose» NA ENGINE e o
 * «viewport USADO» pós-clamp no main.cpp — a cadeia inteira no logcat).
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
 * das pegas) SOBREVIVEM à rotação (os rememberSaveable do chamador).
 *
 * 1.2.1 — UMA SÓ LARGURA: os DEFAULTS nascem do CORPO REAL (o maxWidth
 * da BoxWithConstraints — a largura que o DIALOG deu), nunca da
 * configuração da activity (a 1.2.0 misturava as duas e os defaults
 * «largo» caíam num layout de gavetas apertado). Se nem os pisos
 * couberem, o inspector nasce FECHADO (a gaveta da hierarquia deixa de
 * nascer escondida).
 */
class EditorLayoutState(
    hierarchyOpen: androidx.compose.runtime.MutableState<Boolean>,
    inspectorOpen: androidx.compose.runtime.MutableState<Boolean>,
    window: androidx.compose.runtime.MutableState<WorkspaceWindow>,
    hierWidth: androidx.compose.runtime.MutableFloatState,
    inspWidth: androidx.compose.runtime.MutableFloatState,
    bottomDockTab: androidx.compose.runtime.MutableState<Int>,
    dockHeightDp: androidx.compose.runtime.MutableFloatState,
    // 1.2.21 (Bloco B · o print 1.2.19: «a toolbar do viewport é alta»):
    // a fila de ferramentas RECOLHÍVEL (o chevron da própria fila; o
    // default é ABERTA — o dono dobra quando quer o alto da viewport)
    viewportToolsOpen: androidx.compose.runtime.MutableState<Boolean>,
) {
    var hierarchyOpen by hierarchyOpen
    var inspectorOpen by inspectorOpen
    var window by window
    // as medidas ajustáveis pelas pegas (dp)
    var hierWidth by hierWidth
    var inspWidth by inspWidth

    // 1.2.10 (FASE 3.2) — o separador ATIVO do painel inferior do mockup
    // (−1 = recolhido; 0 consola · 1 definições · 2 desempenho · 3 animação)
    var bottomDockTab by bottomDockTab

    // 1.2.16 (Bloco D · a fase de paridade) — a ALTURA do dock
    // AJUSTÁVEL pela pega (o «redimensionável estilo Godot» do dono; o
    // clamp por separador vive no EditorBottomDock: a Animação até 50%
    // do corpo, os outros ~35%)
    var dockHeightDp by dockHeightDp

    // 1.2.21 (Bloco B) — a toolbar do viewport RECOLHÍVEL (o chevron)
    var viewportToolsOpen by viewportToolsOpen

    companion object {
        /**
         * o construtor saveable — os defaults vêm do CORPO REAL (dp) e da
         * decisão de dock que O MESMO corpo produz (uma só fonte de
         * verdade; a rotação não perde NADA).
         */
        @Composable
        fun remember(bodyWidthDp: Float): EditorLayoutState {
            val docked = EditorMeasure.dockFits(bodyWidthDp)
            // 1.2.30 (R-088): a altura do dock LIDA DAS DEFINIÇÕES uma vez
            // por composição (o valor que o dono arrastou noutra sessão;
            // -1 = nunca escolheu → o default de 38% aplica; o saveable
            // abaixo é o dono da rotação, a pref é o dono do reinício)
            val appCtx = androidx.compose.ui.platform.LocalContext.current
                .applicationContext
            val dockHeightSaved = remember {
                vv.goni.settings.AppSettingsStore.dockHeight(appCtx)
            }
            return EditorLayoutState(
                androidx.compose.runtime.saveable.rememberSaveable { mutableStateOf(true) },
                androidx.compose.runtime.saveable.rememberSaveable { mutableStateOf(docked) },
                rememberSaveable { mutableStateOf(WorkspaceWindow.NONE) },
                androidx.compose.runtime.saveable.rememberSaveable {
                    mutableFloatStateOf(EditorMeasure.hierDefault(bodyWidthDp))
                },
                androidx.compose.runtime.saveable.rememberSaveable {
                    mutableFloatStateOf(EditorMeasure.inspDefault(bodyWidthDp))
                },
                // 1.2.10 — o dock inferior NASCE RECOLHIDO (só a fila de
                // separadores; o dono abre o que quer)
                rememberSaveable { mutableStateOf(-1) },
                // 1.2.16 — a altura do dock (dp). 1.2.30 (R-088): o
                // DEFAULT morre (era 188f fixo — no C33 o clamp degenerado
                // engolia o corpo); agora é o sentinel -1 («ainda não
                // escolheu» → o DEFAULT de 38% do corpo na dockApplied) e
                // a ESCOLHA do dono (a pega) persiste nas definições
                // (AppSettingsStore.dockHeight — o pedido: «o dono arrasta
                // a barra para o alargar (guarda a escolha)»); a rotação
                // sobrevive no saveable de sempre
                androidx.compose.runtime.saveable.rememberSaveable {
                    mutableFloatStateOf(dockHeightSaved)
                },
                // 1.2.21 (Bloco B) — a toolbar do viewport nasce ABERTA (o
                // chevron da própria fila dobra-a; saveable)
                androidx.compose.runtime.saveable.rememberSaveable {
                    mutableStateOf(true)
                },
            )
        }
    }
}

/**
 * A RAIZ do editor: o viewport NATIVO da engine por trás (o surface é
 * dela) e o esqueleto de painéis por cima — DOCK (largo) ou GAVETAS
 * (estreito), UMA decisão, UMA largura, UM sítio de insets.
 */
@Composable
fun EditorOverlayScreen(activity: android.app.Activity, modifier: Modifier = Modifier) {
    val snap by EditorClient.snapshot.collectAsState()
    val bridgeOk by EditorClient.bridgeOk.collectAsState()
    // 1.2.27 (HOTFIX do boot): o relógio do arranque (5 s sem tick) — a
    // linha do projeto mostra o passo/motivo em vez do «a arrancar…» eterno
    val bootStalled by EditorClient.bootStalled.collectAsState()
    val scripts = rememberScriptWorkspace()
    var settingsOpen by rememberSaveable { mutableStateOf(false) }
    var uiWorkspaceOpen by rememberSaveable { mutableStateOf(false) }   // 1.2.11: o Canva
    var scenesOpen by rememberSaveable { mutableStateOf(false) }   // 1.3.0: as cenas
    val density = LocalDensity.current
    val layoutDir = LocalLayoutDirection.current
    // 1.2.30 (R-088): o contexto da APLICAÇÃO — a altura do dock
    // persiste nas definições (nunca na activity: sobrevive a rotações
    // e reinícios; o runCatching da casa em TODA a escrita)
    val appContext = androidx.compose.ui.platform.LocalContext.current
        .applicationContext

    val insTop = WindowInsets.safeDrawing.getTop(density)
    val insBottom = WindowInsets.safeDrawing.getBottom(density)
    val insLeft = WindowInsets.safeDrawing.getLeft(density, layoutDir)
    val insRight = WindowInsets.safeDrawing.getRight(density, layoutDir)
    SideEffect { OverlayDiag.composeInsets("raiz", insTop, insBottom, insLeft, insRight) }
    BoxWithConstraints(
        modifier = modifier.drawBehind {
            // Pinta só as faixas reservadas; o centro revela a superfície nativa.
            val l = insLeft.toFloat().coerceIn(0f, size.width)
            val r = insRight.toFloat().coerceIn(0f, size.width - l)
            val t = insTop.toFloat().coerceIn(0f, size.height)
            val b = insBottom.toFloat().coerceIn(0f, size.height - t)
            val color = IllusionTokens.bg
            drawRect(color, size = Size(l, size.height))
            drawRect(color, Offset(size.width - r, 0f), Size(r, size.height))
            drawRect(color, Offset(l, 0f), Size(size.width - l - r, t))
            drawRect(color, Offset(l, size.height - b), Size(size.width - l - r, b))
        }.windowInsetsPadding(WindowInsets.safeDrawing),
    ) {
        // ---- O MODELO DE MEDIDA sobre o CORPO REAL ------------------------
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

        // A INSTRUMENTAÇÃO do layout (on-change): o corpo, a decisão e as
        // larguras REAIS — o modelo de medida em números no logcat
        SideEffect {
            OverlayDiag.layout(
                maxW, maxH, wide, hierW, inspW, viewportW,
                layout.hierarchyOpen, layout.inspectorOpen,
            )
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

        // 1.2.30 (R-088): A MESMA DEFESA para a JANELA DE PLAY — o eco
        // play.window.ok=false (a bridge acordou depois do 1.º
        // playWindowRect, ou o comando morreu num reconnect) repõe o
        // último rect publicado (a janela nunca fica órfã e o jogo NUNCA
        // cai no ecrã inteiro por um comando perdido)
        LaunchedEffect(snap.play) {
            if (snap.play.mode && !snap.play.windowOk && bridgeOk) {
                kotlinx.coroutines.delay(150)
                PlayWindowGeometry.republish()
            }
        }

        // 1.2.31 — o «Mostrar colisores»: a PREF do dono viaja à engine
        // QUANDO a bridge acorda (o default da engine é ON; a escolha
        // persistida manda — o botão da toolbar grava nela e a engine é
        // a fonte do estado de sessão no snapshot)
        // 1.3.0 — o «Mostrar ícones» pelo MESMO canal (a pref
        // editor_show_icons; o altifalante do Som + o losango dos TICs
        // de campo)
        LaunchedEffect(bridgeOk) {
            if (bridgeOk) {
                runCatching {
                    val on = vv.goni.settings.AppSettingsStore
                        .showColliders(appContext)
                    EditorClient.send(
                        "setViewportLayer", "layer" to "colliders",
                        "on" to on,
                    )
                }
                runCatching {
                    val icons = vv.goni.settings.AppSettingsStore
                        .showIcons(appContext)
                    EditorClient.send(
                        "setViewportLayer", "layer" to "icons",
                        "on" to icons,
                    )
                }
            }
        }

        val usefulPx = with(density) { maxHeight.roundToPx() }
        val budget = with(density) {
            editorHeightBudget(usefulPx, IllusionDims.topBarH.roundToPx(), IllusionDims.statusH.roundToPx())
        }
        SideEffect { OverlayDiag.heightBudget(usefulPx, budget.viewport, layout.window.name) }

        // 1.3.8 (F5 · diag — A REMOVER): o orçamento em NÚMEROS viaja ao
        // painel Desempenho (o viewportEcho da bridge e o heightBudget
        // já logados — agora o dono VÊ «útil WxH dp · corpo · dock ·
        // viewport WxH dp» no ecrã que explica cada print do C33)
        SideEffect {
            EditorDiag.usefulW = maxW
            EditorDiag.usefulH = maxH
            EditorDiag.bodyH = with(density) { budget.viewport.toDp() }.value
            // a largura EFECTIVA: a coluna central no «wide»; nas GAVETAS o
            // buraco é o corpo inteiro (a leitura honesta do regime)
            EditorDiag.viewportW = if (wide) viewportW else maxW
        }

        // 1.3.8 (F5 · diag — A REMOVER): o play.mode RECEBIDO do snapshot
        // fica registado COM HORA (a evidência das hipóteses §1.4 do
        // ESTUDO-UI-EDITOR: eco atrasado · snapshot sem play.mode)
        SideEffect {
            val mode = snap.play.mode
            if (mode != PlayWindowDiag.lastMode) {
                PlayWindowDiag.lastMode = mode
                if (mode) PlayWindowDiag.lastModeTrueAt = diagClock()
            }
        }
        Box(Modifier.fillMaxSize()) {
            Column(Modifier.fillMaxSize()) {
                // ---- A TOOLBAR (a sua PRÓPRIA região, com o divisor) -----
                Box(Modifier.fillMaxWidth().height(with(density) { budget.toolbar.toDp() })) {
                    EditorTopBar(
                        snap = snap,
                        bridgeOk = bridgeOk,
                        bootStalled = bootStalled,
                        layout = layout,
                        wide = wide,
                        onScriptEditor = {
                            runCatching { scripts.open() }.onFailure {
                                android.util.Log.e("ILLUSION-SCRIPT", "Abrir editor pela barra", it)
                            }
                        },
                        onUiEditor = { uiWorkspaceOpen = true },   // 1.2.11: o Canva
                        onSettings = { settingsOpen = true },
                        onScenes = { scenesOpen = true },   // 1.3.0: as cenas
                        onExitEditor = {
                            activity.finish()
                        },
                        onClassicUi = {
                            // o FALLBACK da UI clássica C++ (o briefing: «do
                            // not remove the classic editor fallback»): os painéis
                            // C++ voltam e o overlay DESLIGA-SE (a janela morre
                            // para os toques chegarem ao editor C++; voltar =
                            // reabrir a app — o onResume religa)
                            EditorClient.send("setOverlay", "on" to false)
                            OverlayHost.detach(activity)
                        },
                    )
                }

                // ---- O CORPO: dock OU gavetas, UMA decisão -----------------
                Box(Modifier.weight(1f).fillMaxWidth()) {
                    Row(Modifier.fillMaxSize()) {
                        if (wide && layout.hierarchyOpen) {
                            // 1. a HIERARQUIA À ESQUERDA — ANCORADA à borda
                            // (1.2.10: o painel dokado dos mockups — fundo
                            // panel + borda fina hairline, o canto pequeno
                            // no lado que encara a viewport)
                            PanelShell(
                                modifier = Modifier
                                    .width(hierW.dp)
                                    .fillMaxHeight(),
                                corners = CornerSet.Right,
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

                        // 2. o VIEWPORT AO CENTRO — TODO o espaço restante
                        //    (weight 1f); o rect é PUBLICADO à engine e as
                        //    ferramentas flutuam na borda de CIMA do buraco.
                        //    1.2.30 (R-088 · o print do dono 1.2.29): a
                        //    coluna central ganha o DOCK DENTRO dela — o
                        //    dock vive SÓ SOB A VIEWPORT e as colunas
                        //    laterais (Hierarquia/Inspector) seguem ATÉ AO
                        //    FUNDO com a altura inteira do corpo (a lista
                        //    fica ÚTIL com a Consola aberta — o print
                        //    «a Hierarquia fica sem lista» morre); a
                        //    viewport encolhe em altura e NUNCA leva scrim
                        Box(Modifier.weight(1f).fillMaxHeight()) {
                            Column(Modifier.fillMaxSize()) {
                                Box(Modifier.weight(1f).fillMaxWidth()) {
                                    ViewportHole(activity, Modifier.fillMaxSize(), enabled = layout.window == WorkspaceWindow.NONE)
                                    // 1.2.21 (Bloco B): a fila COMPACTA E RECOLHÍVEL
                                    // (o chevron dobra-a; o estado é do layout)
                                    ViewportToolbar(
                                        snap = snap,
                                        toolsOpen = layout.viewportToolsOpen,
                                        onToolsOpen = { layout.viewportToolsOpen = it },
                                    )
                                }
                                EditorBottomDock(
                                    snap = snap,
                                    bridgeOk = bridgeOk,
                                    tab = layout.bottomDockTab,
                                    onTab = { next -> layout.bottomDockTab = next },
                                    heightDp = layout.dockHeightDp,
                                    // 1.2.30: a ESCOLHA do dono persiste nas
                                    // definições (o saveable guarda a ROTAÇÃO;
                                    // a pref guarda o REINÍCIO)
                                    onHeightDp = { dp ->
                                        layout.dockHeightDp = dp
                                        runCatching {
                                            vv.goni.settings.AppSettingsStore.setDockHeight(appContext, dp)
                                        }
                                    },
                                    // o CORPO (dp) — o clamp nasce dele
                                    // (1.2.30: teto = corpo − 160, o default 38%)
                                    bodyDp = with(density) { budget.viewport.toDp() }.value,
                                    scripts = scripts,
                                    onAudioWindow = { layout.window = WorkspaceWindow.AUDIO },
                                    // 1.3.6 — a ENGRENAGEM da fila do dock:
                                    // o painel FLUTUANTE das Definições (o
                                    // separador antigo morre)
                                    onSettings = { settingsOpen = true },
                                )
                            }
                        }

                        if (wide && layout.inspectorOpen) {
                            // 3. o INSPECTOR À DIREITA — ANCORADO à borda
                            // (1.2.10: o painel dokado dos mockups — o canto
                            // pequeno no lado ESQUERDO que encara a viewport)
                            VDragHandle { delta ->
                                layout.inspWidth =
                                    (layout.inspWidth - delta).coerceIn(
                                        EditorMeasure.INSP_MIN,
                                        EditorMeasure.inspCeil(maxW, hierW),
                                    )
                            }
                            PanelShell(
                                modifier = Modifier
                                    .width(inspW.dp)
                                    .fillMaxHeight(),
                                corners = CornerSet.Left,
                            ) {
                                InspectorPanel(snap = snap, modifier = Modifier.fillMaxSize(),
                                    onExpand = { layout.window = WorkspaceWindow.INSPECTOR }, scripts = scripts,
                                    onAnimation = { layout.window = WorkspaceWindow.ANIMATION })
                            }
                        }
                    }

                    // ---- AS GAVETAS do estreito (1.2.1: SEM scrim — o
                    //      toque na viewport é da ENGINE, nenhum composable
                    //      opaco cobre o buraco; fecha-se pelo toggle da
                    //      toolbar, sempre visível no alto) -----------------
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
                            InspectorPanel(snap = snap, modifier = Modifier.fillMaxSize(),
                                onExpand = { layout.window = WorkspaceWindow.INSPECTOR }, scripts = scripts,
                                onAnimation = { layout.window = WorkspaceWindow.ANIMATION })
                            VerticalDivider(
                                Modifier
                                    .align(Alignment.CenterStart)
                                    .fillMaxHeight(),
                            )
                        }
                    }
                }

                // 1.2.30 (R-088): o DOCK SAIU daqui — vive DENTRO da coluna
                // central (só sob a viewport; as colunas laterais até ao
                // fundo). Era AQUI em baixo do corpo INTEIRO que ele comia
                // a altura de TODAS as colunas (o print 1.2.29: a faixa de
                // ~100px e a Hierarquia sem lista).

                // a BARRA DE ESTADO (a barra inferior fina do briefing)
                Box(Modifier.fillMaxWidth().height(with(density) { budget.status.toDp() })) {
                    StatusBar(snap = snap)
                }
            }
            WorkspaceFloatingWindow(
                snap, layout.window, WorkspaceSize(maxW, maxH), scripts,
                onClose = { layout.window = WorkspaceWindow.NONE },
                onAnimation = { layout.window = WorkspaceWindow.ANIMATION },
            )
            ScriptWorkspace(scripts)
            // 1.2.11 (FASE 4) — O CANVA DO DONO (a aba UI estilo Canva:
            // a janela própria como o editor de script — o IME/insets
            // nunca remeasure a viewport 3D por trás)
            UiWorkspace(visible = uiWorkspaceOpen, onDismiss = { uiWorkspaceOpen = false })
            if (settingsOpen) {
                EditorSettingsWindow(onClose = { settingsOpen = false })
            }
            // 1.3.0 (AUDITORIA-TPS §6/§15) — O GESTOR DE CENAS (criar/
            // trocar/renomear/duplicar/apagar; a lista vive no snapshot
            // "scenes" — a bridge velha não o publica e o diálogo não
            // abre, o fallback honesto de sempre)
            if (scenesOpen) {
                snap.scenes?.let { scenes ->
                    SceneManagerDialog(scenes, onDismiss = { scenesOpen = false })
                }
            }
            // 1.3.0 (AUDITORIA-TPS §0.3) — O DIÁLOGO DE RECUPERAÇÃO DO
            // AUTO-SAVE no Compose: com o overlay ligado o diálogo C++
            // nunca corre e o pedido (armado 1× no boot) morria calado —
            // risco de perda silenciosa de trabalho. O campo "autosave"
            // só existe quando há pedido; as escolhas vão pelos ops e o
            // eco do snapshot fecha o diálogo. A escolha é OBRIGATÓRIA
            // (o toque fora não decide — o MESMO contrato do diálogo C++:
            // devolve sem destruir, o autosave fica para a próxima).
            if (snap.autosave?.ask == true) {
                EditorAlertDialog(
                    onDismissRequest = { runCatching { /* sem decisão */ } },
                    title = { Text("Recuperação do auto-save") },
                    text = {
                        Text(
                            "Foi encontrado trabalho não guardado deste projeto " +
                                "(mais recente que a cena gravada). Recuperar?",
                        )
                    },
                    confirmButton = {
                        TextButton(onClick = {
                            runCatching { EditorClient.send("autosaveRecover") }
                        }) { Text("Recuperar") }
                    },
                    dismissButton = {
                        TextButton(onClick = {
                            runCatching { EditorClient.send("autosaveDiscard") }
                        }) { Text("Descartar") }
                    },
                )
            }
            // 1.2.29 — A JANELA DE PLAY SOBREPOSTA (o pedido do dono): o
            // jogo POR CIMA de tudo — o esqueleto do editor fica composto
            // por baixo (o estado dos painéis sobrevive por construção) e
            // o SCRIM pausa-o; o Stop (o chrome da janela OU o trio da
            // barra de topo — ambos mandam o MESMO comando «stop») repõe
            // o editor EXATO. Montada POR ÚLTIMO = o topo do z-order.
            if (snap.play.mode) {
                PlayWindowOverlay(
                    activity = activity,
                    snap = snap,
                    bodyW = maxW,
                    bodyH = maxH,
                )
            }
        }
    }
}

// ---------------------------------------------------------------------------
// 1.3.8 (F5 · diag — A REMOVER quando o dono decidir o §1.4): o estado
// lido pelo painel DESEMPENHO. O scrim OPACO cobre o dock durante o Play
// — os valores são capturados DURANTE o Play e ficam congelados no Stop
// (o dono abre o Desempenho depois e fotografa o que a janela era).
// SÓ LEITURA: nenhum pointerInput novo, nenhum comportamento do Play mexido.
// ---------------------------------------------------------------------------

/** o orçamento do layout em dp (o OverlayDiag.heightBudget já o loga —
 *  agora o dono VÊ o número que explica cada print do C33). A raiz
 *  escreve o útil/corpo/largura; o dock escreve a altura aplicada e a
 *  viewport que SOBRA (cada dono escreve SÓ o que mede — sem c/átedras). */
internal object EditorDiag {
    /** dp — o útil da raiz (pós-insets: 720×312 no C33). */
    var usefulW by mutableStateOf(0f)
    var usefulH by mutableStateOf(0f)
    /** dp — o corpo (útil − topo − rodapé). */
    var bodyH by mutableStateOf(0f)
    /** dp — a largura EFECTIVA da viewport (coluna central OU o útil nas gavetas). */
    var viewportW by mutableStateOf(0f)
    /** dp — a altura APLICADA do dock (aberto = a aplicada; recolhido = o peek). */
    var dockDp by mutableStateOf(0f)
    /** dp — a altura da viewport que sobra sob o dock. */
    var viewportH by mutableStateOf(0f)
}

/** o estado da JANELA DE PLAY (a evidência das hipóteses do §1.4 do
 * ESTUDO-UI-EDITOR: eco atrasado · snapshot sem play.mode verdadeiro ·
 * montagem da janela). */
internal object PlayWindowDiag {
    /** o último play.mode RECEBIDO do snapshot (a transição com hora). */
    var lastMode by mutableStateOf(false)
    /** a hora do último play.mode=SIM recebido (o «recebido» da linha). */
    var lastModeTrueAt by mutableStateOf("—")
    /** a janela está MONTADA em Compose (o if(snap.play.mode) da raiz). */
    var mounted by mutableStateOf(false)
    /** o rect do BURACO no espaço do scrim, px. */
    var hole by mutableStateOf("—")
    /** o rect da MOLDURA (chrome+buraco) no espaço do scrim, px. */
    var frame by mutableStateOf("—")
    /** as 4 FAIXAS do scrim (topo/fundo/esquerda/direita), px. */
    var scrim by mutableStateOf("—")
}

/** a hora curta das transições do diag (o relógio da casa do log). */
private fun diagClock(): String = runCatching {
    java.text.SimpleDateFormat("HH:mm:ss", java.util.Locale.ROOT)
        .format(java.util.Date())
}.getOrDefault("?")

/** um rect do diag em texto: «x,y WxHpx» (os inteiros do C33). */
private fun diagRect(x: Float, y: Float, w: Float, h: Float): String {
    val i = { v: Float -> v.roundToInt() }
    return "${i(x)},${i(y)} ${i(w)}×${i(h)}px"
}

// ---------------------------------------------------------------------------
// AS PEGAS de redimensionamento (a faixa de 10dp; o arrasto devolve o
// DELTA em dp ao dono do painel; os TETOS dinâmicos preservam o
// invariante da viewport — 1.2.1)
// ---------------------------------------------------------------------------
@Composable
private fun VDragHandle(onDrag: (Float) -> Unit) {
    val drag by rememberUpdatedState(onDrag)
    Box(
        Modifier
            .width(10.dp)
            .fillMaxHeight()
            .background(IllusionTokens.bg)
            .pointerInput(Unit) {
                detectDragGestures { change, dragAmount ->
                    change.consume()
                    drag(dragAmount.x / density)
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

/**
 * O buraco transparente do viewport encaminha os ponteiros que começaram
 * nele para a bridge. A fila nativa alimenta órbita, pinch, pick e gizmo
 * com o mesmo modelo InputState do AInputQueue clássico. Os IDs Compose
 * mapeiam a slots 0..7 enquanto cada ponteiro estiver ativo.
 *
 * O MODELO DE MEDIDA AUTORITATIVO em DOIS atos:
 *   · o RECT do buraco é PUBLICADO à engine (`viewportRect`, px, coords
 *     da SUPERFÍCIE) a CADA mudança de layout — a engine recorta o pass
 *     3D/o aspect/o gizmo/o orbit/o pick por ELE;
 *   · os TOQUES viajam em coords da SUPERFÍCIE: a posição do buraco NA
 *     JANELA + a origem da janela NO ECRÃ, menos a origem da superfície
 *     nativa. O rect e o toque usam a mesma origem inteira em px.
 */
@Composable
private fun ViewportHole(activity: android.app.Activity, modifier: Modifier = Modifier, enabled: Boolean) {
    val view = LocalView.current
    var rectInSurface by remember { mutableStateOf<ViewportTouchRect?>(null) }

    Box(
        modifier = modifier
            .onGloballyPositioned { coords ->
                // a posição do buraco NA JANELA do diálogo + a origem do
                // diálogo NO ECRÃ = a posição do buraco NO ECRÃ
                val posInWindow = coords.positionInWindow()
                val viewInWindow = IntArray(2)
                val viewOnScreen = IntArray(2)
                view.getLocationInWindow(viewInWindow)
                view.getLocationOnScreen(viewOnScreen)
                val originOnScreen = Offset(
                    posInWindow.x - viewInWindow[0] + viewOnScreen[0],
                    posInWindow.y - viewInWindow[1] + viewOnScreen[1],
                )
                // Regista a origem no ecrã antes da conversão para EGL.
                OverlayDiag.viewportOrigin(
                    posInWindow.x, posInWindow.y,
                    viewInWindow[0], viewInWindow[1],
                    viewOnScreen[0], viewOnScreen[1],
                    originOnScreen.x, originOnScreen.y,
                )
                val native = (activity as? vv.goni.VvActivity)?.nativeContentOriginOnScreen()
                if (native == null || !originOnScreen.x.isFinite() || !originOnScreen.y.isFinite() ||
                    coords.size.width <= 0 || coords.size.height <= 0) {
                    rectInSurface = null
                    return@onGloballyPositioned
                }
                val surface = Offset(originOnScreen.x - native[0], originOnScreen.y - native[1])
                val rect = ViewportTouchRect(surface.x.roundToInt(), surface.y.roundToInt(),
                    coords.size.width, coords.size.height)
                rectInSurface = rect
                ViewportGeometry.publish(rect.x, rect.y, rect.w, rect.h)
            }
            .then(if (!enabled) Modifier else Modifier.pointerInput(Unit) {
                val tracker = ViewportTouchTracker()
                fun forward(samples: List<ViewportTouch>, count: Int, rect: ViewportTouchRect?) {
                    samples.forEach { t ->
                        EditorClient.send(t.action.command, "x" to t.surfaceX, "y" to t.surfaceY,
                            "pointerId" to t.slot, "pointerCount" to count)
                    }
                    runCatching {
                        OverlayDiag.touchEvent(android.os.SystemClock.uptimeMillis(), count, rect, samples)
                    }
                }
                awaitEachGesture {
                    try {
                        do {
                            val event = awaitPointerEvent()
                            val rect = rectInSurface
                            val samples = event.changes.mapNotNull { change ->
                                tracker.change(change.id.value, change.previousPressed, change.pressed,
                                    change.isConsumed, change.position.x, change.position.y, rect)
                                    ?.also { change.consume() }
                            }
                            forward(samples, event.changes.count { it.pressed || it.previousPressed }, rect)
                        } while (event.changes.any { it.pressed })
                    } finally {
                        val cancelled = tracker.cancelAll()
                        forward(cancelled, cancelled.size, rectInSurface)
                    }
                }
            }),
    )
}

// ---------------------------------------------------------------------------
// 1.2.29 — O PLAY EM JANELA SOBREPOSTA (o pedido do dono): tocar no Play
// abre o jogo NUMA JANELA por cima do editor — o jogo corre + a UI de
// jogo + o toque é do PROJETO dentro da janela; o editor por baixo fica
// PAUSADO (um SCRIM SÓLIDO — NUNCA blur por frame, a proibição do
// briefing); o Stop fecha e repõe o editor EXATO (o esqueleto de painéis
// NUNCA se desmonta — o estado sobrevive por construção).
// A janela é o MESMO modelo do buraco do viewport: o rect é PUBLICADO à
// engine (`playWindowRect`, px, coords da superfície — o canal PRÓPRIO,
// nunca o viewportRect do editor) e os toques que nascem DENTRO dela
// viajam à bridge no MESMO formato do buraco (o ViewportTouchTracker).
// ---------------------------------------------------------------------------

/** o publicador da janela de Play (o molde do ViewportGeometry:
 * edge-triggered — um comando por MUDANÇA, nunca por recomposição).
 * 1.2.30 (R-088): + o republish() — A DEFESA DO COMANDO PERDIDO (o
 * MESMO molde do ViewportGeometry/viewportEcho): a bridge acorda DEPOIS
 * do 1.º layout e o playWindowRect morre no vazio; o eco play.window
 * ok=false manda REPUBLICAR o último rect (a janela nunca fica órfã). */
internal object PlayWindowGeometry {
    @Volatile
    private var last: IntArray? = null

    fun publish(x: Int, y: Int, w: Int, h: Int) {
        if (w < 1 || h < 1) return
        val r = intArrayOf(x, y, w, h)
        last?.let { if (it contentEquals r) return }
        last = r
        EditorClient.send(
            "playWindowRect",
            "x" to x.toFloat(), "y" to y.toFloat(),
            "w" to w.toFloat(), "h" to h.toFloat(),
        )
    }

    /** reenvia o ÚLTIMO rect publicado (o eco negativo da bridge pede —
     * sem rect conhecido é um no-op honesto). */
    fun republish() {
        val r = last ?: return
        EditorClient.send(
            "playWindowRect",
            "x" to r[0].toFloat(), "y" to r[1].toFloat(),
            "w" to r[2].toFloat(), "h" to r[3].toFloat(),
        )
    }
}

/** A proporção da janela vem das DEFINIÇÕES DO PROJECTO (o eco da engine
 * — a fonte é o settings.goni; a UI nunca assume o que ela própria
 * mandou). O ajuste dimensional é o playWindowFit (EditorHeightBudget —
 * o espelho do playwin::fit do C++, pinado pelos DOIS lados).
 *
 * 1.2.30 (R-088 · o print do dono 1.2.29 — «o interior da janela está
 * vazio, na cor azul-escuro do painel»): O BURACO É TRANSPARENTE. A
 * 1.2.29 tapava o jogo DUAS VEZES — o scrim `.background(bg 80%)` no
 * ecrã INTEIRO (tapava TUDO, o jogo incluído) e a Column da janela com
 * `.background(panel)` por baixo do buraco (o azul-escuro do print; o
 * motor desenhava lá em baixo e o Compose tapava-o). A CURA é o modelo
 * das faixas de insets da raiz do editor: o scrim são 4 FAIXAS que
 * cobrem o ecrÃ MENOS o rect do buraco (playScrimBands — o ESPELHO C++
 * pinado) e a moldura pinta SÓ o chrome — o buraco revela a superfície
 * nativa (o jogo da engine). O CONTORNO de diagnóstico VERDE-LIMA da
 * engine (ui/Theme.h playDiag) marca o rect no print do dono: contorno
 * + clearColor = a engine desenhou; contorno + azul = o Compose a
 * tapar; sem contorno = o rect nunca chegou a C++. */
@Composable
internal fun PlayWindowOverlay(
    activity: android.app.Activity,
    snap: EditorSnapshot,
    bodyW: Float,   // dp do corpo (dentro dos insets)
    bodyH: Float,
    modifier: Modifier = Modifier,
) {
    // o rect do buraco NO ESPAÇO DO SCRIM (px) — alimenta as faixas; nasce
    // do layout do buraco e da origem do scrim NA RAIZ (a diferença das
    // posições na raiz = as coords locais do drawBehind)
    var holeInScrim by remember { mutableStateOf<FloatArray?>(null) }
    var scrimRoot by remember { mutableStateOf(Offset.Zero) }
    // 1.3.8 (F5 · diag — A REMOVER): o tamanho do scrim em px (o espaço
    // comum dos rects do diag — buraco · moldura · faixas)
    var scrimW by remember { mutableStateOf(0f) }
    var scrimH by remember { mutableStateOf(0f) }
    // 1.3.5 (a ordem do dono: «Play mostra SÓ o jogo … Cobre o editor com
    // scrim modal»): o scrim passa a OPAQUE — as faixas a 80% deixavam a
    // Hierarquia/o Inspector/o dock/toda a grelha do editor VISÍVEIS por
    // baixo (o print 1.3.4: «o jogo vê-se, mas com a Hierarquia, o
    // Inspector, a barra de ferramentas e a grelha ainda à volta — não é
    // uma janela só do jogo»). A cobertura TOTAL é a resposta: o que não é
    // a janela do jogo é o SCRIM SÓLIDO; o toque continua preso (o
    // pointerInput ocupa o hit-path) e o Stop repõe o editor EXATO.
    Box(
        modifier
            .fillMaxSize()
            .onGloballyPositioned { c ->
                scrimRoot = c.positionInRoot()
                scrimW = c.size.width.toFloat()
                scrimH = c.size.height.toFloat()
            }
            .drawBehind {
                val hole = holeInScrim
                val bands = hole?.let {
                    playScrimBands(
                        size.width, size.height,
                        it[0], it[1], it[2], it[3],
                    )
                }
                if (bands == null) {
                    // sem rect ainda (ou o buraco engoliu o ecrã): o scrim
                    // cheio de sempre — a janela ainda não montou
                    drawRect(IllusionTokens.bg)
                } else {
                    for (i in 0 until 4) {
                        val w = bands[i * 4 + 2]
                        val h = bands[i * 4 + 3]
                        if (w > 0f && h > 0f) {
                            drawRect(
                                IllusionTokens.bg,
                                topLeft = Offset(bands[i * 4], bands[i * 4 + 1]),
                                size = Size(w, h),
                            )
                        }
                    }
                }
            }
            .pointerInput(Unit) {
                awaitPointerEventScope { while (true) awaitPointerEvent() }
            },
    ) {
        val aspect = playAspectValue(snap.play.aspect)
        // as margens da janela (a moldura) + o chrome (a barra do topo)
        val marginDp = 16f
        val chromeDp = 44f
        val availW = (bodyW - marginDp * 2f).coerceAtLeast(0f)
        val availH = (bodyH - marginDp * 2f - chromeDp).coerceAtLeast(0f)
        val win = playWindowFit(aspect, availW, availH)

        // 1.3.8 (F5 · diag — A REMOVER): a janela MONTADA e os rects NO
        // ESPAÇO DO SCRIM (px) — a moldura centrada + o buraco + as 4
        // faixas que o drawBehind pinta; a evidência §1.4 do
        // ESTUDO-UI-EDITOR que o dono fotografa no Desempenho (os valores
        // congelam no Stop — o scrim cobre o dock durante o Play)
        DisposableEffect(Unit) {
            PlayWindowDiag.mounted = true
            onDispose { PlayWindowDiag.mounted = false }
        }
        val density = LocalDensity.current
        SideEffect {
            val hole = holeInScrim
            PlayWindowDiag.hole = hole?.let {
                diagRect(it[0], it[1], it[2], it[3])
            } ?: "—"
            val fW = with(density) { win.width.dp.toPx() }
            val fH = with(density) { (win.height + chromeDp).dp.toPx() }
            PlayWindowDiag.frame = if (scrimW > 0f && scrimH > 0f) {
                diagRect((scrimW - fW) / 2f, (scrimH - fH) / 2f, fW, fH)
            } else "—"
            val bands = hole?.let {
                playScrimBands(scrimW, scrimH, it[0], it[1], it[2], it[3])
            }
            PlayWindowDiag.scrim = bands?.let { b ->
                listOf(
                    "t ${diagRect(b[0], b[1], b[2], b[3])}",
                    "f ${diagRect(b[4], b[5], b[6], b[7])}",
                    "e ${diagRect(b[8], b[9], b[10], b[11])}",
                    "d ${diagRect(b[12], b[13], b[14], b[15])}",
                ).joinToString(" · ")
            } ?: "—"
        }
        // 1.2.30: SEM `.background(panel)` — a moldura pinta SÓ o chrome;
        // o buraco é TRANSPARENTE (a superfície do jogo por trás). A
        // moldura da janela inteira é o border de 1dp (o MESMO traço dos
        // painéis dokados).
        Column(
            Modifier
                .align(Alignment.Center)
                .width(win.width.dp)
                .height((win.height + chromeDp).dp)
                .border(1.dp, IllusionTokens.border),
        ) {
            // ---- o CHROME: o estado é da ENGINE (o snapshot), as ações
            // são os MESMOS comandos do trio ▶/⏸/■ da barra de topo ----
            // 1.3.5 — O TOGGLE DA GRELHA EM PLAY (o «salvo toggle explícito»:
            // a camada session-only playGrid da engine; o estado REAL vem
            // do eco do snapshot — a fonte única; nunca o que a UI mandou)
            val playGridOn = runCatching { snap.viewportLayers?.playGrid }.getOrNull() ?: false
            Row(
                Modifier
                    .fillMaxWidth()
                    .height(chromeDp.dp)
                    .background(IllusionTokens.panelAlt)
                    .padding(horizontal = 10.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text(
                    text = snap.sceneName.ifEmpty { snap.projectName.ifEmpty { "jogo" } } +
                        " · " + if (snap.play.paused) "em pausa" else "a correr",
                    style = MaterialTheme.typography.labelMedium,
                    color = if (snap.play.paused) IllusionTokens.warn else IllusionTokens.ok,
                    modifier = Modifier.weight(1f),
                    maxLines = 1,
                )
                PlayChromeButton(
                    IllusionIcons.gridView,
                    "grelha em play",
                    tint = if (playGridOn) IllusionTokens.electricAccent
                    else IllusionTokens.textSecondary,
                ) {
                    // 1.3.5 — o «salvo toggle explícito»: a camada session-only
                    // «playGrid» da engine (default OFF — o jogo é o dono do ecrã)
                    EditorClient.send(
                        "setViewportLayer", "layer" to "playGrid", "on" to !playGridOn,
                    )
                }
                PlayChromeButton(
                    if (snap.play.paused) IllusionIcons.play else IllusionIcons.pause,
                    if (snap.play.paused) "retomar" else "pausa",
                    tint = IllusionTokens.warn,
                ) {
                    EditorClient.send("pause")
                }
                PlayChromeButton(
                    IllusionIcons.stop, "stop",
                    tint = IllusionTokens.danger,
                ) {
                    EditorClient.send("stop")
                }
            }
            // 1.3.5 — a FAIXA DE AVISO sob o chrome (só nasce quando a cena
            // NÃO tem câmara): amarelo, uma linha, SEM espaço ocupado quando
            // há câmara (o jogo de sempre, pixel a pixel)
            if (snap.play.mode && !snap.play.camera) {
                Text(
                    "sem câmara de jogo — a vista é a do editor (cria um TIC «Câmara»)",
                    style = MaterialTheme.typography.labelSmall,
                    color = IllusionTokens.warn,
                    modifier = Modifier
                        .fillMaxWidth()
                        .background(IllusionTokens.warn.copy(alpha = 0.14f))
                        .padding(horizontal = 10.dp, vertical = 3.dp),
                    maxLines = 1,
                )
            }
            // ---- O BURACO DA JANELA: a superfície do jogo (o MESMO
            // encaminhamento do ViewportHole — o tracker mapeia os IDs
            // Compose aos slots e as coords locais às da SUPERFÍCIE) ----
            PlayWindowHole(
                activity, Modifier.weight(1f).fillMaxWidth(),
                scrimRoot = scrimRoot,
                onHoleInScrim = { holeInScrim = it },
            )
        }
    }
}

/** O buraco da janela de Play — o gémeo do ViewportHole (a MESMA
 * matemática do rect na superfície: posição na janela do diálogo +
 * origem do diálogo no ecrã − origem da superfície nativa).
 * 1.2.30: + o `onHoleInScrim` — o rect do buraco NO ESPAÇO DO SCRIM
 * (a posição na raiz − a origem do scrim na raiz) para as FAIXAS dele
 * (a exclusão do buraco; nada de Compose tapa o jogo). */
@Composable
private fun PlayWindowHole(
    activity: android.app.Activity,
    modifier: Modifier,
    scrimRoot: Offset = Offset.Zero,
    onHoleInScrim: (FloatArray?) -> Unit = {},
) {
    val view = LocalView.current
    var rectInSurface by remember { mutableStateOf<ViewportTouchRect?>(null) }
    Box(
        modifier
            .onGloballyPositioned { coords ->
                val posInWindow = coords.positionInWindow()
                val viewInWindow = IntArray(2)
                val viewOnScreen = IntArray(2)
                view.getLocationInWindow(viewInWindow)
                view.getLocationOnScreen(viewOnScreen)
                val originOnScreen = Offset(
                    posInWindow.x - viewInWindow[0] + viewOnScreen[0],
                    posInWindow.y - viewInWindow[1] + viewOnScreen[1],
                )
                val native = (activity as? vv.goni.VvActivity)?.nativeContentOriginOnScreen()
                if (native == null || !originOnScreen.x.isFinite() || !originOnScreen.y.isFinite() ||
                    coords.size.width <= 0 || coords.size.height <= 0
                ) {
                    rectInSurface = null
                    onHoleInScrim(null)
                    return@onGloballyPositioned
                }
                val surface = Offset(originOnScreen.x - native[0], originOnScreen.y - native[1])
                val rect = ViewportTouchRect(
                    surface.x.roundToInt(), surface.y.roundToInt(),
                    coords.size.width, coords.size.height,
                )
                rectInSurface = rect
                PlayWindowGeometry.publish(rect.x, rect.y, rect.w, rect.h)
                // 1.2.30: o rect NO ESPAÇO DO SCRIM (as faixas de exclusão)
                val root = coords.positionInRoot()
                onHoleInScrim(
                    floatArrayOf(
                        root.x - scrimRoot.x, root.y - scrimRoot.y,
                        coords.size.width.toFloat(), coords.size.height.toFloat(),
                    ),
                )
            }
            .pointerInput(Unit) {
                val tracker = ViewportTouchTracker()
                fun forward(samples: List<ViewportTouch>, count: Int, rect: ViewportTouchRect?) {
                    samples.forEach { t ->
                        EditorClient.send(t.action.command, "x" to t.surfaceX, "y" to t.surfaceY,
                            "pointerId" to t.slot, "pointerCount" to count)
                    }
                }
                awaitEachGesture {
                    try {
                        do {
                            val event = awaitPointerEvent()
                            val rect = rectInSurface
                            val samples = event.changes.mapNotNull { change ->
                                tracker.change(change.id.value, change.previousPressed, change.pressed,
                                    change.isConsumed, change.position.x, change.position.y, rect)
                                    ?.also { change.consume() }
                            }
                            forward(samples, event.changes.count { it.pressed || it.previousPressed }, rect)
                        } while (event.changes.any { it.pressed })
                    } finally {
                        val cancelled = tracker.cancelAll()
                        forward(cancelled, cancelled.size, rectInSurface)
                    }
                }
            },
    )
}

/** O botão-ícone do chrome da janela de Play (o ToolIcon da barra de
 * topo é PRIVADO de EditorTopBar.kt; este é o MESMO molde — alvo de
 * toque 40dp, a lei da casa — ao tamanho do chrome 32dp). */
@Composable
private fun PlayChromeButton(
    icon: androidx.compose.ui.graphics.vector.ImageVector,
    label: String,
    tint: Color,
    onClick: () -> Unit,
) {
    Icon(
        imageVector = icon,
        contentDescription = label,
        tint = tint,
        modifier = Modifier
            .size(40.dp)
            .clip(CircleShape)
            .clickable(role = Role.Button, onClickLabel = label, onClick = onClick)
            .padding(4.dp),
    )
}

// ---------------------------------------------------------------------------
// 1.2.10 (FASE 3.2) — O PAINEL INFERIOR DO MOCKUP DO DONO: os separadores
// (Consola · Definições do Projeto · Desempenho · Animação · Áudio ·
// Diálogos · Assets) RECOLHÍVEIS.
// 1.3.6 (A ORDEM DO DONO «editor de densidade e layout»): a fila ganha
// GLIFO + RÓTULO CURTO com rolagem horizontal (o print 1.3.4: os rótulos
// compridos truncavam a «Á…» no 800×360dp) e o «Definições do Projeto»
// SAIU da fila — vive na ENGRENAGEM no fim da fila (abre o PAINEL
// flutuante de definições; o cabeçalho titleLarge que comia o dock
// morre). A ORDEM nova: Consola · Desempenho · Animação · Áudio ·
// Diálogos · Assets (6 separadores; a renumeração é da SESSÃO — o estado
// do bottomDockTab não persiste entre reinícios).
// Recolhido = SÓ a fila de separadores (peek de dockPeek/30dp sobre
// panelAlt com o traço fino hairlineSoft NO TOPO); aberto = a fila + o
// corpo (o default é 38% do corpo — o dockApplied; os
// cantos de CIMA).
// O painel é DOKADO POR BAIXO: o corpo (weight 1f) cede-lhe a ALTURA — a
// viewport encolhe em altura e NUNCA leva scrim (o gate afere os 50% de
// LARGURA e o scrim; ambos intocados).
// 1.2.16 (Bloco D) — A ALTURA AJUSTÁVEL PELA PEGA (o «redimensionável
// estilo Godot» do dono): a faixa fina NO TOPO arrasta; o CLAMP por
// separador preserva a viewport — a Animação até 50% do corpo (a
// timeline pede espaço), os outros ~35%; o chão de 96dp = a fila (30)
// + conteúdo útil; a altura SOBREVIVE à rotação (saveable).
// 1.2.17 (Bloco E · a fase de paridade) — O ASSETS ENTRA NO DOCK (o 6.º
// separador agora): a janela flutuante que TAPAVA a viewport morreu — o browser
// de recursos vive DOKADO como a Consola (o print do dono 1.2.9 «a
// Consola/Assets tapam o jogo» morre no dock recolhível).
// ---------------------------------------------------------------------------
/** 1.3.6 — os separadores do dock com GLIFO + RÓTULO CURTO (a MiniTab:
 * o rótulo curto vive na fila; o fullName é o contentDescription — o
 * «Á…» truncado do print morre: o glifo diz o que as letras não
 * alcançam). A ORDEM é o contrato do `bottomDockTab`. */
private val DockTabs = listOf(
    MiniTab(IllusionIcons.console, "Consola"),
    MiniTab(IllusionIcons.speed, "Desemp.", "Desempenho"),
    MiniTab(IllusionIcons.timeline, "Anim.", "Animação"),
    MiniTab(IllusionIcons.audio, "Áudio"),
    MiniTab(IllusionIcons.chat, "Diál.", "Diálogos"),
    MiniTab(IllusionIcons.assets, "Assets"),
)

@Composable
private fun EditorBottomDock(
    snap: EditorSnapshot,
    bridgeOk: Boolean,
    tab: Int,
    onTab: (Int) -> Unit,
    // 1.2.16 (Bloco D): a altura AJUSTÁVEL (dp) — a pega no topo escreve
    // nela; o clamp por separador vive AQUI (o dono do invariante é o dock).
    // 1.2.30 (R-088): o valor pode ser o sentinel -1 («o dono ainda não
    // escolheu») — o DEFAULT de 38% do corpo aplica (dockApplied)
    heightDp: Float,
    onHeightDp: (Float) -> Unit,
    bodyDp: Float,
    // 1.2.17 (Bloco E): o estado do editor de script — a aba Assets abre
    // os .voni no workspace (o MESMO wiring da janela flutuante antiga)
    scripts: ScriptWorkspaceState,
    // 1.2.23 (Bloco D): abre a JANELA de áudio (o MESMO corpo em grande)
    onAudioWindow: () -> Unit,
    // 1.3.6 — a ENGRENAGEM no fim da fila: abre o PAINEL flutuante das
    // Definições do Projeto (o separador antigo «Definições do Projeto»
    // morre — o cabeçalho titleLarge que comia o dock do print 1.3.4)
    onSettings: () -> Unit,
) {
    // 1.2.21 (Bloco B): o CLAMP vive na dockClamp (EditorHeightBudget —
    // a MESMA fonte que o harness C++ aferra pelo ESPELHO ui/DockBudget.h).
    // 1.2.30 (R-088 · o print do dono 1.2.29): o clamp NOVO — o TETO é
    // corpo − 160dp (a VIEWPORT MÍNIMA manda; o chão de 35% do ecrã MORRE
    // — era a causa da faixa de ~100px) e o DEFAULT é 38% do corpo
    // (dockApplied: o sentinel -1 resolve; a ESCOLHA do dono persiste nas
    // definições). O chão da CONSOLA (204 · R-086) cede quando não cabe.
    val dockRange = dockClamp(bodyDp, console = tab == 0)
    val minDockDp = dockRange.start
    val maxDockDp = dockRange.endInclusive
    val appliedDp = dockApplied(heightDp, bodyDp, console = tab == 0)
    // 1.3.8 (F5 · diag — A REMOVER): o dono do dock escreve a ALTURA
    // aplicada e a viewport que sobra (a raiz escreve o resto — o útil/
    // corpo/largura; o painel Desempenho lê os DOIS sem polling)
    SideEffect {
        val occupied = if (tab >= 0) appliedDp else IllusionDims.dockPeek.value
        EditorDiag.dockDp = occupied
        EditorDiag.viewportH = (bodyDp - occupied).coerceAtLeast(0f)
    }
    if (tab < 0) {
        // RECOLHIDO: a fila de separadores sozinha — o peek do mockup
        Column(
            Modifier
                .fillMaxWidth()
                .height(IllusionDims.dockPeek)
                .background(IllusionTokens.panelAlt)
                // a borda fina NO TOPO (o lado que encara a viewport)
                .drawBehind {
                    drawRect(
                        IllusionTokens.hairlineSoft,
                        size = Size(size.width, IllusionDims.hairline.toPx()),
                    )
                },
        ) {
            MiniTabRow(
                tabs = DockTabs,
                selected = -1,
                onSelect = { index -> runCatching { onTab(index) } },
                // 1.3.6 — a ENGRENAGEM também na fila RECOLHIDA (o acesso
                // às Definições nunca depende do dock estar aberto)
                trailing = {
                    DockGearButton(onSettings)
                },
            )
        }
    } else {
        // ABERTO: a fila + o corpo (o painel dokado dos mockups, os
        // cantos de CIMA; o conteúdo de cada separador faz o SEU scroll)
        PanelShell(
            modifier = Modifier
                .fillMaxWidth()
                // 1.2.16 — a altura APLICADA (a coerida: o valor guardado
                // pode ser maior que o teto do separador corrente)
                .height(appliedDp.dp),
            corners = CornerSet.Top,
        ) {
            Column(Modifier.fillMaxSize()) {
                // 1.2.16 (Bloco D) — A PEGA de redimensionamento NO TOPO
                // (a faixa fina; o arrasto para CIMA cresce o dock — o
                // Godot do dono; o runCatching da casa na escrita)
                HDragHandle { delta ->
                    runCatching {
                        onHeightDp((appliedDp - delta).coerceIn(minDockDp, maxDockDp))
                    }
                }
                MiniTabRow(
                    tabs = DockTabs,
                    selected = tab,
                    // tocar no separador ATIVO recolhe o dock (o mockup é
                    // RECOLHÍVEL — o peek fica sempre a um toque)
                    onSelect = { index ->
                        runCatching { onTab(if (index == tab) -1 else index) }
                    },
                    trailing = {
                        DockGearButton(onSettings)
                    },
                )
                Box(Modifier.weight(1f).fillMaxWidth()) {
                    when (tab) {
                        // 0 — a CONSOLA (o MESMO corpo da janela flutuante)
                        0 -> ConsoleBody(snap, Modifier.fillMaxSize())
                        // 1 — o DESEMPENHO (a leitura da engine em texto)
                        // 1.3.6 — era o 2 (o «Definições do Projeto» saiu da
                        // fila e vive na ENGRENAGEM — o painel flutuante)
                        1 -> PerformanceBody(snap, bridgeOk, Modifier.fillMaxSize())
                        // 2 — a ANIMAÇÃO (o corpo compacto da timeline; era o 3)
                        2 -> AnimationPanel(snap, Modifier.fillMaxSize(), compact = true)
                        // 3 — a ÁUDIO da 1.2.11 (FASE 4: clipes + import +
                        // pré-escuta + misturador + 3D — o corpo faz o seu
                        // scroll na altura AJUSTÁVEL da 1.2.16)
                        // 1.2.23 (Bloco D · o print «o áudio sem janela
                        // própria»): o botão ABRIR JANELA (o MESMO corpo
                        // em GRANDE — o molde do «expandir» do Inspector)
                        3 -> Column(Modifier.fillMaxSize()) {
                            Row(
                                Modifier
                                    .fillMaxWidth()
                                    .padding(horizontal = 10.dp, vertical = 2.dp),
                                verticalAlignment = Alignment.CenterVertically,
                            ) {
                                Text(
                                    "clipes · misturador · 3D",
                                    style = MaterialTheme.typography.labelSmall,
                                    color = IllusionTokens.textSecondary,
                                    modifier = Modifier.weight(1f),
                                )
                                HubIconButton(
                                    IllusionIcons.resize, "Abrir a janela de áudio",
                                    onClick = { runCatching(onAudioWindow) },
                                )
                            }
                            AudioTabBody(snap, Modifier.weight(1f).fillMaxWidth())
                        }
                        // 4 — os DIÁLOGOS da 1.2.12 (FASE 5: as falas/opções
                        // do diálogo selecionado + os waypoints e o link do
                        // NPC — o padrão da aba Áudio; era o 5)
                        4 -> DialogsTabBody(snap, Modifier.fillMaxSize())
                        // 5 — o ASSETS da 1.2.17 (Bloco E: o browser de
                        // recursos DOCKADO — a altura segue o clamp ~35% dos
                        // «outros» separadores; o conteúdo faz o SEU scroll;
                        // era o 6)
                        else -> AssetsPanel(
                            snap, Modifier.fillMaxSize(),
                            onChooseScript = { dir ->
                                if (!scripts.busy) {
                                    runCatching { scripts.choose(dir = dir) }
                                }
                            },
                            onOpenScript = { rel ->
                                if (!scripts.busy) {
                                    runCatching { scripts.openFile(rel) }
                                }
                            },
                        )
                    }
                }
            }
        }
    }
}

/**
 * 1.3.6 — A ENGRENAGEM do fim da fila do dock: abre o PAINEL FLUTUANTE
 * das Definições do Projeto (o separador antigo «Definições do Projeto»
 * morreu — o seu cabeçalho titleLarge «Definições» comia o dock inteiro
 * do print 1.3.4; a engrenagem é o acesso de UM toque e o painel vive
 * GRANDE por cima — o MESMO corpo da janela flutuante de definições).
 */
@Composable
private fun DockGearButton(onSettings: () -> Unit) {
    Box(
        Modifier
            .fillMaxHeight()
            .clickable(role = Role.Button, onClickLabel = "Definições do projeto") {
                runCatching(onSettings)
            },
        contentAlignment = Alignment.Center,
    ) {
        androidx.compose.material3.Icon(
            IllusionIcons.settings,
            contentDescription = null,
            tint = IllusionTokens.textSecondary,
            modifier = Modifier.size(IllusionDims.iconMd),
        )
    }
}

/**
 * 1.2.16 (Bloco D) — A PEGA HORIZONTAL (a gémea da VDragHandle de 1.2.1):
 * a faixa de 10dp NO TOPO do dock; o arrasto devolve o DELTA Y em dp
 * (negativo = para cima = o dock CRESCE — o «redimensionável estilo
 * Godot» do dono; o GRIP de 44×3dp no centro diz que ali se puxa).
 * 1.2.28 (R-086 · o print do dono 1.2.27): a faixa sobe a 12dp e o GRIP
 * a 3dp — a pega FICA VISÍVEL (o dono via um fio de 2dp no C33 e não
 * sabia que o dock se arrastava).
 */
@Composable
private fun HDragHandle(onDrag: (Float) -> Unit) {
    val drag by rememberUpdatedState(onDrag)
    Box(
        Modifier
            .fillMaxWidth()
            .height(12.dp)
            .background(IllusionTokens.bg)
            .pointerInput(Unit) {
                detectDragGestures { change, dragAmount ->
                    change.consume()
                    drag(dragAmount.y / density)
                }
            },
    ) {
        Box(
            Modifier
                .width(44.dp)
                .height(3.dp)
                .align(Alignment.Center)
                .background(IllusionTokens.border),
        )
    }
}

/**
 * 1.2.10 (FASE 3.2) — o separador «DESEMPENHO» do dock: os números DA
 * ENGINE (a MESMA fonte da StatusBar — fps/tics/verts/draws/instâncias +
 * o estado da cena) em linhas monoespaçadas, o histórico textual dos
 * últimos fps («60 60 59 61 …»), a versão da build e o estado da bridge.
 * SEM Canvas, SEM gráfico por frame (a regra «nada caro por frame»).
 */
@Composable
private fun PerformanceBody(snap: EditorSnapshot, bridgeOk: Boolean, modifier: Modifier = Modifier) {
    // o histórico textual: os últimos N fps numa linha só
    val fpsHistory = remember { mutableStateListOf<Int>() }
    LaunchedEffect(snap.stats.fps) {
        runCatching {
            val fps = snap.stats.fps.toInt()
            if (fps > 0) {
                fpsHistory.add(fps)
                while (fpsHistory.size > 30) fpsHistory.removeAt(0)
            }
        }
    }
    // as linhas do painel (a leitura inteira dentro de runCatching — a
    // UI nunca morre por um campo torto do snapshot)
    val lines = runCatching {
        listOf(
            "versão" to "ILLUSION ${vv.goni.BuildConfig.VERSION_NAME} · build ${vv.goni.BuildConfig.VERSION_CODE}",
            "bridge" to if (bridgeOk) "ligada" else "sem resposta",
            "fps" to if (snap.stats.fps > 0f) "${snap.stats.fps.toInt()}" else "—",
            "tics" to "${snap.stats.tics}",
            "verts" to "${snap.stats.verts}",
            "draws" to "${snap.stats.drawCalls}",
            "instâncias" to "${snap.stats.instances}",
            "cena" to if (snap.dirty) "não guardada" else "guardada",
            // 1.3.8 (F5 · diag — A REMOVER): o orçamento do layout + a
            // janela de Play em NÚMEROS — o «útil 720×312 dp · corpo 244 ·
            // dock 84 · viewport 360×160 dp» que explica cada print do
            // C33 (ESTUDO-UI-EDITOR §1.2) e os rects do §1.4 (a evidência
            // das hipóteses do Play: eco atrasado · snapshot sem play.mode)
            "diag útil" to "${EditorDiag.usefulW.roundToInt()}×${EditorDiag.usefulH.roundToInt()} dp",
            "diag corpo" to "${EditorDiag.bodyH.roundToInt()} dp",
            "diag dock" to "${EditorDiag.dockDp.roundToInt()} dp",
            "diag viewport" to "${EditorDiag.viewportW.roundToInt()}×${EditorDiag.viewportH.roundToInt()} dp",
            "diag play" to "mode recebido " +
                (if (PlayWindowDiag.lastMode) "SIM" else "não") +
                " às ${PlayWindowDiag.lastModeTrueAt} · janela " +
                (if (PlayWindowDiag.mounted) "MONTADA" else "desmontada"),
            "diag buraco" to PlayWindowDiag.hole,
            "diag moldura" to PlayWindowDiag.frame,
            "diag scrim" to PlayWindowDiag.scrim,
        )
    }.getOrDefault(emptyList())

    Column(
        modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState())
            .padding(horizontal = 12.dp, vertical = 6.dp),
        verticalArrangement = Arrangement.spacedBy(2.dp),
    ) {
        lines.forEach { (label, value) ->
            key("perf/$label") {
                Row(Modifier.fillMaxWidth()) {
                    Text(
                        label,
                        style = MaterialTheme.typography.labelSmall,
                        color = IllusionTokens.textSecondary,
                        modifier = Modifier.width(88.dp),
                    )
                    Text(
                        value,
                        style = MaterialTheme.typography.labelSmall,
                        color = IllusionTokens.textPrimary,
                        modifier = Modifier.weight(1f),
                    )
                }
            }
        }
        Text(
            "histórico de fps (últimos ${fpsHistory.size})",
            style = MaterialTheme.typography.labelSmall,
            color = IllusionTokens.textSecondary,
            modifier = Modifier.padding(top = 6.dp),
        )
        Text(
            if (fpsHistory.isEmpty()) "a medir…" else fpsHistory.joinToString(" "),
            style = MaterialTheme.typography.labelSmall,
            color = IllusionTokens.textPrimary,
        )
    }
}
