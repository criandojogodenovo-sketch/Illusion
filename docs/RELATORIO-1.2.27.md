# RELATORIO-1.2.27.md — O HOTFIX DO BOOT: A ENGINE ARRANCA SEMPRE QUE PODE E, QUANDO NÃO PODE, DIZ PORQUÊ

**versionCode 190 · versionName '1.2.27'** (o gate R-015 afere o par
build.gradle ↔ workflow ↔ relatório). **HOTFIX com prioridade absoluta —
os BLOCOS 2..7 do objetivo único ficam SUSPENSOS até a 1.2.26 estar
resolvida no ecrã do C33** (a regra do dono: o que parte no aparelho tem
prioridade sobre o bloco seguinte).

O print do dono (C33 1.2.26/189): «a engine nunca chega a arrancar» — o
cabeçalho preso no **«a engine a arrancar…»**, o fps **«—»**,
tics/verts/draws **0**, o diálogo «Criar TIC» com **«0 tipos»** (o
catálogo vem da engine), a Hierarquia **«Cena vazia»**, a viewport
**PRETA**. A 1.2.25 arrancava — **REGRESSÃO da 1.2.26**. O CI e o
c33_virtual estavam verdes (1326/0) — os stubs não reproduzem a falha do
PowerVR.

---

## §0 — O VEREDICTO em três colunas (provado · hipótese · não verificado)

| Achado | Estado | A prova |
|---|---|---|
| **A UI fica CEGA quando o boot não completa** (o «a engine a arrancar…» para sempre, «0 tipos», «Cena vazia», fps «—» — o print INTEIRO explicado por UMA causa) | **PROVADO** (leitura, ficheiro:linha) | O snapshot da bridge é escrito SÓ no `bridge::frameTick` (EditorBridge.cpp:2161+), que o loop chama DEPOIS do `if (!g_ready) { … continue; }` (main.cpp:13432..13463) — boot falhado = NENHUM snapshot para sempre. O Kotlin mantém o `emptySnapshot()` (EditorClient.kt:426+: `projectName=""`, `catalogPresets=vazia`, `hierarchy=vazia`, `stats.fps=0` → a barra mostra «—»); a linha «a engine a arrancar…» é o fallback de `projectName` vazio (EditorTopBar.kt:629-630 na 1.2.26). O `ping()` responde À PARTE (EditorBridge.cpp:2118) — o bridgeOk pode ficar VERDE com a engine morta |
| **O watchdog da 1.2.26 reinicia em ciclo INFINITO** (a hipótese 2 do dono) | **PROVADO** (a falha de design existe; que foi O que aconteceu no aparelho fica NÃO VERIFICADO) | `bootWatchdogDue` (main.cpp:13184 na 1.2.26) não tinha TETO: boot persistentemente falhado = `bootWatchdogRun` (TERM+INIT sintético) a cada 0.5 s PARA SEMPRE com a janela viva — a thread da engine viva e NUNCA `g_ready`. Casa com o print (a app aberta, a UI Compose viva, a engine nunca pronta) |
| **As 3 camadas novas NÃO abortavam o boot por retorno** (a hipótese 1 do dono, na forma «o init devolver false aborta») | **PROVADO (refutação parcial)** | O loop das camadas da 1.2.26 já tinha `continue` (main.cpp:7365-7374 na 1.2.26): o `recreateLayer` a falhar NÃO parava o boot — só o `renderer` era fatal (`rendererOk`). MAS as 3 camadas ficaram como o TRABALHO NOVO no caminho crítico do arranque: um crash/hang do DRIVER dentro delas casa com o sintoma (abaixo) |
| **Um crash (SIGSEGV) não é o sintoma** (a app segue ABERTA) | **PROVADO** (leitura) | O crash handler re-levanta com `SIG_DFL` depois do dump (platform/CrashHandler.cpp:234) — um SIGSEGV nativo MATA o processo (tombstone + app fechada). O dono vê a app ABERTA com o cabeçalho preso → a thread da engine está VIVA (ciclo do watchdog ou presa num passo) |
| **A sonda glcaps / `glGetShaderPrecisionFormat` falha no GE8320** (a hipótese 3 do dono) | **REFUTADA em probabilidade** (não provável; não excluída a 100%) | `logGlCapsOnce` (main.cpp:7172+) corre DEPOIS do `g_egl.init` bem-sucedido, sem checks de retorno capazes de parar o boot; `glGetShaderPrecisionFormat` é core GLES2+ (qualquer driver GLES3 o tem). Se falhasse por crash, o processo morria (o item acima) |
| **A causa exata no aparelho** (qual dos candidatos matou o 1.º boot) | **NÃO VERIFICADO** (sem o device — a regra da casa) | O HOTFIX é defensivo POR DESENHO: cobre TODOS os candidatos (camada a falhar/crashar → nunca fatal; watchdog → teto; qualquer falha → o motivo VISÍVEL na UI + os marcadores BOOT no engine.log). O print do dono com a Consola aberta diz qual foi |
| **A cura funciona no C33** | **NÃO VERIFICADO** | A lista §7 — nada fica «concluído» sem o screenshot do dono |

