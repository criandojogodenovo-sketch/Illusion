# RELATORIO-TERRENO — o chão esculpível do ILLUSION

> A fase do briefing do dono: «Audita terrenos. Novo TIC Terreno (heightmap
> em chunks com LOD)…». A Fase 0 (auditoria com ficheiro:linha) foi
> entregue na conversa e CONFIRMADA pelo dono a 2026-11-30 (a escala
> acordada: chunk de 32×32 quads, 33×33 vértices — cabe no índice u16 do
> Mesh de sempre; a base: a branch `c33-assets-elegen-1.2.2` / vc 158).
>
> Regras da casa em vigor: uma fase = um commit; nada de apresentar
> planeado como feito; o que não correu no C33 físico é NÃO VERIFICADO.

## §0 — a HISTÓRIA HONESTA da origem do código T1

A auditoria (Fase 0) achou ZERO código de terreno. Ao arrancar a
implementação, o clone partilhado revelou trabalho T1 **não cometido** de
OUTRA sessão paralela (branch local `fase/terreno` sem commits, última
escrita ~10:26, inativa há 43 min no momento da inspeção). O trabalho
estava SEM verificação alguma (nunca compilou nem correu a suíte — veja
§2). Decisão tomada e executada:

1. **PRESERVAÇÃO total** no branch `wip/terreno-paralela` (commit
   `041918a`) — nada se perdeu, fiel até ao chmod +x acidental em 821
   ficheiros;
2. **ADOÇÃO do conteúdo** como base do T1 oficial na `fase/terreno`
   (o patch de conteúdo + os 3 ficheiros novos; o ruído de modos ficou
   fora — `core.fileMode false`), com **verificação integral desta
   sessão**: compilação, suíte, pins, e as correções do §2;
3. Atribuição declarada: o design dos ficheiros novos
   (`TerrainComp.h`, `TerrainMesh.h`, `test_terrain.cpp`) e das
   extensões (Mesh/bridge/serializer/undo/main/CamGizmo) é da sessão
   paralela; a verificação, as correções e o fecho documental são desta
   sessão. O commit T1 regista isto na mensagem.

## §T4 — O CHÃO DO TERRENO NA FÍSICA (provado no pin; NÃO VERIFICADO no C33)

Os terrenos ativos+visíveis viram o chão dos corpos (Rigid/Character/
Repel): o corpo por baixo da superfície no (x,z) sobe até ela e fica
grounded — a resolução VERTICAL com o MESMO contrato do chão estático.
**O LIMITE HONESTO:** o sweep LATERAL contra a encosta ainda não existe
(um corpo a deslizar para o lado atravessa a encosta até ao chão do
(x,z) dele — o repouso vertical corrige-o no tick seguinte); o sweep
heightfield fica para a fase que o dono pedir. Pin:
`terrain_physics_ground` (o topo do monte 2.0+r; o transform deslocado).

## §T3 — AS CAMADAS DE TEXTURA PINTÁVEIS (provada no pin; NÃO VERIFICADA no C33)

4 camadas (a base = o texPath + as 1..3 com peso por vértice, Σw ≤ 1).
O pincel «pintar» com os chips base/cam.1..3 na toolbar. O render é o
MESMO truque do skin: o atributo 5 só existe no VAO do terreno (os
meshes de sempre seguem byte a byte) e o FS só blenda com uSplat=1. O
peso viaja no .goni quantizado a 2 decimais (SÓ quando pintado). Pin:
`sculpt_paint_layers` (saturação, troca proporcional, a base que apaga,
o resize que preserva, o round-trip, a defesa do "w" estranho, o undo).

## §T2 — A ESCULTURA (provada nos 8 pins novos; NÃO VERIFICADA no C33)

