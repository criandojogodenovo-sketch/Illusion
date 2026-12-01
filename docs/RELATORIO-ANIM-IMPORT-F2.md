# RELATORIO-ANIM-IMPORT-F2.md — a FASE 2: FBX 7.x (binário E ASCII)

Campanha ANIM-IMPORT · Fase 2 · 2026-11-30 · base: a `fase/anim-import-1.2.2-f2`
sobre a F1 + a REPARAÇÃO CI (`a32ed11`, a CI VERDE de novo) → **versionCode
160** no mesmo commit. As fases anteriores: `RELATORIO-ANIM-IMPORT-F0-1.2.2.md`
(a auditoria confirmada pelo dono) e `RELATORIO-ANIM-IMPORT-F1.md` (o
GLB/glTF completo + a reparação da herança vermelha do merge 1.2.2).

> O pedido do dono (a prioridade 2): «FBX (binário+ASCII) — um subconjunto
> REAL documentado: malha, material por nome, skin, clips quando presentes,
> com os limites registados no ficheiro de formato; o que não entrar
> mantém o aviso». Esta F2 entrega exatamente isso: o parser binário
> 7.1-7.7 (registos u32 E u64) + o ASCII 7.x + o decoder zlib/DEFLATE PURO
> (os arrays do FBX binário chegam comprimidos), a fonte de verdade do
> subconjunto no `docs/FBX_formato.md`, e a SAÍDA é um `GltfModel` — o
> MESMO downstream do glTF consome-o (merge em mundo → .gmesh → .gm).
> Sem cenas de demonstração: o parser real, o import real, pins no CI.

## §1 O que entrou (ficheiro:linha)

### (a) O decoder zlib/DEFLATE PURO — `assets/FbxInflate.h/.cpp`

Os ARRAYS do FBX binário (Vertices/Normals/Indexes/Weights/KeyTime) chegam
com `Encoding=1` = um stream zlib por array. A casa não liga dependências
(o PNG decoder é próprio) — o inflate é PURO C++17:

- os TRÊS tipos de bloco DEFLATE (§3.2.3 armazenado · §3.2.5 huffman fixo
  · §3.2.6 dinâmico com os códigos 16/17/18 de repetição);
- o wrapper RFC 1950 (CM=8 · FCHECK · FDICT recusado · o **adler-32 do
  fim VERIFICADO** contra o descodificado — stream podre = erro com
  números, nunca crash);
- o teto de saída `kFbxInflateMaxOut` = 256 MB (o zipper-bomba morre com
  nome e número).

**Prova**: os pins `fbx_inflate_zlib_real_dinamico/fixo` decodificam
byte a byte streams REAIS gerados pelo zlib de referência (embebidos nos
ficheiros de teste); o `fbx_inflate_recusas_honestas` aferra as recusas
(adler trocado · CM errado · FDICT · stream truncado). Para além dos pins,
o decoder foi aferido contra **300 pares aleatórios** (corpus de runs/
aleatório/misto/vazio, níveis 0..9) com ZERO falhas durante o
desenvolvimento — a mesma disciplina de fuzzing do raster_z2 da casa.

### (b) O parser BINÁRIO 7.1-7.7 — `assets/FbxImporter.cpp`

- o magic «Kaydara FBX Binary  \x1A\x00» + a versão u32 (7100..7700;
  6.x e >7.7 RECUSADOS com a mensagem honesta);
- os registos: EndOffset/NumProps/PropListLen **u32** (7.1-7.4) ou **u64**
  (7.5+), NameLen u8/u32, o NULL record de fecho de nidificação, os
  EndOffsets validados contra o ficheiro (um registo que aponta fora =
  «malformado» com a causa, nunca crash);
- as propriedades tipadas: escalares (Y/C/I/F/D/L/S/R) e ARRAYS com o
  encoding 0/1 (o 1 pelo inflate de cima, o tamanho descodificado
  VERIFICADO contra o declarado);
- o rodapé ignora-se (o parse termina no NULL de topo).

### (c) O parser ASCII 7.x — o mesmo ficheiro

O tokenizador da gramática textual («Nome: valores { filhos }» com os
arrays na forma `*N { a: v,v,v }`, os comentários «;» e «//», as strings
com «::» dentro) devolve a MESMA árvore de registos — a caminhada é
ÚNICA para as duas formas.

### (d) A caminhada Objects+Connections → GltfModel

- **os nós**: um `GltfNode` por `Model` com o TRS do Properties70 (ou os
  `Lcl*` diretos do estilo antigo); o euler do FBX é GRAUS → quat
  (`Quat::fromEuler` — a convenção euler-lossy do pipeline, documentada no
  RELATORIO-0.8.0 §5.2); os pais pelas conexões OO;
- **a malha**: `Vertices` + `PolygonVertexIndex` com a triangulação em
  LEQUE dos polígonos (o último canto negativo ~i==-i-1 fecha o polígono);
  normais/UV nos modos Direct·ByPolygonVertex·ByVertice (o canto ganha o
  último valor visto — a aproximação documentada); IndexToDirect e outros
  mapeamentos AVISAM;
- **os materiais POR NOME**: o primeiro `Material` ligado — o nome do
  objeto + o `DiffuseColor` do Properties70 → `baseColor` (metallic 0,
  roughness 1 — neutro, documentado); os extra e as texturas (`Video`)
  contam os avisos;
- **a pele**: `Skin`→`Cluster`→`LimbNode` com `Indexes`/`Weights`/
  `Transform` (o inverse bind); as influências >4 descartadas com
  renormalização e o aviso; o reordenado PAIS-PRIMEIRO + o `origToJoint`
  (o MESMO contrato do glTF — o passe pós-skins do merge remapa);
