# RELATORIO-1.2.25.md — O ADENDO V.ONI: A REFLEXÃO (o Bloco F da fase dos prints 1.2.19)

> Campanha 1.2.25 · 2026-12-07 · branch `wip/paridade-1.2.13` (a fase
> dos prints do C33 1.2.19 — Bloco F de 6 + o adendo V.ONI)
> **Identidade da build: versionCode 188 · versionName '1.2.25'**
> (app/build.gradle — o gate R-015 afere o par).
> O pedido do dono: a V.ONI é a linguagem ÚNICA — a engine inteira
> (TICs, componentes, props, UI, áudio, animação, física, câmara,
> ambiente, terreno, água, vegetação, diálogo, NPC, input) lê-se e
> escreve-se por ELA; e o alinhamento do editor C++ clássico com o
> Kotlin (o que falta a cada um).

## §0 Sumário em uma frase

O `tic.COMPONENTE.campo` lê e escreve PELA MESMA TABELA do Inspector
(`ComponentProps` — a fonte única da 1.2.13; 23 componentes · os ids
canónicos; a defesa do `pd.write` + o `afterSet` de sempre), o
`attach("tic", "Componente")` monta pelo NÚCLEO da bridge (uma só
defesa), as entradas vivem NO FIM do registo com a referência
REGENERADA — e a auditoria fica colada: as duas tabelas (§1 o
alinhamento C++↔Kotlin · §2 a cobertura V.ONI da bridge) com os
achados honestos (as Docs V.ONI com pesquisa são só do C++; o detach e
o criar-elementos-de-UI ficam como dívida declarada).

## §1 A TABELA DE ALINHAMENTO — o editor C++ clássico vs o Kotlin Compose

> O pedido: «o editor C++ antigo ainda tem funções que faltam ao
> Kotlin». A auditoria linha a linha (a verdade é o código — STATE
> §0/CODEMAP como índice). ✓ = os DOIS têm · K = só o Kotlin · C = SÓ
> O C++ (a lacuna que importa).

| Função | C++ clássico | Kotlin Compose | Veredicto |
| --- | --- | --- | --- |
| Hierarquia (árvore + ícones + olho + ações) | ✓ | ✓ (pelo snapshot) | ✓ |
| Inspector por tabela de reflexão (23 comp · 151 campos visíveis) | linhas comuns | ✓ COMPLETO (+ seletor de cor 1.2.18 · picker de assets 1.2.19 · vmin/vmax/valor 1.2.22) | K à frente |
| Dock inferior recolhível (7 separadores · pega · clamp) | o BottomPanel próprio | ✓ (1.2.16/1.2.17/1.2.21) | ✓ |
| Janelas flutuantes (Animação/Inspector/Áudio) | — | ✓ (1.2.23 a Áudio) | K |
| Aba UI estilo Canva (paleta/props/rotação/camadas) | o UiEditor clássico | ✓ (1.2.22) | K à frente |
| Editor de script V.ONI | ✓ (ScriptEditor) | ✓ (ScriptWorkspace + highlight) | ✓ |
| Aba Áudio (clipes/import/pré-escuta/mixer/3D) | — | ✓ (1.2.11) + janela (1.2.23) | K |
| Animação (timeline/import .gm/estados) | — | ✓ (1.2.16) | K |
| Diálogos/NPC (falas/waypoints/link) | — | ✓ (1.2.12) | K |
| Escultura do terreno + heightmap | ✓ (viewport) | ✓ (viewport partilhado) | ✓ |
| Gizmos (mover/rodar/escala/luz/câmara) | ✓ (viewport) | ✓ (viewport partilhado) | ✓ |
| Consola + DrawDiag (o porquê não desenha) | ✓ | ✓ (aba Consola) | ✓ |
| **AS DOCS DA V.ONI (a referência PESQUISÁVEL)** | **✓ (DocsScreen — Settings → kOpenDocs)** | **NÃO TEM** | **C — o achado** |
| Settings (projeto/tema/informações) | ✓ (SettingsPage) | ✓ (aba Definições do Projeto) | ✓ |

**O ACHADO**: a única função do C++ que falta ao Kotlin são as **DOCS
DA V.ONI** — o DocsScreen com a pesquisa da referência (o
`fullReferenceMarkdown` do registo — a mesma que alimenta os
erros-que-ensinam e o completamento). É a superfície de ENSINO da
linguagem: o dono que não sabe um nome pesquisa-o no device. O caminho
de implementação (a proposta para o CONTINUAR): publicar as entradas
do registo num blob da bridge (`blobCopy("docs:…")` — o molde das
thumbs; ~23 KB UMA vez, nunca no snapshot poluido) + a aba/ janela
Kotlin com o campo de pesquisa (o `prefixMatch` do registo já existe —
o C++ usa-o). **Não implementado neste bloco** — o escopo do F era a
reflexão + a auditoria; a Docs-in-Kotlin é um bloco NOVO com UI própria.

