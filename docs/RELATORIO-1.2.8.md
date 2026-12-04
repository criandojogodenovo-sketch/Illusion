# RELATORIO-1.2.8.md — O VENTO E OS PERFIS: o campo, os perfis de física e a corda

> Campanha 1.2.8 · 2026-12-04 · branch `main` (o bloco da FASE 1 do dono)
> **Identidade da build: versionCode 171 · versionName '1.2.8'**
> (app/build.gradle — o gate R-015 afere o par.)
> O pedido do dono: a FASE 1 (ADR-011) — «vento e perfis de física»: o
> WindTIC como CAMPO avaliável por `windAt(pos, t)` em CPU **e a mesma
> fórmula no shader** (as partículas usam o mesmo campo), os perfis de
> física por tipo (folha/árvore/corda/bola) escolhidos no Inspector com
> parâmetros próprios e defaults byte-compat, a CORDA (cadeia verlet com
> restrições de distância, render por linha, bate e balança) e o que fizer
> sentido à V.ONI (o `windForce`, com Docs e referência regenerada).
> Fase fechada: aguarda CONTINUAR do dono antes da FASE 2 (água + vegetação).

## §1 O que foi feito (código de produto)

**O CAMPO (`components/WindTIC.h`)** — o WindTIC ganha 4 campos
(`gustStrength`/`gustFreq`/`noiseScale`/`noiseSpeed`, defaults 0 = o
vento global de sempre, byte a byte) e a FONTE ÚNICA `windAt(w, pos, t)`:
`dir × (strength + rajada + ruído)` onde a rajada é
`gustStrength×(0.5+0.5·sin(2π·gustFreq·t + fase(pos)))` com a **fase por
lugar** (grelha de 2 u — a cena nunca oscila em uníssono) e o ruído é
value-noise 3D de **2 oitavas** (hash lowbias32 + trilinear dos 8 cantos,
normalizado /1.5) cujo domínio **viaja com o vento**
(`p = (pos − dir·t·noiseSpeed)/noiseScale` — os rajudos atravessam a cena
na direção dele; a leitura física do «amostrado em pos·(1/noiseScale)
com t·noiseSpeed» do ADR). O ruído perturba **±strength** (a brisa fraca
tem ruído fraco) e o módulo nunca é negativo (o clamp é guarda de pó de
float — a matemática JÁ garante mag ≥ 0 por construção, o pin afere o
TRILHO [0, 2·strength]). O `clampFields` ganha os tetos (gust ≤ 10,
gfreq ≤ 5 Hz, nscale ≤ 50 u, nspeed ≤ 10 u/s — documentados nas
constantes).

**A MESMA FÓRMULA NO SHADER (`render/ParticleShader.h`)** — o `uWind`
morre como uniform; o VS calcula o campo do VÉRTICE: os uniforms
`uWindDir` (o ÚLTIMO 3f do draw — o posto do uWind) + `uWindStrength` +
`uWindGust` (2f) + `uWindNoise` (2f) e as funções `windHashGL/
windCornerGL/windNoise1GL/windNoise2GL/windFieldGL` — a réplica LINHA A
LINHA do CPU (o MESMO hash lowbias32 com uint, os MESMOS cantos, a
MESMA ordem das multiplicações — o agrupamento `dir·(t·speed)` e
`·(1/scale)` é igual nas duas pontas para a paridade). O termo do VS:
`p += windFieldGL(p, uTime) * localTime` (a aproximação de Euler do
campo; o `uWind·lt` de sempre é o caso EXATO do campo constante). Sem
WindTIC: tudo zero → o campo devolve (0,0,0) — **a F1 byte a byte**; com
WindTIC sem rajada/ruído: `windFieldGL == dir·strength` EXATO (as mesmas
multiplicações da F2). A pura `fx::particlePosField` é o contrato do VS
(o padrão do `fx::particlePos`). O `ParticleRenderer` transporta o campo
inteiro nos Params (`windDir`/`windStrength`/`windGust[2]`/`windNoise[2]`)
e o main passa-o do 1.º WindTIC ATIVO (o MESMO critério da física).

