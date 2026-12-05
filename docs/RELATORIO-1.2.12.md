# RELATORIO-1.2.12.md — OS DIÁLOGOS E OS NPCs: a aba Diálogos, o painel em Play e a deteção por área

> Campanha 1.2.12 · 2026-12-06 · branch `wip/fase5-1.2.12` (a FASE 5 do dono)
> **Identidade da build: versionCode 175 · versionName '1.2.12'**
> (app/build.gradle — o gate R-015 afere o par.)
> O pedido do dono (ADR-008, a FASE 5 do briefing): (1) **ABA DIÁLOGOS +
> Dialog TIC** — falas com RAMOS (opções), CONDIÇÕES e COMANDOS V.ONI, o
> painel UiRuntime que abre em Play, o comando `dialog()`; (2) **NPC TIC** —
> a ÁREA DE DETEÇÃO que reusa os triggers do Collider (`entered`/`exited`),
> o percurso por WAYPOINTS/follow e a LIGAÇÃO ao diálogo (o NPC abre a
> conversa quando o jogador entra na área).
> Fase fechada: aguarda CONTINUAR do dono.

## §0 Sumário em uma frase

O jogo ganhou CONVERSA: o DialogComp traz as falas com até 2 opções por
linha (rótulo/destino/condição/comandos V.ONI — o salto é o ramo), o
painel desenha em Play com alvos ≥40dp e um feed que SÓ reclama os dedos
que nascem DENTRO dele (o critério do ADR-008 «a UI não rouba o dedo do
joystick», aferrado em pin), a V.ONI ganha `dialog(nome)`/`dialogClose()`/
`dialogoAtivo()`, o NPC anda um percurso DETERMINÍSTICO por waypoints,
DETETA o jogador pela MESMA máquina de triggers da física (o anel novo do
lado do DONO — o caminho da V.ONI fica byte a byte) e abre o diálogo
ligado 1× POR ENTRADA — e, no caminho, a fase CAÇOU E MATOU um bug P0
pré-existente (R-083: o `unmapFile64` cortava a página VIZINHA no unmap —
o SEGV do ld.so no primeiro throw depois do import de um GLB com bin não
alinhado).

## §1 O que foi feito (código de produto)

### §1.1 O CONTEÚDO — o DialogComp (components/DialogComp.h)

O componente é a LISTA de falas (teto 64; texto 200 chars; comandos 160 —
as clamps da casa cortam na `clampFields`, o padrão Water/Vegetation).
CADA fala: `quem`/`txt` + até 2 OPÇÕES — rótulo (`optA`/`optB`; vazio =
não existe), DESTINO do salto (`nextA`/`nextB`: -1 fecha; ≥ tamanho
fecha — o `dlgdata::resolveNext` NUNCA deixa índice fantasma), CONDIÇÃO
V.ONI em texto (`condA`/`condB`; vazia = sempre; falsa OU ERRADA esconde
a opção — o erro sobe para o log, nunca crash) e COMANDOS V.ONI
(`cmdA`/`cmdB`; correm ao ESCOLHER, ANTES do salto — a escolha manda; o
erro do comando é reportado mas a conversa segue). O áudio por linha fica
FORA (a decisão do ADR-008 §3: «sem áudio por linha até a gravação valer
a pena» — o `playSound` nos comandos cobre o efeito).

### §1.2 O PAINEL — o runtime em Play (ui/DialogRuntime.h/.cpp)

O molde PlayWidgets da 1.2.7: o núcleo é PURO (máquina + geometria +
feed; GL-free) e o draw sai por UiContext. A MÁQUINA: `open` (por nome,
com os erros que ENSINAM — TIC não existe/sem falas), `advance` (fala
sem opções avança por toque; a última fecha), `choose` (corre os
comandos, salta ao destino validado), `close`. A GEOMETRIA é dp (a lei
R-018): o vidro da casa ancorado ao FUNDO, ≤metade do ecrã (o jogo segue
visível — o diálogo NÃO pausa o mundo), botões de 46dp de altura (≥40dp
no C33 1600×720@2.0) e o texto por textwrap de sempre. O FEED (o
critério do ADR-008): press DENTRO do painel ARMA o slot (reclamado — o
dedo não desce ao joystick); press FORA NÃO é reclamado (máscara 0); o
release DENTRO escolhe a opção sob o dedo ou avança; com opções
visíveis o toque no corpo NÃO avança (só a escolha anda — o contrato
dos ramos).

