# RELATÓRIO — ILLUSION UI 2.0 · FASE 3: TRANSFORM SYSTEM

> Continuação directa da FASE 2 (aprovada e publicada no `1126e5e`, CI
> verde no run `50162772659`). O sistema de transformações vive em
> `app/src/main/cpp/ui2/` ao lado do núcleo e do motor de layout —
> independente de OpenGL, Android, JNI e Jetpack Compose; assente na
> ÚNICA árvore do UIDocument e na tabela lateral do UILayoutEngine (sem
> segunda árvore, sem cópias por frame). O renderer antigo, o
> UiContext/UiRuntime, o editor Compose, os gizmos e o TouchControls
> seguem INTOCADOS (a ordem da FASE 3 manda: gizmos, interface Compose,
> painel de propriedades, selecção por toque, renderização, arrastar-e-
> largar, undo/redo e novos componentes visuais ficam PARA AS FASES
> SEGUINTES — consumidores deste sistema).

## §1 Arquitectura implementada

Três TU novos no `ui2/` (namespace `vv::ui2`, C++17, zero headers da
engine — verificado igual às FASES 1 e 2), mais o ficheiro de testes:

- **UITransformTypes.h** — os tipos puros: `Mat2D` (a matriz AFIM 2D
  em 6 floats `a b c d tx ty`, convenção vector-coluna — `p' = M·p`),
  com a matemática TODA: primitivos (`translation/rotation_deg/scaling`),
  composição (`operator*` aplica a da DIREITA primeiro), aplicação a
  pontos, determinante, INVERSA afim com recusa de singularidade
  (`kDetEpsilon = 1e-12`), `is_identity/is_finite`; `TransformStyle` (o
  paralelo directo do `LayoutStyle` da FASE 2: posição adicional X/Y,
  pivô X/Y normalizado, rotação em graus, escala X/Y — IDENTIDADE por
  defeito); `Quad` (o rectângulo transformado pelos quatro cantos) e
  `quad_bounds` (o AABB de 8 comparações — o culling/hit-test grosseiro
  das fases futuras).
- **UITransformEngine.h/.cpp** — o MOTOR: tabela lateral de
  transformações por UID (o MESMO padrão estrutural da FASE 2 — não é
  uma segunda árvore: aqui não há nenhuma ligação pai/filho, só valores
  por identidade), o cache das matrizes LOCAIS e GLOBAIS, a descida
  pré-ordem que vigia os rects-base, a invalidação de DESCENDENTES, as
  conversões local⇄global e entre componentes, a varredura de órfãos e
  os contadores honestos (`Stats`: updates, recomposições locais,
  globais, varreduras — o cache é AFERVADO, não afirmado).
- **tests/test_ui2_transform.cpp** — 31 casos com números calculados à
  mão (a lista obrigatória inteira da ordem + reforços).

O CONTRATO CENTRAL (a regra da ordem): o rectângulo calculado pelo
UILayoutEngine é a GEOMETRIA-BASE — o UITransformEngine SÓ O LÊ
(`find_rect`, uma API pública da FASE 2) e nunca escreve uma linha do
layout. Nenhum ficheiro `ui2/` das FASES 1 e 2 foi tocado (o diff vive
só nos CMakeLists de integração + os ficheiros novos).

## §2 Ficheiros criados (4)

```
app/src/main/cpp/ui2/UITransformTypes.h    (241 linhas — os tipos puros)
app/src/main/cpp/ui2/UITransformEngine.h   (206 linhas — o motor)
app/src/main/cpp/ui2/UITransformEngine.cpp (419 linhas — a passagem)
tests/test_ui2_transform.cpp              (1314 linhas, 31 casos)
docs/RELATORIO-UI2-FASE3.md                (este relatório)
```

Ficheiros eliminados: NENHUM.

## §3 Ficheiros modificados (2 — os pontos de integração)

- `app/src/main/cpp/CMakeLists.txt` — a fonte `ui2/UITransformEngine.cpp`
  entra no alvo `goni_vv` (lista plana da casa), ao lado das 6 das fases
  anteriores. A engine CONTINUA sem referenciar o ui2: nenhum include
  novo fora do `ui2/` (o renderer liga nas fases seguintes).