**OS PERFIS (`components/BodyComp.h` + `physics/PhysicsSystem.cpp`)** —
o enum `WindProfile` {Nenhum, Folha, Arvore, Corda, Bola} + a TABELA PURA
`kWindProfiles` (área/arrasto/massa-escala/mola-freq/ζ/amplitude — uma
linha por perfil, aferrável por pins; a folha ζ=0.5 ABANA de verdade, a
árvore ζ=0.7 balança suave) + `BodyComp.windProfile` (default Nenhum =
o vento NUNCA afeta a física, byte a byte; serializado `windp` só quando
≠ Nenhum). A física aplica: (a) o RIGID com perfil DERIVA — o arrasto
`(windAt − v)·k·dt` com `k = drag·área/massa` e a área da BOLA calculada
de π·r² REAL (a frente dele, não a da tabela); a leitura ESTÁVEL do
«força = windAt × área × arrasto / massa» do ADR: com v→vento a força
morre — o corpo NUNCA ultrapassa o vento (sem o termo −v o vento
constante acelerava o corpo para sempre); (b) o STATIC folha/árvore
ABANA — a mola amortecida para o repouso (semi-implícita; a frequência
CLAMPA ao passo `ω·dt ≤ 0.45` — a defesa do ADR; o vento lê-se NO
REPOUSO, a âncora estável) e o pos do TIC segue o desvio (o colisor
acompanha o corpo inteiro — a honesta do ADR: NÃO é cada folha);
(c) o CHARACTER fica FORA (o input manda — documentado); (d) a CORDA
tem o perfil próprio (o contrato por SEGMENTO — a RopeComp lê a tabela
no tick). O `PlaySnapshot` repõe o estado do balanço no fim do Play (o
pos volta ao de editor E o offset pendurado morre — sem isto o restore
era partido pelo puxão do offset velho).

**A CORDA (`components/RopeComp.h` + o tick no `PhysicsSystem`)** — um
TIC com Transform + RopeComp é o PREGO no mundo (o 1.º ponto segue a
origem do TIC — a MESMA leitura da coluna de translação do impostor); a
cadeia de `segments+1` pontos (2..24 elos, teto da casa) evolui por
VERLET (`novo = p + (p−prev)·0.995 + a·dt²` com a gravidade + o vento
`windAt(p, t)·k` do perfil Corda), as RESTRIÇÕES DE DISTÂNCIA correm
**×24 passadas** (a convergência do Gauss-Seidel morre ~×0.45 por DOBRAR
as passadas — medido no pin: 4→0.0078, 8→0.0035; 24 fecha o elo a 1e-3) e
o **BATE**: push-out de cada ponto contra os colisores SÓLIDOS
(esfera/caixa-AABB-OBB com o conjugado do quat para o espaço local/cápsula
pelo ponto mais próximo do segmento) + o repouso no terreno heightfield
(o MESMO `terrainWorldHeight` dos corpos). O render é POR LINHA
(`render/RopeRender.{h,cpp}`): N−1 segmentos num ÚNICO draw call
`GL_LINES` com depth test (a corda vive NO MUNDO — é conteúdo de jogo,
não chrome), buffer dinâmico (≤ 48 vértices por corda), o shader mínimo
(uVP + cor), a exceção documentada ao GL da casa («nada de GL novo além
de linhas» — o MESMO documento do Gizmo) e a cor é o âmbar do Theme (sem
cor nova fora do Theme). O `glLineWidth(2)` é PEDIDO — o GLES só garante
1 (o driver clampa; documentado no ficheiro). A camada GL «ropes» entra
no `GLResourceManager` (a recriação do contexto tem dono — o mesmo
registo das partículas). O Inspector edita elos/comprimento/raio (a
edição mata o runtime — a corda re-nasce com os valores novos no tick
seguinte) e o «+» ganha o 16.º preset «Corda» (choice 16 →
`PresetKind::Rope` = 17 NO FIM do enum; o TIC nasce com o prego a y=2 —
a corda pende dele).