| Frente | Onde | Pin |
| --- | --- | --- |
| A queda do pincel (falloff 0 = cilindro duro; 1 = cúpula suave; DECRESCENTE na distância E no falloff) | `ui/TerrainSculpt.h` | `sculpt_weight` |
| O ruído determinístico (o mesmo vértice = o mesmo valor; lattice bilinear — nunca branco) | `ui/TerrainSculpt.h` | `sculpt_noise` |
| As 5 ferramentas (elevar/baixar/suavizar/nivelar/ruído) + os clamps + o Off que não toca | `ui/TerrainSculpt.h` | `sculpt_stamp_ops` |
| O drag interpolado (sem buracos; o teleporte carimba só no destino) | `ui/TerrainSculpt.h` | `sculpt_drag_interpolation` |
| O raycast ecrã→terreno (o unproject pela base da câmara + marcha/bisseção; a transform pos+scale) | `ui/TerrainSculpt.cpp` | `sculpt_raycast` |
| O undo POR RECT (orçamento em bytes; resolve por NOME pós-morte) | `ui/TerrainSculpt.cpp` | `sculpt_undo_rect` |
| O RELÓGIO partilhado com o UndoStack dos TICs (o interleaving: desfaz-se o MAIS RECENTE) | `core/UndoStack.*` + main | `sculpt_undo_interleave` |
| A máquina de gestos INTEIRA (tap não pinta; 12px pinta; o dedo parado não acumula; o pinch do raio; o 2.º dedo sem pincelada desarma) | `ui/TerrainSculpt.cpp` | `sculpt_feed` |

Os gestos no C33: **1 dedo** arrasta = pincelada (o tap continua a
selecionar — o MESMO kTapPx=12 da casa); **2.º dedo durante a pincelada**
= pinch do RAIO (o anel cresce/encolhe, a pincelada pausa); sem pincelada
o 2.º dedo é da câmara (orbit/zoom). O ANEL de retrovisor segue a
superfície. A toolbar Compose ganha os chips das ferramentas + os sliders
raio/força/queda — SÓ com um TerrenoComp selecionado.

**Os bugs que os pins apanharam (a razão de ser dos pins):** o conjugado
do Quat com a ordem errada (era uma rotação de 180° silenciosa — o
raycast acertava sempre «na origem»); as atribuições procX/procY do
«dedo parado» que faltavam (acumulava a cada frame); a fórmula da queda
com a monotonia invertida; o sentinela R-060 que contava 13 presets.

## §1 — o que o T1 ENTREGA (provado na suíte local)

