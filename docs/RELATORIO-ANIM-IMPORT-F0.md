# RELATORIO-ANIM-IMPORT-F0.md — a FASE 0: a AUDITORIA

Campanha ANIM-IMPORT · Fase 0 (auditoria, ZERO código) · 2026-11-30 ·
base: `main` @ `d84a00c` (vc 142 · 1.2.1 · o último run do `release.yml`
no `main` está VERDE, confirmado pela API antes de escrever este
ficheiro).

> O pedido do dono: auditar skinning, esqueleto e importadores;
> prioridade GLB/glTF completo; depois FBX (binário e ASCII) documentando
> limites; importação de animação separada e retargeting básico;
> esqueleto e AnimationPlayer com UI (lista de clips, timeline,
> blend/transição, estados). Esta fase NÃO mexe em código — só a tabela
> existe/parcial/não-existe com ficheiro:linha e o plano de fases à
> espera do CONTINUAR do dono. A verdade é o código; cada linha abaixo
> foi lida na árvore @ d84a00c.

## §1 A tabela — existe / parcial / não existe

Legenda: **E**=existe · **P**=parcial · **N**=não existe. Os pins citados
estão na suíte `tests/` (o CI corre `test_core` verde no `main`).

### Importadores

| # | Sistema | Estado | Evidência (ficheiro:linha) |
|---|---------|--------|-----------------------------|
| 1 | GLB (contentor binário, chunks JSON+BIN) | E | `app/src/main/cpp/assets/GltfImporter.h:266-268` (`parseGlb`) · pins `tests/test_import_gltf.cpp:169,496` |
| 2 | .gltf (JSON + buffers externos/data-URI/streaming por ranges) | E | `GltfImporter.h:260-264` · `GltfImporter.cpp:444-469` · pins `test_import_gltf.cpp:347,400` |
| 3 | Malhas: POSITION/NORMAL/TEXCOORD_0/índices u8-u16-u32/não-indexado/stride | E | `GltfImporter.h:8-14` · `GltfImporter.cpp:1080-1118` · pin `test_import_gltf.cpp:219` |
| 4 | Materiais PBR completos (4 factors, alphaMode/cutoff, doubleSided, 5 slots de textura, KHR_texture_transform, samplers) | E | `GltfImporter.h:62-111` · `.cpp:688-698` · uniforms no shader `render/Material.cpp:26,47,71,76-78` · fecho 0.11-M (`BACKLOG.md:44`) |
| 5 | Esqueleto importado (skins: joints + inverseBindMatrices, pais-primeiro) | E | `GltfImporter.cpp:1548-1643` · pin `tests/test_skin.cpp:168` |
| 6 | Skinning (JOINTS_0/WEIGHTS_0 4 influências; UBO 128 bones no VS) | E | `GltfImporter.cpp:1119-1148` · `components/SkeletonComp.h:53` (cap 128) · `render/Material.cpp:36-66` (UBO `uBones`+`uSkin`) · `platform/main.cpp:6843-6848,6985-6989` (matrizes por frame) · pins `test_skin.cpp:200,304,321` |
| 7 | Clips (channels/samplers; LINEAR/STEP/CUBICSPLINE→beziers; rotação por SLERP) | E | `GltfImporter.cpp:1429-1434` · `assets/GltfAnim.h:31-41` · pins `tests/test_gltfanim.cpp:162-412`, `test_fase3_skeleton.cpp:217-317` |
| 8 | Anexação ao TIC no import (skin→SkeletonComp; clips→AnimationPlayer) | E | `platform/main.cpp:5280-5322` (o caminho legado parseia; o convertido lê o .gm irmão) · `assets/GltfAnim.cpp:113,259,309` |
| 9 | Morph targets / blend shapes | N | zero leitura de `targets` no parser (o parse ignora; ver o aviso §3) |
| 10 | Câmaras e luzes glTF | N | zero parse de `cameras`/`lights` em `GltfImporter.cpp` |
| 11 | Draco / meshopt / KTX2 / quantização | N (recusa CLARA) | `GltfImporter.cpp:403-442` (deteta `extensionsRequired` e diz qual falta) |
| 12 | Sparse accessors | N (recusa CLARA) | `GltfImporter.cpp:926` («sparse não suportado») |
| 13 | Modelo COM PELE acima de 65535 vértices no caminho streaming | P | `GltfImporter.cpp:1152-1176` (erro honesto «BACKLOG 0.10-A») · `BACKLOG.md:47` itens (1) e (3) POR FAZER |
| 14 | Clips no import EXPANDIDO (por nós/peças) | P | `BACKLOG.md:47` item (2) POR FAZER — os clips ficam só no import fundido |
| 15 | Texturas externas JPEG (mime não-PNG) | P | `assets/GltfTextures.h:13-15` (slot fica vazio, sem falha) — só PNG |
| 16 | OBJ (v/vt/vn/f, grupos, streaming linha-a-linha) | E com limites | `assets/ObjImporter.h:4-22` — SEM MTL, teto u16, gigantes com dívida declarada (`BACKLOG.md:48`) |
| 17 | FBX binário | N | zero código FBX no repo · `platform/FileApi.cpp:91-99` (kind 0) · toque = erro claro «formato não suportado ainda» (`FileApi.cpp:234-236`, pin `tests/test_browser.cpp:88`) |
| 18 | FBX ASCII | N | idem 17 |
| 19 | Import de animação SEPARADA (ficheiro só-clips aplicado a esqueleto existente) | N | `assets/AssetConverter.cpp:829` recusa «glTF sem meshes» — os clips só entram ARRASTADOS pelo modelo (`main.cpp:5280-5322`) |
| 20 | Retargeting básico | N | única menção: `docs/arquivo/RELATORIO-0.11-T-ABERTURA.md:86` (gatilho futuro, ZERO código) |

