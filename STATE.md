# STATE.md — estado do projeto

Atualizado: 2026-11-30 · vc: 163 · 1.2.4 INTEGRAÇÃO EM CURSO — o merge
f4 (ANIM-IMPORT F1..F4 COMPLETO: o GLB completo, o FBX 7.x, a UI de
animação com mistura/máquina de estados/faixas) entra primeiro; a
seguir: terreno (T1..T4), rendering (luz; a alteração da ao gatilho do
workflow c33-crash-capture.yml REVERTIDA), os docs F0, a limpeza dos
build-c33 e o fecho (RELATORIO-1.2.4.md + pré-lançamento). Inventário
e conflitos provados: docs/INTEGRACAO-INVENTARIO.md. C33 físico: do dono.

> Este ficheiro é um ÍNDICE, não é a verdade — a verdade é o código.
> Em caso de divergência: investigar, reportar, corrigir o índice. Nunca inventar.
> Atualiza-se no MESMO commit que fecha a sub-fase (regra §6 abaixo).

## §0 A era ILLUSION — a ETAPA 0, a STAGE 1, a 1.1, a 1.2, a 1.2.1/1.2.2,
a ANIM-IMPORT F1 · REPARAÇÃO CI · F2 · CURA CACHE · F3 · F4, a 1.2.3 e
a INTEGRAÇÃO 1.2.4

- **1.2.4 INTEGRAÇÃO (vc 163) — EM CURSO (docs/INTEGRACAO-INVENTARIO.md
  + docs/RELATORIO-1.2.4.md)**: a ordem confirmada pelo dono — f4 →
  terreno → rendering → docs F0, o release CI inteiro VERDE entre
  merges; `wip/terreno-paralela` NÃO entra (DUPLICADO provado do T1 do
  terreno: 824 ficheiros mas só 16 com conteúdo real, sem T2/T3/T4 —
  fica como backup); o gatilho do workflow da rendering REVERTIDO no
  merge (só o código entra); `tests/build-c33/*.o` limpos no fim (o CI
  compila da fonte — provado). Identidade UMA vez: 1.2.4/163.

- **ANIM-IMPORT F4 (vc 162) — A UI COMPOSE DE ANIMAÇÃO COMPLETA
  (RELATORIO-ANIM-IMPORT-F4.md)**: 7 ações novas na bridge (playback
  mode/speed — DADOS gravados; mistura setBlend/crossfade/stopBlend —
  RUNTIME; transições add/remove — SERIALIZADAS; recusos que NOMEIAM o
  problema) · as faixas de JOINT (jpos/jrot/jescala POR NOME em
  element) editam-se com prefill e recusa honesta (a snapshot publica o
  esqueleto 256+contagem; otherTracks fica SÓ à UI) · o runtime: a
  MÁQUINA DE ESTADOS (o fim do clip «once» dispara a PRIMEIRA
  transição — crossfade ao destino, tempo contínuo; a antevisão ISOLA
  tudo) e a antevisão da viewport MISTURA o peso manual · a UI
  Compose: modo+velocidade, menu de joints+3 faixas, slider do peso,
  crossfade+Parar, transições com Adicionar/Remover, os «em breve»
  textuais (condições, faixas de UI). Pins ×4 + c33_virtual 1113/1113.
  **NÃO VERIFICADO em ecrã real**.

- **ANIM-IMPORT F3 (vc 161) — ANIMAÇÃO SEPARADA + RETARGETING BÁSICO
  (RELATORIO-ANIM-IMPORT-F3.md)**: o .glb/.gltf SEM malhas deixa de ser
  recusado (o parse segue; o helper gltfWriteGanim escreve o .gm
  sozinho — serve o glTF E o FBX) e o dialogo do finalize pergunta o
  TIC alvo (kind 'g'): o attachGAnim RETARGETA POR NOME ao esqueleto
  que o TIC JÁ TIVER (outra ordem incluída) e AVISA os joints sem
  correspondência (nome+contagem — nunca silêncio; o VAZIO continua
  recusado com a mensagem a NOMEAR o que falta). Pins ×5. **NÃO
  VERIFICADO em ecrã real**.

