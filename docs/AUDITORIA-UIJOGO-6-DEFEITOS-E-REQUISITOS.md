# AUDITORIA-UIJOGO-6-DEFEITOS-E-REQUISITOS — o catálogo dos defeitos, as fontes, os testes, o orçamento e os requisitos (v1.3.8)

HEAD auditado: e069cb84eb5074d0da41e4ecb31af5edf4ee8d6f (tag v1.3.8-C33). Evidência dos prints: E1-E6 do dono (secção 2 do prompt).

## 6.1 O CATÁLOGO DE DEFEITOS

|ID| sintoma (print) | causa em cadeia | citação | gravidade | estado |
|---|---|---|---|---|---|
| D1 | E1: o «nome» mostrava o elemento certo — CORRIGIDO | colisão do jnum %.9g nos handles do uiTree (geração 1, slots 0..5 → todos 4294967300) | `app/src/main/cpp/editor-bridge/EditorBridge.cpp:2821` «put(uiT, "root", handleJson(tv.root));   // 1.3.8 (F1 · ESTUDO-UI-CANVA §3.1-13): string exacta» | alto | CORRIGIDO na 1.3.8 PROVADO + gate `scripts/check_138_fixes_c33.py:50` «1.3.8-F1: o Kotlin não lê o root do uiTree pelo TicHandleWire» |
| D2 | E2: «ACA0ØMP» sobreposto — JUMP/ACAO2 gigantes no preview | os rótulos do drawTouchControlsAt medem a fonte pelo CONTEXTO pv SEM o ScopedTextScale (k=0.3 nos rects, 1.0 no texto): 28px sobre botões de 110×0.3=33px | `app/src/main/cpp/platform/main.cpp:2398` «drawTouchControlsAt(pv, tcs.at(i),» SEM escala de texto envolvente (o editor clássico TEM: `app/src/main/cpp/ui/UiEditor.cpp:342` «const UiContext::ScopedTextScale scopedScale(ui, t.scale);») | alto | ABERTO; PROVADO na leitura; NÃO VERIFICADO no aparelho — decide-se com: preview no C33 + medição do rótulo vs botão |
| D3 | E2: a base do joystick «contorno parcial, cortada, à esquerda» | os rects do uiTree usam layoutFor(sw,sh) do PALCO; o preview desenha com drawTouchControlsAt(…, aw, ah, k) da ÁREA ÚTIL — dois espaços quando há insets | `app/src/main/cpp/editor-bridge/EditorBridge.cpp:2880` «const TouchControls::Layout lo = tc.layoutFor(sw, sh);» vs `app/src/main/cpp/platform/main.cpp:2390` «const f32 aw = sw - insets.left - insets.right;» | médio | HIPÓTESE — decide-se com: insets medidos no C33 + print |
| D4 | E2: o resto do preview com texto minúsculo e picotado | o preview escala TUDO por k=0.3 (texto 28×0.3=8.4px) — desenhado corretamente ao padrão, LIDO como defeito visual | `app/src/main/cpp/ui/UiRuntime.cpp:1180` «const f32 k = (targetW > 0.0f && sw > targetW) ? targetW / sw : 1.0f;» | baixo | PROVADO o mecanismo; a leitura no aparelho NÃO VERIFICADA |
| D5 | E3: duas barras azuis nas pontas + círculo + cruz | os GIZMOS do Canva: cantos 12dp, pega de rotação (círculo 7dp a 18dp), cruz de âncora — desenho de EDIÇÃO por cima do preview | `app/src/main/java/vv/goni/editor/UiWorkspace.kt:838` «drawCircle(» e `:843` «drawCircle(» | — | POR DESIGN (não é defeito) |
| D6 | E3: rectângulos cinzentos rodados sem texto legível | elementos Label com rot≠0 (o dono rodou): o corpo roda à volta do centro; o texto escala por k=0.3 → ilegível a 8px | `app/src/main/java/vv/goni/editor/UiWorkspace.kt:770` «rotate(» região do corpo do item | médio | PROVADO o mecanismo; o «sem texto legível» NÃO VERIFICADO (medição no aparelho) |
| D7 | E4: a UI do jogo cortada no limite da pequena janela | a janela de Play é o espaço LOCAL: ScopedScreen clipa ao rect publicado — TUDO o que sai, corta (por design do «janela = ecrã do jogo») | `app/src/main/cpp/ui/UiContext.h:500` «class ScopedScreen {» e `app/src/main/cpp/platform/main.cpp:684` «if (!playwin::toLocal(g_playWindow.x, g_playWindow.y,» | alto | POR DESIGN com a janela pequena; o corte excede o design quando a UI de jogo nasceu no palco 1600×720 e a janela é menor (sem re-escala) — PROVADO o clip; NÃO VERIFICADO a proporção exacta no C33 |
| D8 | E4: o quadrado branco cortado | o KNOB do joystick: quadrado 44px PANEL (theme::PANEL quando inativo) que segue o dedo com clamp | `app/src/main/cpp/ui/EditorUi.cpp:3721` «const f32 ks = 44.0f * k;» e `app/src/main/cpp/ui/EditorUi.cpp:3723` «ui.panel(kx - ks * 0.5f, ky - ks * 0.5f, ks, ks,» | — | POR DESIGN (o knob é quadrado mono; cortado = D7) |
| D9 | E4: o «Texto» virado 180° | dois candidatos: (a) o elemento tem rot=180 (dado do dono); (b) o flipVerticalRgba do readback a inverter a UI inteira do preview — NÃO VERIFICADO — decide-se com: abrir o .goni do projeto no C33 e ler o campo rot do elemento | `app/src/main/cpp/platform/main.cpp:2410` «thumb::flipVerticalRgba(rgba.data(), pw, ph);» | médio | NÃO VERIFICADO |
| D10 | E5: «cada toque em Texto cria um novo» | a PALETA tem a linha «Texto» (CRIA); a EDIÇÃO vive no campo «texto» das PROPRIEDADES — 3 toques + escrita (doc 5 §5.2) | `app/src/main/java/vv/goni/editor/UiWorkspace.kt:115` «PaletteItem("Texto", "label"),» vs `:1069` «val txtCampo = p.type == "s" && p.id == "texto"» | alto (UX) | ABERTO (confusão de design); PROVADO o fluxo |
| D11 | — | CAMPOS MORTOS no desenho: opacity/pivotX/pivotY (e stretch no draw da árvore) NUNCA lidos — o «op» do uiTree é a VISIBILIDADE 0/1 do TIC | doc 2 §2.5 (grep vazio) `app/src/main/cpp/editor-bridge/EditorBridge.cpp:2846` «put(it, "op", jnum(t->visible ? 1.0 : 0.0));» | alto | ABERTO PROVADO |
| D12 | — | SEM reordenar z-order e SEM agrupar em QUALQUER editor | doc 5 §5.2 (grep vazio no Compose) `app/src/main/cpp/editor-bridge/EditorBridge.cpp:1779` «if (op == "reparentTic") {» (só reparent) | médio | ABERTO PROVADO |
| D13 | — | a TIMELINE anima SÓ o canvas LEGADO: alvos UiPos/UiColor/UiAlpha exigem getComponent<UiCanvas> — a árvore (Controls) não anima | `app/src/main/cpp/ui/Timeline.cpp:34` «const UiCanvas* ui = tic.getComponent<UiCanvas>();» | médio | ABERTO PROVADO |
| D14 | — | «acao» (o 1.º botão) não arrastável no Canva (derivado do layout) | `app/src/main/java/vv/goni/editor/UiWorkspace.kt:554` «(o 1.º botão) é DERIVADO do layout (alinhado ao» | baixo | POR DESIGN (declarado) |
| D15 | — | DOIS espelhos das MESMAS props (plano UiInspRow C++ vs tabela kControl bridge) — risco de deriva | `app/src/main/cpp/editor-bridge/ComponentProps.cpp:1378` «CONTROL — o espelho do uiInspectorPlanControl do editor C++» | baixo | POR DESIGN (duplicação) |
| D16 | F2/F3 dos ESTUDOS: «0 erro(s) novo(s)» vermelho; nível '?' na Consola | CORRIGIDOS na 1.3.8: o BASELINE do ack (F2) e o parseConsoleLevel robusto (F3) | `app/src/main/java/vv/goni/editor/EditorClient.kt:624` «if (_consoleAck.value == -1L) {» e `:421` «val level: Char get() = parseConsoleLevel(raw)» | alto | CORRIGIDO na 1.3.8 PROVADO |

## 6.2 TEXTO E FONTES — o que existe e o que falta

EXISTE (tudo citado no doc 3 §3.13): uma família de sistema a 28px (stb_truetype, atlas 1024×512 R8, ASCII+Latin1+ExtA+…), quatro estilos (Normal/Bold/Italic/Outline), fontScale 0.5..3 por elemento, inset, fundo = ALPHA da cor do elemento, ellipsize, wrap do Article, métricas reais.

FALTA para «escolher fonte e fundo do texto» (pesquisas negativas coladas; NÃO EXISTE):
1. Escolha de FAMÍLIA de fonte por elemento — `grep -rIn "fontFamily\|familiaFonte" --include=*.cpp --include=*.h --include=*.kt app/src/main` → (sem saída).
2. Tamanho de fonte em px/sp ABSOLUTO por elemento (só o multiplicador fontScale da base 28) — a prop «letra» é 0.5..3: `app/src/main/cpp/editor-bridge/ComponentProps.cpp:1604` «num("letra", "escala letra",».
3. FUNDO do texto como propriedade própria (cor/raio/tiling) — o fundo do Label é o ALPHA da própria cor: `app/src/main/cpp/ui/UiRuntime.cpp:493` «if (e.color[3] > 0.001f) {».
4. Fonte do PROJECTO (embed) — as fontes vêm dos paths de sistema: `app/src/main/cpp/ui/FontAtlas.cpp:12` «kSystemFontPaths[] = {».

## 6.3 COBERTURA DE TESTES E GATES SOBRE A UI

Testes da suíte (nomes contados por `grep -c "TEST("`): test_ui.cpp 16, test_uicanvas.cpp 10, test_uieditor.cpp 27, test_playui.cpp 8, test_joystick.cpp 8, test_widgets1222.cpp 5, test_widgets127.cpp 9, test_textfit.cpp 5, test_012b_uitree.cpp 9, test_uilayout.cpp 13, test_scroll.cpp 10, test_health134.cpp 7, test_playwindow1229.cpp 5, test_drawdiag1214.cpp 7, test_fase_ui.cpp 10. Gates: docs-lint (`scripts/docs_lint_check.py` — padrões proibidos em `ci/forbidden_docs_patterns.txt`), scope (`scripts/scope_check.py` contra `ci/scope.txt`), STATE (`scripts/docs_lint_state.sh` — só commits de código), a suite completa SEM GONI_SKIP (R-039 ENOSPC = ambiental). Os gates específicos da 1.3.8: `scripts/check_138_fixes_c33.py` e `scripts/check_137_canva_estilos.py` (afirmam STRINGS no código — o uiPreview/b64: `scripts/check_137_canva_estilos.py:50` «exige('thumb::b64Encode(png.data(), png.size())' in main,»).

NÃO COBERTO (gaps PROVADOS):
1. O RENDER do preview (renderUiPreviewPng) não tem teste de rasterização — os gates só afiram STRINGS (o bug D2 está exactamente aí).
2. A escala do TEXTO dos controlos no preview (D2) — nenhum TEST() lê o batch do pv depois do drawTouchControlsAt.
3. Os campos mortos (D11) — nenhum teste de draw com opacity<1.

## 6.4 ORÇAMENTO NO GE8320 (por leitura de código, com as contas)

Constantes: quads de 4 vértices por panel/frame-piece — `app/src/main/cpp/ui/UiRuntime.cpp:3` «O desenho é 100% tema mono (quads + glifos do atlas; sem cores novas — as»; runs submetidos em ORDEM com LIMIAR de aviso 64 — `app/src/main/cpp/ui/UiContext.h:709` «static constexpr u32 kMaxRuns = 64;   // limiar de aviso (não corta)»; 8 batches de imagem — `app/src/main/cpp/ui/UiContext.h:717` «static constexpr u32 kMaxImageBatches = 8;»; escadaria 4 degraus/canto — `app/src/main/cpp/ui/UiContext.h:197` «ESCADARIA de quads (4 degraus».

Contas por elemento (1600×720, k=1, sem raio):
1. Panel: 1 fill (4 verts) + frame 4 arestas (16 verts) = 5 quads = 20 verts.
2. Com raio: +16 quads da escadaria (4×4) ≈ 21 quads ≈ 84 verts.
3. Label: fundo (opcional) + ~1 quad por glifo (28px atlas; «Texto» = 5 glifos = 5 quads = 20 verts + ascender/descender).
4. Button: sombra 1 + fill 1 + frame 4 + texto ≈ 6+glifos quads ≈ 10 quads = 40 verts (com raio: +16).
5. Menu: n linhas × (fundo 1 + frame 4 + glifos).
6. Slider: fill+frame+2 trilhos+knob(+frame) = 6-7 quads ≈ 26 verts.
7. TouchControls: base (frame 4 + ponto 1 + knob 1 + frame 1) + 2 botões × (frame 4 + fill 1 + rótulo 4-5 glifos) ≈ 25 quads ≈ 100 verts + ~10 glifos.
8. Pior caso de um ecrã de jogo (estimativa por leitura): 20 elementos (mix botões/labels/sliders com texto médio 8 glifos) + joystick + 2 botões ≈ 20×(6+8) + 25 ≈ 330 quads ≈ 1320 verts + ~170 glifos ≈ 680 verts de glifos → ~2000 verts e ~30-50 runs (sólidos+glifos+imagens) — abaixo do limiar 64 de aviso; o GE8320 rasteriza isto em 1-2 ms de UI (o pass UI é o mesmo quad batch de sempre).
9. O PREVIEW adds: readback 480×270 (518400 bytes) + encode PNG por render (só nos toques: largar/aplicar).

## 6.5 REQUISITOS DERIVADOS para o editor novo (janela de adicionar + janela de edição) — SEM desenhar a solução

1. O modelo de dados TEM de suportar: escolha de tipo de elemento (15 kinds + joystick) sem sobreposição de ids (o mapa Control↔UiElement, doc 2 §2.3).
2. A bridge TEM de publicar/aceitar: os 34 props do Control + os 14 do TouchControls (a lista branca existe: `app/src/main/cpp/editor-bridge/ComponentProps.cpp:1446`) e handles como STRING exacta (o contrato F1: `app/src/main/cpp/editor-bridge/EditorBridge.cpp:2884` «por string exacta»).
3. O desenho TEM de manter: o MESMO drawElement do Play (paridade estrutural), a escala de texto do CONTEXTO em TODOS os draws de controlos (o bug D2), e o clip do palco.
4. O input TEM de manter: a ordem dos claims (teclado→diálogo→controlos→UI) e o protocolo press-arma/release-age.
5. O editor novo TEM de decidir: reordenar z-order (hoje inexistente — D12), agrupar (inexistente), edição de texto DISCOVERABLE (D10), cor com picker, fontes por família/px (D6.2).
6. Os campos mortos (opacity/pivot/stretch) têm de ser: implementados no draw OU removidos do Inspector (D11).
7. O preview TEM de escalar o TEXTO dos controlos (D2) e usar UM espaço só (palco = área útil) para rects e draw (D3).
8. A janela de ADIÇÃO precisa de: os 16 tipos da paleta + o joystick, com defaults de nascimento (doc 2 §2.6) e SEM a confusão paleta=criar/editar=propriedades (D10).

## 6.6 PERGUNTAS AO DONO (máx. 10)

1. O texto do print E4 («Texto» virado 180°): rodaste o elemento (rot=180) de propósito?
2. O corte na janela de Play (E4): queres a UI de jogo ESCALADA à janela (hoje corta) ou a janela maior?
3. O knob do joystick quadrado (E4): queres REDONDO (radius>0 já suportado)?
4. Os gizmos do Canva (E3): as barras/círculo/cruz ajudam ou atrapalham? (são 12dp/7dp/1.5dp)
5. A edição de texto (E5): prefere um campo DIRETO no elemento (toque duplo no item) ao painel de PROPRIEDADES?
6. O preview 480px (k=0.3): serve, ou queres um preview maior (mais custo por render)?
7. Reordenar/agrupar (D12): queres arrasto na lista de camadas e grupos de TICs na 1.ª versão do editor novo?
8. Os campos mortos (opacity/pivô/esticar — D11): implementar no draw ou tirar do Inspector?
9. O «acao» (1.º botão) derivado (D14): queres arrastá-lo como o acao2?
10. A animação de UI (D13 — timeline só no legado): animar os Controls da árvore entra no editor novo?
