# STATE.md — estado do projeto

Atualizado: 2026-12-14 · vc: 201 · 1.3.6 — A DENSIDADE E O LAYOUT
> A ESCALA ÚNICA de densidade (4/8/12 · linhas 32-36 · toque ≥40 ·
> ícones 20/24 — os tokens do IllusionDims + o ESPELHO C++
> ui/ChromeDims.h) · a fila do dock com GLIFO+rótulo curto+scroll+
> indicador (o «Á…» do print morre) · o «Definições» vira ENGRENAGEM
> que abre o painel flutuante (6 separadores) · o Inspector e o filtro
> da Consola COMPACTOS (o campo ~56dp do M3 desce a 32dp) · o orçamento
> do dock AFIRMADO (default 38% + viewport mínima 160dp no 800×360dp).
> RELATORIO-1.3.6.md (o audit dp ficheiro:linha no §1); as 1.3.5/1.3.4/
> 1.3.3/1.3.2/1.3.1/1.3.0 embaixo; as sete aguardam o dono no C33.

> Este ficheiro é um ÍNDICE, não é a verdade — a verdade é o código.
> Em caso de divergência: investigar, reportar, corrigir o índice. Nunca inventar.
> Atualiza-se no MESMO commit que fecha a sub-fase (regra §6 abaixo).

## §0 A era ILLUSION — a ETAPA 0, a STAGE 1, a 1.1, a 1.2, a 1.2.1/1.2.2,
a ANIM-IMPORT F1..F4, a 1.2.3, a INTEGRAÇÃO 1.2.4 e as 1.2.4.1..1.2.4.4

- **1.3.6 (vc 201) — A DENSIDADE E O LAYOUT (RELATORIO-1.3.6.md)**: a
  ESCALA ÚNICA (os tokens spaceXs/Sm/Md · rowCompact/Std · touchMin ·
  iconSm/Md no IllusionDims + o ESPELHO GL-free ui/ChromeDims.h) · a
  fila do dock com GLIFO+rótulo curto+scroll+indicador (a MiniTab — o
  «Á…» do print morre) · o «Definições» vira ENGRENAGEM de painel (6
  separadores; a renumeração) · o Inspector/Consola compactos (o campo
  M3 ~56dp desce a 32dp) · o orçamento do dock AFIRMADO (38%+160dp no
  800×360dp e 1600×720px). PROVADO no harness (FASE 1.3.6 do
  c33_virtual: 1602/0 + o gate check_136_densidade_layout.py no CI +
  as mutações M-1..M-8 vermelho→verde) · a REPARAÇÃO do push (run
  49509833234): a RAIZ nos pins de fonte da FASE 1.3.6 (o readSrc36
  relativo ao cwd → o __FILE__ — o ctest corre em build-tests/) · a
  REPARAÇÃO do build (run 49513747471): o contentPadding NÃO existe no
  OutlinedTextField do M3 1.3.0 — o campo e o filtro no MOLDE da casa
  (o CanvaField 1.2.22: o BasicTextField no vidro com placeholder/
  contentPadding REAIS); **NÃO VERIFICADO no C33** (§5).
- **1.3.5 (vc 200) — O PLAY SÓ COM O JOGO, O TOQUE E A CONSOLA
  (RELATORIO-1.3.5.md)**: o scrim opaco + a grelha morta em Play salvo a
  camada «playGrid» + o aviso «sem câmara de jogo» · o contrato FASE UI
  C (o OLHO/⋮ SÓ na seleccionada — o 1.º toque selecciona) + as
  reticências · a Consola com o dedup «×N» + o chip que FILTRA + o ponto
  com ACK (consoleAck — o «215 erro(s)» explicado: CUMULATIVO) · a
  auditoria A5 (o Run do editor C++ — ScriptEditor.cpp:1307 +
  VoniSystem.h:44; o port proposto, NÃO implementado). PROVADO no
  harness (FASE 1.3.5: 1558/0 + o gate check_135 + M-1..M-8);
  **NÃO VERIFICADO no C33** (a §5 — o print do conteúdo dos erros).