**As dívidas menores do C++ clássico** (não lacunas do Kotlin — o
fallback fica atrás por desígnio): as linhas vmin/vmax/valor dos
widgets não estão no `uiInspectorPlanControl` (a dívida declarada da
1.2.22 §7 — o Inspector COMPOSE publica-as pela tabela; o clássico é o
fallback de emergência).

## §2 A AUDITORIA DE COBERTURA V.ONI — a bridge vs a linguagem

> Cada superfície da engine: o que a V.ONI consegue fazer HOJE (depois
> deste bloco). A coluna «antes» diz o que era ANTES do adendo.

| Superfície | Caminho V.ONI | Antes do 1.2.25 | Agora |
| --- | --- | --- | --- |
| Props do TIC (pos/rot/escala/cor/name/visible/active) | `tic.pos.x=5` | ✓ | ✓ |
| **Props dos COMPONENTES (23 · 167 descritores)** | `tic.COMP.campo` (+ `.x`) | **FALTAVA** | **✓ A TABELA DO INSPECTOR** |
| Criar TIC (preset + nomes únicos) | `spawn(tipo,x,y,z)` | ✓ (0.12-U) | ✓ |
| Destruir TIC (soft) | `destroy(alvo)` | ✓ (1.2.5) | ✓ |
| **Montar componente** | `attach("tic","Comp")` | **FALTAVA** | **✓ (o núcleo da bridge)** |
| Remover componente | — | FALTAVA | FALTA (dívida: o detach é só da bridge) |
| Animação (importar/parar/blend) | `Import.Animation`/stop/blend | ✓ (0.11-S) | ✓ |
| Som (tocar/parar/bus do mixer) | `playSound`/`stopSound` | ✓ (1.2.5/1.2.11) | ✓ |
| Diálogo (abrir/fechar/estado) | `dialog`/`dialogClose`/`dialogoAtivo` | ✓ (1.2.12) | ✓ |
| Editar FALAS de diálogo | — | FALTA | FALTA (a aba Diálogos da UI) |
| UI: LER botões | `uiPressed(alvo)` | ✓ (1.2.11) | ✓ |
| UI: CRIAR elementos | — | FALTA | FALTA (o uiAddElement é op da bridge — dívida) |
| UI: props dos WIDGETS (vmin/vmax/valor…) | — | FALTA | **✓ (o Control INTEIRO pela tabela — `tic.Control.valor=0.5`)** |
| Cenas (transição/nome) | `transition.for`/cena atual | ✓ (0.9.2) | ✓ |
| Física (colisões/toques) | `hit`/`entered`/`exited`/`raycast` | ✓ (1.2.6) | ✓ |
| Água/vento (consultas) | `aguaAltura`/`windForce` | ✓ (1.2.9/1.2.8) | ✓ |
| Câmara (3.ª pessoa/olhar) | camrig/camdrag | ✓ (0.12-X) | ✓ |
| Relógio/dt | `Deltatime.Increment`/dt | ✓ | ✓ |

**O ESSENCIAL entrou**: a linha que faltava era a das PROPS (a
linguagem lia SÓ pos/rot/escala/cor/name/visible/active — os 167
campos dos componentes estavam fora). Com o adendo, TUDO o que o
Inspector edita, o script edita — pela MESMA tabela, com a MESMA
defesa (os clamps, os afterSet, as recusas que ensinam).

## §3 O que foi implementado

- **O ADAPTADOR (`editor-bridge/VoniReflect.h/.cpp` NOVO)**: o
  `compPropGetVoni`/`compPropSetVoni` — a tabela → `voni::Value` (a
  conversão do protocolo: `%.4g`→Num · `sim/não`→Bool · o id→Txt ·
  `a,b,c`→Vec3 · **o RGBA→Texto "r,g,b,a"** — a linguagem não tem
  Vec4; um Vec3 no vec4 é RECUSADO (o alfa nunca muda em silêncio); a
  escrita converte para o Json TIPADO que o `pd.write` exige).
- **O CAMINHO PARTILHADO**: o `componentByName` MUDA-SE do
  EditorBridge.cpp para o ComponentProps (a reflexão lê e escreve POR
  ELA — a bridge e a V.ONI chegam à instância pelo MESMO sítio); o
  `attachComponentToTic` é o NÚCLEO do attach EXTRAÍDO do op (o
  attachable/requires do CompMeta · uma só defesa); o
  `markSnapshotDirty` público (a UI vê a mudança no MESMO frame).
- **OS HOOKS (o padrão do transition/áudio/diálogos)**: o EngineHost
  ganha `CompPropGetFn`/`CompPropSetFn`/`CompAttachFn` NO FIM do
  construtor (append-only); o `getProp`/`setProp` estendem a CADEIA —
  o `tic.COMP.campo` resolve pela tabela quando chain[0] não é prop de
  TIC (os `.x/.y/.z` SEGUEM a funcionar sobre o valor); o VoniSystem
  ganha `setCompPropFns`/`setCompAttachFn`; o main instala tudo.