**A V.ONI (`windForce`)** — a FUNÇÃO `windForce(x?, y?, z?)` (o módulo
u/s do campo no ponto; sem argumentos = a posição do TIC dono do
script; sem WindTIC na cena: 0 — o silêncio, NÃO é erro) com o Docs da
entrada (o exemplo `allmoments { when(windForce() > 5.0) { } }`) e o
erro-que-ensina `wind_strength()/get_wind()`. O `Host::windForce` é o
virtual NO FIM da interface (a regra da casa), o `VoniVm` despacha
(a contagem 0..3 é do registo — o erro «escreve assim» é o de sempre),
o `VoniSystem` ganha `setWindClockFn` e o main liga-o ao
`g_physics.windTime` — **um vento só**: o script lê o MESMO relógio que
a física acumula por tick (o PhysicsSystem ganha o membro público
`windTime`), o MESMO WindTIC e a MESMA fórmula `windAt` das partículas
e dos corpos. A referência pública foi REGENERADA (o alvo `voni_refgen`:
`VONI_referencia.md` + `llms-full.txt` byte a byte — a sentinela R-013
afere a bijeção).

## §2 O que ficou ADIADO (com o motivo — nada escondido)

- **O `windForce` sem argumentos em EDITOR parado**: o relógio da física
  está a 0 fora do Play (o `g_physics.windTime` só avança em tick) — o
  script lê o campo FROZEN (determinístico, sem erro). A alternativa
  (o relógio do render `g_fxTime`) partiria o «um vento só». Declarado,
  não escondido.
- **A corda não “bate” em corpos que se movem** (só em SÓLIDOS Static +
  terreno): empurrar uma corda com uma bola Rigid exigiria um solver
  corda↔corpo — fora do escopo do ADR (a corda É o efeito do vento).
- **O valor `damping` do verlet é FIXO (0.995)** — não é editável nem
  serializado (uma constante da casa; o Inspector edita o que muda a
  FORMA: elos/comprimento/raio).
- **A espessura da linha no device não é medível por mim** — o
  `glLineWidth(2)` é um pedido; o GLES 3.0 só garante 1 px (o driver do
  C33 decide — a lista §8 tem o teste visual).

## §3 Os pins novos (21) — tests/test_vento128.cpp