- **1.3.4 (vc 199) — A VIDA, O DANO E O HITSCAN (RELATORIO-1.3.4.md; a
  linha TPS §10)**: o HealthComp (HP/morrer/respawn; o passo da vida numa
  FONTE ÚNICA — o healthPlayStep ao lado do npcPlayStep) + o raycast
  MELHORADO (rayPonto/rayNormal/rayDist devolvem ponto/normal/distância e
  VÊM o heightfield; o raycast() de 1.2.6 fica como está) + o
  hit()→dano por script, a munição como variável V.ONI, o crosshair e o
  marcador de acerto (o HUD por script — o hook HudFn) e a HealthBar
  ligada por script (o adendo tic.COMP.campo) + a sandbox do HP no
  PlaySnapshot (o campo Hps). PROVADO no harness (test_health134 NOVO:
  7 pins + FASE 1.3.4 do c33_virtual: 1537/0 + as mutações M-1..M-7
  vermelho→verde); **NÃO VERIFICADO no C33** (a §5).
- **1.3.3 (vc 198) — A CÂMARA TPS (RELATORIO-1.3.3.md; a linha TPS §3)**:
  5 componentes V.ONI NO FIM da tabela — o camcol (o braço encurta contra
  paredes/TICs sólidos pelo sweep de esfera do Host), o ombro (o rig
  desloca sem tombar a vista), o tremor (a borda da acao2 ARMA e decai
  e^(−dec·t)), o campitch (o clamp −20..70 abre) e a mira (o FOV
  interpola e devolve; a recusa ensina) + o CONTROLO DE OLHAR no
  TouchControls (lookMode/zona/stick/sens — o dedo FORA da zona não é
  olhar; defaults = o LIVRE byte-compat) + o campo Cam do PlaySnapshot
  (o FOV de volta ao sair a MIRAR). PROVADO no harness
  (test_camtps133 NOVO: 7 pins + FASE 1.3.3 do c33_virtual: 1514/0 +
  as mutações M-1..M-7 vermelho→verde); **NÃO VERIFICADO no C33** (§5).
- **1.3.2 (vc 197) — A PARIDADE DO EDITOR C++ + O CÉU COM DONO
  (RELATORIO-1.3.2.md)**: as 4 «FALTA» da §0 (pan 1 dedo ·
  alinhar-câmara · colar · HDRI pela bridge) + o céu com dono (o starter
  nasce PROCEDURAL; as cenas SEM Environment ganham o TIC «Ambiente» —
  píxel a píxel, idempotente) + o kCompMeta completo + drag-reparent +
  multi-seleção na HierarchyPanel.kt. PROVADO no harness (1496/0 +
  M-1..M-7); as reparações do push (runs 49037460855/49040286550): o
  TETO do CODEMAP (415→398) e a ORDEM das funções LOCAIS do
  isDescendantHandle.
- **1.3.1 (vc 196) — O CharacterBody DE JOGO (RELATORIO-1.3.1.md)**: os
  11 parâmetros POR CORPO no BodyComp (defaults = o de sempre, gravados
  SÓ quando != default) + o tick refeito (aceleração/atrito, airControl,
  coyote, salto variável, DEGRAU, SLOPE LIMIT contra o heightfield, o
  PROBE com normal, faceMove). PROVADO no harness (test_charbody131: 9
  pins + FASE 1.3.1: 1455/0 + a mutação R-090; as golden INTOCADAS).
- **1.3.0 (vc 195) — O FLUXO DE NÍVEIS + OS GLIFOS (RELATORIO-1.3.0.md)**:
  os 5 ops de CENA na bridge + o menu «Cenas» + o diálogo do AUTO-SAVE
  com eco + o glifo do SOM + o losango de campo + a camada «icons»
  (default ON; a pref persiste). PROVADO no harness (FASE 1.3.0 + a
  mutação R-089); **NÃO VERIFICADO no C33** (a lista §5).
