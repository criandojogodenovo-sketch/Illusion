# ILLUSION 1.2.2 — diagnóstico e layout do primeiro frame

RC1: `versionCode 143`. O capturador no Realme C33 registou
`IllegalFormatConversionException: d != java.lang.Float` em
`OverlayDiag.viewportOrigin`, chamado por `ViewportHole.onGloballyPositioned`.
A expressão tinha duas strings ligadas por `+`; `.format(...)` ligava-se
apenas à segunda, começando por `%d` com um `Float` na primeira posição.

O log agora interpola valores tipados e arredonda coordenadas Float apenas
para a mensagem, sem alterar a geometria enviada à engine. Todas as funções
do `OverlayDiag` isolam a recolha, a conversão e a emissão. O
`OverlayHost` protege também a recolha exclusiva de diagnóstico e os posts.
Na comparação `7c15a7e..2307b43`, esta foi a única chamada adicionada a um
formatador posicional no código Java/Kotlin. O outro formato novo, no log
nativo `viewport USADO`, usa seis `double` e uma string para seis `%.0f`
e um `%s`; ficou protegido contra exceções C++.

O gate rejeita formatadores posicionais no `OverlayDiag`. O teste JVM
compila o ficheiro real e chama os oito pontos de entrada com valores
típicos e com falhas injetadas. O capturador e a cópia local da stack no
Hub continuam disponíveis. A confirmação da abertura do editor no C33
não foi realizada nesta build.
## RC2 — `versionCode 144`

O dono confirmou no C33 que o RC1 abriu o editor. No RC2, a área útil é
medida depois dos insets. O painel inferior usa no máximo 35% da altura
útil e muda para gaveta sobreposta se não couber no dock; a altura do
retângulo 3D conserva pelo menos 45%. Hierarquia e Inspector passam a
rolar. As ações que não cabem na barra entram no menu de ações.

A v1.1.0 já tinha a cor de fundo opaca na raiz Compose. O diálogo maior
do editor podia cobrir a superfície nativa inteira, embora o passe de
céu e grelha continuasse em drawTics. O RC2 deixa o centro transparente
e pinta apenas as faixas reservadas pelos insets. São achados de código;
o efeito deve ser conferido por screenshot no C33.

## RC3 — `versionCode 145`

O Compose só registava o primeiro ponteiro e descartava os IDs ainda não
registados no loop; não havia caminho para um segundo dedo entrar. O novo
tracker regista cada transição de down e reserva um slot único até up ou
cancel. O envio segue em píxeis EGL: local do Compose mais a origem da
viewport, calculada com as origens de ecrã do Dialog e da superfície.
O rect publicado usa a mesma origem inteira que os toques; o log nativo
compara com o rect realmente escolhido pelo frame, incluindo fallback.

Na 1.1.0 o editor clássico recebia os IDs de `AMotionEvent` pelo
`AInputQueue`. O cálculo de órbita em X/Y, zoom por distância, pan pelo
ponto médio, seleção e gizmo permanece nativo. A fila do Compose agora
preserva os edges e a posição de release entre frames. A barra flutuante
e os painéis conservam prioridade na sua área; não há filtro por eixo na
área visível da viewport. O teste físico da RC3 ainda não foi realizado.

No C33, abrir a mesma cena da RC2 e testar separadamente: órbita só em X,
órbita só em Y, pinch sem deslocar o centro, pan de dois dedos mantendo
a distância, tap para selecionar e drag de uma alça do gizmo. Confirmar
também que usar a toolbar ou redimensionar um painel não move a câmara.
Depois guardar `adb logcat -d -s ILLUSION/OVERLAY GONI_VV`; o Compose
regista o espaço local e de superfície e o nativo indica `inside` e se
usou o rect do Compose ou o fallback.

## RC4 — `versionCode 146`

Reprodução no host com a ponte da RC3 (três TICs de preparação, seguidos
de `PlayerBody3D` e `StaticBody3D`). Trecho do JSON emitido, não capturado
no C33:

```json
[
  {"h":4.2949673e+09,"n":"PlayerBody3D","k":"mesh","v":true,"c":[]},
  {"h":4.2949673e+09,"n":"StaticBody3D","k":"mesh","v":true,"c":[]}
]
```