## §1 — A AUDITORIA do boot 1.2.25 → 1.2.26 (o pedido: ficheiro:linha)

O diff exato (`git diff v1.2.25-C33..v1.2.26-C33 -- platform/main.cpp`)
toca o caminho do PRIMEIRO INIT_WINDOW em 5 sítios:

1. **O anel `loopdiag`** (EngineLoopDiag.h NOVO; pushes no `onAppCmd` e
   nos passos do boot): locks curtos, sem aninhamento (cada
   `push`/`update`/`format` toma e larga o mutex; os lambdas só fazem
   snprintf) — **sem risco de deadlock por leitura**.
2. **A sonda glcaps** (`logGlCapsOnce`): 3×`glGetString` +
   2×`glGetShaderPrecisionFormat` logo após o EGL init — sem gate de
   retorno; não pode abortar o boot por si.
3. **As 3 camadas na `bootLayers`** (a causa raiz da 1.2.26, R-084):
   `ropes`/`agua`/`vegetacao` passaram a inicializar NO arranque —
   **três compilações+links de shaders REAIS no GE8320 onde a 1.2.25 não
   compilava nada disto no boot**. O `continue` do loop impede o aborto
   por RETORNO; o código dos inits está limpo de ciclos/crashes por
   leitura (WaterRender.cpp:73-148: o fallback drena erros e é limitado;
   idem VegetationRender). O risco restante é o DRIVER (crash/hang
   dentro do PowerVR ou contexto corrompido que mata a camada
   `renderer` — a ÚNICA fatal, que corre DEPOIS das 3).
4. **O watchdog sem teto** (o achado §0): um 1.º boot falhado POR
   QUALQUER motivo = ciclo eterno — a 1.2.25 adormecia silenciosa, a
   1.2.26 ferve em ciclo (e queima o log de eventos).
5. **`g_framesDrawn`** (contagem nos exits do `frame()`): sem risco.

**Resposta às perguntas do dono**: (a) «o init de uma das 3 devolver
false ou lançar aborta o boot?» — devolver false NÃO abortava (o
`continue`); LANÇAR (exceção C++) atravessaria o `onAppCmd` e mataria o
loop (a native_activity aborta o processo — não é o sintoma); um CRASH
dentro do driver mata o processo (não é o sintoma); um HANG do driver
prende a thread no passo (casa com o sintoma — a UI viva, o watchdog
nunca chega a disparar). (b) «o watchdog pode reiniciar em ciclo?» —
SIM, sem teto (provado §0). (c) «o que mantém o "a engine a
arrancar…" e o catálogo vazio» — o snapshot só do frameTick (provado
§0): a UI lê `bridgeSnapshot()` e recebe a string VAZIA para sempre.

## §2 — A CURA (R-085)

1. **As 3 camadas NUNCA-FATAIS** (main.cpp, o loop da `bootLayers`): o
   struct ganha `bool fatal` — **só o `renderer` aborta** (sem shaders
   não há frame; o comportamento de sempre); as 3 novas fazem
   `continue` com o marcador `BOOT 4/6 … FALHOU` + o warn do gestor. O
   registo passou a `optional=true` no GLResourceManager (main.cpp:
   `layerRecreateRopes/Water/Veg, true` — o `contextRecover` também não
   pode parar nelas); o boot lê a VERDADE da camada pelo `isValid`
   pós-recreate (a camada opcional devolve `true` mesmo a falhar — o
   contrato do gestor desde a 0.12-Z2 F1BIS). As 4 núcleo restantes
   (gpu-cube/grid/sky/particles) seguem a degradação com aviso que JÁ
   tinham (nunca mataram o boot — o `continue` da 1.2.26); o
   **renderer** continua FATAL.