### Esqueleto e AnimationPlayer (core)

| # | Sistema | Estado | Evidência (ficheiro:linha) |
|---|---------|--------|-----------------------------|
| 21 | SkeletonComp (joints com TRS local + TRS de bind + IBM; .goni) | E | `components/SkeletonComp.h:31-66` · pin `test_skin.cpp:377` (roundtrip) |
| 22 | AnimationPlayer (clips nomeados; once/loop/ping-pong; speed; 9 alvos de track; 4 curvas) | E | `components/AnimationPlayer.h:42-126` · pins `tests/test_anim.cpp:57-592` |
| 23 | Blend e crossfade (manual com peso; automático com tempo contínuo; fade de joints sem par para o BIND) | E | `AnimationPlayer.h:160-205` · pins `tests/test_blend.cpp:69-237` |
| 24 | Máquina de ESTADOS de animação (estados + transições com condições) | N | zero ocorrência de máquina de estados/BlendTree em `app/src/main/cpp` (grep em 2026-11-30) |
| 25 | AnimationSystem (tick Update; skinned cull com frustum) | E | `core/AnimationSystem.h:15-50` · fecho 0.11-T 3.5a (`BACKLOG.md:45`) |
| 26 | V.ONI play/stop/blend (script manda no player) | E | fecho 0.11-S FASE 3 (`BACKLOG.md:46`) · pin `test_fase3_skeleton.cpp:433` |
| 27 | Timeline C++ (lista de clips, scrub, keys, curvas, slider de blend, botão fade, preview com sandbox) | E (só editor C++) | `ui/Timeline.h:2-36,65-74` · `ui/Timeline.cpp:155,273,587` · pins `tests/test_timeline.cpp:106-364` |
| 28 | UI Compose de animação (clips/timeline/blend/estados) | N | `editor-bridge/EditorBridge.h` SEM comando de animação (grep zero) · Inspector Compose read-only: `EditorBridge.cpp:315-325` («a tocar»/tempo/nº de clips) · a aba Animação do Compose é SÓ-LEITURA com a nota honesta «a edição de keyframes chega (…) a timeline do editor C++ continua disponível» (`java/vv/goni/editor/ConsolePanel.kt:225-262`) · com o overlay Compose ligado o chrome C++ (timeline incluída) NÃO desenha (`platform/main.cpp:8609`) |
| 29 | UI Compose de esqueleto (ver/editar joints) | N | `EditorBridge.cpp:455-456` (só o cabeçalho «Esqueleto (import)») |
| 30 | Import de ficheiros pela UI Compose (browser→fsImport→pipeline) | E | `java/vv/goni/editor/AssetsPanel.kt:997-1001` · `EditorBridge.cpp:1551-1588` |

### Robustez e identidade (o chão das fases seguintes)

| # | Sistema | Estado | Evidência (ficheiro:linha) |
|---|---------|--------|-----------------------------|
| 31 | Capturador de crashes permanente (dump legível, release incluída) | E | `platform/CrashHandler.h:2-17` · `install` em `CrashHandler.h:23` |
| 32 | Protecção do decode do snapshot (protocolo 2) | E | `java/vv/goni/editor/EditorClient.kt:243-257` (poll inteiro dentro de try/catch; ponte caída = «bridge indisponível») · decode 100% `opt*` com defaults `EditorClient.kt:337-424` |
| 33 | Chaves únicas nas listas Compose | P | com chave: `HierarchyPanel.kt:132`, `AssetsPanel.kt:600-609,989`, `AddComponentDialog.kt:121`, `CreateTicDialog.kt:120`, `ProjectManagerActivity.kt:638` · SEM chave: `ConsolePanel.kt:163` (`items(lines)`) |
| 34 | %d com Float | sem ocorrência | o padrão da casa: `OverlayDiagnostics.kt:116-121` (%d só com Int; Float sempre %.1f) — regra registada para o código novo (§5) |
| 35 | Vocabulário visual do Hub (vidro fino + safira; nada cortado) | E | `java/vv/goni/editor/IllusionTheme.kt:30-87` (`sapphire` 39-42 · `glass/glassBorder` 73-75 · `hubScrim*` 81-83 · o gate `theme_hex_check.py` aferra os hex fora do tema) |

