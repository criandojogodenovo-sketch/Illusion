# RELATORIO-1.3.3.md — A CÂMARA TPS

**versionCode 198 · versionName '1.3.3'** (o gate R-015 afere o par
build.gradle ↔ relatório). A ordem do dono (a «1.3.3 — a câmara TPS» da
§15 da AUDITORIA-TPS, renumerada da proposta «1.3.2» — a 1.3.2 real foi a
paridade do editor):

- **(A1) o braço com colisão** — o sweep de esfera da câmara para trás
  (`physics/Shapes.h:160-186`), encurtando o braço contra paredes e TICs
  sólidos;
- **(A2) o offset de ombro, o tremor com decaimento, o clamp de pitch
  configurável (o fixo −20..70 abre-se) e a mira (interpolação de FOV)**;
- **(A3) o controlo de olhar** — a zona de olhar dedicada e o joystick
  direito, configuráveis no TouchControls (hoje qualquer dedo livre arrasta
  a câmara);
- **compatibilidade** — o camrig/camdrag da 0.12-X continua igual; os
  parâmetros novos vão NO FIM das estruturas e as cenas antigas ficam
  inalteradas.

**Sem tocar no caminho de boot nem na janela de Play**; água, vegetação e
corda continuam estacionadas. A fonte: `docs/AUDITORIA-TPS.md` §3 (as
linhas 282-289: «o que FALTA para uma câmara TPS») e §15 (a ordem).

## §0 — O VEREDICTO em três colunas (provado · hipótese · não verificado)

| Achado | Estado | A prova |
|---|---|---|
| O braço encurta contra a parede e a câmara NUNCA entra | **PROVADO no harness** | o pin `camtps133_camcol_encurta_o_braco_contra_a_parede` (o centro+raio nunca passa a face) + a FASE 1.3.3 do c33_virtual: a câmara para a z<3,4 com a parede em z=3,5 e `z+0,25 ≤ 3,5` |
| Sem camcol o braço fica LIVRE (o de sempre) | **PROVADO no harness** | o mesmo pin: sem `camcol()` a câmara atravessa a z=8 — o valor da 0.12-X |
| O sweep de esfera (`Shapes.h`) serve o braço | **PROVADO por construção** | `VoniEngineHost.cpp:1022-1146` usa `phys::sweep`/`sweepSegSphere` (as MESMAS primitivas da física); cápsulas-alvo por MARCHA 16 + bisseção 8 (determinístico — o limite documentado: não existe sweep esfera↔cápsula fechado em `Shapes.h`) |
| O ombro desloca o rig sem tombar a vista | **PROVADO no harness** | o pin `camtps133_ombro_desloca_o_rig_sem_tombar_a_vista`: o pitch/yaw ficam os do camrig puro (−10,62°/0°) com a câmara deslocada (1, +0,5) |
| O tremor arma na BORDA da ação e DECAI até zero | **PROVADO no harness** | o pin `camtps133_tremor_arma_na_borda_e_decai`: a acao2 REAL do TouchControls arma; o jitter decresce e morre a zero exato (determinístico — 3 senóides) |
| O clamp de pitch configurável (default = o fixo) | **PROVADO no harness** | o pin `camtps133_campitch_abre_o_clamp_e_o_default_fica`: com `campitch(-60,75)` o arrasto sobe a 75; sem ele trava no 70 de sempre |
| A mira aproxima o FOV e DEVOLVE | **PROVADO no harness** | o pin `camtps133_mira_aproxima_o_fov_e_devolve`: 60→45 (assenta exato)→60; a recusa sem CameraComp ENSINA («não é uma câmara»); a FASE 1.3.3 pela ACAO2 real |
| A sandbox do FOV (o mira não vaza ao editor) | **PROVADO no harness** | a FASE 1.3.3: o STOP A MIRAR repõe o FOV 60 (o campo novo `Cam` do `PlaySnapshot.h:60-66` — a prova «sair a mirar não deixa a câmara fechada») |
| A zona de olhar: o dedo FORA não mexe a câmara | **PROVADO no harness** | o pin `camtps133_controlo_de_olhar_livre_zona_e_stick` + a FASE 1.3.3: o drag fora da zona deixa a câmara IMÓVEL (era o «qualquer dedo livre» da §3:273-277) |
| O lookMode 0 é byte-compat (o LIVRE de sempre) | **PROVADO no harness** | o delta cru ×1 no mode 0 (`TouchControls.cpp:162-193`); o pin da zona afirma o `lookDeltaScale()==1` |
| A serialização grava SÓ o não-default | **PROVADO no harness** | o pin `camtps133_serializacao_so_o_nao_default`: o default não escreve `lookm/lookpos/lookw/lookh/looksens`; o round-trip repõe; o .goni VELHO abre no LIVRE |
| A bijeção do registo (R-013) segue intacta | **PROVADO vermelho→verde** | a sentinela `regress_bijeção_da_ajuda` verde com a referência regenerada (820 linhas — as 5 entradas novas no FIM da tabela) |
| O pixel no ecrã do C33 (a zona desenhada, a mira a fechar, o tremor a abanar) | **NÃO VERIFICADO** | o CI não tem GPU do C33 — a lista §5 é o roteiro do print do dono |