- **A CURA DO CACHE STALE (0.11-T-FIX PERNA 3 — RELATORIO-0.11-T-FIX-
  PERNA3-CACHE.md)**: o cache do `rangeIsFileBacked` sobrevivia ao munmap
  (o wild-write no REGISTO MORTO que o TSAN não via). A CURA: a GERAÇÃO
  (um unmap QUALQUER mata todos os caches) + o span do madvise
  confinado. Pin `fix_p1_cache_stale_morre_no_munmap` (red→green
  provado). As manifestações ≤4-workers desta sandbox MORRERAM; o
  residual ≥7 workers forçados segue ABERTO (pré-existente na base — §3 do relatório).

- **ANIM-IMPORT F2 (vc 160) — FBX 7.x BINÁRIO E ASCII
  (RELATORIO-ANIM-IMPORT-F2.md · docs/FBX_formato.md)**: o .fbx IMPORTA
  pelo subconjunto REAL (parser binário 7.1-7.7 + ASCII 7.x + zlib
  PURO FbxInflate); malha/material/PELE/CLIPS no MESMO downstream do
  glTF; os avisos honestos contam. Pins ×9 + wiring085 ('m'). **NÃO
  VERIFICADO em ecrã real**.

- **1.2.3 (vc 160) — A CI VERDE NA PONTA DE SCRIPT + AS 10 CORREÇÕES
  AUDITADAS (RELATORIO-1.2.3.md)**: a REPARAÇÃO CI (a32ed11) entra
  nesta ponta por rebase (os diffs re-verificados; a run 35 é a prova
  da cura); a auditoria das 10 fecha com as dez EXISTENTES (§3) e a
  «não quebrar» no §4 (runCatching, capturador, chaves, %d=0, blur=0);
  o APK de teste é o artefacto assinado do CI (160 > 159 > 158).
  **NÃO VERIFICADO em ecrã real** (o C33 físico é do dono).

- **REPARAÇÃO CI — a herança vermelha do merge 1.2.2 (vc 159; o detalhe
  no RELATORIO-ANIM-IMPORT-F1.md §6 e no RELATORIO-1.2.3.md §2, com os
  veredictos teste-vs-código)**: o CANCEL CEGO dos toques injectados
  (e9f8219) matava os hooks de TESTE do InputState (o menu ⋯ morto → o
  export sem PNG → o SEGFAULT da FASE 18) — CURA: a limpeza SÓ na
  transição da rota da bridge (o c33_virtual 1113/0). Camadas GL ao 9
  (a viewport-fbo é produto 1.2.2), sentinela do glViewport no padrão
  novo, gate R-005 com o launchHubIo e o guarda do probePx18. A corrida
  §4.1 segue FORA (a caça vive no passo TSAN).

- **ANIM-IMPORT F1 (vc 159) — GLB/glTF COMPLETO
  (RELATORIO-ANIM-IMPORT-F1.md)**: o BACKLOG 0.10-A FECHA — (1) o
  streaming escreve pele nos blocos (o MESMO layout do writeGMesh; a
  verificação bit a bit compara a pele) + o REMAP dos JOINTS_0 pela
  ordem do esqueleto (`GltfSkin::origToJoint`, o bug latente CURADO no
  merge E no streaming com pin); (2) o import EXPANDIDO anexa o .gm à
  PEÇA SKINADA no finalize (`gltfExpandAttachAnim`); (3) os AVISOS
  honestos de morph/câmaras/luzes/jpeg chegam ao toast. Pins F1 ×5. O
  c33_virtual 26.1 segue verde pelo streaming. **NÃO VERIFICADO em
  ecrã real** (a screenshot do C33 é do dono).

