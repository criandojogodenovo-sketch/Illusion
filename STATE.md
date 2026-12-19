# STATE.md — estado do projeto

Atualizado: 2026-12-20 · branch ui2/integracao-1.2.29 · vc: 192 (a
1.2.29 da tag v1.2.29-C33, intocada) — a ETAPA 1 da INTEGRAÇÃO UI2
(RELATORIO-UI2-INTEGRACAO-ETAPA-0-1.md): o núcleo ui2/ transplantado
de bc2ae6f; a ETAPA 2 (a cirurgia do main.cpp) aguarda autorização.

> Este ficheiro é um ÍNDICE, não é a verdade — a verdade é o código.
> Em caso de divergência: investigar, reportar, corrigir o índice. Nunca inventar.
> Atualiza-se no MESMO commit que fecha a sub-fase (regra §6 abaixo).

## §0 A era ILLUSION — a ETAPA 0, a STAGE 1, a 1.1, a 1.2, a 1.2.1/1.2.2,
a ANIM-IMPORT F1..F4, a 1.2.3, a INTEGRAÇÃO 1.2.4 e as 1.2.4.1..1.2.4.4

- **ETAPA 1 da INTEGRAÇÃO UI2 (2026-12-20, branch ui2/integracao-1.2.29)**:
  o transplante VERBATIM de bc2ae6f — os 30 TUs `cpp/ui2/` (F1–F9) + 12
  testes + 4 scripts + 25 docs; a união dos CMakeLists (goni_vv E o
  test_core/c33_virtual) SEM remover entrada da engine. SUÍTE UNIÃO:
  1685/0 (1539+146) · c33_virtual 1366/0 · 15 gates VERDES · o CI
  verde (run 50536685502, os 4 jobs). O main.cpp
  ainda NÃO referencia o ui2/ (ETAPA 2 = os ganchos g_ui2 + os 6 wiring
  tests; os gates ui2_integracao/fase15 esperam as ETAPAS 3/5).
- **1.2.29 (vc 192) — O PLAY EM JANELA + OS PAINÉIS (RELATORIO-1.2.29.md)**:
  o Play abre o jogo NUMA JANELA por cima do editor PAUSADO (o canal
  PRÓPRIO playWindowRect na bridge; o ScopedScreen do UiContext: a UI de
  jogo no espaço LOCAL; o toque superfície→local no handleTouch; o
  aspect da câmara pela janela; o chrome da UI Compose) + a PROPORÇÃO
  nas Definições do Projecto (setPlayAspect persiste no settings.goni;
  o palco do Canva segue o FIT) + o CHÃO do dock passa a ser do
  CONTEÚDO (DOCK_CHROME_DP — os painéis a 800×360 com ~126dp úteis).
  PROVADO no harness (test_playwindow1229 + FASE 1.2.29: 1366/0 + 4
  mutantes vermelho→verde); **NÃO VERIFICADO no C33** (a lista §6).
- **1.2.28 (vc 191) — O HOTFIX DO BOOT · R-086**: o print do dono
  1.2.27/190 (o boot para DEPOIS do áudio; nunca 6/6) — o caminho
  crítico VOLTA À 1.2.25 (sem watchdog/glcaps/anel/publishBootState;
  BootTrace.h/.cpp: átomicos + boot-trace.txt fwrite+fflush; o
  snapshot mínimo nasce NO POLL da bridge) + Água/Vegetação/Corda
  ESTACIONADAS (core/Parked.h — fora do boot/registo/catálogo; cenas
  antigas sem crash + «componente estacionado») + o cabeçalho de 2
  linhas + a Consola com chão de 6 linhas. CAUSA NÃO PROVADA (a
  hipótese: o publishBootState no meio do arranque; o boot-trace diz
  o passo se voltar a parar). **NÃO VERIFICADO no C33** (a lista §6
  do RELATORIO; a parte B/1.2.29 — Play sobreposto + painéis — só
  depois do teste).
- **1.2.27 (vc 190) + 1.2.26 (vc 189) — OS HOTFIX DO BOOT QUE
  REGRESSARAM (R-085/R-084 · RELATORIO-1.2.27.md)**: as 3 camadas
  NUNCA-FATAIS + o WATCHDOG com TETO + o BOOT VISÍVEL
  (publishBootState/bootStalled) + os MARCADORES BOOT n/N — o print
  1.2.27 (para depois do áudio) PROVOU a regressão; a 1.2.28 reverteu
  TUDO (EngineLoopDiag apagado; a R-084 fica histórica).
- **1.2.25 (vc 188) — O ADENDO V.ONI (Bloco F)**: o tic.COMPONENTE.campo
  pela MESMA tabela do Inspector + o attach pelo núcleo da bridge + a
  PALAVRA PROIBIDA saiu do produto. 7 pins + FASE 1.2.25.
- **1.2.24 (vc 187) — OS NOMES INGLESES DOS TICS (Bloco E)**: os CINCO
  presets PT nascem EN (Terrain/Rope/Water/Vegetation/Dialog — kinds e
  ORDEM intactos) e os PT viram ALIASES do createTic (os projectos
  antigos não partem); pin preset_1224 + FASE 1.2.24 (catálogo).
- **1.2.23 (vc 186) — A JANELA DE ÁUDIO (Bloco D)**: o enum ganha a
  WorkspaceWindow.AUDIO + o botão na aba + a janela com o MESMO corpo
  em GRANDE; pin no EditorHeightBudgetTest.

