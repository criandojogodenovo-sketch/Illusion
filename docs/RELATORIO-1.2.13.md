# RELATORIO-1.2.13.md — A TABELA DE REFLEXÃO DO INSPECTOR (o Bloco A da fase de paridade)

> Campanha 1.2.13 · 2026-12-06 · branch `wip/paridade-1.2.13` (a FASE DE
> PARIDADE E REPARAÇÃO do dono — Bloco A de 8)
> **Identidade da build: versionCode 176 · versionName '1.2.13'**
> (app/build.gradle — o gate R-015 afere o par.)
> O pedido do dono (a auditoria dos prints do C33 1.2.9): «Inspector
> genérico por componente: em vez de registar campo a campo, publica todas
> as props do componente pela mesma tabela que o motor usa (reflexão por
> componente), com tipos (número, bool, cor, vector, texto, enum, asset).
> O gate R-078 continua a aferir.»

## §0 Sumário em uma frase

O Inspector deixou de ter TRÊS listas manualmente sincronizadas (a
publicação no `componentsJson`, a lista branca no `setComponentPropValue`
e os metadados repetidos) e passou a ter UMA: a tabela de reflexão
`editor-bridge/ComponentProps.h/.cpp` — 23 componentes · 148 campos
editáveis com leitura+escrita+metadados NO MESMO Sítio — e a bridge
PASSOU A PERCORRER a tabela para publicar E para escrever (o trio do
R-078 fechado POR CONSTRUÇÃO), com os TIPOS pedidos (número/bool/cor/
vector/texto/enum/asset), as condições de visibilidade (o range da luz
direcional, os raios 3D do áudio, os campos por kind do Canva) e o
clima/tipo/perfil/projeção promovidos a ESCOLHAS com os ids canónicos do
.goni.

## §1 O que foi feito (código de produto)

### §1.1 A TABELA — editor-bridge/ComponentProps.h/.cpp (NOVO)

O `PropDesc` é o contrato de UMA propriedade: `id` (o contrato do
setComponentProp — INALTERADO, a UI e os pins antigos não mudam um
byte), `label` PT, `type` (Num/Bool/Str/Vec/Choice/Asset — os chars
n/b/s/a/e/t do protocolo + o 't' de asset da fase), `writable`, os
limites (min/max/step; o max DINÂMICO da Spot lê o outer CORRENTE), o
`hex`/`linear` das cores, as `choices` (os ids canónicos do .goni), a
CONDIÇÃO `visible` (a prop só existe no estado em que faz sentido) e o
par `read`/`write` (o valor como string do protocolo; a defesa vive no
write: tipos estritos, clamps, re-nascimentos). O `CompDesc` junta o
nome do registo, o rótulo, as props, a DICA (o Dialog/NPC continuam a
apontar para a aba Diálogos), o RÓTULO DINÂMICO (o Control nomeia-se
pelo kind) e o `afterSet` do COMPONENTE (clampFields/resetRuntime/o
clima que RE-APLICA ao emissor alvo pela FONTE ÚNICA
`applyWeatherToTarget` — o pós-escrita pertence ao motor, não à prop).

Os BINDS genéricos (member pointer como parâmetro de template — C++17)
cobrem os campos simples (`readF32<C,&C::campo>`); os especiais (a luz
que publica a CÓPIA CLAMPADA, o `shapes.front()` do colisor, o
`resize()` do terreno, o emissivo que escreve os 3 canais, o switch de
defaults do BodyComp ao trocar a forma) têm o par read/write explícito
AO LADO dos metadados — quem lê a tabela vê o contrato INTEIRO. A regra
estrutural: **sem escritor = só leitura** (o helper desliga o `w` —
o pin dos prints «campo editável que não grava» morre por construção).

REGRA DOS DOIS CMAKELISTS cumprida (`git grep ComponentProps.cpp` →
tests/CMakeLists.txt ×2 + app/src/main/cpp/CMakeLists.txt).

### §1.2 A BRIDGE PERCORRE A TABELA — EditorBridge.cpp (3490 → 2493 linhas)

O `componentsJson` percorre a tabela (`publishComp`: cada prop com os
metadados — o valor, o tipo, os limites, o hex, o linear NOVO para o
seletor de cor do próximo bloco, as choices; o `visible` decide SE a
prop existe neste estado). O `setComponentPropValue` percorre a MESMA
tabela (`compDescOf` → a prop → o write → o afterSet): fora da tabela =
fora da lista branca (a recusa honesta de sempre); prop sem escritor =
recusa; tipo torto = recusa (nunca mais escreve 0 às escondidas — os
helpers exigem o tipo certo e finito). A ORDEM de publicação é a ORDEM
da 1.2.12 (byte a byte — o pin `reflexao_publish_os_ids_de_sempre`
afere o conjunto E a sequência de TODOS os componentes). O
`script::describe` do Script continua o extra de sempre (o bloco da
V.ONI do TIC).