- **1.2.20–1.2.31 (vc 183–194) — OS BLOCOS A..H DA PARIDADE + OS
  HOTFIX DO BOOT + O PLAY EM JANELA + OS COLISORES**: o birthPos/NPC ·
  a toolbar compacta e o dockClamp · o Slider/Toggle/BarraDeVida + o
  Canva · a janela de Áudio · os nomes INGLESES dos presets (os PT
  viram aliases) · o adendo V.ONI (a reflexão tic.COMPONENTE.campo) · o
  hotfix R-086 (o boot passivo + as camadas ESTACIONADAS no
  core/Parked.h — a causa NÃO provada) · o Play em JANELA (o canal
  playWindowRect) · o fix R-088 (o buraco TRANSPARENTE + o scrim em
  faixas + o DOCK refeito) · o ColliderGizmo (os colisores visíveis) +
  a gravação POR CANAIS P/R/E (os relatórios de cada um).
- **1.2.10–1.2.19 (vc 173–182) — A FASE DE PARIDADE A..H**: o SafDispatch
  + o WorldEnvironment IMPLÍCITO (R-080) · o Canva + a aba Áudio · os
  Diálogos/NPC (R-083) · a TABELA de reflexão ComponentProps (R-078) · o
  DrawDiag · a verificação do Ambiente · o animAttachGm + o dock · o dock
  Consola/Assets · o seletor de cor · o picker de assets + o heightmap
  (LIÇÃO: os IMPORTS Compose em falta — as 1.2.16–1.2.18 saem SEM APK).
- **1.2.5–1.2.9 (vc 168–172) — OS 10 ADRs + A V.ONI FASE 1 + A FÍSICA
  A/B + OS WIDGETS + O VENTO + A ÁGUA**: destroy SOFT · o Collider +
  triggers + hit/entered/exited/raycast + «acao2» · InputText/ScrollVert
  · o windAt + os perfis + a corda verlet · a Água/Vegetação
  (waveHeightAt/aguaAltura).
- **1.2.4.x (vc 163..167) — A INTEGRAÇÃO E AS REPARAÇÕES**: a
  INTEGRAÇÃO 1.2.4 FECHADA (RELATORIO-1.2.4.md) · 1.2.4.1 o registo
  CORRIGIDO · 1.2.4.2 o «Criar TIC» no host do gémeo (R-077) · 1.2.4.3
  a vigia GoniPerf + o gate R-078 · 1.2.4.4 o stress ×200 + o TIC
  zumbi (R-079). **AGUARDA o C33.**
- **TERRENO T1..T4 — O TIC DE TERRENO COMPLETO (RELATORIO-TERRENO.md)**:
  heightmap em CHUNKS com LOD · a ESCULTURA · o splat 4 camadas · o
  chão na física. Pins ×8 + o preset. **NÃO VERIFICADO em ecrã real**.

- **LUZ AUTORAL (c33-rendering-mobile) — OS 3 TICs DE LUZ + O GIZMO
  (docs/C33-RENDER-*.md)**: os presets, o Light, o lit AUTORAL
  (kMaxSceneLights=4) + o ack CPU; kinds 14..16. **NÃO VERIFICADO em
  ecrã real**.

- **ANIM-IMPORT F1..F4 (vc 159..162)**: F1 o glTF COMPLETO (a pele nos
  BLOCOS + o remap) · F2 o FBX 7.x + a CURA DO CACHE STALE (a GERAÇÃO
  mata os caches; o residual ≥7-workers segue ABERTO) · F3 a animação
  SEPARADA com retargeting por nome · F4 a UI Compose (7 ações na
  bridge + as faixas de JOINT + a máquina de estados). **NÃO VERIFICADO
  em ecrã real**.

- **1.2.3 (vc 160) — A CI VERDE + AS 10 CORREÇÕES AUDITADAS** (o detalhe
  no RELATORIO-1.2.3.md, com a REPARAÇÃO CI da herança do merge 1.2.2 —
  o CANCEL cego dos toques; a corrida §4.1 vive no passo TSAN):
  **NÃO VERIFICADO em ecrã real**.
- **1.2.1 (vc 142) — A REPARAÇÃO DO OVERLAY NO C33 REAL**: o tema
  NÃO-flutuante + insets UMA vez; o EditorMeasure; o gate do layout.

