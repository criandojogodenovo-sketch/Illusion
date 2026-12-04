# RELATORIO-1.2.7.md — OS WIDGETS DE JOGO: InputText e ScrollVert

> Campanha 1.2.7 · 2026-12-04 · branch `integracao-1.2.4`
> **Identidade da build: versionCode 170 · versionName '1.2.7'**
> (app/build.gradle — o gate R-015 afere o par.)
> O pedido do dono: o CONTINUAR depois da 1.2.6 → a ordem recomendada
> do STATE.md §3 («depois input P1 (2.º botão) + widgets UI») — os dois
> widgets do ADR-005 P1/P2 (o B.9 adiado da 1.2.6 fica pago pelo P1).
> Fase fechada: aguarda CONTINUAR do dono (STATE.md §3).

## §1 O que foi feito (código de produto)

**1. O kind `InputText` (ADR-005 P1)** — o campo de escrita da UI de jogo:
- `Control::Kind::InputText = 10` e `UiElement::Kind::InputText = 9`
  (**ambos NO FIM** — os ids 0..9 do Control e 0..8 do UiElement ficam
  intactos; o registry do ComponentStore NÃO muda). O espelho `elem.kind`
  do `setKind` passou a ser **EXPLÍCITO** a partir do 10 (os valores
  DIVERGEM: Control 10/11 ↔ UiElement 9/10 — um cast silencioso
  TROCava-os; a lição escrita no CODEMAP).
- **O foco em Play**: o hit-test da árvore devolve o InputText como
  interativo; o main FOCa (`openPlayInputText`) e abre o **TECLADO IN-APP
  de sempre** — o `drawTextInput` purpose 19, com o MESMO
  `keyboardLayout` do editor (uma só fonte de geometria; ZERO IME de
  sistema — a decisão 0.6.8 da casa, «frágil em NativeActivity»).
- **A escrita é AO VIVO**: `ui::inputTextSync` aplica o delta do buffer ao
  Control por `Control::writeInputText` — que passa PELO hook
  **`onInput(char* text, u32 cap, void* user)`**: o hook pode **FILTRAR o
  texto in-place** ou **RECUSAR a tecla** (false → o campo fica com o
  último aceite e o buffer do teclado resincroniza por ELE — a tecla
  «salta»). O hook NÃO serializa (runtime: um jogo partilhado nunca corre
  código).
- **A prop `texto` à V.ONI**: leitura em QUALQUER Control (o texto do
  elemento é um só: `Search.rotulo.texto` lê o Label); a **escrita** é
  só no InputText e passa PELO MESMO hook (o mesmo caminho do teclado).
  O precedente é o `acao`/`acao2` da 1.2.6 (fora do registo R-013 — a
  referência é de FUNÇÕES/comandos, as props vivem no erro-legível).
- **O pre-claim do teclado** (`playKbClaimedSlots`): o press que nasce
  DENTRO do diálogo é do teclado (o `feedTouchControls` recebe a máscara
  e NUNCA o entrega ao joystick) — **o critério do ADR-005**: escrever
  num InputText durante o Play não rouba o dedo do joystick. Só o PRESS
  EDGE reclama (um dedo JÁ no joystick dentro da área do diálogo segue
  dele — o claim nunca corta um gesto a meio).
- O **anel de foco + o caret** piscam no campo (`drawInputFocus`, 0.6s
  ligado/1s); o draw base do campo (painel + moldura + texto fitted) é
  puro no `drawElement` (sem estado externo).

**2. O kind `ScrollVert` (ADR-005 P2)** — o viewport de conteúdo longo:
- `Control::Kind::ScrollVert = 11` / `UiElement::Kind::ScrollVert = 10`.
  Os FILHOS (parent = o nome do TIC scroll, como o VBox) dispõem-se em
  coluna pelo resolver **com offset `−e.scroll`**; o h do scroll é o
  **VIEWPORT FIXO** (o eixo de conteúdo NÃO é auto — o conteúdo pode ser
  3× a janela).
