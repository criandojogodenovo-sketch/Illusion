# RELATÓRIO — ILLUSION UI 2.0 · FASE 6: A INTEGRAÇÃO NA APLICAÇÃO ANDROID

> Continuação directa da FASE 5 (aprovada e publicada: branch
> `ui2/phase-5-components`, commit final `5bceb450ab80e5774299539959acf720febd2f91`,
> CI verde no run `50335059299`). A FASE 6 liga o sistema UI2 ao ciclo REAL
> da aplicação: a inicialização no INIT_WINDOW, o input pela MÁSCARA de
> claims da casa, o desenho no ponto registrado (entre o fim da UI antiga e
> o `endFrame` do renderer), o resize pelo contentRect e o desmonte no
> TERM_WINDOW. O sistema antigo (UiContext/UiRuntime/TouchControls, o
> editor Compose, o V.ONI) segue INTOCADO — a coexistência de transição,
> o MESMO padrão do fallback clássico.

## §1 Estado inicial verificado (a recuperação obrigatória)

- **Repositório**: `https://github.com/criandojogodenovo-sketch/Illusion` (o
  URL do §1 da ordem; o do rodapé — `criandojodenovo-sketch` — NÃO existe:
  o `git ls-remote` devolve «Repository not found»; prevalece o estado
  REAL do remoto, como a ordem manda).
- **A branch oficial da FASE 5**: `ui2/phase-5-components` — tip remoto
  `5bceb45` (a documentação §11 do RELATORIO-UI2-FASE5 colada).
- **O commit final da FASE 5 e o CI**: o run `50335059299` (release) do
  `5bceb45` — **completed / success** (o fecho da publicação: o commit de
  docs disparou o run próprio, verde). O commit de código `646dac4` e o
  fix `169e229` com o run `50331857808` verde — a história do §11 lá.
- **Sem alterações locais nem trabalho posterior**: o clone partiu do zero
  (nenhum `main` local sujo; o fetch confirmou os ramos remotos).
- **Leitura completa**: os RELATORIO-UI2-FASE1..5.md, o CODEMAP.md, o
  STATE.md, os ficheiros `ui2/` todos (22), o `platform/main.cpp` (o ciclo
  por frame: o `frame()`, o `onAppCmd`, o `onInputEvent`, o `android_main`),
  o `ui/UiContext.cpp` (o beginFrame/endFrame da casa), o `render/Renderer.cpp`
  (a ortográfica do endFrame), o InputState, o ImeQueue, os testes existentes
  e os gates.

## §2 A arquitectura encontrada (o relatório curto da Etapa A)

O ciclo REAL da aplicação (o `platform/main.cpp`, tudo no espaço anónimo):

```
android_main  → bridge::install → loop {
  ALooper_pollAll  → onInputEvent → g_input (slots down/pressed/released)
  bridge::frameTick (os toques da Compose injectam no MESMO InputState)
  passos fixos (os TickGroups)  →  frame()
}
frame() {
  ... feeds de input: feedTouchControls → feedCanvasPlay → [F6: g_ui2.feed]
  viewRect (o buraco publicado pela Compose 1.2.0 · o centerRect do editor)
  [F6: g_ui2.dock(viewRect) + feed → a MÁSCARA ui2Claimed]
  feedGizmo (respeita a máscara) → lookTrack → orbit/tap (idem)
  pass 3D (scissor ao viewRect) → beginUiPass → g_ui.beginFrame → a UI
  antiga → [F6: g_ui2.draw ENTRE o g_ui.endFrame e o endFrame] → captures
  → swapAndWatch → g_input.clearEdges
}
onAppCmd: INIT_WINDOW (egl, fontes, renderer, [F6: g_ui2.init], cena) ·
  WINDOW_RESIZED/CONTENT_RECT_CHANGED (refreshSize + applyContentRect →
  [F6: g_ui2.resize]) · TERM_WINDOW (liberta TUDO o GL → [F6: g_ui2.term])
  · PAUSE/LOST_FOCUS (input resetAll)
```

**Os pontos de integração identificados** (antes de tocar uma linha):
(i) o input — a máscara `claimed | gizmoClaimed | canvasClaimed` que o orbit
e o tap-de-selecção consomem (o UI2 entra AQUI, antes de todos); (ii) o
desenho — o sítio registrado pelo RELATORIO-UI2-FASE5 §5: entre o
`g_ui.endFrame()` e o `g_renderer.endFrame()` (4 caminhos de frame: modal
import, play, compose, editor; o 5.º — o `gldbg` de isolamento — fica FORA,
documentado); (iii) o lifecycle — INIT/RESIZED/TERM/reentrada do
android_main; (iv) o IME do Android — a fila `vv::ime` da casa (o MESMO
mecanismo do editor de script).