O campo: `vento_o_zero_e_o_global_de_sempre` (igualdade EXATA com a
windVector em 240 instantes; a rajada sem brisa é só a rajada) ·
`vento_a_rajada_respeita_a_envolvente` (o módulo mora em
[strength, strength+gust] e VARRE o intervalo; a fase por lugar desfasa
dois pontos) · `vento_o_ruido_e_deterministico` (2 chamadas iguais ==
EXATO; o campo VARIA no espaço) · `vento_o_ruido_viaja_com_o_vento`
(windAt(p, t) == windAt(p+dir·Δt·speed, t+Δt) — e NÃO ao contrário) ·
`vento_o_modulo_nunca_e_negativo` (o sinal nunca inverte E o ruído não
foge ao TRILHO [0, 2·strength] — 4000 amostras) · `vento_o_clamp_dos_
tetos` · `vento_o_serializer_grava_so_nao_default` (defaults fora;
campos viajam; dump == dump(load(dump))) · `vento_o_glsl_replica_a_
formula` (o fonte SEM comentários tem o MESMO hash/cantos/drift/clamp e
o `p += windFieldGL(p, uTime) * localTime`; o uWind zombie morreu).
Os perfis: `vento_o_nenhum_e_byte_a_byte` (com WindTIC forte na cena, os
corpos Nenhum seguem a trajetória EXATA de uma cena sem vento — a
igualdade é `==`) · `vento_a_folha_abana_e_assenta` (inclina, troca o
sinal da velocidade ≥2×, assenta; o restore do Play repõe o pos e MATA
o estado do balanço) · `vento_a_bola_deriva_e_a_folha_voa` (a bola
deriva pouco em 1 s de queda — o π·r² com arrasto baixo; a folha voa; o
Nenhum fica a 0 EXATO) · `vento_o_serializer_windp_so_nao_default`.
A corda: `corda_o_prego_segue_o_tic` (o 1.º ponto é a origem do TIC;
  a corda nunca estica além do comprimento) · `corda_as_restricoes_
mantem_as_distancias` (todos os elos a segLen ± 1e-3 depois de 4 s; a
corda PENDE) · `corda_o_vento_empurra` (o fim com vento vs sem vento) ·
`corda_bate_no_colisor` (a caixa sob o prego: os pontos ficam POR CIMA
do topo, nunca dentro; não atravessam para o chão) · `corda_o_serializer_
so_nao_default` (defaults fora; valores viajam; o RUNTIME nunca viaja;
round-trip byte a byte) · `corda_o_render_por_linha` (1 draw call, 8
elos = 16 vértices, o glDrawArrays contado no stub, o TETO de 25 pontos
defende, o destroy limpa) · `corda_o_registo_e_o_id_20` (o Collider
CONTINUA 19; a corda é o 20 NO FIM; o create por nome funciona).
A V.ONI: `windforce_a_voni_le_a_forca_do_tic_dono` (o script lê o módulo
do campo INTEIRO — rajada + ruído — na posição do TIC dono, com o
relógio da física) · `windforce_o_ponto_e_o_silencio` (o `windForce(x,y,z)`
lê o ponto; sem WindTIC: 0 sem erro).

**MUTAÇÕES (coladas — a prova de que os pins apanham):**
- **M-Va** — a amplitude do ruído sem teto (`(n−0.5)·2·4.0f` em vez de
  `·2·windStrength`) → `vento_o_modulo_nunca_e_negativo FALHOU: o ruído
  fugiu ao trilho ±strength (o maior módulo foi 2.88375 — o teto é 0.2)`.
  (Nota honesta da caça: a 1.ª forma da mutação — remover o clamp
  `mag<0` — NÃO apanhava o pin: a fórmula garante mag ≥ 0 por
  construção (o ruído é limitado a ±strength) e o clamp é só guarda de
  pó de float. A mutação CERTA é partir o TETO da amplitude — e o pin
  foi REFORÇADO com o trilho [0, 2·strength] para a apanhar.)
- **M-Vb** — o domínio do ruído sem o deslize (`drift = 0`) →
  `vento_o_ruido_viaja_com_o_vento FALHOU: o ruído não desliza com o
  vento (1.49486 vs 2.17240)`.
- **M-Vc** — o serializer sem o «gust» (`if (false && …)`) →
  `vento_o_serializer_grava_so_nao_default FALHOU: o campo (rajada/
  ruído) NÃO viajou no .goni`.
As três foram REPOSTAS e os pins voltaram a VERDE.

**Pins antigos RECALIBRADOS (contratos de fonte documentados):**
`wind_uniform_passed` (0.12-Y-F2) + `regress_weather` (R-064) — o
contrato do VS mudou (o uWind morreu como uniform; agora é o
`uWindDir` ÚLTIMO 3f + o termo `windFieldGL`) · `wiring011_plus_menu_
3d_tem_audio` (o menu 3D tem 16 itens — a Corda) · `registry_registo_
find_factory`/`store_sem_dono_recusa_add` (o registry tem 21 — a corda
é o 20) · `glresources_ciclo` (10 camadas — a «ropes») · `wiring011_
preset_audio_estrutura` (`PresetKind::Count == 18`).