- `tests/CMakeLists.txt` — a fonte + `test_ui2_transform.cpp` entram no
  alvo `test_core` da suíte do host (o padrão das fases anteriores; o
  `scripts/build_tests.py` varre-o: 246 fontes no total).

## §4 As fórmulas matemáticas (a fonte de verdade da FASE 3)

**A matriz LOCAL** (o conteúdo do componente `0..w × 0..h` → o espaço
do conteúdo do pai; a raiz: o espaço global do documento):

```
rect    = o rectângulo-base do layout (absoluto, do find_rect)
l       = rect.pos − rect_do_pai.pos        (a raiz: rect.pos)
pv      = clamp01(pivot) · rect.size        (o pivô em coords locais)
M_local = T(l + pv + position) · R(θ) · S(sx, sy) · T(−pv)
```

Aplicada a um ponto do conteúdo: primeiro o pivô vai à origem
(`T(−pv)`), depois a escala nos EIXOS do componente (`S`), depois a
rotação (`R`), e por fim o resultado volta ao sítio do layout (`l + pv`)
DESLOCADO por `position`. Com a forma identidade (`position (0,0)`,
`pivot (0.5,0.5)`, `θ 0`, `escala (1,1)`) a matriz reduz-se a `T(l)` —
o quad transformado COINCIDE EXACTAMENTE com a geometria-base
(afervado nos testes 1 e 18/19).

**A composição hierárquica** (as globais em cascata):

```
M_global = M_global_do_pai · M_local
```

**A rotação** em graus POSITIVOS é HORÁRIA no ecrã (Y cresce para baixo
— o espaço lógico da FASE 2): `R(90°)·(1,0) = (0,1)`. Os graus são
normalizados por `fmod(±360)` (exacto para finitos — ângulos que crescem
com animações acumuladas não perdem precisão).

**A inversa** (afim):

```
det = a·d − b·c
A⁻¹  = (1/det)·[ d  −b ; −c  a ]    ·    t' = −A⁻¹·t
```

com a RECUSA determinística `|det| ≤ 1e-12` (a escala ZERO colapsa a
matriz — singular; a inversa nunca mente precisão, devolve `false` e o
parâmetro de saída fica INTOCADO).

**A sanidade determinística da composição** (o contrato da FASE 3 —
nenhum NaN/infinito passa): `position/rotation/scale` passam por
`finito()` (NaN e ±infinito → 0); `pivot` passa por `clamp01` (NaN→0,
fora de [0..1]→1 — o contrato da FASE 2 reutilizado); a escala NEGATIVA
é legítima (espelho); a escala ZERO é legítima (colapso determinístico).
A matriz composta é SEMPRE finita (afervado em teste).

**As conversões** (com a global em cache):

```
local→global     = M_global · p
global→local     = M_global⁻¹ · p        (recusa se singular)
A→B (conteúdos)  = M_B⁻¹ · M_A · p        (o caminho do picking futuro)
```

**O rectângulo transformado** — os QUATRO cantos do conteúdo
(`(0,0) (w,0) (w,h) (0,h)`) pela `M_global` (um rect rodado deixa de ser
axis-aligned — o `Quad` é a figura honesta; o AABB envolvente é o
`quad_bounds`).

## §5 Contratos de integração

1. **A ordem das passagens**: layout PRIMEIRO, transform DEPOIS —
   `layout.layout_if_dirty(doc)` → `trans.update_if_dirty(doc, layout)` →
   o renderer lê as matrizes. As consultas (`global_matrix_of`,
   `try_transformed_quad`, `local_to_global`, `try_global_to_local`,
   `try_convert_point`) são O(1) contra o CACHE — ZERO trabalho por frame
   quando nada muda (medições no §7).
2. **A geometria-base é intocável**: o motor de transform LÊ `find_rect`
   e nunca escreve no UILayoutEngine — afervado nos testes 18/19/20 (os
   rects do layout seguem EXACTOS com transformações montadas).
3. **Mudanças de LAYOUT são apanhadas sozinhas**: a passagem compara o
   rect-base usado com o actual (o vigia da FASE 3 — o estilo muda, o
   viewport muda, o layout re-corre: as matrizes seguem SEM nenhuma
   chamada de invalidação manual; afervado no teste 24). Nenhuma
   modificação do UILayoutEngine foi preciso (a sua API pública bastou).
