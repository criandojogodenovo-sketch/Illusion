# RELATORIO-1.3.1.md — O CharacterBody DE JOGO (a parte B da linha TPS)

**versionCode 196 · versionName '1.3.1'** (o gate R-015 afere o par
build.gradle ↔ relatório). A ordem do dono (AUDITORIA-TPS §2/§15):
**(B1)** os parâmetros POR CORPO no `BodyComp` (velocidade, salto,
gravidade, atrito, aceleração), editáveis no Inspector, campos novos no
fim, serialização retrocompatível e **os defaults a reproduzir o
comportamento atual** (aceleração instantânea — as cenas antigas NÃO
mudam); **(B2)** aceleração/desaceleração/air-control, **step offset**
(degraus), ground probe com normal exposta, **coyote time** e salto
variável, rotação do corpo para a direcção do movimento (flag) e
**slope limit** com deslize em rampas e sweep lateral contra o terreno;
**(B3)** pins físicos no harness (degrau 0,3 u, rampa 30°, coyote,
defaults idênticos ao antigo) e mutação — **as golden NÃO mudam**.
**Sem tocar no boot nem na janela de Play**; água/vegetação/corda
estacionadas.

---

## §0 — O VEREDICTO em três colunas (provado · hipótese · não verificado)

| Achado | Estado | A prova |
|---|---|---|
| **Os defaults = o comportamento de sempre** | **PROVADO no harness** | O pin `charbody131_defaults_reproduzem_o_de_sempre`: um BodyComp default anda com a velocidade INSTANTÂNEA (5 u/s no 1.º tick), a posição é a analítica v·t, a gravidade integra 18 u/s² na forma fechada e o salto no ar NÃO repõe o impulso — byte a byte nos corpos default |
| **Os parâmetros por corpo** | **PROVADO no harness** | `speed/jumpSpeed/gravity/accel/friction/airControl/stepOffset/coyoteTime/jumpCut/slopeLimit/faceMove` no `BodyComp` (campos NO FIM); o pin da aceleração: accel 10 → 0,167 no 1.º tick (NÃO o 5 instantâneo), chega ao alvo em ~0,5 s, o atrito abranda (4,83) e airControl 0 mata a resposta no ar |
| **O degrau de 0,3 u** | **PROVADO no harness** | stepOffset 0,35: o player SOBE ao bloco de 0,3 (o pico da passagem y ≈ 0,85) e PASSA (x > 2,3); com o default 0 o degrau é PAREDE (x < 0,8 — o slide de sempre) |
| **A rampa e o slope limit** | **PROVADO no harness** | Uma rampa de 45° EXATA no heightfield (h = x): com slopeLimit 30 o player NÃO sobe (x < 0,5 — o sweep lateral contra o terreno, a lacuna documentada da T4) nem monta (y < 1,0); com o default 90 sobe (o repouso vertical de sempre); parado na rampa com limite 30, DESLIZA para baixo (x < −0,1) |
| **O coyote** | **PROVADO no harness** | coyoteTime 0,15: o salto DISPARA até 0,15 s após deixar o chão (vy > 6) e NÃO dispara depois (a graça expira; sem coyote default o arco segue sem repor o impulso) |
| **O salto variável** | **PROVADO no harness** | jumpCut 0,5: largar o botão CORTA a subida (vy < 4); com jumpCut 0 (default) a subida segue (vy > 5 — o salto fixo de sempre) |
| **O probe e a normal** | **PROVADO no harness** | No chão plano a normal é +Y; na rampa de 45° a normal é (−0,707, 0,707, 0) — o gradiente do heightfield (a normal «exposta» vive no runtime do BodyComp: `groundNormal`) |
| **A rotação para o movimento** | **PROVADO no harness** | faceMove true: a mover para +X o yaw vira a 90° (quat (0, sin45°, 0, cos45°)); com o flag default false a física NUNCA roda o corpo (identidade) |
| **A serialização retrocompatível** | **PROVADO no harness** | O BodyComp default grava SEM os campos novos (o .goni de sempre fica **byte a byte**); o custom grava `spd/jmp/grav/acc/fri/airc/step/coy/jcut/slope/facem` SÓ quando != default e o round-trip repõe TODOS; o runtime (`groundNormal`/`coyoteLeft`/`jumpWasDown`) NUNCA viaja |
| **O Inspector** | **PROVADO por construção** | Os 11 campos entram na tabela de reflexão `kBodyComp` (18 props — o `static_assert` e o registo atualizados; o pin `reflexao_publish_os_ids_de_sempre` estendido com os ids novos) — o InspectorPanel Compose e o C++ publicam-nos SEM tocar em UI (a tabela é a fonte única desde a 1.2.13) |
| **A ponte inteira (Inspector → física)** | **PROVADO no harness** | A FASE 1.3.1 do c33_virtual: dois players pela bridge; a gravidade POR CORPO 5 editada pelo op `setComponentProp` (o caminho do Inspector); em Play (os passos fixos pisados DIRETO — o padrão do npcPlayStep) o Lento cai LENTO (y > 2,4) e o Normal (default 18) caiu MAIS — a prop CHEGOU à física |
| **A mutação R-090** | **PROVADO vermelho→verde** | O coyote sem conceder a graça (`coyoteLeft = 0`) → o pin FICA VERMELHO («o coyote dá o salto DENTRO da janela») → reposto → VERDE (colada no §4) |
| **As golden** | **PROVADO intocado** | Zero mudanças em render/sky — o pin `sentinela_r039` (ambiental do sandbox à parte) e a suite inteira VERDES excepto o r039 local (ENOSPC — o CI é o árbitro) |
| **O C33 (o arranque/frenagem visíveis, o degrau no ecrã)** | **NÃO VERIFICADO** | O CI não tem GPU do C33 (a regra da casa); a física é C++ puro e os pins afiram-na sem GPU. **A 1.3.1 testa-se pelo Play** — a lista §5 é o roteiro do print |

