# RELATORIO-1.3.4.md — A VIDA, O DANO E O HITSCAN

**versionCode 199 · versionName '1.3.4'** (o gate R-015 afere o par
build.gradle ↔ relatório). A ordem do dono (a «1.3.4 — o combate base:
vida, dano e hitscan» da §15 da AUDITORIA-TPS, renumerada da proposta
«1.3.3» — a 1.3.3 real foi a câmara TPS):

- **(B1) o componente Health** (HP, morrer, respawn, eventos V.ONI),
  ligado à HealthBar da UI de jogo;
- **(B2) o raycast melhorado** — devolve ponto, normal e distância e vê o
  heightfield do terreno; entradas V.ONI NO FIM da tabela e referência
  regenerada;
- **(B3) a ligação hit() → dano por script** (o gatilho já existe), a
  munição como variável V.ONI e o crosshair + marcador de acerto na UI de
  jogo;
- **o alvo de teste**: um TIC que perde HP com cada tiro, morre e
  renasce.

**Sem tocar no caminho de boot nem na janela de Play**; água, vegetação e
corda continuam estacionadas. A fonte: `docs/AUDITORIA-TPS.md` §10 (a
linha 510: «A HealthBar é só widget; sem HP lógico, sem dano/morte/
respawn») e §15 (a ordem).

## §0 — O VEREDICTO em três colunas (provado · hipótese · não verificado)

| Achado | Estado | A prova |
|---|---|---|
| O HealthComp existe e edita-se no Inspector | **PROVADO no harness** | o registo por NOME (id 26 NO FIM — `ComponentStore.cpp:120-122`), a tabela `kHealthComp` (4 props — `ComponentProps.cpp:868`), a ENTRA no kCompMeta (`EditorBridge.cpp:581-584`), o op `attachComponent` da bridge MONTA-O na FASE 1.3.4 («o HealthComp MONTADO») |
| O alvo perde HP com cada tiro e MORRE a 0 | **PROVADO no harness** | o pin `health134_alvo_perde_hp_morre_e_renasce`: 100→60→20→0 (3×dano 40); a FASE 1.3.4 com o TIRO real (a acao2 → `rayDist` → `dano`) — os mesmos valores pela ponte |
| O evento `morreu()` dispara 1× (consome) | **PROVADO no harness** | o pin (o `vistas==1` do script) + a FASE («o morreu() disparou 1×» — o contrato 1× do hit()) |
| O TIC morto some e RENASCE ao fim dos segundos | **PROVADO no harness** | o pin + a FASE: `visible=false` na morte; 2 s depois volta cheio, visível, NO SÍTIO de nascimento (o `birthPos` capturado no 1.º tick) |
| O passo da vida é UMA dona de transições | **PROVADO por construção** | `components/HealthComp.cpp:14-56` — o dano SÓ escreve o hp (`VoniEngineHost.cpp:1583`); a morte/renascimento vivem SÓ no `healthPlayStep`, chamado no passo fixo ao lado do npcPlayStep (`main.cpp:14092-14095`) |
| O raycast devolve ponto/normal/distância | **PROVADO no harness** | o pin `health134_ray_ponto_normal_dist_parede_e_terreno`: contra a caixa (dist 4,5 exata — o slab do OBB; a normal APONTA ao atirador) e o MISS (−1/[0,0,0]) |
| O raio vê o heightfield do terreno | **PROVADO no harness** | o MESMO pin: a rampa de 45° acerta a h(x)=x (dist 16, ponto na superfície, normal 0,707) + a FASE («o raio ACERTA o chão em rampa») |
| A HealthBar liga-se ao HealthComp | **PROVADO no harness** | a FASE 1.3.4: o script escreve `barra.Control.valor=vida("alvo")/vidaMax("alvo")` (o adendo 1.2.25) — a barra desce a 0 com a morte e VOLTA a 1 com o respawn |
| A munição como variável V.ONI | **PROVADO no harness** | a FASE: `v++@+municao=6.0` − 3 tiros = 3 (o Inspector vê o export) |
| O crosshair e o marcador de acerto | **PROVADO no harness** | a FASE: `crosshair(true)` liga a cruz (o `g_playCrosshair`), `acertou()` acende o flash de 0,2 s (decai no draw — `main.cpp:10752-10788`); o pin `health134_crosshair_e_acertou_pelo_hud` |
| A sandbox do HP (o editor não herda o alvo morto) | **PROVADO no harness** | o campo novo `Hps` do PlaySnapshot (`PlaySnapshot.h:71,120`): o pin `health134_sandbox_do_play_repoe_o_hp` — o morto volta vivo e cheio ao SAIR; o HUD desliga com o Play |
| A bijeção do registo (R-013) segue intacta | **PROVADO vermelho→verde** | a sentinela `regress_bijeção_da_ajuda` verde com a referência regenerada (910 linhas — as 10 entradas novas NO FIM: rayPonto/rayNormal/rayDist/vida/vidaMax/dano/morreu/acao/crosshair/acertou) |
| O pixel no ecrã do C33 (a cruz desenhada, o flash, a barra a descer) | **NÃO VERIFICADO** | o CI não tem GPU do C33 — a lista §5 é o roteiro do print do dono |