2. **O TETO do watchdog** (`kBootWatchdogMaxRetries = 2`): após 2
   retries o `bootWatchdogDue` cala para sempre — o **ESTADO DE ERRO
   ESTÁVEL** é logado («watchdog: o boot NÃO recuperou após 2 tentativas
   — ESTADO DE ERRO ESTÁVEL (…)») e entra no anel + no snapshot. **Um
   INIT REAL do sistema RECOMEÇA o orçamento** (a flag
   `s_bootSyntheticInit` distingue o ciclo sintético do lifecycle real —
   o «sair e voltar a entrar» do dono funciona sempre).
3. **O BOOT VISÍVEL** — o fim da UI cega:
   - `bridge::publishBootState(ready, step, fail, retries, frames)`
     (EditorBridge.cpp NOVO): o snapshot MÍNIMO publicado pela thread da
     engine NAS MUDANÇAS do arranque enquanto `!g_ready` — `protocol` +
     `project` + **`boot{ready,step,fail,retries,frames}`** + **o TAIL
     da consola** (os marcadores BOOT chegam ao separador Consola MESMO
     com o motor parado). Chamado no início do INIT, a cada passo
     (1/6→3/6→4/6-camada-a-camada→6/6), nas falhas e nas retries.
   - o campo `boot` no snapshot COMPLETO (o hook `Host::bootState`,
     NO FIM da ABI — a lição da 1.2.5): a UI lê UM formato no arranque
     são (ready=1) e no morto.
   - o Kotlin: `BootState` + o decode + **`bootStalled`** (o relógio de
     **5 s sem tick**: o fingerprint do boot — passo/falha/retries/frames
     — congelado >5 s, ou nenhum sinal de vida) e a `projectLine` que
     agora diz **«engine: falhou no passo X — ver a Consola»** /
     **«a engine não arrancou (presa no passo X)»** em vez do «a
     arrancar…» eterno.
4. **Os MARCADORES `BOOT n/N nome OK|FALHOU(motivo)`** (o `bootMark` do
   main): TODOS os passos do arranque — 1/6 contentRect (EGL), 3/6
   fontes, 4/6 **cada camada** («BOOT 4/6 a água FALHOU (o init falhou —
   camada desativada, o boot segue)»), 5/6 sistemas, 6/6 cena. O tail
   que o separador Consola lê — **um print do dono mostra o ponto
   exacto da falha sem adb**.

## §3 — A sentinela R-085 + os pins

- `tests/test_sentinels.cpp`: **regress_boot_hotfix_1227** (R-085) — o
  fatal flag, as 3 opcionais no registo, o teto + o erro estável, o
  publishBootState + o campo boot + o Kotlin (a linha que mostra o
  motivo) e os marcadores BOOT n/N.
- `tests/test_estabilidade1227.cpp` NOVO (2 pins): o **injetor por
  NEEDLE** (`glstub::failShaderSourceNeedle` — o `glShaderSource` do
  stub OBSERVA a fonte: «uHalf» mata a água COMPLETA (o completo E o
  simples), «aPlant» a vegetação, «uCol» a corda; o needle vizinho não
  mata; o `reset()` desarma) e o **snapshot mínimo** (a forma do JSON:
  protocol, boot.ready/step/fail/retries, o TAIL com o BOOT no texto).
- `tests/test_wiring087.cpp`: **wiring1227_o_boot_sobrevive_a_camada_
  morta** — o caminho REAL (o TU inclui o platform/main.cpp): o needle
  mata a água, o boot TERMINA `g_ready=true`, as vizinhas vivas, o
  renderer (fatal) passou depois dela, o marcador + o warn no log, e o
  boot limpo RESSUSCITA a água.
- `tests/c33_virtual.cpp`: a **FASE 1.2.27** (5 passos — ver §6) + a
  FASE 1.2.20 APERTADA (§4).

