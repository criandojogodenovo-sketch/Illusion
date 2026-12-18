# RELATÓRIO — ILLUSION UI 2.0 · FASE 5: COMPONENTES VISUAIS

> Continuação directa da FASE 4 (aprovada e publicada: branch
> `ui2/phase-4-renderer`, commit final `d1d2d31b666634cac67d849a685caf2897186e99`,
> CI verde no run `50289555324`). Os 17 componentes visuais vivem em
> `app/src/main/cpp/ui2/UIComponents.h/.cpp` ao lado do núcleo, do motor de
> layout, do motor de transformações e do renderer — consumidos pelo
> UIRenderer de FASE 4 na MESMA passagem de documento (a ÚNICA árvore do
> UIDocument, as tabelas laterais por UID, as primitivas públicas do
> emissor). NÃO há segunda árvore, NÃO há segundo renderer, NÃO há segundo
> sistema de assets, NÃO há uma chamada GL nos componentes (o GL vive no
> `render/`, intacto). O renderer antigo, o UiContext/UiRuntime, o editor
> Compose, os gizmos e a renderização 3D seguem INTOCADOS (a §8 da ordem
> manda: o redesign da interface principal NÃO é desta fase).

## §1 Arquitectura implementada

Dois TU novos no `ui2/` (namespace `vv::ui2`), mais o ficheiro de testes:

- **UIComponents.h/.cpp** — os 17 COMPONENTES: o enum `ComponentKind`
  (com os nomes canónicos da paleta auditada), o `ComponentStyle` (o
  estado visual por componente — texto/valor/imagem/knob/opacidade), a
  tabela lateral `UIComponentStyles` (o MESMO padrão estrutural de
  F2/F3/F4: valores por identidade, NÃO uma segunda árvore; `find_style`/
  `set_style`/`forget`/`sweep_orphans` com contadores honestos), os
  DEFAULTS por tipo (os números da auditoria §2.6: o `defaultSize` de
  sempre, o `elementDefaultText`, os raios de nascimento 8/6, o
  «nascimento centrado» com âncora ao centro do pai), a CRIAÇÃO
  `add_component` (UMA operação liga a fábrica F1 + o estilo F2 + a
  pintura F4 + o estado F5 — a recusa honesta com pai inválido devolve
  UID nulo com o `last_error()` do documento) e a PELE `draw_component`
  (o desenho por tipo, EMITIDO pelas primitivas PÚBLICAS do UIRenderer —
  fill/frame/rounded/text/image/clip: as fórmulas do `drawElement` da
  casa, na unidade lógica k=1).
- **tests/test_ui2_components.cpp** — 27 casos com números calculados à
  mão (a lista obrigatória da ordem inteira + reforços).
- **UIRenderer.h/.cpp (modificados — a integração mandada pela ordem)**:
  o renderer ganhou a ligação `set_component_styles(const
  UIComponentStyles*)` (a vida é do chamador, como a UIAsset) e o `walk`
  consome-a: o nó COM ComponentStyle emite a PELE do SEU tipo (a pele do
  tipo + a pintura registada ou o default do tipo), o Scroll EMPURRA
  CLIP para os filhos (abre/fecha no próprio walk — a pilha da casa), e
  a matriz da FASE 3 entra CORRIGIDA (§3). SEM tabela ligada o
  comportamento é o da FASE 4 EXACTAMENTE — os 22 casos da F4 correm
  verdes sem uma linha alterada dos seus ficheiros de teste.

O FLUXO contratado (a integração da ordem, respeitada ao dente):

```
draw_document(doc, layout, trans):
  layout.layout_if_dirty(doc)      // a FASE 2 PRIMEIRO (a geometria-base)
  trans.update_if_dirty(doc, layout)  // a FASE 3 DEPOIS (as globais O(1))
  pré-ordem na árvore VIVA (a ordem dos filhos = z-order da FASE 1):
    rect = layout.find_rect(uid)           // SÓ LÊ
    mat  = trans.find_global_matrix(uid)  // SÓ LÊ (a cache O(1))
    pele = components.find_style(uid)      // a tabela lateral (o padrão F2/F3/F4)
    pintura = paints.find(uid) ou o default do tipo (a tabela da F4)
    set_transform(mat·T(−rect.pos))       // §3 — a correção da dupla translação
    draw_component(pele, pintura, rect)   // a emissão visual por tipo
    se Scroll: push_clip(rect) … filhos … pop_clip()
  submit(renderer)                 // a FASE 4 — o Renderer EXISTENTE
```

