# AUDITORIA-TPS — o ILLUSION orientado a jogos de acção 3D (TPS)

Base: ramo `wip/c33-cjx` @ `c28e269` — imediatamente depois da `v1.2.31-C33`
(vc 194) · 2026-12-11 · **SÓ LEITURA**: nenhuma linha de código, versão ou
STATE.md foi mexida — este ficheiro é o único acrescento do commit.

> **Método.** Tudo o que aqui se afirma está **PROVADO POR LEITURA** do
> código (citação ficheiro:linha; caminhos relativos à raiz do repo) ou está
> marcado **HIPÓTESE** (inferência declarada, nunca apresentada como facto).
> **Nada foi medido no C33**: onde a decisão é do device, diz-se
> **NÃO VERIFICADO no C33**. As golden existentes (tests/golden/) correm no
> rasterizador GLES 3.0 real do hospedeiro (Mesa/llvmpipe —
> `tests/raster_z2.cpp:2038-2039`), não no GE8320.
>
> **Convenção de veredicto:** **EXISTE** (código activo e alcançável pelo
> utilizador) · **PLACEHOLDER** (código presente mas dormente, estacionado
> ou parcial) · **FALTA** (nada no código).
>
> **Contexto:** o primeiro jogo-modelo é um **TPS** (3.ª pessoa); o FPS é o
> mesmo com a câmara na cabeça; a corrida só mais tarde.

## 0. Matriz de paridade — o editor C++ antigo vs o editor Compose

**O modelo de referência (provado):** com o overlay ligado (`setOverlay`,
`editor-bridge/EditorBridge.cpp:1056`; o overlay liga por defeito —
`app/src/main/java/vv/goni/editor/OverlayHost.kt:250`), o `frame()` entra no
ramo OVERLAY COMPOSE em `platform/main.cpp:10610-10674`: a engine desenha só
o 3D (scissor no rect publicado, `main.cpp:9587-9594`), os gizmos/frustums/
luz/colisores/anel do pincel (`main.cpp:10615-10662`) e o toast
(`main.cpp:10664`) — e **retorna em `main.cpp:10673`** («o chrome C++ não
desenha este frame»). Todo o chrome clássico (toolbar, painéis, menus,
sheets, teclado in-app, glifos de áudio) vive **depois** desse `return`
(`main.cpp:10676-12697`) e **não corre**. Os toques do buraco chegam pela
bridge e alimentam o MESMO `feedGizmo` (`main.cpp:1099-1245`), a orbit
(`main.cpp:9783`), o tap-pick (`main.cpp:9813-9863`) e a escultura
(`main.cpp:9701-9709`).

| Funcionalidade | Editor C++ (ficheiro:linha) | Editor Compose hoje | Veredicto |
|---|---|---|---|
| Hierarquia (árvore, pesquisa, olho, chevron) | `ui/EditorUi.cpp:604` (pesquisa 632, olho 1279, chevron 1284) | `HierarchyPanel.kt:69-171` | EXISTE |
| Hierarquia: reparent por drag&drop (com fantasma) | `ui/EditorUi.cpp:1222-1232`, validação `ui/UiEditor.cpp:2496` | só «Mover para a raiz» (`HierarchyPanel.kt:193-203`); a bridge aceita `parent` arbitrário (`EditorBridge.cpp:1589`) | PARCIAL |
| Multi-seleção de TICs | `ui/EditorUi.cpp:1298-1320` (16 slots) | nada | FALTA |
| Inspector (props, sliders, cores, assets) | `ui/EditorUi.cpp:1355+` | `InspectorPanel.kt:141-216` + reflexão `editor-bridge/ComponentProps.cpp:212-1719` | EXISTE |
| Consola (log + filtro) | `ui/BottomPanel.cpp:796+` | `ConsolePanel.kt:61-179` | EXISTE |
| Campo de comando da consola (`limpar/ajuda/…`) | `main.cpp:12268-12295` | nada | FALTA |
| Assets (miniaturas, filtro, navegação) | `ui/BottomPanel.cpp:550+` | `AssetsPanel.kt:72-520` (ganha gestão de ficheiros: rename/move/copy/mkdir/delete — `:439-508`) | EXISTE |
| Definições | `ui/SettingsPage.cpp:156-536` | `settings/SettingsPage.kt:91-303` (resolução de render, aspecto da janela de Play, TICs de Luz, All-Files) | PARCIAL |
| Docs V.ONI (pesquisa do registo) | `ui/DocsScreen.cpp:64`, entrada `ui/SettingsPage.cpp:493-514` | nada na bridge | FALTA |
| Log viewer (tail 300 + crash dumps) + exportar logs | `ui/EditorUi.cpp:4855`; `main.cpp:12640-12655` | `ConsolePanel.kt` (120 linhas, sem dumps, sem export) | PARCIAL |
| HUD de contadores (FPS·TICs·draws) | `main.cpp:9060` | `EditorTopBar.kt:777-811` | EXISTE |
| Gizmo mover/rodar/escalar (snap, grab-lock, undo) | `ui/Gizmo.cpp:595`; feed `main.cpp:1099-1245` | desenhado pela engine no ramo compose (`main.cpp:10638-10650`); modos `EditorTopBar.kt:388-408` | EXISTE |
| **ÍCONE DO TIC DE SOM na viewport** (altifalante + esfera do raio posicional) | `main.cpp:5526-5597` (`drawAudioGlyph`), chamada única `main.cpp:12528-12536` — no caminho CLÁSSICO | o ramo compose (`main.cpp:10610-10674`) **não chama** o glifo; a bridge não publica nada | **FALTA** — o caso-tipo do «que se perdeu»: o TIC continua seleccionável e agarrável pelo gizmo, mas move-se às cegas |
| Gizmo de LUZ (alcance/cone/seta) — só a luz SELECIONADA | `ui/LightGizmo.h:31+` | `main.cpp:10620-10625` (continua activo) | EXISTE (luz não seleccionada: invisível em ambos) |
| Caixa/frustum da CÂMARA + handles de fov | `ui/CamGizmo.cpp:217` (`drawAll`) | `main.cpp:10615-10619` + handles no feed `main.cpp:1205-1244` | EXISTE |
| «Alinhar câmara à vista» | `main.cpp:12192-12201` | sem `op` na bridge | FALTA |
| Cubo do NPC (desde 1.2.20) | `core/Presets.cpp:285-296` | o cubo é geometria da cena (pass 3D em ambos) | EXISTE |
| Colisores wireframe (desde 1.2.31) + toggle | `ui/ColliderGizmo.h`; `main.cpp:10705-10708` | `main.cpp:10633-10637` + toggle `EditorTopBar.kt:448-457` | EXISTE |
| Anel do pincel de escultura | `ui/TerrainSculpt.cpp:603` | `main.cpp:10653-10662` | EXISTE |
| Orbit/pinch/pan-2-dedos; duplo-toque repõe | `ui/EditorUi.cpp:5649-5771` | `main.cpp:9783-9792` (mesma matemática) | EXISTE |
| PAN de 1 dedo («mãozinha») | `ui/ViewportChrome.cpp:355-364` | sem `op` na bridge | FALTA |
| Tooltip/legenda transitória da ferramenta | `ui/ViewportChrome.cpp:402-416` | só o valor do snap em texto (`EditorTopBar.kt:421-427`) | PARCIAL |
| Criar TIC (menu «+») | `ui/EditorUi.cpp:3906-3994` (17 presets) | `CreateTicDialog.kt:121-299` (catálogo da bridge `EditorBridge.cpp:617-741`, pesquisa + descrições) | EXISTE (melhor) |
| **GESTÃO DE CENAS** (trocar/nova/renomear/duplicar/apagar) | `ui/EditorUi.cpp:4371-4610` (`drawScenesMenu`); motor `main.cpp:2308-2612` | só `saveScene` (`EditorBridge.cpp:1572`); sem UI nem `op` | **FALTA** — ver §6 |
| Menu de ficheiro ≡ (15 itens) | `ui/EditorUi.cpp:3997-4226` | 8 de 15 têm caminho (guardar/undo/redo/duplicar/snap/definições/sair/…) | PARCIAL |
| Exportar para Downloads / Exportar OBJ | `main.cpp:11912-11914` / `11871-11907` | nada | FALTA |
| Colar TIC (clipboard) | `main.cpp:11788-11802` | só `duplicateTic` (`EditorBridge.cpp:1555`) | FALTA |
| **Diálogo de recuperação do auto-save** | `main.cpp:12495-12520` (caminho clássico) | o ramo compose nunca o desenha; sem eco na bridge | **FALTA** (o auto-save em si continua, `main.cpp:5958+`) |
| Modo UI 2D (WYSIWYG + inspector de elemento) | `ui/UiEditor.cpp:160+` | `UiWorkspace.kt:201-750` (Canva; ganha rotação/resize por canto e z-order) | EXISTE |
| Timeline/animação | `ui/Timeline.cpp:174-677` | `AnimationWorkspace.kt:99-723` (ganha faixas de esqueleto, mistura, máquina de estados) | EXISTE (melhor) |
| Editor de script V.ONI | `ui/ScriptEditor.cpp:954` | `ScriptWorkspace.kt:201-691` (falta a lupa-Docs e copiar referência) | EXISTE |
| Workspace de ÁUDIO (gravar mic, waveform, trim) | `ui/AudioWorkspace.cpp:53-88` | `AudioTab.kt:67-235` (misturador 3 buses; SEM gravação por microfone — comentário honesto `AudioTab.kt:8-10`) | PARCIAL |
| Escultura de terreno (pincéis, raio/força/falloff, pintura T3) | `ui/TerrainSculpt.cpp` | `SculptTools` `EditorTopBar.kt:555-639` por `sculptSet` (`EditorBridge.cpp:1495-1528`) | EXISTE |
| Efeitos de cena (transição ao trocar) | `ui/SceneFx.cpp:12` | em Play desenha (`main.cpp:10589`); no editor compose não (sem troca de cena não há transição) | PARCIAL (ver §6) |
| Play | fullscreen + play bar (`main.cpp:6741`; `ui/EditorUi.cpp:5773-5818`) | janela sobreposta 1.2.29 + contorno de diagnóstico 1.2.30 (`EditorOverlay.kt:800-960`) | EXISTE (novo paradigma) |
| Undo/Redo · Snap · Grelha · Guardar · Toast | `main.cpp:707-717`; `ui/ViewportChrome.cpp:367-396`; `main.cpp:11835-11857` | `EditorTopBar.kt:133-138/412-427/431-436/120-122` | EXISTE |
| Diagnóstico (bench, caixa negra, exportar layout, passes, reiniciar renderer) | `ui/SettingsPage.cpp:334-491` | só a aba Desempenho textual (`EditorOverlay.kt:1230-1294`) | FALTA |