- **STAGE 1.2 (1.2.0, vc 141) — FECHADA**: o REPAIR DO WORKSPACE
  LANDSCAPE · o olho do hub · o ícone ILS.

- **STAGE 1.1 (1.1.0, vc 140) — FECHADA (RELATORIO-1.1.0.md)**: a PONTE
  1.1.0 (catálogo pela ENGINE · edição · undo/redo · o bug da câmara)
  · a IDENTIDADE «buraco negro + olho» · o LAYOUT responsivo.

- **STAGE 1 (1.0.0, vc 139) — FECHADA (RELATORIO-1.0.0.md)**: a UI
  reconstruída em Compose (hub + overlay pela PONTE; o editor C++
  INTACTO) · a ASSINATURA D-6 (secrets `VV_*`) · pins ×13 · 12 gates.
- **ETAPA 0 — FECHADA (MIGRATION.md)**: o repo ativo é o `Illusion` (a origem `g.oni.vv` INTOCIDA, 5/5 ramos SHA-idênticos, fsck limpo) · a build VERDE no pin ubuntu-24.04 (o ubuntu-latest GCC 15.2 virava 2 testes FP — MIGRATION.md §3-a).

## §1 Onde estamos

- 0.12-W-1 (vc 138) + 0.12-Z2 F0..F5 (vc 130..137) — FECHADAS: a
  ARQUITETURA DO CÉU E DO CLIMA (o ACHADO GPU mediump→highp — R-076)
  · o raster_z2 contra o driver GLES real + o ATLAS FANTASMA (R-070)
  · o ciclo de vida (R-072) · o tom de chão (R-071) · o P0 do
  uLifetime (R-073) · os 9 bugs + a CAIXA NEGRA · as GOLDEN (R-074).

- **Campanha 0.12-Y-F2 (O CLIMA E O VENTO) — FECHADA (vc 124)**: o clima
  NÃO renderiza — CONFIGURA o ParticleEmitter do MESMO TIC (WindTIC ·
  AmbientEnvironment · os presets Wind/Rain/Snow/Storm · o uThunderFlash
  no céu). pins ×5 + R-064.

- **Campanha 0.12-V (OS 3 BUGS DO VIEWPORT 3D) — FECHADA (vc 123)**: o
  TELEPORTE do arrasto · o GIZMO ancorado · o TAMANHO variável — a
  FONTE ÚNICA composeWorld + a fórmula dist·tan(fov/2)·k. R-063.

- **FASE UI A..J + 0.12-Y A..E/C-FIX/F1/F2 — FECHADAS (vc 106..124)**
  (os tokens, as barras, a hierarquia, o viewport, o inspector, o
  editor de código, as abas Áudio/UI, a tela de projetos; o PBR, o
  céu, o dia/noite, as partículas, o clima).
- **0.12-QoL/X/U (vc 98–105) — FECHADAS**: o QoL (pins ×13 + R-056/57/58), a CÂMARA DE 3.ª PESSOA (o lookDelta a zerar; R-055) e o V.ONI BLOCO A (7 features, pins ×37 + R-052..54) — nos RELATORIO-0.12-{QoL,X-CAMRIG,U}*.md.
- **0.12-E/D/C/B/A + 0.11-Y/CTX/W — FECHADAS (vc 76–97)**: o SDF 3D
  abortado (E), o D-4 LOGO vivo, o layout C, a árvore de UI B, os bugs
  P0 A, os PNGs do Y, a CTX e a 0.11-W — cada história no seu
  RELATORIO-*.md.

## §2 O que está FEITO

> A história COMPLETA de cada campanha vive no seu RELATORIO-0.12-*.md
> (docs/) — este parágrafo é o ÍNDICE denso, não o arquivo.

