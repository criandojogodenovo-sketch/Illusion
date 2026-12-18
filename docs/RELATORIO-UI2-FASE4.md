# RELATÓRIO — ILLUSION UI 2.0 · FASE 4: UI RENDERER

> Continuação directa da FASE 3 (aprovada e publicada: branch
> `ui2/phase-3-transform`, commit final `11535cf31c56c644e7f90669c298122cc8cc1095`,
> CI verde nos runs `50172906800` e `50175809802`). O renderer novo vive em
> `app/src/main/cpp/ui2/` ao lado do núcleo, do motor de layout e do motor
> de transformações — consumindo a geometria das FASES 2 e 3 e EMITINDO os
> elementos visuais na infraestrutura de renderização que a Illusion JÁ
> TEM: o `QuadBatch` de `render/QuadBatch.h` (o MESMO acumulador de
> vértices CPU que o `UiContext` enche — nenhum segundo sistema de
> batches), o clip por interseção de `ui/ScrollMath.h` (o MESMO `clipQuad`
> com interpolação de UV), e a submissão por ranges ao `Renderer`
> (`render/Renderer.h`, o de sempre — a API da 0.7.4). O renderer antigo,
> o UiContext/UiRuntime, o editor Compose, os gizmos, os shaders e a
> renderização 3D seguem INTOCADOS (a ordem da FASE 4 manda: os 17
> componentes completos ficam para a FASE 5).

## §1 Arquitectura implementada

Dois TU novos no `ui2/` (namespace `vv::ui2`), mais o ficheiro de testes:

- **UIAsset.h/.cpp** — a camada PEQUENA e PREVISÍVEL de assets: as
  interfaces PURAS `FontSource`/`ImageSource` + os ADAPTADORES sobre os
  sistemas EXISTENTES (`FontAtlasSource` por cima do `ui/FontAtlas.h` —
  o atlas de sempre; `GpuAssetsSource` por cima do `render/GpuAssets.h`
  — o cache de texturas de sempre) + o CACHE de referências de
  capacidade FIXA (32 entradas de chave fixa ≤63 chars, hits E misses em
  cache — repetir uma ref inexistente NÃO volta ao GpuAssets; LRU por
  carimbo de consulta; zero `std::string` no caminho por frame) + o
  `contain_fit` puro (a matemática do modo contain) + a textura NEUTRA
  de substituição (o placeholder das imagens inválidas).
- **UIRenderer.h/.cpp** — o EMISSOR (immediate mode, como o UiContext de
  sempre): os batches `solids_/glyphs_/images_[8]` SÃO `vv::QuadBatch`
  (o tipo é `static_assert`ado no teste — a regra «não criar outro
  sistema de batches» cumprida ao nível do TIPO), a pilha de clips
  REUTILIZA o `clipQuad`/`intersectRects` do `ui/ScrollMath.h` (o clip
  rectangular reutilizável da ordem), o `emit_to` é o NÚCLEO da emissão
  (culling → clip → transformação → vértice), a `state_color` é a
  modulação DETERMINÍSTICA dos 4 estados, o `draw_document` é a passagem
  contratada (layout PRIMEIRO, transform DEPOIS, descida pré-ordem na
  árvore VIVA) e o `submit` entrega os runs ao `vv::Renderer` EXISTENTE —
  o GL continua INTEIRO do lado de lá (nem uma chamada GL em `ui2/`).
- **tests/test_ui2_render.cpp** — 22 casos com números calculados à mão
  (a lista obrigatória da ordem inteira + reforços).

O EMissor de uma geometria (a fonte de verdade da FASE 4):

```
emit_to(batch, rect, uv, cor):
  1. CULLING    — o AABB da geometria (COM transformação: a caixa que
                  envolve os 4 cantos passados pela Mat2D) vs a área
                  visível do frame: disjunto ⇒ NÃO emite (contado);
  2. CLIP       — scroll::clipQuad (o de sempre): interseção com o clip
                  corrente (a PILHA de interseções), UV INTERPOLADO pela
                  fração visível; interseção vazia ⇒ NÃO emite (contado);
  3. TRANSFORMA — os 4 cantos do quad CLIPADO passam pela Mat2D corrente
                  e saem por quadCorners (a convenção da casa — o clip
                  antes de rodar é a APROXIMAÇÃO documentada 0.8.6);
                  sem matriz ⇒ o quad axis-aligned de sempre.
```