## §2 A LISTA DOS 17 (a identificação exigida pela ordem — a derivada documentada)

A ordem manda «identificar a lista exacta dos 17 componentes previstos».
A fonte disponível no repositório é a AUDITORIA-UIJOGO (a FASE 0 da
campanha, o commit `452ed8c` da linha 1.3.x — o insumo directo do
briefing da UI 2.0). O §6.5.8 da auditoria formula a lista como
«os 16 tipos da paleta + o joystick»; a paleta publicada
(`UiWorkspace.kt`, v1.3.8) tem 16 ENTRADAS — 15 tipos distintos (Botão,
Texto, Imagem, Painel, Painel de vidro, Coluna, Linha, Menu, Cartão,
Artigo, Campo de texto, Scroll, Slider, Toggle, Barra de vida) + o
Joystick — e a auditoria conta o joystick À PARTE no composto TouchControls
(a §2 do doc da auditoria: o Joystick desenha pelo `drawTouchControlsAt`,
o bloco de input com base+knob+2 botões). A leitura que fecha os 17 SEM
inventar nada (cada componente mapeia a um tipo REAL do sistema antigo):

| # | Componente | O tipo antigo (a paleta auditada) |
|---|------------|------------------------------------|
| 1 | Panel | Painel (fill + moldura 1px, textura opcional) |
| 2 | GlassPanel | Painel de vidro (a entrada própria da paleta — o vidro é o ALFA) |
| 3 | Label | Texto (só texto; fundo opcional por alfa) |
| 4 | Button | Botão (fill + moldura 2px + estados; o Down acende a brasa) |
| 5 | Image | Imagem (o contain da F4; sem ref: o placeholder) |
| 6 | Column | Coluna (VBox — o contentor da F2) |
| 7 | Row | Linha (HBox — o contentor da F2) |
| 8 | Menu | Menu (as linhas do texto, fundo opcional por linha) |
| 9 | Card | Cartão (título no topo + separador) |
| 10 | Article | Artigo (o wrap guloso por palavras) |
| 11 | TextInput | Campo de texto (o valor no text) |
| 12 | Scroll | Scroll (o clip dos filhos + o thumb) |
| 13 | Slider | Slider (o trilho brasa/borda + o knob h/2) |
| 14 | Toggle | Toggle (a metade ON/OFF + o knob h−8) |
| 15 | HealthBar | Barra de vida (o fill (w−4)·frac na brasa) |
| 16 | Joystick | Joystick (a base 2·joyR + o ponto + o knob 44 quadrado) |
| 17 | TouchControls | O COMPOSTO do jogo (joystick + os 2 botões de acção) |

**A inconsistência da auditoria, documentada (a ordem §9 manda):** o
§6.5.1 do doc 6 da auditoria diz «15 kinds + joystick» e o §6.5.8 diz
«os 16 tipos da paleta + o joystick» — a própria auditoria oscila entre
15 e 16 no mesmo insumo (a paleta tem 16 ENTRADAS com 15 tipos distintos
porque o Painel de vidro partilha o kind do Painel). A lista acima fixa
os 17 pelo VOCABULÁRIO PUBLICADO (a paleta + o composto TouchControls do
jogo), sem nenhum tipo inventado: os 15 kinds do registo + o Painel de
vidro como entrada própria + o bloco TouchControls. A delimitação foi
investigada antes de avançar (a paleta lida no `452ed8c`, o enum
`Control::Kind` contado no ficheiro, o `drawTouchControlsAt` lido) — o
resultado é a única composição que fecha 17 com cobertura total do
vocabulário antigo.

## §3 A INCONSISTÊNCIA DA FASE 4 ENCONTRADA E CURADA (a ordem §9)

A escrever os testes de componentes aninhados, a FASE 5 EXPÔS um defeito
LATENTE da FASE 4: o `walk` da FASE 4 aplicava a matriz global da FASE 3
ao rect ABSOLUTO do nó — mas a matriz da FASE 3 mapeia o CONTEÚDO
(0..w × 0..h) ao espaço do documento (a fórmula `M_local =
T(l+pv+pos)·R·S·T(−pv)` compõe-se do conteúdo para o espaço do pai).
Aplicar M ao rect já absoluto DUPLICA a translação do nó (M·rect.pos +
M·conteúdo): um filho posicionado a (0,170) com a identidade desenhava-se
a (0,340) — a prova colada do teste novo (o filho do Scroll a y=170
emitia a y=340 antes da cura).