**A CAÇA (o bug apanhado pela suite completa):** o `kPresetMeta[
PresetKind::Count]` da bridge é um ARRAY POSICIONAL — o 18.º kind
(Rope) deixou o slot 18 com NULLs e o `catalogJson` CRASHAVA
(`basic_string: construction from null`) no `bridge_fila_so_executa_no_
frame_tick`. A entrada «Corda» foi acrescentada (a 18.ª) e o crash
morreu — a suite completa sem GONI_SKIP foi a rede que apanhou o que os
pins do bloco não viam.

## §4 A validação (evidências reais — sandbox g++ 14.2, 2 cores)

| Verificação | Resultado |
|---|---|
| `test_core` COMPLETO **sem GONI_SKIP** | ver §4.1 (a tabela final) |
| Os 21 pins da campanha | **TODOS VERDES** |
| Mutações M-Va/Vb/Vc | **VERMELHAS** (as mensagens coladas em §3) |
| `inspector_props` (R-078) | **VERDE — 105 campos** (+windp, +segs/len/r) |
| `voni_refgen` | regenerado; `VONI_referencia.md` == `llms-full.txt` (712 linhas) |
| Os gates restantes | ver §4.1 (a bateria de gates) |
| `apk_link_probe` | **LINK OK** (as fontes novas nas 3 listas: app goni_vv + test_core + GONI_CORE_SRCS do c33) |

### §4.1 A suite completa e os gates (a corrida final — SEM GONI_SKIP)

| O quê | Resultado |
|---|---|
| `test_core` COMPLETO sem GONI_SKIP (build limpa, 251 fontes) | **1446 OK · 1 falha AMBIENTAL** — a `sentinela_r039` (a fonte de 1754 MB → errno 28/ENOSPC; a MESMA da baseline 1.2.5/1.2.6/1.2.7, pré-existente; o CI com disco próprio corre-a VERDE) |
| A flake do `regress_streaming_paralelo` | **NÃO manifestou desta vez** (a corrida sem skip COMPLETOU; `fix_p1_streaming_ok` + o import 500 MB green na mesma corrida — o CI continua o árbitro) |
| Os gates locais | docs_lint (179) · docs_lint_state · inspector_props (R-078: **105**) · ui_vocab · glyph_source · hierarchy · scope_check (o diff INTEIRO dentro do ci/scope.txt — **zero caminhos novos**) · check_main.sh · jni_parity (12 natives) · dialog_lists · gmesh_docs · release_identity (R-015: **1.2.8/171**) · gizmo_camera (D20) · overlay ×2 · projects_ui — **TODOS VERDES** |
| glslangValidator | **NÃO VERIFICADO localmente** (não instalado na sandbox — o job do CI corre-o) |
| `apk_link_probe` | **LINK OK** — 134 fontes da lista do `goni_vv` LIGAM com `-Wl,--no-undefined` (o RopeRender entrou: a lição 1.2.7 aplicada) |
| `STATE.md` 299 · `CODEMAP.md` 399 | confirmados com `wc -l` antes do commit |

## §5 Limitações declaradas

- A paridade EXATA CPU↔GLSL do `sin`/ruído é do driver (a fórmula, o
  hash e a ORDEM das multiplicações são idênticos por construção e o pin
  aferra o fonte — mas o `sin` do GLES é o do fabricante). O raster do
  CI e o C33 são os juízes.
- O `glLineWidth(2)` não é garantido pelo GLES 3.0 (1 px é o piso da
  spec; o device decide).
- O ruído do VS corre POR VÉRTICE de partícula (o custo do value-noise
  de 2 oitavas: 16 hashes + 21 lerps por vértice — barato, mas NÃO
  medido no C33 por mim; a medição é do device).

## §6 Ficheiros mexidos

