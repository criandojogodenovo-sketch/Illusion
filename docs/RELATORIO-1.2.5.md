# RELATORIO-1.2.5.md — OS 10 ADRs + A V.ONI FASE 1 (destroy + som)

> Campanha 1.2.5 · 2026-12-03 · branch `integracao-1.2.4`
> **Identidade da build: versionCode 168 · versionName '1.2.5'**
> (app/build.gradle — o gate R-015 afere o par: artifact == build ==
> este relatório.)
> O pedido do dono: ADRs para a arquitetura global + implementar a FASE 1
> **na mesma execução** (os ADRs não são o produto final). Fase fechada:
> aguarda CONTINUAR do dono para a fase seguinte (STATE.md §3).

## §1 O que foi feito (código de produto)

**1. `destroy("alvo")` — o SOFT-destroy** (`docs/adr/ADR-003-voni.md`):
- `voni/Voni.h`: a virtual `Host::destroyTic` com default «indisponível»
  (o padrão do `stopAnim/spawnTic` — hospedeiros sem cena não matam o
  script). **NO FIM da vtable, append-only** (§5 — a lição ABI).
- `core/Scene.{h,cpp}`: a API nova `deactivate(Handle)`/`revive(Handle)` —
  **a Scene é dona do `active_`** (a contagem fica certa: `-1`/`+1`); o
  TIC desativado sai do jogo (`get`/`alive`/`find`/`forEachActive` não o
  veem) SEM perder o slot nem os componentes (o `destroy` REAL liberta o
  slot e apaga componentes; este é reversível — geração intacta).
- `voni/VoniEngineHost.cpp`: `destroyTic` = `find` (só vê ativos: o 2.º
  destroy é idempotente = «não existe») + `deactivate` + `visible=false`.
- `voni/VoniVm.cpp`: `cmdDestroy` + a linha na `kCommands` — o alvo aceita
  Texto OU valor TIC (`evalVarByName` devolve `ofTic` para nome nu).
- `core/PlaySnapshot.{h,cpp}` (header-only): o snapshot ganhou `actives`
  (handle+visible de TODOS os ativos ao ENTRAR em Play); o restore
  **REVIVE primeiro** (o `Scene::get` não devolve inativos — sem o revive
  primeiro, as poses dos TICs desativados nunca seriam repostas) e repõe
  o `visible` DE EDITOR. O destroy em Play é SANDBOX: ao sair, o TIC volta.

**2. `playSound("audio/x.gi", volume?, loop?)` / `stopSound()`** :
- `voni/Voni.h`: virtuals `playSound`/`stopSounds` (defaults; `i32`
  importado de `vv::` na lista de aliases — faltava).
- `voni/VoniEngineHost.{h,cpp}`: os hooks `AudioPlayFn`/`AudioStopFn` (o
  padrão do `transition`: o main é dono do cache de clipes + AudioEngine)
  + o vetor `voices` DA RUN passado ao ctor; `playSound` cria a voz e
  AGARRA-a à run; `stopSounds` para-as TODAS (o comando do script).
- `core/VoniSystem.{h,cpp}`: `setAudioFns(play, stop)` + `Run::voices` +
  `killVoices(Run&)` chamado em **TODOS** os fins de run (erase do tick,
  `editorStop`, `invalidateSource`, `stopAll`, `stopPlayRuns`) — as vozes
  morrem com a run, nunca órfãs. O `EngineHost` do **`ensureStarted`**
  (top-level + on moment) também recebe os hooks — a 1.ª versão esquecia
  este 2.º local de construção: o jingle do `on moment` dizia «áudio
  indisponível» e a run morria (apanhado pelo pin `voni_som_as_vozes...`).
- `platform/main.cpp`: o `voniInstallHooks` instala os reais
  (`audioClipFor` + `g_audioEngine.play/stop`; o erro nomeia o clip e
  ensina o caminho relativo).
