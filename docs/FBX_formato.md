# FBX_formato.md — o subconjunto FBX 7.x que a engine importa (ANIM-IMPORT F2)

> Este ficheiro é a FONTE DE VERDADE do subconjunto FBX suportado pela
> engine 1.2.2 (a campanha ANIM-IMPORT F2). O código que o cumpre:
> `app/src/main/cpp/assets/FbxImporter.cpp` (o parser binário+ASCII), o
> `assets/FbxInflate.cpp` (o decoder zlib/DEFLATE puro) e o
> `convertFbxFile` do `assets/AssetConverter.cpp` (a integração). Os pins:
> `tests/test_fbx_import.cpp`. O que NÃO está aqui listado como suportado
> NÃO é importado — e AVISA (nunca silêncio; o §3 da auditoria F0).

## §1 Os ficheiros aceites

| Forma | Versões | Registo | Onde |
| --- | --- | --- | --- |
| Binário «Kaydara FBX Binary  \x1A\x00» | 7.1..7.4 | u32 (EndOffset/NumProps/PropListLen + u8 NameLen) | `parseFbxBinary` |
| Binário idem | 7.5..7.7 | u64 (… + u32 NameLen) | `parseFbxBinary` |
| ASCII («;»/`FBX` textual) | 7.x | a gramática textual | `parseFbxAscii` |
| Binário 6.x e >7.7 | — | RECUSADO com a mensagem honesta | `parseFbxBinary` |

O orçamento do ficheiro inteiro em RAM: `kMaxFbxBytes` = 256 MB
(`AssetConverter.h`) — o subconjunto MATERIALIZA (não há streaming FBX em
F2; o streaming é do glTF).

## §2 As propriedades lidas (o resto do registo ignora-se)

Escalares: `Y` i16 · `C` bool · `I` i32 · `F` f32 · `D` f64 · `L` i64 ·
`S` string · `R` cru. Arrays: `f`/`d`/`l`/`i`/`b`/`c` com
`ArrayLen/Encoding/CompressedLen`: **Encoding 0** = cru;
**Encoding 1** = um stream zlib (RFC 1950) descodificado pelo inflate PURO
da casa (`FbxInflate.cpp` — os três tipos de bloco DEFLATE, o adler-32 do
fim VERIFICADO; stream podre = erro com a causa, nunca crash).

## §3 A GEOMETRIA

- `Vertices` (d) — as posições por VÉRTICE.
- `PolygonVertexIndex` (i) — os cantos por polígono; o ÚLTIMO canto de cada
  polígono vem NEGATIVO (`~i == -i-1`). Polígonos com N>3 lados são
  **triangulados em leque** (v0, k, k+1).
- `LayerElementNormal` → `Normals`: aceites `Direct` com
  `MappingInformationType` `ByPolygonVertex` (por CANTO — o último canto
  visto de cada vértice ganha, a aproximação documentada) ou `ByVertice`
  (por vértice de controlo). `IndexToDirect` e outros mapeamentos AVISAM e
  a normal entra `0,1,0` (o runtime recalcula na renderização se preciso).
- `LayerElementUV` → `UV`: as MESMAS regras dos normais.
- O teto do caminho fundido: **65535 vértices** por ficheiro (o merge de
  sempre; o glTF dividido por nós é o caminho para modelos maiores).

## §4 Os MATERIAIS (por NOME)

O **primeiro** `Material` ligado (OO) à geometria/modelo entra com:
- `name` = o nome do objeto (o `Material::x` descascado de `::`);
- `baseColor` = o `DiffuseColor`/`Diffuse Color` do Properties70;
- `metallic=0`, `roughness=1` (neutro — o FBX não tem PBR e o subconjunto
  não adivinha).

Materiais EXTRA ligados à mesma geometria contam o aviso (o grupo usa o
primeiro). **Texturas** (`Video`/`Texture`) NÃO importam em F2 — contam o
aviso honesto (o material entra com a cor; exporta e importa os .png à
mão).

## §5 A PELE

- Os joints são os `Model` com tipo `LimbNode` (e os legados `Limb`/`Root`)
  ligados à cadeia OO pai→filho.
- O `Deformer` tipo `Skin` liga-se à geometria; os `Cluster` (SubDeformer)
  ligam-se ao Skin e ao joint:
  - `Indexes` (i) + `Weights` (d) — as influências por vértice;
  - `Transform` (d×16) — o **inverse bind** do joint (o equivalente do
    `inverseBindMatrix` do glTF).
- **Máximo 4 influências por vértice** (o cap do skinning da casa): o
  excesso é descartado (as menores primeiro) e os pesos RENORMALIZADOS —
  o descarte CONTA o aviso.
- O cap do UBO: **128 joints** por pele (idem glTF; acima = erro honesto).
- A pele entra no `.gmesh` (os `skinJoints`/`skinWeights` do MeshData) e o
  esqueleto no `.gm` — o MESMO downstream do glTF.

## §6 Os CLIPS (animação)

A cadeia lida: `AnimationStack` (1 clip por stack) → a **primeira**
`AnimationLayer` → os `AnimationCurveNode` → as `AnimationCurve`:
- o alvo: a conexão OP do CurveNode ao Model com a propriedade
  `Lcl Translation`/`Lcl Rotation`/`Lcl Scaling` (ou `T`/`R`/`S`);
- as curvas x/y/z: conexões OP da AnimationCurve ao CurveNode com a
  propriedade `x`/`y`/`z`;
- `KeyTime` (l) em **ktime: 1 s = 46186158000** — convertido a segundos
  f32 exatos; `KeyValueFloat` (f) por key.
- Rotação: o euler do FBX é em GRAUS e entra convertido a QUATERNION
  (`Quat::fromEuler` da casa — a convenção euler-lossy do pipeline,
  documentada no RELATORIO-0.8.0 §5.2).
- Camadas além da primeira contam o aviso (o blend de camadas fica para o
  AnimationPlayer da casa). `RotationOrder` ≠ eEulerXYZ avisa idem.

## §7 O que fica FORA (conta + avisa, nunca silêncio)

`Camera` · `Light` · `Video` (texturas) · `NodeAttribute` tipo `Shape`
(blend shapes) · camadas de animação extra · materiais extra · influências
acima de 4 · mapeamentos fora do §3/§6. O total chega ao toast
(`stats.formatWarn`, o MESMO canal dos avisos do glTF da F1) e cada causa
loga a sua linha no engine.log.

## §8 A SAÍDA (o MESMO downstream do glTF)

O parse devolve um **`GltfModel`** — o conversor funde em MUNDO (o merge
de sempre), escreve o `.gmesh` (com LOD) com o material por nome, e ata o
esqueleto+clips pelo `.gm` (`gltfAttachSkin`/`gltfAttachClips`) — o
caminho é byte a byte o do glTF: o import EXPANDIDO por nós fica para o
glTF (o FBX entra FUNGIDO em F2; o pedido de expand AVISA e segue fundido).

## §9 Os limites declarados (o contrato da F2)

- 256 MB de ficheiro; 65535 vértices fundidos; 128 joints; 4 influências;
  1 material por geometria; 1 camada de animação por stack; ktime→s f32.
- O FBX 6.x binário e o ASCII 6.x são RECUSADOS com a mensagem que nomeia
  a versão.
- A unidade do FBX (cm por defeito) NÃO é convertida — nada é escalado
  automaticamente (o aviso de tamanho do import de sempre dispara se o
  modelo for grande demais para a câmara).