**O QUE SE PERDEU** (o C++ tinha; hoje sem caminho alcançável no Compose):
1. **O ícone do TIC de Som na viewport** — o pedido explícito do dono
   (`main.cpp:5526-5597` desenha; a única chamada `main.cpp:12533` fica
   depois do `return` do ramo compose `main.cpp:10673`).
2. **A gestão de cenas** (criar/trocar/renomear/duplicar/apagar) —
   `ui/EditorUi.cpp:4371-4610` e `main.cpp:2432-2612` sem `op` na bridge.
3. **O diálogo de recuperação do auto-save** (`main.cpp:12495-12520`) — com
   o overlay ligado desde o arranque, o pedido nunca aparece.
4. Exportar para Downloads (`main.cpp:11912`) e Exportar OBJ
   (`main.cpp:11871-11907`).
5. Colar TIC do clipboard (`main.cpp:11788-11802`).
6. PAN de 1 dedo (`ui/ViewportChrome.cpp:355-364`) — resta o de 2 dedos.
7. «Alinhar câmara à vista» (`main.cpp:12192-12201`).
8. Gravação de áudio por microfone + waveform (`ui/AudioWorkspace.cpp:88`).
9. Docs V.ONI na UI (`ui/DocsScreen.cpp:64`) e a lupa do editor de script.
10. Multi-seleção e reparent por drag&drop (a UI Compose só reparenta para
    a raiz).
11. O campo de comando da consola (`main.cpp:12268-12295`).
12. O Diagnóstico completo das Definições e o log viewer com dumps.
13. A janela de texto genérica (`ui/TextWindow.cpp:97`).
14. Menores: tooltip da ferramenta, «repor layout», toggles do import
    (`expandNodes`/manter fonte/reconverter — `ui/SettingsPage.cpp:289-305`),
    copiar código/referência V.ONI (`main.cpp:12098-12117`).

**O QUE O COMPOSE TEM A MAIS:** o editor de Diálogos/NPC (falas/opções/
condições + waypoints — `DialogsTab.kt:100-364`, ops `EditorBridge.cpp:
1408/1457`); o Play em janela com aspect configurável; gestão de ficheiros
do projecto (`AssetsPanel.kt:439-508`); animação expandida (esqueleto,
mistura, máquina de estados); Canva com 16 elementos + rotação por gesto;
misturador de áudio de 3 barramentos persistido; toggles «Usar TICs de Luz»
e «Mostrar colisores»; resolução de render da viewport; painel de
desempenho; diálogo «Criar TIC» com pesquisa; o botão «em breve» honesto
para a perspectiva ortográfica da orbit.

**Dúvidas/hipóteses (§0):** as 3 luzes em simultâneo nunca tiveram glifo —
`lightgizmo::draw` desenha só a seleccionada (`ui/LightGizmo.h:31`); se o
dono se lembra de as ver, era o efeito de luz a denunciá-las (HIPÓTESE, sem
medição). A perda do reparent arbitrário é de UI, não de protocolo (a
bridge aceita `parent` — `EditorBridge.cpp:1589-1605`).

## 1. Catálogo de TICs e componentes

**Os 22 kinds de preset** (`core/Presets.h:27-85`): PlayerBody3D,
CharacterBody3D, StaticBody3D, RigidBody3D, Mesh, Audio, WorldEnvironment,
ParticleEmitter, Wind, Rain, Snow, Storm, WeatherController, Terrain,
DirectionalLight, PointLight, SpotLight, Rope, Water, Vegetation, Dialog,
Npc — nomes canónicos EN desde a 1.2.24 com aliases PT que continuam a criar
(`platform/main.cpp:12778-12790`). O catálogo publicado ao diálogo «Criar
TIC» tem **19 presets + o especial «Camera»** (`editor-bridge/EditorBridge.
cpp:617-723`; a câmara nasce por `main.cpp:12759-12772`); os 3 estacionados
não se publicam (`EditorBridge.cpp:688-698`, gate `core/Parked.h`).

**Os componentes registados** (`core/ComponentStore.cpp:24-120`, ordem fixa
= ids do serializer): Transform3D, MeshRenderer, InputMap, BodyComp,
TouchControls, UiCanvas, CameraComp, AnimationPlayer, SkeletonComp,
AudioPlayer, ScriptComp, Environment, Control, UIRoot, ParticleEmitter,
WindTIC, AmbientEnvironment, TerrainComp, Light, ColliderComp, RopeComp,
WaterComp, VegetationComp, DialogComp, NpcComp. A tabela de reflexão da
bridge cobre **23 componentes / 167 propriedades** (`editor-bridge/
ComponentProps.cpp:1679-1720`, `static_assert` por componente em
`:1724-1737`); Transform3D edita-se como secção própria (`EditorBridge.
cpp:303-310`) e UiCanvas é legado não-attachable (`EditorBridge.cpp:
522-525`). Dívida pequena: `Collider` e `RopeComp` não têm entrada em
`kCompMeta` (`EditorBridge.cpp:503-579`) — aparecem no «Adicionar
componente» com nome cru (fallback `:727-739`).