### §1.3 A V.ONI — dialog()/dialogClose()/dialogoAtivo() + o evalExpr/runCmds

Os 3 comandos NO FIM da vtable (`voni/Voni.h` — a lição ABI da 1.2.5:
`openDialog`/`closeDialog`/`dialogActive` com os defaults honestos que
ENSINAM; o host velho dá «dialog(): diálogos indisponíveis neste
hospedeiro» — pin aferrado). O `dialog(nome)` abre o painel (só em Play
— o erro diz onde se edita), o `dialogClose()` é idempotente e o
`dialogoAtivo()` devolve o nome do aberto (o filtro das condições de
opção: p.ex. `!dialogoAtivo()`). Para as CONDIÇÕES e COMANDOS das
opções, o `VoniSystem` ganha `evalExpr` (a expressão compila como
`v++@+vvCond = (expr)` — o MESMO caminho do export do Inspector; o valor
lê-se nos exported) e `runCmds` (os comandos correm como top-level 1×
com o host do TIC dono — `hit()`/`entered()`/`playSound` funcionam lá
dentro; as vozes ficam AGARRADAS ao vetor do chamador, o main mata-as ao
fechar). Os MINISCRIPTS são DESCARTÁVEIS (compilam, correm 1× e morrem —
nada de estado pendurado nas runs_). O registo ganha as 3 entradas NO
FIM (a bijeção R-013 segue intacta; a referência REGENERADA).

### §1.4 O NPC — o percurso e a deteção (components/NpcComp.h/.cpp)

O ADR-008 P1 com a IA HONESTA («sem navmesh, sem steering — percurso
determinístico»): o `npc::tick` é FUNÇÃO PURA do estado + dt — a volta N
do percurso fechado é IGUAL à 1.ª (pin ×N voltas), o waypoint de nome
podre SALTA (o guarda de voltas inteiras evita o ciclo infinito), o
percurso aberto TERMINA (`done`), a chegada é SNAP exato e o Y segue o
TERRENO ATIVO (quando existe; sem terreno o chão do autor fica). A
DETEÇÃO reusa a máquina dos triggers da 1.2.6: a área é o Collider
`trigger=true` do PRÓPRIO TIC (o preset «NPC» cria a esfera r=3); o
PhysicsSystem ganha o ANEL de eventos do lado do DONO (`lastTriggerEvents`
— a MESMA pass de overlap com o livro-caixa a mais; os eventos
`entered()`/`exited()` da V.ONI continuam no BodyComp do MOVER, byte a
byte). O `npcPlayStep` do main conta os pares do anel por NPC e entrega
ao `npc::tick`: entra → `inside` sobe; detetado PAUSA a caminhada (o
jogador é o rei) e abre o diálogo ligado 1× POR ENTRADA (re-armado ao
sair; entrar de novo volta a abrir); sai → retoma NO PONTO onde parou.
Em Play SÓ (fora dele o NPC fica quieto — o contrato do relógio da
água/vento).

### §1.5 A ABA DIÁLOGOS (DialogsTab.kt — o 6.º separador do dock)

O padrão da aba Áudio: o vazio ENSINA (o que selecionar, onde criar, como
abre em Play), as FALAS do selecionado editam por buffer local + COMMIT
da lista COMPLETA pelo `dlgSetFalas` (o eco do snapshot é a fonte — o
Kotlin nunca replica nada), os WAYPOINTS do NPC saem do picker da
HIERARQUIA (nunca um nome escrito à mão), o DIÁLOGO LIGADO sai do picker
dos TICs de diálogo da cena, o loop/velocidade pelo caminho do Inspector
(R-078), tudo ≥40dp de alvo, `runCatching` em toda a ação e chaves
`remember(handle, nome)` (a seleção nunca contamina a outra). Os
destinos são «linha a partir de 0; vazio = fechar» (o teclado numérico
abre nos campos de destino).

### §1.6 A BRIDGE — os presets e os comandos (EditorBridge.cpp)

