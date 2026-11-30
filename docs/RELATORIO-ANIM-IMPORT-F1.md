# RELATORIO-ANIM-IMPORT-F1.md — a FASE 1: GLB/glTF COMPLETO

Campanha ANIM-IMPORT · Fase 1 · 2026-11-30 · base: a `fase/anim-import-1.2.2-f1`
sobre `c33-assets-elegen-1.2.2` @ `8ae3ebd` (vc 158 · versionName 1.2.2) →
**versionCode 159** no mesmo commit. A Fase 0 (a auditoria confirmada pelo
dono) vive em `RELATORIO-ANIM-IMPORT-F0-1.2.2.md`.

> O pedido do dono (a prioridade 1): «GLB/glTF completo — meshes,
> materiais, esqueleto, skinning, animation clips». Esta F1 fecha o
> BACKLOG 0.10-A: a pele no conversor STREAMING (o item (1) — o modelo
> com pele acima de 65535 vérticos ENTRA em vez de falhar), os clips no
> import EXPANDIDO (o item (2) — o .gm deixa de ficar órfão), cura um
> bug latente de REMAP dos JOINTS_0 e cala o silêncio: morph targets,
> câmaras, luzes e jpeg dizem-se no log e no toast. Sem cenas de
> demonstração — o conversor real, o import real, pins no CI.

## §1 O que entrou (ficheiro:linha)

### (a) A PELE no conversor streaming — BACKLOG 0.10-A (1)

- **O corte lê a pele por primitiva**: `GltfImporter.h:181-190` (o
  `GltfPrimRef` ganha `jntAcc/wgtAcc` — os accessors de JOINTS_0/WEIGHTS_0
  colhidos no parse streaming `GltfImporter.cpp:1305-1316`); a resolução
  e validação na construção de tarefas: `GmeshV3Stream.cpp` (TaskCtx
  `jnt/wgt/hasSkin/jointRemap`; JOINTS_0 VEC4 u8/u16 + WEIGHTS_0 VEC4
  f32; primitiva com pele MALFORMADA entra estática com W — nunca mata).
- **O bloco nasce com pele**: `BlockOut.bones/weights`
  (4+4 por vértice da pool), o corte empurra-os no vértice fresco, o
  `flush` ordena-os COM a pool, e o `TempStore::append` serializa o
  blob no layout FINAL (32 B de pos/nrm/uv + 4 B de joints u8 + 16 B de
  weights f32 = stride 52 — o MESMO layout do `writeGMesh` de sempre).
- **O meta declara-a**: `kAttrBones/kAttrU8` + `kAttrWeights/kAttrF32`
  após pos/nrm/uv, `attrCount=5`, `kGmeshV3FlagSkinned` no bit 0 — o
  LEITOR de produção (`readGMeshV3Block` em GOwnFormats.cpp:1582-1636)
  já materializava `skinJoints/skinWeights` deste layout e o RUNTIME
  (`BlockMesh.cpp:746-758`) já fazia `createSkinned` por bloco: só
  faltava o PRODUTOR. O `dataSize` da tabela usa o stride (52/32).
- **A verificação compara a pele bit a bit** (`verifySink`): joints
  remapeados e weights crus têm de voltar IGUAIS do ficheiro.
- **O LOD leva a pele**: `blockLodFromBlob` decodifica o stride 52,
  decima com `gmeshDecimateHalf` COM bones/weights (o vértice soldo
  leva os SEUS) e serializa a cauda GLOD no MESMO layout.
- **O fallback pele→merge MORRE**: `AssetConverter.cpp:801-816` — o
  re-parse «caminho de sempre» que prendia o modelo com pele no teto
  de 65535 do merge é agora uma linha de log do backlog fechado. O
  teto continua honesto no caminho fundido SEM fonte de bin
  (multi-buffer .gltf) com a mensagem atualizada (aponta a CURA:
  exporta com UM .bin ou GLB).

### (b) O REMAP dos JOINTS_0 — o bug latente CURADO