Os handles no motor eram `4294967299` (geração 1, slot 3) e
`4294967300` (geração 1, slot 4). A serialização genérica de JSON
`%.9g` arredondava ambos para `4.2949673e+09`; o Kotlin transformava
ambos no `Long` `4294967300`, usado diretamente pela Hierarquia. Não
era truncamento para 32 bits nem colisão com cabeçalho ou linha vazia.

A ponte usa agora strings decimais sem perda de bits para handles
na árvore, seleção, Inspector e comandos (incluindo o pai). Não se
altera o formato de números do JSON genérico ou o alocador do motor.
O decoder rejeita handles inválidos ou repetidos na árvore inteira,
e a lista visível volta a deduplicar por handle.

| Lista do editor | Chave anterior | RC4 |
| --- | --- | --- |
| Hierarquia | `header`, `search`, `empty`; `node.handle` | `hierarchy/chrome:<nome>`; `hierarchy/tic:<handle>` |
| Assets (lista e grelha) | `rel` | `assets/project:<rel>` |
| Assets (importador público) | `abs` | `assets/public:<abs>` |
| Consola | implícita, posição na lista | `console/line:<dispositivo:inode:offset>` do ficheiro de log |
| Inspector | nenhum `LazyColumn`/`LazyRow` no painel | a mesma `Column`; o seu diálogo de componentes está abaixo |
| Menu `+` Criar TIC | `cat_<categoria>`; nome do preset | `presets/category:<categoria>`; `presets/item:<nome>` |
| Adicionar componente | `cat_<categoria>`; nome no registo | `components/category:<categoria>`; `components/item:<nome>` |

Não há `LazyRow` no editor Compose. O teste de integração verifica o
snapshot contra todos os handles ativos a cada criação de três
instâncias de cada preset (incluindo Câmara), duplicação, remoção e
reutilização de slot. No C33 ainda é preciso repetir a criação do TIC
estático e confirmar seleção, duplicação e remoção na mesma cena.

## RC5 — `versionCode 147` — alterações para ensaio no C33

- A barra inferior fixa deixa de fazer parte do layout. Assets, Consola e
  Animação abrem a partir da toolbar em diálogos separados com cabeçalho,
  fechar e scroll no conteúdo. A altura inicial é 85% da área útil; Assets
  é uma janela com alça de redimensionamento e limites próprios. Nenhum
  diálogo entra no orçamento da viewport (altura útil menos as duas barras).
- O Inspector mantém a alça no dock e tem ação para abrir uma vista expandida.
  Os campos são empilhados e o conteúdo tem scroll vertical. `forma`,
  `vel x`, `vel y` e `no chão` são campos de **Corpo 3D**; `fonte` pertence
  a **Input**. A velocidade, o estado no chão e a fonte são só de leitura.
- A RC4 fechava o diálogo logo após enfileirar o pedido de componente.
  Não havia resposta correlacionada da engine para dizer se aplicou.
  A RC5 envia uma identidade por pedido, aguarda o eco e apresenta o motivo
  se recusado. O diálogo maior tem scroll próprio; a validação do toque
  nesse diálogo no C33 permanece pendente.

### Evidência a recolher no C33

1. Na mesma cena, screenshot sem janelas e de cada uma das três janelas
   abertas. Experimentar a alça de Assets e fechar; verificar que o rect
   da viewport não perdeu altura.
2. Selecionar um Player, fotografar o Inspector no dock e expandido,
   percorrendo **Corpo 3D** e **Input** até mostrar todos os campos acima.
3. Capturar o diálogo de componentes aberto e uma recusa visível
   (`TouchControls` num TIC sem `InputMap`), depois adicionar `InputMap` e
   repetir. Guardar `adb logcat -d -s EditorAttach GONI_VV ILLUSION/OVERLAY`.
