# RELATORIO-1.2.9.md — A ÁGUA SIMPLES E A VEGETAÇÃO: a onda, a flutuação e o plantio

> Campanha 1.2.9 · 2026-12-05 · branch `wip/fase2-1.2.9` (a FASE 2 do dono)
> **Identidade da build: versionCode 172 · versionName '1.2.9'**
> (app/build.gradle — o gate R-015 afere o par.)
> O pedido do dono: a FASE 2 (ADR-006) — «água simples + vegetação»: o
> TIC Água no nível SIMPLES (box achatado com material BLEND dentro do
> passe existente, ondas no vertex shader no padrão uWind×t, Fresnel de
> 2 termos com céu e sol do SkyRenderer, alpha por distância/profundidade,
> cor/transparência/altura de onda no Inspector, defaults byte-compat,
> serializado só se não-default), a flutuação de corpos Rigid com a
> MESMA fórmula de onda em CPU (física e visual nunca divergem) com
> teste host, o custo medido com o bench e DrawStats, os níveis
> normal/realista só como proposta no ADR, e a vegetação (capim,
> arbusto, árvore) com os perfis folha/árvore e o campo de vento, com
> instancing e teto de contagem por área, plantação por Inspector.
> Fase fechada: aguarda CONTINUAR do dono.

## §1 O que foi feito (código de produto)

**O TIC ÁGUA (`components/WaterComp.h` + `render/WaterRender.{h,cpp}` +
`render/WaterShader.h`)** — o componente `AguaComp` (registry id 21, NO
FIM — a corda é o 20) com `waveHeight`/`alpha`/`color[3]`/`active`
(defaults 0.10/0.55/{0.10,0.30,0.45}/on; serializados "wave"/"alpha"/
"cor"/"active" SÓ quando ≠ default — o .goni antigo fica byte a byte
porque o componente nem existia lá; o round-trip dump==dump(load(dump))
é o pin). A «box achatada» da auditoria: a pegada do TIC é a TRANSLAÇÃO
(centro da superfície) + |scale.x|/|scale.z| (as meias-larguras) — a
água é SEMPRE horizontal no nível SIMPLES (a rotação ignora-se,
documentado; um plano inclinado é do NORMAL). O RENDER é uma grelha
GL_TRIANGLES com TESSELAÇÃO adaptativa à meia-largura (8..64 segmentos
— ~2 amostras por meio-comprimento da onda principal; a água default
8×8 u paga 8×8 = 128 triângulos; o teto 64×64 = 24.576 índices) num
ÚNICO draw call com BLEND src-alpha + depth test ON / depth write OFF
+ cull OFF (a água vê-se por baixo) — DENTRO do passe da geometria,
DEPOIS dos blends, SEM render target extra (a decisão do ADR; os TICs
de água ordenam LONGE→PERTO entre si — a NORMA do passe sem
exceções). A LIÇÃO P0 aplicada desde o 1.º dia: `precision highp int;`
no FS (o GE8320 nunca desenhou int/uint em MEDIUMP).

**AS ONDAS — A FONTE ÚNICA (`agua::waveHeightAt` em
`components/WaterComp.h`)**: 2 senos cuja fase VIAJA na direção da
onda (`fase = k·(d·p) − ω·t`; d1 = o vento projetado no plano XZ — o
padrão uWind×t, sem vento cai no +x; d2 = a perpendicular — o mar
não anda todo na mesma linha); as constantes da casa (λ 3.0/1.7 u,
ω 1.6/2.7 rad/s) vivem UMA vez no WaterComp.h e o VS replica-as LINHA
A LINHA (`waveHeightGL` em `render/WaterShader.h` — o padrão windAt/
GLSL da 1.2.8; o pin afere as expressões sem comentários em ambas as
pontas; a paridade exata do sin é do driver, declarada). A NORMAL sai
da DERIVADA analítica das 2 senos (a auditoria §2: «normais por
derivada»). `waveHeight` 0 = o espelho morto EXATO (h == 0.0
verificado em 128 instantes — o pin).