- `voni/VoniRegistry.cpp`: as 3 entradas `Kind::Comando` (Docs
  obrigatória; equiv Python/JS; skeletons de Tab). **A referência
  pública REGENERADA** do registo (`voni_refgen` → `VONI_referencia.md` +
  `llms-full.txt`, +27 linhas cada) — o gate R-013 fica verde.

**3. Os 10 ADRs** (`docs/adr/`): ADR-001 física/colisões · 002 tempo/
interpolação · 003 V.ONI · 004 input · 005 UI/áudio · 006 ambiente/água/
vegetação · 007 terreno/splines/estradas · 008 gameplay/veículos/NPCs/
diálogos · 009 modelagem/UV/rigging/animação · 010 exportação/distribuição.
Cada um: contexto, problema, decisão, alternativas, consequências,
dependências, compatibilidade, riscos, critérios de aceitação — com o
estado REAL (implementado/parcial/ausente/não verificado/proposto) e
ficheiro:linha da auditoria.

## §2 Os pins novos (15)

`tests/test_voni.cpp` (linguagem, 11): `destroy_alvo_o_comando_chega_ao_host`
· `destroy_alvo_valor_tic_aceito` · `destroy_sem_alvo_erro_que_ensina` ·
`destroy_alvo_numerico_erro_que_ensina` · `destroy_alvo_inexistente_erro_do_host`
· `play_sound_tres_formas_e_o_stop` · `play_sound_sem_caminho_erro_que_ensina`
· `play_sound_caminho_errado_erro_que_ensina` · `play_sound_volume_errado_erro_que_ensina`
· `play_sound_loop_errado_erro_que_ensina` · `stop_sound_com_argumentos_erro_que_ensina`.
`tests/test_wiring092.cpp` (motor, 4): `voni_destroy_soft_desativa_o_alvo_na_cena_real`
· `voni_som_as_vozes_morrem_com_a_run` · `voni_som_erro_do_clip_chega_ao_script`
· `play_snapshot_repoe_o_active_do_soft_destroy`.

## §3 A caça ao crash (o episódio — a causa era DOIS bugs sobrepostos)

O 1.º build da suíte morreu com SIGSEGV em `destroy_alvo_o_comando_chega_ao_host`
(1098 OK → crash → EXIT=81). A caça, passo a passo:

1. **Hipótese ABI (a lição tc7/tc8 da 0.12-Z2-F4)**: 178 de 247 `.o` eram
   mais velhos que o meu `Voni.h` (o rastreio de includes da casa falhou
   — os `.o` que incluem `Voni.h` por caminhos diferentes não recompilaram).
   Cura: rebuild limpo + **os virtuals novos passam para o FIM da vtable**
   (append-only — escrito no `Voni.h`; ADR-003). O rebuild mudou o sintoma…
2. …mas o crash PERSISTIU em rebuild limpo → **não era (só) o ABI**.
   ASAN + `-g -O0` no TU: a leitura era `destroyed[0]` com o vetor VAZIO
   (SIGSEGV em `std::string::size` sobre lixo) → o script não chegou ao host.
3. **A causa REAL nº 1 (o bug era do MEU PIN)**: o helper `runScript` do
   `test_voni.cpp` tem `FakeHost` PRÓPRIO e VAZIO dentro do `RunResult` —
   eu povoava o `h` do teste mas o script corria com o `r.host`. Cura: o
   padrão da casa para testes com host povoado (`compile` + `runStart(h)`),
   como o `search_alvo_propriedade_le` já fazia.
4. **A causa REAL nº 2 (produto)**: o pin de MOTOR `voni_destroy_soft…`
   continuou a falhar — `Scene::get/alive` **não devolvem TICs inativos**
   (`alive = t.active && geração`): o meu soft-destroy da 1.ª tentativa
   (flip direto de `t.active`) deixava a contagem `active_` errada e o
   `PlaySnapshot` nunca conseguiria reviver via `get`. Cura: o
   soft-destroy vira **API da Scene**
   (`deactivate`/`revive`, com a contabilidade no dono do estado) + o
   restore do snapshot revive PRIMEIRO.
