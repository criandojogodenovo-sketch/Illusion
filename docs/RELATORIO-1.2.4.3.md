# RELATORIO-1.2.4.3.md — a vigia do «colar» + a auditoria do Inspector

**Versão: 1.2.4.3 · versionCode 166** (app/build.gradle:39-40) · base:
`integracao-1.2.4` c5196cc (a 1.2.4.2/165) · mesma keystore e os mesmos
secrets. O pedido do dono em DUAS frentes: (A) a engine «fica a colar»
depois de uso (terreno/luz/importação) até sair e voltar a entrar —
nada declarado sem prova; (B) a auditoria do Inspector e as suas
secções. Este relatório separa PROVADO (verificado em código/gate) de
HIPÓTESE (à espera do log do C33).

## §1 A VIGIA (o que foi instrumentado — tudo em runCatching)

O «colar» não se declara curado nem diagnosticado sem o LOG do ecrã
real; o que esta versão traz é a MEDIÇÃO que o decide:

- **o frame do MOTOR** (ms): a bridge acumula o dt de CADA `frameTick`
  (EditorBridge.cpp — último/média/máx por janela de ~100 ms) e publica
  o objeto ADITIVO `"perf"` no snapshot (o protocolo continua 2 — o
  decode velho ignora-o sem mentir);
- **o frame do COMPOSE** (ms): o Choreographer da main
  (PerfMonitor.kt) mede o intervalo REAL entre quadros da UI;
- **os UPLOADS DE MALHA** por janela: `drainMeshUploads()`
  (Mesh.cpp) soma cada create/updateVertices/updateIndices/updateSplat
  (VBO+EBO contam como 2 no create) — se o terreno/escultura
  re-sobem geometria todos os frames, o número foge a zero em repouso;
- **a FILA da bridge**: comandos drenados + o pico de backlog por janela;
- **memória NATIVA** (`Debug.getNativeHeapAllocatedSize`) e **JAVA**
  (used heap) — a nativa a subir sem travão é a assinatura da fuga;
- **threads** (total + as `BLOCKED`) e o **batimento da main** (o
  Choreographer; >3 s sem bater = `MAIN BLOQUEADA`);
- **MOTOR PARADO**: o `tick` total (um contador que nunca zera,
  publicado no `perf`) que não avança há mais de 1 s com a bridge a
  responder é o loop da engine que não corre — o «colar» visto de fora
  (o `frames` da janela congelava com os últimos valores e nunca
  denunciava um loop morto).

**Onde ver**: `adb logcat -s GoniPerf` — um relatório a cada ~5 s e os
alertas imediatos (`Log.w` quando o compose passa de 50 ms no próprio
quadro; `Log.e` no MOTOR PARADO/MAIN BLOQUEADA). A linha:

```
GoniPerf: motor 16.7ms (méd 16.5 · máx 33.2 · 6 frames) · compose 16.9ms (máx 34.1) · uploads 0 · fila 0 (pico 0) · nat 212MB · java 48MB · threads 23 (bloq 0)
```

## §2 A TABELA DA AUDITORIA DO INSPECTOR (o que a UI mostra e o que grava)

A regra do dono: «campo que não grava deve avisar, nunca falhar em
silêncio». O caminho de um campo é TRIPLO — publicação editável
(componentsJson, w=1) + ramo na lista branca (setComponentPropValue) +
save+load no serializer — e a versão fina da tabela vive no gate
R-078 (`scripts/check_inspector_props.py`, 84 campos). A leitura
humana, por secção (todas PROVADAS em código; o teste no ecrã é o §8):

