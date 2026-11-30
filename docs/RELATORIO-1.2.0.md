# RELATORIO-1.2.0.md — a STAGE 1.2: o repair do workspace + o olho animado + o ILS

**versionCode 141 · versionName 1.2.0 · artifact `goni-vv-1.2.0-release-signed`**

> O briefing da Stage 1.2: (A) o repair P1 da regressão de landscape do
> editor; (B/C) o olho hiper-realista ENORME animado do hub; (D) o hub
> em vidro; (E) o ícone ILS; (F) preservação da engine e da assinatura;
> (G) os testes honestos; (H) a entrega classificada. Este relatório é
> a prova de cada parte — com ficheiro:linha, números e as LIMITAÇÕES
> declaradas (a regra da casa: nada de promessa sem medição).

## §1 O AUDIT ANTES DE MEXER (a causa raiz com ficheiro:linha)

O dono viu a 1.1.0 com «os painéis a tapar o viewport» no C33
(1600×720 px @ densidade 2.0 = 800×360dp em landscape). O audit do
código REAL (não o documentado) achou QUATRO causas raiz:

1. **A engine desenhava o 3D no rect LEGADO do editor C++** —
   `main.cpp:7762` (a 1.1.0): `composeOn → safe::panelsRect(w, h, in,
   0)` = o content-rect MENOS a barra de 40dp MENOS a tab de 32dp do
   editor C++ **que já não existem na UI Compose**. O
   `glViewport`+scissor do pass 3D recortava um rect de 800dp de
   largura mostrado num buraco de ~216dp: a cena RECORTADA atrás dos
   painéis, o aspect do ecrã inteiro num buraco estreito, e uma faixa
   preta de 10dp (a engine parava 32dp acima do fundo; a status bar da
   UI tem 22dp).
2. **As larguras FIXAS dos painéis** — `EditorOverlay.kt:88-90` (a
   1.1.0): hierarquia 264dp + inspector 300dp + 2×10dp de pegas = 584dp
   de um ecrã de 800dp (73%); o baixo clampeado a 150..430dp ABSOLUTOS
   num ecrã de 360dp — a 430dp o Column OVERFLOWAVA e a status bar saía
   do ecrã (o «content clipped»).
3. **A toolbar scrollable com os toggles FORA do ecrã** — a 1.1.0
   mandava ~24 botões de 40dp (~960dp) numa `horizontalScroll`: no C33
   os TOGGLES DOS PAINÉIS e as abas do baixo viviam no FIM do scroll (o
   «hierarchy hidden» e o «bottom panel inaccessible» do dono).
4. **Os toques em coordenadas da JANELA do diálogo** — o overlay vive
   num `Dialog` flutuante que NÃO nasce em (0,0) do ecrã; o
   `positionInWindow()` da 1.1.0 mandava coords do DIÁLOGO à engine que
   espera coords da SUPERFÍCIE — o gizmo e o tap-pick deslocados pela
   origem (o «object selection impaired»).

## §2 O MODELO DE MEDIDA AUTORITÁTIVO (a cura da Parte A)

**A UI Compose é quem sabe onde está o buraco — e PUBLICA-O à engine:**

- O comando bridge **`viewportRect`** (EditorBridge.cpp: o parse com a
  sanidade finito/≥1px; o clamp PURO `clampViewportToContent` contra o
  content da engine com o piso de 8px) + **o ECO no snapshot**
  (`"viewport":{ok,x,y,w,h}` — a UI CONFIRMA que a engine aceitou). O
  protocolo SEGUE 2: o campo é ADITIVO (o decode 1.1.0 ignora-o sem
  mentir; uma bridge 1.1.0 mantém o fallback `panelsRect` — a
  coexistência, nunca a rutura).
- O `main.cpp` consome: `composeOn → viewRect = clamp(rect publicado)`;
  o aspect da câmara, o `glViewport`/scissor, o gizmo, o orbit e o
  tap-pick SEGUEM todos pela fonte única `viewRect` de sempre.
- **Pins ×3 NOVOS** (`tests/test_editor_bridge.cpp`):
  `bridge_viewport_rect_comando_e_eco` (o eco exato + o re-install
  limpa) · `bridge_viewport_rect_recusa_lixo` (w=0 → ok:false) ·
  `bridge_viewport_rect_clamp_puro` (o sangramento, o fora-do-content,
  o micro-rect, o content impossível).

