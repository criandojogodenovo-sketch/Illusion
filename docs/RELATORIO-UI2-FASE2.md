# RELATÓRIO — ILLUSION UI 2.0 · FASE 2: LAYOUT ENGINE

> Continuação directa da FASE 1 (aprovada). O motor de layout vive em
> `app/src/main/cpp/ui2/` ao lado do núcleo da FASE 1 — independente de
> OpenGL, Android, JNI e Jetpack Compose; assente na ÚNICA árvore do
> UIDocument (sem segunda árvore, sem cópias por frame). O renderer, o
> UiContext/UiRuntime, o editor Compose, os gizmos, o TouchControls e o
> PhysicsSystem seguem INTOCADOS (a ordem da FASE 2 manda).

## §1 Arquitectura implementada

Cinco TU novos no `ui2/` (namespace `vv::ui2`, C++17, zero headers da
engine — verificado igual à FASE 1), mais o ficheiro de testes:

- **UILayoutTypes.h** — os tipos puros: geometria lógica (`Vec2/Size/Rect/
  Insets`), as âncoras normalizadas (9 presets + 4 valores 0..1), os 4
  offsets independentes, os limites por eixo, os QUATRO modos por eixo
  (`Fixed/Stretch/Hug/Fill`), alinhamentos, `ContainerKind`
  (`None/Column/Row`) e `AreaRef` (a área de ancoragem da raiz:
  `Reference`/`FullViewport`/`SafeArea`). Toda a sanidade numérica
  determinística (`sane0`/`clamp01`/`clamp_extent`: NaN→0, negativos→0,
  min>max ⇒ **o mínimo vence**).
- **UIViewport.h/.cpp** — o RESOLVEDOR de coordenadas: o palco lógico de
  referência 1280×720 (16:9), escala UNIFORME, modo **Expand**, área
  lógica visível, origem/deslocamento do palco (centrado), conversões
  físico⇄lógico nos DOIS sentidos, área segura configurável (insets
  físicos) e o contador de REVISÃO (o motor invalida sozinho quando o
  mundo muda — nenhuma regeneração manual fica esquecida).
- **UILayoutEngine.h/.cpp** — o MOTOR: tabela lateral de estilos por UID
  (não é uma segunda árvore — só valores por identidade), as duas etapas
  determinísticas **MEASURE/ARRANGE**, a invalidação com caches (ramos
  limpos ficam intocados), o limite de profundidade `kMaxDepth = 64`, o
  provedor de intrínsecos (a interface das fases futuras — sem renderer)
  e os resultados (rectângulos em coordenadas lógicas absolutas).
- **tests/test_ui2_layout.cpp** — 42 casos com números calculados à mão.

A tabela lateral é a decisão estrutural central: a FASE 1 fica
INTEGRA (nenhum ficheiro `ui2/` da FASE 1 foi tocado) e o estado de
layout (estilo + medida + rectângulo + sujidade) vive no motor, indexado
por UID — a hierarquia da FASE 1 permanece a única árvore, percorrida
ao vivo pelo motor (nunca copiada).

## §2 Ficheiros criados (6)

```
app/src/main/cpp/ui2/UILayoutTypes.h    (231 linhas — os tipos puros)
app/src/main/cpp/ui2/UIViewport.h       (108 linhas — o resolvedor)
app/src/main/cpp/ui2/UIViewport.cpp     (123 linhas — a matemática do Expand)
app/src/main/cpp/ui2/UILayoutEngine.h   (221 linhas — o motor + LayoutStyle)
app/src/main/cpp/ui2/UILayoutEngine.cpp (696 linhas — Measure/Arrange)
tests/test_ui2_layout.cpp              (1181 linhas, 42 casos)
```

Ficheiros eliminados: NENHUM.

## §3 Ficheiros modificados (2 — os pontos de integração)

- `app/src/main/cpp/CMakeLists.txt` — as 2 fontes novas do `ui2/` entram
  no alvo `goni_vv` (lista plana da casa), ao lado das 4 da FASE 1. A
  engine CONTINUA sem referenciar o ui2: nenhum include novo fora do
  `ui2/` (o renderer liga nas fases seguintes).
- `tests/CMakeLists.txt` — as mesmas 2 fontes + `test_ui2_layout.cpp`
  entram no bloco que a suíte do host compila (o padrão da FASE 1; o
  `scripts/build_tests.py` varre-o: 244 fontes no total).

