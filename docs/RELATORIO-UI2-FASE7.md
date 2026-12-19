# RELATÓRIO — ILLUSION UI 2.0 · FASE 7: INTERACÇÃO, INPUT ROUTING & COMPORTAMENTO DOS COMPONENTES

> Continuação directa da FASE 6 (aprovada e publicada: branch
> `ui2/phase-6-integracao`, commit final `2c5f7e9a9a2643dc2451e25b9ee9f75166f87e24`,
> CI verde no run `50389667971`). A FASE 7 AUDITA a camada de interacção
> dos 17 componentes e cura apenas o que a auditoria PROVA — sem redesign
> visual global (a ordem manda: fica para a fase própria), sem mexer no
> renderer 3D, na física, no gameplay ou no V.ONI, e sem alterar o
> núcleo das FASES 1–6 (o diff toca SÓ o hospedeiro `UIApp` da integração
> — o `UIComponents/UIRenderer/UILayoutEngine/UITransformEngine/...`
> ficam com ZERO linhas alteradas).

## §1 O estado inicial verificado (a recuperação obrigatória)

- **Repositório**: `https://github.com/criandojogodenovo-sketch/Illusion`
  (o URL do §2 da ordem; o do rodapé — `criandojodenovo-sketch` — NÃO
  existe, devolve 404 na API; prevalece o estado REAL do remoto, como a
  ordem manda — a MESMA lição do §1 do FASE-6-INTEGRACAO).
- **A branch de referência**: `ui2/phase-6-integracao` — o fetch devolveu
  a ponta `2c5f7e9a9a2643dc2451e25b9ee9f75166f87e24`, EXACTAMENTE o
  SHA de referência da ordem.
- **O CI da FASE 6**: o run `50389667971` (release) do `2c5f7e9` —
  **completed / success**; a história completa no §11 do
  docs/FASE-6-INTEGRACAO.md (o 1.º run do código ficou VERMELHO no LINK,
  a cura em 2 commits sem force push: `3c94e7b` + `2deb5cd`).
- **Sem trabalho local não publicado**: o clone estava em
  `ui2/phase-5-components` com 813 ficheiros «modificados» — todos
  RUIDO de permissões (old mode 100644 → 100755, zero inserções/deleções
  no `git diff --stat`); o `core.filemode false` silenciou-o e a branch
  `ui2/phase-7-interaction` nasceu da ponta REAL da FASE 6.
- **Leitura completa**: os RELATORIO-UI2-FASE1..5.md, o
  docs/FASE-6-INTEGRACAO.md, o CODEMAP.md (399 linhas, o teto do pin),
  o STATE.md (299 linhas, o teto do pin), o UIApp.h/.cpp (o hospedeiro
  integralmente — o feed/hit_test_/pointer_release_/build_document_),
  o UIComponents.h/.cpp (as peles dos 17), o UIRenderer.h/.cpp (o walk,
  o push_clip do Scroll, a matriz do frame), o InputState.h (os
  slots/edges/resetAll), o ImeQueue.h (a fila do IME), o main.cpp (os
  pontos de integração: `g_ui2.dock+feed` antes de TODOS os consumidores
  do toque, `feedTouchControls`, `updateCameraOrbit`, `feedGizmo`, o
  `viewportTapClearsSelection`) e os testes da família ui2 todos.

## §2 A AUDITORIA (o inquérito pedido pela ordem §3 — cada ponto)

A auditoria correu sobre o CÓDIGO da F6 (não sobre os relatórios: onde
o relatório dizia uma coisa e o código fazia outra, o CÓDIGO manda — o
caso mais grave é o §D1 abaixo, em que o RELATORIO-UI2 da FASE 6 §4
afirmava «a zona do joystick à esquerda segue o dedo» e o feed NUNCA o
escrevia).