Os presets «Diálogo» (kinds 20/21 NO FIM do enum; o menu 3D a 20 itens)
nascem pela porta do «+»: o DIALOGO com Transform + DialogComp + UMA
fala de fábrica (o dono abre a aba e escreve), o NPC com Transform +
NpcComp + o Collider da ÁREA DE DETEÇÃO (esfera trigger r=3 — SEM
BodyComp: o percurso anda pelo Transform, a área é LIDA pela pass de
overlap dos MOVERS). Os comandos `dlgSetFalas`/`npcSetWaypoints` gravam
o conteúdo inteiro (com as clamps da casa no componente — o MESMO
caminho do load), o snapshot publica a secção «dialogs» (as falas do
selecionado + o NPC + a lista dos TICs de diálogo para os pickers —
ADITIVO, o decode velho ignora) e o Inspector publica a CONTAGEM com a
dica honesta de onde editar (w=0 NÃO entra no R-078 — não há edição a
perder). O serializer grava as falas no «dlg» SÓ com o que muda do
default e o NPC no «wp»/«spd»/«loop»/«dlg» (não-defaults; projeto
antigo byte a byte — pin).

### §1.7 O R-083 — A CAÇADA AO SEGV (o bug P0 que a fase DESCOBRIU)

O SINTOMA: o c33_virtual cravava com SEGV no passo «o script com
dialog()» da FASE 1.2.12 — o `throw VmFail` do erro «diálogos
indisponíveis» morria DENTRO do ld.so (`_dl_find_object`, o unwinder),
com o RIP em ld-linux e o addr num BURACO não mapeado ~5,4 MB abaixo.
A CAÇADA (o rasto honesto): o mesmo throw passava no test_core e na
SONDA no arranque do harness — só morria DEPOIS das fases do import; a
canária (um throw/catch cru em cada `passo`) morreu na FASE 23.1 (o
import do city pelo fd do bridge) — a partir daí, TODA a exceção
rebentava. A CAUSA RAIZ: o `unmapFile64` do FileApi.cpp contava o
`within` DUAS VEZES — o `*mappedLen` do mapFile64/mapFd64 JÁ inclui o
desvio do offset não alinhado (conta desde o BASE alinhado), e a
fórmula `guess = (addr−base) + mappedLen` somava-o de novo; com o
mapLen alinhado à página, o arredondamento PARA CIMA do munmap passava o
fim do mapeamento e CORTAVA A PÁGINA SEGUINTE — o vizinho de cima, que
no layout do processo era a primeira página de uma BIBLIOTECA (a
libgcc_s do unwinder — o bin GLB do import tem offset NÃO alinhado e
nenhum pin antigo usava offset torto: todos offset 0, por isso o bug
dormia desde o 0.10-M). O PRIMEIRO throw/catch depois do import
vandalizado morria no `_dl_find_object` a ler a link_map da lib morta.
A CURA: o comprimento do munmap é o `mappedLen` ELE PRÓPRIO (o contrato
documentado no FileApi.h: «o unmapFile64 recebe EXATAMENTE o par (ptr,
*mappedLen)»). O PIN: `fix_p1_unmap_nao_corta_o_vizinho` (o 8.º do
test_fase35fix_p1.cpp) monta o cenário EXATO — um GUARD de 1 página em
cima com assinatura 0x5A, o ficheiro em baixo com offset 101 + mapLen de
1 página EXATA, o kernel cola-os (top-down; sem colar, repete ×8) e o
unmap TEM de deixar o vizinho INTEIRO (o `mincore` pergunta se a página
vive SEM A TOCAR — o vermelho é EXPECT, não um crash). A M-83A (a
fórmula velha reposta) cola-se no §4. O risco no DEVICE era REAL: todo
o import de GLB com bin não alinhado vandalizava uma página vizinha e o
primeiro erro de script depois disso era um crash nativo.

## §2 O que ficou ADIADO (com o motivo — nada escondido)

- **O áudio por linha de diálogo** — a decisão do ADR-008 §3 fica de pé
  («sem áudio por linha até a gravação valer a pena»); o `playSound` nos
  COMANDOS da opção cobre o efeito.