- **O drag** (`ui::feedScrollDrag`) é a máquina PURA do ScrollMath de
  sempre (F4.1: beginDrag/dragTo/endDrag + clamp severo nos extremos);
  o **TAP** (deslocação < 12px) **RE-DESPACHA a ação do interativo sob o
  dedo** (o protocolo da casa: «drag em qualquer sítio = scroll, tap num
  item = ação» — os botões FILHO não armam; o scroll reclama o press).
  O **flick rápido** (press+move+release NO MESMO frame) não perde o
  arrasto — o `dragTo` FINAL com a última posição corre ANTES do
  veredicto tap-vs-drag (o bug apanhado pelo pin §4.2).
- **O hit-test CLIPA os filhos ao viewport** (a paridade draw/hit: um
  botão rolado para fora da janela não é clicável através da borda).
- **O thumb** (o indicador discreto da casa, `scroll::indicator`) à
  direita do viewport; o contentH lê-se do resolver (o MESMO cálculo do
  draw e do `scrollAt`).
- **Serialização**: `elem.scroll` viaja SÓ quando != 0 (a política
  não-default; o mesmo precedente do `elem.visible` mutado pelas ações
  0.7.0 em Play — o autosave transporta o estado do jogo).
- **O editor**: o «+» do modo UI ganhou os 2 itens (12 no total); o
  Inspector mostra texto (InputText) e spacing/pad/align (ScrollVert); o
  «colocar em» aceita o scroll como pai (o picker + o espelho da árvore).

**3. O módulo `ui/PlayWidgets.{h,cpp}` (NOVO)** — o input dos widgets de
jogo em Play, puro/host-afervel (Scene + InputState + UiContext batches):
`inputTextAt` (o foco por toque) · `inputTextSync` (a escrita viva) ·
`drawInputFocus` (o anel + caret) · `playKbClaimedSlots` (o pre-claim) ·
`scrollAt` (o viewport + limites) · `feedScrollDrag` (a máquina toda).
O main.cpp só LIGA (o feed no início do frame + o draw no bloco do Play).

## §2 O que ficou ADIADO (com o motivo — nada escondido)

- **O InputText DENTRO de um ScrollVert** não foca (o scroll reclama o
  press e o re-despacho do TAP só corre AÇÕES de Button/Menu — abrir o
  teclado pelo re-despacho é superfície nova; o v1 é honesto: campo
  solto). Casos reais (nome do jogador num formulário scrollado) ficam
  para fase futura.
- **A rotação de ecrã** (ADR-005 decisão 3): FORA do roadmap imediato —
  decisão da casa, mantida.
- **O teste c33_virtual dos widgets** (o critério do ADR-005 dizia
  «no c33_virtual»): o harness de replay continua SEM feed de toques (a
  dívida documentada da 1.2.6 §2) — a prova do slots/teclado/joystick é
  a nível HOST (o pin §3) + o device do dono (§7). O CAMINHO no
  main.cpp (a máscara ao feedTouchControls) é aferido pelo check_main.sh
  (sintaxe) e pelo §7 (device) — o pin não chega lá por desenho do
  harness, não por escolha.
- **O defeito ENCONTRADO na migração canvas→árvore (PRÉ-EXISTENTE da
  0.12-B, NÃO curado — cláusula calma)**: o `migrateUiCanvasToTree` copia
  o payload mas NUNCA chama `setKind` → o `kind_` fica Panel nos migrados
  → o RE-SAVE escreve "panel" para TODOS (um .goni 0.7.x convertido
  perde Button/VBox/… no 2.º save). Os kinds 1.2.7 NÃO são afetados
  (canvases legados nunca os contêm). REGISTADO no BACKLOG.md (a cura é
  1 linha + o pin do 2.º dump) — decisão da dono.
- **O scroll/visible dos Controls da árvore NÃO volta à pose no Stop**
  (o PlaySnapshot só cobre o canvas LEGADO — a dívida da 0.12-B): quem
  rola em Play e grava, grava rolado (o mesmo comportamento dos
  ShowPanel/HidePanel de 0.7.0).