| O ponto investigado | O veredicto |
|---|---|
| Hit-testing e precisão das áreas clicáveis | CORRECTO nas zonas interativas (o picking da F3: `try_global_to_local` + o teste no espaço do CONTEÚDO; o joystick pelo círculo inscrito; o composto pelas zonas da pele) — MAS ignorava o clip do scroll (§D6) |
| Propagação de eventos na hierarquia | INEXISTENTE por desenho: o modelo é DIRECTO (o alvo recebe; sem bubbling) — o MESMO modelo do hitTestUiTree antigo; documentado como arquitectura, não defeito |
| Prioridade entre componentes sobrepostos | CORRECTA: a descida pré-ordem INVERSA dá o ÚLTIMO filho = o de CIMA; a prova viva no teste 7 da F6 (o artigo sob a linha) |
| Captura e libertação de pointer | O modelo CAPTURA-NO-NASCIMENTO (o slot segue o alvo até ao release, onde quer que o dedo esteja) — o MESMO contrato do touchBegin/ownsSlot/touchEnd da casa; CORRECTO, com um defeito na máscara (§D2) |
| Press, release, cancel | CORRECTOS: press (estado visual + track), release-inside (dispara/foca/mola), release-outside (não dispara), cancel sem release (o 4.º ramo do feed: TERM/PAUSE a meio) — afervado nos testes 10/13 |
| Hover | NÃO EXISTE e não pode existir no touch do InputState (a casa não tem eventos de hover) — limitação documentada |
| Interacções simultâneas | CORRECTAS: 8 slots independentes, dois gestos ao mesmo frame afervado (teste 11) — MAS a máscara durante o arrasto (§D2) interferia com o PINCH da câmara |
| Scroll e clipping | O scroll CORRECTO (pan incremental no MESMO frame, clip exacto do walk da F5) — MAS o hit-test não respeitava o clip (§D6) |
| Slider e Toggle | CORRECTOS sob transformação IDENTIDADE; o cálculo da fracção em coords do DOCUMENTO quebrava sob rotação/escala (§D4) |
| Focus e TextInput | FUNCIONAL (foco/blur/IME/DEL/Enter) — MAS o estado visual do foco chegava uma interacção tarde (§D3) |
| Integração com IME Android | CORRECTA: a fila `vv::ime` da casa (o mecanismo do editor de script), append UTF-8 com truncamento honesto, DEL apaga o code point interos |
| Compatibilidade com resoluções | CORRECTA: o feed converte físico→lógico pelo resolvedor da F2; a prova nova no teste 8 (a mesma fracção lógica a 720p e a 4:3) |
| Interferência com gizmos/viewport 3D | A máscara do claim no NASCIMENTO funciona (o `jaReclamado` do feedGizmo — o teste 12 da F6); a interferência REAL estava no PINCH do orbit (§D2) |
| Ciclo de vida INIT/TERM/reinicialização | CORRECTO: term() devolve a sessão LIMPA (o teste 14 da F6); o cancel de gestos no meio agora afervado (teste 10) |

### Os DEFEITOS PROVADOS (só estes foram corrigidos — mais um endurecimento)

- **§D1 — O JOYSTICK DO COMPOSTO NÃO SEGUIA O DEDO**: a pele da F5
  desenha o knob do TouchControls por `knob_x/knob_y` (UIComponents.cpp
  835-851), mas o `switch` do move do feed NÃO tinha `TouchControls` —
  o press na zona escurecia o composto, o knob FICAVA MORTO no centro e o
  release não fazia nada. O relatório da F6 dizia que seguia: o código é
  a verdade — PROVADO pela MUTAÇÃO B (ver §6).
- **§D2 — A MÁSCARA DE CLAIM NASCIA SÓ NO PRESS**: o feedTouchControls da
  casa reclama o slot em TODOS os frames do gesto (`ownsSlot ⇒ claimed`);
  o UIApp só no press. O `updateCameraOrbit` conta os dedos NÃO reclamados
  POR FRAME (`in.down && !(claimedMask & bit)`): com um dedo a orbitar +
  o dedo do UI2 a arrastar o slider, o orbit via DOIS dedos livres e
  disparava o PINCH — a câmara ZOOMAVA e PANSAVA por baixo do painel
  (PROVADO ao vivo: dist 6.000 → 5.147, target → (0.104,−0.563,0.364) na
  mutação A).
- **§D3 — O ESTADO VISUAL DO FOCO CHEGAVA TARDE**: o pointer_release_
  avaliava a pintura (`focused_ == uid ? Active : Normal`) ANTES de o
  switch conceder o foco — o 1.º toque focava o campo mas pintava-o
  Normal; o realce só aparecia na 2.ª interacção.
- **§D4 — OS GESTOS CORRIAM NO ESPAÇO DO DOCUMENTO**: a fracção do
  slider (`(pl.x − r->pos.x)/w`), o knob do joystick, o dy do pan do
  scroll, a linha do menu e as zonas dos botões do composto — tudo em
  coords do DOCUMENTO contra rects do documento: correcto com
  transformação identidade (o caso do documento dos 17), QUEBRADO com o
  nó rodado/escalado (o hit-test usa o espaço LOCAL da F3, o gesto não —
  a inconsistência latente).