5. **A causa REAL nº 3 (produto)**: `voni_som_*` falhava «áudio
   indisponível» — o `ensureStarted` (o 2.º local de construção do
   `EngineHost`, o do `on moment`) ficou sem os hooks de áudio. Cura: os
   hooks passam em AMBOS os locais.

Depois da cura: os 6 grupos isolados (`voni_destroy_soft`, `voni_som`,
`play_snapshot_repoe`, `destroy_alvo`, `play_sound`, `stop_sound`) =
**0 falhas** cada.

## §4 A validação (evidências reais — nada inventado)

- **Baseline PRÉ-mudança** (a mesma sandbox, árvore limpa):
  `test_core` = 1 teste com falha — `sentinela_r039_50m_verts_ram_pico_512mb`
  (**AMBIENTAL**: gera uma fonte de 1754 MB e o disco da sandbox devolve
  errno 28/ENOSPC; NÃO é regressão — pré-existente na árvore de partida).
- **Pós-mudança** (rebuild limpo, 247 fontes, g++ 14.2): ver
  `IMPLEMENTATION_STATUS.md` (a tabela final com a contagem exata da run).
  Nota honesta: numa das runs de suíte INTEIRA nesta sandbox de 2 cores o
  `regress_streaming_paralelo` (a corrida latente CONHECIDA e documentada —
  STATE.md §0/§7: «o residual ≥7 workers segue ABERTO — pré-existente na
  base»; o passo TSAN do CI é continue-on-error por isto mesmo) manifestou-se
  e abortou a run; **3/3 VERDE em isolado** depois — nenhuma linha do
  caminho de streaming foi tocada nesta campanha.
- **Gates locais** (os mesmos do job `core-tests`): `docs_lint_check` ·
  `check_dialog_lists` · `check_inspector_props` · `ui_vocab_check` ·
  `theme_hex_check` · `hierarchy_check` · `gizmo_camera_medidas` ·
  `gmesh_docs_check` · `jni_parity` · `check_main.sh` — **TODOS VERDES**
  ( corridos localmente; o R-013 da referência regenerada corre na suíte).
- **NÃO corrido aqui**: o build Gradle/Kotlin do APK (a sandbox não tem
  Android SDK — `check_main.sh` cobre a sintaxe C++ dos TUs device-only
  com stubs), o `c33_virtual` (alvo próprio do CMake, exige o cmake),
  os goldens no device e o Realme C33 físico. **Zero desempenho afirmado
  no C33 sem medição** (nada medido nesta campanha).

## §5 Limitações declaradas

- O destroy é SOFT (o slot e os componentes ficam): jogos com milhares de
  destroys acumulam TICs desativados — o destroy REAL estrutural é fase
  futura (ADR-003, exige snapshot de existência para o sandbox).
- O destroy no Run do EDITOR (fora do Play) é persistente ao gravar e NÃO
  passa pelo undo — documentado no ADR-003.
- Um script não consegue tocar um som que SOBREVIVA à run (música de fim
  de nível) — `playSoundGlobal` fica para a fase de diálogos (ADR-008).
- O C33 físico não foi tocado: o dono valida no artefacto do CI.

## §6 Ficheiros mexidos

Produto: `voni/Voni.h` · `voni/VoniEngineHost.{h,cpp}` · `voni/VoniVm.cpp`
· `voni/VoniRegistry.cpp` · `core/VoniSystem.{h,cpp}` · `core/Scene.{h,cpp}`
· `core/PlaySnapshot.h` · `platform/main.cpp`.
Testes: `tests/test_voni.cpp` · `tests/test_wiring092.cpp`.
Docs/meta: `docs/adr/ADR-001..010` (10) · `VONI_referencia.md` +
`llms-full.txt` (regenerados) · `STATE.md` · `CHANGELOG.md` · `CODEMAP.md`
· `ci/scope.txt` · `IMPLEMENTATION_STATUS.md` (novo, raiz) · este
relatório · `app/build.gradle` (vc 168 / 1.2.5).