4. **A invalidação desce** (o inverso da FASE 2, que sobe): mudar a
   transformação de um nó suja o nó E A SUA SUBÁRVORE (as globais dos
   descendentes são compostas da do pai); mudar UMA FOLHA recompõe SÓ
   ela — nem o pai, nem os ascendentes (afervado com contadores no
   teste 17). `set_transform` é o caminho seguro (suja sozinho);
   `transform_of` é o bruto (o editor chama `invalidate` depois — o
   MESMO contrato do `style_of` da FASE 2).
5. **Move/reorder do documento**: a passagem segue a árvore AO VIVO —
   mudanças estruturais são apanhadas pela varredura (afervado no teste
   20: um `move` + re-layout + passagem segue a nova hierarquia
   sozinho, com as regras de invalidação do LAYOUT da FASE 2
   aplicadas antes — o contrato lá documentado).
6. **Órfãos varridos**: a tabela lateral segue a ÁRVORE ANEXADA — UIDs
   que saíram do documento (remoção/destruição) são varridos na
   passagem (a memória do C33 não acumula detritos de ciclos
   criar/destruir; afervado no teste 25). Um nó destacado perde o
   cache — quem o re-anexa re-aplica o estilo por `set_transform` (a
   política documentada; o estado de transformação é trivialmente
   re-aplicável pelo editor, ao contrário da posse estrutural).
7. **Sem base, sem valor**: um componente sem rect de layout (nunca
   arranjado, ou além do corte de profundidade) fica com a local
   identidade e SEM cache de global/quad — as consultas `try_*` recusam
   (`false`), as versões simples devolvem o ponto de ENTRADA (nunca um
   valor inventado) — afervado nos testes 22/26/27.

## §6 Resultados dos testes (executados, não afirmados)

| Prova | Resultado |
|-------|-----------|
| `tests/test_ui2_transform.cpp` isolado (31 casos) | **31/31 OK** |
| O mesmo sob `-fsanitize=address,undefined` | **OK — 0 erros/0 fugas/0 UB** (o ASan apanhou um use-after-free NO PRÓPRIO TESTE — o `folha->id()` lido depois do `remove` — corrigido no teste; o motor limpo) |
| `tests/test_ui2_core.cpp` (FASE 1) na suíte | **18/18 OK** (regressão zero) |
| `tests/test_ui2_layout.cpp` (FASE 2) na suíte | **42/42 OK** (regressão zero) |
| `python3 scripts/build_tests.py` (246 fontes) | **compila** |
| `test_core` completo (GONI_SKIP=regress_streaming_paralelo,sentinela_r039 — os 2 pesados documentados da sandbox) | **0 teste(s) com falha** |
| `sh scripts/check_main.sh` | **VERDE (exit 0)** |
| `sh scripts/link_parity.sh` | **LINK PARITY OK (132 TUs — o 1 novo do ui2 entrou)** |
| Gates Python: docs_lint (140 ficheiros), ui_vocab, theme_hex (0 hex), hierarchy, projects_ui, overlay_layout, reload_concurrency, glyph_source, gmesh_docs (2 docs/25 âncoras), gizmo_camera_medidas, jni_parity, release_identity (1.2.1/142) | **TODOS VERDES** |
| scope_check | **VERDE** (os 5 caminhos do diff dentro de `ci/scope.txt`: `app/src/main/cpp/`, `tests/`, `docs/`) |
| glslang_check | **NÃO VERIFICADO na sandbox** (a ferramenta não existe aqui; nenhum shader foi tocado — o job CI valida) |