- **§D5 — O MENU DISPARAVA ACÇÃO FANTASMA**: o release DENTRO do rect mas
  ALÉM da última linha (o espaço livre de um menu curto) disparava a
  acção SEM mudar o value — endurecido para disparar SÓ em linha real.
  No documento dos 17 a geometria não alcança o ramo (menu de 3 linhas
  enche o rect de 96) — o endurecimento fica afervado pela aritmética,
  sem teste dedicado possível (documentado com honestidade).
- **§D6 — O HIT-TEST IGNORAVA O CLIP DO SCROLL**: um filho clipado FORA
  da janela do scroll recebia toques na área onde estava INVISÍVEL — a
  F6 documentava «o z resolve» (§9.6 do relatório dela), o que só é
  verdade QUANDO outra camada cobre; sem cobertura, o fantasma ganhava o
  toque e DISPARAVA acção no escuro (PROVADO na mutação C: acção fantasma
  1 → 2 e o value do menu mudado por um toque invisível).
- **(micro) §D7 — o ramo do cancel criava pintura fantasma**: o 4.º ramo
  do feed escrevia a pintura DEFAULT quando o alvo não tinha registo —
  corrigido para só repor o que existe.

### O que a auditoria NÃO tocou (a distinção exigida)

O pan do scroll, o release-inside/outside, o z-order, o IME, o ciclo de
vida, a resolução e o claim-no-nascimento estão CORRECTOS na F6 — a
auditoria DISTINGUIU funcionalidade existente (manteve), limitação
(documentou) e defeito provado (curou). Nada foi «reparado» por achismo.

## §3 As decisões arquitecturais (porquê assim)

1. **A cura vive TODA no hospedeiro UIApp** — o ÚNICO ficheiro da camada
   de integração: nenhuma linha do núcleo F1–F6 mudou (UIComponents,
   UIRenderer, engines, tabelas — ZERO no diff delas). As FASES 1–5
   ficam INTACTAS por construção; o contrato da F6 (init/feed/draw/term)
   segue o MESMO.
2. **O claim persistente copia o PADRÃO DA CASA** (`ownsSlot ⇒ reclama`,
   do feedTouchControls) — nenhum sistema paralelo inventado: a máscara
   passa a ser emitida por frame do gesto, o que os consumidores
   (`updateCameraOrbit` em primeiro lugar) JÁ esperam.
3. **O gesto no espaço LOCAL usa o PICKING da FASE 3** —
   `try_global_to_local` (a MESMA consulta O(1) do hit-test) por move;
   com transformação identidade devolve EXACTAMENTE o caminho da F6 (o
   degradar honesto: se a matriz for singular, o ponto lógico vinga —
   nunca um valor inventado).
4. **O clip do hit-test replica o push_clip do walk** — o MESMO rect-base
   do contentor que recorta (UIRenderer.cpp 591-594): o toque segue o que
   se VÊ, na MESMA geometria que desenha; sem segunda definição de clip.
5. **Sem hover, sem bubbling** — o InputState da casa não tem eventos de
   hover e o modelo directo é o das duas UIs (a antiga e a nova);
   documentar > inventar API.
6. **Sem sentinela R-NNN nova**: os pins da F7 são os casos
   `ui2_f7_*` (13 de comportamento + 1 de desempenho) na suíte — com as
   MUTAÇÕES coladas no §6 (quebrar → vermelho → repor → verde), o padrão
   da casa para as regressões de fase (o R-NNN fica para regressões
   estruturais do MOTOR; nada aqui é estrutural — o UIApp não é core).

## §4 A implementação (os ficheiros)

**MODIFICADOS (2 — o hospedeiro + a lista de testes):**
```
app/src/main/cpp/ui2/UIApp.h     (+10 linhas: o gancho setTransformForTest,
                                  o Track com a zona do joystick (joy), a
                                  âncora no espaço LOCAL, os helpers
                                  joy_zona_/joy_atualiza_)
app/src/main/cpp/ui2/UIApp.cpp   (o feed/pointer_release_/hit_test_ curados:
                                  +166/−64 linhas líquidas — os seis defeitos)
tests/CMakeLists.txt             (a fonte nova nos DOIS blocos — test_core +
                                  GONI_CORE_SRCS do c33_virtual: a regra
                                  da casa desde a cura do buraco da F6)
```