4. Numa cópia de teste da cena, registar o resultado no aparelho para os
   17 nomes do catálogo: `Transform3D`, `MeshRenderer`, `InputMap`,
   `BodyComp`, `TouchControls`, `UiCanvas`, `Camera`, `AnimationPlayer`,
   `Skeleton`, `AudioPlayer`, `Script`, `Environment`, `Control`, `UIRoot`,
   `ParticleEmitter`, `WindTIC`, `AmbientEnvironment`. Usar um TIC novo
   por teste para não confundir duplicado com recusa; se necessário,
   recomeçar a cena para a Câmara. `Transform3D` já vem normalmente no
   TIC, e `UiCanvas`, `Skeleton`, `Control` e `UIRoot` não são de adição
   manual pelo Inspector. `TouchControls` exige `InputMap` no mesmo TIC.
   Anotar adicionado, já presente, recusa prevista ou falha inesperada.

O capturador de crashes continua no APK. Não há screenshots desta build
nem resultados dos 17 componentes obtidos no aparelho.

## RC6 — `versionCode 148` — revisão antes do ensaio no aparelho

O catálogo indica `Transform3D` como presente quando `inspector.t`
contém o transform do TIC; num TIC sem Transform, os nove campos não
são mostrados com valores de fallback. A ação de adicionar e as secções de
componentes ficam antes dos nove campos para reduzir o scroll necessário.
A alça de Assets acumula os deslocamentos sem depender da cadência de
recomposição. O filtro da Consola deixa de ser comprimido a 38 dp.

O plano de capturas da RC5 vale também para a RC6. O ensaio no aparelho,
incluindo os 17 resultados físicos, não está verificado.

## RC7 — `versionCode 149` — Hub de entrada

O fundo do Hub ocupa a janela. O centro inicial fica livre; o wordmark e
as quatro ações são protegidos por um scrim vertical. Apenas a ação ativa
abre painel. A coordenada medida do botão guia o olhar; Fechar, Voltar do
sistema ou tocar novamente no botão limpa o alvo. A interface usa vidro
translúcido sem blur. A preferência de movimento reduzido também respeita
a duração de animação zero do sistema.

Projetos abre em Recentes (editados nos últimos 30 dias). Antigos inclui
os que antecedem esse prazo, e Todos ordena alfabeticamente. A lista rola
no próprio painel. Importar usa o seletor de pastas existente. Criar
separa projeto novo de Básico e Plataforma, que são gravados no primeiro
arranque de um projeto novo; um projeto existente não é substituído.

Os callbacks e operações do Hub passam por `runCatching`. Cancelamento
não é engolido; erros fatais de composição ou Android mantêm o caminho
para `CrashCaptureApplication`. A presença de uma build ou testes
estruturais não comprova o layout num Realme C33 físico.

## RC8 — `versionCode 150` — criar a partir de modelo

Capturas reais da RC7 no emulador Android 13 (x86_64, 1600×720,
320 dpi) mostraram o título, os quatro painéis, o olhar com a pupila
contraída, o regresso ao centro e os separadores de Projetos com scroll.
Com a barra de navegação do Android visível, a captura do formulário de
modelo mostrou as ações abaixo da área visível. A RC8 separa a escolha
do modelo da edição de nome e põe «Voltar» e «Escolher pasta» fora do
scroll do campo, para não depender da altura livre ao abrir o teclado.
Não houve ensaio no Realme C33 físico.

## RC9 — `versionCode 151` — teclado em landscape

Na captura RC8 com o teclado aberto, o Android deslocava o painel para
cima e escondia o campo. O Hub solicita redimensionamento pelo IME e
reserva a altura restante ao campo e às ações enquanto se escreve.
O botão Concluir do teclado termina a edição sem descartar o nome.

## RC10 — `versionCode 152` — fase 1: script

O editor C++ clássico existe (`ui/ScriptEditor.cpp`; histórico a partir
pelo menos de `5c6c5c9`) e permanece acessível pela UI clássica. O novo
workspace Compose usa o compilador V.ONI, dados do componente do TIC e
armazenamento do projeto através da ponte. Verificar a criação, a escolha
por Assets, associação e reabertura, erros com linha, e a área de edição
com teclado aberto em landscape. Capturas de emulador não equivalem ao
Realme C33 físico.

## RC11 — `versionCode 153` — fase 2: Inspector e timeline