| TIC (preset) | Desenha na viewport (o quê) | Ícone hierarquia | Gizmo | Estado |
|---|---|---|---|---|
| PlayerBody3D / CharacterBody3D | cubo lit 1 u (`core/Presets.cpp:312-339`) | Persona `HierarchyPanel.kt:426` | sim | EXISTE (Character + InputMap + Body cápsula) |
| StaticBody3D | cubo lit + colisor OBB wireframe | Static | sim | EXISTE |
| RigidBody3D | cubo lit + esfera wireframe | Rigid | sim | PLACEHOLDER do solver (sem stacking — `components/BodyComp.h:13-16`) |
| Mesh | esfera primitiva default (`core/Presets.cpp:318-321`) | cubo iso | sim | EXISTE |
| **Audio (Som)** | **NADA no editor activo** — o glifo `main.cpp:5526-5597` só corre no caminho clássico (`main.cpp:12533`) | altifalante `HierarchyPanel.kt:423` | sim (às cegas — seleciona-se pela Hierarquia) | EXISTE o componente (`components/AudioPlayer.h:11-22`); **FALTA o glifo** |
| WorldEnvironment | nada próprio (é o céu/névoa — §4) | sol `HierarchyPanel.kt:424` | sim | EXISTE |
| ParticleEmitter | jorro GPU (editor e Play) — `render/ParticleRenderer.cpp` | partículas | sim | EXISTE |
| Wind | nada (é campo — §5) | vento | sim | EXISTE |
| Rain / Snow / Storm | partículas do MESMO TIC (`core/Presets.cpp:181-198`) + flash do céu no Storm | nuvem+gota | sim | EXISTE |
| WeatherController | nada (controlador; emissor à parte por nome) | nuvem+gota | sim | EXISTE |
| Terrain | chão heightmap em chunks com LOD + splat 4 + anel do pincel (`main.cpp:10653-10662`) | losango genérico (`EditorBridge.cpp:246-264`) | sim (o pincel cede o dedo — `main.cpp:9685-9692`) | EXISTE (T1-T4) |
| Directional/Point/SpotLight | **só a SELECIONADA** — `ui/LightGizmo.h:25-107` (`main.cpp:10623`) | sol na Compose; o C++ não tem case (comentário stale `ui/EditorUi.cpp:531-534`) | sim (o gizmo de transform orienta) | EXISTE a luz real (`components/Light.h:12-44`); FALTA preview das não seleccionadas |
| Rope (Corda) | **NADA — estacionada** (`main.cpp:1566-1569`; passe salta `main.cpp:8814-8827`) | losango | sim (código vivo) | PLACEHOLDER-VIVO (ver §2.4) |
| Water (Água) | **NADA — estacionada** (`main.cpp:1570-1573`; `main.cpp:8659-8676`) | losango | sim | PLACEHOLDER-VIVO (ver §12) |
| Vegetation | **NADA — estacionada** (`main.cpp:1574-1577`; `main.cpp:8455-8472`) | losango | sim | PLACEHOLDER-VIVO |
| Dialog | nada (o painel só aparece em Play — `main.cpp:10531`) | losango na Compose (sem case); Lista no C++ | sim | EXISTE o sistema (§10.5) |
| Npc | cubo lit (1.2.20 — `core/Presets.cpp:287-296`) + esfera trigger r=3 laranja | losango na Compose (sem case); Persona no C++ | sim | EXISTE (§10.3) |
| Camera (especial) | glifo 24 dp sempre + frustum fino e handles de fov **só com selecção** (`ui/CamGizmo.h:97-116`) | câmara | sim (escalar ajusta fov — `ui/CamGizmo.h:56-58`) | EXISTE |

**Os invisíveis — síntese pedida:** o **Som** é o único que perdeu TUDO na
viewport do editor activo (glifo + esfera do raio); as **Luzes** só se
denunciam quando seleccionadas; a **Câmara** tem o glifo mais rico do
editor; o **NPC** ganhou cubo (1.2.20) e esfera de detecção (1.2.31); o
**Trigger** não tem ícone próprio — é uma shape do ColliderComp, visível
pelo wireframe laranja desde a 1.2.31.

**O que significa «estacionada»** (`core/Parked.h:35-37`, desde a 1.2.28 /
R-086): o código fica completo e compilado, mas desligam-se os pontos de
entrada — a camada GL não se regista no boot (`main.cpp:1559-1577`), o
preset sai do catálogo da bridge (`EditorBridge.cpp:694-698`) e do menu C++;
`createTic` por nome/alias e `spawn` V.ONI continuam a criar (o DrawDiag
avisa «componente estacionado» 1× no primeiro draw — `main.cpp:8814-8822`);
cenas antigas carregam sem crash. A física da corda/água **continua a correr**
para cenas com esses componentes (o `PhysicsSystem::tick` não lê `Parked.h`
— `physics/PhysicsSystem.cpp:504-520`). Reativar = trocar 3 `true` por
`false` + repor as 3 linhas do boot/menu (`core/Parked.h:25-27`) — mas a
causa do boot preto que motivou o estacionamento **não foi provada**
(«A CAUSA NÃO PROVADA» no STATE.md §0 1.2.28); reativar sem diagnóstico
pode ressuscitar a regressão no C33 (NÃO VERIFICADO).

## 2. Física

**Arquitectura (provado):** passo fixo 60 Hz com acumulador (`core/Time.h:16`;
consumido `platform/main.cpp:13678-13690`); ordem `PreUpdate → Update →
Physics → PostUpdate → Render` (`core/Tick.h:4-25`); a física só avança em
Play (`PhysicsSystem.h:78`; `main.cpp:9899`). **Os corpos:** o componente é
**`BodyComp`** (`components/BodyComp.h:85`) com `BodyType { Static=0,
Character=1, Rigid=2 }` (`BodyComp.h:25-29`) — `RigidBody3D`/`StaticBody3D`
são nomes de PRESETS, não classes (`core/Presets.h:27-31`). Integração
**Euler semi-implícito** (velocidade primeiro — `physics/PhysicsSystem.cpp:
693-760`, a corda é verlet `:830-835`). Constantes GLOBAIS (não por corpo):
`gravity=18, charSpeed=5, jumpSpeed=7, rigidDamping=6` (`PhysicsSystem.h:
74-78`); `velocity/grounded` são runtime, não serializados (`BodyComp.h:
14-15`). **Não existe API de forças/impulsos** (grep `addForce/applyImpulse`
vazio) — só gravidade, vento por perfis, flutuação e restituição.

| Área | Hoje (ficheiro:linha) | Veredicto |
|---|---|---|
| 4 formas puras (Esfera/AABB/OBB/Cápsula) + SAT 15 eixos | `physics/Shapes.h:26-149` | EXISTE |
| Sweep contínuo TOI+normal (CCD adaptativo ≤8 substeps) | `physics/Shapes.h:160-186`; `Shapes.cpp:312-380` | EXISTE |
| Depenetração MTD | `physics/Shapes.cpp:266-310` | EXISTE |
| `ColliderComp` multi-shape com `trigger` + `mask` por forma | `components/Collider.h:33-89`; consumo `PhysicsSystem.cpp:607-667` | EXISTE (a `mask` só filtra o raycast — ver §6) |
| Heightfield do terreno = repouso VERTICAL (o corpo sobe até à superfície no (x,z)) | `PhysicsSystem.cpp:439-489`; altura `render/TerrainMesh.h:189-200` | PARCIAL — o sweep LATERAL contra a encosta não existe (limite documentado `docs/RELATORIO-TERRENO.md:39-42`) |
| Resposta ao choque: empurra até à superfície + pele + **SLIDE** (4 iterações) | `PhysicsSystem.cpp:28-32,289-352` | EXISTE (estilo `move_and_slide`) |
| `grounded` (normal y>0.6) | `PhysicsSystem.cpp:22,347-349` | PARCIAL (flag; sem probe/coyote) |
| Rigid↔Rigid | `PhysicsSystem.cpp:710` (só contra Static) | PLACEHOLDER — sem solver stacking (declarado `PhysicsSystem.h:6-10`) |
| Character↔Rigid | `PhysicsSystem.cpp:756-760` | PARCIAL — obstáculo sem transferência de momento |
| Triggers + anel de eventos | `PhysicsSystem.cpp:997-1054`; `TriggerEvent` `PhysicsSystem.h:91-105` | EXISTE (o evento regista-se só no MOVER) |
| `hit()/entered()/exited()` na V.ONI (consumíveis 1×) | `voni/VoniRegistry.cpp:516-535`; `VoniEngineHost.cpp:873-913` | EXISTE (sem ponto/normal do contacto) |
| `raycast(x,y,z,dx,dy,dz,dist,máscara)` → NOME do TIC | `VoniEngineHost.cpp:921-1011` | PARCIAL — sem ponto/normal/distância; **não vê o heightfield**; raio espesso em esfera/cápsula |
| Os 4 formatos do gizmo 1.2.31 = as shapes físicas reais | `ui/ColliderGizmo.h:19-21` ↔ `components/Collider.h:35-40` via `shapeBody` (`PhysicsSystem.cpp:133-183`) | EXISTE (gizmo=física, 1:1) |

**O corpo do jogador hoje (provado):** `InputSource` abstracta → `InputMap`
liga fonte → o `PhysicsSystem` resolve por tick a fonte explícita **ou o
`TouchControls` irmão do mesmo TIC** (joystick + botão `jump` + botão
`acao2` — `components/TouchControls.h:23-98`; feed `main.cpp:7209-7258`).
O tick Character: `velocity.x/z = input × charSpeed` **instantâneo (zero
aceleração)**, salto se `grounded`, gravidade, sweep+slide
(`PhysicsSystem.cpp:731-766`); a base de direcção vem da câmara activa ou
do yaw da orbit (`main.cpp:9867-9898`). O **`acao2`** não tem consumidor
nativo — lê-se só pela V.ONI (`VoniEngineHost.cpp:148-157`): é o candidato
natural a «disparar/interagir» num TPS. **Não existe player controller
C++**: sem física, movem TICs os tykers `follow/point/orbit/look`
(`voni/VoniTykers.cpp:338+`, sem colisão) e o NPC (`components/NpcComp.cpp:
91-115`, transform directo + Y do terreno).

