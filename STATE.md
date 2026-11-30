# STATE.md — estado do projeto

Atualizado: 2026-11-30 · vc: 160 · ANIM-IMPORT F2 + A CURA DO CACHE STALE
(0.11-T-FIX Perna 3 — docs/RELATORIO-0.11-T-FIX-PERNA3-CACHE.md; o
madvise que mentia pelo cache morto MORREU — o pin
fix_p1_cache_stale_morre_no_munmap). Abaixo: a F2, a REPARAÇÃO CI e a
F1. Sem validação visual no C33 físico (RELATORIO-1.2.2.md §ANIM-IMPORT
F2).

> Este ficheiro é um ÍNDICE, não é a verdade — a verdade é o código.
> Em caso de divergência: investigar, reportar, corrigir o índice. Nunca inventar.
> Atualiza-se no MESMO commit que fecha a sub-fase (regra §6 abaixo).

## §0 A era ILLUSION — a ETAPA 0, a STAGE 1, a 1.1, a 1.2, a 1.2.1/1.2.2
e a ANIM-IMPORT F1 · REPARAÇÃO CI · F2 · CURA CACHE FECHADAS

- **A CURA DO CACHE STALE (0.11-T-FIX PERNA 3 — RELATORIO-0.11-T-FIX-
  PERNA3-CACHE.md)**: o `rangeIsFileBacked` guardava o intervalo
  «file-backed» num cache thread-local que SOBREVIVIA ao munmap — o
  malloc reciclava o buraco para heap e um dropRange seguinte acertava o
  REGISTO MORTO: madvise(MADV_DONTNEED) sobre anónimas, páginas INTEIRAS
  a zero (o wild-write que o TSAN não via — é o KERNEL a escrever; o
  CHECK do ASan com o runtime zeroado). A CURA: a GERAÇÃO
  (gMapGeneration sobe em cada unmapFile64 — o cache só responde com a
  geração IGUAL; um unmap QUALQUER mata TODOS os caches) + o span do
  madvise confinado às páginas inteiras do range. Red→green provado com
  o pin `fix_p1_cache_stale_morre_no_munmap` (a anónima NO buraco:
  FALSE + conteúdo intacto; antes: TRUE + ZEROADA). Os 6 pins da Perna 1
  verdes; o c33_virtual 1113/0 com o FileApi.o de tests/build-c33
  refeito. **As manifestações ≤4-workers desta sandbox (a cidade e a
  cena sintética do §4.1) MORRERAM** — o residual ≥7 workers forçados
  segue ABERTO (pré-existente na base 8ae3ebd; dados de pesos f32 em
  memória reciclada; sensível ao layout; a ablação do madvise não o
  mata — a caça continua documentada no §3 do relatório).

- **ANIM-IMPORT F2 (vc 160) — FBX 7.x BINÁRIO E ASCII
  (RELATORIO-ANIM-IMPORT-F2.md · docs/FBX_formato.md)**: o .fbx IMPORTA —
  o parser binário 7.1-7.7 + o ASCII 7.x + o decoder zlib/DEFLATE PURO
  (FbxInflate); a malha em leque, o material POR NOME, a PELE
  (Cluster/inverseBind, ≤4 influências) e os CLIPS (ktime exato; euler
  GRAUS→quat). A SAÍDA é um GltfModel — o MESMO downstream do glTF. Os
  avisos honestos contam (formatWarn). Pins ×9 + o wiring085 ('m').
  **NÃO VERIFICADO em ecrã real** (a screenshot do C33 é do dono).

- **REPARAÇÃO CI — a herança vermelha do merge 1.2.2 (vc 159; o §6 do
  RELATORIO-ANIM-IMPORT-F1.md)**: o CANCEL CEGO dos toques injectados
  (e9f8219) matava os hooks de TESTE do InputState — CURA: a limpeza SÓ
  na transição da rota (o c33_virtual 1113/0); camadas GL ao 9, a
  sentinela no padrão novo, o gate R-005 com o launchHubIo e o guarda do
  probePx18. A corrida §4.1 das manifestações ≤4 workers desta sandbox
  FECHOU com a cura do cache (acima); a de ≥7 workers forçados segue
  FORA (o passo TSAN caça-a).