## §3 Os pins novos (9) — tests/test_widgets127.cpp

1. `inputtext_o_toque_foca_e_a_escrita_chega_ao_oninput` — o toque foca
   (o hit devolve o TIC); a escrita tecla a tecla dispara o onInput 1×
   por mudança (o APAGA também); nada muda → nada dispara.
2. `inputtext_o_hook_recusa_e_filtra` — o hook RECUSA a tecla 'X' (o
   campo fica com o último aceite) e FILTRA in-place (minúsculas →
   maiúsculas).
3. `inputtext_o_draw_do_campo_e_o_caret_do_foco` — o painel do campo nos
   batches; o caret = +1 quad ligado (0.3s) / off (0.8s); TIC morto não
   desenha.
4. `inputtext_o_teclado_nao_rouba_o_dedo_do_joystick` — o press DENTRO
   do diálogo é do teclado (mask bit 0) e o press NO joystick (170,550 —
   dentro do círculo default 150,530 r75) segue do joystick (touchBegin
   + ownsSlot; o slot do teclado nunca começou lá).
5. `scroll_o_conteudo_3x_e_o_ultimo_acessivel` — o viewport com âNCORA
   DE FUNDO (y=520); 6 filhos × 100 = 600 = 3×; maxOffset=400; com
   scroll=400 o ÚLTIMO item fica DENTRO (acessível) e o 1.º botão rolado
   PARA FORA não acerta (o clip do hit); o thumb 3px à direita.
6. `scroll_o_drag_clampa_e_o_tap_redespacha` — o press no viewport
   reclama (o botão filho NÃO arma); o arrasto natural (60px → scroll
   60); o clamp nos DOIS extremos (300 e 0); o TAP no botão filho corre
   a ShowPanel; o DRAG sobre o botão (90px) NÃO corre a ação.
7. `scroll_serializer_o_scroll_viaja_so_quando_nao_zero` — "scroll":80
   viaja e volta; o default (0) NÃO escreve.
8. `inputtext_a_prop_texto_le_e_escreve_pelo_hook` — o getProp lê (o
   campo E o Label); o setProp escreve PELO hook (1 disparo); o Label
   NÃO se escreve (erro honesto).
9. `widgets_compat_a_arvore_de_sempre_fica_byte_a_byte` — a árvore
   vbox/button de sempre re-dumpa IGUAL (nenhum campo novo entrou;
   reload+dump idempotente).

## §4 A caça (os bugs apanhados, passo a passo)

1. **O flick no mesmo frame** (REAL, apanhado pelo pin 6): o release
   corria ANTES do dragTo — um press+move+release comprimidos num frame
   (o flick rápido) era julgado TAP com scroll ZERO (a arrastada
   perdia-se). A cura: o `dragTo` FINAL com a última posição ANTES do
   `endDrag` (o veredicto tap-vs-drag decide-se pelo movimento TOTAL).
2. **O cast silencioso do setKind** (LATENTE, apanhado ao escrever): com
   os kinds novos, `static_cast<UiElement::Kind>(k)` trocaria
   InputText↔ScrollVert (os valores divergem a partir do 9/10). A cura:
   o mapeamento EXPLÍCITO no setKind + a lição no CODEMAP (receita §1).
3. **A geometria do menu «+»** (2 pins RECALIBRADOS — CONTRACT CHANGE
   documentada): o menu de 12 itens é MAIS ALTO → o tap hardcoded dos
   pins `uieditor_plus_modo_ui_cria_elementos_no_canvas` (test_uieditor)
   e `joystick_plus_menu_dez_itens` (test_joystick — renomeado
   `_doze_`) caía numa linha ERRADA (Button→Image; Joystick→VBox). A
   geometria recalculada para 12; o teto de kinds do caminho LEGADO do
   canvas (uiAddElement) MANTIDO em 0..8 (os widgets nascem SÓ na
   árvore — a produção; o pin do kind 9-legado fica verde sem toques).