**O FRESNEL DE 2 TERMOS (`render/WaterShader.h`)**: o peso é o SCHLICK
(F0 = 0.02 da água real); o TERMO DO CÉU é o gradiente horizonte→zénite
do RAIO REFLETIDO (lê a MESMA `gradeNow` do frame que o SkyRenderer
pinta — uHorizon/uZenith viajam no draw) e o TERMO DO SOL é o
especular na direção do sol do ciclo (uSunCol/uSunDir — a MESMA
leitura do drawTics); o ALPHA fecha por DISTÂNCIA ao longo de
kAlphaFar = 20 u (a «profundidade falsa» honesta da auditoria — o
depth real não existe na infra de hoje). ZERO render targets (o
reflexo BARATO do ADR — o RT é do REALISTA).

**A FLUTUAÇÃO (`physics/PhysicsSystem.cpp` — o passo 2 do Rigid)**:
para cada corpo Rigid dentro da PEGADA XZ da água (a MESMA leitura do
render), `profundidade = agua::surfaceAt(...) − centro` e o EMPUXO =
gravidade × kEmpuxo(2.5) × submersão(clamp 0..1, pela ALTURA do corpo)
+ damping vertical kAguaDampV(3.0/s) + arrasto horizontal
kAguaDragH(1.5/s) — as CONSTANTES são ESTIMATIVAS a calibrar no C33
com o bench, como manda a auditoria §4.3 (nada de números inventados
como medição). A SUPERFÍCIE lida no tick é a MESMA fórmula do VS (a
auditoria §4: física e visual NUNCA divergem — o pin da BANDA prova-o
vivo: o corpo SEGUE a onda, uma flutuação morta na origem fixa
falha-o). O RELÓGIO é o `windTime` da física — UM SÓ: a onda do VS, a
flutuação e o `aguaAltura()` da V.ONI leem o MESMO relógio (fora do
Play a água fica congelada — o MESMO contrato declarado do windForce
na 1.2.8). FORA da pegada: trajetória EXATA de uma cena sem água (o
pin (B)).

**A VEGETAÇÃO (`components/VegetationComp.h` +
`render/VegetationRender.{h,cpp}` + `render/VegetationShader.h`)** — o
componente `VegetationComp` (registry id 22, NO FIM) com
`kind`(capim/arbusto/arvore)/`radius`/`density`/`seed`/`active`
(defaults capim/3.0 u/2.0 por u²/1/on; serializados
"tipo"/"raio"/"dens"/"seed"/"active" SÓ quando ≠ default). O PLANTIO é
PURO e DETERMINÍSTICO pela semente (o hash lowbias32 da casa; ~2
hashes + 1 sqrt por planta): `veg::vegPlant` semeia o disco do raio
com distribuição UNIFORME (o r = √u da estatística — o pin afere que
não empilha no centro), a contagem é `density × π·r²` CLAMPADA ao TETO
`veg::kMaxInstances = 512` por TIC (a spec do dono: «teto de contagem
por área»; 512 quads = 2048 vértices, o MESMO tamanho do buffer de
seeds das partículas) e a ALTURA vem do 1.º terreno ATIVO
(`terrainWorldHeight` — o MESMO heightfield dos corpos) ou da origem
Y do TIC. O plantio corre POR FRAME no draw (≤ 512 hashes — barato) —
a escultura do terreno acompanha SEM estado pendurado. O RENDER é 1
draw call INSTANCIADO por TIC (`glDrawArraysInstanced` TRIANGLE_STRIP
com o atributo divisor 1 — o MESMO molde das partículas), o quad é
BILBOARD VERTICAL (encara a câmara SEM tombar: o right = cross(up do
mundo, para o olho)) e o FS desenha a FORMA PROCEDURAL por tipo com
DISCARD (capim = 3 lâminas; arbusto = o blob; árvore = o tronco +
a copa — SEM asset novo, a decisão do ADR): o MASK desenha no PASSE
OPAQUE com depth write ON — o caminho barato do GE8320, sem ordenação
de transparência.

**O VENTO NA VEGETAÇÃO (os PERFIS da 1.2.8)**: o VS embute a réplica
`windFieldGL` (o MESMO GLSL do VS das partículas — copiado AQUI para
não tocar no shader delas; o pin afere que as expressões são IGUAIS)
e dobra o TOPO da planta pelo CAMPO na raiz (a leitura estável do
sway do PhysicsSystem) × a AMPLITUDE do PERFIL da tabela
`kWindProfiles` (capim/arbusto → Folha — abana ζ=0.5; árvore →
Árvore — a copa pende, suave) × o PESO da altura (`topness`: 0 na
raiz — a raiz FICA plantada, a honesta do ADR-011: NÃO é cada folha).