**Porque os 22 testes da FASE 4 passavam limpos:** as árvores de teste
da F4 tinham TODOS os nós ancorados à origem (0,0) do conteúdo do pai
(raiz 1280×720 a (0,0), filhos Fixed sem offsets) — o l acumulado era
(0,0), a matriz era T(0) e a dupla translação era INVISÍVEL. Os casos de
transformação da F4 verificavam a matriz contra o `try_transformed_quad`
com o rect do conteúdo a coincidir numericamente com o absoluto — o mesmo
mascaramento. O defeito só aparece com nós posicionados fora da origem
com transformações em cache — EXACTAMENTE o caso dos componentes
aninhados da FASE 5 (o filho do Scroll, o TouchControls posicionado).

**A CURA (uma linha de composição no walk):** a matriz EFECTIVA da
emissão é `M·T(−rect.pos)` — a primitiva recebe o rect no espaço do
documento (o clip/culling da F4 operam nesse espaço, como sempre) e a
composição faz os 4 cantos saírem EXACTAMENTE `M·(cantos do conteúdo)`
== o `try_transformed_quad` da FASE 3. A fórmula está comentada no sítio
(com a história) e os testes novos afervam-na: o botão rodado 90° emite
os cantos EXACTOS contra a própria F3 (o caso `ui2_component_transformacoes`),
o filho do Scroll posicionado clipa no SÍTIO CERTO (o caso do clipping).
Os 22 casos da FASE 4 continuam verdes SEM ALTERAÇÃO (a sua condição de
nós à origem é insensível à composição — T(0) é a identidade); a FASE 4
não mentiu nos seus testes — o defeito estava FORA do que eles mediam, e
fica curado e documentado aqui.

## §4 Ficheiros criados (3)

```
app/src/main/cpp/ui2/UIComponents.h   (216 linhas — os 17 + a tabela + as peles)
app/src/main/cpp/ui2/UIComponents.cpp (869 linhas — defaults + tabela + as peles)
tests/test_ui2_components.cpp          (1 476 linhas, 27 casos)
docs/RELATORIO-UI2-FASE5.md            (este relatório)
```

Ficheiros eliminados: NENHUM.

## §5 Ficheiros modificados (4 — os pontos de integração)

- `app/src/main/cpp/ui2/UIRenderer.h` — a ligação da tabela de componentes
  (`set_component_styles`/`component_styles`, o apontador de observação
  ao lado do `UIAsset*`) + o comentário da passagem (o contrato da F5).
- `app/src/main/cpp/ui2/UIRenderer.cpp` — o `walk` consome os componentes:
  a pele por tipo (§1), o clip do Scroll para os filhos, a correção da
  matriz (§3). SEM tabela ligada: o caminho da F4 intacto.
- `app/src/main/cpp/CMakeLists.txt` + `tests/CMakeLists.txt` — a fonte
  `ui2/UIComponents.cpp` + o teste novo entram nos DOIS alvos (a regra
  dos DOIS CMakeLists da casa; `scripts/build_tests.py` varre-o: 251
  fontes no total).
- `docs/RELATORIO-UI2-FASE5.md` + `CODEMAP.md` + `STATE.md` (este
  commit — o gate docs-lint/STATE exige os índices no commit de fecho).

O renderer antigo (`render/Renderer.cpp`, `ui/UiContext.cpp`,
`ui/UiRuntime.cpp`, `main.cpp`): ZERO linhas tocadas — o ponto de
integração NA APP (identificado, como a ordem manda, sem regressão ao
editor actual) é o sítio do `g_ui.endFrame()` + `g_renderer.endFrame()`
no loop do `platform/main.cpp`: a UI 2.0 entraria com o SEU
`begin_frame`/`draw_document`/`submit` entre o fim da UI antiga e o
`endFrame` do renderer (o MESMO padrão de coexistência do fallback
clássico). A §8 da ordem PROÍBE o arranque dessa substituição nesta
fase — o ponto fica registado aqui para a fase da integração da app.

## §6 As fórmulas das peles (a fonte de verdade da FASE 5)

As fórmulas são as do `drawElement` da casa (lidas no `452ed8c` da linha
1.3.x, a versão auditada — a THIS branch, da 1.2.1, os widgets de valor
ainda não existiam), escritas na UNIDADE LÓGICA da FASE 2 (k=1):