**CRIADOS (2):**
```
tests/test_ui2_interaction.cpp   (~920 linhas, 14 casos — os pins da F7)
docs/RELATORIO-UI2-FASE7.md      (este relatório)
docs/RELATORIO-LOC-FASE7.md      (a auditoria LOC pedida — §8)
```

O que MUDOU no feed (a síntese por defeito):
- **§D2**: o ramo do move ganha `mask |= (1u << slot)` — o slot segue
  reclamado do press ao último move; o release devolve o slot (o
  largado: `lastClaim == 0` no teste 1).
- **§D1**: o press classifica a zona do composto (`joy_zona_`, a MESMA
  geometria da pele: círculo joyR = h·0.45 a 22%×50%); o move ganha o
  `case TouchControls` — o knob segue (`joy_atualiza_`); o release da
  zona mola ao centro; a zona NÃO dispara acção de botão.
- **§D4**: o press converte a âncora ao espaço LOCAL do alvo; o move
  converte o toque corrente (`lc`); a fracção do slider é `lc.x/w`, o
  knob do joystick `(lc − centro)/alcance`, o pan do scroll
  `t.panBase + (t.start.y − lc.y)`, a linha do menu `lc.y/rowH` e as
  zonas dos botões do composto — TUDO em local; a identidade devolve o
  caminho F6 exacto (afervado: os 14 casos da F6 verdes SEM alteração).
- **§D3**: o foco/blur do TextInput trata-se ANTES da pintura — o
  Active chega no MESMO release que concede o foco.
- **§D5**: o menu dispara só em linha real (`0 <= linha < total`).
- **§D6**: o hit_test_ bloqueia a descida aos filhos de um contentor que
  recorta quando o ponto está FORA do rect-base dele (o MESMO do
  push_clip).
- **§D7**: o cancel só repõe pintura existente.
- O knob segue o dedo DESDE o press (o standalone e o composto —
  o gesto nasce onde o dedo nasce).

## §5 O comportamento dos 17 DEPOIS da FASE 7 (a tabela da ordem)

| Grupo | O estado na app (afervado) |
|---|---|
| Painel/vidro/Cartão/Coluna/Linha/Texto/Imagem/Artigo | SEM MUDANÇA de comportamento interactivo (superfícies que reclamam o seu rect) — a cura do clip (§D6) vale para os filhos do scroll; o hit-test dos contentores segue exacto |
| Botão | press → Pressed (o fill ×0.78), release dentro dispara/conta, release fora NÃO dispara (teste 13), o estado volta ao Normal |
| Slider | o ARRASTO em espaço LOCAL — correcto sob rotação/escala (teste 7: o slider rodado 90° segue o eixo VERTICAL do documento = o HORIZONTAL do conteúdo; o eixo cruzado NÃO mexe o valor); conduz a barra de vida; resolução-independente (teste 8: a mesma fracção lógica dá o mesmo valor a 720p e a 1600×1200) |
| Toggle | o toque VIRA (sem mudança — o caminho F6 segue exacto) |
| Campo de texto | o foco + o Active no 1.º toque (teste 5), o blur + IME-esconde ao largar fora (teste 6), o IME escreve/apaga/Enter fecha (o caminho da F6) |
| Scroll | o pan incremental no MESMO frame (F6); NOVO: os filhos clipados fora da janela já NÃO recebem toques (teste 9 — o toque no menu invisível não dispara nada) |
| Barra de vida | segue o slider (a ligação real — sem mudança) |
| Menu | a linha escolhida vai ao `value`; NOVO: o release no vazio do rect não dispara acção fantasma (§D5) |
| Joystick | o knob segue DESDE o press (teste 4), mola ao largar, mola no cancel sem release (teste 10) |
| Controlos de toque | os botões A/B disparam pelo RELEASE dentro da zona (o dedo pode escorregar); NOVO: a zona do joystick do composto SEGUE o dedo ao press e ao arrasto e mola ao largar SEM disparar (teste 3 — o defeito §D1 curado) |
| A máscara de claims | o slot reclamado AGORA persiste do press ao último move (testes 1/2/11) — o PINCH da câmara morreu com o slider na mão (teste 2: dist/target IMUTÁVEIS durante o arrasto do UI2) |

