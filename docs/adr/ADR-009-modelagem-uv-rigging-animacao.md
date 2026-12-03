# ADR-009 — Modelagem, UV, rigging e animação

- **Estado:** ACEITE · import de personagem (glTF/FBX→skin+animações) IMPLEMENTADO E FUNCIONAL · timeline/blend/máquina de estados IMPLEMENTADAS · modelagem por vértices AUSENTE (decisão) · editor de UV AUSENTE (decisão) · criação de rig AUSENTE (decisão) · mocap AUSENTE
- **Data:** 2026-12-03 · **Fontes:** auditoria bloco 2 + bloco 12 (confirmada no código); STATE.md ANIM-IMPORT F0..F4

## Contexto

O pipeline de personagem IMPORTADO é sólido: glTF completo (malha+pele no
streaming com >65535 joints-remap, `assets/GltfAnim.cpp` CUBICSPLINE→Bezier
exato), FBX 7.x (binário+ASCII+zlib puro — subconjunto REAL), animação
separada com retargeting por nome (`.gm`), `SkeletonComp` skinning
(0.8.2/F7, UBO 128 bones), `AnimationPlayer` com transições SERIALIZADAS e
mistura runtime, a timeline do editor (`ui/Timeline.h` — scrub, keys por
row, linear↔bezier) e a UI Compose de animação (ANIM-IMPORT F4). Tudo com
pins e **NÃO VERIFICADO em ecrã real** nos relatórios F1/F2/F3/F4.

## Problema

O dono pediu modelagem, UV, rigging e mocap DENTRO do telemóvel. Greps provam
ausências: editor de vértices (0), editor de UV (0), criação de rig (0),
mocap (0). O prompt de arquitetura 3D (do dono) remete o DETALHE destas
ferramentas — este ADR fixa a DECISÃO de âmbito, não o desenho fino.

## Decisão

1. **Modelagem por vértices: FORA** — é ferramenta de DCC (Blender), não de
   engine de telemóvel; o custo (UI de topo/escala/extrusão em 800×360 dp +
   semanas) não se justifica frente ao import glTF/FBX completo. O editor
   MEXE (transform/gizmo), não modela. Reabrir exige ordem explícita do dono.
2. **UV: FORA como editor** — o caminho prático é o `KHR_texture_transform`
   (tiling/offset por material, já implementado — `render/Material.h:44-68`)
   + reexportar UVs no DCC. Um editor de UV de píxeis em touch é projeto
   próprio (L+) sem pedido do dono confirmado.
3. **Rigging: IMPORT-ONLY** — rigs vêm do glTF/FBX (o retargeting por nome
   já existe, F3). Criar/juntar bones no telemóvel fica FORA (mesma lógica
   do DCC). A exceção futura: um «rig de bloqueio» (cápsula+junta simples)
   para NPC de placeholder — a decidir com o ADR-008.
4. **Mocap: FORA do roadmap imediato** — o custo real é o SENSOR (câmara +
   pose estimation no dispositivo = peso e bateria) e o valor sobre o
   keyframe manual da timeline é baixo para o alvo. Alternativa futura
   honesta: importar clipes de mocap (.bvh/.fbx) — o pipeline de CLIPS já
   existe; `.bvh` import = S-M quando o dono pedir.
5. **Animação AUTORAL: aprofundar o que existe** (pedidos do dono já
   mapeados na auditoria): copiar/espelhar keys entre rows, curvas de easing
   nomeadas no Timeline — fases pequenas sobre a Timeline existente.

## Alternativas

- **Editor de malha simplificado (subdividir/extrudar):** rejeitado — mesmo o
  «simples» em touch é um DCC pequeno; quebra o foco do produto (jogos com
  assets importados).
- **Mocap por câmara (MediaPipe):** rejeitado — dependência pesada (contra a
  regra nº 4 do dono), incerto no C33; sem benchmark, sem promessa.

## Consequências

- **Positivas:** âmbito realista; o pipeline de import (o coração do pedido
  «importar personagem») está completo e testado.
- **Negativas:** autores SEM desktop ficam sem criar modelos no telemóvel —
  limitação assumida e documentada (o pedido fica registado como «não faz
  sentido no telemóvel» até ordem em contrário do dono).

## Dependências

- Easing keys/copiar rows: `ui/Timeline.*` + `AnimationPlayer` (existem).
- `.bvh` (se pedido): o downstream de clips do glTF (existe).

## Compatibilidade

Nenhuma mudança de formato; `.goni`/`.gm`/`.gmesh` intocados nas decisões 1-4.

## Riscos

- Expectativa do dono vs. decisão de âmbito — mitigado: este ADR declara o
  «não faz sentido no telemóvel» com a justificação, e o pedido fica no
  IMPLEMENTATION_STATUS.md como pendente de decisão.

## Critérios de aceitação

- **Easing keys (fase):** row linear↔bezier↔`easeInOut` com golden do valor
  em 9 amostras; copiar key entre rows preserva o tempo (pin de igualdade).
- **`.bvh` (se autorizado):** clip importado anima a SkeletonComp com
  retargeting por nome (pin de paridade vs conversão glTF do mesmo clip).
