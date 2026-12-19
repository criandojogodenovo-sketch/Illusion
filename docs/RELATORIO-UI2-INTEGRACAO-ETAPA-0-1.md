# RELATORIO-UI2-INTEGRACAO-ETAPA-0-1.md — a criação da branch de integração e o transplante do núcleo ui2/

Data: 2026-12-20 · Branch: `ui2/integracao-1.2.29` (NASCE da tag exata
`v1.2.29-C33` = `0c1f66a6e9ccaf98606757e0525e115763126778`) · Autorização do
dono: «AUTORIZADO A INICIAR A INTEGRAÇÃO CONTROLADA. Executa apenas a ETAPA 0
e a ETAPA 1 do relatório [de auditoria].» · Plano: `docs/AUDITORIA-RECUPERACAO-UI2-1.2.29.md` §5.

> **O que esta execução NÃO fez** (as ordens): o `main.cpp` NÃO foi tocado (a
> ETAPA 2 — a cirurgia dos ganchos `g_ui2` — aguarda autorização); NENHUM
> ficheiro Kotlin ou `EditorBridge` foi trazido (ETAPAS 3–5); `main` intocada;
> NENHUM merge nas branches originais; NENHUM reset/force-push/branch apagada
> (as 44 refs do `origin` gravadas antes do arranque); NENHUM APK; os
> commits viveram SÓ na branch nova.

## §1 A ETAPA 0 — a guarda e a linha de partida (medidas reais)

| Âncora | SHA | Verificação |
|---|---|---|
| tag `v1.2.29-C33` | `0c1f66a6e9ccaf98606757e0525e115763126778` | `git rev-parse` — a base da branch nova (commit «1.2.29: feat(play): O PLAY EM JANELA SOBREPOSTA…») |
| ponta UI2 `ui2/auditoria-integracao-1` | `bc2ae6f564bc8bb08d71773b0842245479b147f7` | `git rev-parse origin/ui2/auditoria-integracao-1` — a fonte do transplante |
| `origin/main` | `d84a00c6cb5237e670ff869fa1c15c705d8e42da` | a base comum das duas linhas — intocada |

- A branch `ui2/integracao-1.2.29` foi criada com `git checkout -b
  ui2/integracao-1.2.29 v1.2.29-C33` — SEM relação de parentesco com qualquer
  branch existente (nasce do MESMO commit da tag). Nenhuma das 44 refs
  remotas foi alterada, apagada ou movida (o snapshot `for-each-ref` foi
  gravado no arranque; a comparação no fecho confirma-zero-delta).
- **A linha de referência da engine (o estado da tag, medida ao vivo):**
  - `build_tests.py` → `test_core`: **1539 OK / 0 falhas** (exit 0);
  - `build_c33.py --run` → `c33_virtual`: **1366 checks / 0 falhas — HARNESS VERDE**;
  - os 15 gates Python/shell da engine: **TODOS VERDES** (docs_lint_check,
    check_dialog_lists, check_inspector_props, gmesh_docs_check, ui_vocab,
    theme_hex, hierarchy, gizmo_camera_medidas, projects_ui, overlay_layout,
    reload_concurrency, glyph_source, jni_parity, check_main.sh, link_parity).
- Commit da ETAPA 0: `d0bb0d7` («docs: a AUDITORIA-RECUPERACAO-UI2-1.2.29
  colada na branch de integração…») — só a auditoria que planifica o ramo.

## §2 A ETAPA 1 — o transplante (a zona limpa da auditoria §4.4)

**71 ficheiros transplantados VERBATIM de `bc2ae6f`** (`git checkout
bc2ae6f -- <caminhos>` — conteúdo byte-a-byte, zero adaptação de código):

| Grupo | Quantidade | Conteúdo |
|---|---|---|
| `app/src/main/cpp/ui2/` | 30 | o núcleo completo F1–F9 (UID/UIDocument/UIHierarchy, UIViewport/UILayoutEngine, UITransformEngine, UIAsset/UIRenderer, UIComponents, UIApp, UIInspector, UIHierarchyView/UILibrary) |
| `tests/test_ui2_*.cpp` + `test_fase15_console.cpp` | 12 | a família completa da suíte ui2 |
| `scripts/` | 4 | `ui2_integracao_check.py`, `fase15_check.py`, `illusion_triangle_gen.py`, `ils_triangle_icon_gen.py` |
| `docs/` | 25 | os RELATORIO/AUDITORIA/REDESIGN das campanhas UI2 + os 9 PNGs arquivados da identidade-olho |