- **A causa**: os valores de JOINTS_0 indexam a ordem ORIGINAL do array
  «joints» do glTF; o esqueleto (`gltfAttachSkin`) vive na ordem
  REORDENADA pais-primeiro (a composição iterativa do
  `computeSkinMatrices`). Um glTF cujo array declara o FILHO primeiro
  fazia os vértices apontarem o joint ERRADO — invisível nos testes
  porque os exporters escrevem pais-primeiro (a fixture do
  test_skin.cpp também).
- **A cura (o MESMO mapa nos dois caminhos)**:
  `GltfSkin::origToJoint` (construído no parse junto à reordenação,
  `GltfImporter.cpp` — o passe final); o MERGE remapeia `md.skinJoints`
  em passe único pós-skins; o STREAMING remapeia no corte
  (`jointRemap` no TaskCtx — o valor vira o índice do esqueleto; fora
  do mapa → 0xFF e o runtime ignora o peso, o contrato do
  `skinVertex`). As PEÇAS levam o `model.skins` consigo
  (`convertGltfToV3Nodes`) — o remap idêntico por peça.

### (c) O ATTACH do .gm no import EXPANDIDO — BACKLOG 0.10-A (2)

- `gltfExpandAttachAnim` (`GltfInstantiate.h/.cpp`): percorre os TICs
  criados, escolhe o TIC da PEÇA SKINADA (o callback lê o BlockMesh/meta
  do `.gmesh`) e ata o esqueleto+clips pelo `attachGAnim` — o MESMO
  código do apply do merge. Sem peça skinada: os clips do root vão ao 1.º
  TIC válido.
- O FINALIZE do main chama-o (`expandJobFinalize` — o job guarda o
  `out.anim`; o log diz o TIC alvo; o toast «clips importados»); a
  linha antiga do conversor «SEM attach» morre — agora diz que o attach
  corre no finalize.

### (d) O modelo MISTO — a regra «skin parcial não vale nada» PRESERVADA

- Um modelo COM skins onde alguma primitiva fica sem JOINTS_0/WEIGHTS_0
  válidos entra ESTÁTICO no import fundido (o meta do v3 é por FICHEIRO;
  pesos a zero COLLAPSARIAM os vértices estáticos no shader — a prova é
  o próprio `Material.cpp` `mat4 b = Σ uBones[j]·w` com Σ=0). O aviso é
  CLARO: uma linha no log + `Stats::mixedSkin` + o sufixo do toast do
  main. O import EXPANDIDO resolve o misto POR PEÇA (cada peça tem o SEU
  ficheiro/meta — a peça skinada fica skinada).

### (e) Os AVISOS honestos — o §3 da auditoria F0 calado para sempre

- **A contagem no parse** (cedo — um glTF que morre por «sem triângulos»
  ainda diz o que ignora): `GltfModel::morphPrims/cameras/lights`
  (GltfImporter.cpp — um passe de JSON leve).
- **O aviso no conversor**: uma linha `elog::warn` por funcionalidade
  (morph targets / câmaras / luzes KHR_lights_punctual) +
  `Stats::formatWarn`; o passe de texturas loga UMA LINHA POR textura
  fora (mime não-PNG com o mime e a uri, irmão ausente, decode falhou)
  — antes contava em silêncio.
- **O toast do main** (`importJobFinish`): o sufixo «· pele fora (N prim
  mista; expande por nós)» e «· N funcionalidade(s) glTF fora (log)».

## §2 Os pins (o CI afere; a suíte local 5 F1 novos + o 21.7 reescrito)

- `safstream_pele_grande_entra_com_pele_em_blocos`
  (test_gmeshv3stream.cpp) — o pin ERA a mensagem do backlog; agora é o
  CONTRÁRIO: o dragão de 70 000 vértices skinados IMPORTA — meta
  skinada/5 atributos/stride 52/2+ blocos, o bloco materializa
  skinJoints 4/vértice (todos no «pai»), o .gm com 2 joints + o clip
  «abracar», `verificado=1`, e NUNCA a mensagem antiga.
