# ADR-007 — Terreno, splines e estradas

- **Estado:** ACEITE · terreno (heightmap+escultura+splat+física) IMPLEMENTADO E FUNCIONAL (não verificado em ecrã real) · splines AUSENTES · estradas AUSENTES · vegetação por pincel AUSENTE
- **Data:** 2026-12-03 · **Fontes:** auditoria bloco 10; `docs/RELATORIO-TERRENO.md`; STATE.md §0 T1..T4

## Contexto

O TIC de terreno é completo: heightmap em CHUNKS 33×33 com LOD
(`components/TerrainComp.h` + `render/TerrainMesh.h`), escultura com 5 pincéis
e undo (`ui/TerrainSculpt.h:22,349,362` — o raio do pixel + raycast contra o
heightfield em MUNDO), camadas pintáveis (splat 4 camadas, Σw≤1), e o chão na
física (`terrainRest` no `PhysicsSystem` — corpo por baixo da superfície sobe;
o sweep LATERAL contra a encosta é LIMITE HONESTO documentado no
`RELATORIO-TERRENO.md`). Tudo com pins ×8 e preset — **NÃO VERIFICADO em
ecrã real** (STATE.md §0).

## Problema

Splines NÃO existem como objeto de cena (os únicos splines do repo são de
animação glTF importada — CUBICSPLINE→Bezier, `assets/GltfAnim.cpp:31-32`);
estradas NÃO existem (grep = 0); vegetação por pincel NÃO existe (o sculpt
pinta ALTURA e camadas, não planta nada).

## Decisão

1. `SplineComp` como componente de DADOS (pontos editáveis no Inspector +
   gizmo no viewport — o caminho do gizmo de transform existe): Catmull-Rom
   avaliada em CPU por frame (pura, aferrável). Consumidores por fase:
   - P1: câmara (o `camrig` dos tykers segue a spline) e NPC waypoint
     (ADR-008) — a spline É a ferramenta de percurso.
   - P2: estrada = spline projetada no heightfield (carimbo de textura por
     segmento + ajuste de altura) — sem mesh nova; reusa o splat do terreno.
2. Vegetação por pincel: o pincel do sculpt spawna o preset «capim»
   (emissor + `WindTIC`, ADR-006) num raio com teto por área — o raycast
   contra o heightfield já devolve o ponto em MUNDO.
3. O sweep lateral da física contra encostas mantém-se LIMITE declarado
   (não reabrir sem ordem do dono).

## Alternativas

- **Mesh de estrada dedicada (ribbon 3D):** adiada — carimbo no splat entrega
  o visual por uma fração do custo; ribbon é decisão futura se o dono pedir
  relevos (pontes).
- **Navmesh gerado do terreno:** rejeitado para já — NPCs por waypoints na
  spline cobrem o caso de uso com custo ~zero (ADR-008).

## Consequências

- **Positivas:** uma peça (SplineComp) serve câmara, NPC E estrada — coerência
  de ferramenta (o mesmo objeto de autoria).
- **Negativas:** estradas sem relevo próprio (cortes/aterros ficam para o
  carimbo de altura manual do sculpt).

## Dependências

- Gizmo de transform (existe); splat do terreno (T3); presets (Presets.cpp);
  raycast do sculpt (`TerrainSculpt.h:362`).

## Compatibilidade

Componente novo (opcional no `.goni`); builds antigas ignoram-no
(forward-compat do SceneSerializer).

## Riscos

- Spline com muitos pontos por frame: a avaliação é por SEGMENTO do alvo
  (cache por índice); pin de orçamento (µs por avaliação, teto).
- Estrada-carimbo: costura de textura entre segmentos (pin de continuidade).

## Critérios de aceitação

- **P1:** pin da Catmull-Rom (interpolação exata em 9 amostras vs referência
  de tabela); câmara camrig percorre a spline fechada sem «salto» entre
  pontos (pin de continuidade C1); round-trip do serializer.
- **P2:** pincel planta N presets num raio com teto (pin de contagem);
  estrada carimbada visível no golden do terreno; custo do carimbo medido no
  bench R-017.