## §1 — A IMPLEMENTAÇÃO (o que mudou, ficheiro a ficheiro)

1. **`app/src/main/cpp/voni/Voni.h:376-411`** — as 4 faces novas do Host NO
   FIM da vtable (a lição ABI do 0.12-Z2-F4): `camSweep` (o braço),
   `inputAction` (o estado held de uma ação — a MESMA fonte da física),
   `getCamFov`/`setCamFov` (o FOV do TIC câmara). Defaults honestos
   («indisponível neste hospedeiro») — os hosts de teste antigos compilam
   sem tocar.
2. **`app/src/main/cpp/voni/VoniTykers.h:126-151`** — os PARÂMETROS do rig no
   TykerState (o molde do `limit()`): `camPitchMin/Max` (default −20/70),
   `hasCamCol/camColR`, `hasOmbro/camOmbroX/Y`, `hasTremor/tremorAmp0/
   tremorDec/tremorAcao/tremorWasDown`, `hasMira/miraFovAlvo/miraAcao/
   miraVel/miraBase/miraBaseOk/miraFov`. Tudo estado de RUNTIME (nunca
   serializado).
3. **`app/src/main/cpp/voni/VoniTykers.cpp`** — o coração: `compCamrig`
   ganhou o **ombro** (`:726-736` — o offset aplicado AO PAR pivô+ponto
   de olhar, a direção de visão fica a de sempre), o **braço com colisão**
   (`:758-786` — o sweep APÓS suavização/limit: entra à toa, sai suave) e
   o **tremor** (`:787-807` — a borda ARMA, o decaimento e^(−dec·t), o
   jitter determinístico); `compCamdrag` clampa pelo TykerState
   (`:848-853`); os 5 handlers novos: `compCampitch` (`:869`),
   `compCamcol` (`:893`), `compOmbro` (`:911`), `compTremor` (`:929`),
   `compMira` (`:963-1015` — interpolação exponencial com o snap final
   exato); o helper `argTxt` (`:140`) para o nome da ação.
4. **`app/src/main/cpp/voni/VoniRegistry.cpp:617-662`** — as 5 ENTRADAS novas
   NO FIM da tabela (a bijeção do prefixMatch do R-013 segue intacta:
   nenhum nome existente é prefixo de `campitch/camcol/ombro/tremor/mira`)
   + as 5 linhas do `kComponents` (`:747-751`).
5. **`app/src/main/cpp/voni/VoniEngineHost.cpp:1022-1205`** — `camSweep`
   (o MESMO iterador do raycast: corpos+colisores, triggers FORA; esferas
   e caixas pelas primitivas da `Shapes.h`, cápsulas por marcha 16 +
   bisseção 8; a folga conservadora de 5% — a câmara fica rente, nunca
   dentro), `inputAction` (`:1151-1165` — o TouchControls ATIVO da cena)
   e `getCamFov`/`setCamFov` (`:1170-1205` — com a defesa 1..170 da
   CameraComp e a recusa que ensina o preset Câmara).