```
Button:   fill (COM ESTADO) + moldura 2px + texto centrado
          (baseline = y + (h − bloco)·0.5 + ascent; bloco = ascent+descent)
          PREMIDO: a moldura ACENDE na BRASA (o feedback Down da casa)
Label:    SÓ TEXTO (fill α 0 por defeito); fundo opcional quando α > 0
Image:    image_contain (o aspecto PRESERVADO — o contrato da F4) +
          moldura; SEM ref: o «(sem imagem)» centrado; a carga falhada:
          o QUAD NEUTRO (o placeholder da F4 marca a área)
Menu:     uma linha por item ('\n'), rowH = bloco + 4; o fundo por linha
          quando α > 0 + moldura 1px; o texto alinhado (start/centro/fim)
Card:     fill + moldura 2px + titleH = bloco + 12 + o SEPARADOR 1px +
          o título centrado no titleH
Article:  o wrap GULOSO por palavras (maxW = w − 2·inset; '\n' quebra
          dura; corta no fundo do rect; rowH = bloco + 4, cy nasce a 8)
TextInput: fill + moldura 2px + o VALOR centrado (o caret é do Play)
Scroll:   fundo opcional + moldura 1px + o THUMB (3px, altura 0.35·h,
          deslocado por clamp01(value)) + o CLIP dos filhos (o walk)
Slider:   trilho central h/4: o CHEIO na brasa + o VAZIO na borda pela
          fracção clampada (span ≤ 0 → 0, nunca NaN); o knob h/2 à
          posição (pill se raio > 0 — o knob redondo da 1.3.7)
Toggle:   a metade ON/OFF (brasa se value > 0.5, senão borda; NaN não
          liga) + o knob h−8 na metade corrente
HealthBar: moldura + o fill (w−4)·frac na brasa (clampado 0..1)
Joystick: a base 2·joyR (moldura 2px + o ponto central) + o knob 44
          QUADRADO (o mono brutalist da casa) ao centro; o deslocamento
          VISUAL knob_x/knob_y clampado ±1 pelo alcance interior
TouchControls: o joystick à esquerda (joyR = 0.45·h, centro a 22% da
          largura) + os DOIS botões à direita (0.20·w × 0.32·h, os
          rótulos pelas 2 linhas do text — o layout do jogo)
```

A OPACIDADE (`ComponentStyle::alpha`, 0..1, clamp01) multiplica o alfa de
TODAS as cores emitidas — a cura honesta do defeito D11 da auditoria (o
`opacity` MORTO no desenho do sistema antigo, declarado lá como dívida,
AQUI desenha de verdade — afervado com números). O texto passa pelo
FITTED da casa (o maior prefixo + «...» que caiba; nem os «...» cabendo,
vazio — o contrato do TextFit, re-implementado à mão com buffers de PILHA,
sem std::string no caminho por frame). O glifo ausente avança 0.30·altura
(a regra da F4 — o «ã» de «Botão» nos testes aferva-a ao vivo).

## §7 Resultados dos testes (executados, não afirmados)

| Prova | Resultado |
|-------|-----------|
| `tests/test_ui2_components.cpp` isolado (27 casos) | **27/27 OK** |
| O mesmo sob `-fsanitize=address,undefined` + `detect_leaks=1` | **OK — 0 erros/0 fugas/0 UB** (a prova de bytes vivos antes==depois do frame estável incluída) |
| `tests/test_ui2_core.cpp` (FASE 1) na suíte | **18/18 OK** (regressão zero) |
| `tests/test_ui2_layout.cpp` (FASE 2) na suíte | **42/42 OK** (regressão zero) |
| `tests/test_ui2_transform.cpp` (FASE 3) na suíte | **31/31 OK** (regressão zero) |
| `tests/test_ui2_render.cpp` (FASE 4) na suíte | **22/22 OK** (regressão zero — com o walk modificado: o caminho da F4 intacto) |
| `python3 scripts/build_tests.py` (251 fontes) | **compila** |
| `test_core` completo (GONI_SKIP=regress_streaming_paralelo,sentinela_r039 — os 2 pesados documentados da sandbox) | **1 446 casos OK, 0 falhas** |
| `sh scripts/check_main.sh` | **VERDE (exit 0)** |
| `sh scripts/link_parity.sh` | **LINK PARITY OK (135 TUs — o 1 novo do ui2 entrou)** |
| Gates Python: docs_lint (142 ficheiros), ui_vocab, theme_hex (0 hex), hierarchy, gizmo_camera_medidas, gmesh_docs, jni_parity, projects_ui, overlay_layout, reload_concurrency, glyph_source | **TODOS VERDES** |
| scope_check | **VERDE** (o diff inteiro dentro de `ci/scope.txt`: `app/src/main/cpp/`, `tests/`, `docs/`) |
| glslang_check | **NÃO VERIFICADO na sandbox** (a ferramenta não existe aqui; NENHUM shader tocado — o job CI valida) |
| ASan/UBSan da família ui2 inteira (140 casos) | **140/140 OK, 0 erros/0 fugas** |