## §1 — A IMPLEMENTAÇÃO (o que mudou, ficheiro a ficheiro)

1. **`app/src/main/cpp/components/HealthComp.h` NOVO** — o componente
   (hpMax 100 / respawnDelay 2 s / respawnAtBirth; o RUNTIME hp/dead/
   diedPending/respawnLeft/birthPos NUNCA serializado — o TIC novo nasce
   cheio) + a declaração do `healthPlayStep`.
2. **`app/src/main/cpp/components/HealthComp.cpp` NOVO** — a FONTE ÚNICA
   do passo da vida (`:14-56`): o 1.º tick captura o nascimento e enche o
   hp; hp≤0 vivo → MORREU (`diedPending` + `visible=false` — o TIC fica
   ACTIVE: o cadáver sólido é o LIMITE documentado; a camada por máscara
   da fila 1.3.5 resolve-o); morto com respawn → conta atrás → RENASCE
   (cheio, visível, ao `birthPos`). GL-free (o molde do TouchControls.cpp).
3. **`app/src/main/cpp/voni/Voni.h:413-462`** — as 7 faces novas do Host
   NO FIM da vtable (a lição ABI): `rayHit` (o raio melhorado), `healthOf`,
   `damageTic`, `deathEvent`, `setCrosshair`, `flashHitMarker` — defaults
   honestos.
4. **`app/src/main/cpp/voni/VoniEngineHost.cpp:1220-1656`** — o
   `rayHit` (o MESMO iterador do raycast de 1.2.6 + OS TERRENOS: a
   quadrática EXATA do raio↔esfera, o slab local do OBB (a normal sai do
   eixo de entrada), cápsulas por marcha 16+bisseção 8 e o HEIGHTFIELD por
   marcha com passo da grelha + bisseção 8 — a fonte da altura é a MESMA
   da física, `terrainWorldHeight`; a normal por diferenças finitas), o
   `healthOf`/`damageTic` (o dano só escreve o número, clamp ≥ 0; morto =
   no-op honesto), o `deathEvent` (o filtro por nome, o alvo vazio = o
   dono; a leitura CONSOME) e o HUD pelo hook `HudFn`.
5. **`app/src/main/cpp/voni/VoniVm.cpp`** — o dispatch das funções
   (`rayPonto`/`rayNormal`/`rayDist` partilham O MESMO raio — a validação
   do raycast de sempre; `vida`/`vidaMax`/`morreu`/`acao`) e os comandos
   `cmdDano`/`cmdCrosshair`/`cmdAcertou` + as 3 linhas do `kCommands`.
6. **`app/src/main/cpp/voni/VoniRegistry.cpp:664-745`** — as 10 ENTRADAS
   novas NO FIM da tabela (a bijeção do R-013: nenhum nome existente é
   prefixo; «vida» vem ANTES de «vidaMax» — o prefixo primeiro).
7. **`app/src/main/cpp/core/VoniSystem.h/.cpp`** — o `setHudFn` (o padrão
   do pressedFn) passado às 4 construções do EngineHost.