**O ESPAÇO DE TRABALHO RECONSTRUÍDO** (`EditorOverlay.kt` refeito):

- **OS INSETS UMA VEZ SÓ**: `windowInsetsPadding(WindowInsets.safeDrawing)`
  na raiz (a 1.1.0 aplicava `statusBars` na toolbar e NADA no fundo — o
  conjunto de baixo nascia por baixo da navigation bar); os drawers do
  estreito herdam o MESMO frame.
- **AS LARGURAS PROPORCIONAIS**: a hierarquia nasce a 21% do ecrã
  (piso 180/teto 340dp), o inspector a 26% (210..380dp), o baixo nasce
  a 150dp com o TETO de 55% da altura do corpo — a status bar NUNCA sai
  do ecrã; as pegas clampeiam contra os tetos do ecrã REAL.
- **A TOOLBAR com a SUA REGIÃO**: a superfície `toolbarBg` PRÓPRIA +
  o divisor de 1dp (a 1.1.0 fundia a barra com o inspector na mesma
  cor); os TOGGLES DOS PAINÉIS vêm CEDO (logo a seguir à marca); o
  bloco da marca com 260dp no largo (era 196dp a truncar o título).
- **A TOOLBAR DO VIEWPORT** (NOVA, `ViewportToolbar` — o molde é o
  vpchrome do editor C++): o play/pause/stop, os gizmos, o snap com o
  valor e o repor câmara flutuam na borda de CIMA do buraco; a barra de
  topo fica LIMPA e CABE num ecrã de 700dp sem scroll.
- **O CABEÇALHO PRÓPRIO no conjunto de baixo**: Assets | Consola |
  Animação + o fechar DENTRO da região (o caminho curto que faltava).
- **OS CABEÇALHOS DE PAINEL FORTES**: a barra de acento safira de 3dp +
  o título em CAIXA textPrimary sobre panelAlt (Inspector/Hierarquia/
  Assets/Animação — o contraste do título que o dono pediu).
- **OS TOQUES EM COORDS DO ECRÃ**: `getLocationInWindow` +
  `getLocationOnScreen` por evento (o mapeamento da origem do diálogo);
  o `ViewportGeometry` faz o dedup + o REPUBLISH quando o eco diz que a
  bridge acordou DEPOIS do layout (o 1.º comando nunca se perde).
- **O ESTREITO**: o inspector nasce FECHADO (a 1.1.0 abria os DOIS e o
  drawer da hierarquia ficava escondido) + o SCRIM que fecha ao toque
  fora.

## §3 O OLHO ANIMADO (as Partes B/C — o asset e o runtime)

**O GERADOR** (`scripts/illusion_eye_hub_gen.py` — as 9 camadas assadas
em PNG; o runtime SÓ transforma): a ÍRIS com a anatomia REAL (os DOIS
planos musculares CRUZADOS — o esfíncter radial + o dilatador fino; os
FEÇOS em lâmina com os VALES escuros; O COLARETE zigzag; os criptos; o
grain; o ANEL LÍMBICO nítido) · a PUPILA-horizonte com o ANEL DE FÓTONS
em lâmina (o perfil radial PROVADO: anel lum 0.312 → fosso 0.062 = 5×)
· AS CORRENTES ELÉTRICAS em 3 profundidades (os braços com
largura/intensidade VARIÁVEIS por braço + os SEGMENTOS PARTIDOS + os
filetes finos com o swirl diferente + os RELÂMPAGOS jagged + as
faíscas) que ATRAVESSAM o limbo e SAEM para o ecrã · OS REFLEXOS de 3
atos (a CHAVE dura + o AMBIENTE largo + o CONTRALUZ quente + o arco da
cúpula — FIXOS: são do ambiente, não rodam) · A PÁLPEBRA com a penumbra
LARGA + a sombra projetada translúcida · O FUNDO com a ÓRBITA amendoada
(a cavidade + a carúncula subsuperficial + as linhas molhadas) + o ANEL
DIAGONAL QUENTE com a borda definida (PRESERVADO da identidade 1.1.0) +
a vinheta dura.

**A CRÍTICA DE DIREÇÃO DE ARTE (a cultura da casa, agora por VLM):** 3
rondas — a 1.ª RECUSADA («flat royal-blue disc, uniform noise, one
brush one pass, no limbal ring, the eye floats»), a 2.ª RECUSADA (a
pálpebra dura: «reads as clipped mask»), a 3.ª **ACCEPT** («near-hero
quality, palette discipline excellent, no hard blockers for shipping»).
O preview vive em `docs/olho-hub-1.2.0-preview.png`. O BUG do alpha
clampado (o `rn` a 1.0 fazia o feather valer 0.68 em todo o exterior —
a íris quadrada translúcida) foi achado e curado com o raio NÃO-clampado.