- **ANIM-IMPORT F1 (vc 159) — GLB/glTF COMPLETO
  (RELATORIO-ANIM-IMPORT-F1.md)**: o BACKLOG 0.10-A FECHA — a PELE nos
  BLOCOS do streaming (o layout do writeGMesh; >65535 entra), o REMAP
  dos JOINTS_0 (`GltfSkin::origToJoint` — o bug latente CURADO), o .gm
  ATADO ao expand (a peça skinada), o modelo MISTO estático com aviso e
  os AVISOS honestos de morph/câmaras/luzes/jpeg (formatWarn). Pins ×5;
  o c33_virtual segue verde. **NÃO VERIFICADO em ecrã real**.

- **1.2.1 (vc 142) — A REPARAÇÃO DO OVERLAY NO C33 REAL
  (RELATORIO-1.2.1.md)**: o dono viu a 1.2.0 FALHAR no C33 (Inspector
  solto, viewport em fatia, faixas pretas). O AUDIT achou a CADEIA: a
  JANELA do Dialog com o tema POR DEFEITO (FLUTUANTE + o decor a
  CONSUMIR os insets que a raiz Compose aplicava DUAS vezes) + os
  DEFAULTS a medir cfg em vez do maxWidth do diálogo + o INVARIANTE da
  viewport inexistente. A CURA: o tema NÃO-flutuante translúcido +
  decorFitsSystemWindows(false) + insets UMA vez; o MODELO DE MEDIDA
  EditorMeasure (hier ~20%/160dp · insp ~24%/280dp · viewport
  NUNCA <50%); o OverlayDiagnostics.kt (a cadeia inteira no logcat
  ILLUSION/OVERLAY); o HUB em DUAS COLUNAS (scroll próprio; olho com a
  íris INTEIRA); o gate overlay_layout_check.py. **NÃO VERIFICADO em
  ecrã real** (as screenshots são do dono; §5). O R do tema é
  Illusion_EditorOverlay (o ponto vira UNDERSCORE — a lição do CI).

- **STAGE 1.2 (1.2.0, vc 141) — FECHADA (RELATORIO-1.2.0.md)**: (a) o
  REPAIR DO WORKSPACE LANDSCAPE com o MODELO DE MEDIDA AUTORITATIVO (o
  `viewportRect` com eco, pins ×3; insets UMA vez; larguras
  proporcionais; a TOOLBAR DO VIEWPORT flutuante) — os sintomas restantes
  no C33 eram da 1.2.1 (a janela FLUTUANTE e o double-inset); (b) O OLHO
  HIPER-REALISTA ANIMADO do hub (as 9 camadas + as 7 animações em
  FloatState — zero bitmap por frame); (c) O ÍCONE «ILS» (monograma
  safira→elétrico + monochrome; o over() uint8 curado).

- **STAGE 1.1 (1.1.0, vc 140) — FECHADA (RELATORIO-1.1.0.md)**: a PONTE
  1.1.0 (o CATÁLOGO publicado PELA ENGINE; a EDIÇÃO por componente com
  a lista branca e as MESMAS clamps do Inspector C++; undo/redo/dirty;
  o protocolo 1→2; O BUG DA CÂMARA da 1.0.0 curado; pins ×7) · a
  IDENTIDADE «buraco negro + olho» · o LAYOUT responsivo (§0 do
  RELATORIO-1.1.0.md pelo detalhe).

- **STAGE 1 (1.0.0, vc 139) — FECHADA (RELATORIO-1.0.0.md)**: a UI
  reconstruída em Kotlin + Compose (o hub + o overlay do editor pela
  PONTE cpp/editor-bridge/ — comandos assíncronos + snapshots ≤10 Hz;
  os toques pelo MESMO InputState; o editor C++ INTACTO como fallback)
  · a ASSINATURA: a D-6 FECHADA — keystore NOVA (RSA 4096, alias
  `illusion`) + os 4 secrets `VV_*` (docs/SIGNING.md; a identidade
  antiga 44f39bed… NÃO era recuperável) · pins ×13 · 12 gates VERDES
  (5 recalibrados ao Compose) · c33_virtual 1113/0.
- **ETAPA 0 — FECHADA (MIGRATION.md)**: o repo ativo é o `Illusion` (a origem `g.oni.vv` INTOCIDA, 5/5 ramos SHA-idênticos, fsck limpo) · a build VERDE no pin ubuntu-24.04 (o ubuntu-latest GCC 15.2 virava 2 testes FP — MIGRATION.md §3-a).

## §1 Onde estamos