## §3 O que foi implementado (os ficheiros)

**NOVOS (3):**
```
app/src/main/cpp/ui2/UIApp.h    (240 linhas — o hospedeiro: o contrato)
app/src/main/cpp/ui2/UIApp.cpp   (~900 linhas — a integração toda)
tests/test_ui2_integration.cpp   (900 linhas, 14 casos — o CAMINHO REAL)
```

- **ui2/UIApp.h/.cpp — O HOSPEDEIRO**: o ÚNICO ficheiro do `ui2/` que toca a
  camada da APP (`platform/InputState.h` + `platform/ImeQueue.h` + os
  adaptadores da FASE 4 sobre o atlas/GpuAssets de sempre). Possui a pilha
  inteira (UIDocument + UILayoutEngine + UITransformEngine + UIRenderer +
  UIComponentStyles + UIAsset — UMA instância, a ÚNICA árvore, as tabelas
  laterais de sempre) e o ciclo contratado: `init` (INIT_WINDOW — a
  montagem + o documento dos 17), `resize` (o resolvedor: viewport + área
  segura FÍSICOS; a revisão invalida o layout sozinho), `dock` (o painel
  acoda ao canto INF.-dir. da JANELHA 3D — em Compose os toques
  reencaminhados chegam EXACTAMENTE ali; por frame, no-op se não muda),
  `feed` (o input: converte físico→lógico, o hit-test pela árvore VIVA com
  as consultas O(1) da FASE 3 — `try_global_to_local`, o caminho do picking
  que a F3 documentou — e devolve a MÁSCARA de slots reclamados), `draw`
  (begin_frame(resolvedor) → a MATRIZ DO FRAME → draw_document → submit ao
  Renderer de sempre) e `term` (o desmonte: o cache de refs morre com os
  ids GL; a sessão reinicia LIMPA).

- **O DOCUMENTO DOS 17** (a montagem — por OPERAÇÃO, nunca por frame): o
  painel de vidro acodado com os 17 tipos VIVOS — o Cartão do cabeçalho, a
  Coluna do conteúdo (o Rótulo de estado + o Botão que conta + o Slider +
  a Barra de vida LIGADA ao slider + o Toggle + o Campo de texto + o
  Scroll com o Painel>Coluna>Menu+Artigo+Imagem dentro + a Linha com o
  Joystick e os Controlos de toque). Nasce FECHADO (o botão «UI 2.0 +» —
  o footprint pequeno; abre pelo toque).

- **platform/main.cpp (modificado — o wiring)**: o include + o global
  `g_ui2` ao lado do `g_ui`; o `init` no INIT_WINDOW (depois das fontes e
  do renderer prontos — os hooks ligados: a acção → o toast/elog da casa;
  o IME → `jniImeShow/jniImeHide` da StorageBridge); o `resize` no
  `applyContentRect` (os MESMOS insets que a UI antiga consome); o `term`
  no TERM_WINDOW e na reentrada do android_main; o `dock+feed` no frame()
  ANTES dos consumidores do toque (a máscara entra no `updateCameraOrbit`,
  no `viewportTapClearsSelection`, no lookTrack e — por parâmetro novo com
  default — no `feedGizmo`: o toque nascido na camada de CIMA não agarra o
  gizmo por baixo); o `draw` nos 4 pontos de frame (modal/play/compose/
  editor — o sítio registrado; o caminho `gldbg` de isolamento fica fora).

**MODIFICADOS (2 — o ganho da integração no núcleo):**
- `ui2/UIRenderer.h/.cpp` — **A MATRIZ DO FRAME** (`set_frame_matrix`, a
  adição contratada: o mapa lógico→físico da submissão — origem+escala do
  resolvedor da FASE 2; nullptr = identidade, o comportamento das FASES
  4/5 EXACTO linha a linha). O `emit_to` aplica-a SÓ nos cantos FINAIS dos
  quads clipados (a composição afim é exacta) — o CULLING e o CLIP ficam
  no espaço LÓGICO do documento como SEMPRE (§8.2 — a lição do teste do
  resize: compor o frame no culling matava o painel ao re-escalar).