### As mutações (quebrar → vermelho → repor → verde — coladas)

- **M-Wa** (o `inputTextSync` bypassa o `writeInputText` — o hook nunca
  dispara): `inputtext_o_toque_foca_…` **FALHOU** (`g_onInputCalls == 3`,
  `== 4`) + `inputtext_o_hook_recusa_e_filtra` **FALHOU** (`last == "O"`,
  `ctl->elem.text == "O"`). Reposto → verde.
- **M-Wb** (o `placeAt` ignora o `e.scroll`): `scroll_o_conteudo_3x_…`
  **FALHOU** (`lastR.y + lastR.h <= vpY + 200` — o último item
  inacessível; `dentro.valid` — o clip). Reposto → verde.
- **M-Wc** (o `playKbClaimedSlots` devolve 0 — a máscara vazia):
  `inputtext_o_teclado_nao_rouba_…` **FALHOU** (`(mask & 1u) == 1u` — o
  joystick roubava o dedo do teclado). Reposto → verde.
- **M-Wd (a mutação da SONDA de link)**: sem o `PlayWidgets.o` na lista
  ligada com `-Wl,--no-undefined`, o link rebenta nos 4 símbolos EXACTOS
  que o job do APK reportou (`playKbClaimedSlots`/`feedScrollDrag`/
  `drawInputFocus`/`inputTextSync`); com ele, LINK OK. A sonda apanha a
  classe do bug (a prova de que o gate novo serve).

## §4.2 A caça do CI (as voltas — tudo no commit único do fecho)

1. **A run 47253149553** (o 435dd5d): o c33_virtual falhou no LINK — o
   `PlayWidgets.cpp` faltava na lista PARTILHADA `GONI_CORE_SRCS` dos
   testes → fix `68f075d`.
2. **A run 47254091830** (o 8c455be): o core falhou nos pins
   `ctx_codemap_*` — o meu «PlayWidgets.{h,cpp}» e um caminho relativo
   `ui/PlayWidgets.cpp` no CODEMAP, fora da convenção da raiz → fix
   `f415100` (os pins verdes localmente; STATE 299/CODEMAP 399).
3. **A run 47256287544** (o f415100): o core + o c33_virtual VERDES; o
   **job do APK** (`assembleRelease`) falhou no LINK do NDK com `ld.lld:
   error: undefined symbol: vv::ui::playKbClaimedSlots/…` — a CAUSA RAIZ:
   o ficheiro entrou nas listas dos TESTES mas NÃO na do alvo `goni_vv`
   do CMakeLists **da app** (app/src/main/cpp/CMakeLists.txt). Dois pontos
   cegos: o `check_main.sh` é SÓ SINTAXE (`-fsyntax-only` — não liga) e o
   c33_virtual liga a lista dos TESTES, não a da app. A cura (UM commit):
   o `ui/PlayWidgets.{h,cpp}` na lista do `goni_vv` + a sonda
   **apk_link_probe.py** (scripts/ da sandbox — o molde para o gate da
   casa): compila as 133 fontes da lista no hospedeiro e LIGA com
   `-Wl,--no-undefined` (a MESMA bandeira do job do APK; os carve-outs
   documentados do check_main: AudioOutDevice + o glue do NDK via stub).
   A M-Wd acima prova que a sonda apanha a classe.

## §5 A validação (evidências reais)

- **Baseline da 1.2.6** (o estado de partida): test_core = 1399 OK + a
  falha AMBIENTAL R-039 (ENOSPC) + a flake conhecida do streaming
  (STATE.md §0/§7 — pré-existente).
- **Pós-mudança** (`GONI_SKIP=regress_streaming_paralelo`, build limpa,
  249 fontes): **1424 OK · 1 falha AMBIENTAL** (a R-039 ENOSPC da
  sandbox — a MESMA da baseline 1.2.5/1.2.6). Os 9 pins novos VERDES.