Os 31 casos cobrem a lista OBRIGATÓRIA inteira da ordem — identidade ·
translação · rotação 90° · rotação 180° · escala uniforme · escala não
uniforme · pivô central · pivô personalizado · transformação combinada ·
pai/filho · três níveis · conversão local/global (e ENTRE componentes) ·
inversa · matriz não invertível · NaN e infinitos · invalidação de
descendentes · cache sem alterações · layout Hug · layout Stretch ·
regressão das FASES 1 e 2 — mais 11 de reforço: os primitivos da
`Mat2D` com números exactos (a base da cadeia de confiança), a raiz
transformada, o componente sem rect-base (e a base a entrar sozinha
depois), o espelho (escala negativa, det<0, invertível), a detecção de
mudança de layout SEM invalidação manual, os órfãos varridos, o limite de
profundidade (70 níveis — o layout recusa, o transform assenta sem
crash), o contrato da API (UIDs desconhecidos → nullptr/defeito/falso,
nunca um valor inventado; forget/clear) e as três medições de
desempenho.

## §7 Resultados de desempenho (medições executadas)

Árvore de prova: raiz Fixed 1280×720 → C colunas Fixed 200×40 → L
folhas Fixed 120×40. Hospedeiro da sandbox, g++ -O2,
`std::chrono::steady_clock`, média por passagem (os valores flutuam
entre execuções ±20%; o registo abaixo é de uma execução
representativa):

| Árvore (nós) | Passagem completa (update) | Incremental (set_transform folha + update_if_dirty) | Passagem limpa (update_if_dirty) | Consulta O(1) (global em cache) |
|---|---|---|---|---|
| 101  | 8.0 µs | 2.3 µs | 1.9 µs | 9 ns |
| 501  | 42.7 µs | 10.6 µs | 10.3 µs | 9 ns |
| 1001 | 83.0 µs | 21.2 µs | 20.6 µs | 9 ns |

Leitura honesta: a CONSULTA do renderer é O(1) PURA (~9 ns — ler a
matriz em cache; ZERO trabalho por frame quando nada muda); a passagem
incremental recompõe SÓ o ramo sujo (uma folha: 1 local + 1 global —
os contadores afervam); a passagem COMPLETA recompõe tudo (o caminho
forçado do `update`); a passagem LIMPA custa a VARREDURA de detecção
(O(n) comparações de rect-base + a varredura de órfãos — ZERO
recomposições, os contadores afervam: `local_recomputes == 0`).
A diferença para o zero-trabalho absoluto do `layout_if_dirty` da FASE 2
é deliberada e documentada: o UILayoutEngine não expõe contador de
versão (e a ordem manda não o modificar) — a comparação de rects é o
preço da AUTO-DETECÇÃO; quem quiser pular a varredura tem
`needs_update()` (a API honesta: há `set_transform` pendente?). Sob
ASan/UBSan os valores sobem ~6× (instrumentação) — os números de
referência são os de -O2. NOTA: medições do SANDBOX x86_64, não do
Realme C33 (sem dispositivo na sandbox) — são a ORDEM DE GRANDEZA no
alvo modesto, não a promessa de FPS no aparelho. Nenhuma alocação por
passagem (a tabela e o cache são membros; a descida usa a própria
recursão sobre a árvore VIVA; `set_transform` é o único a tocar a
tabela — por OPERAÇÃO, nunca por frame).

## §8 Limitações conhecidas (honestas)

1. **Sem build Android na sandbox** (sem SDK/NDK): a prova de
   compilação da APP é a paridade no hospedeiro (132 TUs ligam) + a
   suíte; o job NDK do CI confirma no push (o ui2/ é C++17 puro — o
   risco residual é mínimo, mas NÃO verificado em arm64 nesta sessão).
2. **A passagem limpa não é zero-trabalho** (§7): a varredura de
   detecção O(n) corre a cada `update_if_dirty` — o preço da
   auto-detecção de mudanças de layout sem tocar no UILayoutEngine. O
   RENDERER não chama a passagem por frame (só consultas O(1)); quem
   anima por frame paga a incremental do ramo sujo.
3. **A inversa é computada NA CONSULTA** (não cacheada): 12 multip. + 1
   divisão por `global_to_local` — irrelevante para o picking (toques
   raros) e para o editor (mousemove); cache da inversa fica para uma
   fase seguinte SE a medição de um consumidor real o pedir.
4. **A rotação normaliza por fmod, a precisão degrada para ângulos
   GIGANTES** (1e30 graus perde precisão no float — determinístico, sem
   crash; ângulos de UI reais vivem em ±360·k com k pequeno).