- **1.2.1 (vc 142) — A REPARAÇÃO DO OVERLAY NO C33 REAL
  (RELATORIO-1.2.1.md)**: o dono viu a 1.2.0 FALHAR no C33. A CADEIA: a
  JANELA do Dialog com o tema POR DEFEITO (FLUTUANTE + o decor a
  CONSUMIR os insets DUAS vezes) + os DEFAULTS a medir cfg + o
  INVARIANTE da viewport inexistente. A CURA: o tema NÃO-flutuante
  translúcido + decorFitsSystemWindows(false) + insets UMA vez; o
  MODELO DE MEDIDA EditorMeasure (viewport NUNCA <50%); o
  OverlayDiagnostics.kt (logcat ILLUSION/OVERLAY); o HUB em DUAS
  COLUNAS; o gate overlay_layout_check.py. **NÃO VERIFICADO em ecrã
  real** (§5). O R do tema é Illusion_EditorOverlay (a lição do CI).

- **STAGE 1.2 (1.2.0, vc 141) — FECHADA (RELATORIO-1.2.0.md)**: o REPAIR
  DO WORKSPACE LANDSCAPE (o MODELO DE MEDIDA AUTORITATIVO, pins ×3) · O
  OLHO HIPER-REALISTA ANIMADO do hub (9 camadas, 7 animações em
  FloatState) · O ÍCONE «ILS».

- **STAGE 1.1 (1.1.0, vc 140) — FECHADA (RELATORIO-1.1.0.md)**: a
  PONTE 1.1.0 (CATÁLOGO pela ENGINE; EDIÇÃO por componente com lista
  branca; undo/redo/dirty; O BUG DA CÂMARA curado; pins ×7) · a
  IDENTIDADE «buraco negro + olho» · o LAYOUT responsivo.

- **STAGE 1 (1.0.0, vc 139) — FECHADA (RELATORIO-1.0.0.md)**: a UI
  reconstruída em Kotlin + Compose (hub + overlay pela PONTE
  cpp/editor-bridge/; o editor C++ INTACTO como fallback) · a ASSINATURA
  D-6 FECHADA (keystore NOVA + 4 secrets `VV_*`) · pins ×13 · 12 gates
  VERDES · c33_virtual 1113/0.
- **ETAPA 0 — FECHADA (MIGRATION.md)**: o repo ativo é o `Illusion` (a origem `g.oni.vv` INTOCIDA, 5/5 ramos SHA-idênticos, fsck limpo) · a build VERDE no pin ubuntu-24.04 (o ubuntu-latest GCC 15.2 virava 2 testes FP — MIGRATION.md §3-a).

## §1 Onde estamos

- **Campanha 0.12-W-1 — FECHADA (vc 138): A ARQUITETURA DO CÉU E DO
  CLIMA** (RELATORIO-0.12-W-1-ARCHITECTURE.md): o céu POR DEFEITO · o
  AmbientEnvironment com ALVO POR NOME · a grelha na janela GL exata ·
  a LUA/estrelas · **O ACHADO GPU P0**: int/uint MEDIUMP no FS —
  NUVENS/ESTRELAS NUNCA desenharam no GPU real (cura `precision highp
  int` + goldens re-baselined). Pins ×10 + R-076 + o raster --w1 (13/0).

- **Campanha 0.12-Z2 — F0..F5 (vc 130..137) FECHADAS** (RELATORIO-
  0.12-Z2-*.md): F0 o raster_z2 contra o DRIVER GLES REAL (píxeis
  LIDOS) · F1/F1-R o fuzzing 1500 ciclos + o ATLAS FANTASMA (R-070) ·
  F1-BIS os 9 achados do ciclo de vida (R-072) · F2 o tom de chão + o
  «Repor câmara» (R-071) · F3 o P0 do uLifetime (R-073) · F4 os 9 bugs
  4.2 + a CAIXA NEGRA · F5 as GOLDEN IMAGES + R-074 + 2 gates.