**O que FALTA para um CharacterBody (nada disto existe no código):**
andar com aceleração/desaceleração e air-control (`PhysicsSystem.cpp:
747-748` sobrescreve instantâneo) · parâmetros POR CORPO (speed/jump/
gravidade/fricção são globais) · degraus/step offset (um degrau é parede
para o slide) · ground check dedicado com normal exposta · slope limit
com deslize em rampas (o terreno só resolve na vertical) · empurrar
objectos · virar o corpo para a direcção do movimento (a física nunca
escreve `rot` — `PhysicsSystem.cpp:670-683`) · API de forças/impulsos ·
coyote time/salto variável.

**`core/Parked.h` e a física:** o estacionamento desliga render+criação,
não a física — o verlet da corda (`PhysicsSystem.cpp:789-948`), a flutuação
(`:494-580`) e o sway (`:774-787`) continuam a correr para cenas com esses
componentes. A flutuação só se aplica no passo **Rigid** (`:706-708`) — o
Character **não boia** (nadar é trabalho novo).

**Dúvidas/hipóteses (§2):** um TIC-câmara FILHO de um corpo é recomposto
só no Update seguinte ao write-back da física — HIPÓTESE de 1 passo fixo
(≤16,7 ms) de atraso em câmara de 1.ª pessoa (não medido; convém um pin se
o TPS usar hierarquia). `deriveBody` lê só os transform LOCAIS
(`PhysicsSystem.cpp:44-84`) — corpos dentro de hierarquia parecem não ser
suportados (HIPÓTESE: contrato implícito de corpos sempre raiz).

## 3. Câmara

**Duas câmaras distintas (provado):** a **orbit do editor** (`render/
Camera.h/.cpp` — `target/yaw/pitch/dist`, fovY 60°, clamps ±89°, near/far
dinâmicos `Camera.h:59-83`) e a **câmara de JOGO como TIC** — `CameraComp`
com **perspectiva OU ortográfica**, FOV 1..170°, `orthoSize`, uma activa
por cena (`components/CameraComp.h:29-50`; `core/CameraUtil.h:21-35`). Em
Play: `gameView/gameProj` (`ui/CamGizmo.cpp:581-597`), far efectivo =
máximo dono↔mais-longe (`main.cpp:9928-9942`), aspect da janela de Play
1.2.29 (`ui/PlayWindow.h`).

| Modo | Hoje (ficheiro:linha) | Veredicto |
|---|---|---|
| Orbit do editor (1 dedo/pinch/2 dedos; duplo-toque repõe) | `ui/EditorUi.cpp:5649-5771`; `render/Camera.cpp:35-65`; `main.cpp:9845-9862` | EXISTE |
| 1.ª pessoa | por composição: TIC-câmara FILHO do jogador (`core/TransformSystem.h:25-28` compõe pai∘local) | PARCIAL (sem modo dedicado; latência do §2 em aberto) |
| **3.ª pessoa com seguimento** | **campanha 0.12-X (R-055)**: `camrig(d,h[,suav])` + `camdrag(sens)` da V.ONI (`voni/VoniRegistry.cpp:457-475`; motor `voni/VoniTykers.cpp:639-770`): pivô `alvo+h`, offset esférico, **suavização `k=1−e^(−suav·dt)`** (`:709-713`), `limit` clamp da distância, pitch −20..70 FIXO (`:659-660`), 14 pins + mutações (`docs/RELATORIO-0.12-X-CAMRIG.md`) | EXISTE (script-driven) |
| Play sem câmara activa | fallback à orbit de edição CONGELADA (`main.cpp:9945-9962`; contrato `CameraComp.h:12-14`) | EXISTE (honesto, estático) |

**Controlo em Play (provado):** o joystick esquerdo move o Character; o
«olhar» é o **arrasto de qualquer dedo não reclamado**, acumulado em
`g_lookDx/Dy` só em Play (`main.cpp:9735-9772`), consumido apenas pelo hook
`LookDeltaFn` (`main.cpp:5095-5104`) → `camdrag` no passo fixo seguinte.
**Sem script `camdrag`, arrastar o ecrã em Play não mexe câmara nenhuma**
(sem joystick direito dedicado). O `ui/CamGizmo.cpp` é o gizmo do EDITOR
(glifo + frustum de preview + handles de fov + «alinhar à vista») e é onde
vivem também as funções de render de Play.

**O que FALTA para uma câmara TPS:** colisão do braço com paredes (nada
consulta a física para encurtar o braço; o raycast existente não devolve
distância nem vê terreno) · tremor/shake (grep `shake/tremor` = 0) · offset
de ombro (o camrig é orbital puro — `VoniTykers.cpp:697-703`) · mira sobre
o ombro/ADS (sem interpolação de FOV, sem pose de aim) · pitch clamp
configurável (fixo −20..70, «decisão fechada» 0.12-X). O sweep de esfera
puro já existe (`physics/Shapes.h:160-186`) e serve um braço-colisão sem
esperar pelo raycast melhorado.

## 4. WorldEnvironment

**Onde vive o céu (provado):** `render/SkyRenderer.{h,cpp}` — quad
fullscreen desenhado primeiro (`SkyRenderer.cpp:12-22`); gradiente
horizonte→zénite + «tom de chão» abaixo do horizonte (`SkyRenderer.h:
126-139`); sol halo+disco (`:141-150`); lua com 4 fases exactas em posição
oposta ao sol (`:256-292`); estrelas por campo hash 3D (`:188-225`);
nuvens FBM 2 oitavas de value-noise por hash INTEIRO com UV a andar
(`:98-115`); `uThunderFlash` (`SkyRenderer.cpp:241-243`). O achado W-1: sem
`precision highp int;` no fragment (`SkyRenderer.cpp:39`) as nuvens/estrelas
nunca desenhavam no GPU real (provado por píxel no raster W-1 —
`docs/RELATORIO-0.12-Z2-RASTER.md`). A **FONTE ÚNICA WE→params** é
`SkyRenderer::Params::fromEnvironment` (`SkyRenderer.h:531-569`); com
`env==nullptr` há defaults da casa (`:484-486`) — **o céu procedural existe
por defeito, sem WorldEnvironment nenhum**.

**Explícito ou implícito (provado):** o WorldEnvironment é um
**componente `Environment` num TIC** (`components/Environment.h:32-84`,
21 propriedades na reflexão — `ComponentProps.cpp:988-1062`); qualquer
projecto novo nasce com o TIC «Ambiente» implícito (`core/Project.cpp:
114-130`, 1.2.10; verificação 1.2.15 com 9 checks no c33_virtual —
`docs/RELATORIO-1.2.15.md`). **Aparece na Hierarquia** como TIC normal
(ícone sol — `HierarchyPanel.kt:416-429`) e **edita-se no Inspector**:
`tod` 0..24 (dia/noite pela posição do sol — `sunDirFromTime`),
`autoCycle` + velocidade, `cobertura`/`vel. nuvens`, névoa + cor, cores do
céu (sólido ou procedural), estrelas/lua. O clima é o `AmbientEnvironment`
— um CONTROLADOR que configura o `ParticleEmitter` do MESMO TIC
(`components/AmbientEnvironment.h:105-169`; presets Rain/Snow/Storm;
`updateStorm` com flash determinístico `:174-188`; orçamento FPS por EMA
`main.cpp:10154-10156`).

**Comparação com o editor C++ antigo (provado):** o C++ editava as mesmas
props numa secção dedicada (`ui/EditorUi.cpp:2728-2917`) com dropdown
céu sólido↔procedural e hex com swatch. O Compose cobre as 21 props pela
mesma tabela. **O gap real: o HDRI** — o import vivia no navegador do
editor C++ (`main.cpp:2599-2618`, `4787-4889`); na bridge o prop `hdri` é
READ-ONLY (`ComponentProps.cpp:1056-1059`) — **no Compose não se consegue
importar um HDRI**. Nota: `ui/SceneFx.cpp` NÃO é ambiente — são as
transições de cena (ver §6). As golden do clima (chuva/neve/trovoada/fog/
meia-noite — `tests/golden/golden_z2.txt`) provam o nível de píxel NO
RASTER (Mesa), não no C33.

