# ADR-006 — Ambiente, água, iluminação e vegetação

- **Estado:** ACEITE · dia/noite+céu procedural+neblina+vento+partículas IMPLEMENTADOS E FUNCIONAIS · HDRI PARCIAL (ilumina pela média CPU) · água AUSENTE (auditoria pronta) · GI/sombras AUSENTES (decisão) · vegetação AUSENTE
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
2. **Vegetação como partículas de TIC** (capim/erva): emissor com quads
   virados à câmara + `uWind` no VS (o caminho já existe); árvores como
   meshes com `.gmesh` + LOD + impostor (0.11-T). Pincel de vegetação no
   terreno: ver ADR-007.
3. **GI/sombras FORA** — decisão fechada para o GE8320 (tiled): luz autorais
   até 4 (`kMaxSceneLights=4`) + ambient do HDRI por média. Reabrir exige
   medição do dono no device.
4. HDRI real (IBL) fica PARCIAL por opção; o custo de pré-filtrar no tiled
   não está medido.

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