8. **`app/src/main/cpp/platform/main.cpp`** — o HUD DE JOGO
   (`:5155-5160` as flags, `:5182-5194` o hook, `:10752-10788` o DRAW:
   a cruz mono 4-tracinhos+ponto e o marcador de 4 cantos que «fecham»
   com o flash a decair; `:9992-9995` a higiene fora do Play) + o passo
   fixo chama o `healthPlayStep` (`:14092-14095`) ao lado do npcPlayStep.
9. **`app/src/main/cpp/core/PlaySnapshot.h:71-73,120,218-233`** — o campo
   `Hps`: o HP de ENTRADA capturado e o runtime RESETADO ao sair (o
   editor nunca herda o alvo morto; o `birthSet` apaga-se para o próximo
   Play voltar a capturar).
10. **`app/src/main/cpp/core/ComponentStore.h/.cpp`** — o storage
    `healths_` + o registo por NOME (id 26 NO FIM — os ids de sempre
    intactos) + removeAll/hasAny.
11. **`app/src/main/cpp/editor-bridge/ComponentProps.cpp:868-902`** — a
    tabela `kHealthComp` («hp agora» só-leitura com o selo RUNTIME +
    hpmax/resp/respawnbirth) + a linha do kAllComps (nProps 4) +
    `componentByName`; o gate R-078 (`scripts/check_inspector_props.py`)
    com as chaves novas.
12. **`app/src/main/cpp/editor-bridge/EditorBridge.cpp:581-584`** — a
    ENTRA no kCompMeta (o catálogo «Adicionar componente» oferece a
    «Vida») + o publish/detach/hasComponentNamed.
13. **`app/src/main/cpp/core/SceneSerializer.cpp:788-804,2650-2668`** — o
    `appendComponentJson`/`fillHealthComp` (hpmax/resp/respawnbirth SÓ
    quando != default; a defesa nega o lixo; o TIC novo nasce cheio).
14. **`app/build.gradle:39-40`** — `versionCode 199` · `versionName
    '1.3.4'`.
15. **`tests/test_health134.cpp` NOVO (7 pins)** + **`tests/CMakeLists.txt`**
    regista (o HealthComp.cpp nas builds todas); os pins de CONTAGEM do
    registo (26) atualizados; **`tests/c33_virtual.cpp:15547-15810`** — a
    FASE 1.3.4 (a ponte inteira); **`VONI_referencia.md`/`llms-full.txt`**
    regenerados do registo (910 linhas).

## §2 — AS PROVAS (os números)

- **A FASE 1.3.4 do c33_virtual: 1537 checks, 0 falhas** (a montagem pela
  bridge com o attachComponent; os 3 TIROS pela acao2 REAL — o
  rayDist→dano; a HealthBar ligada por script; a munição exportada; a
  morte consumida 1×; o respawn; o chão em rampa; a sandbox do HP e do
  HUD no stop).
- **7 pins novos no test_core** (`test_health134.cpp`) — todos verdes.
- A suíte core **verde no CI** (o árbitro; localmente o pin ambiental r039
  falha por disco do sandbox — ENOSPC, o conhecido de sempre).
- **docs-lint VERDE** · **inspector-props (R-078) VERDE** (o gate com as
  chaves hpmax/resp/respawnbirth) · **STATE.md/CODEMAP.md** nos tetos.
- **As golden INTOCADAS** (o render não mudou: nada de novo se desenha
  sem o script mandar).

## §3 — O QUE NÃO ENTROU (honesto)

- **O cadáver sólido**: o TIC morto fica ACTIVE (só `visible=false`) — o
  find/física/raycast vÊem-no (o tiro num morto é no-op honesto). A
  camada de colisão por MÁSCARA (a 1.3.5 da fila §15) resolve o cadáver.
- **A cura** (dano negativo) — recusado com o erro que ensina («o tiro
  que CURA não existe — a fila §15 decide»).
- **O inimigo com estados** (patrulha→perseguir→atacar) — a 1.3.4 da fila
  §15 (o NPC com a linha de visão pelo raycast NOVO, a morte com
  animação); este release é o COMBATE BASE.
