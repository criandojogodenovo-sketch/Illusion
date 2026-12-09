# RELATORIO-1.2.28.md — O HOTFIX DO BOOT: O CAMINHO CRÍTICO VOLTA À 1.2.25 + AS CAMADAS ESTACIONADAS

**versionCode 191 · versionName '1.2.28'** (o gate R-015 afere o par
build.gradle ↔ relatório). **HOTFIX com prioridade absoluta — a parte B
(Play em janela sobreposta + painéis) SÓ ARRANCA depois desta release
testada no C33** (a regra do dono: o que parte no aparelho tem
prioridade sobre o bloco seguinte).

O print do dono (C33 1.2.27/190): o boot pára **DEPOIS do áudio** — a
última linha do log é **«áudio oboe ATIVO»**, nunca aparece o BOOT 6/6
nem FALHOU, a viewport fica **PRETA**; **duas aberturas pararam no
MESMO ponto**; o cabeçalho diz **«a engine não arrancou (presa no
pass…»** CORTADO a uma linha. A 1.2.25 arrancava — **REGRESSÃO da
1.2.26/1.2.27**. O CI e o c33_virtual estavam verdes (1358/0) — os
stubs não reproduzem o driver GE8320.

---

## §0 — O VEREDICTO em três colunas (provado · hipótese · não verificado)

| Achado | Estado | A prova |
|---|---|---|
| **O que corre entre o «áudio ATIVO» e o BOOT 6/6** (a auditoria pedida pelo dono: mutex, join, callback do áudio, I/O, carregamento de projecto/cena) | **PROVADO por leitura** (o inventário COMPLETO está no §1) | Entre o retorno do `audioBackendBoot()` (main.cpp) e o `bootMark(6, "cena")` existem: (a) o `publishBootNow()` da 1.2.27 — a ÚNICA instrução NOVA da 1.2.26/1.2.27 nesse trecho — e (b) o bloco da cena: `primMeshesToGrave` + `makeLoadCtx` + `loadActiveScene` (I/O) + `postLoadMigrateAndFixup` + `environmentApplyHdri` + `autoSaveOnSceneLoaded` — **BYTE A BYTE o código da 1.2.25** (que arrancava no C33). O callback do áudio é lock-free por contrato (OboeBackend.cpp: «onAudioReady: SEM locks, SEM alocação») |
| **A causa exata do travamento no C33** | **NÃO VERIFICADO** (hipótese forte, sem device) | A leitura NÃO prova um bloqueio: o `publishBootState` toma o mutex da bridge BREVEMENTE (JSON fora do lock; S.mtx curto) e o anel EngineLoopDiag usa locks curtos sem aninhamento. HIPÓTESE (a ordem de suspeita do hotfix): (1) o `publishBootState` — a engine a entrar NO mutex partilhado com o poll da UI no meio do arranque, o único trabalho NOVO entre o áudio e a cena; (2) o init das 3 camadas no boot (os shaders da água/vegetação a compilar no driver GE8320 — o trabalho novo ANTES do áudio); (3) I/O de cena (o mesmo da 1.2.25 — improvável). O hotfix REMOVE (1) e (2) do caminho; se voltar a parar, o **boot-trace.txt** diz o passo exacto |
| **O caminho crítico está de volta ao nível da 1.2.25** | **PROVADO** (leitura + sentinelas) | A sentinela `regress_boot_passivo_1228` aferra o FONTE: zero `logGlCapsOnce`, zero `bootWatchdogDue/Run`, zero `loopdiag::`, zero `publishBootState/publishBootNow` no main.cpp; o poll volta a `ALooper_pollAll(g_ready ? 0 : -1)`; a bootLayers é a lista da 1.2.25 (as 3 camadas estacionadas nem entram) |
| **O boot fica VISÍVEL sem a engine tomar um mutex** | **PROVADO no harness** (o C33 fica NÃO VERIFICADO até o print) | O snapshot MÍNIMO nasce na THREAD DO POLL (`bridge::snapshotCopy` → `buildBootSnapshot`) lendo os ATÓMICOS do BootTrace — a engine escreve só `std::atomic` relaxed (zero lock, zero alocação). A FASE 1.2.28 do c33_virtual afirma o formato pelo caminho REAL (boot falhado → o poll devolve o passo/o motivo + o tail da Consola) |
| **As cenas antigas com Água/Vegetação/Corda carregam sem crash** | **PROVADO no harness** | O wiring1228 + a FASE 1.2.28: o TIC de água nasce pela bridge (createTic pelo nome SEGUE), o draw avisa «componente estacionado» (o DrawDiag edge-triggered) e o TIC fica VIVO na cena. As tabelas V.ONI, os virtuals e os serializers NÃO foram tocados |
| **A Consola mostra ≥6 linhas e o cabeçalho quebra em 2** | **PROVADO por estrutura** (JVM test; o pixel real é do dono) | `dockClamp(console=true)`: CHÃO 204dp no C33 (a pega 12 + a fila 30 + o filtro ~52 + 6×18 de log); o `heightIn(min=96.dp)` estrutural na lista; o `bootHeaderLine` troca o maxLines 1→2 SÓ nas mensagens de boot. O EditorHeightBudgetTest aferra o clamp (204..204 no C33; os outros separadores intocados 126..146) |
| **A cura funciona no C33** | **NÃO VERIFICADO** | A lista §6 — nada fica «concluído» sem o screenshot do dono |

## §1 — A AUDITORIA por leitura (o pedido: «o que corre depois do arranque do áudio até ao BOOT 6/6»)

O diff exato (`git diff v1.2.25-C33..HEAD -- platform/main.cpp`, a
ponta 1.2.27/190) toca o caminho crítico do arranque em 7 sítios; o
inventário do trecho pedido:

1. **`publishBootNow()` depois do áudio** (1.2.27): a ÚNICA chamada NOVA
   entre o `audioBackendBoot()` e o bloco da cena. `publishBootState`
   (EditorBridge.cpp) constrói o JSON FORA do lock e toma `S.mtx`
   brevemente (2×); dentro do 2.º lock chama `elog::readTail` (lê os
   FICHEIROS do engine.log até 256 KiB/janela — I/O de disco sob o lock,
   na THREAD DA ENGINE, no meio do arranque). A ordem de locks
   S.mtx→elog não tem inverso no fonte (sem deadlock PROVÁVEL) — mas é
   o único ponto onde a engine e o poll da UI se ENCONTRAM durante o
   boot, com o armazenamento FUSE do C33 por trás. **Removido.**
2. **O watchdog** (1.2.26/1.2.27): `bootWatchdogDue/Run` com o ciclo
   TERM+INIT SINTÉTICO — re-entrada no lifecycle por conta da engine.
   **Removido.**
3. **A sonda glcaps** (`logGlCapsOnce`, 1.2.26): queries GL entre o EGL
   init e as fontes. **Removida.**
4. **O anel EngineLoopDiag** (1.2.26): mutex em CADA evento do
   lifecycle + no fim de CADA frame (`frameEndBookkeeping`). Locks
   curtos, sem aninhamento — mas é lock no caminho. **Removido** (o
   ficheiro APAGOU; o `probe()` perde a linha «loop:»).
5. **As 3 camadas no boot** (1.2.26): `recreateLayer` de
   ropes/agua/vegetacao ANTES do renderer — os shaders da água/vegetação
   (com o fallback duplo da 1.2.26) a compilar no driver GE8320. No
   print 1.2.27 elas logam OK — mas ficaram como o trabalho NOVO no
   driver. **Estacionadas** (fora do registo — nem o boot nem o
   contextRecover as tocam).
6. **O bloco da cena** (`loadActiveScene` + migração + HDRI + autosave):
   **INTOCADO desde a 1.2.25** (que arrancava) — o diff não acrescenta
   NADA aí além do (1).
7. **O callback do áudio**: `onAudioReady` SEM locks/allocações por
   contrato (o misturador puro); o `audioBackendBoot` loga «ATIVO»
   DEPOIS do `start()` retornar — o stream está vivo e a thread de
   callback a correr quando o boot segue. Sem deadlock conhecido.

**A LEITURA NÃO PROVA A CAUSA** — a cura é defensiva POR DESENHO: remove
TODOS os candidatos novos do caminho e deixa o traço passivo para o
próximo print dizer o passo exacto se voltar a parar.

## §2 — A CURA (a ordem do dono, letra por letra)

**Estacionar (não apagar) Água, Vegetação e Corda** — `core/Parked.h` é
o ÚNICO interruptor (`kAgua/kVegetacao/kCorda = true`): as camadas NÃO
SE REGISTAM no GLResourceManager (o registo é o interruptor: nem o boot
nem o contextRecover as tocam), o catálogo da bridge NÃO publica os 3
presets (o «Criar TIC» não lista), o plusMenu C++ perde as 3 linhas (17
— o índice do contrato renumerado: Dialog 16, Npc 17). As tabelas
V.ONI, os virtuals, os serializers, os componentes e os renderers ficam
INTECTOS; o createTic pelo nome/alias SEGUE a funcionar (os
projectos/scripts antigos criam; o TIC nasce e o DrawDiag avisa
«componente estacionado» no 1.º draw — a frase literal do dono).

**Repôr o caminho crítico ao nível da 1.2.25** — ver o §0 (a sentinela
aferra o fonte). Fica SÓ diagnóstico passivo que não pode bloquear:
`platform/BootTrace.h/.cpp` — (a) os ATÓMICOS step/fail/retries/frames/
ready (stores relaxed na engine; o POLL lê sem lock); (b) o
**boot-trace.txt** com `fwrite+fflush` A CADA marcador (um ÚNICO
escritor: a thread da engine — zero mutex por construção; o ficheiro
diz a verdade até ao último passo mesmo que o processo morra a seguir);
(c) os marcadores BOOT n/N de sempre no engine.log (a Consola lê o
tail). O snapshot MÍNIMO do boot nasce na THREAD DO POLL
(`snapshotCopy` → `buildBootSnapshot` — o MESMO formato "boot" da
1.2.27; o campo `boot` segue no snapshot completo; o 1.º publish
completo DESARMA o poll — a entrega).

**A UI** — o cabeçalho QUEBRA EM 2 LINHAS com o motivo completo
(`bootHeaderLine`: maxLines 2 + Visible SÓ nas mensagens de arranço; a
linha de projeto normal segue a 1); a Consola ganha o CHÃO das 6 linhas
(`CONSOLE_DOCK_MIN_DP = 204dp` no `dockClamp(console=true)` — o teto
cede ao chão até 80% do corpo; os OUTROS separadores intocados byte a
byte), o `heightIn(min=96.dp)` estrutural na lista, o filtro FORA da
área do log (a Row própria ACIMA da LazyColumn — estrutura de sempre,
agora aferrada) e a pega do dock VISÍVEL (12dp + grip 44×3dp).

## §3 — PROVAS

- **Suite local**: 1534 testes — 1533 OK + a ambiental de sempre (R-039
  ENOSPC do disco da sandbox; o CI é o árbitro). Os pins 1.2.26/1.2.27
  (estabilidade1226/1227) foram SUBSTITUÍDOS pelo
  `test_estabilidade1228.cpp` (o mínimo no poll + a entrega + o traço +
  os flags); o wiring1227 virou o wiring1228; a FASE 1.2.26/1.2.27 do
  c33_virtual virou a FASE 1.2.28.
- **c33_virtual: 1323/0 VERDE** (a FASE 1.2.28: o boot chega a g_ready
  COM as 3 camadas estacionadas · o boot-trace.txt com os marcadores ·
  o TIC antigo sem crash + o aviso · o catálogo sem os 3 · o boot
  falhado PASSIVO com o mínimo no poll e ZERO retries · a cura À MÃO ·
  o ciclo dos 8 modos com o contador passivo de frames).
- **JVM (kotlinc 2.0.21 local)**: o EditorHeightBudgetTest VERDE com o
  clamp novo (o C33 204..204 na Consola; os outros 126..146; os ecrãs
  baixos cedem ao teto 80%).
- **TODOS os gates locais VERDES**: docs_lint 193 · docs_lint_state ·
  R-078 148 · gmesh · ui_vocab · theme_hex · hierarchy · D20 ·
  jni_parity · projects_ui · overlay ×2 (kotlinc) · reload · glyph ·
  check_main · link_parity · scope · release-identity 1.2.28/191 ·
  STATE 298/CODEMAP 399.
- **CI (o gatilho)**: o push do ramo `wip/c33-cjx` DISPARA o workflow
  `release` (runs 114/115 da 1.2.26/1.2.27, evento `push`, conclusão
  `success` — a suspeita anterior estava ERRADA; o `release.yml` usa
  `branches-ignore` e o ramo NÃO está na lista de exclusão). Nenhum
  `workflow_dispatch` foi criado.

## §4 — O QUE NÃO FOI FEITO (a honestidade da casa)

- A causa do travamento NÃO foi provada (§0) — o hotfix é defensivo.
- A reativação das 3 camadas fica PARA O DONO mandar (a fila no STATE
  §3): trocar os 3 flags do `core/Parked.h` + repor os registos e as 3
  linhas da bootLayers/menu é TODO o trabalho.<!-- docs-lint:allow -->
- A linha «loop:» do `probe()` saiu COM o anel (o dump do detector
  perde-a); o estado do arranque chega pela campo "boot" do snapshot.

## §5 — MUTAÇÕES (vermelho → repor → verde)

| Mutante | O que parte | Vermelho | Reposta |
|---|---|---|---|
| **M-28a** | a camada «agua» de volta à bootLayers | wiring1228: «o traço menciona uma camada estacionada» (o boot VOLTOU a tentar inicializá-la) | VERDE |
| **M-28b** | o `boottrace::mark` calado no bootMark | wiring1228 ×2: «o marcador do renderer/cena não chegou ao boot-trace.txt» (o traço passivo mudo) | VERDE |
| **M-28c** | o `snapshotCopy` ignora o `bootPending` | estabilidade1228 ×3: «o snapshot mínimo não publicou NADA» (a UI CEGA do print do dono, de novo) | VERDE |

## §6 — A LISTA DO DONO NO C33 (um passo, um resultado esperado)

1. Instalar o APK `goni-vv-1.2.28-release-signed.apk` (vc 191) POR CIMA
   do 1.2.27 (a assinatura é a mesma — não desinstalar, o projeto fica).
2. **Abrir a app** → esperado: o cabeçalho mostra o NOME DO PROJETO (não
   «a arrancar…») e a viewport DESENHA a cena (o boot completa; se
   falhar, o cabeçalho mostra o MOTIVO COMPLETO em 2 linhas).
3. **Abrir a Consola** (o separador de baixo) e filtrar por «boot» →
   esperado: os marcadores BOOT 1/6…6/6 todos com OK (a altura mínima
   deixa ver ≥6 linhas; o filtro fica fora da área do log; a pega de
   arrastar visível no topo do dock).
4. **Carregar em «+» (Criar TIC)** → esperado: a lista SEM Rope, Water e
   Vegetation (estacionados) e COM os restantes (Terrain, Dialog, Npc…).
5. **Abrir o projeto ANTIGO** (o que tem água/vegetação/corda) →
   esperado: carrega SEM crash; a Consola avisa «componente
   estacionado» uma vez por TIC desses; os TICs ficam na Hierarquia.
6. (Se algo parar outra vez) **o ficheiro
   `Android/data/vv.goni/files/logs/boot-trace.txt`** → esperado: UMA
   linha fina por passo com «OK»; a ÚLTIMA linha diz o passo exacto
   onde parou (mandar esse ficheiro ao agente).

## §7 — A PARTE B (o que segue)

O Play em janela sobreposta + os painéis inferiores a 1600×720 é a
**v1.2.29-C33 (vc 192)** — NÃO toca no caminho de boot (INIT_WINDOW,
android_main, camadas) para a 1.2.28 ser um ponto de teste limpo.