- 0.6.x–0.9.5 — a fundação (V.ONI core, device real, CI) · 0.9.6+.4–.20
  os grupos A..J da UI · 0.10-M..0.11-W (vc 68–76) o .gmesh v3, a
  hierarquia, os materiais glTF, a animação skinada, o cull+LOD, o
  instancing, o streaming · 0.11-Y (vc 77–81) + 0.11-CTX a identidade e
  o contexto · 0.12-A..J (vc 82–120) os bugs P0, a árvore/Inspector de
  UI, o layout, o redesign 2.5D, a câmara 3.ª, o QoL, a FASE UI A..J ·
  0.12-U o View P/spawn/relógios · 0.12-V/Y-F2/Z2/W-1 (vc 123–138) os
  3 bugs do viewport (R-063), o CLIMA E O VENTO (R-064), o raster GLES
  real + goldens (R-070..R-074), a ARQUITETURA DO CÉU (R-076).
- ANIM-IMPORT F0..F4 (vc 158–162) — a auditoria confirmada + F1 o
  streaming com pele/remap/.gm + F2 o FBX 7.x + F3 a animação separada
  com retargeting + F4 a UI de animação + a REPARAÇÃO APK.
- 1.2.3 (vc 160) — a CI VERDE na ponta de script + as 10 correções
  auditadas (RELATORIO-1.2.3.md).

- TERRENO T1..T4 — o TIC de terreno (o heightmap em chunks com LOD, a
  escultura com undo/redo, o splat de 4 camadas, o heightfield de
  repouso na física; RELATORIO-TERRENO.md).

- LUZ AUTORAL (c33-rendering-mobile) — os 3 TICs de luz + o gizmo + o
  lit de 4 luzes de cena no shader (docs/C33-RENDER-*.md).

## §3 O que está PENDENTE (por ordem)

1. **Os prints do C33 1.2.19 — A..F FECHADOS** (1.2.20..1.2.25): o
   nascimento/layout/widgets/canva/áudio/nomes EN + aliases/reflexão V.ONI
   — aguarda o dono TESTAR; a proposta: as DOCS V.ONI no Kotlin.
2. **A FASE DE PARIDADE (prints do C33 1.2.9) — A..H FECHADOS** (…H o
   ADR-012 da chuva COMO PROPOSTA: docs/adr/ADR-012-*.md — só com
   CONTINUAR do dono).
3. **Fecho 0.11-W (BLOCO B, só com CONTINUAR)** — verificar R-048,
   RELATORIO-0.11-W-FECHO.md, atualizar README/BACKLOG/STATE.md.
4. **As FASES dos ADRs (docs/adr/) só arrancam com CONTINUAR** — o
   gizmo dos colisores (ADIADO da 1.2.6), o input P2 (ADR-004) e os
   VEÍCULOS (ADR-008 P2) continuam na fila.
5. **3 métricas qualitativas da CTX** fecham no relatório da campanha
   SEGUINTE.

## §4 Decisões fechadas (NÃO REABRIR)

- Culling CERTO (far 500, ~31% fora do frustum; §1.8 da 0.11-W) ·
  instancing só de MESMA assinatura, teto 64/draw · impostor limiar
  exclusivo 0=OFF, MASK discard, skinado NUNCA, RAM=UM bloco (R-041) ·
  streaming com orçamento por frame; o .gmesh abre por tabela (192 B).
- Compat: campos novos são opcionais com default; .goni/.gmesh antigos
  reproduzem byte a byte o comportamento anterior.
- Stub de testes: rasterizador honesto, SEM GLES real; pins rodam com
  injeção de dependências.
- V.ONI: fonte única no registo (VoniRegistry); docs gerados pelo
  voni_refgen (bijeção aferrada por sentinela).
- UI: unidade é TIC (nunca Node/GameObject/Entity); cores só em
  ui/Theme.h; vocabulário e acentos vigiados por gates.
- Documentação sem placeholders nem achismo (docs-lint R-016).
- STATE.md e CODEMAP.md são ÍNDICES; o código é a verdade.
- O APK instalado no device é SEMPRE o artefacto assinado do CI.
- 0.12-C: as PASTAS ponto ficam fora do picker; os FICHEIROS ponto
  ficam (0.8.5); a lupa é SÓ «pesquisar»; o vazio usa o glifo da
  PRÓPRIA função (emptyStateIcon) e tem SEMPRE uma ação real.