- **os clips**: `AnimationStack`→primeira `AnimationLayer`→
  `AnimationCurveNode`→`AnimationCurve`; o **ktime 46186158000/s →
  segundos f32 exatos**; o alvo pela conexão OP (`Lcl Translation`/`T`
  &c.) e as curvas x/y/z pelas OP `x`/`y`/`z`; a rotação vira quat;
- **os avisos honestos**: câmaras/luzes/vídeos/blendshapes contam-se no
  parse (o `fbx::Ignored`), logam uma linha por causa e o total chega ao
  toast pelo `stats.formatWarn` — o MESMO canal da F1 (nunca silêncio).

### (e) A integração — `convertFbxFile` (AssetConverter.cpp:1748+)

O despacho por extensão ganha o `.fbx` e o `kindOfExtension` do FileApi
passa a classificá-lo `'m'` (o browser lista-o como malha — o contrato do
wiring085 atualizado). O `convertFbxFile`: lê com o orçamento
`kMaxFbxBytes` (256 MB), parseia, loga os avisos, faz o **MERGE EM MUNDO**
(a cópia do caminho de sempre do glTF — as transformações dos nós
aplicadas, um .gmesh único com os grupos por material), escreve as props
GTB2 por material (a baseColor), e ata o esqueleto+clips pelo `.gm` (o
MESMO `gltfAttachSkin`/`gltfAttachClips`/`writeGAnim` do runtime). O
import EXPANDIDO pedido AVISA e entra fundido (o expand por nós é do
glTF — documentado no FBX_formato.md §8).

## §2 Os pins (tests/test_fbx_import.cpp — 9 novos)

| Pin | O que afirma |
| --- | --- |
| `fbx_inflate_zlib_real_dinamico` | o stream zlib REAL (nível 9, huffman dinâmico) descodifica byte a byte |
| `fbx_inflate_zlib_real_fixo` | idem no nível 1 (huffman fixo) — 287 bytes embebidos |
| `fbx_inflate_recusas_honestas` | adler trocado · CM errado · FDICT · truncado — false com a causa |
| `fbx_bin_triangulo_pele_e_clip` | o binário 7.4 INTEIRO: malha/material/TRS-quat/pele/clip/ktime-exato |
| `fbx_bin_array_zlib` | o MESMO com o Vertices comprimido (Encoding=1 pelo inflate) |
| `fbx_ascii_o_mesmo` | a gramática ASCII parseia para o MESMO modelo |
| `fbx_rejeita_versao_6x` | o 6.x recusa com a mensagem que nomeia a versão (e o 7.8+ idem) |
| `fbx_avisos_honestos` | câmara/luz/vídeo/blendshape contam (4) — nunca silêncio |
| `fbx_convert_gera_gmesh_e_gm` | o importFile end-to-end: .gmesh com 3 verts/3 idx + .gm com 1 joint e o clip «Take_001» |

Os contratos atualizados: `wiring085` (o .fbx no catálogo `'m'` — era o
kind 0 da recusa) e o comentário do `wiring087` (o entry kind=0 dele é a
lista desatualizada — o caminho do erro de formato segue aferrado).

## §3 Provado vs hipótese

- **PROVADO no CI** (pins): tudo o §2 — o decoder contra streams reais, o
  parser nas duas formas, a pele, os clips, o aviso, o import end-to-end
  (o .gmesh e o .gm relidos no pin).
- **PROVADO no desenvolvimento**: o fuzzing de 300 pares do inflate (nível
  0..9 do zlib de referência) e a leitura determinística do c33_virtual
  (1113/0 segue VERDE com os TUs novos — a F2 não tocou no main.cpp).
- **HIPÓTESE (declarada)**: os ficheiros FBX do mundo real (Maya/Blender/
  3ds Max) têm variações que o subconjunto AVISA em vez de importar
  (materiais multi-por-malha, IndexToDirect, animlayers extra, unidades
  cm). Nenhum ficheiro de exporter comercial foi importado nesta fase —
  o subconjunto é o documentado e os pins são a prova do contrato; o dono
  com um ficheiro real no C33 é a validação final (a regra da campanha).

## §4 Os limites que SEGUEM (declarados, nunca silêncio)

- **6.x binário/ASCII**: recusado com a mensagem que nomeia a versão.
- **Texturas FBX**: não importam (contam o aviso; o material entra com a
  diffuse). As .png importam-se à mão como sempre.
- **Import expandido por nós**: é do glTF (o FBX entra FUNGIDO; o pedido
  avisa e segue fundido).
- **Os tetos**: 256 MB de ficheiro · 65535 vértices fundidos · 128 joints
  · 4 influências · 1 material por geometria · 1 camada por stack.
- **A unidade cm NÃO é convertida** (nada é escalado automaticamente; o
  aviso de tamanho de sempre dispara).

## §5 O plano que segue (F3/F4, à espera do CONTINUAR de sempre)

- **F3 · Animação separada + retargeting básico**: o .glb/.gltf sem
  meshes deixa de ser recusado — os clips aplicam-se ao esqueleto do TIC
  selecionado por NOME de joint; joints não mapeados avisam.
- **F4 · Esqueleto/AnimationPlayer na UI Compose**: estender o que a
  1.2.2 já tem (AnimationBridge/AnimationWorkspace) com blend/estados +
  faixas de joints editáveis; o que não fechar fica «em breve».

Cada fase: UM commit; STATE.md no mesmo commit; gates verdes antes do
push; pins novos por sistema; nada concluído sem a screenshot do C33.