- **1.2.22 (vc 185) — OS WIDGETS DE VALOR + O CANVA (Bloco C)**: o
  Slider/Toggle/BarraDeVida (kinds 11..13 · a ABI no fim) + as props
  pela tabela (28→31) + o Canva; LIÇÃO: a varredura varre TODOS os
  símbolos-compose do diff. 5 pins + FASE 1.2.22.
- **1.2.21 (vc 184) — O LAYOUT DO C33 (Bloco B)**: a toolbar COMPACTA
  e RECOLHÍVEL · a `dockClamp` PURA (35%/50%) · os rótulos numa linha.
- **1.2.20 (vc 183) — O NASCIMENTO À FRENTE + O NPC + A LINHA POSITIVA
  (Bloco A)**: o `birthPos` no preset, o NPC ganha o cubo e o
  `reportDrawn` loga o par honesto. 4 pins + FASE 1.2.20.
- **1.2.19 (vc 182) — O PICKER DE ASSETS + O HEIGHTMAP (Bloco G)**: o
  picker + o assetAssign + o terrainHeightmap; LIÇÃO: os IMPORTS
  Compose em falta (as 1.2.16–1.2.18 saem SEM APK).
- **1.2.18 (vc 181) — O SELETOR DE COR (Bloco F)**: o seletor compacto
  (amostra + hex + 4 sliders) — a matemática no ColorMath.kt PURO.
- **1.2.17 (vc 180) — O DOCK CONSOLA/ASSETS (Bloco E)**: o Assets é o
  7.º separador do dock; as janelas flutuantes MORREM (clamp ~35%).
- **1.2.16 (vc 179) — O IMPORT DA ANIMAÇÃO + O DOCK REDIMENSIONÁVEL
  (Bloco D)**: o animAttachGm anexa o .gm ao SELECIONADO (retargeting
  POR NOME) + a HDragHandle do dock. 4 pins + FASE 1.2.16.
- **1.2.15 (vc 178) — O AMBIENTE IMPLÍCITO: A VERIFICAÇÃO (Bloco C)**:
  a FASE prova o CONJUNTO no device. 9 checks.
- **1.2.14 (vc 177) — O DIAGNÓSTICO DO «PORQUÊ NÃO DESENHA» (Bloco B)**:
  o DrawDiag edge-triggered na Consola + a birthPose da corda. 5 pins.
- **1.2.13 (vc 176) — A TABELA DE REFLEXÃO DO INSPECTOR (Bloco A)**:
  o ComponentProps.h/.cpp NOVO — publicar E escrever pela MESMA tabela
  (23 componentes · 148 campos; o R-078 afere contra ela).
- **1.2.12 (vc 175) — OS DIÁLOGOS E OS NPCs (FASE 5 · ADR-008)**: o
  DialogComp + o NpcComp + a aba Diálogos + o **R-083** (o unmapFile64
  cortava a página do VIZINHO). 9 pins.
- **1.2.11 (vc 174) — O CANVA E A ABA ÁUDIO (FASE 4)**: o Canva + a
  aba Áudio + o playSound com bus e o uiPressed(). 7 pins.
- **1.2.10 (vc 173) — ESTABILIDADE + VISUAL (FASE 3)**: o SafDispatch +
  o hub dos mockups + o WorldEnvironment IMPLÍCITO. R-080.
- **1.2.9 (vc 172) — A ÁGUA E A VEGETAÇÃO (ADR-006)**: o TIC Água
  (waveHeightAt) + o TIC Vegetação + o aguaAltura(). 18 pins.
- **1.2.8 (vc 171) — O VENTO E OS PERFIS (ADR-011)**: o windAt + os
  perfis + a corda verlet + o windForce(). 21 pins.
- **1.2.7 (vc 170) — OS WIDGETS DE JOGO (ADR-005)**: InputText/ScrollVert.
- **1.2.6 (vc 169) — A FASE A/B (ADR-001/004)**: o Collider + triggers +
  hit()/entered()/exited()/raycast() à V.ONI + o «acao2». 17 pins.
- **1.2.5 (vc 168) — OS 10 ADRs + A V.ONI FASE 1**: destroy(alvo) SOFT +
  playSound/stopSound; 15 pins; a LIÇÃO ABI (virtuals no FIM da vtable).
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

1. **A FASE DOS PRINTS do C33 1.2.19 — A..F FECHADOS (1.2.20..1.2.25,
   as releases v1.2.20-C33..v1.2.25-C33)**: A o nascimento à frente · B
   o layout · C os widgets de valor + o canva · D a janela de áudio ·
   E os nomes EN + aliases · F a reflexão V.ONI + as tabelas — aguarda
   o dono TESTAR no C33; a proposta colada: as DOCS V.ONI no Kotlin
   (o achado da §1 do RELATORIO-1.2.25).
2. **A FASE DE PARIDADE E REPARAÇÃO do dono (os prints do C33 1.2.9)**
   — A..H FECHADOS (…· H o ADR-012 da chuva COMO PROPOSTA:
   docs/adr/ADR-012-chuva-colisao-pocas-acumulacao.md — implementa-se
   só com o CONTINUAR do dono).
3. **Fecho 0.11-W (BLOCO B, só com CONTINUAR do dono)** — verificar R-048,
   RELATORIO-0.11-W-FECHO.md, atualizar README/BACKLOG/STATE.md; o pin
   C33 (§1) entra no §3 do fecho.
4. **As FASES dos ADRs (docs/adr/) só arrancam com CONTINUAR do dono** —
   a 1.2.12 fechou a FASE 5 (os Diálogos + os NPCs, ADR-008); o gizmo
   dos colisores (ADIADO da 1.2.6), o input P2 (ADR-004) e os VEÍCULOS
   (ADR-008 P2) continuam na fila.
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