- **A pré-visualização do painel fora do Play** — a prévia É o Play (o
  painel desenha a engine no mesmo espaço do jogo; nada de prévia
  desenhada a meio).
- **Os VEÍCULOS (ADR-008 P2)** — ficam na fila (§3 do STATE); esta fase
  fechou o P1 (NPC) e o P3 (diálogos).
- **O desvio de obstáculos do NPC** — a limitação documentada do
  ADR-008 («NPCs sem desvio de obstáculos até haver onHit»); o percurso
  anda em linha reta entre waypoints.

## §3 Os pins novos (9 no core + 18 checks no c33_virtual)

| # | Pin (tests/test_dialogos_npc1212.cpp) | O que aferra |
|---|---|---|
| 1 | `dlg1212_o_serializer_grava_e_rele` | as falas no «dlg» + o NPC no «wp»/«spd»/«loop»/«dlg» — só não-defaults; o round-trip byte a byte; o projeto ANTIGO abre IGUAL |
| 2 | `dlg1212_a_maquina_de_estados` | abrir por nome, avançar por toque, ESCOLHER (os comandos correm; o salto anda; -1 fecha; além do fim fecha), a condição FALSA/ERRADA esconde, a última fala fecha |
| 3 | `dlg1212_o_painel_nao_rouba_o_dedo` | a GEOMETRIA dp (≥40dp no C33 1600×720@2.0; ≤metade do ecrã) e o FEED (press FORA não é reclamado; press DENTRO arma; release escolhe/avança) — o critério do ADR-008 |
| 4 | `dlg1212_npc_o_percurso_deterministico` | N voltas IGUAIS no fechado, o aberto TERMINA, o nome podre SALTA, o snap exato na chegada |
| 5 | `dlg1212_npc_a_deteccao_pelo_trigger` | o anel do lado do DONO: entra → pausa + abre 1×; sai → retoma E RE-ARMA; os entered/exited da V.ONI ficam byte a byte |
| 6 | `dlg1212_voni_dialog_comandos` | dialog()/dialogClose()/dialogoAtivo() — o host ligado conta as chamadas; o host VELHO morre com o erro claro (nunca crash) |
| 7 | `dlg1212_voni_cond_e_cmds_no_vm` | o evalExpr compila a condição como export e lê o valor; os COMANDOS correm com o host do TIC (o playSound lá dentro fica agarrado às vozes do chamador) |
| 8 | `dlg1212_bridge_dlg...` | o dlgSetFalas/npcSetWaypoints gravam o conteúdo inteiro + o ECO no snapshot (as falas, os waypoints, o link, a lista de TICs de diálogo) |
| 9 | `dlg1212_repro_tick_sem_hooks` | o tick SEM os hooks instalados falha LIMPO (o contrato do host velho — o caminho que o harness pisou antes da fiação) |

O R-083 vive no `tests/test_fase35fix_p1.cpp` (o 8.º pin do ficheiro —
`fix_p1_unmap_nao_corta_o_vizinho`) porque o bug é do FILEAPI, não dos
diálogos — a fase só o DESCOBRIU.

A FASE 1.2.12 do c33_virtual (18 checks): os presets pela porta da
bridge (o Diálogo com a fala de fábrica; o NPC com a esfera trigger), o
dlgSetFalas/npcSetWaypoints com o eco no snapshot, o PLAY com o script
`dialog("Dialogo")` a ABRIR o painel pela V.ONI (a fiação
`voniInstallHooks` do boot — o harness chama o MESMO wiring do
android_main), o toque a ESCOLHER o ramo (a opção A salta para a linha
1; a última fala fecha), o NPC a ANDAR o percurso no passo fixo, a
DETEÇÃO a contar o corpo dentro da área, o diálogo ligado a abrir 1×, o
NPC PARADO enquanto deteta e o painel a MORRER com o Play.

## §4 A validação (evidências reais — sandbox g++ 14.2, 2 cores)

- **A suite completa**: 1492 testes — 1490 OK + a ambiental de sempre
  (R-039 ENOSPC do disco da sandbox; o CI é o árbitro) + o
  `ctx_state_vc_bate` que AFERIU o STATE.md antes deste commit o fechar
  (o STATE dizia 174 contra o build.gradle 175 — o pin fica VERDE no
  commit que fecha a fase, que É este). A flake do streaming verde
  isolada ×3 (o CI é o árbitro).