## §1 — A IMPLEMENTAÇÃO (o que mudou, ficheiro a ficheiro)

1. **`components/BodyComp.h`**: os 11 campos por corpo NO FIM da classe
   (defaults = os globais de sempre + accel/friction/step/coyote/jcut a 0
   + airControl 1 + slope 90 + faceMove false) + o RUNTIME novo
   (`groundNormal`, `coyoteLeft`, `jumpWasDown` — o contrato de
   velocity/grounded: corpo novo nasce em repouso).
2. **`physics/PhysicsSystem.cpp`** — o tick do CHARACTER refeito por
   blocos (a)–(g): (a) a aceleração/atrito até ao alvo (0 = o overwrite
   instantâneo de sempre) com o airControl a escalar a TAXA no ar; (b) o
   coyote (a graça decrementa fora do chão; o salto gasta-a); (c) o
   corte do salto ao largar o botão; (d) o SLOPE LIMIT contra o
   heightfield (a subida acima do limite perde a componente do gradiente
   — o sweep lateral) + o DESLIZE da rampa (a gravidade tangencial pela
   normal do probe); (e) o DEGRAU (o passo bloqueado tenta de +step e
   assenta — o melhor dos dois movimentos fica); (f) o PROBE do chão
   (o gradiente do heightfield; senão o sweep descendente curto contra
   as shapes) → `groundNormal`; (g) a rotação do corpo para o movimento
   (faceMove). O RIGID e o STATIC ficam byte a byte (a gravidade por
   corpo é do Character — documentado).
3. **`core/SceneSerializer.cpp`**: os 11 campos gravam SÓ quando !=
   default (byte-compat) e o `fillBodyComp` repõe com as defesas (nan/
   negativos caem nos defaults; airc/jcut/slope com clamp).
4. **`editor-bridge/ComponentProps.cpp`**: os 11 props na `kBodyComp`
   (`spd/jmp/grav/acc/fri/airc/step/coy/jcut/slope/facem` — rótulos
   pt-PT com acentos) + o `static_assert` 7→18 + o registo
   `{"BodyComp", …, 18}`.