| Secção do Inspector | Campos editáveis | Persiste? |
|---|---|---|
| nome / visível | renameTic · setTicVisible | ✓ (o TIC inteiro serializa) |
| Transform | px/py/pz · rx/ry/rz · sx/sy/sz | ✓ pos/rot/scale |
| Malha 3D — Malha | (só leitura) mesh | — |
| Malha 3D — **Material** (novo) | tex (albedo) · texNormal · texMetalRough · texEmissive · texOcclusion · tint · (lod/instancing/streaming) | ✓ todos (round-trip) |
| Luz | tipo · ativa · cor · intensidade · alcance · ângulos | ✓ |
| Câmara | fov · near · far · projeção · ortho · frustum | ✓ |
| Corpo 3D | tipo · forma | ✓ (a troca de forma repõe os defaults da casa — desenho) |
| Animação | a tocar | **runtime** (selo «não grava» na legenda — estado de reprodução) |
| Script (Elegen Script) | autoPlay + ficheiro (Abrir/Escolher/Criar/Executar/Parar/exports) | ✓ auto/fonte/ficheiro |
| Áudio | clip · volume · pitch · loop · autoplay | ✓ |
| Emissor de partículas | máx · vida · raio · tamanhos · vel · grav · cores · **ativo** | ✓ (o ativo passou a gravar — era o bug) |
| WorldEnvironment | céu (**escolha** — era texto partido) · cores céu/horizonte/zénite · sol/dir · nuvens · ciclo dia-noite · estrelas · lua · névoa · ambiente · ativo | ✓ todos (o skyType gravava sempre 0 — era o bug) |
| WorldEnvironment — HDRI | (só leitura) hdri | ✓ hdri (o IMPORT fica para a 1.2.4.4) |
| Vento global | direção · força · **ativo** | ✓ (o ativo passou a gravar) |
| Clima | clima · intensidade · alvo · **ativo** | ✓ (o ativo passou a gravar) |
| Terreno | chunks · lado · LODs · tint · texturas (base+camadas 2-4) · ativo | ✓ + as alturas/pesos das grelhas |
| Controlos de toque | pos x/y · tamanho · sensibilidade · zona morta | ✓ |
| Input/Esqueleto/Control/Raiz UI | (só leitura) | — |

**Os 4 bugs PROVADOS e corrigidos** (a mutação M-78B lista-os na árvore
1.2.4.2): `WindTIC.active`, `AmbientEnvironment.active` e
`ParticleEmitter.active` publicavam-se editáveis sem save nem load (o
toggle perdia-se ao recarregar SEM aviso); o `skyType` publicava-se
TEXTO mas a lista branca lia NÚMERO (qualquer edição gravava 0 = cor
sólida às escondidas). **A correção da auditoria**: os três `active`
gravam/carregam (padrão de omissão de default da casa) e o `skyType` é
uma escolha com parse por string. NOTA HONESTA da primeira passagem: o
instancing/streaming/frustum/autoPlay pareciam hardcoded `false` —
eram o padrão «só o false nasce» (default ON omitido) e estavam
CORRETOS; o round-trip é verificado pelos pares save+load do gate.

## §3 A SECÇÃO MATERIAL (o que entra agora e o que fica)

ENTRA: a sub-secção «Material» do MeshRenderer com os 5 SLOTS de
textura do Inspector C++ antigo (albedo/normal/rugosidade-metálico/
emissivo/oclusão — já serializados e já usados pelo draw PBR-lite) +
o tint de sempre — editar o caminho e aplicar muda a viewport no frame
seguinte. FICA PARA A 1.2.4.4 (precisam de CAMPOS NOVOS na engine, não
de ligação): o seletor de cor RGBA dedicado, os fatores
metálico/rugosidade/emissivo por TIC (sobrepõem-se ao .gmesh) e o
tiling UV (o transform KHR vive no .gmesh); o botão «Importar HDRI»
do WorldEnvironment (o import equirect JÁ existe no main.cpp — falta a
op da bridge + o picker da UI). Dito aqui para não prometer o que não
está nesta build.

## §4 A auditoria de fugas (estática — PROVADO em código vs HIPÓTESE)

- **PROVADO — sem travão por desenho (não é fuga por frame)**: o
  `GpuAssets` é «1 ref = 1 objeto» SEM EVICÇÃO e o `ResourceManager`
  idem — cada .gmesh/textura importado fica na CPU e na GPU até o
  processo morrer. Importar muito = memória que só sai a sair e
  voltar a entrar. HIPÓTESE A: esta acumulação (mais o UndoStack do
  terreno, ~17 MB no pior caso 8×8) é a explicação mais provável do
  «colar» progressivo — o LOG (mem nativa a subir) decide.