- **Campanha 0.12-W-1 — FECHADA (vc 138): A ARQUITETURA DO CÉU E DO
  CLIMA** (RELATORIO-0.12-W-1-ARCHITECTURE.md): o céu POR DEFEITO · o
  AmbientEnvironment com o ALVO POR NOME · a grelha na janela GL exata ·
  a LUA/estrelas · **O ACHADO GPU P0**: int/uint MEDIUMP no FS —
  NUVENS/ESTRELAS NUNCA desenharam no GPU real (a cura `precision highp
  int` + goldens re-baselined) · o kSunDirDefault passa a fixo
  bit-a-bit. Pins ×10 + R-076 + o raster --w1 (13/0).

- **Campanha 0.12-Z2 — F0..F5 (vc 130..137) FECHADAS** (a história nos
  RELATORIO-0.12-Z2-*.md): F0 o raster_z2 (a engine contra o DRIVER GLES
  REAL, píxeis LIDOS, bisseção por passe); F1/F1-R o fuzzing 1500 ciclos
  + o ATLAS FANTASMA + a cena que sumia (R-070); F1-BIS os 9 achados do
  ciclo de vida (R-072); F2 o tom de chão + o «Repor câmara» (R-071);
  F3 o P0 do uLifetime + o piso em píxeis (R-073); F4 os 9 bugs 4.2 +
  a CAIXA NEGRA; F5 as GOLDEN IMAGES + R-074 + os 2 gates reparados.

- **Campanha 0.12-Y-F2 (O CLIMA E O VENTO) — FECHADA no código
  (vc 124; RELATORIO-0.12-Y-F2-WEATHER.md)**: o clima NÃO renderiza —
  CONFIGURA o ParticleEmitter do MESMO TIC. O WindTIC · o
  AmbientEnvironment (applyWeatherPreset na criação E no Inspector) · o
  VS com `+ (uWind * localTime)` · o FS do céu com uThunderFlash · os
  presets Wind/Rain/Snow/Storm · o .goni transporta. pins ×5 (test_
  012y_f2.cpp) + R-064 + M-Yg1/M-Yg2 ao vivo.

- **Campanha 0.12-V (OS 3 BUGS DO VIEWPORT 3D) — FECHADA no código
  (vc 123; o CI VERDE)** (a cláusula calma: SÓ viewport/gizmo/render do
  editor + testes; a história no RELATORIO-0.12-V-VIEWPORT.md).
  **V (vc 123)**: o DIAGNÓSTICO com ficheiro:linha antes de mexer e a
  cura: (1) o TELEPORTE do arrasto (o feedback escrevia world = TRS
  LOCAL); (2) o GIZMO ancorado no tr->pos local-as-world; (3) o TAMANHO
  variável (sem tan(fov/2)). A FONTE ÚNICA TransformSystem::composeWorld
  + worldToLocalPos + gizmoAnchor (o MESMO par no hit e no draw) + a
  fórmula do dono dist·tan(fov/2)·kScreenLen (k 0.16; o toque ≥48px).
  O importador/preset PROVADOS inocentes. pins ×4 (o caminho REAL com
  sondas de píxel) + R-063 + M-V1/V2/V3 VERMELHAS AO VIVO.

- **Campanha FASE UI (O REDESIGN VISUAL) — A..J FECHADAS (vc 111..120;
  A HISTÓRIA no RELATORIO-FASE-UI.md — A os tokens · B a barra 40 · C a
  hierarquia · D o viewport · E o inspector · F a barra fina · G as
  folhas · H o editor de código · I as abas Áudio/UI · J a tela de
  projetos).
- **Campanha 0.12-Y (O SALTO VISUAL E DE ASSETS) — A..E, o C-FIX, a F1
  e a F2 fechadas (vc 106..124)** (RELATORIO-0.12-Y-*.md — A o PAN · B
  o ÍCONE IA · C o PBR + WorldEnvironment · C-FIX o Inspector do WE ·
  D o CÉU PROCEDURAL · E o DIA/NOITE · F1 o PARTICLEEMITTER · F2 o
  CLIMA E O VENTO — cada uma com os pins e as mutações ao vivo).