## 5. Vento

**Como funciona (provado):** o `WindTIC` é um campo global — `windAt(pos,t)
= dir × (strength + rajada + ruído)` (`components/WindTIC.h:107-225`):
rajada senoidal com **fase por lugar** (grelha 2 u — `:184-189`), ruído 3D
2 oitavas cujo domínio **viaja** com o vento (`:213-218`); sem rajada/ruído
== `dir×strength` exacto (contrato byte a byte). Os **perfis de física**
(ADR-011, implementado na 1.2.8): tabela `kWindProfiles` por corpo
(folha/árvore/corda/bola; Character FORA por desenho) — o Rigid deriva para
a velocidade do vento (`PhysicsSystem.cpp:383-402`), o Static balança em
mola subamortecida (`:408-433`), editável no Inspector (`ComponentProps.
cpp:546-559`).

**Ligações (provado):** partículas — o campo é replicado no VS
(`render/ParticleShader.h:351-369`; o antigo uniform `uWind` morreu);
vegetação — o VS copia o campo + `uSway`×topness (`render/VegetationShader.
h:12-43`); água — as `waveDirs` nascem do vento no XZ (`components/
WaterComp.h:108-140`); corda — o vento lido ponto a ponto
(`PhysicsSystem.cpp:822-836`). **O céu NÃO está ligado:** as nuvens andam
sempre para `(1, 0.35)` fixo com a velocidade própria do Environment
(`render/SkyRenderer.cpp:67-68`) — são dois ventos desligados entre si.

**O que se edita e o que falta:** a bridge publica **só** `dir`, `força`,
`activo` (`ComponentProps.cpp:1070-1078`) — `gustStrength/gustFreq/
noiseScale/noiseSpeed` existem no componente e no shader mas **não são
editáveis no editor** (a matemática do ADR-011 já está paga; faltam 4
linhas na tabela). Faltam: variação por altura (shear), e ligar as nuvens
ao vento único.

## 6. Cenas, mundos, transições e camadas

**Várias cenas por projecto (provado):** o manifesto `project.goni` guarda
`name/activeScene/scenes[]/settings` (`core/Project.cpp:16-61`). O motor
tem TUDO: `addScene` (`Project.cpp:230-251`), `renameSceneInProject`
(`main.cpp:2481-2509`), `duplicateSceneInProject` com nome Godot-style
«main.001» (`main.cpp:2515-2547`; `ui/EditorUi.cpp:4346-4369`),
`deleteSceneInProject` com 2-toque armado (`main.cpp:2554-2579`;
`ui/EditorUi.h:955-960`) e `doSwitchScene` (`main.cpp:2308-2353`). **No
editor Compose ACTIVO: FALTA TUDO** — a bridge não tem nenhum `op` de cena
(além de `saveScene` — `EditorBridge.cpp:1572`); o menu C++
(`ui/EditorUi.cpp:4371-4610`) está tapado pelo overlay. É a maior lacuna
de fluxo para um TPS multi-nível.

**Mudar de cena em V.ONI (provado):** `nomedacena.transition.for("destino")`
— entrada no registo (`voni/VoniRegistry.cpp:193-196`), padrão no
`runCommand` (`voni/VoniVm.cpp:1745-1758`), hook `main.cpp:2408-2428` →
`loadSceneByName` (`main.cpp:2368-2389`) com transição. Só por NOME e só a
partir da cena actual; há também as acções declarativas de UI
`LoadScene/TransitionScene` (`components/UiCanvas.h:70-72`).

**Mundos:** FALTA o conceito — cenas planas, sem streaming/additive, sem
transporte de estado entre cenas (o `doSwitchScene` nem leva a posição do
jogador).

**Transições (provado):** fade/slide de 0,6 s fixos, quad preto por cima
de tudo, swap no ponto médio (`ui/SceneFx.h:23-53`; `main.cpp:9401-9408`).
FALTA: duração configurável, loading screen com texto/progresso.

**Camadas:**

| Camada de… | Hoje (ficheiro:linha) | Veredicto |
|---|---|---|
| VISIBILIDADE | por TIC individual (`visible/active` — `core/Tic.h:33-35`; olho + `setTicVisible` `EditorBridge.cpp:1229-1240`) | PARCIAL — sem máscara por grupo |
| COLISÃO | `ColliderComp::Shape.mask` u8 0..255 (`components/Collider.h:59`); **só o raycast filtra** (`VoniEngineHost.cpp:978-1002`) — a resolução/triggers NÃO filtram (zero `mask` em `physics/`); sem nomes de camada | PLACEHOLDER |
| RENDER (jogo) | nada | FALTA |
| RENDER (editor) | camadas de sessão grid/gizmos/colisores (`EditorBridge.cpp:1326-1343`) | EXISTE (chrome do editor) |

## 7. V.ONI

**Inventário (FONTE ÚNICA `voni/VoniRegistry.cpp:26+` kEntries; runtime
`voni/VoniVm.cpp:1712-1725` kCommands; espelho gerado `VONI_referencia.md`):**
- **Linguagem:** `central main` · `on moment` · `allmoments` · declarações
  `v++/v#/@+` · `repeat/last/with n+=1` · `every/after` · `when` ·
  `continue/resume` · `exist/notexist` · `and(…) stopand` · `option` ·
  `fn/return` · operadores · tipos.
- **Comandos:** `View P` · `View Object` · `move` · `Import.Animation` ·
  `transition.for` · `Deltatime.Increment` · `Explode.TIC.et/er` ·
  `Search` · `tic.COMPONENTE.campo` (reflexão leitura+escrita) ·
  `destroy` (soft) · `playSound/stopSound` (buses efeitos/música/
  interface) · `dialog/dialogClose` · `attach`.
- **Funções/eventos:** `abs/min/max/clamp/lerp/floor/ceil/round/sqrt/sin/
  cos` (graus) · `random/random_int` · `distance` · `spawn` (devolve TIC) ·
  **`hit/entered/exited`** (física, consumíveis 1×) · `uiPressed` ·
  `dialogoAtivo` · `raycast` (com mask) · `windForce` · `aguaAltura`.
- **Tykers/linkers:** contínuos `follow/look/orbit/copy/map`; pontuais
  `Change/point/colorpars/play/stop/blend/limit/delay`; câmara
  `camrig/camdrag`; `linker(A)to(B)=RF(nome)`.
- **Sandbox:** sem ficheiros/rede/sistema (`voni/Voni.h:18-20`); orçamento
  200000 instruções/tick (`voni/Voni.h:427-428`).

**O que falta para UI e jogo:** eventos de `Slider/Toggle` e foco/fim de
scroll (só `uiPressed` de Button/Menu — `VoniVm.cpp:576-602`); criar/
destruir elementos de UI em Play; **ler input de jogo** (joystick/botões/
teclado — só `lookDelta` existe); temporizadores nomeáveis/canceláveis;
mudar de cena com parâmetros (spawn point/estado transportado);
**guardar/ler estado de jogo** (a V.ONI nem persiste entre reinícios);
posicionar/rodar a câmara directamente e FOV; funções de string (o tipo
`Txt` existe, `len/sub/format/concat` não); aplicar impulsos/forças.

## 8. Editor de código (V.ONI)

**O que serve hoje:** o **Compose** (`ScriptWorkspace.kt` — o overlay esconde
o C++ desde o arranque). Tem: numeração de linhas com gutter que não
desalinhia com wraps (`:346-348,432-457`), realce por regex compatível com
o `VoniHighlight.cpp` (`:459-493`), barra de símbolos `{ } ( ) ; = .` +
«Ocultar teclado» (`:358-367`), tabs de scripts, pesquisa com realce,
picker/criação de `.voni`, variáveis `@+` editáveis ao vivo (`:629-645`) e
**«Verificar»** = `scriptCheck` (`ScriptWorkspaceState.kt:323-338`).
**Sem autocomplete** — o C++ legado tinha `prefixMatch`+skeleton com Tab e
dica (`ui/ScriptEditor.cpp:1349,1638`) e o botão SUBSTITUIR
(`ui/ScriptEditor.cpp:1713-1760`), hoje fora do caminho do utilizador.

**Erros (provado):** o compilador devolve `Error{line 1-based, message,
fixFrom/fixTo}` (`voni/Voni.h:89-112`); a bridge transporta `{line,
message}` (`editor-bridge/ScriptBridge.cpp:90-101,186-192`); o Compose
mostra faixa vermelha «Linha N · mensagem» CLICÁVEL (vai à linha —
`ScriptWorkspace.kt:410-425`) e pinta a linha a warn no gutter (`:448`).
O `fixFrom/fixTo` (o SUBSTITUIR) **não viaja** — perdido na migração, não
removido por decisão visível.