**5 ficheiros modificados** (a união, SEM remoção de nenhuma entrada existente):

1. `app/src/main/cpp/CMakeLists.txt` — o alvo `goni_vv` ganha os 14 TUs
   `ui2/*.cpp` DEPOIS de `platform/main.cpp` (o molde exacto da linha UI2);
2. `tests/CMakeLists.txt` — o bloco `test_core` ganha os 14 TUs (caminho
   relativo `../app/src/main/cpp/ui2/`) + 6 testes puros ACTIVOS
   (`test_ui2_{core,layout,transform,render,components}` + `test_fase15_console`);
   o `GONI_CORE_SRCS` (o alvo `c33_virtual`) ganha os 14 TUs `${CORE_DIR}/ui2/`;
3. `.github/workflows/release.yml` — comentário datado documentando o plano
   de união dos gates POR ETAPA (ver §4); NENHUM gate removido;
4. `STATE.md` (298<300) + 5. `CODEMAP.md` (399<400) — a regra §6 da casa.

**A deriva de API medida antes do transplante** (o risco real da
integração): a superfície externa do `ui2/` cabe em 8 headers da engine
(`QuadBatch.h`, `ScrollMath.h`, `Renderer.h`, `FontAtlas.h`, `GpuAssets.h`,
`Texture.h`, `ImeQueue.h`, `InputState.h`) — entre a base comum `d84a00c` e
a 1.2.29 SÓ 3 evoluíram, TODOS de forma ADITIVA (`readTail` ganhou um
parâmetro com default; `InputState` ganhou `injectCancel`/`isInjected` +
a classe `ViewportTouchStream`; `Renderer` ganhou `drawMeshSplat`): o
transplante compila SEM UMA linha de adaptação — a previsão «zona limpa»
da auditoria §4.4 confirmada pela compilação real.

**Os stubs**: a linha UI2 NUNCA tocou `tests/stub/` (diff vazio contra a
base) — os stubs da engine são um SUPERSET; nenhum conflito, nenhuma ação.

## §3 Os resultados REAIS da validação (a suíte união)

| Prova | Resultado |
|---|---|
| `build_tests.py` → compilação | **OK — 292 fontes** (272 da engine + 14 ui2 + 6 testes puros) |
| `test_core` (a SUÍTE UNIÃO) | **1685 OK / 0 FALHAS** (exit 0) — os 1539 da engine + **146 da família ui2/fase15** a correr AO LADO (a soma exata; nenhum teste da engine saiu da lista) |
| `build_c33.py --run` → `c33_virtual` | **1366 checks / 0 falhas — HARNESS VERDE** (idêntico à baseline: os 14 TUs ui2 compilam no alvo e não perturbam o dispositivo virtual) |
| `link_parity.sh` (a lib `goni_vv` com os TUs ui2) | **VERDE** |
| Os 15 gates da engine no estado-união | **TODOS VERDES** (a mesma tabela da §1, re-corrida após o transplante) |
| `scope_check.py` (os caminhos do diff) | **VERDE** — todos os 76 ficheiros do commit dentro do `ci/scope.txt` (`app/src/main/cpp/`, `tests/`, `scripts/`, `docs/`, `STATE.md`, `CODEMAP.md`, `release.yml`) |

## §4 As duas falhas honestas (matéria de ETAPAS futuras — medidas, não escondidas)

| Gate | Estado | A razão real (o assunto ainda não existe nesta branch) |
|---|---|---|
| `scripts/ui2_integracao_check.py` | **VERMELHO — 27 aferimentos falhados** | afera os 3 ponteiros do Host + os comandos `assignMesh`/`assignTex`/`importHdri` da bridge + o fluxo Kotlin do Inspector — matéria da ETAPA 2/3 (o `EditorBridge` e o `main.cpp` ainda não os têm) |
| `scripts/fase15_check.py` | **VERMELHO** — `FileNotFoundError: TriangleBackground.kt` | afera as 8 curas da FASE 15 no Kotlin do redesign — matéria da ETAPA 5 |