5. **Nó destacado perde o cache** (§5.6) — a política documentada; o
   editor re-aplica por `set_transform` (o estilo é trivialmente
   re-aplicável, ao contrário da posse estrutural da FASE 1).
6. **Além do corte de profundidade** (kMaxDepth=64, o MESMO piso do
   layout) os nós ficam SEM cache (não identidade — sem valor, consultas
   recusam): uma árvore que o layout já recusa não ganha transformações
   (afervado no teste 26; coerente com o piso da FASE 2).
7. **glslang_check não corre na sandbox** (ferramenta ausente; nenhum
   shader tocado — o CI valida essa camada).
8. **Livros da casa não tocados**: CODEMAP/STATE/CHANGELOG ficaram como
   estavam — o registo da campanha UI 2.0 vive nestes relatórios
   (RELATORIO-UI2-*), por a ordem da FASE 3 não os pedir e o dono não
   ter autorizado misturá-los com as campanhas da 1.2.x.

## §9 Publicação (branch, commit, CI — o veredicto REAL colado)

- **Branch**: `ui2/phase-3-transform` (criada a partir do `1126e5e` da
  `ui2/recovery-phase-1-2`; SEM merge para `main`, SEM force push).
- **SHA do commit de código**:
  `08f70ffe78ea433a73134550dd3761861359a679` — confirmado no GitHub:
  o `git ls-remote` devolve EXACTAMENTE este SHA em
  `refs/heads/ui2/phase-3-transform`, e os 7 ficheiros do diff estão
  presentes no commit remoto (a API do GitHub a cada um devolve 200 no
  ref do SHA).
- **CI (o run REAL do SHA 08f70ffe)**: run `50172906800`,
  https://github.com/criandojogodenovo-sketch/Illusion/actions/runs/50172906800
  — **completed / success**, com os jobs:
  - `Testes do core (Linux)`: **success** (a suíte inteira com os 31
    casos novos da FASE 3 ao lado dos 18 da FASE 1 e dos 42 da FASE 2 +
    todos os gates do job: scope-check, docs-lint, STATE, ui-vocab,
    theme-hex, hierarchy, gizmo, compilação do test_core, execução ao
    vivo + ctest, check_main, link_parity, jni_parity, projects_ui,
    overlay_layout, reload, glyph_source);
  - `C33 virtual (dispositivo + sentinelas + gates)`: **success** (o
    replay + os gates do dispositivo virtual);
  - `APK release arm64 (assinado via secrets)`: **success** — o BUILD
    ANDROID ARM64 compilou a lib inteira com o `ui2/UITransformEngine.cpp`
    novo dentro (a primeira prova arm64 do Transform System);
  - `verify-entry-symbols`: **success**;
  - `init-keystore`: skipped (sem secrets configurados nesta sessão —
    o comportamento documentado da casa, o APK job assina pelo caminho
    previsto).

  O registo do CI nos livros da casa segue o padrão do
  RELATORIO-1.2.1 §9: o veredicto colado DEPOIS de o run existir — o
  commit de documentação que cola este §9 dispara o SEU run, que também
  tem de terminar verde (o fecho da publicação).

## §10 As FASES 1 e 2 continuam intactas

- NENHUM ficheiro `ui2/` das fases anteriores foi modificado (`UID.*`,
  `UIComponent.*`, `UIHierarchy.*`, `UIDocument.*`, `UILayoutTypes.h`,
  `UIViewport.*`, `UILayoutEngine.*` intocados — só os 2 CMakeLists de
  integração e os ficheiros novos entraram no diff).
- `tests/test_ui2_core.cpp`: **18/18 OK** e `tests/test_ui2_layout.cpp`:
  **42/42 OK** na suíte completa (a FASE 3 regressou ZERO ao lado delas).
- O caso `ui2_transform_regressao_fases_1_e_2` afia a coexistência: com
  transformações montadas, os rects do layout seguem EXACTOS, o
  `doc.validate()` segue vivo, o `move` da FASE 1 + o re-layout da
  FASE 2 funcionam e a passagem do transform segue a nova árvore
  sozinha.

**A FASE 3 está implementada, afervada e publicada. Não avancei um
único passo para a FASE 4 (os consumidores: gizmos, painel de
propriedades, renderização) — aguardo a revisão deste relatório.**