## §4 O algoritmo Measure/Arrange

**MEASURE («quanto precisas?») — top→down, sem ciclos por construção.**
A disponibilidade desce e a necessidade sobe NA MESMA chamada (nunca há
dependência de resultados de ARRANGE — a garantia anti-ciclo). Por eixo:

| Modo | medida |
|------|--------|
| Fixed | `clamp_extent(fixed, min, máx)` |
| Stretch | `vão·disp − (offset_lo+offset_hi)` clampeado (disp ∞ → declara os limites; âncora pontual: `−(offsets)`) |
| Hug | folha: o intrínseco (manual > provedor > 0); contentor: `conteúdo + padding` |
| Fill | `clamp_extent(disp)` (disp ∞ → o máximo, ou o mínimo) |

Os filhos de um **Column** são medidos com `(interior_largura, ∞)` e os de
um **Row** com `(∞, interior_altura)` — o eixo de empilhamento é
ilimitado na medição («quanto precisas?»), pelo que o Hug de um contentor
é a soma/ máximo dos filhos + espaçamentos + padding. Pais simples medem
os filhos com a estimativa `(disp − padding)` (só as folhas Hug a usam —
o intrínseco não depende da disponibilidade).

**ARRANGE («ficas aqui, com este tamanho») — top→down contra rectângulos
REAIS.** Cada nó recebe o rectângulo de CONTEÚDO do pai (o rectângulo do
pai menos o seu padding) e resolve cada eixo:

| Modo | posição | dimensão |
|------|---------|----------|
| Fixed | `âncora_mín·área + offset_lo` | `clamp_extent(fixed)` |
| Stretch | aresta mín idem; aresta máx = `âncora_máx·área − offset_hi` | `máx − mín` (âncora PONTUAL: os dois offsets estrangulam o ponto — offsets negativos esticam à volta) |
| Hug | como Fixed | a MEDIDA clampeada |
| Fill | `origem + offset_lo` (offsets = margens) | `área − (lo+hi)` clampeado |

Depois: **aspecto** (`h = w/rácio` — a largura manda; os LIMITES vencem
o rácio), limites finais e ≥0.

Os **contentores** empilham: tamanhos de empilhamento (Fixed→fixed,
Hug→medido, Stretch→âncoras contra o conteúdo, Fill→quota do sobrado),
o sobrado distribui-se em PARTES IGUAIS entre os Fill (uma volta, sem
redistribuição iterativa — determinístico), o bloco empacota pelo
alinhamento quando não há Fill, e os Fixed/Hug no eixo CRUZADO são
posicionados pelo ALINHAMENTO do contentor (a âncora desse eixo cede —
o contentor é quem organiza). A posição dos filhos é calculada PELO
MOTOR, nunca manualmente pelo editor.

**Invalidação (sem cópias da árvore):** `invalidate(uid)` suja o nó E os
ascendentes; `layout_if_dirty` salta TUDO quando nada está sujo (zero
trabalho, afervado) e, no caminho sujo, re-aproveita ramos limpos em
cache (mesma disponibilidade ⇒ medida em cache; mesmo rectângulo ⇒ ramo
intocado). Adições/remoções são apanhadas pelo contador de tamanho do
documento; mudanças de viewport pela REVISÃO do resolvedor;
move/reorder exigem `invalidate()` explícito (o contrato do editor).
**Limite de segurança:** recursão cortada aos 64 níveis
(`LayoutError::DepthExceeded`, afervado) — ciclos são estruturalmente
impossíveis na árvore da FASE 1, o limite é o cinto de segurança contra
árvores patológicas.

## §5 As fórmulas de resolução de coordenadas (o Expand)

```
escala        = min(viewportW / 1280, viewportH / 720)          (uniforme)
área lógica   = viewportW/H ÷ escala
origem física = ((viewportW − 1280·escala)/2, (viewportH − 720·escala)/2)
to_logical    = (físico − origem) ÷ escala
to_physical   = origem + lógico · escala
```

O palco fica CENTRADO: no eixo estreito cola nas margens; no eixo largo
o Expand REVELA área lógica extra (simétrica, negativa à esquerda/cima).
O 1280×720 permanece INTEGRALMENTE visível em todas as proporções
(afervado); nada se deforma (escala uniforme afervada nos 4 viewports).