- **Campanha 0.12-QoL (UI POLISH + NAVEGADOR + AUTO-SAVE) — FECHADA (A..D, vc 102–105)** (RELATORIO-0.12-QoL.md; pins ×13 + R-056/057/058).
- **Campanha 0.12-X (CÂMARA 3ª PESSOA) — FECHADA (3.9x, vc 101)** (camrig/camdrag/limit, o lookDelta a ZERAR; pins ×14 + R-055; RELATORIO-0.12-X-CAMRIG.md).
- **Campanha 0.12-U (V.ONI BLOCO A) — FECHADA (3.9a..c + FECHO, vc 98–100)** (as 7 features, 64 entradas; pins ×37 + R-052..54; RELATORIO-0.12-U-*.md).
- **Campanha 0.12-E (EMERGÊNCIA + REDESIGN 2.5D) — FECHADA (E-1..E-3, vc 95–97)** (o SDF 3D abortado; E-1 o desenho simples, E-2 a paleta no Theme.h — superada pela FASE UI A —, E-3 os efeitos 2.5D; no RELATORIO-0.12-E.md).
- **Campanha 0.12-D (identidade visual) — PARCIALMENTE ABORTADA (a 0.12-E)**: o D-4 (o LOGO) sobrevive; o D-1/D-2/D-3 DORMENTES; D-5..D-8 CANCELADOS (no RELATORIO-0.12-D.md).
- **Campanha 0.12-C (layout) — FECHADA (C-1..C-4, vc 87–90)**
  (RELATORIO-0.12-C.md).
- **Campanha 0.12-B (arquitetura da UI) — FECHADA (B-1..B-4, vc 83–86)**
  (a árvore de UI, o Inspector de UI, o canvas, as ações 2-tap; no RELATORIO-0.12-B.md).
- **Campanha 0.12-A (bugs P0) — FECHADA (vc 82)** (as rows LOD, o
  refreshCatalog, o tooltip e o veredito RAM; no RELATORIO-0.12-A.md).- **Campanha 0.11-Y (identidade visual) — FECHADA** (o fecho é o commit32a6785: os 13 PNGs + o pin y_fecho; a FASE 31 fica no replay).- **0.11-CTX — FECHADA** com CI verde (os detalhes no §2 e no relatório).- **0.11-W (Render Systems) com CI verde** — falta o PIN do dono no C33 real; o fecho (BLOCO B) só por ordem do dono.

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
- 0.12-U (vc 98–100) — o View P universal, as funções do registo, o
  spawn, os relógios every/after/when, o fecho pelo juiz do platformer.
- 0.12-V (vc 123) — os 3 bugs do viewport 3D (o teleporte, o gizmo
  ancorado, o tamanho constante — a fórmula do dono; R-063).
- 0.12-Y-F2 (vc 124) — o CLIMA E O VENTO (o WindTIC, o
  AmbientEnvironment, os presets, o .goni transporta; R-064).
- 0.12-Z2 F0..F5 (vc 130–137) — o raster GLES real, o fuzzing do
  contexto, a curva de poses, o uLifetime, os 9 bugs + a CAIXA NEGRA,
  as GOLDEN IMAGES (R-070..R-074).
- 0.12-W-1 (vc 138) — A ARQUITETURA DO CÉU E DO CLIMA (o céu por defeito,
  o AmbientEnvironment alvo-por-nome, o ACHADO GPU mediump→highp, o
  kSunDirDefault fixo; R-076).
- ANIM-IMPORT F0/F1 (vc 158/159) — a auditoria confirmada (existe/parcial/
  não-existe com ficheiro:linha) + o streaming com pele, o remap, o .gm no
  expand e os avisos honestos (RELATORIO-ANIM-IMPORT-F0-1.2.2.md /
  -F1.md).

## §3 O que está PENDENTE (por ordem)

1. **ANIM-IMPORT F2..F4 (a campanha confirmada pelo dono)** — F2: o FBX
   binário 7.x/ASCII (subset REAL documentado; limites no ficheiro de
   formato); F3: a animação SEPARADA aplicada ao esqueleto por nome +
   retarget básico; F4: blend/estados na UI Compose + faixas de joints
   editáveis (a 1.2.2 já tem a timeline TRS). Cada fase: UM commit, gates
   verdes, pins novos, a screenshot real do C33 antes de concluído.
2. **Fecho 0.11-W (BLOCO B, só com CONTINUAR do dono)** — verificar R-048,
   RELATORIO-0.11-W-FECHO.md, atualizar README/BACKLOG/STATE.md; o pin
   C33 (§1) entra no §3 do fecho.
2. **3 métricas qualitativas da CTX** fecham no relatório da campanha
   SEGUINTE (tempo até à 1.ª ação útil, erros de contexto, cobertura do CODEMAP).

## §4 Decisões fechadas (NÃO REABRIR)

- O culling estava CERTO: far 500 e ~31% dos blocos fora do frustum; bl
  5164/5178 explicado pela margem AABB ±4. Não é bug (§1.8 da 0.11-W).
- Instancing só para blocos de MESMA assinatura (mesh+material), teto
  64 instâncias por draw, toggle disponível, skin/LOD mismatch respeitado.