A PASSAGEM DE DOCUMENTO (o contrato consumido das FASES 2 e 3):

```
draw_document(doc, layout, trans):
  layout.layout_if_dirty(doc)     // a FASE 2 PRIMEIRO (a ordem contratada)
  trans.update_if_dirty(doc, layout)  // a FASE 3 DEPOIS
  pré-ordem na árvore VIVA (a ordem dos filhos = z-order da FASE 1):
    rect = layout.find_rect(uid)           // SÓ LÊ (a geometria-base)
    mat  = trans.find_global_matrix(uid)  // SÓ LÊ (a matriz em cache O(1))
    pintura = find_paint(uid)              // a tabela lateral (o padrão F2/F3)
    se rect+pintura: set_transform(mat); state_rect(...); limpar
```

## §2 Ficheiros criados (6)

```
app/src/main/cpp/ui2/UIAsset.h    (219 linhas — as interfaces + a camada)
app/src/main/cpp/ui2/UIAsset.cpp  (234 linhas — adaptadores + cache + contain)
app/src/main/cpp/ui2/UIRenderer.h  (359 linhas — o contrato do emissor)
app/src/main/cpp/ui2/UIRenderer.cpp (571 linhas — a emissão toda)
tests/test_ui2_render.cpp          (1251 linhas, 22 casos)
docs/RELATORIO-UI2-FASE4.md        (este relatório)
```

Ficheiros eliminados: NENHUM.

## §3 Ficheiros modificados (3 — os pontos de integração)

- `app/src/main/cpp/CMakeLists.txt` — as 2 fontes novas do `ui2/` entram
  no alvo `goni_vv` (lista plana da casa), ao lado das 7 das fases
  anteriores (a regra dos DOIS CMakeLists afervada: `git grep` devolve as
  fontes em ambos). A engine CONTINUA sem referenciar o ui2: nenhum
  include novo fora do `ui2/` em TUs antigos (o renderer liga-se nas
  fases seguintes — a FASE 5/o main.cpp é que chamam `submit`).
- `tests/CMakeLists.txt` — as mesmas 2 fontes + `test_ui2_render.cpp`
  entram no alvo `test_core` da suíte do host (o padrão das fases
  anteriores; o `scripts/build_tests.py` varre-o: 249 fontes no total).
- `.gitignore` — entra `tests/build-obj-asan/` (o directório do build
  ASan/UBSan da suíte — artefacto de build, como os `build-obj*` de
  sempre).

## §4 As fórmulas e os contratos (a fonte de verdade da FASE 4)

**Os estados visuais (a lista obrigatória: normal, activo, premido,
desactivado — a modulação determinística, afervada com números exactos):**

```
Normal:   a base, tal-e-qual
Active:   c + (1−c)·0.12 por canal RGB (o realce para o branco)
Pressed:  RGB × 0.78 (o «afundou» do premido)
Disabled: luma = (r+g+b)/3; rgb = 0.45·c + 0.55·luma; alfa × 0.38
```

**Os cantos arredondados ECONÓMICOS (a escada da casa, a MESMA
matemática do `panelRounded`):** raio clampado a `min(w,h)/2`; o corpo
em CRUZ (3 quads) + `kCornerSteps=4` degraus por canto que cobrem o
quarto de círculo POR DENTRO (o degrau usa a largura do FUNDO da faixa:
`inset = r − √(r²−(r−dy)²)`); 19 quads por panel a r=8 (o quadrado
com raio = meia-dimensão degenera a cruz e fica nos 16 da escada) — o
raio <1 é o rect cru (6 vértices), NUNCA geometria excessiva.

**A moldura:** 4 bandas SEM sobreposição — topo/fundo à largura toda,
laterais inset da espessura (clampada a `min(w,h)/2`): os cantos ficam
cobertos pelas bandas horizontais, zero duplo-draw.

**O modo contain (a preservação das proporções):**