## §6 Os testes (executados, não afirmados)

`tests/test_ui2_interaction.cpp` — 14 casos pelo caminho REAL (o
`#include platform/main.cpp` do padrão wiring087: o frame() REAL, o
InputState REAL injectado, o feed do hospedeiro REAL):

1. **mascara_persiste_no_arrasto** — o claim em TODOS os frames do gesto.
2. **arrasto_ui2_nao_pincha_a_camara** — o dedo 0 orbita LIVRE + o dedo 1
   arrasta o slider: a distância e o target da câmara NÃO MUDAM, o yaw
   seguiu mexendo (a pre-condição), o slot 1 reclamado, o slider respondeu.
3. **touchcontrols_joystick_segue** — o knob do composto ao press (+15 →
   0.65), ao arrasto (+21 → 0.91), a mola ao largar, NENHUMA acção disparada.
4. **joystick_knob_no_press** — o knob standalone a 0.50 logo no press.
5. **textinput_foco_no_primeiro_toque** — foco + Active + IME no 1.º gesto.
6. **textinput_blur_ao_largar_fora** — press dentro, release longe: blur +
   IME esconde + Normal.
7. **slider_transformado** — 90°: o arrasto vertical (doc) muda o valor
   pela matemática LOCAL; o eixo cruzado NÃO mexe.
8. **interaccao_independente_da_resolucao** — 720p vs 1600×1200 (a
   escala 1.25 REAL pelo APP_CMD_WINDOW_RESIZED): valores IGUAIS.
9. **scroll_clip_bloqueia_o_filho_invisivel** — o centro do menu clipado
   fora da janela: NENHUMA acção, o value intacto.
10. **gesto_cancelado_sem_release** — o resetAll (PAUSE/TERM a meio):
    knob mola, pintura Normal, claim 0, nada dispara.
11. **dois_gestos_simultaneos** — slider (slot 0) + joystick (slot 1) no
    MESMO frame: ambos respondem, o claim == 0b11.
12. **fora_do_painel_nao_reclama** — nasce fora, atravessa o painel: 0 claims.
13. **release_fora_nao_dispara** — o botão escorregado: 0 toques, Normal.
14. **desempenho_do_feed** — a medição (§7 abaixo).

**As MUTAÇÕES coladas (quebrar → vermelho → repor → verde — o padrão da casa):**
- **MUTAÇÃO A** (o `mask |=` do move removido): os testes 1 e 2 VERMELHOS
  — «o claim caiu no arrasto (frame 1, claim=0)» e «a camara pinchou
  durante o arrasto do UI2 (dist 6.000 -> 5.147)» + «pansiu (target
  (0.104,-0.563,0.364))» — O DEFEITO REAL ao vivo; repor → verde.
- **MUTAÇÃO B** (o `case TouchControls` do move removido): o teste 3
  VERMELHO — «o knob do composto nao seguiu o arrasto (knob_x=0.652)»;
  repor → verde.
- **MUTAÇÃO C** (o clip do hit-test removido): o teste 9 VERMELHO — «o
  filho clipado disparou uma accao fantasma (1 -> 2)» + «mudou o value
  do menu (1.0)»; repor → verde.
- **MUTAÇÃO D** (o foco devolvido a tratar-se DEPOIS da pintura — a ordem
  F6): os testes 5 e 6 VERMELHOS — «o foco nao acendeu no 1.o toque
  (state=0)» / «o campo nao perdeu o foco ao largar fora»; repor → verde.

| Prova | Resultado |
|-------|-----------|
| `test_ui2_interaction.cpp` (14 casos) | **14/14 OK** |
| A família ui2 INTEIRA (140 da F1–F5 + 14 da F6 + 14 da F7) | **168/168 OK** |
| A família ui2 sob `-fsanitize=address,undefined` + `detect_leaks=1` | **168/168 OK — 0 erros/0 fugas/0 UB** |
| `test_core` completo (GONI_SKIP=regress_streaming_paralelo,sentinela_r039 — os 2 pesados documentados da sandbox) | **1 474 casos, 0 FALHAS** (1 460 da F6 + 14 novos) |
| `python3 scripts/build_tests.py` (254 fontes) | **compila** |
| `sh scripts/check_main.sh` | **VERDE (exit 0)** |
| `sh scripts/link_parity.sh` | **LINK PARITY OK (136 TUs — nenhum TU novo no APK: só o teste e o hospedeiro EXISTENTE mudaram)** |
| Gates Python: docs_lint(+state), ui_vocab, theme_hex, hierarchy, gizmo, jni_parity, projects_ui, overlay_layout, reload, glyph_source, release_identity, scope_check | **TODOS VERDES** |
| glslang_check | **NÃO VERIFICADO na sandbox** (a ferramenta não existe aqui; NENHUM shader tocado — o CI valida) |

