# IMPLEMENTATION_STATUS.md — o estado da implementação (evidências reais)

> 1.2.7 (vc 170) · 2026-12-04 · regra da casa: **nada de apresentar
> planeado como feito** — cada linha abaixo tem evidência (teste corrido,
> comando, ficheiro:linha). A verdade é o código; este ficheiro é o índice
> das evidências da campanha corrente. O estado POR SISTEMA vive no
> STATE.md; a arquitetura e as próximas fases vivem nos ADRs (docs/adr/);
> o detalhe desta campanha no docs/RELATORIO-1.2.7.md.

## A campanha 1.2.7 — OS WIDGETS DE JOGO (FECHADA no código; aguarda CONTINUAR)

| Item | Estado | Evidência |
|---|---|---|
| **P1** kind `InputText` (árvore; espelho `setKind` EXPLÍCITO — os ids 0..9 intactos) | **FEITO** | `components/Control.h` (Kind 10 + `onInput`/`writeInputText` + controlKindName "inputtext") · `components/UiCanvas.h` (Kind 9 NO FIM) · `core/SceneSerializer.cpp` (kind + o vocabulário partilhado) · pins `inputtext_o_toque_foca_*` |
| **P1** foco + teclado in-app em Play (escrita AO VIVO; o hook FILTRA/RECUSA) | **FEITO** | `ui/PlayWidgets.{h,cpp}` (NOVO: inputTextAt/inputTextSync/drawInputFocus/playKbClaimedSlots) · `platform/main.cpp` (purpose 19 + openPlayInputText/closePlayInputText + o bloco de draw no Play; `check_main.sh` VERDE) · pins `inputtext_o_hook_recusa_e_filtra`, `inputtext_o_draw_do_campo_e_o_caret_do_foco` |
| **P1** o teclado NÃO rouba o dedo do joystick (critério do ADR-005) | **FEITO (host)** | `playKbClaimedSlots` (o pre-claim por press-edge DENTRO do diálogo — `feedTouchControls(..., preClaimed)`) · pin `inputtext_o_teclado_nao_rouba_o_dedo_do_joystick`; o caminho no device é do dono (a lista §7 do relatório) |
| **P1** prop `texto` à V.ONI (leitura qualquer Control; escrita InputText PELO hook) | **FEITO** | `voni/VoniEngineHost.cpp` (propGet/propSet — o precedente `acao`/`acao2`; sem registo: a referência R-013 é de FUNÇÕES) · pin `inputtext_a_prop_texto_le_e_escreve_pelo_hook` |
| **P2** kind `ScrollVert` (filhos com offset −scroll; o h é o viewport FIXO) | **FEITO** | `components/UiCanvas.h` (`scroll` + `uiElementIsLayoutParent`) · `ui/UiRuntime.cpp` (placeAt como o VBox com −scroll; o hit-test CLIPA os filhos ao viewport; o thumb `scroll::indicator`) · pin `scroll_o_conteudo_3x_e_o_ultimo_acessivel` |
| **P2** drag natural + clamp + o TAP re-despachado (ScrollMath; o flick no mesmo frame) | **FEITO** | `ui/PlayWidgets.cpp` (`feedScrollDrag` — o dragTo FINAL antes do veredicto: apanhado pelo pin) · pin `scroll_o_drag_clampa_e_o_tap_redespacha` |
| **P2** serialização (`scroll` só quando != 0; kinds; byte-compat) | **FEITO** | `core/SceneSerializer.cpp` (append "scroll" não-default + fillUiElementJson + fillUiCanvas inputtext/scrollv) · pins `scroll_serializer_*`, `widgets_compat_*` |
| O editor cria/edita os dois (plus 12 itens; texto/spacing/pad/align; «colocar em») | **FEITO** | `ui/EditorUi.cpp` (elems[12]) · `ui/UiEditor.cpp` (uiPlusChoiceKind 11/12 + o mapeamento EXPLÍCITO do uiAddTreeElement + predicates + isLayoutParent no picker) · os 2 pins de geometria do menu RECALIBRADOS (test_joystick/test_uieditor — a CONTRACT CHANGE documentada) |
| Pins novos | **FEITOS** | 9 (a lista verbatim no RELATORIO-1.2.7.md §3) |

### A validação (o que CORREU nesta sandbox — g++ 14.2, Linux, 2 cores)