- **O c33_virtual**: **1190 checks, 0 falhas — HARNESS VERDE** (a
  FASE 1.2.12 inteira + as 21 fases anteriores; o binário limpo, sem os
  instrumentos da caçada).
- **A M-83A COLADA** (a fórmula velha reposta no unmapFile64 — o pin
  tem de ficar VERMELHO):
  ```
  fix_p1_unmap_nao_corta_o_vizinho ...  FALHOU  tests/test_fase35fix_p1.cpp:625  mc == 0
  fix_p1_unmap_nao_corta_o_vizinho    FALHOU
  ```
  (o `mc == 0` é o `mincore` a dizer ENOMEM — a página do GUARD morreu
  com o corte; reposta a cura:)
  ```
  fix_p1_unmap_nao_corta_o_vizinho    OK
  ```
- **A referência V.ONI REGENERADA** (757 linhas: dialog/dialogClose/
  dialogoAtivo) — a sentinela da bijeção (registo ↔ referência ↔
  llms-full.txt BYTE A BYTE) verde na suite.

## §5 Limitações declaradas

- **NÃO VERIFICADO em ecrã real**: o painel, o toque nas opções e o NPC
  em movimento são do C33 FÍSICO (a lista §7); o c33_virtual afere o
  caminho inteiro (a máquina, o feed, a geometria, os passos fixos), o
  device afirma o dedo e o FPS.
- O custo do `npc::tick` por NPC é O(waypoints) no pior caso (o nome
  podre salta com UMA passagem) — sem benchmark inventado: o teto real
  de NPCs por cena mede-se no C33 (DrawStats).
- O painel não pausa o mundo (o jogo corre por trás) — a decisão do
  «≤metade do ecrã»; se o dono quiser pausa, é campanha própria.

## §6 Ficheiros mexidos

- `app/src/main/cpp/components/DialogComp.h` — NOVO: as falas/opções/
  condições/comandos + as clamps + o `dlgdata::resolveNext`.
- `app/src/main/cpp/components/NpcComp.h/.cpp` — NOVO: o percurso
  determinístico (`stepTowards`/`npc::tick`) + a deteção + o link.
- `app/src/main/cpp/ui/DialogRuntime.h/.cpp` — NOVO: a máquina de
  estados, a geometria dp, o feed (o molde PlayWidgets) e o draw.
- `app/src/main/java/vv/goni/editor/DialogsTab.kt` — NOVO: a aba
  Diálogos (o 6.º separador do dock).
- `app/src/main/cpp/core/ComponentStore.h/.cpp` — as pools dialogs_/npcs_
  (NO FIM do registo — o diálogo é o 23, o NPC o 24).
- `app/src/main/cpp/core/Presets.h/.cpp` — os kinds 20/21 (Diálogo/NPC)
  + os presets com a esfera trigger r=3.
- `app/src/main/cpp/core/SceneSerializer.cpp` — o «dlg»/«wp»/«spd»/
  «loop» (só não-defaults; o round-trip byte a byte).
- `app/src/main/cpp/core/VoniSystem.h/.cpp` — setDialogFns + o
  evalExpr/runCmds (os miniscripts descartáveis).
- `app/src/main/cpp/voni/Voni.h` — openDialog/closeDialog/dialogActive
  NO FIM da vtable (a lição ABI).
- `app/src/main/cpp/voni/VoniVm.cpp` — cmdDialog/cmdDialogClose + o
  dialogoAtivo no eval.
- `app/src/main/cpp/voni/VoniRegistry.cpp` — as 3 entradas NO FIM (a
  referência regenerada: 757 linhas).
- `app/src/main/cpp/voni/VoniEngineHost.h/.cpp` — os 3 overrides + os
  ganchos (NO FIM — append-only).
- `app/src/main/cpp/physics/PhysicsSystem.h/.cpp` — o ANEL de eventos
  de trigger do lado do DONO (`lastTriggerEvents`).
- `app/src/main/cpp/editor-bridge/EditorBridge.cpp` — os presets, o
  dlgSetFalas/npcSetWaypoints, o Inspector (contagem + dica) e o R-078
  do NPC (spd/loop).