5. **`tests/test_charbody131.cpp` NOVO** (9 pins) +
   **`tests/c33_virtual.cpp`** a FASE 1.3.1 + o pin da reflexão estendido
   (`tests/test_reflexao1213.cpp`) + o CMakeLists regista o ficheiro.

## §2 — AS PROVAS (os números)

- **9 pins NOVOS** em `tests/test_charbody131.cpp` — todos VERDES.
- **A FASE 1.3.1** do c33_virtual: **1455 checks, 0 falhas** (o harness
  inteiro).
- **A suite do core**: verde excepto o pin AMBIENTAL r039 (ENOSPC do
  sandbox — 6,9 GB livres < os ~7 GB da fonte+gmesh; monitorado
  6,9 GB → 56 MB; o CI com disco maior é o árbitro).
- **A mutação R-090**: vermelho → repor → verde (§4).

## §3 — O QUE NÃO ENTROU (honesto)

- O solver Rigid↔Rigid, a API de forças/impulsos, empurrar objectos —
  ficam para o arsenal (1.3.7, a ordem do §15); o projéctil simples
  improvisa com Rigid+spawn.
- A normal do chão NÃO sai para a V.ONI (fica no runtime do BodyComp —
  a reflexão da V.ONI é trabalho da frente de jogo); o raycast com
  ponto/normal/distância é da 1.3.3 (o combate).
- O slope limit cobre o HEIGHTFIELD (o sweep lateral contra ENCOSTAS);
  as shapes (caixas inclinadas) continuam pelo slide de sempre.

## §4 — A MUTAÇÃO R-090 (colada)

```diff
--- a/app/src/main/cpp/physics/PhysicsSystem.cpp   (a MUTAÇÃO: sem graça)
         if (bc131) {
             if (w.grounded) {
-                bc131->coyoteLeft = coyote131;
+                // R-090 MUTADO: a graça nunca é concedida
+                bc131->coyoteLeft = 0.0f;
```

```text
charbody131_coyote                             ...  FALHOU
  charbody131: o coyote dá o salto DENTRO da janela
```

Reposto → `charbody131 … 9 OK`. A sentinela R-090 fica no REGRESSOES.md:
**o coyote concede-se ao POUSAR (grounded), não ao saltar** — a graça
existe entre o deixar o chão e a janela expirar.

## §5 — A LISTA DO DONO NO C33 (um passo, um resultado esperado — pelo Play)

1. **Instalar por cima** do 1.3.0 (a assinatura é a mesma).
2. **Abrir um projeto com um player** (PlayerBody3D) → **Play** → o
   player anda EXATAMENTE como na 1.2.31 (arranque instantâneo — os
   defaults não mudaram NADA; a cena antiga comporta-se igual).
3. **Selecionar o player → Inspector → «Corpo 3D»** → os campos novos:
   **velocidade · salto · gravidade · aceleração · atrito · controlo no
   ar · degraus · coyote (s) · corte do salto · rampa máx (°) · virar ao
   andar**.
4. **Aceleração 15** → Play → o player ARRANCA devagar e atinge a
   velocidade (visível); **atrito 15** → larga o stick e ele ABRANDA
   (não para no mesmo).
5. **Degraus 0,35** → pôr um bloco de 0,3 à frente → Play → o player
   SOBE o degrau sem saltar; a 0 → bloqueia (o de sempre).
6. **Rampa máx 30** → numa encosta íngreme → o player NÃO sobe e
   DESLIZA para baixo; a 90 → sobe tudo (o de sempre).
7. **Coyote 0,15** → correr e cair duma borda → tocar saltar logo a
   seguir → SALTA; esperar mais → já não salta.
8. **Corte do salto 0,5** → saltar e LARGAR o botão → o salto CORTA
   (curto); a 0 → o salto é o fixo de sempre.
9. **Virar ao andar** → o player roda para a direcção em que anda.
10. **Gravar** → fechar → reabrir → os parâmetros persistem no .goni
    (o round-trip); **um projeto antigo abre igual** (os campos novos
    só gravam quando mudados).