## §6 Tabelas de resultados dos testes de proporção

| Viewport físico | Escala | Área lógica visível | Origem física do (0,0) | 1280×720 visível |
|---|---|---|---|---|
| 1920×1080 (16:9) | 1.5 | (0, 0) 1280×720 | (0, 0) | SIM |
| 2400×1080 (largo) | 1.5 | (−160, 0) 1600×720 | (240, 0) | SIM |
| 1600×1200 (4:3) | 1.25 | (0, −120) 1280×960 | (0, 150) | SIM |
| 720×1600 (9:16) | 0.5625 | (0, −1062.22) 1280×2844.44 | (0, 597.5) | SIM |

Conversões afervadas nos DOIS sentidos (round-trip ida-e-volta em pontos
variados, tolerância 0.01): o centro do viewport mapeia SEMPRE ao centro
do palco — ex.: 720×1600: `(360, 800) ⇄ (640, 360)`.

**Área segura** (viewport 2400×1080, insets físicos topo=100, direita=60,
fundo=40, esquerda=20): a caixa lógica segura = `(−146.67, 66.67)
1546.67×626.67`. As TRÊS áreas da raiz no mesmo viewport:
`Reference` (0, 0) 1280×720 · `FullViewport` (−160, 0) 1600×720 ·
`SafeArea` (com fundo 120px) (−160, 0) 1600×640.

## §7 Resultados dos testes unitários

| Prova | Resultado |
|-------|-----------|
| `tests/test_ui2_layout.cpp` isolado (42 casos) | **42/42 OK** |
| O mesmo sob `-fsanitize=address,undefined` | **OK — 0 erros/0 fugas** (inclui o caso de uso-após-remoção corrigido no próprio teste) |
| `tests/test_ui2_core.cpp` (FASE 1, 18 casos) | **18/18 OK** (regressão zero) |
| `python3 scripts/build_tests.py` (244 fontes) | **compila** |
| `test_core` completo (GONI_SKIP=regress_streaming_paralelo,sentinela_r039 — os 2 pesados documentados da sandbox) | **0 teste(s) com falha** |
| `sh scripts/check_main.sh` | **VERDE (exit 0)** |
| `sh scripts/link_parity.sh` | **LINK PARITY OK (131 TUs — os 2 novos do ui2 entraram)** |
| Gates Python: scope, glyph_source, theme_hex, ui_vocab, hierarchy, projects_ui, overlay_layout, reload_concurrency, docs_lint, gmesh_docs, gizmo_camera_medidas | **TODOS VERDES** (scope: as 6+1 entradas do diff dentro de ci/scope.txt) |
| glslang_check | **NÃO VERIFICADO na sandbox** (a ferramenta não existe aqui; nenhum shader foi tocado — o job CI valida) |

Os 42 casos cobrem a lista OBRIGATÓRIA inteira: canvas 1280×720 · os 4
viewports (1920×1080, 2400×1080, 1600×1200, 720×1600) · escala uniforme
· conversões nos dois sentidos (round-trip) · os NOVE presets · âncora
pontual que estica · âncoras personalizadas (4 valores + offsets) ·
offsets estáveis noutra proporção · Fixed h+v · Stretch h+v · Hug (manual
E provedor, com prioridade) · Fill (com e sem contentor, margens) ·
mínimo · máximo · conflito min>max (o mínimo vence) · Fill que transborda
pelo mínimo · aspecto (4 variantes, limites > rácio) · Column (básico,
Hug, alinhamento, Fill único e Fill duplo) · Row (básico, empacotamento
no fim, Fill, Hug) · contentores aninhados (Column>Row com alinhamentos) ·
componentes vazios (contentor sem filhos + folha sem conteúdo) · safe
area (insets → lógico + raiz nas 3 áreas) · valores inválidos (negativos,
NaN, âncoras fora do intervalo, espaçamento/padding negativos) ·
invalidação (a prova do NÃO-recálculo: mutação bruta sem invalidate mantém
o rectângulo velho; invalidate + layout_if_dirty actualiza; layout()
completo recalcula sempre) · adições apanhadas pelo tamanho · viewport
pela revisão · combinações de propriedades (Fixed+máx, Hug+mín, Fill+máx,
Stretch com âncoras — no MESMO contentor) · limite de profundidade (70
níveis → DepthExceeded, sem crash) · documento sem raiz (NoRoot) ·
FASE 1 intacta com layout montado (remove/move/validate vivos) ·
desempenho 101/501/1001.