Assets, Consola e Animação usam janelas de vidro sem blur, com altura
inicial de 85% da área útil. As janelas não participam do cálculo da
altura da viewport. O Inspector usa scroll próprio, etiquetas por cima
dos valores e campos à largura do painel. A timeline permite pré-visualizar
clips e acrescentar ou mover chaves de posição, rotação e escala do TIC.
Faixas de esqueleto/UI não são editáveis nesta timeline Compose. Ver
`AUDITORIA-COMPONENTES-C33.md` para as 17 entradas do catálogo. O layout,
os gestos e a legibilidade ainda precisam de validação física no C33.

## RC12 — `versionCode 154` — fase 3: Definições

O Hub e o editor partilham a preferência persistida da resolução do
viewport 3D Compose. Modos escalados desenham num FBO; 100% usa a
superfície nativa. A página mostra os pixels e FPS apresentados, com
referência de 100% medida na mesma dimensão quando disponível. Ver
`DEFINICOES-RENDER.md` para limites, fallback e opções que não são ligadas
à renderização. O teste OpenGL em Linux não é captura de Android nem
aprovação do Realme C33.

## RC13 — `versionCode 155` — barra de símbolos e teclado

A captura RC10 no emulador Android 13 a 1600×720 mostrou o cursor na
linha de edição, mas o teclado cobriu parte da barra de símbolos. A
barra passa para cima da área editável e a janela pede redimensionamento
com o teclado. Validar ambos no emulador e no C33 físico.

## RC14 — `versionCode 156` — área visível com teclado

No emulador a RC13 mostrou os símbolos completos, mas o próprio código
continuou atrás do teclado. Quando a janela não recebe o inset esperado,
a RC14 consulta a área visível do Android e combina os dois limites sem
somar duas vezes o teclado ou a barra de navegação. Falta ensaio visual.

## RC15 — `versionCode 157` — voltar nas Definições do editor

O emulador abriu e editou o script curto com o teclado visível na RC14,
mas reproduziu um crash ao abrir as Definições pelo editor.
A janela da NativeActivity não fornecia o dispatcher AndroidX de voltar.
A RC15 fornece esse dispatcher e liga-o à navegação da janela. Confirmar
abertura, voltar e reabertura no Android. O capturador permanece ativo.

## Ensaio de Assets e Elegen Script — `versionCode 158`

Derivado da RC15. A listagem dos dois seletores usa a raiz do projeto e o
armazenamento SAF mantém o documento e a autorização de árvore originais.
O editor Elegen e o capturador da RC15 são mantidos. Para recolher logs e
capturas no Realme C33, seguir `C33-ASSETS.md`. Sem validação física.

## ANIM-IMPORT F1 — GLB/glTF completo — `versionCode 159`

A fase F1 da campanha ANIM-IMPORT (a auditoria F0 confirmada pelo dono):
o conversor STREAMING escreve ossos+pesos nos blocos (BACKLOG 0.10-A (1)
fechado — o modelo com pele acima de 65535 vértices entra em vez de falhar),
o import EXPANDIDO anexa o .gm à peça skinada (BACKLOG 0.10-A (2) fechado
— os clips deixam de ficar órfãos), o REMAP dos JOINTS_0 corrige o bug
latente da ordem original vs esqueleto pais-primeiro, e os avisos honestos
de morph targets/câmaras/luzes/jpeg chegam ao log e ao toast (nunca
silêncio). O relatório próprio: `RELATORIO-ANIM-IMPORT-F1.md`. Sem
validação visual no Realme C33 físico (as regras da campanha: nada
declarado concluído sem a screenshot real do dispositivo).

## ANIM-IMPORT F2 — FBX 7.x (binário E ASCII) — `versionCode 160`

A fase F2 da campanha ANIM-IMPORT: o parser FBX 7.1-7.7 (registos u32 E
u64) + o ASCII 7.x + o decoder zlib/DEFLATE PURO (os arrays comprimidos do
binário), o subconjunto REAL documentado no `docs/FBX_formato.md`
(geometria triangulada em leque · material por nome com a diffuse · pele
LimbNode/Cluster com o inverse bind e o cap de 4 influências · clips com o
ktime exato 46186158000/s) e os avisos honestos do que fica fora
(câmaras/luzes/texturas/blendshapes contam e logam — nunca silêncio). A
saída é um `GltfModel`: o MESMO downstream do glTF (merge em mundo →
.gmesh → .gm). O relatório próprio: `RELATORIO-ANIM-IMPORT-F2.md`. Sem
validação visual no Realme C33 físico (as regras da campanha: nada
declarado concluído sem a screenshot real do dispositivo).