- **Campanha 0.12-Y-F2 (O CLIMA E O VENTO) — FECHADA no código (vc 124;
  RELATORIO-0.12-Y-F2-WEATHER.md)**: o clima NÃO renderiza — CONFIGURA
  o ParticleEmitter do MESMO TIC. O WindTIC · o AmbientEnvironment (na
  criação E no Inspector) · o VS com `+ (uWind * localTime)` · o FS do
  céu com uThunderFlash · os presets Wind/Rain/Snow/Storm · o .goni
  transporta. pins ×5 + R-064 + M-Yg1/M-Yg2 ao vivo.

- **Campanha 0.12-V (OS 3 BUGS DO VIEWPORT 3D) — FECHADA no código
  (vc 123; o CI VERDE)** (a cláusula calma: SÓ viewport/gizmo/render
  do editor + testes; a história no RELATORIO-0.12-V-VIEWPORT.md):
  (1) o TELEPORTE do arrasto (o feedback escrevia world = TRS LOCAL);
  (2) o GIZMO ancorado no tr->pos local-as-world; (3) o TAMANHO
  variável (sem tan(fov/2)). A FONTE ÚNICA TransformSystem::composeWorld
  + worldToLocalPos + gizmoAnchor + a fórmula do dono dist·tan(fov/2)·k
  (k 0.16; o toque ≥48px). pins ×4 + R-063 + M-V1/V2/V3 VERMELHAS.

- **FASE UI A..J + 0.12-Y A..E/C-FIX/F1/F2 — FECHADAS (vc 106..124)**
  (RELATORIO-FASE-UI.md + RELATORIO-0.12-Y-*.md — os tokens, as barras,
  a hierarquia, o viewport, o inspector, o editor de código, as abas
  Áudio/UI, a tela de projetos; o PBR, o céu, o dia/noite, as
  partículas, o clima — pins e mutações em cada relatório).
- **Campanha 0.12-QoL (UI POLISH + NAVEGADOR + AUTO-SAVE) — FECHADA (A..D, vc 102–105)** (RELATORIO-0.12-QoL.md; pins ×13 + R-056/057/058).
- **Campanha 0.12-X (CÂMARA 3ª PESSOA) — FECHADA (3.9x, vc 101)** (camrig/camdrag/limit, o lookDelta a ZERAR; pins ×14 + R-055; RELATORIO-0.12-X-CAMRIG.md).
- **Campanha 0.12-U (V.ONI BLOCO A) — FECHADA (3.9a..c + FECHO, vc 98–100)** (as 7 features, 64 entradas; pins ×37 + R-052..54; RELATORIO-0.12-U-*.md).
- **0.12-E/D/C/B/A + 0.11-Y/CTX/W — FECHADAS (vc 76–97)**: o SDF 3D
  abortado (E), o D-4 LOGO vivo com D-1..D-3 DORMENTES, o layout C, a
  árvore de UI B, os bugs P0 A, os PNGs do Y, a CTX e a 0.11-W (o fecho
  BLOCO B só por ordem do dono) — cada história no seu RELATORIO-*.md.

## §2 O que está FEITO

> A história COMPLETA de cada campanha vive no seu RELATORIO-0.12-*.md
> (docs/) — este parágrafo é o ÍNDICE denso, não o arquivo.

- 0.6.x–0.9.5 — a fundação da engine (V.ONI core, device real, CI).
- 0.9.6 + 0.9.6.4–.20 — os grupos A..J da UI (densidade, alvos, glifos,
  teclado, layout, o pipeline de ícones).
- 0.10-M..0.11-W (vc 68–76) — o .gmesh v3, a hierarquia, os materiais
  glTF, a animação skinada, o cull+LOD, o instancing, o streaming.
- 0.11-Y (vc 77–81) + 0.11-CTX — a identidade visual completa e o
  contexto de trabalho (os pins ctx_state).
