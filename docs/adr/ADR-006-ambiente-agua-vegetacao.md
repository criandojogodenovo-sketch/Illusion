# ADR-006 — Ambiente, água, iluminação e vegetação

- **Estado:** ACEITE · **1.2.9: A ÁGUA NO NÍVEL SIMPLES + A FLUTUAÇÃO + A VEGETAÇÃO IMPLEMENTADAS (RELATORIO-1.2.9.md)**: o TIC Água (AguaComp id 21 — box achatado na pegada |escala| XZ do TIC, SEMPRE horizontal; 2 ondas seno no VS com a FONTE ÚNICA `agua::waveHeightAt` em CPU — física e visual NUNCA divergem; Fresnel de 2 termos lendo céu+sol do SkyRenderer SEM render target; alpha por distância; o relógio é o `windTime` da física — um só) · a FLUTUAÇÃO do Rigid (empuxo ∝ submersão + damping vertical + arrasto horizontal — constantes ESTIMATIVAS a calibrar no C33, como manda a auditoria §4) · a VEGETAÇÃO (VegetationComp id 22 — capim/arbusto/árvore, plantio determinístico por semente com teto 512/TIC, quads billboard INSTANCIADOS com o vento do perfil folha/árvore no VS, o MASK/discard no passe opaco) · o `aguaAltura(x?, z?)` à V.ONI · o PINCEL de vegetação no terreno ADIADO (a máquina Sculpt é campanha própria) · os níveis NORMAL/REALISTA continuam PROPOSTA (abaixo — SEM implementação) · dia/noite+céu+neblina+vento+partículas FUNCIONAIS · HDRI PARCIAL · GI/sombras AUSENTES (decisão)
- **Data:** 2026-12-03 · **Fontes:** auditoria bloco 9; `docs/AGUA-AUDITORIA.md`; `components/Environment.h` lido

## Contexto

O TIC WorldEnvironment (`components/Environment.h`) manda no céu: cor sólida
ou procedural (gradiente horizonte/zénite + sol + nuvens num PLANO do FS com
coverage/speed/height — não volumétricas), dia/noite completo (`timeOfDay`
0..24, `dayCycleSpeed`, `autoCycle`), estrelas e lua (0.12-W-1), neblina exp2
(`fogColor/fogDensity`, density 0 = morta, fonte única `render/Pbr.h`),
HDRI pela MÉDIA CPU (`ambientFromAvg` — não é IBL). O vento global é o
`WindTIC` (uniform `uWind` no VS das partículas). As partículas têm
emissor editável + presets de clima (Rain/Snow/Storm com `uThunderFlash`),
orçamento `g_weatherBudget` (`main.cpp:8876`). O material é PBR-lite direto
+ ambient, **sem sombras/GI** (`render/Material.h:3`).

## Problema

A água NÃO existe (provado: `AGUA-AUDITORIA.md` §0 — sem primitiva plano,
sem RT de cena por frame, sem buoyancy; a spec do dono é 100% trabalho
novo). Vegetação (erva/capim/árvores) NÃO existe (greps = 0; o vento não
tem superfície onde agir). GI/sombras não existem — por decisão de custo.

## Decisão

1. **Água em 3 níveis** (a spec do dono, já auditada): SIMPLES (box achatado +
   2 ondas seno no VS no padrão `uWind×t` + Fresnel de 2 termos lendo
   céu+sol + cor/alpha por distância, dentro do passe BLEND existente) →
   NORMAL (Gerstner 3-4 ondas + normal map deslocável) → REALISTA (RT à
   meia-resolução culled — INFRA NOVA, custo a MEDIR no C33 antes de aceitar).
   A MESMA fórmula de onda vive em C++ (física e visual nunca divergem — §4
   da auditoria). Flutuação = força no tick do PhysicsSystem.
   **1.2.9 — O SIMPLES ENTREGUE (proposto nos termos acima):** a fórmula
   vive em `components/WaterComp.h` (`agua::waveHeightAt`) e o VS replica-a
   linha a linha (`render/WaterShader.h`); a flutuação lê a MESMA
   `agua::surfaceAt` no tick; o relógio é o `windTime` da FÍSICA (um vento
   só, uma água só — fora do Play a água fica congelada, o contrato
   declarado do windForce). O NORMAL e o REALISTA ficam PROPOSTA:
   - **NORMAL (proposta):** Gerstner 3-4 ondas (a função partilhada
     CPU/GPU passa a somar as componentes deslocantes de xz — a
     `waveHeightAt` cresce para `waveAt` com o desvio horizontal; a
     flutuação lê a MESMA), normal map .gtext animado por offset no slot
     normal do lit (a infra de slots JÁ existe), espuma por crista (banda
     de intensidade por |∂h/∂t| — sem depth real), cor por distância na
     «profundidade falsa» documentada. Golden nova + bench no CI sem
     regressão >2% (a prova de custo da casa).
   - **REALISTA (proposta):** RT de cena à meia-resolução com 1 passe
     culled (a infra do ViewportFbo é o molde de FBO mas NÃO há RT de
     cena por frame — INFRA NOVA): reflexo dos OBJETOS por amostragem
     do RT no FS + refracção com distorção pelas normais + absorção por
     profundidade REAL (exige a infra de depth texture — não existe
     hoje). CUSTO MEDIDO NO C33 pelo dono ANTES de fundir (o risco nº 1
     do GE8320 tiled é o passe extra; a auditoria §6).