| Verificação | Resultado |
|---|---|
| `test_core` COMPLETO (`GONI_SKIP=regress_streaming_paralelo`, build limpa, 249 fontes) | **1424 OK · 1 falha AMBIENTAL** (`sentinela_r039_…`: fonte de 1754 MB → errno 28/ENOSPC — a mesma da baseline 1.2.5/1.2.6, pré-existente) |
| `regress_streaming_paralelo` (a corrida latente CONHECIDA — §0/§7 do STATE.md) | **crashou nesta sandbox na run sem skip** (SIGSEGV na corrida do corte paralelo; 2ª vez que manifesta aqui — a 1.2.6 idem; §8 do RELATORIO-1.2.6); **o diff NÃO toca streaming/SAF** (a lista de ficheiros no §7) — o CI é o árbitro |
| Gates locais: docs_lint · inspector_props (R-078: 101 campos VERDE) · ui_vocab · glyph_source · hierarchy · scope_check (a lista de ficheiros) | **TODOS VERDES** (corridos a 2026-12-04) · `check_main.sh` VERDE (main.cpp + StorageBridge + OboeBackend com stubs) |
| **O LINK da .so do APK (a causa da run vermelha 47256287544)** | **AFERIDO LOCALMENTE** — a sonda `apk_link_probe.py` (scripts/ da sandbox): compila as 133 fontes da lista do `goni_vv` no hospedeiro e LIGA com `-Wl,--no-undefined` (a bandeira do job do APK) — **LINK OK**; a M-Wd (sem o PlayWidgets.o) rebenta nos 4 símbolos exatos do CI e prova que a sonda apanha a classe |
| `STATE.md` 299 (<300 ✓) · `CODEMAP.md` 399 (<400 ✓) | confirmados com `wc -l` ANTES do commit |
| **NÃO corrido aqui** | empacotamento Gradle/Kotlin (sem Android SDK; o CI cobre) · alvo `c33_virtual` (exige cmake; o CI cobre) · o C33 físico — **zero desempenho afirmado sem medição** |

## A campanha 1.2.6 — A FASE A/B (FECHADA; release v1.2.6-C33 publicada)

| Item | Estado | Evidência |
|---|---|---|
| **A.1** Componente `Collider` (formas box/esfera/cápsula/OBB + trigger + mask; vários por TIC; BodyComp usa os colisores; byte-compat; round-trip) | **FEITO** | `app/src/main/cpp/components/Collider.h` (novo) · `physics/PhysicsSystem.cpp` (a coleção: o 1.º sólido é a forma do corpo; extras = alvos; TICs só-Collider = estáticos) · `core/SceneSerializer.cpp` ("cols", só não-defaults) · `core/ComponentStore.{h,cpp}` (registry id 19 NO FIM) · pins `collider_*` + `fase_a_serializer_*` |
| **A.1 (gizmo)** edição por gizmo na viewport | **ADIADO** (motivo no RELATORIO §2: superfície nova de interação; o Inspector cobre) | — |
| **A.2** Restituição 0..1 (default 0; anti-jitter) | **FEITO** | `BodyComp.restitution` + `kRestitutionMinSpeed` · o reflexo em `moveBody` · pins `restituicao_*` (a bola quica E assenta) |
| **A.3** Triggers + eventos `hit()/entered()/exited()` à V.ONI | **FEITO** | a pass de overlap em `PhysicsSystem::tick` (enter/exit por diferença) · `voni/Voni.h` (`collisionEvent`, APPEND-ONLY) · `VoniVm.cpp` (evalFuncao) · `VoniRegistry.cpp` (3 entradas NO FIM) · pins `trigger_*`, `hit_*`, `entered_*`, `motor_hit_*` |
| **A.4** `raycast(x..dz, dist?, mask?)` à V.ONI | **FEITO** | `voni/Voni.h` (`raycast` virtual) · `VoniEngineHost.cpp` (deriva IGUAL à física: `PhysicsSystem::deriveBody/shapeBody`) · pins `raycast_*`, `motor_raycast_*` |
| **A.5** campo `mesh` editável (picker/valida/cache/persiste) | **JÁ EXISTIA — verificado + pins** | o seletor de meshes existe (`ui/EditorUi.cpp:3415` `MeshButton` → `st.assetMenu=1`); a troca determinística é o `applyAssetPick` (`platform/main.cpp`, os logs "mesh: troca …"); persiste no `meshPath`; o round-trip é o pin `fase_a_serializer_roundtrip` |
| **A.6** Factores de material por TIC (→ DrawProps, sem shader novo) | **FEITO** | `MeshRenderer` (`metalFactor/roughFactor/emissFactor/matFactorsOn`) · `render/BlockMesh.cpp` (`applyMatf` nos 4 sítios) · `platform/main.cpp` (o array por TIC + o batch EXCLUI TICs com factores) · bridge `metal/rough/emissive/marfOn` + R-078 · serializer "matf" · pin do round-trip |
| **A.7** ADR do vento (campo + perfis) | **FEITO (só desenho)** | `docs/adr/ADR-011-vento-perfis.md` (o capim só depois — a regra do dono) |
| **B.8** 2.º botão «acao2» (slots/ownsSlot/editável/serializa não-default) | **FEITO** | `components/TouchControls.{h,cpp}` (btn2* + `action("acao2")`) · `ui/EditorUi.cpp` (o desenho «ACAO2») · bridge `btn2x/btn2y/btn2size` + R-078 · serializer "btn2*" · props RTTI `acao`/`acao2` (`VoniEngineHost::propGet`) · pins `segundo_botao_*` |
| **B.8 (c33_virtual)** teste de 3 toques no harness de replay | **ADIADO** (motivo no RELATORIO §2: 11k linhas sem feed de toques; sem cmake local — escrever às cegas arrisca o CI; o cenário está aferrado no test_joystick a nível host) | — |
| **B.9** InputText na UI de jogo | **ADIADO** (motivo no RELATORIO §2: IME + modelo de foco + teclado nos 800×360 dp — não «baixo risco») | — |
| Referência pública regenerada (R-013) | **FEITO** | `voni_refgen` → `VONI_referencia.md` + `llms-full.txt` (+72 linhas, `git diff --stat`) |
| Pins novos | **FEITOS** | 17 (a lista verbatim no RELATORIO-1.2.6.md §3) + a contagem do registry 19→20 |