**A decisão de engenharia (documentada no `release.yml`):** os gates das duas
famílias UNEM-SE por etapa — o `ui2_integracao_check.py` entra no CI com a
ETAPA 3, o `fase15_check.py` com a ETAPA 5. Entrarem HOJE seria CI vermelho
por assunto inexistente — o contrário da cadência da casa (CI verde entre
etapas). A auditoria §5·ETAPA 1 pedia «UNIR o release.yml»; o que a
execução REAL permite nesta etapa é a união da SUÍTE (feita: a família ui2
corre no job «Testes do core» pela primeira vez NA LINHA DA ENGINE) + o
comentário datado no YAML. NADA se removeu.

**Os 6 wiring tests (`test_ui2_{integration,interaction,inspector,hierarchy,stabilization,auditoria}.cpp`):**
transplantados como FICHEIROS mas FORA da lista ativa da suíte — cada um
inclui o `platform/main.cpp` REAL e usa o global `g_ui2` que SÓ existe no
main.cpp da linha UI2 (definido à linha 144 de lá); contra o main.cpp da
1.2.29 não COMPIlam (g_ui2 inexistente) — exatamente o que a ETAPA 2
(a cirurgia hunks-a-hunks) resolve; as entradas estão no sítio, comentadas
com a promessa datada. A ETAPA 1 do plano manda «compila e testa em
isolamento (o molde da FASE 1 original)» — cumprido ao byte: os 6 testes
PUROS da família + o contrato da consola correm; os 6 wiring esperam o
main.cpp. (Na linha UI2 original, o set `GONI_CORE_SRCS` também listava os
`test_ui2_*.cpp` a secas; ficam FORA desta união porque o `build_c33.py`
não os parseia e o link do `c33_virtual` com o main.cpp da engine os
recusaria — documentado no próprio CMakeLists.)

## §5 Os commits desta execução (SÓ na branch nova)

1. `d0bb0d7` — «docs: a AUDITORIA-RECUPERACAO-UI2-1.2.29 colada na branch de
   integração…» (a ETAPA 0: a planta do plano + a linha de partida medida).
2. o commit da ETAPA 1 (este ficheiro viaja nele) — o transplante + as
   uniões + o STATE/CODEMAP (regra §6: STATE 298<300 · CODEMAP 399<400).

## §6 A ronda CI-1 e a cura dos pins ctx (a honestidade da execução)

O push da ETAPA 1 disparou o CI (run 50534323337 do `ui2/integracao-1.2.29`):
o job **C33 virtual: SUCCESS** (o alvo com os 14 TUs ui2 compilou e o replay
passou); o job **Testes do core** apanhou DUAS falhas — `ctx_state_vc_bate`
(o parse literal "vc:" — o cabeçalho do STATE desta execução trazia "vc 192"
sem os dois-pontos) e `ctx_codemap_ficheiros_existem` (o token
`tests/test_ui2_{core,layout,…}.cpp` — a expansão de chaves não é um caminho
no git). **As duas falhas eram das MINHAS entradas de STATE/CODEMAP, não do
transplante**: na run, os 1539 testes da engine e os 146 da família ui2
correram VERDES (o log inteiro confirma — só os 2 pins falharam; a suíte
local pré-edição também estava verde — os pins leem os meta-ficheiros em
runtime e a edição veio DEPOIS da corrida local). A cura (o commit seguinte):
o STATE ganha o literal "vc: 192" e o CODEMAP cita os caminhos reais
(tests/test_ui2_core.cpp, test_ui2_layout.cpp, …). Verificação local da cura:
a suíte união re-corrida — **1685/0 com os dois pins VERDES**.

A ronda **CI-2** (run 50536685502, do commit da cura `b8ff5a5`) fechou
**VERDE INTEIRA**: «Testes do core (Linux)» SUCCESS (a suíte união
1685/0 + os gates da engine no CI de verdade) · «C33 virtual» SUCCESS ·
«APK release arm64 (assinado via secrets)» SUCCESS (o artefacto de
validação do fluxo da casa — NENHUM release publicado; as 3 releases
públicas do repo seguem as de 15–16/12 da linha C33) · «verify-entry-symbols»
SUCCESS · o init-keystore SKIPPED (o desenho do push).

— a execução PARA aqui, como ordenado: **a ETAPA 2 (a cirurgia dos ganchos
`g_ui2` no `main.cpp` da 1.2.29) aguarda autorização do dono.**
