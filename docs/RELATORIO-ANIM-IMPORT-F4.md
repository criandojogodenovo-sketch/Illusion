# RELATORIO-ANIM-IMPORT-F4.md — A UI Compose de animação: mistura, máquina de estados e faixas de joint

> Campanha ANIM-IMPORT · fase F4 (a última da prioridade 4 do dono) ·
> versionCode 162 · a base é a `c33-assets-elegen-1.2.2` @ 8ae3ebd (a
> engine 1.2.2 do dono). A F1 (GLB/glTF completo), a F2 (FBX 7.x) e a
> F3 (animação separada + retargeting por nome) fecharam antes — o
> relatório da F3 fecha a lista dos ficheiros de entrada.

## §0 O que a F4 entregou (a spec do dono, sem demos)

1. **O PROTOCOLO DA BRIDGE CRESCE (sete ações novas)** — o
   `AnimationBridge.cpp` aceita: `setMode` (once/loop/pingpong) e
   `setSpeed` (0.05–3) — DADOS da cena, gravados no `.goni` (o mesmo
   intervalo da UI C++ de sempre); `setBlend`/`crossfade`/`stopBlend` —
   RUNTIME (o blend NUNCA serializa, a regra de sempre; o peso manual
   0–1 com o clip de blend != ativo, a dura do crossfade >0 ≤600 s);
   `addTransition`/`removeTransition` — a MÁQUINA DE ESTADOS (ver §2).
   TODOS os recusos são honestos (mensagens que NOMEIAM o problema — o
   clip que não existe, o peso fora de 0–1, o clip IGUAL ao ativo na
   mistura, a transição de um clip para SI PRÓPRIO).
2. **AS FAIXAS DE JOINT EDITAM-SE NA TIMELINE** — o `addKey`/`moveKey`
   estendem-se aos alvos `jpos`/`jrot`/`jescala` COM o nome do joint
   em `element` (o TRS LOCAL do joint; a rotação em GRAUS, a convenção
   do resto do editor). A validação é honesta: TIC sem esqueleto recusa
   («Este TIC não tem esqueleto para faixas de joint»), joint que não
   existe recusa COM O NOME («O joint «ombro» não existe no
   esqueleto»), o track casa por alvo E elemento.
3. **O RUNTIME: A MÁQUINA DE ESTADOS BÁSICA** — `AnimTransition{from,
   to, dur}` no `AnimationPlayer` (SERIALIZADO no `.goni`: a máquina é
   dado da cena, ao contrário do blend): quando um clip «once» CHEGA AO
   FIM, a PRIMEIRA transição com `from == activeClip` dispara um
   crossfade ao destino e o player SEGUE a tocar (a troca completa é a
   do crossfade de sempre — tempo contínuo, SEM salto). «loop» e
   «pingpong» nunca chegam ao fim — não disparam (o contrato honesto,
   documentado aqui). O destino inválido (apagaram o clip?) deixa o fim
   de sempre (nunca crasha). O `advance` SÓ dispara SEM blend em curso
   (senão o fim do clip re-arrancava o crossfade a cada tick e ele
   nunca completava — o pin §1 aferre a cura).
4. **A ANTEVISÃO MISTURA** — o `applyAt` passa a amostrar o blend
   TAMBÉM na antevisão (o peso MANUAL do setBlend vê-se na viewport do
   editor SEM entrar em Play; na antevisão o clip de blend amostra no
   MESMO cursor do scrub). O crossfade ANIMADO (peso 0→1) continua a
   correr só no Play — e o `advancePreview` ISOLA TUDO o que uma
   transição pode tocar (blendWeight/duration/elapsed/blendTime E o
   activeClip — o pin §1 aferre que a antevisão NÃO persiste nada).
5. **A UI COMPOSE (a linguagem HUB)** — a janela ANIMAÇÃO ganha (a
   `AnimationWorkspace.kt`, os tokens de sempre):
   - **PLAYBACK**: o menu do modo (único/loop/ping-pong) e o stepper
     da velocidade (−/+ a 0.1, 0.05–3, o valor em monospace);
   - **O ESQUELETO**: o menu de joints (o TETO de 256 publicados pela
     snapshot; o aviso diz quantos ficaram fora) + as 3 faixas do joint
     escolhido (pos/rot/escala) com o «+ Chave» prefilled pelo TRS
     LOCAL corrente do joint — as faixas de joint de rigs inteiros não
     enchem o ecrã do C33 (uma joint de cada vez);
   - **A MISTURA**: o menu do clip de blend + o SLIDER do peso (com o
     «%») + o crossfade com dura + o «Parar mistura»; o estado corrente
     (clip/peso/dura) e a nota HONESTA («a mistura manual aparece na
     antevisão; o crossfade anima o peso no Play»);
   - **A MÁQUINA DE ESTADOS**: a lista das transições (nomes, «A → B ·
     0.4 s») com Remover, e o par De/Para + dura + Adicionar; a nota
     honesta («disparam no FIM do clip único, em Play — a primeira da
     lista ganha»).