- Os DOIS CMakeLists (a regra da casa: `git grep` devolve UIApp.cpp em
  ambos; o link_parity confirma — 136 TUs).

## §4 O comportamento real dos componentes (a Etapa C+D)

| Grupo | O que passa a funcionar NA APP (afervado em teste) |
|---|---|
| Painel/vidro/Cartão/Coluna/Linha | desenhados no ciclo real por cima da UI antiga; o painel ABRE/FECHA pelo botão (a pintura `visible` da F4 — invisível não emite nem hit-testa) |
| Texto/Imagem/Menu/Artigo | o texto do atlas de sempre (a fonte do sistema/fixture); a imagem pela ref no GpuAssets (a «textures/ui2» resolve MISS → o placeholder NEUTRO com cache de miss — o caminho REAL da F4); o Menu selecciona a linha (o índice ao `value`); o Artigo faz o wrap |
| Botão | o toque detecta (Pressed: o fill ×0.78 + a moldura na brasa), o release DENTRO dispara: conta no rótulo, o evento ao hook da app (toast+log), o estado volta ao Normal |
| Slider | o ARRASTO muda o valor (fracção do rect) e CONDUZ a barra de vida (a actualização real de elementos durante a execução) |
| Toggle | o toque VIRA o estado (a metade ON/OFF vira na brasa) |
| Campo de texto | o toque foca (pede o IME pela StorageBridge), a FILA `vv::ime` escreve/apaga UTF-8 no buffer do campo, o Enter fecha (blur + esconde o IME) |
| Scroll | o arrasto do CONTEÚDO (o papel não-interactivo) desloca o painel interno PELA TABELA do layout da F2 (offset + invalidate + a passagem incremental NO MESMO frame — clipping EXACTO, sem aproximação); o thumb segue a fracção |
| Barra de vida | o valor segue o slider (a ligação real) |
| Joystick | o knob SEGUE o dedo (clampado ao alcance interior), MOLA ao centro ao largar |
| Controlos de toque | o composto: a zona do joystick à esquerda segue o dedo; os DOIS botões à direita disparam (contam + evento) |

**O INPUT pela máscara da casa**: `feed` devolve (1<<slot) dos slots que
nasceram em componentes interactivos OU em superfícies visíveis do painel
(o vidro reclama o seu rect — o dedo na camada UI2 não orbita a câmara por
baixo); o press num conteúdo NÃO-interactivo DENTRO do scroll é o PAN do
contentor dono (a interacção natural); o release FORA do alvo não dispara
(o gesto escapou). O `feedGizmo` ganhou o parâmetro `jaReclamado`
(default 0 — os chamadores antigos imutáveis): o slot reclamado pelo UI2
não agarra o gizmo (a regra da camada de cima).

## §5 Os testes (a Etapa E — o CAMINHO REAL)

`tests/test_ui2_integration.cpp` — 14 casos pelo padrão wiring087/012v (o
`#include platform/main.cpp` no TU: o boot REAL, o frame() REAL, o input
injetado no InputState REAL, os PÍXEIS do framebuffer do stub):

1. **boot** — o INIT_WINDOW monta o hospedeiro; os 17 kinds no documento
   (19 nós; a contagem por kind); nasce fechado.
