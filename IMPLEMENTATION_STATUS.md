# IMPLEMENTATION_STATUS.md — o estado da implementação (evidências reais)

> 1.2.5 (vc 168) · 2026-12-03 · regra da casa: **nada de apresentar
> planeado como feito** — cada linha abaixo tem evidência (teste corrido,
> comando, ficheiro:linha). A verdade é o código; este ficheiro é o índice
> das evidências da campanha corrente. O estado POR SISTEMA vive no
> STATE.md; a arquitetura e as próximas fases vivem nos ADRs (docs/adr/);
> o detalhe desta campanha no docs/RELATORIO-1.2.5.md.

## A campanha 1.2.5 — ADRs + V.ONI FASE 1 (FECHADA no código)

| Item | Estado | Evidência |
|---|---|---|
| 10 ADRs da arquitetura global | **FEITO** | `docs/adr/ADR-001..010-*.md` (10 ficheiros; cada um com contexto/problema/decisão/alternativas/consequências/dependências/compatibilidade/riscos/critérios de aceitação) |
| `destroy("alvo")` — soft, sandbox-safe | **FEITO** | `app/src/main/cpp/core/Scene.{h,cpp}` (`deactivate`/`revive`) · `voni/VoniEngineHost.cpp` (`destroyTic`) · `voni/VoniVm.cpp` (`cmdDestroy` + `kCommands`) · `core/PlaySnapshot.h` (`actives` + revive-no-restore) |
| `playSound(clip, volume?, loop?)` / `stopSound()` | **FEITO** | `voni/Voni.h` (virtuals append-only) · `voni/VoniEngineHost.{h,cpp}` (hooks `AudioPlayFn/AudioStopFn`) · `core/VoniSystem.{h,cpp}` (`setAudioFns`, `Run::voices`, `killVoices` nos 5 fins de run) · `platform/main.cpp` (`voniInstallHooks` → `audioClipFor` + `g_audioEngine`) · `voni/VoniRegistry.cpp` (3 entradas `Kind::Comando` com Docs) |
| Referência pública regenerada (R-013) | **FEITO** | `voni_refgen` corrido → `VONI_referencia.md` + `llms-full.txt` (+27 linhas cada, `git diff --stat`) |
| Pins novos | **FEITOS** | 15: 11 em `tests/test_voni.cpp` + 4 em `tests/test_wiring092.cpp` (a lista verbatim no RELATORIO-1.2.5.md §2) |

### A validação (o que CORREU nesta sandbox — g++ 14.2, Linux, 2 cores)

| Verificação | Resultado |
|---|---|
| Baseline PRÉ-mudança (árvore de partida) | `test_core` = **1 falha AMBIENTAL** (`sentinela_r039_50m_verts_ram_pico_512mb`: gera fonte de 1754 MB → errno 28/ENOSPC, disco da sandbox; **pré-existente, não é regressão**) |
| Pós-mudança, `test_core` completo (rebuild limpo, 247 fontes) | **1399 OK · 2 falhas COM CAUSA CONHECIDA** (a run `final_run4`, sem abort): (1) `sentinela_r039_…` — a ambiental ENOSPC da sandbox, pré-existente; (2) `ctx_codemap_ficheiros_existem` — afere `git ls-files` e `docs/adr/` ainda não estava commitado NA ALTURA DA RUN (passa no commit; verificável com `GONI_ONLY=ctx_codemap_ficheiros_existem`). Zero falhas novas da campanha; os 15 pins novos VERDES; a flake conhecida do streaming (ver linha seguinte) NÃO se manifestou nesta run. |
| Grupos isolados (`GONI_ONLY`): `destroy_` · `play_sound` · `stop_sound` · `voni_destroy_soft` · `voni_som` · `play_snapshot_repoe` · `regress_bije` · `ctx_codemap_curto` · `ctx_codemap_paths` | **0 falhas em todos** |
| `regress_streaming_paralelo` (a corrida latente CONHECIDA — §0/§7 do STATE.md, «o residual ≥7 workers segue ABERTO — pré-existente na base») | **3/3 VERDE em isolado**; numa das runs de suíte inteira nesta sandbox de 2 cores manifestou-se (SIGSEGV, aborta a run — o passo TSAN do CI é continue-on-error por isto mesmo). Nenhuma linha do caminho de streaming foi tocada nesta campanha. |
| Gates locais (os do job `core-tests`): `docs_lint_check` · `check_dialog_lists` · `check_inspector_props` · `ui_vocab_check` · `theme_hex_check` · `hierarchy_check` · `gizmo_camera_medidas` · `gmesh_docs_check` · `jni_parity` · `check_main.sh` | **TODOS VERDES** ( corridos a 2026-12-03 nesta sandbox) |
| **NÃO corrido aqui** (limitação da sandbox) | build Gradle/Kotlin do APK (sem Android SDK — `check_main.sh` cobre a sintaxe C++ dos TUs device-only com stubs) · alvo `c33_virtual` (exige cmake; a sandbox não tem — o CI corre) · goldens no device · **o Realme C33 físico** (é do dono) |

### O que NÃO foi implementado (por desenho — ver ADRs)

- Destroy REAL estrutural (remover o TIC da cena) — fase futura (ADR-003:
  exige snapshot de existência para o sandbox do Play).
- Som que sobreviva à run (`playSoundGlobal`), dicionários, classes, gravação
  por script, Blueprint visual — fases futuras (ADR-003/ADR-005/ADR-008).
- TODAS as outras fases dos ADRs (colisores P1/P2/P3, interpolação de
  render, 2.º botão, widgets, água, splines, NPC, veículos, diálogos,
  pack-player…) — **aguardam CONTINUAR do dono** (STATE.md §3).

## As próximas fases (a ordem recomendada — 2 de cada vez)

Fase A: ADR-001 P1 (parâmetros dos colisores no Inspector) + P2
(restituição + onHit para a V.ONI). Fase B: ADR-004 P1 (2.º botão de
ação) + ADR-005 P1 (InputText). Fase C: água SIMPLES + vegetação de
capim (ADR-006). Fase D: NPC por waypoints + diálogos (ADR-008). Fase E:
carro + pack-player com splash «Powered by Illusion» (ADR-008/010).
Cada fase: pins + goldens + CI verde + relatório + PARAR.