Produto: `components/WindTIC.h` (o campo + as puras) ·
`components/BodyComp.h` (os perfis + a tabela + o sway runtime) ·
`components/RopeComp.h` (NOVO) · `render/ParticleShader.h` (o GLSL do
campo + `fx::particlePosField`) · `render/ParticleRenderer.{h,cpp}` (os
uniforms do campo) · `render/RopeRender.{h,cpp}` (NOVO — o render por
linha) · `physics/PhysicsSystem.{h,cpp}` (o relógio windTime + o arrasto
do Rigid + o balanço do Static + o tick da corda) · `core/PlaySnapshot.h`
(o reset do balanço) · `core/SceneSerializer.cpp` (gust/gfreq/nscale/
nspeed + windp + o RopeComp) · `core/ComponentStore.{h,cpp}` (o pool
ropes + o registry id 20) · `core/Presets.{h,cpp}` (o kind Rope NO FIM) ·
`core/VoniSystem.{h,cpp}` (o setWindClockFn + a passagem ao host) ·
`voni/Voni.h` (o virtual NO FIM) · `voni/VoniEngineHost.{h,cpp}` (o
WindClockFn + a implementação) · `voni/VoniRegistry.cpp` (a entrada NO
FIM) · `voni/VoniVm.cpp` (o caso) · `editor-bridge/EditorBridge.cpp` (o
Inspector do perfil + da corda + a entrada do catálogo) ·
`ui/EditorUi.cpp` (o 16.º item do «+») · `platform/main.cpp` (o feed do
campo às partículas + o draw das cordas + a camada GL + o choice 16 + o
setWindClockFn) · `app/build.gradle` (vc 171/1.2.8) · o stub
`tests/stub/GLES3/gl3.h` (GL_LINES + glLineWidth).
Testes: `tests/test_vento128.cpp` (NOVO — 21 pins) · os 7 recalibrados
(listados em §3) · `tests/CMakeLists.txt` (o ficheiro novo + o
RopeRender nas duas listas).
Docs/meta: `STATE.md` · `CHANGELOG.md` · `CODEMAP.md` ·
`docs/adr/ADR-011-vento-perfis.md` (o Estado IMPLEMENTADO) ·
`IMPLEMENTATION_STATUS.md` · `ci/scope.txt` (os ficheiros novos com
justificação) · `scripts/check_inspector_props.py` (a tabela R-078) ·
`VONI_referencia.md` + `llms-full.txt` (regenerados) · este relatório.

## §7 O que testar no C33 (a lista do dono)

1. **O vento na cena**: criar um TIC «Wind» → no Inspector, força 4 +
   rajada 3 + freq 1 + escala do ruído 5 + velocidade 1.5 → em Play, um
   TIC «Emissor de partículas» ao lado: as partículas DERIVAM com
   rajadas que VARIAM no espaço (não o desvio reto de sempre) e os
   rajudos ATRAVESSAM o jorro na direção do vento.
2. **A folha abana**: um Static com perfil «folha» + o vento a 10 → em
   Play o corpo INCLINA com o vento e OSCILA (ζ=0.5 — abana e
   assenta); o «arvore» balança menos (a copa, não cada folha); o
   «nenhum» não se mexe NADA (byte a byte).
3. **A bola deriva**: um Rigid esfera com perfil «bola» → em queda, a
   bola DESVIA devagar com o vento; com perfil «folha» a MESMA esfera
   voa quase à velocidade do vento.
4. **A corda**: «+» → **Corda** (o 16.º item) → a corda pende do prego
   (a origem do TIC, a y=2); em Play com vento ela BALANÇA com o campo;
   empurrar o TIC no editor move o prego (em Play a corda segue ao
   balanço); um colisor caixa POR BAIXO faz a corda BATER e pousar na
   caixa; o Inspector edita elos (2..24)/comprimento/raio e a corda
   RE-NASCE com os valores no Play seguinte.
5. **O render**: a corda desenha-se como LINHA âmbar 3D com depth (os
   TICs tapam-na — é conteúdo do jogo; a espessura no device é do
   driver).
6. **O script lê o vento**: um script com
   `v++@+f=0.0 central main { on moment { f=windForce() } allmoments { } }`
   num TIC perto do emissor → o f (no Inspector do script) varia com a
   rajada; `windForce(10, 2, 3)` lê o ponto.