```
escala = min(dstW/srcW, dstH/srcH)    (uniforme — NUNCA deforma)
fit    = src·escala, centrado no destino (fitW/fitH têm o RÁCIO de src)
```

**A textura NEUTRA de substituição:** a ref inválida emite o quad com a
textura neutra (o id da textura branca do Renderer na app) e a tinta
fixa `kNeutralTint = (0.37, 0.37, 0.39, 0.55)` — o placeholder lê-se
como placeholder, e o MISS fica em CACHE (a ref inexistente repetida não
volta ao provedor — o contador `resolutions` prova).

**O cache de referências (a capacidade reservada antecipadamente):** 32
entradas de chave fixa (sem `std::string` — zero alocação por frame), LRU
por carimbo; refs maiores que 63 caracteres passam SEM cache (o caminho
raro documentado).

**O texto:** a iteração UTF-8 (`utf8Decode` do `FontAtlas.h` — o de
sempre), glifo por code point com origem à caneta + offset da BASELINE,
cada glifo clipado (UV interpolado) e transformado (os cantos do glifo
RODAM pela Mat2D), o code point ausente avança `0.30·altura` (a regra da
casa), os glifos NÃO entram nos runs — submetem-se NO FIM com a
textura do atlas (a regra «texto sempre legível» do UiContext).

**A passagem de frames:** `begin_frame(w,h)` abre a área visível em px,
ou `begin_frame(ViewportResolver)` abre a ÁREA LÓGICA VISÍVEL da FASE 2
(`logical_visible` — o Expand revela área extra e o culling segue-a);
todos os buffers são MEMBROS com capacidade reservada em `init()` (o
palmo da casa: 4096 quads de sólidos/glifos, 64 por imagem, 66 runs) e o
`clear()` entre frames NÃO perde capacidade; a pilha de clips (16) e os
slots de texturas (8, o MESMO cap do UiContext) são arrays FIXOS.

## §5 Contratos de integração

1. **A reutilização é LITERAL**: o renderer emite nos objectos
   `vv::QuadBatch` (o header `render/QuadBatch.h` incluído — o GL vive no
   `render/`); o clip é o `clipQuad` de `ui/ScrollMath.h`; a submissão é
   o `Renderer::submit(batch, tex, firstVertex, vertexCount)` da 0.7.4 +
   os glifos no fim com a textura do atlas — o MESMO contrato do
   `endFrame` do UiContext. Nenhum shader novo, nenhuma alteração ao
   renderer 3D, nenhuma segunda gestão de texturas, nenhum segundo atlas.
2. **A geometria das FASES 2/3 é SÓ LIDA** (o contrato da ordem):
   `draw_document` chama `layout_if_dirty`/`update_if_dirty` (as passagens
   CONTRATADAS) e depois consulta `find_rect`/`find_global_matrix` —
   NENHUM ficheiro ui2/ das FASES 1–3 foi modificado (o diff vive nos 3
   ficheiros de integração + os novos; afervado no caso de regressão:
   rects e matrizes EXACTOS depois de desenhar).
3. **A pureza do teste**: o `tests/test_ui2_render.cpp` usa fontes e
   imagens FALSAS (implementam as interfaces puras) — ZERO GL, ZERO
   Android, ZERO JNI no teste; a emissão é lida nos VÉRTICES dos
   batches (posições/uvs/cores exactos) e nos contadores honestos
   (`Stats`: quads, culled, clip_rejected, missing_images).
4. **O `submit` é o único caminho GL** — e chama o Renderer EXISTENTE
   (testado no device pelo CI APK como sempre; a app liga-o quando a
   FASE 5 integrar os componentes).

## §6 Resultados dos testes (executados, não afirmados)