**Ecrã e teclado ao abrir a janela de código (provado):** no Compose usa o
**IME do Android** (BasicTextField + `LocalSoftwareKeyboardController` —
`ScriptWorkspace.kt:341,69`) em `Dialog` fullscreen sem dim com
`SOFT_INPUT_ADJUST_RESIZE` (`:121-140`); o conteúdo encolhe com o IME
(`:148-152`) e **não roda o ecrã** — adapta `compact/tight` em landscape.
No C++ legado o par era «abrir = portrait por JNI + IME; fechar =
landscape» (`main.cpp:5059-5080`) com barra de símbolos 40 dp sobre o IME
(`ui/ScriptEditor.h:26-35`). Para campos curtos e Play existe o **teclado
in-app** desenhado (`ui/EditorUi.h:218-233`; em Play o InputText escreve
ao vivo pelo hook `onInput` DENTRO da janela de Play — `main.cpp:
10532-10559`, `ui/PlayWidgets.cpp:49-65`).

## 9. UI de jogo

**Os kinds (provado):** **15** — Panel, Label, Button, Image, Menu, Card,
Article, VBox, HBox, Joystick, InputText, ScrollVert, Slider, Toggle,
HealthBar (`components/Control.h:55-76`; os 3 últimos da 1.2.22). A base
comum (`Control.h:9-22` + `components/UiCanvas.h:104-124`): pos2D, tamanho,
**âncoras 3×3 + a 10.ª «esticar»** (`ui/UiRuntime.h:42-73`), margens
L/T/R/B, pivô, rotação (graus), `visible`, `opacity` — tudo serializado.

**O desenho (`ui/UiRuntime.cpp:368-697`):** Panel com textura opcional ou
fill sólido; Button fill/moldura 2 px/texto centrado; Image com placeholder
honesto «(sem imagem)»; Menu «label>alvo»; Card com título+separador;
Article multilinha; Slider com trilho e botão; Toggle em pill com botão
QUADRADO; HealthBar moldura+preenchimento clampado. **Botões com imagem:
EXISTE** (textura de fundo — `UiCanvas.h:95-96`). **FALTA no desenho:**
cantos arredondados (o `panelRounded` do UiContext não é usado no jogo),
outline/contorno de texto, gradientes, sombras, 9-slice (a Image estica a
textura crua), fontes custom por projecto (só as do sistema —
`ui/FontAtlas.cpp:13-31`), rich text (só bold/italic por duplo-draw),
listas longas VIRTUAIS (o ScrollVert materializa todos os filhos).

**Input em Play (provado):** InputText com foco + caret + hook `onInput`
que filtra/recusa (`ui/PlayWidgets.cpp:49-105`); ScrollVert drag +
tap-vs-drag (`:166-242`); Slider drag contínuo fora do rect e Toggle
release-no-mesmo-TIC (`:253-388`); joystick = TouchControls por TIC
(`main.cpp:10518-10527`); os painéis de diálogo só reclamam dedos nascidos
dentro (`main.cpp:9517`).

**A aba UI do editor:** paleta Canva com 16 elementos (`UiWorkspace.kt:
108-128`), trilho de camadas com z-order (`:750+`), inspector por reflexão
(31 props — `ComponentProps.cpp:1287-1476+`). **Gizmos na aba UI (provado):
MOVER existe** (drag com snap 8 px — `UiWorkspace.kt:482-518`; WYSIWYG no
C++ `ui/UiEditor.cpp:597-609`); **RODAR existe** (pega de rotação com snap
15° no C++ `ui/UiEditor.cpp:643-657`; `UiWorkspace.kt:557-580`) — nota: o
domínio diverge (C++ −180..180 vs bridge 0..360 — `ComponentProps.cpp:
1454-1462`); **ESCALAR existe** (cantos, min 8 px — `ui/UiEditor.cpp:
626-640`; `UiWorkspace.kt:521-536`); âncoras/esticar editam-se por dropdown
(sem gizmo visual de âncora no canvas). FALTA: o RESET por campo que o C++
tinha (`ui/UiEditor.cpp:1236-1240,1587-1609`).

## 10. Combate e jogo

| Área | O que existe hoje (ficheiro:linha) | Veredicto | O que falta |
|---|---|---|---|
| Armas (espada/escudo/pistola/mira/alcance/projécteis) | **NADA** — greps `arma/weapon/pistola/espada/escudo/projectil/projectile` = 0 no C++ e no Kotlin. Os tijolos existem: `raycast` (`VoniRegistry.cpp:544-550`), `spawn` (`VoniVm.cpp:417-425`), `destroy` soft, `playSound` | FALTA (0%) | Componente arma/munição; projéctil (Rigid+spawn improvisável); mira/crosshair; alcance/dano |
| Vida e dano | A HealthBar é **só widget** (fração 0..1 — `ui/UiRuntime.cpp:683-697`); sem HP lógico, sem dano/morte/respawn (greps gameplay = 0). Os eventos `hit/entered/exited` existem e servem de gatilho scriptado | PLACEHOLDER (eventos sim, sistema não) | Componente Health; pipeline dano→morte→respawn; ligar hit()→HP |
| NPC e IA | `components/NpcComp.{h,cpp}` + passo em Play (`main.cpp:6787-6842`): **waypoints por nome** (≤16), caminhada recta determinística 0.5..6 u/s, loop, Y segue o terreno, **deteção por trigger esfera r=3** → pausa e abre o diálogo ligado 1× por entrada; editor de waypoints na aba Diálogos (`DialogsTab.kt:364`). Sem navmesh/pathfinding/steering (greps = 0; limitação declarada `NpcComp.h:11-15`) | EXISTE (nível 1: patrulha+deteção+diálogo) | Navmesh/A*; evitação; estados (alerta/fuga); combate; animação de andar |
| Portas | Nada de sistema — só o TIC `Porta` do starter aberto por script (`core/Project.cpp:86-110`: `after(2.8) { porta.pos.y = 3.5 }`) | FALTA (demo scriptada) | Componente porta/estado; interacção; chaves |
| Diálogos | **Sistema real (1.2.12):** falas ≤64 com **até 2 opções** — rótulo, destino (ramificação), **condição V.ONI avaliada na hora**, comandos V.ONI ao escolher (`components/DialogComp.h:53-72`); runtime em Play com feed/draw em vidro e botões ≥40 dp (`ui/DialogRuntime.h:46-138`); `dialog/dialogClose/dialogoAtivo` na V.ONI; NPC abre por deteção | EXISTE (sequência+escolhas+condições+comandos) | Áudio por linha (decisão ADR-008 §3); >2 opções; retratos |
| Inventário | **Não existe inventário de jogo** — greps = 0; `docs/INTEGRACAO-INVENTARIO.md` é o inventário de BRANCHES da integração 1.2.4 (confirmado pelo próprio início do doc) | FALTA | Itens; UI de inventário; pickup/drop |
| Guardar/carregar | **Editor completo:** manifesto `project.goni` (nome/cenas/settings), `.goni` grava TODOS os TICs + 24 storages (`core/SceneSerializer.cpp:2637-2702`), autosave 180 s (`core/AutoSave.h:24-49`; o diálogo de recuperação está PERDIDO no compose — §0), Play = sandbox com restauro total (`core/PlaySnapshot.h:68-173`). **Estado de jogo em Play não se grava** | EXISTE (editor) / FALTA (jogo) | Save/load de posições em Play, variáveis V.ONI, inventário futuro |
| Prefabs | O conceito não existe — `duplicateTic` é cópia profunda SEM link (`main.cpp:13229-13240`); presets são a única fábrica | FALTA | Prefab/instância com override |
| Máquina de estados de animação | **Real e básica (ANIM-IMPORT F4):** `AnimTransition{from,to,dur}` serializada (`components/AnimationPlayer.h:141-179`) — dispara **só no FIM de clip «once»**, a primeira da origem ganha, crossfade com tempo contínuo; loop/pingpong nunca disparam; **sem condições/parâmetros** (declarado `AnimationPlayer.h:136-140`). Blend real: `setBlend/crossfade` com peso animado e fade das joints sem correspondência (`:181-229`); curvas Linear/Bezier/Step/Slerp; alvos TRS do TIC + joints + UI | EXISTE (fim-de-clip) | Condições/parâmetros; estados nomeados com grafo; blend trees |

## 11. Procedural