- `f1_remap_dos_joints_no_streaming_pele_fora_de_ordem` — o glTF com
  joints [2,1]: `origToJoint={1,0}`, o merge materializa 1/0/1 (não os
  crus 0/1/0), os BLOCOS do streaming idem, o .gm pais-primeiro.
- `f1_modelo_misto_a_pele_fica_fora_com_aviso` — o misto entra
  ESTÁTICO (flags 0, 3 atributos, stride 32) + `mixedSkin=1` + a linha
  «MISTO» no log + o .gm continua.
- `f1_expandido_anexa_o_gm_a_peca_skinada` — o expand da peça «corpo»:
  meta skinada+piece, o attach no TIC da peça (SkeletonComp 2 joints +
  AnimationPlayer com o clip «abracar» em track JointRot do «filho»), e
  a linha «SEM attach» morreu.
- `f1_avisos_honestos_morph_cameras_luzes` — 2 prims com targets + 2
  câmaras + 2 luzes: `morphPrims=2/cameras=2/lights=2`, o formatWarn=6,
  as três linhas no log.
- `skin_remap_joints_declarados_fora_de_ordem` (test_skin.cpp) — o
  remap ao nível do PARSE (o patch da fixture com joints [2,1] +
  `origToJoint` + skinJoints remapeados).
- O `c33_virtual` FASE 26 segue VERDE com o rótulo novo (26.1b: «pele
  entra com ossos+pesos nos blocos do streaming»).

## §3 Provado vs hipótese

- **PROVADO no CI/sandbox**: tudo o §1/§2 — código lido, suíte local
  compilada e corrida SEM SALTOS (corrida completa, 3 min; os 6 pins F1
  verdes + o 21.7 reescrito). A LIÇÃO da verificação: o `GONI_SKIP=os`
  da casa casa por SUBSTRING e silenciava QUATRO dos pins novos
  («blocos», «declarados», «avisos», «dos» contêm «os») — o primeiro
  push apanhou 2 bugs meus SÓ no CI (a asserção do v2 do remap no
  parse e o byteLength do view de índices da fixture, o dobro dos u16);
  corrigidos e re-pinnados SEM salto.
- **As falhas que FICAM são da BASE 1.2.2** (provadas num worktree da
  base @ 8ae3ebd com build/run idênticos): `viewport_drag_sem_teleporte`
  · `glresources_ciclo` (o gestor tem 9 camadas, esperado 8) ·
  `regress_viewport_rect_segue` no test_core, e as 119 do replay do
  `c33_virtual` (o replay morre na FASE 18 — o `release.yml` NUNCA
  correu nesta linhagem; o «C33 — pré-lançamento» do dono é OUTRO
  workflow). A F1 não introduz NENHUMA: a contagem e o conteúdo das
  falhas são IDÊNTICOS base vs F1 (119=119 no replay; 3=3 no core
  depois de ctx_state_vc_bata CURADO pelo STATE.md deste commit —
  ficam 3). A decisão de as curar é do dono (são do espaço viewport/GL
  do 1.2.2, fora do âmbito ANIM-IMPORT).
- **HIPÓTESE / NÃO VERIFICADO em ecrã real**: o skinning por blocos no
  GPU do C33, o desempenho de 128 bones no GE8320, o expand com o .gm
  num personagem real. A regra da campanha (do dono): nada declarado
  CONCLUÍDO sem a screenshot real do Realme C33 — as screenshots e o
  sign-off do device são do dono.

## §4 Os limites que SEGUEM (declarados, nunca silêncio)

- **Morfos/câmaras/luzes**: não entram (contados + avisados — §1(e));
  o morph target não tem representação no .gmesh de hoje.
- **Pele no MERGE sem fonte de bin** (geometria em buffer ≠ 0,
  multi-buffer .gltf): mantém o teto de 65535 do caminho fundido com a
  mensagem honesta atualizada (o streaming já leva a pele; a cura é
  exportar com UM .bin único ou GLB).
- **Rig > 128 joints**: o `gltfAttachSkin` recusa o esqueleto (o cap
  do UBO) com o log de sempre; o mesh desenha estático.