## §2 Provado vs hipótese

- **PROVADO (CI, pins, código lido)**: tudo o que a tabela marca E —
  a suíte corre verde no `main` (o último run do `release.yml` @
  `d84a00c` está VERDE, confirmado pela API do GitHub nesta data) e os
  pins citados existem linha a linha nos ficheiros citados.
- **HIPÓTESE / NÃO VERIFICADO em ecrã real**: tudo o que toca o C33
  real — a timeline C++ em uso, o skinning no GPU do dispositivo, o
  desempenho de 128 bones, a aba Animação do Compose. A regra da casa
  (STATE.md §5/§7) manda: as screenshots e o sign-off do device são do
  dono. Esta Fase 0 não mexe em código — nada novo há a verificar em
  ecrã; o que a tabela afirma é leitura de código + CI, não render.

## §3 Avisos de formatos e funcionalidades NÃO suportados (hoje)

- **FBX (binário e ASCII)**: não suportado — o ficheiro aparece no
  browser e o toque devolve «formato não suportado ainda»
  (`FileApi.cpp:234-236`).
- **glTF**: Draco/EXT_meshopt/KTX2/KHR_mesh_quantization recusados com
  erro que nomeia a extensão (`GltfImporter.cpp:403-442`); sparse
  accessors recusados (`.cpp:926`); morph targets, câmaras e luzes são
  ignorados pelo parse (silêncio — a F1 acrescenta o aviso honesto no
  import); só TEXCOORD_0 e sem COLOR_0 (`GltfImporter.h:9-14`);
  texturas não-PNG ficam sem slot (`GltfTextures.h:13-15`); rig acima de
  128 joints entra TRUNCADO com log honesto (`GltfAnim.cpp:275-282`);
  modelo com pele acima de 65535 vértices recusado no streaming
  (`GltfImporter.cpp:1152-1176`); primitivas que não o modo TRIANGLES
  ficam fora (`GltfImporter.h:11-12`).
- **OBJ**: sem MTL (o material fica como NOME), teto de 65535 vértices
  únicos, e o parse de gigantes sem teto é dívida declarada
  (`ObjImporter.h:16-22`, `BACKLOG.md:48`).
- **Animação separada/retargeting**: não existe caminho — ver §1 #19/#20.

## §4 O plano de fases (à espera do CONTINUAR do dono)

- **F1 · GLB/glTF completo**: fechar os P da tabela — (a) o conversor
  streaming escreve ossos+pesos nos blocos (0.10-A item 1: skin acima de
  65535 vértices); (b) clips também no import expandido (0.10-A item
  2); (c) os avisos honestos de morph targets/câmaras/luzes/jpeg no
  import (toast/consola, nunca silêncio). Sem cenas de demonstração.
- **F2 · FBX binário 7.x + ASCII**: um subset REAL documentado (malha,
  material por nome, skin, clips quando presentes) com os limites
  escritos no ficheiro de formato; o que não entrar mantém o aviso
  «formato não suportado ainda». Risco declarado: FBX é um formato
  fechado e vasto — o subset é a aposta honesta.
- **F3 · Animação separada + retargeting básico**: .glb/.gltf sem
  malhas deixa de ser recusado — aplica os clips ao esqueleto do TIC
  seleccionado por NOME de joint; retarget básico por mapeamento de
  nomes; joints não mapeados avisados, nunca ignorados em silêncio.
- **F4 · Esqueleto/AnimationPlayer na UI Compose**: protocolo aditivo
  (v3) na bridge — clips/timeline/blend/estados no snapshot + comandos;
  a UI Compose no vocabulário do Hub (vidro fino, safira, nada cortado);
  estados = máquina simples com transições por tempo/conclusão. O que
  não fechar fica desactivado com «em breve».
- Cada fase: UM commit; STATE.md no mesmo commit (a regra §6); gates
  verdes antes do push; pins novos por sistema; nada declarado
  concluído sem a screenshot real do C33 (a regra do dono — §5).

## §5 As regras do dono registadas para as fases de código

1. `runCatching` em toda a UI nova (Kotlin); o capturador de crashes
   (`CrashHandler.cpp`) NÃO se toca — mantém-se.
2. Chaves únicas nas listas (todo `items`/`LazyColumn` com `key` — o
   padrão `HierarchyPanel.kt:132`).
3. Proibido `%d` com Float (o padrão é `OverlayDiagnostics.kt:116-121`:
   `%d` só com Int, `%.1f` com Float).
4. A decodificação do snapshot fica protegida (o padrão
   `EditorClient.kt:243-257` + `opt*` com defaults).
5. O que ainda não funcionar aparece desactivado com «em breve» —
   nunca um botão morto sem explicação.
6. Sem cenas de demonstração: sistemas reais e utilizáveis no editor.
7. Nada declarado concluído sem screenshot real do C33; provado e
   hipótese sempre separados (o padrão §2 dos RELATORIOs da casa).