**A V.ONI (`aguaAltura`)** — a FUNÇÃO `aguaAltura(x?, z?)` (a
SUPERFÍCIE no ponto: a origem Y do 1.º TIC de água ativo + a MESMA
onda do render; sem argumentos = a posição do TIC dono do script;
sem água na cena: 0 — o silêncio, NÃO é erro, o MESMO contrato do
windForce) com o Docs da entrada e o erro-que-ensina
`water_height()/get_water()`. O `Host::aguaAltura` é o virtual NO FIM
da interface (a regra da casa), o `VoniVm` despacha (a contagem 0..2
é do registo) e o relógio é o `windClock_` do `windForce` — um vento
só, uma água só. A referência pública foi REGENERADA (o alvo
`voni_refgen`: `VONI_referencia.md` == `llms-full.txt` com 721 linhas
— +9 da entrada nova; a sentinela R-013 afere a bijeção).

**OS PRESETS NO «+»**: o 17.º «Agua» e o 18.º «Vegetacao» (os kinds
18/19 NO FIM do `PresetKind`; o menu 3D passa a 18 itens — as escolhas
antigas INALTERADAS; a entrada do `kPresetMeta` da bridge com o
rótulo acentuado «Água»/«Vegetação» — a lição do crash da 1.2.8
aplicada: o array POSICIONAL cresceu JUNTO). O preset Água nasce com
a mancha 8×8 u (scale 4); o Inspector da bridge edita cor (com o chip
hex)/transparência/altura de onda/ativa na água e
tipo/raio/densidade/semente/ativa na vegetação (o R-078 passa a 114
campos).

## §2 O que ficou ADIADO (com o motivo — nada escondido)

- **O PINCEL de vegetação no terreno** — ADIADO (a pedido explícito:
  «se couber com baixo risco»): a máquina do TerrainSculpt
  (ferramenta + undo próprio + toolbar) é uma campanha própria; o
  pincel reutiliza o raycast mas acrescenta estado de ferramenta,
  edições por stroke e undo — risco M numa fase que já traz a água
  inteira. A plantação por Inspector entrega o ciclo. Registado no
  ADR-006 e no BACKLOG.
- **Os níveis NORMAL/REALISTA da água** — SÓ PROPOSTA no ADR-006
  (pedido explícito: «só proposta no ADR, sem implementar»): o NORMAL
  (Gerstner 3-4 + normal map animado + espuma por crista) e o
  REALISTA (RT meia-res reflexo/refracção + depth real) estão
  desenhados lá com as dependências e a obrigação de MEDIÇÃO no C33
  antes de fundir.
- **A LIGAÇÃO à QUALIDADE** — o PONTO DOCUMENTADO no ADR-006 (a
  auditoria §5 é a verdade: NÃO há controlo global de qualidade — a
  SettingsPage diz «Qualidade · em breve»; o texPerfil é de TEXTURAS):
  as ÚNICAS portas são `veg::vegCount` (densidade) e
  `WaterRender::segmentsOf` (tesselação) — um interruptor global liga
  ali quando o dono o criar (a decisão da auditoria §5 fica com ele).
- **A água/vegetação fora do Play fica CONGELADA** — o relógio é o da
  FÍSICA (um só: a flutuação e o VS leem o mesmo instante — nunca
  divergem); o editor mostra a pose do último tick (o MESMO contrato
  declarado do windForce na 1.2.8 e da corda).
- **A vegetação NÃO colide** (os quads são visuais) e a árvore é o
  quad procedural, NÃO a malha .gmesh com LOD+impostor (a infra
  existe; falta a arte/asset — a proposta continua no ADR-006).

## §3 Os pins novos (18) — tests/test_agua_veg129.cpp