Os 27 casos cobrem a lista OBRIGATÓRIA da ordem: criação e configuração
(os 17 com os defaults de nascimento — tamanho/texto/raio/ancoragem
centrada) · dimensões e posicionamento (o layout resolve os defaults
centrados; a mudança de estilo invalida sozinha) · estados visuais (os
valores EXACTOS das 4 modulações por 3 tipos de componente + o frame
premido na brasa) · hierarquia e ordem de desenho (o z-order é a ordem
dos filhos; o reorder muda o desenho) · transformações (os cantos
emitidos == o `try_transformed_quad` da F3; rotação 90° e escala 0.5) ·
clipping (o Scroll recorta os filhos ao rect — o filho cortado emite
SÓ o visível; o filho de fora não emite; o thumb pela fracção) ·
visibilidade (invisível não emite NADA) · componentes aninhados (cartão >
coluna > etiqueta+botão empilhados pela F2, tudo desenhado) · remoção e
limpeza de registos (a varredura de órfãos, o forget, o clear, os
contadores) · compatibilidade com FASES 1–4 (o nó SÓ com pintura emite o
state_rect da F4 exacto; as consultas F1/F2/F3 seguem exactas com o
desenho montado; o move+re-layout+re-passagem vivos) — mais os reforços:
as peles DOS 17 com os quads exactos à mão (o botão 5 quads + as
bandas + a baseline 40; o slider 12 quads com o trilho/knob ao número; o
toggle on/off; a barra 207×32 ao 0.75; a imagem contain 256×128 + a
neutra; o menu 2 linhas + o alinhamento; o cartão titleH 26; o artigo
com o wrap À MÃO e a quebra dura; o campo; o joystick 10 quads + o knob
deslocado/clampado; o TouchControls 18 quads + os rótulos; o vidro
α 0.55; a opacidade 0.275 composta), o glifo ausente (o «ã» avança 4.2),
o raio de nascimento (a escada 19 + 4 bandas = 23 quads), a recusa de
pai inválido (`InvalidReference`) e as três medições de desempenho.

## §8 Resultados de desempenho (medições executadas, -O2 dedicada)

Árvore de prova: raiz Painel 1280×720 → C colunas Fixed 200×40 → L
botões Fixed 120×40 (sem texto — quads puros), TODOS com o ComponentStyle
de FASE 5. Hospedeiro da sandbox, g++ -O2, `std::chrono::steady_clock`,
a MENOR de 20 passagens (o costume da casa — a mínima é o custo sem
ruído):

| Árvore (nós) | A pele DEFAULT (botão raio 8: 21 quads/nó) | A pele QUADRADA (raio 0: 5 quads/nó — comparável à F4) |
|---|---|---|
| 101  | 56.4 µs · 2 125 quads · 0.558 µs/nó | 18.2 µs · 505 quads · 0.181 µs/nó |
| 501  | 305.4 µs · 10 605 quads · 0.609 µs/nó | 90.5 µs · 2 505 quads · 0.181 µs/nó |
| 1001 | 643.9 µs · 21 205 quads · 0.643 µs/nó | 188.6 µs · 5 005 quads · 0.188 µs/nó |