6. **OS «EM BREVE» (nunca silêncio)** — as faixas de UI (uipos/uicor/
   uialpha) ficam FORA da timeline Compose (a contagem avisa com o
   «em breve»); as CONDIÇÕES/PARÂMETROS de estado (o gatilho por
   condição que o dono não pediu) estão DECLARADAS «em breve» na secção
   (texto desativado, o token textDisabled — o padrão das Settings).

## §1 Os pins (tests/test_animation_bridge.cpp — 4 novos; a suíte c33_virtual +9 de contexto)

| Pin | O que afirma |
| --- | --- |
| `animation_bridge_f4_playback_blend_and_transition_commands` | os 7 comandos: mode/speed gravam e RELÊEM do `.goni`; o blend NUNCA suja o ficheiro; a snapshot publica mode/speed/blend inteiro/transições; TODOS os recusos honestos (clip=ativo, peso 1.5, clip 9, dur 0, from==to, índice fora) |
| `animation_bridge_f4_joint_tracks_edit_and_publish` | a chave de joint CRIA a faixa com o NOME (o `element` viaja na snapshot para a UI); o joint que não existe RECUSA com o nome; o TIC sem esqueleto recusa; o moveKey com o elemento; a antevisão mexe o joint e RESTAURA; o roundtrip do `.goni` mantém as faixas com nome |
| `animation_player_f4_transition_fires_on_clip_end` | o RUNTIME da máquina: o fim do once DISPARA o crossfade e SEGUE; a troca completa fica no destino com o tempo CONTÍNUO; «loop» NUNCA dispara; o destino inválido para sem crash; a ANTEVISÃO isola tudo (activeClip/blend intactos); as transições gravam e relêem; os índices fora da lista NÃO carregam (forward-compat) |
| `animation_bridge_edits_selected_tic…` + `…preview_samples…` (os de 1.2.2) | continuam verdes com o protocolo estendido (o `tracks` da snapshot agora inclui as faixas de joint; otherTracks conta SÓ as de UI) |

O HARNESS do C33 virtual: **1113/1113 VERDE** (as fases 26.3a/26.3b do
replay — a pose slerp + o crossfade do dono — continuam verdes com a
máquina de estados em casa: a F4 não mexeu no contrato da 0.11-S).

## §2 A semântica declarada (o contrato honesto)

- **Transições**: disparam NO FIM de um clip «once» (o único modo que
  acaba); a PRIMEIRA da lista com a origem certa ganha; «loop»/
  «pingpong» nunca disparam. Gatilho por CONDIÇÃO/PARÂMETRO: **em
  breve** (não existe — está na UI como texto desativado).
- **Mistura**: o peso MANUAL é runtime e aparece na antevisão (a
  viewport mistura no cursor do scrub); o crossfade anima o peso no
  PLAY. O blend NUNCA é serializado; mode/speed/transições SIM.
- **Faixas de joint**: TRS LOCAL por NOME (a rotação em GRAUS); o
  esqueleto publicado no snapshot tem o teto de 256 joints (a contagem
  exata viaja ao lado — o aviso da UI nomeia quantos ficaram fora).
- **Faixas de UI na timeline Compose**: **em breve** (existem no
  runtime e na timeline C++; a contagem `otherTracks` avisa).

## §3 Provado vs hipótese

- **PROVADO na sandbox** (pins ×4 + a suíte inteira 1274/1275 verde; a
  1275.ª é a sentinela R-039 de 50 M de vértices que PRECISA de ~7 GB
  de disco — a sandbox não tem; PROVADO idêntico no baseline F3 (a
  mesma falha sem as mudanças da F4) — o CI do GitHub corre-a com o
  disco do runner) + o harness c33_virtual 1113/1113.
- **NÃO VERIFICADO em ecrã real** — o C33 do dono é o árbitro final
  (a screenshot é do dono): a janela ANIMAÇÃO com as secções novas
  (playback/esqueleto/mistura/máquina), o slider do peso a mexer a
  viewport na antevisão e uma transição a completar em Play.

## §4 A lição da build (a nota de engenharia desta fase)

A primeira build local da F4 mostrou 2 checks do c33_virtual a FALHAR
(26.3a/26.3b) — o `AnimationPlayer` CRESCEU (o vector das transições)
e os `.o` NÃO recompilados (GltfAnim & cia.) liam os campos DESLOCADOS
do objeto antigo: garbage que mentia `blendClip=0`/`dir_=0`. A cura foi
a rebuild TOTAL; os scripts locais agora recompilam qualquer TU cujo
header mudou (a regra de sempre do cmake, imposta à mão aqui). O CI
está imune (o cmake dele segue as dependências).

## §5 O que NÃO entrou (a lista honesta)

- Gatilhos por condição/parâmetro (o «em breve» da UI).
- Edição de curvas (tangentes bezier) na timeline Compose — só o nome
  da curva se mostra (como antes).
- A árvore de esqueleto COMPLETA (a hierarquia pai/filho) — o menu é
  PLANO por nome (os 256 publicados); a árvore visual é «em breve».
- O blend com máscara/peso por track (o peso é GLOBAL ao player).