- **O COMANDO `attach("tic", "Componente")`**: o `cmdAttach` no VM (o
  molde do destroy — o alvo aceita Texto OU valor TIC) + o virtual NO
  FIM da vtable do Host (a lição ABI: append-only SEMPRE).
- **O REGISTO**: as entradas «propriedades de componente» e «attach»
  NO FIM do kEntries (a regra) com Docs completas — e a
  `VONI_referencia.md` + `llms-full.txt` REGENERADAS pelo voni_refgen
  (a bijeção R-013 byte a byte volta ao verde).

## §4 Provas

- **7 pins NOVOS (tests/test_voni_reflexao.cpp)**: a escrita E a
  leitura Num pela linguagem (o volume 0.5; o export confirma o valor
  que VOLTOU) · o Bool (`loop=true`) e a ESCOLHA lida como Texto
  canónico («efeitos») · o `.x` do Vec3 (o tint: SÓ o x muda) · o
  RGBA como Texto nos DOIS sentidos COM o Vec3 RECUSADO (o erro diz
  porquê) · os 4 erros que ensinam (o componente fora da tabela · o
  TIC sem o componente DIZENDO o attach · a prop desconhecida · o tipo
  que não serve com o QUE era e o QUE veio) · o attach (monta · o
  duplicado recusa «já tem» · o desconhecido recusa «registo») · o
  MESMO caminho da bridge (o afterSet corre — o clamp do pitch 5→2;
  o Bool recusa Num — a defesa estrita de sempre).
- **A FASE 1.2.25 do c33_virtual (3 checks, o caminho REAL do
  device)**: em Play os TRÊS scripts correm no VoniSystem com os
  hooks que o main instala — o Motor ESCREVE volume=0.5 pela tabela ·
  o Motor2 MONTA o AudioPlayer na sirene pelo attach · o Motor3 LÊ o
  bus «efeitos» (o export do VoniSystem confirma); a limpeza sai de
  Play e apaga os TICs.
- **Suite local: 1528 testes — 1527 OK + a ambiental de sempre** (o
  R-039 ENOSPC do disco da sandbox; o CI é o árbitro).
- **check_main VERDE** (o main.cpp com os hooks compila nos stubs do
  hospedeiro) · a referência regenerada aferrada pela bijeção R-013.

## §5 Compat

- A ABI segue append-only (os virtuals NO FIM da vtable; os parâmetros
  NO FIM do construtor; os hooks a nullptr = o comportamento de
  sempre com o erro honesto «indisponível neste hospedeiro»).
- O protocolo da bridge NÃO mudou (nenhum op novo; o attach da V.ONI
  REUTILIZA o núcleo do op de sempre — uma só defesa).
- Os nomes da reflexão são os do REGISTO (AguaComp…), NÃO os labels PT
  do Inspector — o MESMO vocabulário do .goni e do setComponentProp
  (os scripts e o formato não podem divergir).

## §6 Gates

docs_lint · docs_lint_state · ui_vocab · theme_hex (zero hex novo) ·
hierarchy · release-identity 1.2.25/188 · scope (o VoniReflect vive no
editor-bridge/ — dentro do ci/scope.txt de sempre).

## §7 O que testar no C33

1. **A escrita pela linguagem** — crie um TIC «Audio» e um TIC com
   script; no script: `buzina.AudioPlayer.volume=0.5` (o nome do TIC
   de áudio) — em Play o volume MEXE (a pré-escuta fica mais baixa).
2. **A leitura** — `v++@+v=0` + `v=buzina.AudioPlayer.volume` + o
   `View P` — o valor publicado é o da TABELA.
3. **O attach** — `attach("alvo", "AudioPlayer")` num TIC sem áudio:
   o componente APARECE no Inspector (o MESMO caminho do botão «+»).
4. **Os erros que ensinam** — escreva de propósito
   `alvo.NaoExiste.x=1` no script: a Consola diz que o componente não
   faz parte da tabela e aponta a Docs.
5. **A referência** — o ScriptWorkspace completa «propriedades de
   componente» e «attach» (o Tab usa os skeletons novos).

## §8 Dívida honesta

- **As Docs V.ONI no Kotlin** (o achado da §1) — proposta colada no
  §1; só com o CONTINUAR do dono (a cláusula calma da casa).
- O **detach** por V.ONI e o **criar-elementos-de-UI** por V.ONI (o
  uiAddElement) ficam como dívida DECLARADA (a §2 marca os sítios).
- A cadeia `variávelTIC.COMP.campo` (o caminho pela VARIÁVEL em vez
  do nome nu) não resolve o componente (o `valuePath` anda UM segmento
  de cada vez) — o nome nu (`buzina.AudioPlayer.volume`) é a forma
  documentada; a variável + props de TIC segue a funcionar como sempre.
- O Inspector C++ CLÁSSICO segue sem as linhas vmin/vmax/valor (a
  dívida da 1.2.22 §7 — o COMPOSE é o Inspector da casa).