**O RUNTIME** (`vv/goni/hub/EyeBackground.kt` — as 7 animações do
briefing): (A) a rotação da íris a 0.40°/s (uma volta em 15 min) +
(B) as 3 correntes em sentidos opostos a velocidades próprias +
(C) a pulsação da pupila ±3% em dois harmónicos + (D) O PISCAR
ocasional IRREGULAR (3.5–7s; 110/40/160ms; o DUPLO em 12%) +
(E) o PARALAXE pelo dedo (observado NO PASSE INITIAL sem consumir — os
botões do hub seguem a funcionar) e pelo GIROSCÓPIO quando o dedo está
quieto (os 4 fatores de profundidade: fundo 5px, olho 16px, reflexos
+6px, partículas 24px) + (F) as 36 partículas PRÉ-ALOCADAS +
(G) o bloom COZIDO nos assets (zero blur runtime). **A performance**: o
loop ÚNICO `withFrameNanos` escreve SÓ em FloatState que os
`graphicsLayer` e o Canvas leem NA FASE DE DESENHO (a UI não recompõe
por frame); ZERO alocação por frame; o loop PARA no ON_PAUSE; o MODO DE
MOVIMENTO REDUZIDO (persistido nas Definições) desenha um ÚNICO asset
estático com zero loop/sensores.

## §4 O HUB EM VIDRO (a Parte D)

O olho é o FUNDO em ecrã inteiro (o quadrado das camadas cobre 1.15× a
dimensão maior — a íris CORTA nas bordas, a escala que o dono pediu) e
a UI vive POR CIMA: o wordmark ILLUSION 30sp espaçado + a tagline; as
ações/pesquisa/recentes nos PAINÉIS DE VIDRO (o degrau de alpha
`glass` 0.72 + a borda fina `glassBorder` — o contraste NUNCA vem de
blur caro por frame); a HIERARQUIA dos botões (o Criar MANDA em cheio;
o Importar/Definições em contorno); a ENTRADA ESCALONADA (fade+slide
com delays 0/90/150/220ms) e o pressScale de 2% ligado AO
interactionSource do botão (o MESMO source do ripple). A peça estática
central (`illusion_identity_512`) SAI do ecrã principal — o eco 256
fica no estado vazio. O toggle «Animação reduzida» vive nas Definições.

## §5 O ÍCONE «ILS» (a Parte E)