**Terreno — EXISTE (T1-T4, provado):** heightmap GLOBAL partilhado em
**chunks 32×32 com LOD por chunk nos índices** (1/2 e 1/4 dos quads —
`components/TerrainComp.h:20-152`), 1..8×8 chunks; **escultura com 6
pincéis** (Elevar/Baixar/Suavizar/Nivelar/Ruído/Pintar — `ui/TerrainSculpt.
h:69-120`) com falloff cos², carimbos a cada radius/2, 2.º dedo = PINCH do
raio e anel projectado na superfície (`:603`); **undo/redo POR RECT com
orçamento em bytes** (`TerrainSculpt.h:29-32`); **splat 4 camadas** com
peso por vértice (`TerrainComp.h:65-127`); **import de heightmap PNG**
bilinear com amplitude (1.2.19 — `EditorBridge.cpp:1935-1966`); o chão na
física (repouso vertical — §2). No Compose: `SculptTools` +
`terrainHeightmap` (`EditorTopBar.kt:555-639`; `InspectorPanel.kt:1165`).

**Árvores e rochas — FALTA o gerador:** não existe gerador de modelos nem
scatter (greps `scatter/gerar/arvore|tree/rocha|rock` = 0 relevantes). A
«vegetação» é um TIC de **quads 2D instanciados** (capim/arbusto/árvore por
semente, plantio por Inspector num disco, teto 512 instâncias/TIC —
`components/VegetationComp.h:110-211`) — **estacionada desde a 1.2.28**
(§1). Os impostores (billboards para longe) servem apenas meshes de asset
(`assets/ImpostorIndex.h`), não a vegetação.

**Mapas procedurais — FALTA:** não há geração de terreno por noise (só o
pincel Ruído e o import PNG); o `ui/Noise2D.h` de hoje é a textura de ruído
das bordas da UI, não um gerador de mapas; a V.ONI tem `random` mas nenhum
comando de terreno/vegetação.

## 12. Água (estudo)

### 12.1 Como o Unity faz

O **HDRP Water System** (introduzido no 2022.2, estabilizado no 2022 LTS —
unity.com/blog/engine-platform/new-hdrp-water-system-in-2022-lts-and-2023-1)
três tipos de superfície — Pool, River, Ocean/Sea/Lake — com **simulação
multi-banda** (docs.unity3d.com, Water System Overview 14.x); **a espuma
nas margens lê o depth buffer** para aproximar a profundidade (idem, blog);
ondas por bandas de frequência na GPU; reflexo por probes/planar conforme
a qualidade. É um sistema de pipeline alto-nível: não cabe num GLES 3.0,
mas o PRINCÍPIO (espuma por diferença de profundidade) cabe.

### 12.2 Como o Unreal faz

O **Water Plugin** do UE5: corpos de água (ocean/lake/river/river-island)
sobre uma malha de água com **ondas de Gerstner** (wave assets por
frequência/amplitude/direcção); cada corpo cria automaticamente um
**volume de física para flutuação e nado** com a forma e profundidade do
corpo (strayspark.studio, «Ocean and Water Simulation in UE5: From the
Built-In Water Plugin to FFT»); a simulação avançada usa FFT (idem); a
espuma vem da atenuação das ondas/flow; o reflexo por SSR/planar conforme
a qualidade. O PRINCÍPIO transportável: **buoyancy por volume + ondas
Gerstner com espectro por bandas**.

### 12.3 Como o Godot faz