- **Modelo misto no import fundido**: estático com aviso (a regra «skin
  parcial não vale nada»); o expand por nós resolve por peça.
- **JPEG/webp**: só PNG (o aviso por imagem diz o mime e a uri).
- **FBX**: continua «formato não suportado ainda» — é a F2 da campanha.

## §5 O plano que segue (F2..F4, à espera do CONTINUAR de sempre)

- **F2 · FBX binário 7.x + ASCII**: um subset REAL documentado (malha,
  material por nome, skin, clips quando presentes) com os limites no
  ficheiro de formato; o que não entrar mantém o aviso.
- **F3 · Animação separada + retargeting básico**: o .glb/.gltf sem
  meshes deixa de ser recusado — os clips aplicam-se ao esqueleto do
  TIC selecionado por NOME de joint; joints não mapeados avisam.
- **F4 · Esqueleto/AnimationPlayer na UI Compose**: estender o que a
  1.2.2 já tem (AnimationBridge/AnimationWorkspace) com blend/estados
  + faixas de joints editáveis; o que não fechar fica «em breve».

Cada fase: UM commit; STATE.md no mesmo commit; gates verdes antes do
push; pins novos por sistema; nada concluído sem a screenshot do C33.

## §6 A REPARAÇÃO CI — a herança vermelha do merge 1.2.2 (o mesmo ramo,
o commit imediatamente a seguir à F1)

**O que aconteceu**: o push da F1 foi a PRIMEIRA vez que a suíte
completa correu sobre a linhagem 1.2.2. A base `c33-assets-elegen-1.2.2`
vive no `branches-ignore` do `release.yml:14` (a CI da base era o
`c33-crash-capture` — só build/publish, nunca testes) e o lado
`c33-rendering-mobile` da integração (00ac323) JÁ corria vermelho nos
mesmos dois jobs (a run 46316934193: `C33 virtual` + `Testes do core`).
Nenhum vermelho é da campanha — mas sem a CI verde a campanha não anda.

**O método**: TUDO provado na BASE intocada antes de curar (worktree de
`8ae3ebd`, a mesma suíte): os mesmos 3 pins vermelhos, o MESMO SEGFAULT
do `c33_virtual` na FASE 18 e o MESMO crash do `regress_streaming_paralelo`
em suíte completa. Curado o que a CI viu; deixado fora o que a CI não vê
(a corrida latente).

### (1) O CANCEL CEGO dos toques injectados — a causa comum dos dois jobs

O bloco da 1.2.2 RC (o commit e9f8219, «preservar gestos e multitouch
no viewport Compose») corria ao início de CADA `frame()`:

```cpp
if (!overlayActive || (!g_editor.playMode && !g_editor.uiMode)) {
    for (u32 slot = 0; slot < kMaxPointerSlots; ++slot)
        if (g_input.isInjected(slot)) g_input.injectCancel(slot);
}
```

No device é um no-op em regime permanente (com o overlay desligado nada
injecta — o `handleTouch` retorna cedo; com o overlay ligado em editor 3D
os toques do Compose vão pelo `ViewportTouchStream`). Mas os hooks de
TESTE do `InputState.h:51-79` (o `injectDown/injectMove/injectUp`) são a
ÚNICA entrada do `c33_virtual` e do `test_core` — e injetam com o overlay
DESLIGADO em modo editor: o cancel matava o toque ao início do frame
SEGUINTE, ANTES da UI o ler. A cadeia inteira do vermelho:

- `c33_virtual` FASE 2: o picker que não aplica (o tap morto); FASE 17.2
  e 18.1: o menu ⋯ que não abre → o export PNG nomeado pelo ECRÃ errado
  → o `loadPng` falha → o `probePx18` indexa o `rgba` vazio → **SIGSEGV**
  (o crash APAGOU a prova em vez de a mostrar).
- `test_core` `viewport_drag_sem_teleporte`: o gizmo nunca agarra (o
  injectDown morre no primeiro frame — `test_012v_viewport.cpp:424`).