A água: `agua_a_formula_e_pura_e_deterministica` (mesma entrada ==
mesmo valor EXATO; varia no espaço e no tempo; waveHeight 0 == 0.0
EXATO em 128 instantes — o espelho morto; a surfaceAt = origem+onda) ·
`agua_a_onda_viaja_na_direcao_do_vento` (a crista da componente
principal AVANÇA a exatamente ω/k u/s na direção do vento — o padrão
uWind×t) · `agua_o_teto_da_amplitude` (|h| ≤ waveHeight em 4000
amostras) · `agua_o_serializer_grava_so_nao_default` (defaults FORA;
campos viajam; round-trip byte a byte) · `agua_o_glsl_replica_a_
formula` (as MESMAS constantes λ/ω/k nas DUAS pontas; a fórmula
wave·0.5·(sin+sin); o Schlick F0=0.02; o TERMO do céu (mix horizonte/
zénite do raio refletido) e o TERMO do sol (pow 96); o alpha por
distância a kAlphaFar=20; o `precision highp int;` — a LIÇÃO P0) ·
`agua_a_flutuacao_e_a_mesma_formula` (o corpo DENTRO da pegada
assenta à superfície da MESMA fórmula e SEGUE a onda — a BANDA do
embalo do corpo ≈ a banda da superfície NO corpo; o FORA cai como sem
água, EXATO) · `agua_o_render_da_agua` (1 draw GL_ELEMENTS; a
tesselação default 8×8 = 384 índices; o teto 64×64 = 24.576; o blend
contado no stub; a água degenerada não desenha; o destroy limpa) ·
`agua_veg_o_registo_e_os_ids` (registry 23; água 21, vegetação 22 NO
FIM; o create por nome funciona).
A vegetação: `veg_o_plantio_e_deterministico` (a MESMA semente == o
MESMO plantio EXATO; semente diferente == diferente; TODAS dentro do
disco; ~75% fora do círculo R/2 — a UNIFORME, sem empilhar no centro;
o callback da altura chega às plantas) · `veg_o_teto_de_contagem_
por_area` (density×π·r²; o teto 512 corta o absurdo 99×99; a
densidade 0 == 0) · `veg_os_perfis_por_tipo` (capim/arbusto→Folha,
árvore→Árvore; a amplitude vem da TABELA; a árvore é visivelmente
mais alta) · `veg_o_serializer_so_nao_default` (o tipo por NOME
canónico; defaults FORA; round-trip byte a byte) · `veg_o_render_
instanciado` (1 draw INSTANCIADO contado no stub; 4×100 vértices; o
teto defende 9999→512; o count 0 não desenha; o destroy limpa) ·
`veg_o_glsl_replica_o_campo` (o MESMO hash lowbias32 e o domínio que
VIAJA do windFieldGL das partículas; o abano `wind × uSway ×
topness` com a raiz plantada; o billboard vertical; o discard do
MASK; o `precision highp int;`).
A V.ONI: `aguaaltura_a_voni_le_a_superficie` (sem argumentos = a
posição do TIC dono; `aguaAltura(3.0, 4.0)` = o ponto; o valor ==
agua::surfaceAt com o relógio do host) · `aguaaltura_o_silencio`
(sem água: 0, NÃO é erro).
Os presets/defesa: `agua_veg_os_presets_do_menu` (Agua=18,
Vegetacao=19, Count=20; o preset cria Transform+comp certos; a
mancha 8×8) · `agua_veg_o_clamp_e_a_defesa` (NaN/inf → default; os
tetos cortam; o tipo lixo cai no capim).

**MUTAÇÕES (coladas — a prova de que os pins apanham):**
- **M-Aa** — o teto da amplitude sem o ×0.5 (`waveHeight·(sin+sin)`
  em vez de `·0.5·`) → `agua_o_teto_da_amplitude FALHOU: a onda fugiu
  ao teto (o maior foi 0.498068, o teto é 0.250)`.
- **M-Ab** — a flutuação lê a superfície SEM a onda (`surf =
  wa.originY`) → `agua_a_flutuacao_e_a_mesma_formula FALHOU: o corpo
  não segue a onda (a banda do corpo 0.0659 vs a da superfície
  0.1882 — o embalo devia casar)`. (Nota honesta da caça: a 1.ª
  forma do pin — só o desvio médio/máximo — NÃO apanhava a mutação: a
  média da onda é ~0 e o corpo morto ficava DENTRO do desvio; o pin
  foi REFORÇADO com a BANDA do embalo para a apanhar.)