- **PROVADO — sem fuga nos ciclos por frame**: os chunks do terreno
  re-sobem SÓ quando sujos (`chunkDirty` → upload → `clearChunkDirty`);
  o splat re-sobe só os PESOS; o LOD re-sobe só os índices do nível que
  MUDOU. A fila da bridge drena 100% por frame (swap sob mutex curto).
  O undo NÃO empurra por frame (o drag captura no press/release). O
  autosave faz dump completo a cada **180 s** (não por frame).
- **PROVADO — limites**: a consola é um anel (tail 200), os blobs LRU
  96×512 KB, as miniaturas 2/frame, o thumbCache Kotlin 48 entradas,
  o undo 64 ops. O snapshot rebuild é a cada 100 ms (sujo ou timer).
- **HIPÓTESE B**: a memória NATIVA sobe com o uso sem estabilizar →
  confirma A; se a nativa estabiliza e o frame sobe → o custo está no
  draw (verts/drawCalls a crescer — ver `stats`) e o culpado é outro.

## §5 O gate R-078 (a falha que o dono pediu)

`scripts/check_inspector_props.py` (no workflow a seguir ao R-077): a
TABELA é a auditoria e o contrato — cada (componente, prop) tem de ter
o caminho completo (publicação + lista branca + save + load, com os
aliases reais lod→lodDist/max→maxP/skyColor→sky, o ciclo `tex%u` do
Terreno, o `Light.kind` pelo helper, o RUNTIME com selo na UI), e o
INVERSO também falha: prop editável publicada FORA da tabela =
vermelho. Provas: **M-78A** (o save do WindTIC.active apagado) →
VERMELHO «SEM gravação»; **M-78B** (a árvore 1.2.4.2) → VERMELHO ×15
(os 3 active + os 5 slots do Material); a árvore corrente → VERDE, 84
campos. A entrada R-078 nasce no docs/REGRESSOES.md.

## §6 O WorldEnvironment como TIC (o guard)

O preset JÁ existe na hierarquia («o céu/névoa/HDRI da cena», 0.12-Y)
com TODOS os campos editáveis (§2). O que faltava era o «impede um
segundo, ou mostra aviso claro»: agora o CATÁLOGO marca o preset com o
motivo («já existe um WorldEnvironment na cena — o 1.º ativo manda;
remova-o primeiro») — a linha do «Criar TIC» desliga com o aviso à
vista — E a engine recusa o comando às escuras (elog E/ na consola).
O HDRI (§3) fica para a 1.2.4.4.

## §7 PROVADO vs HIPÓTESE (o «colar»)

- PROVADO: o terreno NÃO re-sobe dados todos os frames em repouso;
  o undo não empurra por frame; a fila drena por frame; os limites dos
  anéis/caches; os 4 campos que não gravavam (corrigidos); a
  instrumentação compila e o CI passa (ver o run do commit).
- HIPÓTESE (o log do C33 decide): (A) a acumulação sem evicção do
  GpuAssets/ResourceManager + undo do terreno explica o «colar»
  progressivo; (B) se o motor não acusar memória, o custo está no
  draw (verts/drawCalls). O «uploads >0 em repouso» ou o «fila pico
  >0 constante» apontam para outros caminhos (o LOG mostra).

## §8 Como reproduzir no C33 (e o que me mandas de volta)

1. Instalar a 1.2.4.3 (vc 166) por cima da 1.2.4.2.
2. `adb logcat -s GoniPerf` (ou app terminal) — editar terreno/luz,
   importar UM asset grande, esculturAR uns minutos — o «colar»
   aparece? MANDAR as linhas GoniPerf de ANTES e DEPOIS (a mem nativa
   e o máx dos frames contam a história).
3. Screenshots: o «Criar TIC» com a linha WorldEnvironment desligada
   (com um já na cena); o Inspector de um Malha 3D com a secção
   Material; a lista do «Criar TIC» (a 1.2.4.2 segue à espera do
   screenshot da LISTA VISÍVEL — esta build traz a mesma cura).
4. Sem o LOG + screenshots, o «colar» fica EM ABERTO (nada se declara).