## §4 — A AUDITORIA dos testes que normalizam estados partidos (o pedido permanente do dono)

A caçada aos ramos que aceitam «sem renderer», «sem resultado» ou
«motivo recebido» como PASS:

| Onde | O ramo | Veredicto |
|---|---|---|
| c33_virtual.cpp FASE 1.2.20 (a 1.2.26: linhas 12628-12644) | `if (g_water.ok()) {…positivo…} else { check(logHas("NÃO desenha")) }` — aceitava «sem renderer + o motivo chegou» como PASS | **APERTADO e o achado é PIOR do que parecia**: a 1.ª run da 1.2.27 PROVOU que o ramo escondia um estado REAL — o renderer da água chega MORTO a esta fase na sessão do harness (a corda já morria na FASE 1.2.14 — o «(Corda) NÃO desenha» do tail passava por legítimo desde então). A cura: a FASE ARRANCA um boot (TERM+INIT com a higiene do storage da lição 1.2.26) ANTES de exigir os TRÊS renderers VIVOS — a pré-condição é CRIADA, o estado degradado deixa de ser aceite |
| c33_virtual.cpp FASE 1.2.14 (linha ~11784) | `check(consoleTem("(Corda) NÃO desenha"))` — o MOTIVO como PASS (o renderer estava legitimamente morto no contexto da fase — fases anteriores ciclam o contexto) | **LEGÍTIMO no contexto** (aferra o transporte do diagnóstico; a geometria é aferida ao lado) — MAS faltava a evidência POSITIVA: **ACRESCENTADA** na FASE 1.2.27 («(Corda) desenha» no boot limpo com o renderer VIVO) |
| c33_virtual.cpp (37 ocorrências, ex.: 1227, 1684, 1725…) | `if (!g_font.ok()) { g_font.loadFromPaths(FONT_FIXTURE) }` — o salto quando a fonte falta | **LEGÍTIMO**: auto-cura do hospedeiro sem fontes de sistema (o estado é REPOSTO, não normalizado — os checks seguintes exigem a fonte VIVA) |
| c33_virtual.cpp (linhas 5638-5646, FASE 14.2) | `if (twFull <= budget) check(true) else check(twShort <= budget)` — a degradação do placeholder | **LEGÍTIMO**: aferra que a DEGRADAÇÃO cabe (nunca aceita o corte; a fonte é real) |
| test_drawdiag1214.cpp:139 | aceita «NÃO desenha» no tail | **LEGÍTIMO**: o TU aferra o PAR positivo+negativo do DrawDiag (o motivo é o OBJETO do teste) |
| test_storageperm.cpp:189 / StoragePerm.h:224 | «o utilizador volta SEM resultado nenhum» | **LEGÍTIMO**: o comportamento REAL do Android (Settings OEM que termina sem setResult) — o teste aferra a robustez contra ele |

**Balance**: 1 apertado, 1 positivo acrescentado, 4 explicados como
legítimos (a lista fica no relatório para o dono auditar o veredicto).

## §5 — As MUTAÇÕES coladas (quebrar → vermelho → repor → verde)

- **M-A** (a tolerância morta: o `fatal` posto a `true` nas 3 camadas —
  a camada opcional volta a abortar o boot): **VERMELHO ×5** na FASE
  1.2.27 — «o boot COMPLETO com a água MORTA» (o g_ready morto — a
  REGRESSÃO do print do dono reproduzida ao vivo no harness), «as
  VIZINHAS vivas», «o campo boot no snapshot COMPLETO», «a vegetação
  morta SOZINHA», «a corda morta SOZINHA» (os boots seguintes também
  morrem com as suas agulhas). REPOSTA: VERDE (1358/0).
- **M-B** (o teto morto: o `g_bootRetries < kBootWatchdogMaxRetries`
  fora da decisão): **VERMELHO ×1** na FASE 1.2.27 — «O TETO: após 2
  retries o watchdog CALA» (a 3.ª retry volta a ser devida — o ciclo
  infinito regressa). REPOSTA: VERDE.