**Leitura honesta:** as duas curvas são LINEARES (o rácio 501/101 =
4.97× para 4.97× nós em ambos os casos). No caminho comparável à FASE 4
(o quadrado, 5 quads/nó) a passagem completa dos componentes custa
0.181 µs/nó — a F4 media 0.154 µs/nó na pintura genérica: os +0.03 µs/nó
são a consulta à tabela de componentes + o dispatch da pele + as cores
por estado (três tabelas O(1) por nó). O look de nascimento (o botão
arredondado da casa: 21 quads/nó) custa 0.643 µs/nó — ~0.030 µs por
QUAD, o MESMO preço por quad da F4 (0.154/5 = 0.031): a casa paga os
quads que pede, nunca um prémio por quad. Sob ASan/UBSan a passagem sobe
~12× (a instrumentação) — os números de referência são os de -O2. NOTA:
medições do SANDBOX x86_64, não do Realme C33 (sem dispositivo na
sandbox) — a ORDEM DE GRANDEZA no alvo modesto, não a promessa de FPS.

**Zero alocações por frame em estado estável** — a prova com o contador
do próprio ASan (o símbolo fraco, o MESMO padrão da F4): os bytes vivos
do heap ANTES == DEPOIS do frame idêntico (o caso
`ui2_component_zero_alocacoes_frame`); as peles iteram buffers FIXOS
(char[96]/char[64] do estado, word[96]/lineBuf[128] de PILHA no wrap do
Artigo — o padrão do drawElement), nenhuma std::string no caminho por
frame, os quads caem nos MESMOS QuadBatch membros com a capacidade
reservada da F4 (a suíte reutiliza os objectos — endereços estáveis).

## §9 Limitações conhecidas (honestas)

1. **Sem build Android na sandbox** (sem SDK/NDK): a prova de compilação
   da APP é a paridade no hospedeiro (135 TUs ligam) + a suíte; o job NDK
   do CI confirma no push (o `UIComponents.cpp` é C++17 contra os MESMOS
   headers GL-free que a app já compila — a primeira compilação ARM64 da
   FASE 5 é o próprio CI).
2. **O INPUT não é desta fase** (a ordem manda): os componentes são
   VISUAIS — o toque/o arrasto/o teclado (o InputText escrever, o Slider
   arrastar, o Toggle alternar) pertencem à fase do editor/interacção; o
   `knob_x/knob_y` e o `value` são o ESTADO VISUAL que essa fase vai
   conduzir. Não há UM handler de input no `ui2/`.
3. **A lista dos 17 é DERIVADA** (§2): o briefing original da campanha
   não está no repositório (não é citado em nenhum ficheiro) e a lista
   foi reconstruída do vocabulário PUBLICADO (a paleta auditada + o
   composto TouchControls) — a inconsistência interna da auditoria
   (15 vs 16) está documentada. Se o dono tiver a lista original e ela
   divergir, a tabela lateral aceita o ajuste sem tocar na árvore.
4. **O clip do Scroll é axis-aligned** (a aproximação documentada da
   casa 0.8.6, herdada da F4): um filho RODADO dentro do scroll recorta
   aproximado nos cantos — a MESMA política do `UiContext` de sempre.
5. **O texto é o atlas de SEMPRE** (uma família, 28px): o `font_scale`
   escala o bake (o multiplicador da casa); a fonte POR FAMÍLIA/PX é
   dívida antiga (a §6.2 da auditoria) — não resolvida aqui (não é desta
   fase).
6. **A FASE 4 foi tocada nos 2 ficheiros** (a integração exigida pela
   ordem + a cura do §3) — a primeira fase que modifica ficheiros ui2/
   anteriores: o comportamento dos 22 testes da F4 segue EXACTO (0
   alterações nos testes da F4); a modificação está isolada no `walk`
   (a integração) + a composição da matriz (a cura documentada).
7. **glslang_check não corre na sandbox** (ferramenta ausente; nenhum
   shader tocado — o CI valida essa camada).
8. **A LIÇÃO colada do primeiro run VERMELHO do CI** (o
   `50328412107` do commit de código `646dac4`): os índices
   STATE.md/CODEMAP.md são VIGIADOS por TETOS DE LINHAS ESTRICTOS nos pins
   `ctx_state_curto`/`ctx_codemap_curto` (`linhas < 300`/`< 400` —
   303 linhas FALHAM); a primeira versão dos meus registos de índice
   cresceu 4 e 2 linhas e pintou o CI de vermelho; a cura foi o MESMO
   conteúdo comprimido à CONTAGEM ORIGINAL (STATE 299 · CODEMAP 399 —
   zero linhas novas; o fix commit `169e229`) — o registo fica aqui
   para as fases seguintes: o índice diz mais com as MESMAS linhas.