- **A flake do streaming** manifestou-se na run SEM skip (SIGSEGV na
  `regress_streaming_paralelo` — a corrida latente §4.1 do 0.11-T, a 2ª
  vez nesta sandbox; a 1.2.6 idem, §8): **o diff NÃO toca o caminho**
  (a lista §7 — zero ficheiros de streaming/SAF/GmeshV3Stream); o CI é
  o árbitro (o passo TSAN é continue-on-error por ela).
- Gates locais: **docs_lint · inspector_props (R-078: 101 campos) ·
  ui_vocab · glyph_source · hierarchy · scope_check · check_main.sh —
  TODOS VERDES** (2026-12-04). `STATE.md` 299 · `CODEMAP.md` 399 (`wc -l`).
- **O LINK da .so do APK agora é aferido localmente**: a sonda
  apk_link_probe (133 fontes + `-Wl,--no-undefined`, a M-Wd acima) —
  o ponto cego do `check_main.sh` de só-sintaxe fechado. O empacotamento
  Gradle/Kotlin continua do CI; o C33 físico não mediu nada daqui.

## §6 Limitações declaradas

- O teclado in-app é o do EDITOR (o buffer de 40 chars — um nome/jogo
  cabe; campos longos ficam para fase futura) e escreve SÓ os carateres
  da casa (`uiTextCharAllowed`: A-Z, 0-9, `_`, `-`, espaço).
- O InputText filho de ScrollVert não foca (§2); o placeholder do campo
  (texto-guia cinzento) ficou FORA do v1 — o campo vazio desenha o
  anel/caret ao focar, sem texto-guia.
- O scroll é de 1 dedo (o protocolo ScrollMath de sempre); o valor
  persiste no .goni gravado em Play (§2).
- A prop `texto` escreve só o InputText (os Label/Button são display —
  o erro é honesto).

## §7 Ficheiros mexidos

Produto: `ui/PlayWidgets.{h,cpp}` (NOVOS) · `components/Control.h` ·
`components/UiCanvas.{h,cpp}` · `ui/UiRuntime.cpp` ·
`ui/UiEditor.cpp` · `ui/EditorUi.cpp` · `core/SceneSerializer.cpp` ·
`voni/VoniEngineHost.cpp` · `platform/main.cpp` ·
`app/build.gradle` (vc 170/1.2.7). Testes: `tests/test_widgets127.cpp`
(NOVO) · `tests/test_joystick.cpp` · `tests/test_uieditor.cpp` (as 2
recalibrações da geometria do menu de 12) · `tests/CMakeLists.txt`.
Docs/meta: `STATE.md` (299) · `CHANGELOG.md` · `CODEMAP.md` (399) ·
`docs/adr/ADR-005-ui-audio.md` (o estado P1/P2 FEITO) ·
`IMPLEMENTATION_STATUS.md` · `BACKLOG.md` (o defeito da migração) ·
este relatório.

## §8 O que testar no C33 (a lista do dono)

1. **Criar o campo**: modo UI → «+» → **InputText** → em Play, TOCAR no
   campo → o teclado in-app abre (o mesmo do editor, sem rodar o
   telemóvel) e o campo ganha o anel âmbar + o caret a piscar.
2. **Escrever**: teclar «OLA» → o texto aparece AO VIVO no campo; OK
   fecha o teclado (o texto fica); X/tocar fora fecha.
3. **O joystick LIVRE**: com o teclado aberto, mover o JOYSTICK com o
   outro dedo → os controlos respondem (o dedo do teclado nunca o rouba);
   o jogo continua a correr por trás do teclado.
4. **O scroll**: «+» → **ScrollVert** → arrastar filhos para dentro
   («colocar em» o scroll) → em Play, arrastar DENTRO do scroll → o
   conteúdo rola com o polegar à direita; tocar num botão filho → a AÇÃO
   corre (o tap não é engolido pelo scroll).
5. **O script lê o campo**: um script com `View P Search.campo.texto`
   mostra o texto escrito (a prop `texto`).