- **A LIÇÃO DA BUILD LOCAL** (colada aqui para a próxima): os scripts
  `build_tests.py`/`build_c33.py` rastreiam os `.h` mas NÃO o
  `platform/main.cpp` (um `.cpp` INCLUÍDO por outro `.cpp` — o
  c33_virtual.cpp/wiring087) — a mutação M-A passou DESPERCEBIDA na
  1.ª rebuild (o binário continuava verde com o fonte mutado!). A run
  de mutação exigiu `touch` nos TU que incluem o main. O CI (CMake com
  depfiles) rastreia certo — mais uma razão para o «o CI é o árbitro».

## §6 — As provas da suite (o hospedeiro, SEM GPU real — o CI é o árbitro)

- `test_core` local: **1538 testes — 1537 OK + a ambiental de sempre**
  (R-039 ENOSPC do disco da sandbox; o CI é o árbitro). Os pins novos
  todos verdes: `estabilidade1227_o_injetor_por_needle_e_cirurgico`,
  `estabilidade1227_o_snapshot_minimo_do_boot`,
  `wiring1227_o_boot_sobrevive_a_camada_morta`,
  `regress_boot_hotfix_1227` (R-085), `regress_boot_layers_1226`
  (R-084) e a recalibração legítima do `regress_glctx_fase1` (R-066 —
  a entrada da bootLayers ganhou o 3.º campo `fatal`).
- `c33_virtual` local: **1358 checks, 0 falhas** (1326 da 1.2.26 + os 32
  da FASE 1.2.27 + o boot da FASE 1.2.20 apertada).
- **TUDO o que esta release afirma sobre o boot é provado NO HARNESS,
  SEM GPU real** — os stubs nunca falham como o PowerVR GE8320; o
  comportamento do aparelho é a lista §7.

## §7 — O QUE TESTAR NO C33 (o dono: um passo, um print)

1. **Arrancar**: instalar o APK 1.2.27 por cima do 1.2.26 (NÃO
   desinstalar — os projetos ficam) → abrir a app e um projeto →
   **a engine arranca** (a viewport desenha, o cabeçalho mostra o
   projeto, o fps deixa de ser «—»). Screenshot do editor aberto.
2. **A Consola do arranque**: abrir o separador Consola (o dock de
   baixo) e procurar as linhas **`BOOT 1/6 contentRect (EGL init) OK`**
   … **`BOOT 4/6 a água OK`** … **`BOOT 4/6 shaders/materiais OK`** …
   `BOOT 6/6 cena OK` — screenshot com os marcadores visíveis (o ponto
   exacto do boot no ecrã).
3. **Se algo FALHAR no arranque**: o cabeçalho agora DIZ — «engine:
   falhou no passo X — ver a Consola» (nunca mais «a arrancar…» para
   sempre) → screenshot do cabeçalho + da Consola com o marcador
   `FALHOU (motivo)` + o warn da camada. O `c33-last-freeze.txt` (se
   existir) também ajuda.
4. **Criar um TIC**: «+» → a lista mostra os tipos (NÃO «0 tipos») →
   criar **Water** → a água desenha (com ondas ou «shader simples») →
   screenshot.
5. **O ciclo fundo/recents**: Home e voltar 3× → a viewport volta a
   desenhar em todas; se o boot falhar, o watchdog tenta **2×** e para
   (o log diz «ESTADO DE ERRO ESTÁVEL») — sair e voltar a entrar
   recomeça.

## §8 — O GATILHO DO CI (o pedido permanente: porquê o push não disparou)

**PROVADO pela API do GitHub**: o `release.yml` COBRE o `wip/c33-cjx`
(o `on.push.branches-ignore` não o lista) — o run **47902731077**
(evento `push`, 2026-12-07T19:44, head `30c8561`, **verde nos 4 jobs**:
core-tests, C33 virtual, APK arm64, verify-entry-symbols) é a prova. O
PRIMEIRO push do ramo (que motivou o `workflow_dispatch` das 19:33) não
gerou run: **a causa documentada é o limite do GitHub — um `git push`
com MAIS de 3 refs de branches só gera eventos para os primeiros 3**
(a documentação do GitHub: «push events are limited to three branches
and three tags»); o push da 1.2.26 levou o ramo E as tags numa tacada
só e o ramo perdeu o evento. **A regra operacional desta release**:
push do RAMO sozinho, tags DEPOIS (aplicada agora — nenhum
`workflow_dispatch`).