### A validação (o que CORREU nesta sandbox — g++ 14.2, Linux, 2 cores)

| Verificação | Resultado |
|---|---|
| `test_core` COMPLETO sem `GONI_SKIP` (build limpa, 247 fontes) | **1414 OK + a falha AMBIENTAL R-039 (ENOSPC, pré-existente)** — a run `full_final` (ver abaixo; a 1.ª run `full_run_126` deu 1414 OK + R-039 + 2 pins da CONTAGEM do registry (19→20 com o Collider — bumpados, a 2.ª run confirma) |
| Grupos isolados: `collider_` · `restituicao` · `trigger_` · `hit_` · `entered_` · `raycast_` · `motor_hit` · `motor_raycast` · `segundo_botao` · `fase_a_serializer` · `registry_registo` | **0 falhas em todos** (após a caça documentada no RELATORIO §4) |
| Gates locais (docs_lint · dialog_lists · inspector_props (tabela ALARGADA) · ui_vocab · theme_hex · hierarchy · gizmo_camera · gmesh_docs · jni_parity · check_main) | ver a linha do relatório final (corridos antes do commit) |
| `STATE.md` 299 linhas (<300 ✓) · `CODEMAP.md` 400 (≤400 ✓) | confirmados com `wc -l` |
| **NÃO corrido aqui** | build Gradle/Kotlin (sem Android SDK; o CI cobre) · alvo `c33_virtual` (exige cmake; o CI cobre) · o C33 físico — **zero desempenho afirmado sem medição** |

## A campanha 1.2.5 — ADRs + V.ONI FASE 1 (FECHADA; release v1.2.5-C33 publicada)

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

## As próximas fases (a ordem recomendada — só com CONTINUAR do dono)

Fase A: o gizmo de edição dos colisores na viewport (ADIADO da 1.2.6,
ADR-001 §2) + input P2 (remapeamento por projeto — ADR-004). Fase B:
ADR-011 (o vento como campo `windAt` + os perfis). Fase C: água SIMPLES +
vegetação de capim (ADR-006). Fase D: NPC por waypoints + diálogos
(ADR-008). Fase E: carro + pack-player com splash «Powered by Illusion»
(ADR-008/010). Cada fase: pins + goldens + CI verde + relatório + PARAR.