| Frente | Onde | Pin |
| --- | --- | --- |
| A grelha global de alturas (a costura existe UMA vez; 65×65 no 2×2 de fábrica; resize PRESERVA o rect comum; a defesa repõe grelha corrompida) | `components/TerrainComp.h` | `terrain_grid` |
| `heightAtLocal` bilinear (a média ponderada dos 4; o clamp fora da patch é a borda; o vértice da costura suja os 4 chunks que o desenham) | `components/TerrainComp.h` | `terrain_height` |
| A malha do chunk: 1089 vértices, patch CENTRADA, normais por diferenças centrais (CASAM byte a byte na costura), UVs globais, grelha inválida RECUSA | `render/TerrainMesh.h` | `terrain_mesh_gen` |
| LOD nos índices: 6144/1536/384 por nível (passo 1/2/4); `lodLevelFor` com os thresholds (0 = OFF) | `render/TerrainMesh.h` | `terrain_lod` |
| O AABB da patch centrada + as alturas POR CHUNK (o cull usa) | `render/TerrainMesh.h` | `terrain_aabb` |
| O preset «Terreno» (Transform + TerrenoComp; SEM mesh — o render gera por chunk; fica na ORIGEM) | `core/Presets.*` | `terrain_preset` |
| O .goni: FLAT não tem "h" (byte a byte de sempre); esculpido faz round-trip quantizado (|h−h'| ≤ 5e-4); "h" estranho é IGNORADO | `core/SceneSerializer.cpp` | `terrain_serialize` |
| O delete é undoável COM as alturas (o TicSnap leva a grelha; o snapEq conta-a) | `core/UndoStack.*` | `terrain_undo` |

O render (o espelho GPU): um `Mesh` POR chunk, sync no draw com PODA
dos mortos, re-upload SÓ dos chunks sujos, cull por frustum por chunk e
LOD pela distância ao AABB (SÓ os índices re-sobem quando o nível muda —
`platform/main.cpp`, `render/Mesh.cpp` ganha `updateVertices`/
`updateIndices` + move). O Inspector edita chunksX/Z (com resize
preservador), lado do chunk, LOD 1/2, tint, textura e ativo — as MESMAS
clamps de defesa nos dois lados. O pick apanha o terreno (AABB da patch
projetado). O menu «+» ganha o 15.º item.

## §2 — as CORREÇÕES desta sessão sobre o trabalho adotado

O trabalho paralelo chegou SEM nunca ter corrido a suíte — 6 falhas
causadas por ele, todas corrigidas e aferradas:

1. `test_components.cpp:82,150` — os pins do registry contavam 17
   componentes; o TerrenoComp é o 18.º. **Atualizados 17→18.**
2. `test_terrain.cpp` (terrain_height) — as expectativas da bilinear
   estavam ERRADAS (0.75 onde a matemática dá 0.5625 no 1/4 da célula;
   0.5 onde dá 0.25 no centro; a borda esperada era a linha 16 em vez
   da 32). **Reescritas com a matemática correta** (0.5625 no 1/4;
   0.25 no centro; `heightAt(0,32)` na borda).
3. `test_terrain.cpp` (terrain_mesh_gen) — a encosta de 2.0 num passo
   de 0.25 dava normal (−0.97, 0.24, 0): `normal.y > 0.5` nunca passava.
   **Encosta suavizada para 0.2** (n ≈ (−0.37, 0.93, 0) — a intenção do
   pin cumprida).
4. `test_terrain.cpp` (terrain_serialize, caso 3) — o teste escrevia
   `chunksX = 3` DIRETO (viola o contrato: resize é o caminho) e o
   `resize` lia FORA da grelha velha inconsistente (lixo → dump com
   NaN → loadText falhava). **Duas curas**: o pin só usa `resize`;
   E o `resize` GANHOU a defesa da casa — só copia o rect comum quando
   a grelha velha é coerente com os campos velhos (`oldOk`), nunca lê
   fora.
5. `test_wiring011.cpp:840,1000` — o menu «+» passou a 15 itens e os
   pins calculavam a posição com 14 (o toque caía fora do alvo da 7.ª
   linha — o Audio deixava de criar). **Atualizados 14→15** (o
   `PresetKind::Count` 13→14 idem).
6. `main.cpp:7201` — narrowing u64→u32 no Handle da poda do espelho
   (warning). **static_cast adicionado** — `check_main` agora LIMPO.

## §3 — as falhas PRÉ-EXISTENTES da base 8ae3ebd (NÃO são do terreno)

Corridas na worktree LIMPA (sem qualquer mudança): a base 1.2.2/vc158
**já falhava** 5 pins antes do terreno existir — os RC1–RC15 nunca
correram a suíte local. Documentadas aqui para o dono; o terreno não
as causou nem as esconde:

| Pin | Ficheiro:linha | O que diz |
| --- | --- | --- |
| `viewport_drag_sem_teleporte` | `tests/test_012v_viewport.cpp:442` | o arrasto no eixo Y não move o MUNDO (1.600 → 1.600) |
| `glresources_ciclo` | `tests/test_012z_ctx.cpp:414` | o gestor tem 9 camadas (esperado 8) |
| `sentinela_r039_50m_verts_ram_pico_512mb` | `tests/test_010m_medicoes.cpp:227` | o filho do pico de RAM morre (na sandbox; `regress_streaming_paralelo` OK isolado — o crash final da suíte é pressão de memória, reprodutível na LIMPA) |
| `ctx_state_vc_bate` | `tests/test_ctx_pines.cpp:131` | STATE.md dizia vc=157, o build.gradle é 158 — **CORRIGIDO pelo T1** (o STATE.md agora diz 158) |
| `regress_viewport_rect_segue` | `tests/test_sentinels.cpp:4354` | o glViewport do rect desapareceu do main.cpp (a fronteira do passe 3D) |

## §4 — NÃO VERIFICADO (a regra da casa)

- **Nada correu no Realme C33 físico.** O veredicto visual (o chão
  desenhado, o LOD a trocar ao afastar, o Inspector a editar) fica nas
  screenshots/logcat do dono. O CI desta sandbox não compila Kotlin nem
  tem emulador — a build assinada vem no fecho da fase (T5) com o
  passo-a-passo.
- **A escultura (T2), as camadas de textura (T3) e a colisão (T4) não
  existem** — o catálogo diz «a escultura vem na T2» de propósito
  (nada de apresentar planeado como feito).

## §5 — o plano que segue

T2 os pincéis (elevar/baixar/suavizar/nivelar/ruído; raio/intensidade/
queda; o raycast ecrã→terreno; a toolbar; o undo/redo da pincelada;
toque contínuo + pinch do raio) · T3 as camadas de textura pintáveis ·
T4 a colisão heightfield · T5 o fecho (gates, APK assinado, C33).