- `app/src/main/cpp/ui/EditorUi.cpp` — os ícones (Person/List do
  conjunto existente) + o menu a 20 itens.
- `app/src/main/cpp/platform/main.cpp` — o g_dlg/dialogCloseAll/
  dialogOpenByName, os hooks (voniInstallHooks), o feed/draw em Play, o
  npcPlayStep no passo fixo e a morte no leavePlayMode.
- `app/src/main/cpp/platform/FileApi.cpp` — **A CURA R-083** (o
  comprimento do munmap é o `mappedLen`; o comentário conta a história).
- `app/src/main/java/vv/goni/editor/EditorClient.kt` — o decode da
  secção «dialogs» (defensivo, o padrão do uiTree).
- `app/src/main/java/vv/goni/editor/EditorOverlay.kt` — o 6.º separador.
- `tests/test_dialogos_npc1212.cpp` — NOVO: os 9 pins.
- `tests/test_fase35fix_p1.cpp` — o pin R-083 (o 8.º).
- `tests/c33_virtual.cpp` — a FASE 1.2.12 (18 checks) + a fiação
  voniInstallHooks no harness.
- `tests/CMakeLists.txt`, `app/src/main/cpp/CMakeLists.txt` — as fontes
  novas nos DOIS alvos (a lição do 1.2.7: o link_parity).
- `VONI_referencia.md`/`llms-full.txt` — regenerados (a bijeção aferrada).
- `STATE.md`/`CODEMAP.md` — os índices (292/397 linhas; comprimidas as
  entradas 1.2.9-1.2.11 para caber nos tetos).

## §7 O que testar no C33 (a lista do dono — um passo, um resultado esperado)

1. **O preset «Diálogo»**: menu «+» → Diálogo → o TIC nasce com UMA fala
   («Guarda: Olá, viajante!»); a aba Diálogos (o 6.º separador do dock)
   mostra a fala e o botão «+ acrescentar fala» acrescenta.
2. **A edição das falas**: acrescenta uma 2.ª fala; na 1.ª, opção A com
   rótulo «[Aceitar]» e destino 1; toca «guardar fala» → a lista mostra
   o ícone de opções na 1.ª linha e o «2.» na segunda.
3. **O script abre o painel**: um TIC com
   `central main { on moment { dialog("Dialogo") } }` → PLAY → o painel
   do diálogo desenha no fundo (≤metade do ecrã) com o nome, a fala e o
   botão «[Aceitar]».
4. **O toque ESCOLHE o ramo**: toca no botão A → a fala SALTA para a
   linha pedida (ou fecha se o destino for vazio); a fala SEM opções
   avança por toque no corpo e a última FECHA.
5. **O joystick segue LIVRE**: com o painel aberto, arrasta o joystick
   FORA do painel → o personagem ANDA (o painel só reclama os dedos que
   nascem DENTRO dele).
6. **A condição esconde a opção**: numa opção, condição `moedas > 5`
   (sem a variável definida) → a opção some do painel (o erro vai para a
   Consola, nunca é crash).
7. **O preset «NPC»**: menu «+» → NPC → o TIC nasce com a esfera de
   deteção visível no Inspector (Collider trigger r=3); a aba Diálogos
   mostra os waypoints (vazio à nascença).
8. **O percurso**: cria 2 TICs (p.ex. «Ponto1»/«Ponto2» afastados),
   acrescenta-os como waypoints do NPC, liga o «Diálogo» → PLAY → o NPC
   ANDA do 1.º ao 2.º (loop: dá a volta) à velocidade do Inspector.
9. **A deteção**: com o jogo em Play, ENTRA no raio da esfera do NPC →
   o NPC PARA e o diálogo ligado ABRE (1× por entrada); SAI → o NPC
   retoma o percurso; entra de novo → abre de novo.
10. **O painel morre com o Play**: STOP → o painel fecha (nada fica
    pendurado no editor).
11. **A compat**: abre um PROJETO ANTIGO (sem diálogos) → tudo igual
    (os .goni antigos abrem byte a byte; o menu «+» é que ganhou 2
    itens).