### §1.3 OS TIPOS — enum e asset no protocolo

Promovidos a ESCOLHAS ('e' com as choices canónicas — os MESMOS ids que
a lista branca já aceitava): `BodyComp.type/shape/windp`,
`Camera.projection`, `AmbientEnvironment.weather` (o print do dono
«Clima sem campos próprios» agora abre um seletor nenhum/chuva/neve/
trovoada). O ASSET ('t') nasce nos caminhos (mesh/tex*/clip/tex do
terreno/HDRI/textura do Canva) com os placeholders honestos de sempre
(«(primitiva)»/«(sem)»/«(tint)»/«(procedural)») — o PICKER dos
importados chega no bloco da malha/terreno (G); por ora editam-se como
caminho. O `linear:true` na cor da luz (o seletor converte à exibição —
o Kotlin lia `comp == "Light" && id == "color"` hardcodado; agora lê o
METADADO da engine).

### §1.4 O GATE R-078 (scripts/check_inspector_props.py) — a tabela É a aferição

O gate continua a aferir o TRIO, agora contra a tabela de reflexão: (1)
cada entrada da AUDITORIA existe na tabela e é editável; (2) o wiring
(`publishComp(list, "Comp"` na bridge); (3) o save/load do serializer
pela chave (as chaves divergem dos ids — lod→lodDist, max→maxP,
skyColor→sky; as camadas tex2/3/4 do terreno seguem pelo padrão
`"tex%u"` do serializer). O INVERSO também: nada EDITÁVEL na tabela
FORA da auditoria (é isto que apanha o «campo novo sem gravação» no
commit, não no device). Veredito: **148 campos editáveis com o caminho
completo** (era 146; +tex2/3/4 literais). O selo RUNTIME do
`AnimationPlayer.playing` continua exigido no InspectorPanel.

### §1.5 O KOTLIN lê os metadados (EditorClient.kt + InspectorPanel.kt)

O `PropInfo` ganha `linear`; o decode aceita o tipo 't' (asset) como
editável-por-caminho; o `ArrayField` usa `prop.linear` (o hardcode da
luz morre — a ENGINE diz qual cor é linear). Os arquivos foram lidos
DUAS vezes (a regra da casa) antes de tocar.

## §2 Provas (pins e c33_virtual)

- **5 pins NOVOS** (tests/test_reflexao1213.cpp): a tabela cobre os 23
  componentes com ids únicos e leitor/escritor coerentes; o publish é a
  ORDEM exata da 1.2.12 (16 componentes com os ids conjunctos listados
  um a um); a escrita pela tabela com as defesas (fov clamp 170, o
  clima chuva RE-APLICA ao emissor do MESMO TIC — o count escala pela
  intensidade, a cor da água escreve, o mesh SÓ LEITURA recusa, a
  prop desconhecida recusa, o tipo torto recusa); as CONDIÇÕES
  (a direcional sem range, a Spot com ângulos, os raios 3D do áudio
  só com posicional LIGADO pela própria bridge, o colisor vazio só
  publica a contagem); os TIPOS (o enum com as 3 escolhas do type, o
  asset 't' com o placeholder, o linear da cor da luz).
- **FASE 1.2.13 do c33_virtual** (7 checks): os TICs DOS PRINTS
  (Água/Vegetação/Corda/Vento/Chuva) publicam OS SEUS campos no snapshot
  do device virtual — o print «Inspector só mostra nome/visível/
  Componentes» fica COBERTO pela tabela no caminho inteiro; a escrita
  `wave=0.75` muda o componente e o ECO publica «0.75» no snapshot
  seguinte; a prop desconhecida recusa.
- **Mutações coladas** (§4): M-Ra (o mesh ganha escritor) → 2 pins
  vermelhos + o gate R-078 vermelho; M-Rb (o publish ignora o visible)
  → 1 pin vermelho + 1 CRASH (o visible é também a GUARDA do
  shapes.front() vazio).

## §3 Compat