- **M-Ac** — o serializer sem o "wave" (`if (false && …)`) →
  `agua_o_serializer_grava_so_nao_default FALHOU: os valores da água
  não viajaram inteiros`.
- **M-Va** — o teto do plantio removido (o clamp do vegCount devolve
  n) → `veg_o_teto_de_contagem_por_area FALHOU: o teto de 512 não
  cortou (saíram 25133)`.
- **M-Vb** — o abano do VS morto (`p += vec3(0.0)` sem o
  windFieldGL) → `veg_o_glsl_replica_o_campo FALHOU: o abano não
  segue o perfil (o uSway da tabela) com a raiz plantada`.
As cinco foram REPOSTAS e os pins voltaram a VERDE.

**Pins antigos RECALIBRADOS (contratos de fonte documentados):**
`wiring011_preset_audio_estrutura` (o PresetKind::Count é 20 — a
Água/Vegetação) · `wiring011_plus_menu_3d_tem_audio` (o menu 3D tem
18 itens) · `registry_registo_find_factory`/`store_sem_dono_recusa_
add` (o registry tem 23) · `glresources_ciclo` (12 camadas — a
«agua» e a «vegetacao») · `regress_pbr_worldenv` (o R-060: os IDs
0..17 intactos + Count 20 — a Água/Vegetação NO FIM).

## §4 A validação (evidências reais — sandbox g++ 14.2, 2 cores)

| Verificação | Resultado |
|---|---|
| `test_core` COMPLETO **sem GONI_SKIP** | **1464 testes · 1463 OK · 1 falha AMBIENTAL** — a `sentinela_r039` (a fonte de 1754 MB → errno 28/ENOSPC; a MESMA da baseline 1.2.5/1.2.6/1.2.7/1.2.8, pré-existente; o CI com disco próprio corre-a VERDE) |
| A flake do `regress_streaming_paralelo` | a flake CONHECIDA da baseline (a 1.2.8: «não manifestou desta vez; o CI continua o árbitro»): manifestou em 3 corridas completas NO FIM da fila (crash sinal 11 sob a carga do sandbox de 2 cores) e correu VERDE isolada ×3 e na corrida completa verde de meio da sessão; a evidência final: a suite inteira SEM ela (1463 OK + a ambiental) + ela isolada VERDE — o CI é o árbitro |
| Os 18 pins da campanha | **TODOS VERDES** |
| Mutações M-Aa/Ab/Ac/Va/Vb | **VERMELHAS** (as mensagens coladas em §3) |
| `c33_virtual` (o replay do dispositivo virtual) | **1128 checks, 0 falhas** — HARNESS VERDE |
| `inspector_props` (R-078) | **VERDE — 114 campos** (+cor/alpha/wave/active da água +tipo/raio/densidade/semente/active da vegetação) |
| `voni_refgen` | regenerado; `VONI_referencia.md` == `llms-full.txt` (721 linhas; +9 da `aguaAltura`) |
| Os gates locais | docs_lint (179) · docs_lint_state · ui_vocab · glyph_source · hierarchy · theme_hex · dialog_lists · gmesh_docs · projects_ui · overlay ×2 · reload_concurrency · gizmo_camera (D20) — **TODOS VERDES** |
| `check_main.sh` | **VERDE** (a sintaxe dos TUs device-only) |
| `link_parity.sh` (a sonda do APK) | **LINK OK — 134 TUs** da app ligam no hospedeiro com `-Wl,--no-undefined` (os renderers novos entraram — a lição 1.2.7 aplicada) |
| `jni_parity` (12 natives) | **VERDE** |
| glslangValidator | **NÃO VERIFICADO localmente** (não instalado na sandbox — o job do CI corre-o) |
| `release_identity` (R-015) | **1.2.9/172** VERDE |
| `STATE.md`/`CODEMAP.md` | confirmados com `wc -l` ANTES do commit (≤300/≤400) |

### §4.1 O CUSTO MEDIDO (o bench no HOSPEDEIRO + os DrawStats — a honestidade da casa)

