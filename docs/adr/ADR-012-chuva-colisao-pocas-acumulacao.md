# ADR-012 — A chuva que ATERRA: colisão por emissor, poças e acumulação

- **Estado:** PROPOSTA (SÓ O DESENHO — zero linhas de produto; a
  implementação arranca com o CONTINUAR do dono, a regra §5 do STATE.md)
- **Data:** 2026-12-06 · **Fontes:** os prints do C33 1.2.9 («a chuva não
  colide, não faz poças»); o clima da 0.12-Y-F2 (o `AmbientEnvironment`
  que CONFIGURA o `ParticleEmitter` do MESMO TIC — `applyWeatherPreset`);
  a água da 1.2.9 (ADR-006 — a FONTE ÚNICA `waveHeightAt`); o terreno
  fase/terreno T1..T4 (a grelha global, o splat de pesos da T3, o
  heightfield de repouso na física); o vento da 1.2.8 (ADR-011 — o molde
  de «um contrato puro + perfis de dados»)

## Contexto

O `Rain` de hoje é um TIC `Transform + AmbientEnvironment +
ParticleEmitter`: o clima escolhe o perfil (`kWeatherRain`), a intensidade
dimensiona a contagem (`kRainCount × intensity`) e o `applyWeatherPreset`
escreve os campos do emissor (gravidade −12, queda −18 u/s, lifetime 1,2 s,
raio `kRainRadius`, a cor azulada que esvaece). O que NÃO existe:

- **A colisão**: a gota morre pelo LIFETIME (−18 u/s × 1,2 s ≈ cai 21
  unidades e DESAPARECE a meio do ar — o print do dono);
- **As poças**: nada acumula; o chão fica igual depois de uma hora de
  chuva;
- **A acumulação**: a neve (`kWeatherSnow`) também não assenta.

As PEÇAS que JÁ existem e esta proposta SÓ LIGA: a pergunta «qual é a
altura do chão em (x,z)?» tem FONTE ÚNICA (`TerrainComp::heightAtLocal`
— a bilinear da grelha, clampada à patch); a água tem a FONTE ÚNICA de
onda (`AguaComp::waveHeightAt` — a 1.2.9); o terreno já carrega GRELHAS
GÉMEAS de pesos por vértice (as camadas 1..3 do splat da T3 — o molde
exato de «um f32 por vértice, serializado SÓ quando sai do zero»); o FS
do terreno já mistura camadas por peso (o splat).

## Problema

Sem um contrato de «a gota ATERRA», cada efeito de chuva (o splash, a
poça, o molhado, o som) teria de inventar a sua própria deteção de chão
— a duplicação que a casa proíbe (§4 STATE.md). E sem ACUMULAÇÃO, a
chuva é um efeito visual solto: o dono quer o MUNDO a reagir («chove →
o chão fica molhado → escorrega / reflete»).

## Decisão (o desenho proposto)

1. **A COLISÃO POR EMISSOR (o contrato «a gota aterra»)**:
   - O `ParticleEmitter` ganha `collisionMode` (u8 enum: `nenhum` |
     `chao` | `agua` | `chao+agua`) e `splashOn` (bool) — defaults
     `nenhum`/`off` = o comportamento de hoje BYTE A BYTE (a regra da
     casa).
   - A PERGUNTA é PURA e tem FONTE ÚNICA (o molde do `windAt` da
     ADR-011):
     `floorHeightAt(const Scene&, const Vec3& pos, u8 mode) → f32`
     = o MÁXIMO entre o `heightAtLocal` do terreno ativo (a patch do TIC
     pedido; sem terreno na cena = −∞) e o `waveHeightAt` da água (só no
     modo `agua`/`chao+agua`; a água por CIMA do chão ganha — a gota
     morre NA ÁGUA).
   - O TICK da partícula (o passo fixo de sempre): `pos.y` cruza o piso
     → a gota MORRE e (se `splashOn`) nasce o SPLASH — um quad efémero
     (0,25 s) no ponto de impacto: um anel que abre (a MESMA família do
     ripple da água — não um sistema novo; o atlas do emitter ganha a
     célula do anel). Custo: UMA consulta `floorHeightAt` por partícula
     VIVA por tick (O(1): uma bilinear na grelha — NUNCA um raycast à
     malha; o orçamento do C33 manda).
   - O `applyWeatherPreset` do RAIN passa a escrever
     `collisionMode=chao+agua` + `splashOn=true` (o preset de fábrica do
     dono muda; o campo editável no Inspector segue a tabela de reflexão
     — zero UI nova).
2. **AS POÇAS (a grelha de MOLHADO no terreno)**:
   - O `TerrainComp` ganha a grelha GÉMEA das de pesos (a T3 é o molde):
     `wetness[]` — um f32 0..1 por vértice da grelha global (65×65 no
     2×2 típico ≈ 17 KB — o orçamento documentado da T3).
   - A ACUMULAÇÃO: cada gota que MORRE no chão deposita molhado no
     VÉRTICE mais próximo (o acúmulo proporcional à intensidade do
     clima; o deposito é O(1) — o índice já vem da consulta). A
     EVAPORAÇÃO: decaimento exponencial por tick (constante de tempo
     configurável no `AmbientEnvironment` — `wetnessDry` em segundos;
     default 120 s) — chove, enche; para, seca.
   - O RENDER: NENHUMA malha nova. O FS do terreno (o splat de sempre)
     ganha o MISTURA do molhado: `wetness > 0.35` (o limiar editável)
     escurece a base e LIGA o brilho especular + o reflexo do céu (a
     MESMA família de tint/reflexo da `AguaComp` — o shader partilha os
     uniforms, não o código); a faixa 0..limiar faz o fade honesto (a
     borda da poça não é um recorte). O RIPPLE das gotas a cair na poça:
     o anel do splash já desenha por cima — a poça em si é ESTÁTICA
     (nada de simulação de onda por vértice no C33; a honestidade do
     orçamento).
   - A FÍSICA (a promessa futura): o `heightAtLocal` NÃO muda com o
     molhado (a poça é VISUAL + o atrito): o `BodyComp` lê o molhado do
     vértice debaixo e REDUZ o atrito (o perfil `bola` desliza mais —
     a tabela `kWindProfiles` ganha a coluna do molhado; FASE PRÓPRIA
     depois dos pins do render).