NENHUM formato mudou (.goni/.gmesh byte a byte — a tabela lê/escreve os
MESMOS campos pelas MESMAS chaves). O protocolo só GANHOU campos
aditivos: `choices` nas props promovidas a escolha (a UI antiga lia
's'; a nova lê 'e' com o MESMO valor canónico — o InspectorPanel já
tinha o ChoiceField), `linear` (aditivo, ignorado pela UI antiga) e o
char 't' (a UI antiga trata como não-editável — a nova edita por
caminho). Os pins antigos TODOS verdes sem edição (exceto UM: o pin do
`bridge_attach_catalogo` aferia o shape como 's' — recalibrado para
'e' com o comentário da mudança; os ids/valores continuam os MESMOS).

## §4 Mutações (quebrar → vermelho → repor → verde)

```
M-Ra — o MeshRenderer.mesh ganha um ESCRITOR na tabela (a classe exata
       do bug do R-078: campo «editável» sem caminho de gravação):
  reflexao_escrita_pela_tabela_com_defesas ... FALHOU  (mr->meshPath == meshAntes)
  reflexao_tipos_enum_asset_linear         ... FALHOU  (mw->boolean == false)
  inspector-props: VERMELHO — MeshRenderer.mesh: EDITÁVEL na tabela de
  reflexão SEM entrada na auditoria do R-078
  (reposto → os 5 pins verdes + o gate VERDE)

M-Rb — o publishComp IGNORA o visible (publica o que não existe no
       estado — o campo fantasma):
  reflexao_publish_os_ids_de_sempre ... FALHOU  (o Collider com forma
  esfera publica he/hh — o conjunto diverge)
  reflexao_condicoes_de_visibilidade ... [CRASH sinal 11] (o colisor
  VAZIO publica o form → shapes.front() no vetor vazio — o visible é
  também a GUARDA de leitura)
  (reposto → os 5 pins verdes)
```

## §5 Suite e gates

- Suite completa SEM GONI_SKIP: **1498 testes — 1497 OK + a ambiental de
  sempre** (R-039 ENOSPC do disco da sandbox — `errno 28` no bloco LOD;
  o CI é o árbitro).
- c33_virtual: **1197/0** (1190 + os 7 da FASE 1.2.13).
- Gates TODOS verdes DEPOIS da última edição de docs (a lista na §7).
- R-078: **148 campos** (era 146; +tex2/3/4 literais na tabela).

## §6 O que testar no C33 (a lista do dono)

1. **Os TICs dos prints** — abra um projeto e crie Água, Vegetação,
   Corda, Vento e Chuva: no Inspector, cada um tem AGORA os seus campos
   (a Água com cor/transparência/altura de onda; o Vento com direção/
   força; a Chuva com o seletor de clima). A ordem e o conteúdo têm de
   ser os MESMOS de sempre (nada desapareceu — a auditoria §2 do pin).
2. **O seletor do clima** — o campo «clima» abre a lista nenhum/chuva/
   neve/trovoada (era texto livre); escolher «chuva» muda o emissor do
   MESMO TIC no frame seguinte.
3. **A recusa honesta** — o campo «malha» continua SÓ LEITURA (o picker
   de malha importada é o próximo bloco); mudar um valor e sair do app
   recarrega O MESMO valor (o trio tabela↔serializer).
4. **A luz direcional** — sem «alcance» e sem ângulos no Inspector (só a
   pontual tem alcance; só a spot tem ângulos — quem vir mais está a ver
   um bug).
5. **O áudio 3D** — desligar/ligar o «3D» faz os raios mín/máx
   desaparecer/aparecer no MESMO frame.

## §7 Gates (verdes depois da última edição de docs)

docs_lint · docs_lint_state · R-078 (148) · gmesh_docs · ui_vocab ·
theme_hex · hierarchy · D20 · jni_parity · projects_ui · overlay ×2 ·
reload · glyph · check_main · link_parity (138 TUs) · scope ·
release-identity 1.2.13/176.

## §8 Dívida honesta

- O PICKER de assets (a lista dos importados no campo 't') e a
  ATRIBUIÇÃO de malha importada são o **Bloco G** — o 't' já viaja no
  protocolo, a UI edita por caminho.
- O seletor de COR (amostras + HSL/alfa + hex) é o **Bloco F** — o
  `linear` já viaja nos metadados para ele.
- A causa REAL do print 1.2.9 «Água/Vegetação/Corda não desenham» não é
  reproduzível no código (os renderers existem e compilam no virtual) —
  o **Bloco B** traz o diagnóstico VISÍVEL na Consola (shader/
  glGetError/posição/contagem de draws) para o dono ver no device.