| Prova | Resultado |
|-------|-----------|
| `tests/test_ui2_render.cpp` isolado (22 casos) | **22/22 OK** |
| O mesmo sob `-fsanitize=address,undefined` + `detect_leaks` | **OK — 0 erros/0 fugas/0 UB** |
| `tests/test_ui2_core.cpp` (FASE 1) na suíte | **18/18 OK** (regressão zero) |
| `tests/test_ui2_layout.cpp` (FASE 2) na suíte | **42/42 OK** (regressão zero) |
| `tests/test_ui2_transform.cpp` (FASE 3) na suíte | **31/31 OK** (regressão zero) |
| `python3 scripts/build_tests.py` (249 fontes) | **compila** |
| `test_core` completo (GONI_SKIP=regress_streaming_paralelo,sentinela_r039 — os 2 pesados documentados da sandbox) | **0 teste(s) com falha** |
| `sh scripts/check_main.sh` | **VERDE (exit 0)** |
| `sh scripts/link_parity.sh` | **LINK PARITY OK (134 TUs — os 2 novos do ui2 entraram)** |
| Gates Python: docs_lint, ui_vocab, theme_hex, hierarchy, jni_parity, projects_ui, overlay_layout, reload_concurrency, glyph_source, gmesh_docs, gizmo_camera_medidas, release_identity, docs_lint_state | **TODOS VERDES** |
| scope_check | **VERDE** (o diff inteiro dentro de `ci/scope.txt`: `app/src/main/cpp/`, `tests/`, `docs/`, `.gitignore`) |
| glslang_check | **NÃO VERIFICADO na sandbox** (a ferramenta não existe aqui; NENHUM shader foi tocado — o job CI valida) |

Os 22 casos cobrem a lista OBRIGATÓRIA da ordem inteira: emissão de
quads sólidos (vértices/uv/cor/run exactos) · emissão de quads texturados
(slot por textura, tint por vértice) · contagem de quads nos batches
EXISTENTES (o tipo é static_assertado; a fusão dos runs; a ordem real de
emissão 0.7.4) · molduras (4 bandas sem sobreposição, o clamp) · cantos
(a escada de 19 quads, a cobertura por dentro, o rect cru <1, o NaN) ·
estados (os valores EXACTOS das 4 modulações, a cor viaja aos vértices) ·
transformações globais (os vértices contra a própria `transform_point`
da FASE 3 — translação/escala/espelho/rotações 90° e 30°) · clipping
rectangular reutilizável (interseção, UV interpolado, pilha aninhada, o
clip vazio recusa tudo, 16 níveis) · elementos completamente fora da
área visível (culling com e sem transformação, contadores) · imagens
válidas (o cache: hits/misses/resolutions) · imagens inválidas (a neutra
+ o miss em cache) · textura neutra de substituição (a tinta fixa, a
geometria pedida, o run com a textura neutra) · preservação de proporções
(contain_fit com números à mão, o rácio NUNCA muda) · modo contain (o
quad centrado com o aspecto, o contain com clip) · buffers reutilizados
(§7) · ausência de regressões nas FASES 1, 2 e 3 — mais os reforços: a
passagem de documento completa (os quads emitidos == o
`try_transformed_quad` da FASE 3 — a prova da geometria consumida), o
culling na passagem, o nó sem pintura/invisível não emite, o texto UTF-8
(glifos/penas/ausente/escala/clip/rotação/largura), a área lógica da
FASE 2 (os 4 viewports da casa: 2400×1080 revela −160..1440, o 720×1600
retrato) e as três medições de desempenho.

## §7 Resultados de desempenho (medições executadas)

Árvore de prova: raiz Fixed 1280×720 → C colunas Fixed 200×40 → L folhas
Fixed 120×40, todas PINTADAS (superfície+moldura = 5 quads/nó). Hospedeiro
da sandbox, `std::chrono::steady_clock`.

**A passagem completa `draw_document` (build dedicada g++ -O2, a MENOR de
20 passagens — o costume da casa; a mínima é o custo sem ruído):**

| Árvore (nós) | Passagem mínima | Por nó | Quads emitidos/passagem |
|---|---|---|---|
| 101  | 15.4 µs | 0.153 µs | 505 |
| 501  | 76.9 µs | 0.154 µs | 2 505 |
| 1001 | 154.6 µs | 0.154 µs | 5 005 |

**Leitura honesta:** a escalabilidade é LINEAR (0.154 µs/nó constante —
o rácio 501/101 = 4.99× para 4.99× nós), cada nó pinta 5 quads em ~31 ns
(incluindo as 3 consultas O(1) às tabelas laterais + o culling + o clip +
a emissão). Na suíte (g++ -O1) a mesma passagem: 17.5 / 87.2 / 229.6 µs —
a mesma ordem de grandeza. NOTA: medições do SANDBOX x86_64, não do
Realme C33 (sem dispositivo na sandbox) — são a ORDEM DE GRANDEZA no
alvo modesto, não a promessa de FPS no aparelho.