9. **O submit não é exercitado no teste puro** (sem GPU — o MESMO
   contrato por inspeção da F4: o caminho chama a API `submit` de
   sempre; a primeira prova ao vivo é a integração na app, fase
   seguinte).

## §10 As FASES 1, 2, 3 e 4 continuam intactas

- Os FICHEIROS das FASES 1–3 intocados (`UID.*`, `UIComponent.*`,
  `UIHierarchy.*`, `UIDocument.*`, `UILayoutTypes.h`, `UIViewport.*`,
  `UILayoutEngine.*`, `UITransformTypes.h`, `UITransformEngine.*`,
  `UIAsset.*` — ZERO no diff); o `UIRenderer.h/.cpp` da F4 ganhou a
  integração da FASE 5 (§1) e a cura do §3 — os seus 22 casos verdes
  sem uma linha dos seus testes alterada.
- A suíte completa: **1 446 casos OK** (os 27 novos ao lado dos 18 + 42
  + 31 + 22 + os 1 306 do motor) — a FASE 5 regressou ZERO.
- O caso `ui2_component_compat_fases_1_4` afia a coexistência: com o
  renderer ligado às componentes, um nó SÓ com pintura emite o
  `state_rect` da F4 exacto; as consultas F1/F2/F3 seguem exactas
  depois de desenhar; o `doc.validate()` vivo; o move da F1 + o
  re-layout da F2 + a re-passagem da F3 funcionam montados.

## §11 Publicação (branch, commits, CI — o veredicto REAL colado)

- **Branch**: `ui2/phase-5-components` (criada a partir do `d1d2d31b` da
  `ui2/phase-4-renderer`; SEM merge para `main`, SEM force push).
- **O commit de código**: `646dac4fd4c361b42934fdaea6079510a228dc0a` —
  confirmado no GitHub: o `git ls-remote` devolve EXACTAMENTE este SHA e
  os 10 ficheiros do diff estão presentes no commit remoto (a API do
  GitHub devolve 200 a cada um: UIComponents.cpp/.h,
  test_ui2_components.cpp, UIRenderer.cpp/.h, os 2 CMakeLists,
  RELATORIO-UI2-FASE5.md, CODEMAP.md, STATE.md).
- **O 1.º run do código (`50328412107`) ficou VERMELHO — a história
  honesta**: os pins `ctx_state_curto`/`ctx_codemap_curto` caçam os
  TETOS DE LINHAS dos índices (STATE < 300 · CODEMAP < 400) e a minha
  primeira actualização dos índices ia a 303/401 — a suíte completa
  local tinha corrido ANTES de eu escrever os índices, pelo que os pins
  nunca viram o excesso no hospedeiro; o CI apanhou-o (a lição colada
  no §9.8). A CURA sem force push: o fix commit
  `169e229b423354a02b39566c1cea9ca221044935` comprime os mesmos
  registos à CONTAGEM ORIGINAL (STATE 299 · CODEMAP 399 — as MESMAS
  linhas de antes da FASE 5, zero linhas novas).
- **O run REAL do fix commit `169e229`**: run `50331857808`,
  https://github.com/criandojogodenovo-sketch/Illusion/actions/runs/50331857808
  — **completed / success**, com os jobs:
  - `Testes do core (Linux)`: **success** (a suíte inteira com os 27
    casos novos da FASE 5 ao lado dos 18 + 42 + 31 + 22 das FASES 1–4 +
    TODOS os gates do job: scope-check, docs-lint, STATE, ui-vocab,
    theme-hex, hierarchy, gizmo, compilação do test_core, execução ao
    vivo + ctest, check_main, link_parity, jni_parity, projects_ui,
    overlay_layout, reload, glyph_source);
  - `C33 virtual (dispositivo + sentinelas + gates)`: **success**;
  - `APK release arm64 (assinado via secrets)`: **success** — a
    compilação ARM64 do `UIComponents.cpp` (a primeira do composto de
    componentes no braço do device);
  - `verify-entry-symbols`: **success**;
  - `init-keystore`: skipped (o comportamento documentado da casa).

O registo do CI nos livros da casa segue o padrão do RELATORIO-1.2.1 §9:
o veredicto colado DEPOIS de o run existir — o commit de documentação
que cola este §11 dispara o SEU run, que também tem de terminar verde (o
fecho da publicação).

**A FASE 5 está implementada, afervada e publicada. Não avancei um único
passo para a FASE 6 (a integração na app/o editor) — aguardo a revisão
deste relatório.**