- 0.12-A..J (vc 82–120) — os bugs P0, a árvore/Inspector de UI, o
  layout, a identidade, o redesign 2.5D, a emergência, a câmara 3.ª
  pessoa, o QoL, o salto visual/asset (PBR, céu, dia/noite, partículas,
  clima/vento), a FASE UI A..J.
- 0.12-U (vc 98–100) — o View P universal, o spawn, os relógios
  every/after/when, o fecho pelo juiz do platformer.
- 0.12-V/Y-F2/Z2/W-1 (vc 123–138) — os 3 bugs do viewport (R-063), o
  CLIMA E O VENTO (R-064), o raster GLES real + fuzzing + goldens
  (R-070..R-074), a ARQUITETURA DO CÉU (o achado mediump→highp; R-076).
- ANIM-IMPORT F0..F4 (vc 158–162) — a auditoria confirmada (existe/
  parcial/não-existe com ficheiro:linha) + F1 o streaming com pele, o
  remap e o .gm no expand + F2 o FBX 7.x binário/ASCII + F3 a animação
  separada com retargeting por nome + F4 a UI de animação (mistura,
  máquina de estados, faixas de joint) + a REPARAÇÃO APK (as fontes FBX
  no CMake da app).
- 1.2.3 (vc 160) — a CI VERDE na ponta de script + as 10 correções
  auditadas (RELATORIO-1.2.3.md).

## §3 O que está PENDENTE (por ordem)

1. **A INTEGRAÇÃO 1.2.4 (vc 163) — EM CURSO**: o merge f4 entrou (CI
   verde); faltam: terreno (T1..T4), rendering (luz; o gatilho do
   workflow revertido no merge), os docs F0, a limpeza
   `tests/build-c33/*.o` (git rm --cached + .gitignore — o CI compila
   da fonte, provado) e o FECHO (RELATORIO-1.2.4.md com a matriz e o
   que testar no C33 + o pré-lançamento assinado com SHA256).
2. **Fecho 0.11-W (BLOCO B, só com CONTINUAR do dono)** — verificar R-048,
   RELATORIO-0.11-W-FECHO.md, atualizar README/BACKLOG/STATE.md; o pin
   C33 (§1) entra no §3 do fecho.
3. **3 métricas qualitativas da CTX** fecham no relatório da campanha
   SEGUINTE (tempo até à 1.ª ação útil, erros de contexto, cobertura do CODEMAP).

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
  ficam (a decisão 0.8.5 mantém-se); a lupa é SÓ «pesquisar»; o vazio
  usa o glifo da PRÓPRIA função (emptyStateIcon); os vazios têm SEMPRE
  uma ação real (nunca um convite que manda procurar o botão).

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

- **Perna 2 do 0.11-T-FIX** — adiada pelo dono (o dono sabe; retoma só
  por ordem dele).
- **Pin C33 da 0.11-W** — depende do dono (instalar APK vc 76, importar
  203 MB, R-017, PNG do HUD). Nada na fila depende disto para arrancar.
- **R-048 (streaming progressivo)** — a verificar no fecho da 0.11-W;
  se não existir entrada no REGRESSOES.md, é dívida declarada, não
  inventada.
- Corrida latente do corte paralelo sob TSAN (§4.1 do 0.11-T) — passo de
  diagnóstico continue-on-error no CI; a caça continua suspensa.

## §8 Onde ir buscar detalhe

- `docs/RELATORIO-1.2.3.md` — o relatório da 1.2.3 (a reparação CI
  com veredictos teste-vs-código, a tabela das 10, a auditoria «não quebrar»).
- `docs/INTEGRACAO-INVENTARIO.md` — o inventário da integração 1.2.4
  (as 26 branches, a matriz, os conflitos provados, as falhas herdadas).
- `docs/RELATORIO-ANIM-IMPORT-F2.md` / `-F3.md` / `-F4.md` e
  `docs/FBX_formato.md` — as fases F2..F4 e o subconjunto FBX real.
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