**Zero alocações por frame em estado estável — a prova com o CONTADOR do
próprio ASan** (`__sanitizer_get_current_allocated_bytes`, símbolo fraco:
corre nas builds ASan, a build plain tem a prova ESTRUTURAL): os bytes
vivos do heap ANTES == DEPOIS do frame idêntico (3 frames medidos); a
estrutura: os MESMOS objectos `QuadBatch` por frame (endereços estáveis),
as MESMAS contagens de vértices, a capacidade `reserve()` de `init()`
SOBREVIVE ao `clear()` (sem shrink, sem realloc), a pilha de clips e os
slots de imagens são arrays FIXOS, o cache de refs é o array fixo de 32 —
o caminho por frame não tem UMA alocação (afervado nos casos
`ui2_render_buffers_reutilizados`).

**A lição colada (a honestidade de engenharia da casa):** a 1.ª versão
da prova media com um override GLOBAL de `operator new`/`delete` — o ASan
apanhou o override a quebrar o `safstream_cena_sintetica_65535` (que
passa LIMPO na FASE 3 pura sob ASan — verificado por build da FASE 3 sem
os ficheiros desta fase): o override desviava as alocações do runtime e
misturava famílias new/free. A 2.ª lição (a mesma sessão): o ASan
também apanhou uma VIOLAÇÃO ODR — o `struct Cenario` global deste teste
colidia com o `struct Cenario` global do `test_ui2_transform.cpp` (dois
ctors COMDAT, o linker escolheu o da FASE 3 — o deste ficheiro nunca
corria). As duas foram curadas no próprio teste (namespace anónimo +
nome único; o contador do ASan no lugar do override) e ficam registadas
aqui para as fases seguintes.

## §8 Limitações conhecidas (honestas)

1. **Sem build Android na sandbox** (sem SDK/NDK): a prova de compilação
   da APP é a paridade no hospedeiro (134 TUs ligam) + a suíte; o job NDK
   do CI confirma no push (o ui2/ compila contra os MESMOS headers
   GL-free que a app já compila — o risco residual é mínimo, mas NÃO
   verificado em arm64 nesta sessão).
2. **A pintura é genérica**: a passagem de documento desenha superfície
   + moldura + cantos + estado por `PaintStyle` (a tabela lateral — o
   padrão F2/F3); os 17 componentes com skins próprias ficam para a
   FASE 5 (a ordem manda). Sem registo de pintura o nó não emite NADA
   (o comportamento honesto, afervado).
3. **O clip antes de rodar** (a aproximação documentada da casa 0.8.6):
   um elemento rodado dentro de um scroll recorta-se aproximado nos
   cantos — a MESMA política do `UiContext` de sempre.
4. **Os cantos são a escada de 4 passos** (a cobertura por dentro): o
   desenho é o look da casa, não o arco perfeito (a escada sub-cobre o
   círculo em lascas finas — o preço da economia de 19 quads).
5. **O cache de imagens**: 32 entradas, refs ≤ 63 caracteres (maiores
   resolvem SEM cache, o caminho raro documentado); o LRU é por carimbo
   de consulta; `clear_cache()` cabe ao TERM_WINDOW da integração.
6. **Estados pré-calibrados**: as constantes da modulação (12% branco /
   ×0.78 / luma 55% + α×0.38) são os defaults da FASE 4 — a FASE 5 pode
   afinar por tipo de componente (as fórmulas ficam documentadas em §4).
7. **A passagem `safstream` sob ASan rebenta POR BUG DO PRÓPRIO
   libsanitizer** (LargeMmapAllocator — as alocações gigantes da cena
   sintética 65535) — reproduzido IDÊNTICO na FASE 3 pura (sem os
   ficheiros desta fase); os `elog_init_em_pasta`/`prova_final_010m`
   sob ASan também são pré-existentes. A prova ASan desta fase é o
   ficheiro novo ISOLADO (22/22, 0 erros/0 fugas) — o MESMO padrão de
   prova das FASES 1–3.