**A cura** (mesma intenção, raio menor — `main.cpp:7843-7866`): a limpeza
corre SÓ na TRANSIÇÃO aberta→fechada da rota da bridge (o overlay desligou
ou o modo saiu de Play/UI a meio de um gesto do Compose — o slot injectado
ficaria DOWN para sempre). O regime permanente fechado não toca em nada.
O device mantém a higiene do gesto; o harness volta a ter dedos.
**Prova**: o `c33_virtual` volta a **1113/0** (o replay inteiro até à
FASE 35, zero falhas); o `viewport_drag_sem_teleporte` VERDE.

### (2) As camadas GL ao 9

A 1.2.2 integrou a camada `viewport-fbo` (o alvo offscreen do meter do
rect Compose, com o DONO do invalidate registado no arranque —
`main.cpp:1144-1148`). O pin `glresources_ciclo` vivia no 8 da 1.2.1
(`test_012z_ctx.cpp:413-419`) e acusava o produto de ter uma camada a
mais — a camada é produto; o pin é que estava velho. **Aferido ao 9 com
o porquê no comentário.**

### (3) A sentinela do glViewport — a fronteira segue sendo o vp3d

O padrão antigo (`glViewport(static_cast<i32>(vp3d.x)...`) morreu com o
caminho offscreen do viewport-fbo: o rect nasce do vp3d em
`renderX = static_cast<i32>(vp3d.x)` / `renderY` e o `glViewport`
consome-os no passe 3D direto (`main.cpp:8304-8306,8322`). A sentinela
`regress_viewport_rect_segue` (`test_sentinels.cpp:4354-4369`) agora
aferra os DOIS passos — a fonte ÚNICA e a fronteira. **Nada de glViewport
por fora do vp3d voltou.**

### (4) O gate R-005 — o hub que a 1.2.2 reescreveu e o gate que não viu

A 1.2.2 calçou os loads do hub no helper `launchHubIo(label) { .. }`
(`ProjectManagerActivity.kt:110-116` — o corpo é `ioScope.launch` e o
`ioScope` é `CoroutineScope(Dispatchers.IO)`, `:106-108`) e um call-site
na forma CURTA `withContext(Dispatchers.IO)` com o import (`:355`). O
gate `reload_concurrency_check.py:81-101` só conhecia a forma QUALIFICADA
e acusava R-005.2 em loads JÁ confinados (6 falsos vermelhos — os loads
`:223,238,263,281,297,355`). **Cura com zero confiança**: o gate
reconhece o helper E AFERA o seu corpo (o span conta porque o despacho
é verificado — `launchHubIo` sem `ioScope.launch` no corpo é vermelho),
e a forma curta só conta com o `import kotlinx.coroutines.Dispatchers`
presente. O passo nunca correu na CI (o job morria antes, no ctest) —
com a suíte verde ele CORRE e agora passa.

### (5) O guarda do probePx18 — o harness nunca morre por causa própria

`c33_virtual.cpp:7189-7197`: o check REGISTA e segue; uma sonda sem
pixel CALA-SE em vez de indexar o `rgba` vazio. O SEGFAULT da FASE 18
escondia a causa real (o toque morto) atrás do próprio crash.

### O que fica FORA desta reparação (declarado)

- **A corrida latente §4.1** (o SIGSEGV no `pthread_join` do
  `convertGltfToV3`): pré-existente da base (provada no worktree
  `8ae3ebd` — a suíte completa da base crasha no MESMO teste neste
  sandbox de 2 núcleos), NÃO disparou na CI (as 2 corridas com 4
  workers passaram esse teste). A caça segue no passo TSAN do workflow
  (`release.yml:155-167` (o passo TSAN), `continue-on-error: true`) com o relatório ao
  dono — o CI é o árbitro desta campanha e o TSAN é o caçador do §4.1.
- **O `sentinela_r039_50m_verts_ram_pico_512mb`**: verde na CI (pico
  241 MB), vermelho no sandbox por RAM limitada — flake do ambiente.
- Nada verificado em ecrã real (a regra da campanha: a screenshot do
  Realme C33 é do dono).