- **O projéctil físico** (Rigid+spawn) — a 1.3.7 da fila; aqui é hitscan.
- **O auto-fire** (segurar a acao2 dispara contínuo) — o `when()` da
  V.ONI é one-shot por declaração (a spec); o script da FASE faz a BORDA
  com uma var (`held`) — o padrão ensinado no relatório. Um `pressed()`
  com auto-repeat é decisão de linguagem para o dono propor.
- **A quirk `-=` da gramática**: o decremento `x-=1` NÃO parseia (o `+=`
  sim — o grep da Docs mostra `vida-=1` como exemplo do `last`, que o
  compilador recusa: a sonda provou). A FASE contorna com
  `municao=municao-1`. O fix da gramática é dívida REGISTRADA (não é da
  1.3.4 — a sonda está colada no §2 do scripts/mutations_134.log).
- Os pinos de píxel do C33 (§0, última linha).

## §4 — AS MUTAÇÕES M-1..M-7 (vermelho→repor→verde)

```text
M-1 (o dano não desce o HP)          → VERMELHO «34.2 o 1.º tiro: 100 → 60»
M-2 (o raio não vê o heightfield)    → VERMELHO «34.3 o raio ACERTA o chão em rampa»
M-3 (o evento da morte nunca arma)   → VERMELHO «34.2 o morreu() disparou 1×»
M-4 (o respawn nunca chega)           → VERMELHO «34.4 o alvo RENASCEU»
M-5 (o crosshair nunca acende)       → VERMELHO «34.2 o CROSSHAIR acendeu»
M-6 (o .goni grava o hpmax sempre)   → VERMELHO «health134_serializacao_so_o_nao_default»
M-7 (a sandbox do HP nunca repõe)    → VERMELHO «health134_sandbox_do_play_repoe_o_hp»
```

A bateria: `python3 scripts/mutations_134.py` (aplica → compila → corre
→ vermelho no pin esperado → repõe → compila). A sentinela R-093 fica
registada no `docs/REGRESSOES.md`. O verde final prova-se no run completo
da suíte (1537/0 + core verde no CI).

## §5 — A LISTA DO DONO NO C33 (um passo, um resultado esperado)

1. **Instalar por cima** do 1.3.3 (a assinatura é a mesma — não
   desinstalar).
2. **Criar um TIC e montar «Vida»** (Adicionar componente → «Vida») →
   o Inspector mostra **hp agora 100/100 · hp máximo · renascer (s) ·
   renascer no sítio**.
3. **Pôr o alvo à frente** + um script (o Motor) com `when(acao("acao2"))
   { exist(rayDist(...)>0) { dano("alvo", 40) acertou() } }` → Play →
   **a cruz de mira aparece no centro** e com cada press do ACAO2 o
   **alvo perde 40 de HP** (o Inspector/hp agora desce) e o **marcador
   de acerto acende** um instante.
4. **3 tiros** → o alvo **MORRE** (some do ecrã) e ~2 s depois
   **renasce cheio no sítio** (o ciclo do alvo de teste).
5. **A HealthBar**: criar um elemento «Barra de Vida» no Canva + o
   script `barra.Control.valor=vida("alvo")/vidaMax("alvo")` → a barra
   **desce com cada tiro** e volta a encher com o respawn.
6. **O chão em rampa**: `rayDist(4, 20, 4, 0, -1, 0, 40)` com um
   terreno em rampa → o valor ≈ 16 (**o tiro acerta o chão em rampa** —
   o heightfield responde).
7. **A munição**: `v++@+municao=6.0` e `municao=municao-1` por tiro →
   o Inspector vê o export a descer; a 0 o gatilho pára.
8. **Sair do Play com o alvo morto/ferido** → o editor volta LIMPO (o
   alvo cheio, a cruz desliga — a sandbox).
9. **Gravar → reabrir** → o hpmax/respawnbirth persistem; **um projeto
   antigo abre igual** (a «Vida» só existe onde se monta).
10. (Se algo não aparecer) **a Consola com o filtro «bridge»** → as
    linhas «editor:» e «voni:» dizem o que a engine fez — mandar o print
    ao agente.