O `scripts/ils_icon_gen.py`: o MONOGRAMA ILS (as três letras em peso
PESADO — o stroke alarga o DejaVu Bold; «readable at 48dp» é a LEI) com
o gradiente safira→elétrico, o BISEL superior aceso e a LÂMINA DO
HORIZONTE azul→ciano sob as letras (o disco de acreção visto de lado —
a referência subtil). As saídas: o foreground adaptativo (zona segura
66dp, as 5 densidades), o MONOCROMÁTICO (os themed icons Android 13+ —
a tag `<monochrome>` no anydpi-v26), o LEGACY 48..192 (quadrado +
redondo) e o fundo #05060A. O package ID NÃO muda. **5 rondas de
crítica VLM**: a 1.ª REWORK («muddy gold a 48px, fringing») → a lâmina
perde o quente + o gradiente das letras sobe + o resize PREMULTIPLICADO
→ a CAUSA RAIZ ACHADA COM PROVA NUMÉRICA: o `over()` multiplicava UINT8
como 0..1 (255×255 estourava em dourado/verde — o bug que 3 rondas
viram) → CURADO → **ACCEPT** com a verificação numérica colada: 2808 px
azuis nas letras · **0 px dourado · 0 px verde**. Os pins do ícone
(test_fase_y0_icone + icon_ia_mipmaps) RECALIBRADOS COM NOTA à janela
do ILS (o sólido [51..55]% do canvas · o claro [36..41]% do lado · o
conjunto exato de 4 · o fundo #05060A) — a INTENÇÃO segue: os assets
cumprem o contrato da direção, sem edição à mão.

## §6 A PRESERVAÇÃO (a Parte F — o tripé)

O núcleo C++ INTOCADO na estrutura (core/render/assets/physics/
components/voni/platform): as únicas mudanças nativas são o comando
`viewportRect` + o eco na bridge e as 6 linhas do `main.cpp` que
consomem o rect (com o fallback `panelsRect` de sempre). O editor C++
clássico segue INTACTO como fallback (o botão «UI clássica» desliga o
overlay e devolve os painéis C++). O protocolo segue 2 (aditivo). A
ASSINATURA não muda: os 4 secrets `VV_*` de sempre, a keystore
`illusion` (docs/SIGNING.md) — nenhum secret em logs/commits. Os
formatos `.goni`/`.gmesh` intocados. Os gates TODOS preservados (os
recalibrados — projects_ui, theme_hex com o pacote hub/, os pins do
ícone — documentam a MESMA INTENÇÃO na linha da casa).

## §7 OS TESTES (a Parte G — o que FOI medido e o que NÃO)

**VERIFICADO LOCALMENTE (a suíte inteira no g++ do sandbox):**
- `test_core` completo: **0 falhas** (GONI_SKIP=os 2 pesados
  pré-existentes da sandbox: regress_streaming_paralelo, sentinela_r039
  — a norma da casa; no CI correm os dois).
- `c33_virtual_replay`: **PASS** (a UI C++ intacta, byte a byte).
- `check_main.sh` + `link_parity.sh` (125 TUs): **VERDE**.
- Os gates: scope (todos os caminhos no ci/scope.txt) · docs-lint ·
  STATE.md (a regra §6: cada commit de código viajou COM o STATE) ·
  ui-vocab · theme-hex (agora com o hub/) · glyph-source · projects_ui
  (recalibrado) · hierarchy · gizmo-medidas · jni_parity ·
  release-identity (o tripé 1.2.0/141/este relatório).
- As rondas de crítica VLM com PROVAS numéricas: o olho (3 rondas até
  ACCEPT; o perfil radial 5×) e o ícone (5 rondas até ACCEPT; 0 px de
  lixo cromático) — os previews em docs/.

**NÃO verificado (a limitação declarada — o briefing manda dizê-lo):**
- **O sandbox NÃO tem Android SDK/emulador/dispositivo físico**: o
  Compose NÃO foi executado em ecrã nenhum. A compilação Kotlin é
  aferida pelo job `build-release` do CI (o assembleRelease completa);
  o LAYOUT foi verificado por revisão de código + os gates estruturais,
  NÃO por screenshot. As screenshots do briefing (hub portrait/
  landscape, editor portrait/landscape, ícone no launcher) ficam a
  DEVER ao dono no device — os PNGs de preview dos assets são a prova
  disponível da direção de arte.
- **A PERFORMANCE da animação (fps) NÃO foi medida** — o briefing manda
  não prometer 60 FPS sem medição: o design cumpre o ORÇAMENTO (zero
  bitmap/frame, zero alocação/frame, o loop para no ON_PAUSE, o modo
  reduzido) mas o NÚMERO no C33 real fica para o dono medir.
- O portrait do editor NÃO é atingível por desenho (o manifest trava
  `sensorLandscape` em ambas as activities — a decisão da casa): o
  caminho ESTREITO (<700dp) com drawers foi exercitado por código, não
  por rotação real.

## §8 OS FICHEIROS

- `app/src/main/cpp/editor-bridge/EditorBridge.{h,cpp}` — o comando
  `viewportRect` + o eco + o clamp puro.
- `app/src/main/cpp/platform/main.cpp` — o consumo do rect (6 linhas +
  o comentário da causa raiz).
- `tests/test_editor_bridge.cpp` — os pins ×3 novos; os pins do ícone
  recalibrados em `tests/test_fase_y0_icone.cpp` + `tests/test_012y.cpp`.
- `app/src/main/java/vv/goni/editor/` — o `EditorOverlay` refeito (o
  modelo de medida + os insets uma vez + as larguras proporcionais), o
  `EditorTopBar` refeito (a região + a ordem) + o `ViewportToolbar`
  NOVO, os cabeçalhos fortes nos 4 painéis, o `EditorClient` com o eco,
  o `IllusionTheme` com os tokens novos (toolbarBg/scrim/glass).
- `app/src/main/java/vv/goni/hub/EyeBackground.kt` — NOVO (as 7
  animações + o HubMotion).
- `app/src/main/java/vv/goni/ProjectManagerActivity.kt` — o hub em vidro.
- `scripts/illusion_eye_hub_gen.py` · `scripts/ils_icon_gen.py` — NOVOS.
- `app/src/main/res/drawable-nodpi/hub_eye_*.png` (9) · os mipmaps do
  ILS (foreground/monochrome/legacy nas 5 densidades) · os XML do
  adaptativo com o `<monochrome>` · o manifesto documenta o ícone.
- `scripts/projects_ui_check.py` · `scripts/theme_hex_check.py` — as
  recalibrações com a MESMA INTENÇÃO.
- `STATE.md` (§0/§2 ao estilo denso) · `CODEMAP.md` · `CHANGELOG.md` ·
  `app/build.gradle` (vc 141 / 1.2.0) · este relatório.

## §9 O VEREDICTO DO CI (o run 46192205235 — VERDE inteiro)

O push 7c15a7e correu o `release.yml` completo (2026-11-28):

- **Testes do core (Linux)**: VERDE — a suíte completa (os pins ×3 novos
  da bridge + os pins do ícone recalibrados) + TODOS os gates
  (scope/docs-lint/STATE/ui-vocab/theme-hex/glyph/projects-ui/
  hierarchy/gizmo-medidas/jni-parity/ProjectsFormat/ReloadGate).
- **C33 virtual**: VERDE — o replay da sessão real (a UI C++ INTACTA).
- **APK release arm64 (assinado via secrets)**: VERDE — o
  `goni-vv-1.2.0-release-signed` (a keystore `illusion`, os 4 secrets
  `VV_*` de sempre — a identidade NÃO mudou).
- **verify-entry-symbols**: VERDE — o apksigner com o certificado
  `CN=ILLUSION, OU=ILLUSION, O=criandojogodenovo-sketch, L=Luanda,
  ST=Luanda, C=AO` (o MESMO da §1 do SIGNING.md) · o gate
  release-identity: `versionName 1.2.0 · versionCode 141 · artifact
  goni-vv-1.2.0-release-signed · RELATORIO-1.2.0.md declara o par`.

**A prova local do artefacto** (o APK descarregado do run): o
`assets/build_info.txt` embebido diz `version=1.2.0 · versionCode=141 ·
git=7c15a7eb…`; as CAMADAS DO OLHO estão NO APK pelas dimensões (9 PNGs
1024² = bg/íris/pupila/correntes×3/reflexos/composto + 1 PNG 1024×512 =
a pálpebra; o resource shrinker renomeia — as dimensões confirmam, o
mesmo método da 1.1.0); os ÍCONES do ILS estão lá (3 PNGs 432² + as
densidades 48..324 — o foreground, o MONOCROMÁTICO e o fundo do
legacy); o `libgoni_vv.so` arm64 embutido.

A Release `v1.2.0-illusion` publicada com o APK assinado anexado.

## §10 A ENTREGA CLASSIFICADA (a Parte H)

**IMPLEMENTED** (o código existe e compila no CI):
o modelo de medida autoritativo (o comando+eco+clamp+consumo) · o
espaço de trabalho reconstruído (insets uma vez, larguras
proporcionais, as regiões próprias, a toolbar do viewport, os
cabeçalhos fortes, o estreito com o scrim) · o mapeamento de toques em
coords do ecrã · as 9 camadas do olho + as 7 animações A..G com o modo
reduzido · o hub em vidro com a hierarquia e as transições · o ícone
ILS completo (adaptativo+monocromático+legacy).

**VERIFIED** (medição/efeito provado): os pins ×3 da bridge (a suíte
0 falhas) · o c33_virtual replay (a UI C++ intacta) · o perfil radial
do anel de fótons (5×) · as cores do ícone (0 px de lixo) · as rondas
de crítica VLM (olho ACCEPT, ícone ACCEPT) · os gates TODOS verdes · o
veredicto do CI (o §9).

**PARTIALLY IMPLEMENTED** (existe com limitação declarada): a
verificação VISUAL do editor/hub (compila+gates+revisão, SEM execução —
o sandbox não tem SDK; as screenshots ficam ao dono) · a medição de
fps da animação (o orçamento é cumprido por desenho, o número fica ao
device).

**NOT IMPLEMENTED**: nada do escopo da Stage 1.2.

**BLOCKED**: nada (as limitações do §7 são de AMBIENTE, não bloqueios
de código; o portrait do editor é a decisão `sensorLandscape` da casa).