| O quê | O número | Onde foi medido |
|---|---|---|
| `agua::waveHeightAt` (a fórmula da física) | **12.4 ns/leitura** (80.6 M leituras/s) | hospedeiro g++ -O2 (scripts/bench_agua_veg_host.cpp — 2M leituras) |
| `veg::vegPlant` (o plantio por frame) | **3.8 µs/frame com 503 plantas** (7.6 ns/planta) | hospedeiro g++ -O2 (2000 frames) |
| O tick da física COM água | **+1.84 µs/tick com 40 Rigid a flutuar** (6.86 → 8.69 µs) | hospedeiro g++ -O2 (12k ticks) |
| O draw da água (DrawStats, stub) | **1 draw call · 384 índices** (default 8×8 u, tesselação 8) · o TETO 64×64 = 24.576 índices | o stub contado no pin `agua_o_render_da_agua` |
| O draw da vegetação (DrawStats, stub) | **1 draw instanciado · 4×N vértices** (512 plantas = 2048 vértices) | o stub contado no pin `veg_o_render_instanciado` |
| O frame do C33 com água+vegetação | **NÃO MEDIDO por mim** — o bench R-017 das FPS é do DEVICE | a lista §7 manda medir no C33 |

## §5 Limitações declaradas

- A paridade EXATA CPU↔GLSL do `sin` é do driver (a fórmula, as
  constantes e a ORDEM das contas são idênticas por construção e o
  pin aferra o fonte — mas o `sin` do GLES é o do fabricante; o raster
  do CI e o C33 são os juízes).
- As CONSTANTES da flutuação (kEmpuxo 2.5 · kDampV 3.0/s · kDragH
  1.5/s) são ESTIMATIVAS documentadas — a calibração fina é no C33
  com o bench (a auditoria manda; o host provou o COMPORTAMENTO:
  assenta, segue a onda, não afunda).
- O custo de GPU no GE8320 (o blend da água por pixel, o discard da
  vegetação por pixel) NÃO é medido por mim — os DrawStats dão os
  números por draw (384/24576 índices; 2048 vértices) e a lista §7
  manda o dono ver o FPS no device.
- O `aguaAltura` fora do Play lê o relógio congelado (determinístico,
  sem erro — o mesmo contrato declarado do windForce na 1.2.8).

## §6 Ficheiros mexidos

Produto: `components/WaterComp.h` (NOVO — o componente + as puras
água::) · `components/VegetationComp.h` (NOVO — o componente + as
puras veg::) · `render/WaterShader.h` (NOVO — o GLSL da réplica + o
Fresnel de 2 termos) · `render/WaterRender.{h,cpp}` (NOVO — a grelha
BLEND) · `render/VegetationShader.h` (NOVO — o GLSL do billboard + o
vento) · `render/VegetationRender.{h,cpp}` (NOVO — o draw instanciado)
· `physics/PhysicsSystem.cpp` (a flutuação no passo do Rigid) ·
`core/ComponentStore.{h,cpp}` (os pools + os registry ids 21/22 NO
FIM) · `core/Presets.{h,cpp}` (os kinds 18/19 NO FIM) ·
`core/SceneSerializer.cpp` (o dump/load só não-default) ·
`editor-bridge/EditorBridge.cpp` (o Inspector dos DOIS + o
kPresetMeta + o kCompMeta + o vegKindProp) · `ui/EditorUi.cpp` (o menu
3D com 18 itens) · `platform/main.cpp` (os passes no drawTics — a
vegetação no opaco, a água depois dos blends; as camadas GL «agua» e
«vegetacao»; o windTicNow subiu ao topo da geometria; as choices 17/18
do «+») · `voni/Voni.h` (o virtual NO FIM) ·
`voni/VoniEngineHost.{h,cpp}` (a leitura da água) ·
`voni/VoniRegistry.cpp` (a entrada NO FIM) · `voni/VoniVm.cpp` (o
despacho 0..2) · `app/build.gradle` (vc 172/1.2.9).
Testes: `tests/test_agua_veg129.cpp` (NOVO — 18 pins) · os 5
recalibrados (listados em §3) · `tests/CMakeLists.txt` (o ficheiro
novo + os renderers nas duas listas) ·
`app/src/main/cpp/CMakeLists.txt` (os renderers novos — a regra dos
DOIS CMakeLists).
Docs/meta: `STATE.md` · `CHANGELOG.md` · `CODEMAP.md` ·
`docs/adr/ADR-006-ambiente-agua-vegetacao.md` (o Estado + as
propostas NORMAL/REALISTA + o ponto de qualidade) ·
`IMPLEMENTATION_STATUS.md` · `scripts/check_inspector_props.py` (a
tabela R-078 com os DOIS) · `scripts/bench_agua_veg_host.cpp` (NOVO —
a medição de CPU do hospedeiro) · `VONI_referencia.md` +
`llms-full.txt` (regenerados) · este relatório.
O KOTLIN NÃO MUDOU: o catálogo é a fonte única (a UI Compose publica
os campos novos pela bridge — o InspectorPanel já renderiza arrays de
cor e choices; zero risco de símbolos novos).