2. **Vegetação como partículas de TIC** (capim/erva): emissor com quads
   virados à câmara + `uWind` no VS (o caminho já existe); árvores como
   meshes com `.gmesh` + LOD + impostor (0.11-T). Pincel de vegetação no
   terreno: ver ADR-007.
   **1.2.9 — ENTREGUE no primeiro troço (capim/arbusto/árvore como quads
   procedurais):** o TIC Vegetação planta por INSPECTOR (tipo/raio/
   densidade/semente — determinístico, teto 512/TIC) e o render é 1 draw
   instanciado por TIC (o MESMO molde glDrawArraysInstanced das
   partículas) com o vento do CAMPO no VS escalado pelo PERFIL da
   tabela kWindProfiles (capim/arbusto→folha; árvore→árvore). Os QUADS
   procedurais (desenho no FS por tipo, SEM asset) são o nível barato
   declarado; a malha .gmesh com LOD+impostor para a árvore CONTINUA
   proposta (a infra existe — o custo de arte/assets é o que falta). O
   PINCEL no terreno ficou ADIADO (registo no BACKLOG): a máquina do
   TerrainSculpt (ferramenta + undo próprio + toolbar) é campanha
   própria — reutilizar o raycast é o desenho de lá.
3. **GI/sombras FORA** — decisão fechada para o GE8320 (tiled): luz autorais
   até 4 (`kMaxSceneLights=4`) + ambient do HDRI por média. Reabrir exige
   medição do dono no device.
4. HDRI real (IBL) fica PARCIAL por opção; o custo de pré-filtrar no tiled
   não está medido.

5. **Qualidade: o ponto de ligação DOCUMENTADO (1.2.9 — a auditoria §5 é
   a verdade)**: NÃO existe um controlo global de qualidade na engine (a
   SettingsPage diz «Qualidade · em breve»; o `texPerfil` é o perfil de
   TEXTURAS, não um interruptor global — inventar a ligação seria
   semântica partida). O PONTO onde um futuro controlo liga, quando o
   dono o criar:
   - a densidade de vegetação: `veg::vegCount(density, radius)` em
     `components/VegetationComp.h` é a ÚNICA porta da contagem — um
     multiplicador global lê-se ali (a UI chamadora passa o valor do
     componente; o clamp do teto continua a defender);
   - o detalhe da água: `WaterRender::segmentsOf(half)` em
     `render/WaterRender.cpp` é a ÚNICA porta da tesselação (o piso 8 /
     teto 64) e `WaterComp::kWaveDefault` o ponto do «nível» por TIC
     (o `aguaNivel` por projeto da auditoria §5 nasceria no settings.goni
     com default = SIMPLES — decisão que fica com o dono).

## Alternativas

- **Água só no nível REALISTA (RT):** rejeitado — o passe extra em GPU tiled é
  o maior risco de frame; o nível SIMPLES entrega 80% do valor visual por
  ~zero custo (o §2 da auditoria).
- **Vegetação com sistema próprio de instâncias de folhagem:** adiado — o
  instancing por assinatura (0.11-W 3.5b) já dá o batching; um sistema
  dedicado é overengineering antes de haver jogos que o peçam.

## Consequências

- **Positivas:** os 3 níveis são incrementalmente aceitáveis (cada um fecha
  com golden + custo medido); a vegetação reusa partículas+vento (zero
  pipeline novo).
- **Negativas:** cenas noturnas com muitas luzes continuam sem sombras
  (estilo assumido); IBL real fica para depois de medição.

## Dependências

- Água: passe BLEND 0.11-M; padrão VS `uWind×t` (clima F2); `DrawStats` +
  bench R-017 + goldens R-074 (a PROVA de custo e imagem).
- Vegetação: `ParticleRenderer` + `WindTIC` + presets.

## Compatibilidade

TIC Água novo (tipo próprio); nenhum formato existente muda. Os defaults
dos presets reproduzem os de sempre.

## Riscos

- A lição GPU P0 (int/uint MEDIUMP no FS não desenhava no device —
  `AGUA-AUDITORIA.md` §1) aplica-se DIRETAMENTE aos shaders de água e
  vegetação: `precision highp` nos contadores do FS desde o 1.º dia.
- RT à meia-resolução no GE8320: medir ANTES de prometer (o raster_z2 é o
  instrumento do hospedeiro; o C33 é do dono).

## Critérios de aceitação (por nível)

- **SIMPLES:** golden nova da água (2 ondas + Fresnel); o bench R-017 no CI
  sem regressão >2% no frame médio; flutuação de caixa em água com a MESMA
  fórmula (pin de coerência física↔visual); `.goni` com TIC Água carrega em
  build antiga sem quebrar (forward-compat).
- **NORMAL:** normal animada por derivada Gerstner (golden); espuma por crista
  (banda de intensidade).
- **REALISTA:** RT meia-res com 1 passe culled; custo MEDIDO no C33 pelo dono
  antes de fundir; sem regressão nos goldens base.
- **Vegetação:** campo de capim a mexer com `WindTIC` (golden), contagem de
  TICs/partículas dentro do orçamento medido.
