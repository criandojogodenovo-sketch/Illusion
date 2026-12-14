package vv.goni.editor

// ILLUSION 1.2.0 (STAGE 1.2) — A TOOLBAR E A BARRA DE ESTADO DO EDITOR.
//
// O REPAIR DA REGRESSÃO (a 1.1.0 mandava TODOS os ~24 botões numa linha
// scrollable de 40dp — no C33 de 800dp os TOGGLES DOS PAINÉIS e as abas
// do baixo ficavam FORA DO ECRÃ no fim do scroll: o dono não tinha onde
// abrir a hierarquia nem o conjunto de baixo):
//
//   A TOOLBAR DE TOPO é GLOBAL: as ações prioritárias ficam na barra e as
//   restantes passam para «mais ações», sem scroll nem botões cortados.
//   A largura é a que a raiz realmente oferece, já descontados os insets.
//
//   A TOOLBAR DO VIEWPORT (ViewportToolbar, NOVA) = as FERRAMENTAS DA
//   VISTA, flutuando na borda de CIMA do buraco (o padrão dos editores
//   profissionais — o vpchrome do editor C++ é o molde): [▶︎/⏸/■] |
//   [mover/rodar/escalar] [o snap com o valor] [repor câmara].
//
// A BARRA DE ESTADO: fps · TICs · verts · draw calls · instâncias — a
// FONTE ÚNICA DrawStats da engine (os MESMOS números da barra C++).

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.collectAsState
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Slider
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp

private val topBarButtonSize = 40.dp
private val topBarSpacing = 2.dp

private class TopBarAction(
    val icon: ImageVector,
    val label: String,
    val tint: Color = IllusionTokens.textSecondary,
    val enabled: Boolean = true,
    val onClick: () -> Unit,
)

/**
 * A toolbar do editor — o GLOBAL (todas as ações são reais).
 *
 * 1.2.27 (HOTFIX do boot): o parâmetro `bootStalled` (o relógio de 5 s do
 * EditorClient) alimenta a linha do projeto — o arranque falhado/preso
 * MOSTRA-SE aqui (o passo/motivo do boot) em vez do «a engine a arrancar…»
 * para sempre (o print do dono 1.2.26).
 */
