# STATE.md — estado do projeto

Atualizado: 2026-12-06 · vc: 176 · 1.2.13 — A TABELA DE REFLEXÃO DO
INSPECTOR (a FASE DE PARIDADE do dono · Bloco A/8 · RELATORIO-1.2.13.md):
a publicação E a escrita das props nascem da MESMA tabela
(editor-bridge/ComponentProps.h/.cpp — 23 componentes · 148 campos
editáveis com leitura+escrita+metadados no mesmo sítio; os tipos
número/bool/cor/vector/texto/ENUM/ASSET; as condições de visibilidade;
o clima/tipo/perfil/projeção promovidos a ESCOLHAS) — a bridge PERCORRE
a tabela e o R-078 afere o trio CONTRA ELA. 5 pins + FASE 1.2.13 do
c33_virtual (os TICs dos prints publicam os campos no device).

> Este ficheiro é um ÍNDICE, não é a verdade — a verdade é o código.
> Em caso de divergência: investigar, reportar, corrigir o índice. Nunca inventar.
> Atualiza-se no MESMO commit que fecha a sub-fase (regra §6 abaixo).

## §0 A era ILLUSION — a ETAPA 0, a STAGE 1, a 1.1, a 1.2, a 1.2.1/1.2.2,
a ANIM-IMPORT F1 · REPARAÇÃO CI · F2 · CURA CACHE · F3 · F4, a 1.2.3,
a INTEGRAÇÃO 1.2.4 e as 1.2.4.1..1.2.4.4