6. **`app/src/main/cpp/components/TouchControls.h:53-66,102-122`** +
   **`.cpp:156-237`** — o CONTROLO DE OLHAR: `lookMode` (0 LIVRE byte-
   compat · 1 ZONA · 2 STICK DIREITO), `lookX/lookY/lookW/lookH/lookSens`;
   `lookPress/lookMove/lookEnd` (a máquina de UM dedo, o molde do joystick)
   e `lookLayoutFor` (o rect/zona para o desenho).
7. **`app/src/main/cpp/platform/main.cpp:9918-9969`** — o feed do OLHAR
   lê o controlo: com `lookMode != 0`, SÓ o press nascido na zona/stick
   alimenta o `g_lookDx/Dy` (e o delta escala pelo `lookSens`; o LIVRE
   fica cru ×1).
8. **`app/src/main/cpp/ui/EditorUi.cpp:3763-3809`** — o desenho na
   `drawTouchControlsAt`: a ZONA (rect fino LINE + rótulo «OLHAR») e o
   STICK DIREITO (o MESMO glifo da esquerda, base + knob).
9. **`app/src/main/cpp/core/SceneSerializer.cpp:315-335`** (escrita) e
   **`:1424-1451`** (leitura com defesa) — as chaves `lookm/lookpos/
   lookw/lookh/looksens` SÓ quando != default.
10. **`app/src/main/cpp/editor-bridge/ComponentProps.cpp:1301-1332`** — as
    6 props no `kTouchControls` (NO FIM: `lookm/lookx/looky/lookw/lookh/
    looks`) + a contagem 8→14 (`:1772`, `:1794`); o gate R-078
    (`scripts/check_inspector_props.py:153-158`) com as chaves novas.
11. **`app/src/main/cpp/core/PlaySnapshot.h:60-66,100-104,189-200`** — o
    campo `Cam` (o FOV de editor capturado ao ENTRAR e reposto ao SAIR): a
    sandbox do mira — sair do Play A MIRAR devolve a câmara ao FOV de
    descanso. Pura adição ao snapshot (nem boot nem janela de Play).
12. **`app/build.gradle:39-40`** — `versionCode 198` · `versionName
    '1.3.3'`.
13. **`tests/test_camtps133.cpp` NOVO (7 pins)** + **`tests/CMakeLists.txt`**
    regista; **`tests/test_reflexao1213.cpp:260-266`** — os ids novos na
    lista da reflexão; **`tests/c33_virtual.cpp:15312-15542`** — a FASE
    1.3.3 (a ponte inteira); **`VONI_referencia.md`/`llms-full.txt`**
    regenerados do registo (820 linhas).

## §2 — AS PROVAS (os números)

- **A FASE 1.3.3 do c33_virtual: 1514 checks, 0 falhas** (a montagem pela
  bridge; o braço contra a parede; a zona de olhar — o drag fora da zona
  NÃO mexe a câmara; a mira pela acao2 REAL; a sandbox do FOV).
- **7 pins novos no test_core** (`test_camtps133.cpp`) — todos verdes.
- A suíte core **verde no CI** (o árbitro; localmente o pin ambiental r039
  falha por disco do sandbox — ENOSPC, o conhecido de sempre).
- **docs-lint VERDE** · **inspector-props (R-078) VERDE** — 168 campos
  auditados · **STATE.md 268/CODEMAP.md 398** (os tetos: 300/400).
- **As golden INTOCADAS** (o render não mudou: o camrig/camdrag puros
  escrevem os MESMOS valores quando os componentes novos não estão no
  tyker).

## §3 — O QUE NÃO ENTROU (honesto)

- **O braço contra o HEIGHTFIELD do terreno** — o `camSweep` vê corpos e
  colisores sólidos; a câmara pode encurtar contra uma encosta só quando
  o dono puser um colisor lá. O raycast com heightfield entra na 1.3.4
  (`rayPonto/rayDist`) e o braço-terreno fica na fila (a §15 o pede ao
  raycast, não ao braço).
- **A pose de aim** (a câmara aproximar-se ao ombro AO mirar — o
  «aim offset» duplo) — a mira mexe SÓ no FOV; o ombro é fixo por script.