## §7 O que testar no C33 (a lista do dono — um passo, um resultado esperado)

1. **O TIC Água**: «+» → **Água** (o 17.º item) → a mancha azul
   translúcida 8×8 u nasce na origem; no Inspector, a COR com o chip,
   a TRANSPARÊNCIA e a ALTURA DE ONDA editam AO VIVO (a onda 0.10 é
   calma; 0.4 é mar) — RESULTADO ESPERADO: a água muda de cor e
   ondulação no próximo frame de Play (no editor fica congelada — o
   relógio é o da física).
2. **As ondas com o vento**: criar um TIC «Vento global» com força 4
   e direção +x → em Play, AS CRISTAS VIAJAM na direção do vento (o
   padrão uWind×t) e RODOPIAM a direção do vento no Inspector → as
   ondas RODOPIAM com ela.
3. **O Fresnel**: olhar a água de lado (rasante) → o REFLEXO DO CÉU
   (o gradiente horizonte/zénite) DOMINA e a água fica quase espelho;
   olhar de cima → vê-se a COR de dentro (o azul 0.10/0.30/0.45); com
   o sol da tarde NO REFLEXO → o BRILHO especular alonga-se na
   direção do sol (o 2.º termo). A água LONGE fecha mais opaca (o
   alpha por distância).
4. **A flutuação**: um «Corpo rígido» (esfera) sobre a água → em Play
   a bola CAI, AFUNDA e volta à tona, ASSENTA a ~40% mergulhada e
   SOBE E DESCE com a onda (não afunda, não voa). Fora da mancha →
   cai até ao chão como sempre.
5. **A ordem das transparências**: um TIC com material BLEND (uma
   esfera vidro) ATRÁS da água → o blend vê-se ATRAVÉS da água (a
   água entra no passe sem partir a ordem).
6. **O TIC Vegetação**: «+» → **Vegetação** (o 18.º) → o CAPIM nasce
   no disco de raio 3 em volta da origem; o TIPO muda para «Árvore» →
   as plantas viram troncos com copa ALTOS; a SEMENTE muda → o padRÃO
   de posições MUDA (o mesmíssimo tipo); a DENSIDADE sobe → o campo
   engrossa ATÉ AO TETO (512 — acima não cresce mais).
7. **O vento na vegetação**: com o vento a 4-6 → em Play o capim
   ABANA para o lado do vento (o perfil folha, ζ=0.5 — abana e
   assenta), as árvores BALANÇAM SUAVE (só a copa — o perfil árvore),
   as RAÍZES FICAM (o tronco não desliza). SEM vento → tudo parado.
8. **A vegetação no terreno**: criar um TIC «Terreno», esculpir uma
   colina e pôr a vegetação ao pé → as plantas NASCEM PELA ENCOSTA
   (a altura vem do heightfield — roda a câmara: nenhuma flutua no
   ar nem enterra).
9. **O script lê a água**: um script com
   `v++@+h=0.0 central main { on moment { h=aguaAltura() } allmoments { } }`
   num TIC à beira da água → o h (no Inspector do script) SOBE E
   DESCE com a onda; `aguaAltura(2.0, 3.0)` lê o ponto.
10. **O custo (o bench do dono)**: com a água 8×8 e um campo de
    capim 512 no ecrã, ver o FPS no HUD e o relatório do bench — o
    esperado da contagem: +1 draw por água (384 índices no default) e
    +1 draw por campo de vegetação (2048 vértices no teto); O NÚMERO
    DE FPS É O JUIZ (os meus números são de CPU no hospedeiro — §4.1).