@Composable
fun EditorTopBar(
    snap: EditorSnapshot,
    bridgeOk: Boolean,
    bootStalled: Boolean = false,
    layout: EditorLayoutState,
    wide: Boolean,
    onScriptEditor: () -> Unit,
    onSettings: () -> Unit,
    onExitEditor: () -> Unit,
    onClassicUi: () -> Unit,
    onUiEditor: () -> Unit = {},   // 1.2.11 (FASE 4): o Canva do dono
    onScenes: () -> Unit = {},   // 1.3.0: o gestor de cenas
) {
    fun activeTint(active: Boolean) =
        if (active) IllusionTokens.sapphire else IllusionTokens.textSecondary
    fun historyTint(enabled: Boolean) =
        if (enabled) IllusionTokens.textPrimary else IllusionTokens.textDisabled
    fun toggleWindow(window: WorkspaceWindow) {
        layout.window = if (layout.window == window) WorkspaceWindow.NONE else window
    }

    // 1.2.17 (Bloco E · a fase de paridade): o toggle do SEPARADOR DO DOCK
    // INFERIOR — o Assets e a Consola vivem LÁ (a janela flutuante que
    // TAPAVA a viewport morreu; tocar no ativo RECOLHE o dock)
    fun dockTab(index: Int): Boolean = layout.bottomDockTab == index
    fun toggleDock(index: Int) {
        layout.bottomDockTab = if (dockTab(index)) -1 else index
    }

    val projects = TopBarAction(IllusionIcons.home, "projetos", IllusionTokens.textPrimary, onClick = onExitEditor)
    // Os painéis principais, guardar e Assets têm prioridade sobre o histórico.
    // 1.3.6 — os índices do dock RE-NUMERADOS (o «Definições do Projeto"
    // saiu da fila: Consola 0 · Desempenho 1 · Animação 2 · Áudio 3 ·
    // Diálogos 4 · Assets 5 — as Definições vivem na ENGRENAGEM da fila
    // e no botão de DEFINIÇÕES do topo)
    val actions = listOf(
        TopBarAction(IllusionIcons.hierarchy, "hierarquia", activeTint(layout.hierarchyOpen)) {
            layout.hierarchyOpen = !layout.hierarchyOpen
            if (!wide && layout.hierarchyOpen) layout.inspectorOpen = false
        },
        TopBarAction(IllusionIcons.inspector, "inspector", activeTint(layout.inspectorOpen)) {
            layout.inspectorOpen = !layout.inspectorOpen
            if (!wide && layout.inspectorOpen) layout.hierarchyOpen = false
        },
        TopBarAction(IllusionIcons.save, "guardar", activeTint(snap.dirty)) {
            EditorClient.send("saveScene")
        },
        // 1.3.0 (AUDITORIA-TPS §6) — O GESTOR DE CENAS (criar/trocar/
        // renomear/duplicar/apagar no Compose — a maior lacuna de fluxo do
        // TPS; a lista vem do snapshot "scenes")
        TopBarAction(IllusionIcons.sceneIcon, "cenas", IllusionTokens.textPrimary, onClick = onScenes),
        TopBarAction(IllusionIcons.script, "editor de script", onClick = onScriptEditor),
        // 1.2.11 (FASE 4) — o CANVA: a aba UI estilo Canva (janela própria)
        TopBarAction(IllusionIcons.gridView, "editor de UI", onClick = onUiEditor),
        // 1.2.17 (Bloco E): o Assets é o 6.º SEPARADOR do dock inferior
        // (recursos do projeto ao alcance de um toque — SEM tapar a viewport)
        // 1.3.6: o 6.º lugar é AGORA o 5 (a fila perdeu o «Definições»)
        TopBarAction(IllusionIcons.assets, "assets", activeTint(dockTab(5))) {
            toggleDock(5)
        },
        TopBarAction(IllusionIcons.settings, "definições", onClick = { runCatching(onSettings) }),
        projects,
        TopBarAction(IllusionIcons.undo, "desfazer", historyTint(snap.editor.canUndo), snap.editor.canUndo) {
            EditorClient.send("undo")
        },
        TopBarAction(IllusionIcons.redo, "refazer", historyTint(snap.editor.canRedo), snap.editor.canRedo) {
            EditorClient.send("redo")
        },
    )
    // Estas ferramentas ficam no menu mesmo quando há largura para todos os atalhos.
    val secondary = listOf(
        // 1.2.17 (Bloco E): a Consola é o 1.º SEPARADOR do dock inferior
        // (o print do dono 1.2.9 «a Consola tapa o jogo» morre no dock)
        TopBarAction(IllusionIcons.console, "consola", activeTint(dockTab(0))) {
            toggleDock(0)
        },
        // 1.2.17 (Bloco E): a Animação pela barra nasce COMPACTA no dock
        // (o 3.º separador ANTIGO — 1.3.6: agora o 2; o print do dono 1.2.9
        // «ocupa o ecrã todo» morre no clamp de 50% da 1.2.16); a janela
        // GRANDE continua no «Abrir timeline» do Inspector (o caminho
        // expandido de sempre)
        TopBarAction(IllusionIcons.timeline, "animação", activeTint(dockTab(2))) {
            toggleDock(2)
        },
        TopBarAction(IllusionIcons.classicUi, "UI clássica C++", onClick = onClassicUi),
    )

    Column(
        Modifier
            .fillMaxWidth()
            .background(IllusionTokens.toolbarBg.copy(alpha = 0.99f)),
    ) {
        BoxWithConstraints(
            Modifier
                .fillMaxWidth()
                .height(IllusionDims.topBarH - 1.dp)
                .padding(horizontal = 4.dp),
        ) {
            // Orçamento em pixels com o mesmo arredondamento usado pelo Row.
            // O título cede espaço num ecrã muito estreito, mas nunca tira
            // espaço ao botão de overflow. Cada slot inclui o seu espaçamento
            // porque o título é mais um filho do Row.
            val availablePx = constraints.maxWidth
            val density = LocalDensity.current
            val slotPx = with(density) { topBarButtonSize.roundToPx() + topBarSpacing.roundToPx() }
            val minTitlePx = with(density) { 20.dp.roundToPx() }
            val preferredTitlePx = with(density) { 112.dp.roundToPx() }
            val showTitle = availablePx >= slotPx + minTitlePx
            val slots = if (showTitle) {
                // Dá preferência a três slots (dois atalhos e o menu)
                // quando o título e todos os atalhos não cabem juntos.
                val titlePx = (availablePx - 3 * slotPx).coerceIn(minTitlePx, preferredTitlePx)
                (availablePx - titlePx) / slotPx
            } else {
                1 // Só o menu cabe.
            }
            val directCount = (slots - 1).coerceIn(0, actions.size)
            val direct = actions.take(directCount)
            val overflow = actions.drop(directCount) + secondary

            Row(
                Modifier.fillMaxWidth().height(IllusionDims.topBarH - 1.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(topBarSpacing),
            ) {
                // O atalho para os projetos mantém a sua posição à esquerda.
                if (projects in direct) TopBarButton(projects)
                if (showTitle) {
                    TopBarIdentity(snap, bridgeOk, bootStalled, Modifier.weight(1f))
                }
                direct.forEach { action ->
                    if (action !== projects) TopBarButton(action)
                }
                TopBarOverflow(overflow)
            }
        }

        // O divisor distingue a toolbar dos painéis logo abaixo.
        Box(
            Modifier
                .fillMaxWidth()
                .height(1.dp)
                .background(IllusionTokens.borderActive.copy(alpha = 0.35f)),
        )
    }
}

@Composable
private fun TopBarIdentity(
    snap: EditorSnapshot,
    bridgeOk: Boolean,
    bootStalled: Boolean,
    modifier: Modifier,
) {
    // 1.3.5 — O ACK DOS ERROS (o MESMO contrato do ponto do BottomPanel C++
    // · ui/BottomPanel.h:124-126 «o ponto acende de novo SÓ com um E/»):
    // o contador da engine é CUMULATIVO (os 215 do print do dono 1.3.4 são
    // TODAS as linhas E/ desde o arranque), e o ponto antigo comparava-o
    // com ZERO — vermelho PERMANENTE, «sem explicação». Agora compara com o
    // ACK (o que o dono JÁ VIU ao abrir a Consola): acende só com erros
    // NOVOS desde a última visita — o ponto volta a SIGNIFICAR qualquer
    // coisa (a Consola VISTA come o ack — o LaunchedEffect do ConsoleBody).
    val consoleAck by EditorClient.consoleAck.collectAsState()
    Row(modifier, verticalAlignment = Alignment.CenterVertically) {
        Column(Modifier.weight(1f).padding(horizontal = 6.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(
                    text = "ILLUSION",
                    style = MaterialTheme.typography.labelMedium,
                    color = IllusionTokens.sapphire,
                    modifier = Modifier.weight(1f, fill = false),
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
                if (snap.dirty) {
                    Box(
                        Modifier
                            .padding(start = 5.dp)
                            .size(5.dp)
                            .clip(CircleShape)
                            .background(IllusionTokens.warn),
                    )
                }
            }
            // 1.2.28 (R-086): o cabeçalho do arranque QUEBRA EM 2 LINHAS com
            // o motivo COMPLETO — o print do dono 1.2.27 mostrava «a engine
            // não arrancou (presa no pass…» CORTADO a uma linha (o
            // maxLines=1 com Ellipsis comia o passo e o «ver a Consola»);
            // a linha de projeto NORMAL (o dia a dia) segue a 1 linha
            val linhaBoot = bootHeaderLine(snap, bootStalled)
            Text(
                text = projectLine(snap, bootStalled),
                style = MaterialTheme.typography.labelSmall,
                color = IllusionTokens.textSecondary,
                maxLines = if (linhaBoot) 2 else 1,
                overflow = if (linhaBoot) TextOverflow.Visible else TextOverflow.Ellipsis,
            )
        }
        // O indicador da bridge nunca usa verde quando a bridge não responde.
        // 1.3.5 — o VERMELHO é só de erros NÃO VISTOS (consoleErrors > ack;
        // antes era consoleErrors > 0 = vermelho ETERNO — o ponto «sem
        // explicação» do print 1.3.4 explicado E morto).
        Box(
            Modifier
                .padding(end = 4.dp)
                .size(8.dp)
                .clip(CircleShape)
                .background(
                    when {
                        !bridgeOk -> IllusionTokens.warn
                        snap.consoleErrors > consoleAck -> IllusionTokens.danger
                        else -> IllusionTokens.ok
                    },
                ),
        )
        // 1.3.5 — o rótulo do ponto (a UI se explica: o símbolo deixa de
        // ser adivinhação): o texto diz o ESTADO do indicador; o VERDE é
        // silêncio (nada desenhado).
        if (!bridgeOk || snap.consoleErrors > consoleAck) {
            Text(
                if (!bridgeOk) "bridge sem resposta"
                else "${snap.consoleErrors - consoleAck.coerceAtLeast(0L)} erro(s) novo(s)",
                style = MaterialTheme.typography.labelSmall,
                color = if (!bridgeOk) IllusionTokens.warn else IllusionTokens.danger,
                modifier = Modifier.padding(end = 6.dp),
                maxLines = 1,
            )
        }
    }
}

@Composable
private fun TopBarButton(action: TopBarAction) {
    ToolIcon(action.icon, action.label, action.tint, enabled = action.enabled, onClick = action.onClick)
}

@Composable
private fun TopBarOverflow(actions: List<TopBarAction>) {
    var expanded by remember { mutableStateOf(false) }
    Box {
        ToolIcon(IllusionIcons.more, "mais ações", IllusionTokens.textPrimary) {
            expanded = true
        }
        DropdownMenu(expanded = expanded, onDismissRequest = { expanded = false }) {
            actions.forEach { action ->
                DropdownMenuItem(
                    text = { Text(action.label) },
                    leadingIcon = { Icon(action.icon, contentDescription = null, tint = action.tint) },
                    enabled = action.enabled,
                    onClick = {
                        expanded = false
                        action.onClick()
                    },
                )
            }
        }
    }
}

/**
 * A TOOLBAR DO VIEWPORT (1.2.0 — NOVA): as ferramentas da VISTA flutuam
 * na borda de CIMA do buraco (o molde é o vpchrome do editor C++ — o
 * padrão dos editores profissionais). O play/pause/stop, o modo do gizmo,
 * o snap e o repor câmara vivem AQUI — a barra de topo fica LIMPA e os
 * botões deixam de ficar fora do ecrã no C33.
 *
 * 1.2.10 (FASE 3.2 — o mockup do dono): o GRUPO DA VISTA cresce para a
 * ordem do mockup — [seleccionar · mover · rodar · escalar · grelha ·
 * câmara (repor) · perspetiva (em breve)] — e os botões de MODO ganham o
 * PADRÃO DA MiniTabRow (o ativo: fundo selectedRow + glifo elétrico + o
 * traço inferior de 2dp — a coerência visual com o dock inferior).
 */
@Composable
fun ViewportToolbar(
    snap: EditorSnapshot,
    // 1.2.21 (Bloco B · o print do C33 1.2.19: «a toolbar do viewport é
    // alta»): a fila fica COMPACTA (paddings 6/2→2/1dp) e RECOLHÍVEL — o
    // chevron dobra-a numa pílula de UM botão; o estado sobrevive à
    // rotação (o EditorLayoutState é o dono dele)
    toolsOpen: Boolean = true,
    onToolsOpen: (Boolean) -> Unit = {},
) {
    // 1.2.10 — a camada GRELHA vem do snapshot novo da bridge
    // ("viewportLayers"; a bridge velha não a publica — ligada é o default
    // honesto da casa, lido com runCatching)
    val gridOn = runCatching { snap.viewportLayers?.grid }.getOrNull() ?: true
    // 1.2.31 — o contexto para gravar a pref do «Mostrar colisores» (o
    // onClick não é composable: captura-se AQUI, ao nível do composable)
    val appCtx = androidx.compose.ui.platform.LocalContext.current
        .applicationContext
    if (!toolsOpen) {
        // 1.2.21 — RECOLHIDA: a pílula de UM botão (o chevron ABRE a fila;
        // a viewport ganha o alto inteiro de volta)
        Row(
            Modifier
                .padding(top = 2.dp)
                .clip(RoundedCornerShape(IllusionDims.cornerMd))
                .background(IllusionTokens.elevated.copy(alpha = 0.92f))
                .padding(horizontal = 2.dp, vertical = 1.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            ViewportToolIcon(
                IllusionIcons.chevronDown, "ferramentas (mostrar)",
                active = false,
            ) {
                runCatching { onToolsOpen(true) }
            }
        }
        return
    }
    Row(
        Modifier
            // 1.2.21 (Bloco B): 6→2dp — a pílula encosta ao alto do buraco
            .padding(top = 2.dp)
            .clip(RoundedCornerShape(IllusionDims.cornerMd))
            .background(IllusionTokens.elevated.copy(alpha = 0.92f))
            .horizontalScroll(rememberScrollState())
            // 1.2.21 (Bloco B): 4/2dp→3/1dp — COMPACTA sem perder os
            // alvos de 40dp (a regra 1.2.10 segue)
            .padding(horizontal = 3.dp, vertical = 1.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(2.dp),
    ) {
        // 1.2.21 (Bloco B) — o chevron que DOBRA a fila (o 1.º botão; o
        // print do dono: a toolbar comia o alto da viewport)
        ViewportToolIcon(
            IllusionIcons.chevronRight, "ferramentas (recolher)",
            active = false,
        ) {
            runCatching { onToolsOpen(false) }
        }

        // play / pause / stop (os MESMOS modos da engine)
        PlayControls(snap)

        ToolDivider()

        // 1.2.10 — SELECIONAR (o modo 3 da engine: o gizmo DESLIGA e o
        // toque na viewport é SÓ pick — o kGizmoModeSelect do Toolbar.h)
        ViewportToolIcon(
            IllusionIcons.move, "seleccionar",
            active = snap.gizmoMode == 3,
        ) {
            EditorClient.send("setGizmoMode", "mode" to 3)
        }

        // os gizmos (mover/rodar/escalar) — o modo vive NA ENGINE
        ViewportToolIcon(
            IllusionIcons.gizmoMove, "mover",
            active = snap.gizmoMode == 0,
        ) {
            EditorClient.send("setGizmoMode", "mode" to 0)
        }
        ViewportToolIcon(
            IllusionIcons.gizmoRotate, "rodar",
            active = snap.gizmoMode == 1,
        ) {
            EditorClient.send("setGizmoMode", "mode" to 1)
        }
        ViewportToolIcon(
            IllusionIcons.gizmoScale, "escalar",
            active = snap.gizmoMode == 2,
        ) {
            EditorClient.send("setGizmoMode", "mode" to 2)
        }

        // 1.3.2 — A MÃOZINHA: o PAN de 1 dedo (a 6.ª ferramenta do rail do
        // C++ · ui/ViewportChrome.cpp:355). O estado vive NA ENGINE (o eco
        // "editor.panMode" — a fonte única); o consumo é o MESMO
        // updateCameraOrbit que o C++ usa (o toque do buraco já chegava
        // lá pela bridge — faltava o interruptor).
        ViewportToolIcon(
            IllusionIcons.hand, "pan (1 dedo)",
            active = snap.editor.panMode,
        ) {
            EditorClient.send("setPanMode", "on" to !snap.editor.panMode)
        }

        // o SNAP (o chip [snap: N] da barra C++ — o valor real da engine)
        ViewportToolIcon(
            IllusionIcons.snap, "íman de posição",
            active = snap.editor.snap > 0f,
        ) {
            EditorClient.send(
                "setSnap",
                "value" to if (snap.editor.snap > 0f) 0.0 else 0.5,
            )
        }
        if (snap.editor.snap > 0f) {
            Text(
                snap.editor.snap.toString(),
                style = MaterialTheme.typography.labelSmall,
                color = IllusionTokens.textSecondary,
            )
        }

        // 1.2.10 — a GRELHA (a camada de desenho da engine: o toggle do
        // mockup; o estado REAL vem do eco "viewportLayers" do snapshot)
        ViewportToolIcon(
            IllusionIcons.gridView, "grelha",
            active = gridOn,
        ) {
            EditorClient.send("setViewportLayer", "layer" to "grid", "on" to !gridOn)
        }

        // 1.2.31 — o «MOSTRAR COLISORES»: o wireframe de cada Collider no
        // viewport do editor (sólido verde / trigger laranja / o TIC
        // selecionado destacado). O estado de sessão vive NA ENGINE (o eco
        // "viewportLayers.colliders" do snapshot — a fonte única); a
        // ESCOLHA do dono persiste nas definições (a pref volta a aplicar
        // -se no arranque do overlay). O draw é SÓ do editor (nunca em
        // Play — desligado no Play por construção).
        val collidersOn = runCatching {
            snap.viewportLayers?.colliders
        }.getOrNull() ?: true
        ViewportToolIcon(
            IllusionIcons.collider, "mostrar colisores",
            active = collidersOn,
        ) {
            val on = !collidersOn
            EditorClient.send("setViewportLayer", "layer" to "colliders", "on" to on)
            runCatching {
                vv.goni.settings.AppSettingsStore.setShowColliders(appCtx, on)
            }
        }

        // 1.3.0 (AUDITORIA-TPS §0/§1) — O «MOSTRAR ÍCONES»: o altifalante
        // do TIC de Som (+ esfera do raio) e o losango dos TICs de campo
        // (Vento/Diálogo/Clima; luz não selecionada) na viewport do editor
        // — a perda-tipo da migração devolvida ao ramo compose. O MESMO
        // modelo do «Mostrar colisores» (a engine é a fonte do estado de
        // sessão no snapshot; a pref persiste nas definições da UI).
        val iconsOn = runCatching {
            snap.viewportLayers?.icons
        }.getOrNull() ?: true
        ViewportToolIcon(
            IllusionIcons.audio, "mostrar ícones",
            active = iconsOn,
        ) {
            val on = !iconsOn
            EditorClient.send("setViewportLayer", "layer" to "icons", "on" to on)
            runCatching {
                vv.goni.settings.AppSettingsStore.setShowIcons(appCtx, on)
            }
        }

        // repor câmara (o «Repor câmara» da 0.12-Z2 F2) — DEPOIS da grelha,
        // a ordem do mockup
        ToolIcon(
            IllusionIcons.resetCam, "Câmara (repor)",
            tint = IllusionTokens.textSecondary,
        ) {
            EditorClient.send("resetCamera")
        }

        // 1.3.2 — «ALINHAR CÂMARA À VISTA» (o ch==5 do menu ⋮ do C++ ·
        // main.cpp camgizmo::alignToView): o TIC selecionado com câmara
        // ganha a POSE da orbit de edição — a FALTA mais pedida da §0
        ToolIcon(
            IllusionIcons.camera, "Câmara (alinhar à vista)",
            tint = IllusionTokens.textSecondary,
        ) {
            EditorClient.send("alignCamToView")
        }

        // 1.2.10 — a PERSPETIVA: botão DESACTIVADO honesto (o motor NÃO
        // tem câmara de editor ortográfica — o padrão da casa é desligar
        // com o selo, nunca um botão fingido que não faz nada)
        ViewportToolIcon(
            IllusionIcons.sceneIcon, "Perspetiva (em breve)",
            active = false,
            enabled = false,
        ) {
            // NÃO envia comando: a câmara ortográfica de editor não existe
        }
        Text(
            "em breve",
            style = MaterialTheme.typography.labelSmall,
            color = IllusionTokens.textDisabled,
        )

        // fase/terreno T2 — A ESCULTURA: só com um TerrenoComp selecionado
        // (o grupo chega com o snapshot — a fonte é a engine; sem terreno o
        // grupo NÃO aparece, nada de botões mortos)
        if (!snap.play.mode &&
            snap.inspector?.components?.any { it.name == "TerrenoComp" } == true
        ) {
            SculptTools(snap)
        }
    }
}

/**
 * 1.2.10 (FASE 3.2) — o BOTÃO DE FERRAMENTA do viewport NO PADRÃO da
 * MiniTabRow (a coerência visual dos mockups do dono): o ATIVO ganha o
 * fundo selectedRow, o glifo azul-elétrico e o TRAÇO inferior de 2dp; o
 * desactivado fica no textDisabled. Alvo de toque de 40dp (a lei da casa).
 */
@Composable
private fun ViewportToolIcon(
    icon: ImageVector,
    label: String,
    active: Boolean,
    enabled: Boolean = true,
    onClick: () -> Unit,
) {
    Column(
        Modifier
            .size(topBarButtonSize)
            .clip(RoundedCornerShape(IllusionDims.cornerSm))
            .then(
                if (active) Modifier.background(IllusionTokens.selectedRow)
                else Modifier
            )
            .clickable(enabled = enabled, role = Role.Button) { runCatching(onClick) },
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        Box(
            Modifier
                .weight(1f)
                .fillMaxWidth(),
            contentAlignment = Alignment.Center,
        ) {
            Icon(
                imageVector = icon,
                contentDescription = label,
                tint = when {
                    !enabled -> IllusionTokens.textDisabled
                    active -> IllusionTokens.electricAccent
                    else -> IllusionTokens.textSecondary
                },
            )
        }
        // o traço inferior de 2dp — o MESMO padrão dos separadores do dock
        Box(
            Modifier
                .fillMaxWidth()
                .height(2.dp)
                .background(
                    IllusionTokens.electricAccent.copy(alpha = if (active) 1f else 0f),
                ),
        )
    }
}

/**
 * fase/terreno T2 — os CONTROLOS DA ESCULTURA na toolbar do viewport.
 * O estado vive NA ENGINE (o padrão gizmoMode): os chips mandam o índice
 * da ferramenta e os sliders mandam os Floats pelo sculptSet (SÓ o que
 * mexeu). O pinch do 2.º dedo também mexe o raio (a engine escreve lá).
 */
@Composable
private fun SculptTools(snap: EditorSnapshot) {
    val sc = snap.sculpt ?: SculptState.OFF

    ToolDivider()

    // os 5 pincéis + o off — chips de TEXTO (a ordem é o contrato da engine:
    // 0 off · 1 elevar · 2 baixar · 3 suavizar · 4 nivelar · 5 ruído)
    val tools = listOf(
        0 to "off",
        1 to "elevar",
        2 to "baixar",
        3 to "suavizar",
        4 to "nivelar",
        5 to "ruído",
        6 to "pintar",   // fase/terreno T3: as camadas de textura
    )
    tools.forEach { (idx, label) ->
        key("sculpt/tool/$idx") {
            Text(
                label,
                style = MaterialTheme.typography.labelSmall,
                color = if (sc.tool == idx) IllusionTokens.sapphire
                else IllusionTokens.textSecondary,
                modifier = Modifier
                    .clip(RoundedCornerShape(8.dp))
                    .clickable(role = Role.Button) {
                        runCatching { EditorClient.setSculpt(tool = idx) }
                    }
                    .padding(horizontal = 8.dp, vertical = 6.dp),
            )
        }
    }

    // os 3 parâmetros (só com a ferramenta ligada — nada de sliders mortos)
    if (sc.tool != 0) {
        SculptParam(
            key = "sculpt/radius",
            label = "raio ${"%.1f".format(sc.radius)}",
            value = sc.radius,
            from = 0.25f,
            to = 32f,
        ) { v -> EditorClient.setSculpt(radius = v) }
        SculptParam(
            key = "sculpt/strength",
            label = "força ${"%.1f".format(sc.strength)}",
            value = sc.strength,
            from = 0f,
            to = 4f,
        ) { v -> EditorClient.setSculpt(strength = v) }
        SculptParam(
            key = "sculpt/falloff",
            label = "queda ${"%.0f".format(sc.falloff * 100f)}%",
            value = sc.falloff,
            from = 0f,
            to = 1f,
        ) { v -> EditorClient.setSculpt(falloff = v) }
        Text(
            "2.º dedo = raio",
            style = MaterialTheme.typography.labelSmall,
            color = IllusionTokens.textSecondary,
        )
    }

    // fase/terreno T3 — a CAMADA que o pincel de PINTAR escreve (0 = a base:
    // apaga a pintura; 1..3 = as camadas com textura)
    if (sc.tool == 6) {
        val layers = listOf(0 to "base", 1 to "cam. 1", 2 to "cam. 2", 3 to "cam. 3")
        layers.forEach { (idx, label) ->
            key("sculpt/layer/$idx") {
                Text(
                    label,
                    style = MaterialTheme.typography.labelSmall,
                    color = if (sc.layer == idx) IllusionTokens.sapphire
                    else IllusionTokens.textSecondary,
                    modifier = Modifier
                        .clip(RoundedCornerShape(8.dp))
                        .clickable(role = Role.Button) {
                            runCatching { EditorClient.setSculpt(layer = idx) }
                        }
                        .padding(horizontal = 8.dp, vertical = 6.dp),
                )
            }
        }
    }
}

/** Um parâmetro da escultura: o rótulo com o valor vivo + o slider curto. */
@Composable
private fun SculptParam(
    key: String,
    label: String,
    value: Float,
    from: Float,
    to: Float,
    onChange: (Float) -> Unit,
) {
    key(key) {
        Column(
            Modifier.width(84.dp),
            horizontalAlignment = Alignment.CenterHorizontally,
        ) {
            Text(
                label,
                style = MaterialTheme.typography.labelSmall,
                color = IllusionTokens.textSecondary,
            )
            Slider(
                value = value.coerceIn(from, to),
                onValueChange = { v -> runCatching { onChange(v) } },
                valueRange = from..to,
                modifier = Modifier
                    .fillMaxWidth()
                    .height(20.dp),
            )
        }
    }
}

/**
 * A linha do projeto — 1.2.27 (HOTFIX do boot): o ARRANQUE VISÍVEL. O
 * objeto "boot" do snapshot (o mínimo publicado nas mudanças do arranque)
 * diz o PASSO corrente e o MOTIVO da falha; o relógio `stalled` (5 s sem
 * tick — o EditorClient) cobre o caso do motor PRESO a meio de um passo
 * (o snapshot congela e ninguém publica mais nada). O print do dono
 * 1.2.26 («a engine a arrancar…» para sempre com o fps «—» e «0 tipos»)
 * morre AQUI: a linha agora DIZ ONDE o motor parou e manda abrir a
 * Consola (os marcadores BOOT n/N estão no tail).
 */
private fun projectLine(snap: EditorSnapshot, stalled: Boolean): String {
    val b = snap.boot
    if (b != null && !b.ready) {
        if (b.fail.isNotEmpty()) {
            val onde = if (stalled) " — sem resposta do loop" else ""
            return "engine: falhou no passo ${b.fail}$onde — ver a Consola"
        }
        if (stalled) {
            return "a engine não arrancou (presa no passo ${b.step}) — ver a Consola"
        }
        return if (b.step.isNotEmpty()) "a engine a arrancar… (${b.step})" else "a engine a arrancar…"
    }
    if (snap.projectName.isEmpty()) {
        // sem o objeto boot (bridge velha ou o 1.º ms do processo): o texto
        // de sempre — mas o relógio stalled troca-o pelo aviso honesto
        return if (stalled) "a engine não arrancou — ver a Consola" else "a engine a arrancar…"
    }
    return if (snap.sceneName.isEmpty()) {
        snap.projectName
    } else {
        "${snap.projectName} · ${snap.sceneName}"
    }
}

/**
 * 1.2.28 (R-086) — TRUE quando a linha do projeto é uma MENSAGEM DE BOOT
 * (o arranque pendente/falho/preso): o cabeçalho QUEBRA EM 2 LINHAS com o
 * motivo completo (o print do dono 1.2.27 cortava «(presa no pass…» a uma
 * linha); a linha de projeto NORMAL segue a 1 linha (o dia a dia não
 * cresce).
 */
private fun bootHeaderLine(snap: EditorSnapshot, stalled: Boolean): Boolean {
    val b = snap.boot
    if (b != null && !b.ready) return true
    return snap.projectName.isEmpty() && stalled
}

@Composable
private fun ToolDivider() {
    Box(
        Modifier
            .padding(horizontal = 4.dp)
            .width(1.dp)
            .height(22.dp)
            .background(IllusionTokens.border),
    )
}

/** Um botão-ícone (40dp de alvo por defeito — a lei do toque da casa). */
@Composable
private fun ToolIcon(
    icon: ImageVector,
    label: String,
    tint: Color = IllusionTokens.textSecondary,
    size: Dp = topBarButtonSize,
    enabled: Boolean = true,
    onClick: () -> Unit,
) {
    Icon(
        imageVector = icon,
        contentDescription = label,
        modifier = Modifier
            .size(size)
            .clip(CircleShape)
            .clickable(enabled = enabled, role = Role.Button, onClick = onClick)
            .padding(8.dp),
        tint = tint,
    )
}

/** O trio ▶︎/⏸/■ — o estado vem do snapshot (a fonte é a engine). */
@Composable
private fun PlayControls(snap: EditorSnapshot) {
    // 1.2.10 — os 40dp de ALVO por defeito (a lei do toque; antes 32)
    if (!snap.play.mode) {
        ToolIcon(IllusionIcons.play, "play", tint = IllusionTokens.ok) {
            EditorClient.send("play")
        }
    } else {
        ToolIcon(
            if (snap.play.paused) IllusionIcons.play else IllusionIcons.pause,
            if (snap.play.paused) "retomar" else "pausa",
            tint = IllusionTokens.warn,
        ) {
            EditorClient.send("pause")
        }
        ToolIcon(
            IllusionIcons.stop, "stop",
            tint = IllusionTokens.danger,
        ) {
            EditorClient.send("stop")
        }
    }
}

/** A barra de estado (a FONTE ÚNICA DrawStats — os números da engine). */
@Composable
fun StatusBar(snap: EditorSnapshot) {
    Row(
        Modifier
            .fillMaxWidth()
            .height(IllusionDims.statusH)
            .background(IllusionTokens.bg.copy(alpha = 0.96f))
            .padding(horizontal = 10.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(14.dp),
    ) {
        StatusItem("fps", if (snap.stats.fps > 0f) "${snap.stats.fps.toInt()}" else "—")
        StatusItem("tics", "${snap.stats.tics}")
        StatusItem("verts", formatCount(snap.stats.verts))
        StatusItem("draws", "${snap.stats.drawCalls}")
        if (snap.stats.instances > 0) {
            StatusItem("inst.", "${snap.stats.instances}")
        }
        if (snap.play.mode) {
            Text(
                if (snap.play.paused) "EM PAUSA" else "A CORRER",
                style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                color = if (snap.play.paused) IllusionTokens.warn else IllusionTokens.ok,
            )
        }
        if (snap.dirty) {
            Text(
                "não guardado",
                style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                color = IllusionTokens.warn,
            )
        }
    }
}

private fun formatCount(n: Int): String =
    if (n >= 1000) "%.1fk".format(n / 1000.0) else "$n"

@Composable
private fun StatusItem(label: String, value: String) {
    Text(
        text = "$label $value",
        style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
        color = IllusionTokens.textSecondary,
    )
}
