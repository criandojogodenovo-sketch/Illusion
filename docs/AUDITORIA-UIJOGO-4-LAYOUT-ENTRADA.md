# AUDITORIA-UIJOGO-4-LAYOUT-ENTRADA — ÂNCORAS, RESOLVER, PALCO, TouchControls e ENTRADA (v1.3.8)

HEAD auditado: e069cb84eb5074d0da41e4ecb31af5edf4ee8d6f (tag v1.3.8-C33). Ecrã de referência: 1600×720, densidade 2.0 (dp(v)=2v — `app/src/main/cpp/ui/Theme.h:327` «inline f32  dp(f32 v) { return v * g_density; }»).

## 4.1 ÂNCORAS E RECT (a fórmula única)

O rect de cada elemento vem de `elementRect` (âncoras + safe-area): `app/src/main/cpp/ui/UiRuntime.h:42` «inline UiRect elementRect(const UiElement& e, f32 sw, f32 sh,»:

|ID| âncora | fórmula | citação |
|---|---|---|---|
| 1 | H esquerda | x = ins.left + ox | `app/src/main/cpp/ui/UiRuntime.h:46` «case UiElement::AnchorH::Left:   x = ins.left + e.ox; break;» |
| 2 | H centro | x = sw×0.5 + ox | `app/src/main/cpp/ui/UiRuntime.h:47` «case UiElement::AnchorH::Center: x = sw * 0.5f + e.ox; break;» |
| 3 | H direita | x = sw − ins.right − w + ox | `app/src/main/cpp/ui/UiRuntime.h:48` «case UiElement::AnchorH::Right:  x = sw - ins.right - e.w + e.ox; break;» |
| 4 | V topo/meio/fundo | igual vertical (UiRuntime.h:54) com oy/h | `app/src/main/cpp/ui/UiRuntime.h:54` «case UiElement::AnchorV::Bottom: y = sh - ins.bottom - e.h + e.oy; break;» |

CONTA DE EXEMPLO: um Label 240×44 (defaults §2.6) ancorado esquerda/topo com ox=100, oy=50 num 1600×720 com insets 0 → x = 0+100 = 100 px; y = 50 px; rect = (100, 50, 240, 44). Com âncora direita/bottom: x = 1600 − 0 − 240 + 100 = 1460; y = 720 − 44 + 50 = 726 (sai do ecrã por baixo — o offset conta do PONTO de âncora).

O ESTICAR («stretch», a 10.ª âncora) devolve o pai − margens: `app/src/main/cpp/ui/UiRuntime.h:65-70` «inline UiRect controlRect(const Control& c, f32 sw, f32 sh,» com «return {ins.left + c.marginL, ins.top + c.marginT,» — MAS o desenho da árvore nunca usa o controlRect (doc 2 §2.5: MORTO no draw).

## 4.2 O RESOLVER DE CONTAINERS (Coluna/Linha/Scroll)

1. Tamanhos efetivos: o eixo de CONTEÚDO dos containers é AUTO (VBox: h; HBox: w) — `app/src/main/cpp/ui/UiRuntime.cpp:152` «void sizeOf(Resolver& r, i32 i, u32 depth = 0) {»: total = 2×pad + Σfilhos + (n−1)×spacing.
2. Disposição: filhos (parent = NOME do container) dispostos em sequência — `app/src/main/cpp/ui/UiRuntime.cpp:209` «void placeAt(Resolver& r, i32 i, const UiRect& rect, bool parentShown,»: VBox/ScrollVert empilha em y (começa em rect.y+pad, −scroll no scroll); HBox em x; align centra/end no eixo transversal.
3. Guards: cap de 32 do chamador (0.8.4), ciclos abortados com erro legível (0.8.9) — `app/src/main/cpp/ui/UiRuntime.cpp:296` «void resolveCanvasLayout(const UiCanvas& c, f32 sw, f32 sh,».
4. Filhos invisíveis colapsam; container invisível esconde descendentes em cascata («shown»).
5. Órfãos (pai morto/ciclo) ficam como TOPO com âncoras próprias.

## 4.3 O PALCO E AS ESCALAS (ecrã, janela de Play, insets, densidade)

1. O PALCO do Canva/árvore: o ecrã útil; com janela de Play publicada, o palco É a janela: `app/src/main/cpp/platform/main.cpp:13387` «bh.uiStage = [](f32* outW, f32* outH, f32* outIns) {» — com aspect das DEFINIÇÕES no modo editor (playwin::fit) e insets ZERO em janela («a janela é toda útil»).
2. A janela de Play: a UI de jogo corre no espaço LOCAL dela (ScopedScreen desloca origem, zera insets, clipa ao rect) — `app/src/main/cpp/ui/UiContext.h:500` «class ScopedScreen {»; o toque converte-se à entrada: `app/src/main/cpp/platform/main.cpp:684` «if (!playwin::toLocal(g_playWindow.x, g_playWindow.y,».
3. No Play CLÁSSICO (sem janela), os (sw,sh) são o ecrã útil e os insets do sistema mandam: `app/src/main/cpp/platform/main.cpp:10948` «drawGameUi(w, h);» (o bloco alternativo do playWinOn).
4. Densidade: 2.0 no C33 — todo o dp×2; o texto corpo: textK = densidade/2 = 1.0 (atlas 28px).
5. ÁREA ÚTIL dos controlos de toque: w−safeLeft−safeRight / h−safeTop−safeBottom — `app/src/main/cpp/platform/main.cpp:9820` «const f32 tcW = playWinOn ? g_playWindow.w».

## 4.4 TouchControls POR INTEIRO (o joystick, ACAO2, JUMP e o olhar)

DEFINIÇÃO: componente por TIC — `app/src/main/cpp/components/TouchControls.h:23` «class TouchControls : public Component, public InputSource {». O Control(Kind::Joystick) do MESMO TIC marca/posiciona; o rect do Control é DERIVADO: `app/src/main/cpp/components/Control.h:33` «(ui::collectUiTree): ox/oy = topo-esquerda do círculo, w/h = 2×raio.».

LAYOUT em frações da ÁREA ÚTIL (layoutFor) — `app/src/main/cpp/components/TouchControls.cpp:38-66`:

|ID| peça | fórmula | valor no 1600×720 útil (insets 0) | citação |
|---|---|---|---|---|
| 1 | base do joystick | joyCX = relX×aw; joyCY = relY×ah; raio = 75×size | centro (150, 530), raio 75 | `app/src/main/cpp/components/TouchControls.cpp:42` «l.joyCX = relX * aw;» |
| 2 | JUMP | 110×110 ancorado à direita: x = aw−150−55 | rect (1395, 475, 110, 110) | `app/src/main/cpp/components/TouchControls.cpp:47` «l.btnX  = aw - 150.0f - l.btnW * 0.5f;» |
| 3 | ACAO2 (ação2) | à ESQUERDA do JUMP (30px de ar), 110×btn2Size | rect (1255, 475, 110, 110) | `app/src/main/cpp/components/TouchControls.cpp:52` «l.btn2X = btn2RelX >= 0.0f ? btn2RelX * aw» |
| 4 | zona/stick de olhar | lookMode 1: rect W×H centrado (0.875, 0.55); mode 2: círculo raio 75×size | (1400, 396) | `app/src/main/cpp/components/TouchControls.cpp:227` «cx = lookX * aw;» |

INPUT/HIT-TEST (tolerâncias): joystick a 1.3×raio — `app/src/main/cpp/components/TouchControls.cpp:68` «std::sqrt(dx * dx + dy * dy) <= l.joyR * 1.3f) {»; botões com margem 10% do rect — `:79-81` «const f32 mx = l.btnW * 0.1f;». O eixo devolve (x, −y) normalizado pelo raio × sens (clamp círculo unitário), zona morta dead — `:133-146` «a.x *= sens;». POR QUE APARECEM JUNTOS NO CANVA: o snapshot uiTree publica joystick + acao + acao2 de CADA TIC com TouchControls — `app/src/main/cpp/editor-bridge/EditorBridge.cpp:2897` «putCtl("joystick", t->name.c_str(),» e `:2900` «putCtl("botao", "acao",» e `:2902` «putCtl("botao", "acao2",» com rects do `:2880` «const TouchControls::Layout lo = tc.layoutFor(sw, sh);» — os TRÊS nascem juntos POR DESIGN («aparecem no canvas E NÃO SÓ em Play — o pedido do dono»).

DESENHO: drawTouchControlsAt — base em quadro 2px + ponto central 2px — `app/src/main/cpp/ui/EditorUi.cpp:3691` «void drawTouchControlsAt(UiContext& ui, const TouchControls& tc, f32 ox,»; knob quadrado 44px (ACCENT se ativo) `:3719-3720` «const f32 ks = 44.0f * k;»; JUMP/ACAO2 com rótulo «JUMP»/«ACAO2» à fonte do contexto `:3733-3737` «ui.label(bx2 + (bw - tw) * 0.5f,» (a causa do E2: no preview o contexto corre sem ScopedTextScale — doc 3 §3.15). O botão ACAO2 é derivado (à esquerda do jump) quando btn2RelX<0: «à ESQUERDA do jump» — `app/src/main/cpp/components/TouchControls.h:44` «O 2.º BOTÃO DE AÇÃO («acao2»): a MESMA máquina»)». O «acao» (1.º botão) NÃO se arrasta no Canva: «o 1.º botão é DERIVADO do layout (alinhado ao joystick) — o honesto: não se arrasta» — `app/src/main/java/vv/goni/editor/UiWorkspace.kt:554` «(o 1.º botão) é DERIVADO do layout (alinhado ao» (o 1.º botão) é DERIVADO do layout».

POR QUE CORTADO/NOUTRA ESCALA (E2): PROVADO em parte — (a) o rótulo JUMP/ACAO2 mede a fonte a 1.0 enquanto o corpo vai a k=0.3 (doc 3 §3.15); (b) a base parcial/cortada: o clip do palco do preview corta tudo o que sai do rect (0,0,sw×k,sh×k) e o joyCX conta da ÁREA ÚTIL — com insets do sistema a 2.0 no C33 (nav bar), o uiTree publica rects com layoutFor(sw,sh) mas o PREVIEW desenha com drawTouchControlsAt(…, aw, ah, k) de aw=sw−insets — dois espaços DIFERENTES: `app/src/main/cpp/platform/main.cpp:2390` «const f32 aw = sw - insets.left - insets.right;». NÃO VERIFICADO — decide-se com: print do Canva no C33 com insets medidos (quantos px de corte) + o log «viewport USADO».

SERIALIZAÇÃO: campos só != default (doc 2 §2.8). A RELAÇÃO COM A ÁRVORE: o joystick tem Control (Kind::Joystick) + TouchControls no MESMO TIC («o runtime de input no MESMO TIC» — `app/src/main/cpp/ui/UiEditor.cpp:2223` «bool uiAddTreeJoystick(Scene`app/src/main/cpp/ui/UiEditor.cpp:2223` «bool uiAddTreeJoystick(Scene& scene, EditorState& st) {» scene, EditorState`app/src/main/cpp/ui/UiEditor.cpp:2223` «bool uiAddTreeJoystick(Scene& scene, EditorState& st) {» st) {» região 2223-2256); o espelho collectUiTree DERIVA o rect do layoutFor e marca NUNCA desenhar por drawElement: `app/src/main/cpp/ui/UiRuntime.cpp:1121` «m.kind = UiElement::Kind::Panel;   // NUNCA passa no drawElement».

## 4.5 A ENTRADA NO PLAY (a ordem dos claims)

1. TECLADO in-app primeiro (press dentro do diálogo é do teclado) — `app/src/main/cpp/platform/main.cpp:9830` «kbClaimed = ui::playKbClaimedSlots(g_input, playUiW, playUiH,».
2. PAINEL DE DIÁLOGO reclama os dedos que nascem dentro dele — `app/src/main/cpp/platform/main.cpp:9839` «dlgClaimed = dlg::feed(g_scene, g_dlg, g_input, makeDlgHost(),».
3. TouchControls (joystick/jump/acao2/olhar) com preClaimed — `app/src/main/cpp/platform/main.cpp:9846` «feedTouchControls(tcW, tcH, tcDrawn, &tcDraw, kbClaimed | dlgClaimed);».
4. UI criável (botões/campos/sliders/toggles) — `app/src/main/cpp/platform/main.cpp:9853` «canvasClaimed = feedCanvasPlay(playUiW, playUiH,».
5. O toque num botão arma no press e age no release DENTRO: o draw acende Down ANTES do release — `app/src/main/cpp/ui/UiRuntime.cpp:1134` «u32 drawUiTree(UiContext& uictx, const Scene& scene, f32 sw, f32 sh,» com downTic/downElem (`:1141-1147`).
6. InputText: o toque foca (inputTextAt), o teclado in-app escreve AO VIVO pelo hook — `app/src/main/cpp/ui/PlayWidgets.cpp:28` «Handle inputTextAt(const Scene& scene, f32 x, f32 y, f32 sw, f32 sh,» e `:49-60` «inputTextSync aplica o delta do buffer ao Control».
7. ScrollVert: drag em qualquer sítio = scroll; tap (<kTapPx) re-despacha à ação do filho — `app/src/main/cpp/ui/PlayWidgets.cpp:166` «u32 feedScrollDrag(Scene& scene, const InputState& in, ScrollDrag& drag,».
8. Slider/Toggle: press arma e move escreve value; toggle alterna no release NO MESMO TIC — `app/src/main/cpp/ui/PlayWidgets.cpp:253` «u32 feedValueWidgets(Scene& scene, const InputState& in,».
9. O dedo FORA da janela de Play não é do jogo — `app/src/main/cpp/platform/main.cpp:677` «A JANELA DE PLAY: o toque nasce em coords da SUPERFÍCIE e».

## 4.6 OS EVENTOS QUE CHEGAM À V.ONI

|ID| nome V.ONI | leitura/escrita | citação |
|---|---|---|---|
| 1 | acao / acao2 | LEITURA (botões premidos) | `app/src/main/cpp/voni/VoniEngineHost.cpp:155` «if (prop == "acao" || prop == "acao2") {» |
| 2 | texto (InputText) | leitura E escrita pelo hook onInput | `app/src/main/cpp/voni/VoniEngineHost.cpp:167-170` «if (prop == "texto") {» |
| 3 | uiPressed(alvo?) | o anel de presses da UI | `app/src/main/cpp/voni/VoniEngineHost.cpp:821` «uiPressed(alvo?): o anel de presses do main;» |
| 4 | dialog/dialogClose/dialogoAtivo | abrir/fechar painel de diálogo | `app/src/main/cpp/voni/VoniEngineHost.cpp:838-848` «return (*dialogOpen_)(ticName, err);» |
| 5 | dano("alvo", q) | Host::damageTic → hp desce | `app/src/main/cpp/components/HealthComp.h:15` «dano entra pela V.ONI (dano("alvo", q))» |
| 6 | crosshair/acertou | o HUD de script | `app/src/main/cpp/platform/main.cpp:10873` «O HUD DE JOGO POR SCRIPT — a cruz» |