## §7 As métricas de desempenho (medições executadas)

O CAMINHO DE INPUT da F7 (a suíte g++ -O1, sandbox x86_64 — a ORDEM DE
GRANDEZA, não a promessa de FPS; a MÉDIA de 2 000 passagens,
steady_clock, o caso 14 imprime os números):

| O estado do feed | µs/frame |
|---|---|
| parado (o atalho da F2 — zero toques) | **0.36 µs** |
| com UM gesto em move (o slider: a conversão LOCAL por move + o claim) | **0.52 µs** |
| com DOIS gestos simultâneos em move (slider + joystick) | **0.61 µs** |

Contra o orçamento de 16 667 µs do 60 fps: o feed COM UM GESTO fica a
**~0.003% do frame** — na MESMA ordem dos 3.4–3.9 µs (feed+draw+submit
completos) que a FASE 6 mediu: o custo novo da F7 é a conversão
`try_global_to_local` por move (~20 ns — a consulta O(1) da F3 que o
hit-test JÁ fazia por press) e o `mask |=` (nulo). Sob ASan/UBSan os
valores sobem ~10× (a instrumentação de sempre — os tetos do caso 14
valem para ambas as builds). Zero alocação nova no caminho por frame.

## §8 A auditoria LOC (docs/RELATORIO-LOC-FASE7.md)

Executada com **cloc v2.13** (o script Perl oficial, a alternativa
documentada — a sandbox não tem o pacote) sobre a versão EXACTA do
`2c5f7e9` (materializada por `git archive`): **697 ficheiros de código
· 237 102 linhas de código · 50 577 comentários · 25 764 vazias** — com
as decomposições pedidas (C++ 260 .cpp/146 604 + 207 .h/38 072 + C 1
ficheiro vendor; Kotlin 15/5 689 SEPARADO de Java 7/1 880; Python 27/
3 125; a documentação 35 637 à parte; os terceiros do vendor 32 384
IDENTIFICADOS; os gerados 1 241 linhas separados; V.ONI sem ficheiros
.voni na árvore — o registo honesto) e a verificação de que a soma das
buckets fecha o total AO NÚMERO. NÃO existe contagem anterior no repo —
esta é a primeira linha de base formal (a comparação fica para a
próxima). O detalhe INTEIRO no docs/RELATORIO-LOC-FASE7.md.

## §9 As limitações restantes (honestas)

1. **Sem build Android na sandbox** (sem SDK/NDK): a prova é a suíte +
   a paridade (136 TUs) + o c33_virtual manual; o APK ARM64 é o CI (a
   F7 não compila NENHUM TU novo na app — só o UIApp.cpp EXISTENTE mudou
   e já compilava ARM64 na F6; o risco residual é o MESMO padrão das
   fases anteriores).
2. **§D5 sem teste dedicado**: a geometria do documento dos 17 (menu de
   3 linhas num rect de 96 com rowH ≈ 37 da fonte do fixture) NÃO alcança
   o ramo do «release no vazio» — o endurecimento é correcto por
   aritmética e fica coberto na próxima fase que montar um menu curto.
3. **Hover NÃO existe** (touch-only no InputState da casa; nenhuma das
   duas UIs o tem) — fica para um hipotético futuro de rato/teclado.
4. **Sem propagação/bubbling de eventos** — o modelo directo por alvo
   (o MESMO da UI antiga); se o editor futuro pedir, é fase nova.
5. **O clip do scroll no hit-test usa o rect-base (axis-aligned, doc)** —
   a MESMA aproximação 0.8.6 do walk/push_clip (um scroll RODADO recorta
   aproximado): o hit segue EXACTAMENTE o que o desenho recorta — a
   coerência foi escolhida sobre a perfeição.
6. **O scroll sem inércia** (o drag pan directo — a F6 documentou; a
   física do fling é âmbito futuro).
7. **A selecção do menu sem realce visual por linha e o caret do
   TextInput** — as limitações da pele da F5 seguem (a fase do editor).