- **1.2.13 (vc 176) — A TABELA DE REFLEXÃO DO INSPECTOR (a FASE DE
  PARIDADE · Bloco A/8)**: o `editor-bridge/ComponentProps.h/.cpp` NOVO
  é a FONTE ÚNICA das props — publicar E escrever pela MESMA tabela
  (23 componentes · 148 campos; os ENUMS type/shape/windp/projection/
  weather com os ids canónicos; o ASSET 't'; o `linear` das cores; as
  condições de visibilidade) — a bridge PERCORRE a tabela
  (EditorBridge.cpp 3490→2493) e o gate R-078 afere o trio CONTRA ela.
  5 pins (test_reflexao1213.cpp) + M-Ra/M-Rb coladas + a FASE 1.2.13 do
  c33_virtual (1197/0). A LIÇÃO do CI: o KDoc «audio/*.gi» do 1.2.11
  abria um comentário ANINHADO (Kotlin aninha comentários de bloco) —
  «Unclosed comment» + 782 cascata; os .kt das fases 4-5 nunca tinham
  ido ao kotlinc (o par de chaves corrigido; o kotlinc 2.0.21 local
  confirma SEM cascata). A fila da paridade: B (o diagnóstico dos que
  não desenham) · C (o Ambiente) · D (a Animação) · E (o dock
  Consola/Assets) · F (o seletor de cor) · G (a malha importada e o
  terreno) · H (o ADR da chuva).

- **1.2.12 (vc 175) — OS DIÁLOGOS E OS NPCs (FASE 5 · ADR-008)**: o
  DialogComp (falas com opções/condições/comandos V.ONI) + o painel em
  Play (o feed que NÃO rouba o dedo do joystick) + o
  dialog()/dialogClose()/dialogoAtivo() à V.ONI + o NpcComp (o percurso
  por waypoints + a deteção pelos triggers + o link 1×/entrada) + a aba
  Diálogos + o **R-083** (o unmapFile64 cortava a página do VIZINHO — o
  SEGV do ld.so no 1.º throw do import; a M-83A colada). 9 pins.

- **1.2.11 (vc 174) — O CANVA E A ABA ÁUDIO (FASE 4 · ADR-005)**: o
  Canva (o uiTree com os rects RESOLVIDOS + as camadas/o snap) + a aba
  Áudio (o misturador PERSISTIDO + o 3D + o barramento) + o
  playSound com bus e o uiPressed() à V.ONI. 7 pins + R-081/R-082.
- **1.2.10 (vc 173) — ESTABILIDADE + VISUAL (FASE 3)**: o travamento
  morto (o SafDispatch: o I/O content:// no worker com prazo/disjuntor)
  + o hub/editor dos mockups (a escada azul-escura; o Inspector em
  secções) + o WorldEnvironment IMPLÍCITO no starter. 8 pins; R-080.
- **1.2.9 (vc 172) — A ÁGUA E A VEGETAÇÃO (ADR-006)**: o TIC Água (a
  FONTE ÚNICA waveHeightAt) + o TIC Vegetação + o aguaAltura(). 18 pins.
- **1.2.8 (vc 171) — O VENTO E OS PERFIS (ADR-011)**: o windAt + a
  MESMA fórmula no VS + os perfis + a corda verlet + o windForce(). 21 pins.
- **1.2.7 (vc 170) — OS WIDGETS DE JOGO (ADR-005 P1/P2)**: os kinds
  InputText e ScrollVert. 9 pins.
- **1.2.6 (vc 169) — A FASE A/B (ADR-001/004)**: o Collider + restituição
  + triggers + hit()/entered()/exited()/raycast() à V.ONI + o «acao2». 17
  pins.
- **1.2.5 (vc 168) — OS 10 ADRs + A V.ONI FASE 1**: destroy(alvo) SOFT +
  playSound/stopSound; R-013 regenerada; 15 pins; a LIÇÃO ABI (virtuals
  no FIM da vtable).

- **1.2.4.4 (vc 167) — O TRAVAMENTO**: o stress ×200 PROVOU o TIC ZUMBI
  do redo; fix `snapIsTombstone` + o detector R-079. **AGUARDA o C33.**

- **1.2.4.3 (vc 166) — A VIGIA DO «COLAR»**: MEDIÇÃO (tag GoniPerf) + o
  gate R-078 + a secção Material do Inspector.

- **1.2.4.2 (vc 165) — O «CRIAR TIC» NO HOST DO GÉMEO**: a cura REAL do
  R-077 (o host do AddComponentDialog + o gate). **AGUARDA SCREENSHOT**.

- **1.2.4 INTEGRAÇÃO (vc 163) — FECHADA (docs/RELATORIO-1.2.4.md)**:
  f4 → terreno → rendering → docs F0, o CI inteiro VERDE entre merges;
  o wip/terreno-paralela FORA (duplicado); o gatilho da rendering
  REVERTIDO; build-c33 fora do índice.

- **TERRENO T1..T4 — O TIC DE TERRENO COMPLETO (RELATORIO-TERRENO.md)**:
  heightmap em CHUNKS com LOD · a ESCULTURA · o splat 4 camadas · o
  chão na física. Pins ×8 + o preset. **NÃO VERIFICADO em ecrã real**.

- **LUZ AUTORAL (c33-rendering-mobile) — OS 3 TICs DE LUZ + O GIZMO
  (docs/C33-RENDER-*.md)**: os presets Directional/Point/Spot, o
  componente Light, o gizmo, o lit AUTORAL (kMaxSceneLights=4) + o ack
  CPU; kinds renumerados (13=Terreno; luzes 14..16). **NÃO VERIFICADO
  em ecrã real**.

- **ANIM-IMPORT F4 (vc 162) — A UI COMPOSE DE ANIMAÇÃO COMPLETA
  (RELATORIO-ANIM-IMPORT-F4.md)**: 7 ações novas na bridge (playback
  DADOS; mistura RUNTIME; transições SERIALIZADAS) · faixas de JOINT
  com prefill · a MÁQUINA DE ESTADOS · a UI completa. **NÃO VERIFICADO
  em ecrã real**.

- **ANIM-IMPORT F3 (vc 161) — ANIMAÇÃO SEPARADA + RETARGETING**: o .glb
  sem malhas entra (o .gm) + o attachGAnim retargeta por nome. Pins ×5.

- **A CURA DO CACHE STALE (0.11-T-FIX PERNA 3)**: o cache do
  `rangeIsFileBacked` sobrevivia ao munmap; a CURA é a GERAÇÃO (um unmap
  QUALQUER mata os caches) + o madvise confinado. As manifestações
  ≤4-workers MORRERAM; o residual ≥7 segue ABERTO (pré-existente).

- **ANIM-IMPORT F2 (vc 160) — FBX 7.x BINÁRIO E ASCII**: o subconjunto
  REAL no MESMO downstream do glTF. Pins ×9.

- **1.2.3 (vc 160) — A CI VERDE NA PONTA DE SCRIPT + AS 10 CORREÇÕES
  AUDITADAS (RELATORIO-1.2.3.md)**: a REPARAÇÃO CI (a32ed11) por rebase
  (a run 35 prova a cura); a auditoria das 10 fecha com as dez
  EXISTENTES e o «não quebrar»; o APK de teste é o artefacto assinado
  do CI (160 > 159 > 158).
  **NÃO VERIFICADO em ecrã real** (o C33 físico é do dono).

- **REPARAÇÃO CI — a herança vermelha do merge 1.2.2 (vc 159; o detalhe
  nos RELATORIOS ANIM-IMPORT-F1 §6 e 1.2.3 §2)**: o CANCEL CEGO dos
  toques injectados matava os hooks de TESTE do InputState — CURA: a
  limpeza SÓ na transição da rota da bridge (c33_virtual 1113/0). A
  corrida §4.1 segue FORA (a caça vive no passo TSAN).

- **ANIM-IMPORT F1 (vc 159) — GLB/glTF COMPLETO**: a PELE nos BLOCOS do
  streaming + o REMAP dos JOINTS_0. Pins ×5.

- **1.2.1 (vc 142) — A REPARAÇÃO DO OVERLAY NO C33 REAL**: o tema
  NÃO-flutuante + insets UMA vez; o EditorMeasure (viewport ≥50%);
  o gate overlay_layout_check.py.

- **STAGE 1.2 (1.2.0, vc 141) — FECHADA**: o REPAIR DO WORKSPACE
  LANDSCAPE · o olho do hub · o ícone ILS.

- **STAGE 1.1 (1.1.0, vc 140) — FECHADA (RELATORIO-1.1.0.md)**: a
  PONTE 1.1.0 (CATÁLOGO pela ENGINE; EDIÇÃO com lista branca; undo/
  redo/dirty; o BUG DA CÂMARA curado; pins ×7) · a IDENTIDADE «buraco
  negro + olho» · o LAYOUT responsivo.

- **STAGE 1 (1.0.0, vc 139) — FECHADA (RELATORIO-1.0.0.md)**: a UI
  reconstruída em Compose (hub + overlay pela PONTE; o editor C++
  INTACTO) · a ASSINATURA D-6 (keystore nova + secrets `VV_*`) · pins
  ×13 · 12 gates VERDES · c33_virtual 1113/0.
- **ETAPA 0 — FECHADA (MIGRATION.md)**: o repo ativo é o `Illusion` (a origem `g.oni.vv` INTOCIDA, 5/5 ramos SHA-idênticos, fsck limpo) · a build VERDE no pin ubuntu-24.04 (o ubuntu-latest GCC 15.2 virava 2 testes FP — MIGRATION.md §3-a).

## §1 Onde estamos

- 0.12-W-1 (vc 138) + 0.12-Z2 F0..F5 (vc 130..137) — FECHADAS: a
  ARQUITETURA DO CÉU E DO CLIMA (o céu por defeito, o alvo por nome, o
  ACHADO GPU mediump→highp — R-076) · o raster_z2 contra o driver GLES
  real, o fuzzing + o ATLAS FANTASMA (R-070), o ciclo de vida (R-072),
  o tom de chão (R-071), o P0 do uLifetime (R-073), os 9 bugs + a
  CAIXA NEGRA, as GOLDEN IMAGES (R-074).

- **Campanha 0.12-Y-F2 (O CLIMA E O VENTO) — FECHADA (vc 124)**: o clima
  NÃO renderiza — CONFIGURA o ParticleEmitter do MESMO TIC (WindTIC ·
  AmbientEnvironment · os presets Wind/Rain/Snow/Storm · o uThunderFlash
  no céu). pins ×5 + R-064.

- **Campanha 0.12-V (OS 3 BUGS DO VIEWPORT 3D) — FECHADA (vc 123)**: o
  TELEPORTE do arrasto · o GIZMO ancorado no local-as-world · o TAMANHO
  variável — a FONTE ÚNICA composeWorld + a fórmula dist·tan(fov/2)·k.
  pins ×4 + R-063 + M-V1/V2/V3.

- **FASE UI A..J + 0.12-Y A..E/C-FIX/F1/F2 — FECHADAS (vc 106..124)**
  (RELATORIO-FASE-UI.md + RELATORIO-0.12-Y-*.md — os tokens, as barras,
  a hierarquia, o viewport, o inspector, o editor de código, as abas
  Áudio/UI, a tela de projetos; o PBR, o céu, o dia/noite, as
  partículas, o clima).
- **0.12-QoL/X/U (vc 98–105) — FECHADAS**: o QoL (pins ×13 + R-056/57/58), a CÂMARA DE 3.ª PESSOA (o lookDelta a zerar; R-055) e o V.ONI BLOCO A (7 features, pins ×37 + R-052..54) — nos RELATORIO-0.12-{QoL,X-CAMRIG,U}*.md.
- **0.12-E/D/C/B/A + 0.11-Y/CTX/W — FECHADAS (vc 76–97)**: o SDF 3D
  abortado (E), o D-4 LOGO vivo com D-1..D-3 DORMENTES, o layout C, a
  árvore de UI B, os bugs P0 A, os PNGs do Y, a CTX e a 0.11-W (o fecho
  BLOCO B só por ordem do dono) — cada história no seu RELATORIO-*.md.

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

1. **A FASE DE PARIDADE E REPARAÇÃO do dono (os prints do C33 1.2.9)**
   — o Bloco A (1.2.13) FECHOU o Inspector genérico; a fila: B o
   diagnóstico dos que não desenham (Água/Vegetação/Corda/Áudio + o
   motivo na Consola) · C o Ambiente implícito editável (verificar a
   1.2.10) · D a Animação (dock redimensionável + importar) · E o dock
   Consola/Assets (~35%) · F o seletor de cor · G a malha importada no
   Player/NPC/Rigid/Static + o heightmap PNG · H o ADR da chuva
   (SÓ PROPOSTA — colisão por emissor/poças/acumulação).
2. **Fecho 0.11-W (BLOCO B, só com CONTINUAR do dono)** — verificar R-048,
   RELATORIO-0.11-W-FECHO.md, atualizar README/BACKLOG/STATE.md; o pin
   C33 (§1) entra no §3 do fecho.
3. **As FASES dos ADRs (docs/adr/) só arrancam com CONTINUAR do dono** —
   a 1.2.12 fechou a FASE 5 (os Diálogos + os NPCs, ADR-008); o gizmo
   dos colisores (ADIADO da 1.2.6), o input P2 (ADR-004) e os VEÍCULOS
   (ADR-008 P2) continuam na fila.
4. **3 métricas qualitativas da CTX** fecham no relatório da campanha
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
- `tests/bench_ram_curve.cpp` (alvo `bench_ram`, GONI_BENCH_RAM OFF) —
  a curva 50k…12,3M do A-4 · `scripts/y0_gen_icons.py` — os PNGs do
  launcher (o threshold documentado lá dentro).
- `docs/arquivo/` — os relatórios FECHADOS (71; o RELATORIO-0.9.6.md
  fica fora — âncora do gate R-015; a 0.11-T-FIX também — Perna 2
  adiada) · `docs/TEMPLATE_PROMPT.md` · `VONI_referencia.md` ·
  `ci/scope.txt` — os caminhos que uma campanha pode tocar.
## §9 As 4 perguntas antes de qualquer trabalho

1. §1 confirma que posso avançar? (a campanha/sub-fase em curso é a minha?)
2. §4 cobre o que vou tocar? (nenhuma decisão fechada a reabrir?)
3. §7 diz que estou desbloqueado? (nenhum bloqueio no meu caminho?)
4. O prompt alinha com §3? (a tarefa é a pendente da ordem?)

Se qualquer resposta for não: PÁRA e reporta ao dono.