3. **A ACUMULAÇÃO (a camada de NEVE)**:
   - O `TerrainComp` ganha `snowLayer[]` — OUTRA gémea (a altura da
     camada em unidades de mundo, 0 = sem neve). O `kWeatherSnow`
     deposita altura (proporcional à intensidade; teto configurável —
     0,25 u de fábrica); o DERRETE com o clima seco (a mesma constante
     de tempo do molhado).
   - O RENDER: o VS do terreno desloca o vértice na NORMAL pela camada
     (a silhueta ENGORDA — a acumulação é VISTA de lado) + o tint branco
     por altura de camada; o FS é o splat de sempre com a camada como
     peso extra.
   - A FÍSICA: o `floorHeightAt` SOMA a camada (a gota e o corpo pousam
     NA NEVE) — uma soma, zero estruturas novas.
   - NOTA de escopo: a neve é a PARTE CARA (o deslocamento muda a
     silhueta e o heightfield de repouso) — a proposta é implementar o
     MOLHADO primeiro (a poça), medir no CI (bench R-017) e só então a
     camada (a regra «sem medição, sem promessa»).

## Alternativas

- **Raycast à malha por partícula (a colisão «certa» dos engines
  desktop):** rejeitado — o custo O(malha) por gota no C33 é o
  travamento; a pergunta certa é «qual é a ALTURA do chão», e a engine
  JÁ a responde em O(1).
- **Poças como TICs de água separados (quads colocados à mão):**
  rejeitado — o dono teria de ESCULPIR as poças uma a uma; o molhado por
  vértice nasce SOZINHO onde chove (o pedido é «chove → aparece»).
- **Simulação de onda por vértice na poça (a poça VIVA):** adiada — o
  ripple do splash no FS dá a vida VISUAL sem a simulação; se o dono
  pedir, o `waveHeightAt` da AguaComp é a FONTE ÚNICA a consultar.
- **Transform feedback na GPU (a simulação das gotas no VS):** rejeitado
  — o tick fixo na CPU é o padrão da casa (pins, determinismo, o
  replay); o volume de chuva do C33 cabe folgado.

## Consequências

- **Positivas:** um contrato só (`floorHeightAt`) serve a chuva, a neve,
  o splash e (futuro) o atrito do molhado; as grelhas gémeas seguem o
  molde da T3 (serialização SÓ quando sai do zero — os .goni de sempre
  byte a byte); o render da poça é o FS que JÁ existe (zero draw calls
  novas).
- **Negativas:** o custo por gota viva por tick (uma bilinear — medir);
  o terreno fica o DONO do molhado (uma cena SEM terreno não faz poças —
  honesto: a poça é do chão).

## Dependências

`TerrainComp::heightAtLocal` (T1) · `AguaComp::waveHeightAt` (1.2.9,
ADR-006) · o splat da T3 (as grelhas gémeas e o FS de mistura) · o tick
fixo da física (ADR-002) · o `ParticleEmitter`/`applyWeatherPreset`
(0.12-Y-F2) · o molde do `windAt` (ADR-011).

## Compatibilidade

`collisionMode=nenhum` + `splashOn=false` + as grelhas a zero = o
comportamento de hoje BYTE A BYTE (os defaults; o .goni antigo reproduz
a chuva que morre no ar de sempre — compat total). Os campos novos são
OPCIONAIS com default (a regra §4 do STATE.md); as grelhas serializam
SÓ quando não-zero (o padrão da T1/T3).

## Riscos

- O custo do molhado por tick (a evaporação é O(grelha) se ingénua —
  fazer SÓ nos vértices não-zero, a lista dos tocados; a T3 já prova o
  padrão) — medir no CI antes de prometer.
- O especular do molhado no FS do terreno custa um cálculo por fragmento
  do chão — o gate D20 (as medidas do C33) decide o limiar.
- A neve muda a silhueta E o heightfield de repouso (a bola pousa mais
  alto) — pins de round-trip obrigatórios ANTES de ligar a física.

## Critérios de aceitação (da fase futura que o implementar)

- Pin puro: `floorHeightAt` sem terreno/água = −∞ (a gota segue o
  lifetime de sempre); com terreno = o `heightAtLocal`; com água por
  cima = a onda (a gota morre NA ÁGUA, não no chão debaixo).
- Pin da gota: com `collisionMode=chao`, a gota morre NO CRUZAMENTO do
  piso (a altura final ≥ piso − ε) e nasce o splash no ponto; com
  `nenhum`, o lifetime de sempre (byte a byte).
- Pin do molhado: acumula proporcional à chuva, evapora com a constante
  (o round-trip enche→seca a zero); o serializador grava SÓ não-zero
  (o .goni sem chuva byte a byte).
- Pin do render: golden image do terreno com molhado (a poça aparece
  onde choveu, o fade na borda); o custo por frame dentro do orçamento
  do CI (bench R-017).
- Pin da compat: a cena SEM chuva e SEM os campos novos reproduz o
  tick de hoje exatamente (o mutante que liga a colisão por defeito
  VERMELHEIA aqui).