8. **O IME pode tapar o painel** acodado (a F6 §9.5 documentou a
   geografia de transição do Play; o bottomInset da fila da casa está
   disponível para a fase do layout do jogo decidir consumi-lo).
9. **glslang_check não corre na sandbox** (nenhum shader tocado — o CI
   valida essa camada).
10. **As métricas são do sandbox x86_64** (não do Realme C33) — a ordem
    de grandeza no alvo modesto, como as FASES 2–6 registraram.

## §10 As FASES 1–6 continuam intactas

- Os ficheiros `ui2/` das FASES 1–5: **ZERO no diff** (UID/UIComponent/
  UIHierarchy/UIDocument/UIViewport/UILayoutEngine/UITransformEngine/
  UIAsset/UIRenderer/UIComponents — intocados); o UIApp.h/.cpp da F6 é o
  ÚNICO ficheiro da camada ui2 alterado, com o contrato público
  EXACTO (init/feed/draw/dock/resize/term — nenhum chamador do main.cpp
  mudou: o diff do main.cpp é ZERO).
- Os 140 casos da F1–F5 e os 14 da F6 correm VERDES sem uma linha dos
  seus ficheiros de teste alterada (a suíte completa 1 474/0).
- O sistema antigo (UiContext/UiRuntime/TouchControls/Compose/V.ONI): o
  diff é ZERO — o `feedGizmo`, o orbit, o lookTrack, o tap-de-selecção
  seguem a consumir a MESMA máscara que sempre consumiram.

## §11 Publicação (branch, commits, CI — o veredicto REAL colado)

- **Branch**: `ui2/phase-7-interaction` (criada a partir do `2c5f7e9a` da
  `ui2/phase-6-integracao`; SEM merge para `main`, SEM force push).
- **O commit de código**:
  `30b469da07c37bc3271bb0b85374749e3f4163bf` — confirmado no GitHub: o
  `git ls-remote` devolve EXACTAMENTE este SHA em
  `refs/heads/ui2/phase-7-interaction`, e os 4 ficheiros do diff estão
  presentes no commit remoto (UIApp.h, UIApp.cpp, tests/CMakeLists.txt,
  test_ui2_interaction.cpp — a API devolve 200 a cada um).
- **O CI do commit de código — o run REAL `50405047628`**:
  **completed / success**, com os jobs:
  - `Testes do core (Linux)`: **success** — a suíte com os 14 casos
    `ui2_f7_*` a correr DE VERDADE no job (o log do run mostra
    `ui2_f7_mascara_persiste_no_arrasto OK`, o `arrasto_ui2_nao_pincha_a_
    camara OK`, … e o «0 teste(s) com falha» ao fim; o teste do
    desempenho imprime os µs ao vivo no log);
  - `C33 virtual (dispositivo + sentinelas + gates)`: **success**;
  - `APK release arm64 (assinado via secrets)`: **success** — o
    UIApp.cpp ALTERADO compila no braço do device (a 2.ª compilação
    ARM64 do hospedeiro);
  - `verify-entry-symbols`: **success**;
  - `init-keystore`: skipped (o comportamento documentado da casa).
- **O commit de documentação** (este relatório + o
  RELATORIO-LOC-FASE7.md + o CODEMAP.md + o STATE.md — os índices dentro
  dos tetos das pins: STATE 297 < 300 · CODEMAP 396 < 400) dispara o SEU
  run, que também tem de terminar verde (o fecho da publicação da casa —
  o MESMO padrão do §11 da FASE 6: o veredicto do run de código é o
  colado AQUI; o run do próprio commit de docs é o selo final, vigiado
  até verde antes do relatório ao dono).
- **A confirmação da publicação**: o `git ls-remote` devolve o SHA final
  em `refs/heads/ui2/phase-7-interaction`; os ficheiros do diff presentes
  no commit remoto.

**O estado final da FASE 7**: a auditoria provou 6 defeitos na camada de
interacção do hospedeiro da FASE 6 e todos foram curados NO UIApp (o
núcleo F1–5 e o main.cpp com ZERO linhas no diff), com 14 pins
determinísticos pelo caminho REAL, 4 mutações coladas vermelho→verde, a
suíte completa a 1 474 casos sem FALHAS, o ASan/UBSan limpo, a auditoria
LOC entregue e o CI verde no braço do device. A FASE 7 está CONCLUÍDA.