2. **frame_desenha_pixels** — o frame() REAL desenha o painel NO ECRÃ: os
   quads saem (o contador honesto) e os PÍXEIS do vidro (o card
   #1B1B20 tem b>r; o BG #141414 é neutro) + o texto do botão estão no
   rect da raiz.
3. **abre_e_desenha_os_17** — o botão expande (press+release pelo feed);
   a pele de todos desenha (quads >> fechado); o trilho do slider na
   BRASA ao 0.6; o toggle ON; o texto do menu.
4. **botao_dispara** — o ciclo Pressed→release: o estado visual, o claim
   (1<<0), o rótulo conta, a acção sobe, o estado volta ao Normal.
5. **slider_arrasta_e_conduz** — 0.1→0.8: o valor muda E a barra segue.
6. **toggle_vira** — 1→0.
7. **scroll_desloca** — o press no PAPEL (a faixa VISÍVEL do artigo: o
   resto está clipado e o z-de-cima lá é a Linha — o toque segue o que se
   VÊ) + drag: o conteúdo sobe (o rect do painel interno), o thumb 0.3.
8. **joystick_segue_e_mola** — knob ~0.71/0.26 no drag; 0/0 ao largar.
9. **touchcontrols_disparam** — o botão A do composto conta + dispara.
10. **textinput_ime** — o foco + o pedido do IME (o hook), «abc» entra,
    o DEL apaga um code point, o Enter fecha (+esconde).
11. **menu_escolhe** — a 3.ª linha: o índice 2 ao `value`.
12. **claim_bloqueia_o_gizmo** — o MESMO toque no sítio do gizmo: SEM a
    máscara agarra (1<<slot), COM a máscara NÃO agarra.
13. **resize_reescala** — o RESIZED REAL (1600×1200, o 4:3 da tabela da
    FASE 2): escala 1.25, área lógica (0,−120) 1280×960, a revisão sobe,
    o painel re-acoda (o Y lógico segue o viewRect — o offset do dock é
    RELATIVO às arestas da área) e os PÍXEIS saem no SÍTIO FÍSICO NOVO
    (a prova da cadeia: resolvedor → matriz do frame → submissão → fb).
14. **lifecycle_term_reinit** — o TERM desmonta (raiz morta, cache limpo);
    o re-INIT remonta; o draw volta; o botão volta a contar.

## §6 Os resultados (executados, não afirmados)

| Prova | Resultado |
|-------|-----------|
| `test_ui2_integration.cpp` isolado | **14/14 OK** |
| O mesmo sob `-fsanitize=address,undefined` + `detect_leaks=1` | **OK — 0 erros/0 fugas/0 UB** |
| A família ui2 INTEIRA sob ASan/UBSan | **154/154 OK** (140 da F1–F5 + 14 novos) |
| `python3 scripts/build_tests.py` (253 fontes) | **compila** |
| `test_core` completo (GONI_SKIP=regress_streaming_paralelo,sentinela_r039) | **1 460 casos, 0 FALHAS** (1 446 + 14) |
| `c33_virtual` (o dispositivo virtual — 1113 checks) | **0 falhas, HARNESS VERDE** (a FASE 6 também o construiu no hospedeiro — ver §9.1) |
| `sh scripts/check_main.sh` | **VERDE (exit 0)** |
| `sh scripts/link_parity.sh` | **LINK PARITY OK (136 TUs — o UIApp.cpp entrou)** |
| Gates Python: docs_lint (+state), ui_vocab, theme_hex, hierarchy, gizmo, jni_parity, projects_ui, overlay_layout, reload, glyph_source, release_identity | **TODOS VERDES** |
| scope_check (o diff contra o HEAD) | **VERDE** (o diff todo em `app/src/main/cpp/` + `tests/`) |
| glslang_check | **NÃO VERIFICADO na sandbox** (a ferramenta não existe aqui; NENHUM shader tocado — o CI valida) |

## §7 Desempenho (medições executadas, a honestidade da casa)

O hospedeiro por frame (g++ -O1 da suíte, sandbox x86_64 — a ORDEM DE
GRANDEZA no alvo modesto, não a promessa de FPS; o feed+draw+submit
completos): painel fechado **3.38 µs** · painel ABERTO (os 17 desenhados)
**3.91 µs** · com um toque em move **3.77 µs** — contra o orçamento de
16.6 ms do 60 fps: **~0.02% do frame**. A passagem é a de sempre (a F5
media 0.643 µs/nó na pele de nascimento; o painel de 19 nós fica na mesma
ordem). O feed sem toques é o atalho da F2 (nada sujo ⇒ zero trabalho) +
a varredura O(n) da F3 (3.4 µs dos 19 nós — µs, não ms). Zero alocação
por frame em estado estável (os buffers da F4; a dock re-escreve a tabela
SÓ na mudança; a invalidação do pan é incremental — as medições da F2).

## §8 Problemas encontrados e curados (a história honesta)

1. **OS OFFSETS DE NASCIMENTO** (o achado do teste dos rects): o
   `add_component` da F5 nasce CENTRADO (offsets negativos da auditoria
   §2.6); a re-ancoragem dos filhos SEM limpar os offsets esticava tudo à
   esquerda (o btnContar 440 px a −120: o offset default do nascimento).
   A cura: `st.offsets = Offsets{}` em TODOS os overrides da montagem.
2. **A MATRIZ DO FRAME NO CULLING** (o achado do teste do resize): a 1.ª
   versão compunha o frame no `xform_` — o culling media cantos FÍSICOS
   contra a área LÓGICA e MATAVA o painel inteiro ao re-escalar (0 quads
   a 1600×1200; a 1280×720 física==lógica mascarava-o — a MESMA classe de
   defeito latente que a FASE 5 curou na F4, agora no espaço da submissão).
   A cura: o frame entra SÓ nos cantos FINAIS (a composição afim é
   exacta); o culling/clip ficam no espaço lógico de sempre.
3. **O DOCK ABSOLUTO** (o achado do 4:3): o offset do dock era absoluto em
   y — num viewport que revela margem (o topo da área fica −120) o painel
   saía do ecrã. A cura: o offset é RELATIVO às arestas da área de ancoragem.
4. **A MÁSCARA DO GIZMO**: o painel sobre o gizmo arrastava o TIC por
   baixo (o feedGizmo não conhecia a máscara). A cura: o parâmetro
   `jaReclamado` (default 0 — nenhum chamador antigo muda).
5. **O OCULTAMENTO das sondas do 012v**: o badge acodado ao TOPO do
   viewport tapava os píxeis do gizmo (o `viewport_gizmo_px_constante`
   ficava vermelho — o 3.º tocava no badge). A cura: o dock ao canto
   INF.-dir. da janela 3D (o sítio calmo — longe do chrome do topo, das
   sondas do gizmo e do botão de salto dos TouchControls em play).
6. **A SESSÃO MORTA QUE VINHAVA**: o `term()` não reiniciava
   expandido/contador — o TERM→INIT herdados da sessão morta (a lição do
   reset do android_main aplicada ao hospedeiro). A cura: `term()` devolve
   a sessão LIMPA.
7. **O PAN com um frame de atraso**: a invalidação sozinha resolvia o
   rect só no frame SEGUINTE (o drag interactivio). A cura: a passagem
   incremental da F2 CORRE no próprio move (e no expandir — µs).

8. **O BURACO ESTRUTURAL DO CI que a FASE 6 EXPÔS** (o 1.º run do commit
   de código ficou VERMELHO — a história colada no §11): as fontes do
   `ui2/` e os `test_ui2_*` entravam SÓ no bloco `GONI_CORE_SRCS` (o alvo
   **c33_virtual** — lá são COMPILADOS e nunca CORRIDOS, o main é dele); o
   alvo **test_core** do job «Testes do core» NÃO os tinha: a suíte ui2
   NUNCA correu no CI (localmente SIM — o build_tests.py extrai o espaço
   entre os dois alvos e por isso sempre os juntou); os relatórios das
   FASES 4/5 descreveram os casos das fases a correr «no job do core» — a
   realidade do run era a suíte SEM eles (0 falhas num subconjunto). O
   main.cpp da FASE 6 — incluído pelos wiring tests (012v/z_ctx/wiring087)
   — precisou dos símbolos e EXPÔS o buraco no LINK. A CURA (o fix
   commit): as fontes `ui2/` + os `test_ui2_*` entram no alvo `test_core`
   — o CI passa a correr a suíte ui2 DE VERDADE (1460 casos: 1 446 + os
   14 novos), e o c33_virtual segue com a SUA lista (como sempre).

## §9 Limitações conhecidas (honestas)

1. **Sem build Android na sandbox** (sem SDK/NDK/cmake): a prova é a
   suíte + a paridade (136 TUs) + o c33_virtual manual; o APK ARM64 é o
   CI (a primeira compilação ARM64 do `UIApp.cpp` — o risco residual é o
   MESMO padrão das fases anteriores).
2. **O c33_virtual local**: o alvo é do CI (cmake) — aqui foi construído
   com g++ à mão (as MESMAS fontes do CMakeLists, os MESMOS stubs) e correu
   VERDE (1113/0); o run oficial continua sendo o do CI.
3. **A VISUALIZAÇÃO da linha do Menu** (o `value` guarda o índice — a pele
   da F5 não desenha a selecção por linha; o caret do TextInput idem — «o
   caret é do Play», a F5 documentou): a SELECÇÃO de dados é real; o realce
   visual por linha/caret fica para a fase do editor.
4. **O scroll não tem inércia** (o drag pan directo — sem momentum/fling):
   a ordem manda «deslocar o conteúdo» — desloca; a física do fling é
   âmbito futuro.
5. **O badge no Play pode topar com os botões de acção dos TouchControls**
   (ambos no canto inf.-dir. — o dock segue o viewRect e os controlos a
   safe-area do ECRÃ; em overlap o UI2 reclama o seu rect: os botões do
   jogo ficam por baixo): coexistência de transição, documentada; a fase do
   jogo-de-verdade decide a geografia final.
6. **O hit-test não respeita o clip do scroll FORA da janela** (o z
   resolve: o toque segue o que se VÊ — o teste 7 documenta a regra; um
   filho clipado por baixo de outra camada perde o toque para a camada de
   cima — o comportamento VISUAL correcto).
7. **glslang_check** (nenhum shader tocado — o CI valida a camada).

## §10 As FASES 1–5 continuam intactas

- Os ficheiros da FASE 1–3 e o UIAsset.*: ZERO no diff. O `UIRenderer.h/.cpp`
  da F4 ganhou APENAS o gancho aditivo (`set_frame_matrix` + a aplicação
  nos cantos finais): sem matriz ligada o caminho é o das FASES 4/5
  EXACTO — os 140 casos da família correm verdes SEM uma linha alterada
  (a prova: a suíte completa 1 460/0).
- O `ui2/UIComponents.*` da F5: ZERO no diff — o hospedeiro CONSUME as
  tabelas (`add_component` na montagem, `set_style`/`style_of` no input,
  `draw_component` pela passagem de sempre).
- O sistema antigo (UiContext/UiRuntime/TouchControls/Compose/V.ONI):
  ZERO no diff excepto o `platform/main.cpp` (o wiring contratado — o
  sítio registrado pela FASE 5 §5) e o parâmetro default do feedGizmo.

## §11 Publicação (branch, commits, CI — o veredicto REAL colado)

- **Branch**: `ui2/phase-6-integracao` (criada a partir do `5bceb45` da
  `ui2/phase-5-components`; SEM merge para `main`, SEM force push).
- **O commit de código**: `fb7f5d7a401cb3c069cd24c39ff0b737279777a8` — o
  1.º run (`50380081611`) ficou **VERMELHO no LINK do test_core** — a
  história honesta do §8.8: as fontes ui2/ e os test_ui2_* NÃO estavam no
  alvo test_core do CI (só no GONI_CORE_SRCS do c33_virtual — compilados,
  nunca corridos); o main.cpp da FASE 6 (incluído pelos wiring tests)
  precisou dos símbolos e EXPÔS o buraco estrutural que as FASES 4/5
  carregavam (as suítes ui2 delas NUNCA correram no CI — só localmente,
  pelo build_tests.py que atravessa os dois blocos).
- **A CURA sem force push** (2 commits):
  - `3c94e7b69468cd47d7bf00e655573b2bbb51695b` — as fontes `ui2/` + os
    `test_ui2_*` ENTRAM no alvo `test_core` do tests/CMakeLists.txt: o CI
    passa a correr a suíte ui2 DE VERDADE. O run REAL `50385363516` —
    **completed / success**.
  - `2deb5cd` — os artefactos locais do build de verificação (`build-obj-core/`)
    que entraram por enganho no commit anterior saem do repo (o `.gitignore`
    ganha a linha; nenhum ficheiro de produto tocado). O run REAL
    `50385429648` — **completed / success**, com os jobs:
    - `Testes do core (Linux)`: **success** — e pela 1.ª VEZ com a suíte ui2
      DE VERDADE ao lado: o log do run mostra `ui2_integration_*` (os 14
      novos) e `ui2_component_*` (os 27 da F5) a correr OK, «0 teste(s)
      com falha» — a cura afervada no run REAL;
    - `C33 virtual (dispositivo + sentinelas + gates)`: **success**;
    - `APK release arm64 (assinado via secrets)`: **success** — a PRIMEIRA
      compilação ARM64 do `UIApp.cpp` (o job configureCMakeRel/buildCMakeRel
      arm64-v8a verde);
    - `verify-entry-symbols`: **success**;
    - `init-keystore`: skipped (o comportamento documentado da casa).
- **A confirmação da publicação**: o `git ls-remote` devolve o SHA final em
  `refs/heads/ui2/phase-6-integracao`; os ficheiros do diff presentes no
  commit remoto (a API devolve 200 a cada um).

**O estado final da FASE 6**: a integração está NO AR — o UI2 corre no
ciclo REAL da aplicação (inicialização, input, renderização, resize,
lifecycle), os 17 componentes interagem de verdade, o CI corre a suíte
ui2 inteira no job do core pela primeira vez e o APK ARM64 assinado
compila o hospedeiro. A FASE 6 está CONCLUÍDA.