- Impostor: limiar exclusivo (0=OFF), billboard com a normal PARA a
  câmara, PNG RGBA com MASK discard, TIC skinado NUNCA tem impostor,
  pico de RAM = UM bloco (contrato R-041), impostor falhado não existe.
- Streaming: orçamento por frame no import; open do .gmesh = tabela
  (192 B + índices), dados só por bloco a materializar.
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
- Commit que fecha sub-fase com código TEM de incluir STATE.md (o gate
  docs-lint valida; ver §6).
- A árvore vai INTEIRA no commit (a lição da reparação: um git add -A
  numa árvore parcial EMPURRA as deleções — conferir o diffstat antes
  do push; 614 deleções = um repo partido).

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

- `CODEMAP.md` — onde vive o quê + receitas de extensão (o ler código).
- `ARCHITECTURE.md` — o mapa dos módulos (o porquê das camadas).
- `docs/REGRESSOES.md` — sentinelas R-NNN (consulta, não leitura inteira).
- `BACKLOG.md` — rastreador de campanhas (na RAIZ do repo).
- `docs/RELATORIO-0.12-QoL.md` — o relatório da 0.12-QoL (o A no §1 —
  a limpeza visual; o B no §2 — o navegador compacto; as mutações
  coladas, as recalibrações com nota; os C/D entram nos §3/§4).
- `docs/RELATORIO-0.12-X-CAMRIG.md` — o relatório da 0.12-X (a câmara
  de terceira pessoa: as convenções fechadas, o hook lookDelta, o
  TIMING do input, as mutações coladas no §5).
- `docs/RELATORIO-0.12-X-ABERTURA.md` — a abertura da 0.12-X (as 3
  verificações §0.2 + as 5 perguntas com ficheiro:linha).
- `docs/RELATORIO-0.12-E.md` — o relatório da 0.12-E (a EMERGÊNCIA: o
  E-1 no §1 — o aborto do SDF 3D, os pins reformados, as recalibrações;
  as FASE 2/3 do redesign 2.5D fecham nos §2/§3).
- `docs/RELATORIO-0.12-D.md` — o relatório da 0.12-D (a D-1 no §1 — o
  shader SDF, o toggle, os pins, as mutações, os achados do rebind e da
  corrida dos jobs; D-1..D-3 DORMENTES desde a 0.12-E — a história).
- `docs/RELATORIO-0.12-C.md` — o relatório da 0.12-C (a C-1 no §1, a C-2
  no §2, a C-3 no §3, a C-4 no §4 — o picker, os vazios, os achados do
  gesto/claim/drawer, a REPARAÇÃO da árvore, as mutações coladas).
- `docs/RELATORIO-0.12-B.md` — o relatório da 0.12-B (a B-1 no §1..13,
  a B-2 no §14+, a B-3 no §20+, a B-4 no §25+ — as ações de cena, o
  R-051 e o fecho da campanha).
- `docs/RELATORIO-0.12-A.md` + `docs/RELATORIO-0.12-A-INVEST-RAM.md` —
  a 0.12-A (os 4 bugs P0 com ficheiro:linha, os pins ×11, as 6 mutações
  coladas; a investigação RAM vs GPU com o veredito CACHE THRASH).
- `tests/bench_ram_curve.cpp` + o alvo `bench_ram` (tests/CMakeLists,
  option GONI_BENCH_RAM OFF) — a curva 50k…12,3M do A-4 no hospedeiro.
- `scripts/y0_gen_icons.py` — o gerador dos PNGs do launcher a partir
  da fonte do dono (o threshold de luminância documentado lá dentro).
- `docs/arquivo/` — os relatórios das campanhas FECHADAS (71, git mv;
  o RELATORIO-0.9.6.md NÃO está lá — é a âncora do gate release-identity
  R-015; a 0.11-T-FIX também não — Perna 2 adiada, a campanha não fechou).
- `docs/TEMPLATE_PROMPT.md` — a pirâmide de leitura dos prompts.
- `VONI_referencia.md` — a referência V.ONI gerada (fonte: VoniRegistry).
- `ci/scope.txt` — os caminhos que uma campanha pode tocar.

## §9 As 4 perguntas antes de qualquer trabalho

1. §1 confirma que posso avançar? (campanha/sub-fase em curso = a minha?)
2. §4 cobre o que vou tocar? (nenhuma decisão fechada reabrindo?)
3. §7 diz que estou desbloqueado? (nenhum bloqueio no meu caminho?)
4. O prompt alinha com §3? (a tarefa é mesmo a pendente da ordem?)

Se qualquer resposta for não: PÁRA e reporta ao dono.