## §5 Regras de convivência

- Um commit só conta como fechado com o CI VERDE em todos os jobs.
- Toda a regressão estrutural ganha sentinela R-NNN com a mutação COLADA
  no relatório (quebrar → vermelho → repor → verde).
- Compat byte a byte nos formatos .goni/.gmesh; defaults novos explícitos.
- Cláusula calma de campanha: só o que o prompt da campanha manda.
- PARAR entre campanhas — a próxima só arranca com CONTINUAR do dono.
- Se o estado real divergir do esperado: PÁRA e reporta.
- Commit que fecha sub-fase com código TEM de incluir STATE.md (§6) ·
  a árvore vai INTEIRA no commit (um add -A numa árvore parcial EMPURRA
  as deleções — 614 deleções = um repo partido; conferir o diffstat).

## §6 Regra de atualização

O STATE.md é atualizado no MESMO commit que fecha a sub-fase: se o diff
toca código (cpp/, app/, tests/) e a mensagem declara sub-fase/feat/fix,
o STATE.md viaja no mesmo commit — o gate docs-lint fica vermelho com
"sub-fase declarada sem atualização do STATE.md" caso contrário.
Commits puramente documentais não são afetados.

## §7 Bloqueios conhecidos

- **Perna 2 do 0.11-T-FIX** adiada pelo dono · **o pin C33 da 0.11-W**
  depende do dono (APK vc 76, 203 MB, R-017) — nada na fila depende.
- **R-048 (streaming progressivo)** — a verificar no fecho da 0.11-W;
  se não existir entrada no REGRESSOES.md, é dívida declarada, não
  inventada · a corrida latente do corte paralelo sob TSAN (§4.1 do
  0.11-T) — passo de diagnóstico continue-on-error no CI; a caça segue
  suspensa.

## §8 Onde ir buscar detalhe

- `docs/RELATORIO-1.2.3.md` — o relatório da 1.2.3 (a reparação CI
  com veredictos teste-vs-código, a tabela das 10, a auditoria «não quebrar»).
- `docs/INTEGRACAO-INVENTARIO.md` — o inventário da integração 1.2.4
  (as 26 branches, a matriz, os conflitos provados, as falhas herdadas).
- `docs/RELATORIO-ANIM-IMPORT-{F0,F2,F3,F4}.md` + `docs/FBX_formato.md`
  — as fases F0..F4 e o subconjunto FBX real.
- `CODEMAP.md` — onde vive o quê + receitas de extensão (o ler código).
- `ARCHITECTURE.md` — o mapa dos módulos (o porquê das camadas).
- `docs/REGRESSOES.md` — sentinelas R-NNN (consulta, não leitura inteira).
- `BACKLOG.md` — rastreador de campanhas (na RAIZ do repo).
- `docs/RELATORIO-0.12-{QoL,X-CAMRIG,X-ABERTURA,E,D,C,B,A}*.md` — os
  relatórios das campanhas 0.12 (os pins e as mutações coladas em cada
  um; o índice denso vive no §1/§2).
- `tests/bench_ram_curve.cpp` (alvo `bench_ram`) — a curva 50k…12,3M
  do A-4 · `scripts/y0_gen_icons.py` — os PNGs do launcher.
- `docs/arquivo/` — os relatórios FECHADOS (71; o RELATORIO-0.9.6.md e
  a 0.11-T-FIX ficam fora) · `docs/TEMPLATE_PROMPT.md` ·
  `VONI_referencia.md` · `ci/scope.txt` — os caminhos de uma campanha.
## §9 As 4 perguntas antes de qualquer trabalho

1. §1 confirma que posso avançar? (a campanha/sub-fase em curso é a minha?)
2. §4 cobre o que vou tocar? (nenhuma decisão fechada a reabrir?)
3. §7 diz que estou desbloqueado? (nenhum bloqueio no meu caminho?)
4. O prompt alinha com §3? (a tarefa é a pendente da ordem?)

Se qualquer resposta for não: PÁRA e reporta ao dono.