8. **glslang_check não corre na sandbox** (ferramenta ausente; nenhum
   shader tocado — o CI valida essa camada).
9. **O `submit` não é exercitado no teste puro** (nenhuma GPU no teste —
   a ordem manda): o caminho chama a API `submit` de sempre com os MESMOS
   argumentos do `endFrame` do UiContext (o contrato por inspeção + a
   igualdade estrutural dos runs); a primeira prova ao vivo é a
   integração da FASE 5.

## §9 Publicação (branch, commit, CI — o veredicto REAL colado)

- **Branch**: `ui2/phase-4-renderer` (criada a partir do `11535cf31` da
  `ui2/phase-3-transform`; SEM merge para `main`, SEM force push).
- **SHA do commit de código**:
  `5530df7e91c66884aa30a86e53300711b49408db` — confirmado no GitHub:
  o `git ls-remote` devolve EXACTAMENTE este SHA em
  `refs/heads/ui2/phase-4-renderer`, e os ficheiros do diff estão
  presentes no commit remoto (a API do GitHub devolve 200 a cada um:
  UIRenderer.cpp, UIAsset.cpp, test_ui2_render.cpp,
  RELATORIO-UI2-FASE4.md).
- **CI (o run REAL do SHA 5530df7e)**: run `50289555324`,
  https://github.com/criandojogodenovo-sketch/Illusion/actions/runs/50289555324
  — **completed / success**, com os jobs:
  - `Testes do core (Linux)`: **success** (a suíte inteira com os 22
    casos novos da FASE 4 ao lado dos 18 da FASE 1, dos 42 da FASE 2 e
    dos 31 da FASE 3 + TODOS os gates do job: scope-check, docs-lint,
    STATE, ui-vocab, theme-hex, hierarchy, gizmo, compilação do
    test_core, execução ao vivo + ctest, check_main, link_parity,
    jni_parity, projects_ui, overlay_layout, reload, glyph_source);
  - `C33 virtual (dispositivo + sentinelas + gates)`: **success** (o
    replay + os gates do dispositivo virtual);
  - `APK release arm64 (assinado via secrets)`: **success** — o BUILD
    ANDROID ARM64 compilou a lib inteira com o `ui2/UIRenderer.cpp` e o
    `ui2/UIAsset.cpp` novos dentro (a primeira compilação ARM64 da
    FASE 4 — a prova de dispositivo do renderer);
  - `verify-entry-symbols`: **success**;
  - `init-keystore`: skipped (sem secrets configurados nesta sessão —
    o comportamento documentado da casa, o APK job assina pelo caminho
    previsto).

O registo do CI nos livros da casa segue o padrão do RELATORIO-1.2.1 §9:
o veredicto colado DEPOIS de o run existir — o commit de documentação
que cola este §9 dispara o SEU run, que também tem de terminar verde (o
fecho da publicação).

## §10 As FASES 1, 2 e 3 continuam intactas

- NENHUM ficheiro `ui2/` das fases anteriores foi modificado (`UID.*`,
  `UIComponent.*`, `UIHierarchy.*`, `UIDocument.*`, `UILayoutTypes.h`,
  `UIViewport.*`, `UILayoutEngine.*`, `UITransformTypes.h`,
  `UITransformEngine.*` intocados — só os 2 CMakeLists de integração, o
  `.gitignore` e os ficheiros novos entraram no diff).
- `tests/test_ui2_core.cpp`: **18/18**, `tests/test_ui2_layout.cpp`:
  **42/42**, `tests/test_ui2_transform.cpp`: **31/31** na suíte completa
  (a FASE 4 regressou ZERO ao lado delas).
- O caso `ui2_render_regressao_fases_1_2_3` afia a coexistência: com o
  renderer montado e a desenhar, os rects do layout e as matrizes do
  transform seguem EXACTOS, o `doc.validate()` segue vivo, e o `move` da
  FASE 1 + o re-layout da FASE 2 + a re-passagem da FASE 3 funcionam.

**A FASE 4 está implementada, afervada e publicada. Não avancei um
único passo para a FASE 5 (os 17 componentes) — aguardo a revisão
deste relatório.**