- **O tremor por evento de DISPARO da engine** — o gatilho é a BORDA da
  ação de input (acao2 por default); quando o tiro for evento (1.3.4), o
  mesmo tremor arma por script.
- **O joystick direito do EDITOR 2D** (o modo UI desenhar o stick de
  olhar para arrastar na pré-visualização) — o desenho existe no PLAY
  (`EditorUi.cpp:3763`); o editor 2D fica na fila.
- Os pinos de píxel do C33 (§0, última linha).

## §4 — AS MUTAÇÕES M-1..M-7 (vermelho→repor→verde)

```text
M-1 (o braço nunca encurta)      → VERMELHO «33.2 o braço ENCURTOU…»
M-2 (qualquer dedo volta a ser olhar) → VERMELHO «33.3 o drag FORA da zona NÃO mexe a câmara»
M-3 (a mira nunca devolve o FOV) → VERMELHO «camtps133_mira_aproxima_o_fov_e_devolve»
M-4 (o tremor nunca arma)        → VERMELHO «camtps133_tremor_arma_na_borda_e_decai»
M-5 (o campitch volta ao clamp fixo) → VERMELHO «camtps133_campitch_abre_o_clamp_e_o_default_fica»
M-6 (a sandbox do FOV some)      → VERMELHO «33.4 o FOV VOLTA a 60»
M-7 (o .goni grava o lookm sempre) → VERMELHO «camtps133_serializacao_so_o_nao_default»
```

A bateria: `python3 scripts/mutations_133.py` (aplica → compila → corre →
vermelho no pin esperado → repõe → compila). A sentinela R-092 fica
registada no `docs/REGRESSOES.md`. O verde final prova-se no run completo
da suíte (1514/0 + core verde no CI).

## §5 — A LISTA DO DONO NO C33 (um passo, um resultado esperado)

1. **Instalar por cima** do 1.3.2 (a assinatura é a mesma — não
   desinstalar).
2. **Abrir um projeto com um player** → **Play** → a câmara comporta-se
   EXACTAMENTE como na 1.3.2 (o camrig/camdrag de sempre — os defaults não
   mudaram nada; a cena antiga é igual).
3. **Pôr uma PAREDE atrás do player** (um corpo estático) → **Play** →
   andar de costas à parede: **a câmara ENCOSTA e nunca entra dentro do
   muro** (o braço encurta); afastar: o braço volta a abrir suavemente.
4. **No script da câmara, acrescentar `camcol(0.25)`** → o passo 3
   acontece (sem ele, o braço atravessa — o de sempre).
5. **Acrescentar `ombro(0.8, 0.2)`** → Play → a câmara olha POR CIMA do
   ombro (o jogador desloca-se para um lado do ecrã; a mira aponta ao
   mesmo sítio).
6. **Acrescentar `campitch(-60, 75)`** → arrastar o olhar muito para
   baixo/cima: o limite é o GOSTO do dono (−60..75), não o fixo −20..70.
7. **Acrescentar `mira(45)`** → Play → **SEGURAR o ACAO2**: o FOV
   APROXIMA (a vista fecha em 45°); **largar**: devolve ao normal. Sair do
   Play a meio da mira: o FOV volta ao de editor (a sandbox).
8. **Acrescentar `tremor(0.15)`** → Play → tocar ACAO2: a câmara ABANA e o
   tremor **DECAI até parar** sozinho (~1,5 s).
9. **No Inspector do «Controlos de toque»** → **olhar: modo** → **1
   (zona)**: o rect «OLHAR» aparece à direita → só o arrasto DENTRO dele
   roda a câmara (o dedo fora fica morto — antes QUALQUER dedo livre
   arrastava). **2 (stick)**: o joystick DIREITO aparece → arrastá-lo
   roda a câmara.
10. **Gravar → fechar → reabrir** → os campos de olhar persistem no .goni;
    **um projeto antigo abre igual** (as chaves novas só gravam quando
    mudadas).
11. (Se algo não aparecer) **a Consola com o filtro «bridge»** → as linhas
    «editor:» dizem o que a engine fez — mandar o print ao agente.