## ANIM-IMPORT F2 · A CURA DO CACHE STALE — a Perna 3 do 0.11-T-FIX (mesmo `versionCode 160`)

A caça ao crash intermitente da suíte que BARAVA o push da F2 (o perfil
§4.1 de sempre: wild-write invisível ao TSAN/ASan): a causa PROVADA era o
cache `thread_local` do `rangeIsFileBacked` que SOBREVIVIA ao munmap —
o malloc reciclava o buraco do ficheiro desmapeado para heap/anónimas e
um `dropRange` seguinte acertava o REGISTO MORTO: `madvise` sobre
anónimas, páginas inteiras a zero (o KERNEL a escrever — por isso o TSAN
não via corrida nenhuma). A CURA: a GERAÇÃO (`gMapGeneration` sobe em
cada `unmapFile64`; o cache só responde com a geração IGUAL) + o span do
madvise confinado às páginas inteiras do range. Red→green provado no pin
`fix_p1_cache_stale_morre_no_munmap` (a anónima NO buraco: FALSE +
conteúdo intacto; antes: TRUE + ZEROADA). As manifestações ≤4-workers
desta sandbox MORRERAM; o residual ≥7 workers forçados segue ABERTO
(pré-existente na base — o §3 do relatório da Perna 3). O relatório
próprio: `RELATORIO-0.11-T-FIX-PERNA3-CACHE.md`. Sem validação visual
no Realme C33 físico (as regras da campanha: nada declarado concluído
sem a screenshot real do dispositivo).


## ANIM-IMPORT F3 — Animação separada + retargeting por nome — `versionCode 161`

A fase F3: o .glb/.gltf SEM malhas deixa de ser recusado (os clips entram
sozinhos no .gm — o MESMO escritor de sempre extraído para o helper
gltfWriteGanim) e o dialogo do finalize pergunta o TIC alvo (kind 'g') —
o attachGAnim RETARGETA POR NOME de joint ao esqueleto que o TIC já tiver
(outra ordem incluída; o esqueleto do TIC não é substituído) e AVISA os
joints sem correspondência (nome+contagem no log, contagem no toast; sem
esqueleto também avisa — nunca silêncio). O ficheiro vazio de vez continua
recusado com a mensagem que NOMEIA o que falta. Pins ×5. O relatório
próprio: `RELATORIO-ANIM-IMPORT-F3.md`. Sem validação visual no Realme C33
físico (as regras da campanha: nada declarado concluído sem a screenshot
real do dispositivo).


## ANIM-IMPORT F4 — A UI Compose de animação — `versionCode 162`

A fase F4 (a última da campanha): a janela ANIMAÇÃO deixa de ser só o clip
do Transform3D — a bridge ganha sete ações (setMode/setSpeed — dados da
cena gravados; setBlend/crossfade/stopBlend — runtime, o blend nunca
serializa; addTransition/removeTransition — a MÁQUINA DE ESTADOS
SERIALIZADA: o fim de um clip «once» com transição dispara o crossfade ao
destino e o player segue a tocar, tempo contínuo; loop/ping-pong nunca
disparam); as faixas de JOINT (jpos/jrot/jescala por NOME em element)
editam-se na timeline com prefill do TRS local (o joint inexistente recusa
com o nome); a MISTURA manual aparece na ANTEVISÃO da viewport (o
crossfade anima o peso no Play); a UI Compose: o menu do modo + o stepper
da velocidade, o menu de joints + as 3 faixas do joint escolhido, o slider
do peso + crossfade + Parar mistura, a lista das transições com
Adicionar/Remover — os «em breve» textuais (condições/parâmetros, faixas
de UI). Pins ×4 + c33_virtual 1113/1113. O relatório próprio:
`RELATORIO-ANIM-IMPORT-F4.md`. A REPARAÇÃO APK do mesmo ramo: as fontes
FBX da F2 faltavam ao CMakeLists da app (o assembleRelease perdia o
parseFbxAny desde a F2). Sem validação visual no Realme C33 físico (as
regras da campanha: nada declarado concluído sem a screenshot real do
dispositivo).