**Não há sistema de água incorporado** — o caminho da comunidade é um
shader num plane: ondas no vertex (somas de senos/Gerstner), **profundidade
lendo DEPTH_TEXTURE + refracção lendo SCREEN_TEXTURE** (tutorial «How To
Create A Water Depth Effect // Godot 4 3D Shader»), espuma por profundidade
e por **compressão das ondas (determinante Jacobiano)** (jettelly.com,
«Making Ocean Foam Follow the Waves in Godot»); demos de água com compute
shaders existem na loja (store.godotengine.org) — fora do alcance GLES 3.0.
O PRINCÍPIO transportável: **shader num plane + espuma por Jacobiano das
ondas (sem depth buffer)**.

### 12.4 Proposta de componente `Water` para o GE8320 (só GLES 3.0)

**As regras do dispositivo (por leitura do repo, não por medição):** o
GE8320 é uma GPU tiled com fill-rate limitado; o projecto já decidiu que
RT (render targets) de reflexo é «o risco maior» (`docs/AGUA-AUDITORIA.md`
§6) e que o raster de referência é o Mesa do hospedeiro. A base JÁ EXISTE
estacionada: `components/WaterComp.h` + `render/WaterRender.cpp` (nível
SIMPLES: 2 senos CPU/GPU com a MESMA fórmula — a «fonte única» da casa —,
Fresnel de céu sem RT, `alphaByDistance` como «profundidade falsa
honesta», flutuação do Rigid, fallback SIMPLES garantido com aviso).

**Proposta por NÍVEIS (a ideia `aguaNivel 0/1/2` da AGUA-AUDITORIA §5,
por projecto):**
- **Nível 0 (SIMPLES — o que hoje existe, reativável):** manter. É o piso
  compatível e o ponto de medição honesto no C33.
- **Nível 1 (NORMAL — o alvo do TPS):** (a) **Gerstner 3-4 ondas no VS**
  (substitui os 2 senos; a fórmula continua replicada CPU (`waveHeightAt`
  para a física/flutuação) e GPU (VS) — o contrato da fonte única mantém-se);
  (b) **espuma por crista** via factor de compressão da Gerstner (o
  Jacobiano do Godot) × ruído em scroll — ZERO depth buffer, barato;
  (c) **espuma de margem** só se o caminho de profundidade do nível 2
  provar-se; (d) absorção por profundidade FALSA melhorada (rampa de cor
  pela distância já existe — `alphaByDistance`); (e) **flutuação estendida
  ao Character** (empuxo controlado pelo input = nado — hoje só Rigid
  boia, `PhysicsSystem.cpp:706-708`).
- **Nível 2 (REALISTA — só com medição):** reflexo planar em RT de meia/
  quartos de resolução renderizado só com o pass opaco (uma cópia da cena,
  sem gizmos/partículas) e espuma de margem por **depth texture** — o
  motor já renderiza a viewport para um FBO (a resolução de render das
  Definições — `settings/SettingsPage.kt:172-220`), pelo que um anexo de
  depth texture é o caminho natural; **ambos os itens entram SOB MEDIDAS
  no C33** (fill-rate e custo da cópia), nunca por defeito.

**Corpos de água:** manter a «pegada» (footprint) actual do TIC como
superfície única; rios/lagos com fluxo e volumes de nado autónomos são
pós-TPS (o modelo do Unreal serve de referência, não de meta).
**Nada disto está implementado** — este parágrafo é desenho, a ordem
prática vive no §15 e cada passo entra com pins e golden re-baselinadas,
como manda a AGUA-AUDITORIA §8.

## 13. Exportar

**O que existe:** a DECISÃO — `docs/adr/ADR-010-exportacao-distribuicao.md`:
exportação in-app AUSENTE por desenho; modelo **pack-player (P1)** — o
ILLUSION é o runtime, o export empacota o `.goni`+assets como payload de um
APK-templato que arranca directo no jogo; **montagem+assinatura SEMPRE no
CI** (nunca no telemóvel); AAB sai do CI por `gradle bundle`; build real no
telemóvel REJEITADO. **Zero código** — os únicos «export» da app são de
logs (`platform/StorageBridge.cpp:117-118,335-340`); greps
`bundletool/zipalign/apksigner/.aab` = 0.

**O APK de hoje NÃO é exportação de jogo:** é a app ILLUSION (editor+
runtime), assinada pelo CI (`release.yml`, secrets `VV_*`; `app/build.
gradle:24-82`, `applicationId vv.goni` fixo, `versionCode 194`, sem
`bundle`, `minifyEnabled false`).

**O que falta:** empacotar `.goni`+assets num payload; flavor pack-player;
ícone/nome PRÓPRIOS por jogo; assinatura de jogos (chaves nunca saem do
CI); AAB (`gradle bundle` + `bundletool`); a splash «Powered by Illusion»
(~1,5 s, dispensável). Nota: o ADR pressupõe um «zip do projecto via SAF»
que não se encontrou no código (só `copyTreeInto` — `VvProjects.java:354`)
— o empacotador de projecto é trabalho prévio ao P1.

## 14. Quadro final «existe / placeholder / falta»

| Área | Veredicto | Base para o TPS |
|---|---|---|
| Editor: painéis núcleo (hierarquia/inspector/consola/assets/animação/script/escultura) | EXISTE | o fluxo de construção funciona |
| Editor: gestão de cenas no Compose | **FALTA** | trava multi-nível (o motor já tem tudo) |
| Editor: glifo do TIC de Som na viewport | **FALTA** | trava a colocação de sons |
| Editor: diálogo de recuperação do autosave | FALTA | risco de perda silenciosa de trabalho |
| Física: corpos/forms/sweep/slide/triggers/eventos | EXISTE | alicerces prontos e pinados |
| Física: locomoção de personagem (aceleração, degraus, rampas, coyote) | **FALTA** | o coração do 1.º corte TPS |
| Física: solver Rigid↔Rigid / forças | PLACEHOLDER / FALTA | projécteis simples dispensam |
| Camadas de colisão (mask na resolução + nomes) | PLACEHOLDER | precisa de fecho antes dos inimigos |
| Raycast (ponto/normal/distância + terreno) | PARCIAL | precisa de fecho antes do hitscan |
| Câmara: jogo como TIC (persp/orto, FOV, hierarquia) | EXISTE | alicerces prontos |
| Câmara: camrig/camdrag com suavização (R-055) | EXISTE | o esqueleto TPS já está provado |
| Câmara: braço com colisão, ombro, shake, aim | **FALTA** | as qualidades de acção |
| Cenas: múltiplas + transição + mudança por V.ONI | EXISTE (motor) | o TPS multi-nível é viável |
| Mundos/streaming | FALTA | fora do 1.º corte |
| V.ONI: eventos física/som/spawn/reflexão/diálogo | EXISTE | a cola do jogo |
| V.ONI: input de jogo, save state, strings | FALTA | cortes sucessivos |
| UI de jogo: 15 kinds + âncoras + input em Play | EXISTE | HUD suficiente |
| UI de jogo: 9-slice, gradientes, outline, listas virtuais | FALTA | cosmético, adia-se |
| Diálogos ramificados com condições | EXISTE | narrativa pronta |
| NPC nível 1 (patrulha/deteção/diálogo) | EXISTE | base do inimigo |
| IA: navmesh/A*/estados | FALTA | inimigo TPS pede estados primeiro |
| Armas / vida / dano | **FALTA** / PLACEHOLDER | o 2.º corte TPS |
| Inventário / prefabs / portas | FALTA | pós-TPS |
| FSM de animação (fim-de-clip + blend) | EXISTE (básica) | morte/salto animáveis já |
| Terreno (chunks/LOD/pincéis/splat/import) | EXISTE | níveis ao alcance do dono |
| Árvores/rochas geradas, scatter, mapas procedurais | FALTA | pós-TPS |
| Céu/clima/vento | EXISTE (nuvens desligadas do vento) | atmosfera pronta |
| Água/vegetação/corda | PLACEHOLDER (estacionadas) | reativação é decisão do dono |
| Exportar jogo (APK/AAB) | FALTA (ADR pronto) | o fecho da linha TPS |

## 15. Proposta de ordem de implementação para o TPS

Regras por release (as da casa): pequena, com pins na suíte e mutação
colada (R-NNN), STATE.md/CODEMAP no mesmo commit, APK assinado no CI,
**sem tocar no caminho de boot**; água/vegetação/corda continuam
estacionadas até decisão expressa do dono; o C33 valida por PRINT no fim de
cada release (a lista de verificação é o roteiro do print).

**1.3.0 — O fluxo de níveis + o glifo do Som** (fecha as duas regressões
que travam o TPS; zero física nova)
- Ops de cena na bridge + UI Compose: criar/renomear/duplicar/apagar/
  trocar, espelhando as fontes puras que JÁ existem (`ui/EditorUi.h:955-
  960`; `main.cpp:2308-2612`) — e o diálogo de recuperação do autosave com
  eco na bridge (`main.cpp:12495-12520`).
- O glifo do TIC de Som chamado no ramo compose (`drawAudioGlyph` —
  `main.cpp:5526-5597`; chamar junto de `main.cpp:10620-10637`).
- *C33:* criar/gravar/abrir cena nova pelo Compose; trocar de cena em Play
  por `transition.for` com fade; duplicar e apagar cena (2.º toque);
  glifo do altifalante + esfera do raio visíveis e arrastáveis pelo gizmo.

**1.3.1 — O CharacterBody de jogo**
- Aceleração/desaceleração + parâmetros POR CORPO (speed/jump/gravidade/
  fricção — hoje globais `PhysicsSystem.h:74-78`); step offset (degraus);
  ground probe + normal exposta + coyote; rotação do corpo para a direcção
  do movimento; slope limit com sweep lateral contra o terreno (limite
  documentado do `RELATORIO-TERRENO.md`).
- *C33:* andar com arranque/frenagem visíveis; subir degraus de 0,3 u sem
  saltar; rampa de 30° sem tremer; saltar com coyote; parâmetros por corpo
  no Inspector de dois jogadores diferentes.

**1.3.2 — A câmara TPS**
- Braço com colisão (sweep de esfera para trás — `physics/Shapes.h:160-
  186` já serve); offset de ombro; tremor com decaimento; clamp de pitch
  configurável (o fixo −20..70 abre-se); aim (interpolação de FOV + pose).
- *C33:* a câmara encosta à parede e nunca entra nela; mira aproxima o
  FOV; o tremor do disparo decai; o clamp editável respeita o gosto do dono.

**1.3.3 — O combate base: vida, dano e hitscan**
- Componente **Health** (HP/morrer/respawn + eventos V.ONI); `raycast`
  melhorado (devolve ponto/normal/distância e vê o heightfield); ligação
  `hit()`→dano por script (o gatilho já existe); munição simples como
  variável V.ONI no 1.º corte; crosshair (Button/Label na UI de jogo) +
  marcador de acerto.
- *C33:* um alvo perde HP com cada tiro e morre; a bala acerta a parede
  (e o chão em rampa) ao alcance configurado; o crosshair e o marcador
  aparecem no sítio; a HealthBar da UI liga-se ao HealthComp.

**1.3.4 — O inimigo com estados**
- `NpcComp` ganha a máquina (patrulha→perseguir→atacar→fugir), linha de
  visão pelo raycast novo, dano ao jogador, morte com animação (as
  transições fim-de-clip já existem — `AnimationPlayer.h:141-179`).
- *C33:* o NPC patrulha os waypoints, persegue ao ver o jogador, ataca à
  distância configurada e morre com a animação; o editor de waypoints
  (aba Diálogos) continua a funcionar.

**1.3.5 — Camadas de colisão nomeadas + o HUD completo**
- A física filtra por `mask` na resolução e nos triggers (hoje só o
  raycast filtra); nomes de camada no manifesto do projecto; a bala ignora
  o atirador; HUD: contador de munição, pausa, vinheta de dano.
- *C33:* o jogador não colide com a camada «gatilho»; o tiro atravessa o
  aliado e pára no inimigo; o HUD completo em 1600×720.

**1.3.6 — Guardar e continuar**
- Save state de jogo em Play (variáveis V.ONI + Health + posições dos
  TICs marcados) para ficheiro do projecto; morte/respawn; checkpoint por
  cena (a transição já existe).
- *C33:* gravar, sair, reabrir e continuar do checkpoint; as variáveis
  V.ONI persistem; o autosave do editor não interfere.

**1.3.7 — O arsenal**
- Projéctil físico (Rigid + `spawn`, com vida útil e pooling); espada
  (janela de golpe com teste de overlap das shapes); escudo (estado de
  bloqueio); granadas (exigem a API de impulsos — entra aqui).
- *C33:* pistola hitscan e projéctil visível lado a lado; a espada acerta
  à distância de braço; o escudo bloqueia o projéctil; a granada salta.

**1.3.8 — A exportação P1 (ADR-010)**
- O pack-player no CI: payload `.goni`+assets, ícone/nome do jogo,
  assinatura, splash dispensável; AAB no fecho.
- *C33:* instalar o APK do jogo-modelo num telefone limpo; arranca direto
  no 1.º nível; o editor ILLUSION continua intacto ao lado.

**Depois do TPS:** o **FPS** é o TPS com a câmara presa à cabeça (a
composição por hierarquia já é possível — §3; falta esconder o corpo e o
latência-check do §2); a **corrida** pede veículos (ADR-008 P2, já na
fila do STATE §3) e só depois disso as pistas.

**O que NÃO entra na fila TPS** (decisão proposta, sujeita ao dono):
inventário, prefabs, portas, navmesh, mundos/streaming, geração
procedural de árvores/rochas, reflexos de água (nível 2), listas
virtuais de UI, multi-seleção no editor.