## §8 Resultados de desempenho (medições executadas)

Árvore de prova: raiz Column → C sub-Column (Stretch/Fill) → L folhas
Fixed 120×40, com espaçamento. Hospedeiro da sandbox, g++ -O2,
`std::chrono::steady_clock`, média por passagem (os valores flutuam entre
execuções ±20%; o registo abaixo é de uma execução representativa):

| Árvore (nós) | Passagem completa (layout) | Incremental (invalidate folha + layout_if_dirty) | Passagem limpa |
|---|---|---|---|
| 101 | 5.2 µs | 0.8 µs | 0.00 µs |
| 501 | 27.6 µs | 2.0 µs | 0.00 µs |
| 1001 | 56.5 µs | 3.6 µs | 0.00 µs |

Leitura honesta: a passagem limpa custa ZERO (o atalho salta a árvore
inteira); a incremental re-resolve só o caminho até à raiz (o rácio
completa:incremental ~15×); nenhuma alocação por passagem (as tabelas e
os scratch vectors são membros reutilizados; `assign` em vector com
capacidade amortizada). Sob ASan os valores sobem ~14× (instrumentação) —
os números de referência são os de -O2. NOTA: medições do SANDBOX x86_64,
não do Realme C33 (sem dispositivo na sandbox) — são a ORDEM DE GRANDEZA
no alvo modesto, não a promessa de FPS no aparelho.

## §9 Limitações conhecidas (honestas)

1. **Sem build Android na sandbox** (sem SDK/NDK): a prova de compilação
   da APP é a paridade no hospedeiro (131 TUs ligam) + a suíte; o job NDK
   do CI confirma (o ui2/ é C++17 puro — o risco residual é mínimo, mas
   NÃO verificado em arm64 nesta sessão).
2. **A área segura chega por configuração** — os insets REAIS do Android
   entram na integração de uma fase posterior (a ordem manda); o motor
   só recebe números, sem valores fixos de notch.
3. **Contentores: as âncoras do eixo CRUZADO cedem ao alinhamento para
   filhos Fixed/Hug** (regra documentada e afervada); Wrap e Grid ficam
   FORA da FASE 2 (a ordem manda). Fill em contentor: a quota do sobrado
   é IGUAL por Fill, numa única volta sem redistribuição (mínimos
   individuais podem transbordar — determinístico).
4. **Move/reorder exigem `invalidate()` explícito** (o contador de
   tamanho apanha adicionar/remover; a revisão apanha o viewport — o
   resto é contrato do editor, documentado e afervado). O registo de um
   componente removido sai com `forget()` (a remoção do documento não o
   faz sozinha — afervado).
5. **O aspecto manda na largura** (`h = w/rácio`) e os limites vencem o
   rácio — ambas determinísticas e afervadas; rácio ≤ 0/NaN é ignorado.
6. **glslang_check não corre na sandbox** (ferramenta ausente; nenhum
   shader tocado — o CI valida essa camada).

## §10 A FASE 1 continua funcional

- `tests/test_ui2_core.cpp`: **18/18 OK** na suíte completa (a FASE 1
  regressou ZERO — os 42 casos novos ao lado, sem uma falha).
- NENHUM ficheiro da FASE 1 foi modificado (`UID.*`, `UIComponent.*`,
  `UIHierarchy.*`, `UIDocument.*` intocados — só os 2 CMakeLists de
  integração e os 5 ficheiros novos entraram no diff).
- O caso `ui2_layout_fase1_intacta` afia a coexistência: remove/move/
  validate da FASE 1 vivos COM o layout montado (e o ASan limpo prova a
  disciplina de ponteiros).

## §11 Sem commits, sem pushes

O HEAD segue `d84a00c` (o mesmo da FASE 1); o diff vivo contém APENAS os
ficheiros listados em §2/§3 (+ os 4+1 da FASE 1 ainda por commitar, como
na sessão anterior). **Nenhum `git commit`, nenhum `git push` foi
executado nesta fase** — as mudanças aguardam revisão do dono, como
mandam as regras.

**A FASE 2 está implementada e afervada. Não avancei um único passo para
a FASE 3 (Transformações) — aguardo a revisão deste relatório.**
