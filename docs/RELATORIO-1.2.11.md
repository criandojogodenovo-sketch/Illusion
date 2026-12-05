# RELATORIO-1.2.11.md — O CANVA E A ABA ÁUDIO: a aba UI estilo Canva e o misturador persistido

> Campanha 1.2.11 · 2026-12-05 · branch `wip/fase4-1.2.11` (a FASE 4 do dono)
> **Identidade da build: versionCode 174 · versionName '1.2.11'**
> (app/build.gradle — o gate R-015 afere o par.)
> O pedido do dono, em duas frentes: (1) **ABA UI ESTILO CANVA** — os
> primeiros 4 elementos (botão, texto, imagem, joystick) PONTA A PONTA;
> a seguir painel de vidro, barra de vida, slider, toggle, ScrollVert,
> InputText e os botões acao/acao2; âncoras, snap, camadas e estilos
> reutilizáveis; os eventos ligados à V.ONI; (2) **ABA ÁUDIO** — os
> clipes, a importação .wav/.ogg/.mp3, a pré-escuta, o misturador
> Música/Efeitos/Interface PERSISTIDO, o 3D com distância mín/máx; o
> não suportado diz «em breve» (o padrão honesto da casa).
> Fase fechada: aguarda CONTINUAR do dono.

## §0 Sumário em uma frase

A UI de jogo ganhou o editor dela em painel dedicado — o Canva desenha
pelos rects RESOLVIDOS da engine (âncoras, safe-area, containers; o
Kotlin nunca replica as fórmulas) e cria/edita pelos MESMOS caminhos do
editor C++ (uiAddElement/setComponentProp pela bridge) — e o áudio ganhou
3 barramentos com ganho persistido no manifesto do projeto (o objeto
aberto `settings.audio` do F5-A finalmente usado), o 4.º argumento de
barramento no `playSound` e o `uiPressed()` que traz o clique dos botões
à V.ONI (a leitura consome 1×, o contrato do `hit()`).

## §1 O que foi feito (código de produto)

### §1.1 O CANVA — a aba UI (UiWorkspace.kt, janela do molde do script)

A **arquitetura** é a lei da casa levada ao fim: todo o layout vem da
ENGINE. O snapshot ganhou a secção `uiTree` (EditorBridge.cpp): o
`collectUiTree` + o `resolveCanvasLayout` do editor C++ publicam, para
cada elemento da árvore, o rect JÁ RESOLVIDO (âncoras 3×3 + safe-area +
containers VBox/HBox) + o handle + o kind + o z-order (`parent`). O
Kotlin desenha o canvas POR ESSES rect e NUNCA replica as fórmulas — o
Canva mostra o MESMO espaço do Play. A ALTURA viaja como `"ht"` (o
`"h"` do objeto é o HANDLE — duas chaves «h» no mesmo JSON faziam o
org.json ler o handle como altura; apanhado ao vivo na FASE 1.2.11 do
c33_virtual).

- **A PALETA** (~148dp): Botão/Texto/Imagem/Joystick (os 4 ponta a
  ponta), Painel, Painel de vidro (o painel + cor translúcida 0.45 —
  aplicada pela bridge quando a engine seleciona o novo TIC), Coluna,
  Linha, Menu, Cartão, Artigo, Campo de texto e Scroll. O slider, o
  toggle e a barra de vida aparecem na secção «EM BREVE» DESLIGADOS —
  a engine ainda não tem os kinds (o padrão honesto, como a
  PERSPECTIVA da toolbar na 1.2.10).
- **O CANVAS**: o palco (a resolução do jogo) escalado para caber; os
  itens pela ORDEM da árvore (= z-order; o último fica por cima); a
  moldura elétrica + o canto de redimensionar na seleção. O toque
  seleciona (`select`); o arrasto MOVE (`setComponentProp` Control
  x/y — o offset da âncora — com o snap local de 8px); o canto
  redimensiona (w/h); o joystick e o botão acao2 arrastam pelas
  FRAÇÕES do TouchControls (relX/relY e btn2x/btn2y — os rects vêm do
  `layoutFor`); o botão acao (o 1.º) é DERIVADO do layout e não se
  arrasta (o Inspector manda — documentado no ecrã).
- **AS CAMADAS** (~150dp): a lista z-order TOPO-PRIMEIRO (invertida),
  o olho da visibilidade (`visivel` do Control; o joystick/botão pela
  visibilidade do TIC), o rename/duplicar/apagar (os comandos de TIC
  de sempre) e o toggle do snap.
- **O PINCEL DE ESTILO** (estilos reutilizáveis): Copiar guarda as
  props visuais do selecionado (cor/opacidade/escala de letra/estilo
  de texto — lidas do ESPETRO publicado pela engine); Aplicar
  reenvia-as pela bridge para OUTRO elemento. Nada de novo no .goni —
  os estilos são valores das props de sempre.
- **AS PROPRIEDADES vivem no Inspector de sempre**: o Canva seleciona
  o TIC e o Inspector edita (UM editor de propriedades, a lei da
  casa). Para isso o **Control ficou PUBLICADO EDITÁVEL pela bridge**:
  o espelho EXATO do `uiInspectorPlanControl` do editor C++ (x/y/w/h,
  âncoras por nome, esticar + margens, rotação/pivô, cor, opacidade,
  texto/escala/estilo, textura, vão/pad/alinhamento dos containers,
  visível, AÇÃO + alvo/param do botão, o scroll do ScrollVert) com a
  LISTA BRANCA de escrita AFERRADA às MESMAS clamps (a defesa vive nos
  DOIS lados — o padrão R-078).

### §1.2 A ABA ÁUDIO (AudioTab.kt, o 5.º separador do dock)

- **Os CLIPES** do catálogo `audio/*.gi` (o snapshot publica nome/
  duração/codec) com a pré-escuta na MESMA linha (a voz única do
  editor pela bridge — `audioPreview`, vazio = parar) e o IMPORT pelo
  seletor Android (o MESMO `pickProjectImport` + `fsImport` do
  AssetsPanel: a ENGINE converte .wav (ADPCM)/.ogg/.mp3 → .gi).
- **O MISTURADOR**: 3 faders (Música/Efeitos/Interface) que mandam
  `audioBus` no `onValueChangeFinished` (1 comando por ajuste
  comprometido). O ganho vive no **AudioEngine** (`busGain[3]`,
  aplicado por voz no `mix` — default 1 = o misturador antigo BYTE A
  BYTE) e **PERSISTE no manifesto do projeto** (`project.goni` →
  `settings.audio` — o objeto aberto «transportado verbatim» que o
  F5-A desenhou para ISTO; a escrita substitui a chave sem duplicar; o
  arranque aplica com `loadAudioMixerManifest`).
- **O 3D do TIC selecionado**: quando o TIC tem AudioPlayer, a aba
  publica o posicional (toggle), as distâncias mín/máx (os raios
  internos/externos de sempre — o wireframe do editor desenha
  EXATAMENTE estes raios), o BARRAMENTO (as escolhas
  efeitos/música/interface) e o botão Atribuir (o clip em pré-escuta
  → `AudioPlayer.clip`).
- **«Em breve» honesto**: a gravação fica no editor clássico (a
  permissão de mic + a UI dedicada — a decisão do ADR-005 §4 de NÃO
  expô-la a scripts mantém-se; a aba da casa não a duplica).

### §1.3 O ÁUDIO da engine — os BARRAMENTOS (core/AudioEngine)

`Bus { Efeitos=0, Musica=1, Interface=2 }` + `Voice.bus` + `busGain[3]`
no mix (o ganho final é volume × busGain × master × atenuação — o
misturador continua SEM locks: o ganho é lido por voz no callback, a
coerência eventual das flags de sempre). O `AudioPlayer.bus` grava no
.goni SÓ quando != Efeitos (os ficheiros antigos ficam byte a byte; nome
podre lê Efeitos — nunca crash). O `playSound` da V.ONI ganhou o 4.º
argumento opcional `barramento` (`"efeitos"|"musica"|"interface"`,
default efeitos; o erro ENSINA os nomes) — o caminho novo
(`Host::playSoundBus`, NO FIM da vtable — a lição ABI da 1.2.5) DELEGA
no `playSound` de sempre quando o barramento é o default ou o host é
velho.

### §1.4 O uiPressed() — os EVENTOS dos botões à V.ONI

O Play registra o clique de CADA botão da árvore no anel `g_uiPresses`
(main.cpp — o `feedCanvasPlay`, junto ao `applyUiAction`; as ações
declarativas continuam a correr, os dois mundos convivem). A V.ONI lê
com `uiPressed(botão?)` — o filtro é o NOME do TIC, a leitura CONSOME
(1×, o MESMO contrato do `hit()`/`entered()`), o anel MORRE ao sair do
Play e o teto é 16. Exemplo literal do registo:
`allmoments { when(uiPressed("iniciar")) { playSound("audio/salto.gi") } }`.

## §2 O que ficou ADIADO (com o motivo — nada escondido)

- **Slider, toggle e barra de vida** («em breve» na paleta): são KINDS
  novos do Control (o molde InputText/ScrollVert da 1.2.7 — draw +
  hit-test + payload + Inspector); campanha própria, não um toggle.
- **Reordenar camadas por arrasto**: o z-order é a ordem dos filhos na
  árvore — falta o comando de reordenação na bridge/engine (hoje a
  lista seleciona/esconde/renameia; a reordenação fica para a FASE 5
  com o reparent).
- **A gravação na aba Áudio**: vive no editor clássico (permissão de
  mic + UI dedicada, ADR-005 §4); duplicá-la não traz nada.
- **O texto dentro dos itens do canvas**: os itens desenham a MARCA do
  kind (o traço colorido) — o TEXTO do elemento fica para a versão com
  o atlas Compose (o nome vive na lista de camadas; nada de texto
  ilegível a meio).

## §3 Os pins novos (7 no core + 21 checks no c33_virtual)

`tests/test_canva_audio1211.cpp` (a FASE 4 inteira aferrada):

1. `canva1211_mixer_bus_gain_no_mix` — o ganho por barramento no mix
   (2 vozes, Efeitos a 50%/Música a 0, o master no fim, os clamps);
   default 1 = o misturador antigo byte a byte.
2. `canva1211_audio_player_bus_serializacao` — o bus no .goni (default
   omitido; «musica» viaja; round-trip; nome podre = Efeitos; a
   bijeção id↔nome).
3. `canva1211_voni_playSound_barramento` — o 4.º arg viaja
   (playSoundBus recebe "musica"); sem o arg o default "efeitos".
4. `canva1211_voni_uiPressed_consome_uma_vez` — a 1.ª leitura consome,
   o filtro pelo nome, o host VELHO morre com o erro claro (linha +
   «uiPressed», nunca crash).
5. `canva1211_bridge_uiAddElement_e_espelho_do_control` — o botão nasce
   pela MESMA porta do «+» (a árvore tem o Control Button; a seleção
   anda; o handle volta); kind desconhecido = recusa sem TIC fantasma;
   o Control PUBLICADO (âncora H/ação/texto no snapshot) e EDITÁVEL
   (x/y/w/h/ah/av/texto/estilo/acao/alvo); âncora podre não mexe em
   nada; o uiTree com o rect resolvido DENTRO do palco.
6. `canva1211_bridge_audio_comandos_e_snapshot` — o mixer + os clipes +
   o preview publicados; o `audioBus` chega ao host e o eco publica o
   ganho (0.35 em f32 = 0.349999994 no JSON — o "%.9g" de sempre; a
   UI lê Double); ganho fora de 0..1 e barramento desconhecido =
   recusa; o `audioPreview` viaja e vazio = parar.
7. `canva1211_manifesto_settings_audio_verbatim` — o manifesto COM
   settings.audio abre, o round-trip gravado mantém o valor e o
   settings SEM audio abre igual (o projeto antigo).

A **FASE 1.2.11 do c33_virtual** (21 checks): o uiAddElement cria o
botão pela porta da bridge (o rect resolvido no snapshot); o
setComponentProp move e o rect acompanha (100px exatos); em Play o
toque no botão ACORDA o anel dos presses (o nome do TIC) e o anel MORRE
ao sair; o RE-ENTRY do editor (o despacho renasce — o fim/início do
android_main); o misturador aplica no AudioEngine, GRAVA no manifesto e
o REOPEN aplica o ganho gravado (o fecho do loop do «persistido»); o
preview toca o clip .gi REAL (voz única, vazio para); o Inspector
publica o barramento como ESCOLHA.

## §4 A validação (evidências reais — sandbox g++ 14.2, 2 cores)

**As MUTAÇÕES coladas** (quebrar → vermelho → repor → verde):

- **M-Ca (R-081)** — o `mix()` do AudioEngine sem o `busGain` (a voz
  toca no ganho CHEIO com o barramento a 0):
  `FALHOU canva1211_mixer_bus_gain_no_mix` ×2 —
  `nearEq(fabs(out[0]), 0.25f)` (a Música a 0 continuava a somar) e
  `nearEq(fabs(out[0]), 0.125f)` (os Efeitos a 50% não caíam). REPOSTA:
  verde.
- **M-Cb (R-082)** — o ramo `"ah"` da lista branca do Control apagado
  (a âncora H nunca muda):
  `FALHOU canva1211_bridge_uiAddElement_e_espelho_do_control` ×2 —
  `ct->elem.anchorH == Right` (a escrita sumiu) e a RECUSA (`else
  return false` — o pin da âncora podre passava VAZIO). REPOSTA: verde.

**A suite completa**: 1479 testes — 1478 OK + a ambiental de sempre
(R-039 ENOSPC do disco da sandbox — o CI é o árbitro; a flake do
streaming verde isolada ×3). **c33_virtual: 1172/0** (os 21 checks
novos). **O kotlinc 2.0.21 local** (sem classpath Android — o CI é o
compilador da camada Kotlin): os 2 ficheiros novos e os 5 mexidos
mostram SÓ o perfil unresolved-Compose esperado (o mesmo dos 24
ficheiros verdes do CI; nenhum contentPadding no OutlinedTextField, o
rememberSaveable importado do saveable — as 2 lições da 1.2.10).

## §5 Limitações declaradas

- **Os ganhos publicados no JSON com a cauda do f32** («musica»:
  0.349999994): o "%.9g" da casa sobre o double convertido do f32; a
  UI lê Double e arredonda — sem mentira, sem drift.
- **O pincel de estilo copia 4 props visuais** (cor/opacidade/letra/
  estilo de texto): as âncoras e o tamanho NÃO fazem parte do estilo
  (são LAYOUT, não estilo — a separação do Canva).
- **O botão acao (o 1.º) não se arrasta no canvas**: a posição dele é
  DERIVADA do layout (alinhada ao joystick — o TouchControls.layoutFor
  de sempre); o Inspector mexe o que existe.

## §6 Ficheiros mexidos

- `app/src/main/cpp/core/AudioEngine.h/.cpp` — os barramentos (Bus,
  Voice.bus, busGain, o ganho no mix, audioBusName/FromName).
- `app/src/main/cpp/components/AudioPlayer.h` — o campo bus + os nomes.
- `app/src/main/cpp/core/SceneSerializer.cpp` — o bus no .goni (não-default).
- `app/src/main/cpp/voni/Voni.h` — `playSoundBus` + `pressedEvent` (NO
  FIM da vtable — a lição ABI).
- `app/src/main/cpp/voni/VoniVm.cpp` — o 4.º arg do playSound + o
  uiPressed no evalFuncao.
- `app/src/main/cpp/voni/VoniRegistry.cpp` — as entradas (a referência
  regenerada: 730 linhas).
- `app/src/main/cpp/voni/VoniEngineHost.h/.cpp` — os 2 overrides + os
  ganchos novos (o teste da FUNÇÃO, não do ponteiro — o
  bad_function_call apanhado ao vivo).
- `app/src/main/cpp/core/VoniSystem.h/.cpp` — setAudioBusFn/setPressedFn
  + as 2 construções do EngineHost.
- `app/src/main/cpp/platform/main.cpp` — o anel g_uiPresses (+ o
  registo no feedCanvasPlay + a morte no leavePlayMode), os hooks, o
  bus nas 2 chamadas de autoplay, o loadAudioMixerManifest/
  setAudioBusGainPersist + o host da bridge (uiAddElement/uiStage/
  audio*).
- `app/src/main/cpp/editor-bridge/EditorBridge.h/.cpp` — os hosts + os
  comandos (uiAddElement/audioBus/audioPreview) + o Control publicado
  com a whitelist espelho + o uiTree (a altura "ht") + a secção audio.
- `app/src/main/java/vv/goni/editor/UiWorkspace.kt` (NOVO) — o Canva.
- `app/src/main/java/vv/goni/editor/AudioTab.kt` (NOVO) — a aba Áudio.
- `app/src/main/java/vv/goni/editor/EditorClient.kt` — o decode do
  uiTree + do audio (aditivo, runCatching).
- `app/src/main/java/vv/goni/editor/EditorOverlay.kt` — o 5.º separador
  + a janela do Canva.
- `app/src/main/java/vv/goni/editor/EditorTopBar.kt` — o botão «editor
  de UI».
- `tests/test_canva_audio1211.cpp` (NOVO) + `tests/c33_virtual.cpp` (a
  FASE 1.2.11) + `tests/CMakeLists.txt`.
- `STATE.md`/`CODEMAP.md`/`docs/REGRESSOES.md` (R-081/R-082)/
  `CHANGELOG.md`/`IMPLEMENTATION_STATUS.md`/`docs/adr/ADR-005` +
  `VONI_referencia.md`/`llms-full.txt` (regenerados).

## §7 O que testar no C33 (a lista do dono — um passo, um resultado esperado)

1. **O CANVA abre**: a barra de topo → o botão «editor de UI» (o
   ícone de grelha, ao lado do script) → a janela em ecrã quase
   inteiro: a paleta à esquerda, o PALCO ao centro (a borda fina do
   jogo), as camadas à direita.
2. **Os 4 elementos ponta a ponta**: tocar Botão → o botão APARECE no
   palco (a moldura elétrica na seleção) e a lista de camadas ganhou a
   linha; repetir com Texto, Imagem e Joystick → RESULTADO ESPERADO: o
   joystick e os botões acao/acao2 TAMBÉM aparecem no canvas (não só
   em Play).
3. **O arrasto**: arrastar o botão para o canto → ele SEGUE o dedo e o
   Inspector (por trás, ao fechar o Canva) mostra o x/y NOVOS; tocar
   «snap 8px» → o arrasto PÁRA em passos de 8; o canto inferior-direito
   do selecionado redimensiona (w/h).
4. **O joystick**: arrastar o círculo do joystick no canvas → ele
   mexe (as frações relX/relY do TouchControls); o botão VERDE (acao2)
   também; o 1.º botão (acao) NÃO arrasta (derivado — o Inspector
   manda).
5. **AS CAMADAS E O ESTILO**: a lista à direita mostra o TOPO
   primeiro; o OLHO esconde/mostra; o pincel: selecionar um botão →
   «Copiar estilo» → selecionar outro → «Aplicar estilo» → a COR e o
   estilo de texto passam para o segundo.
6. **O Play com o Canva**: fechar o Canva → Play → os botões
   FUNCIONAM (as ações de sempre: mostrar painel, trocar cena…).
7. **A ABA ÁUDIO**: o dock inferior → «Áudio» (o 5.º separador) → os
   clipes do projeto na lista; IMPORTAR → o seletor Android aceita
   .wav/.ogg/.mp3 → o clip NOVO aparece (a engine converteu para .gi);
   tocar um clip → a PRÉ-ESCUTA toca (o ícone fica a azul-elétrico);
   tocar de novo → PARA.
8. **O MISTURADOR**: os 3 faders (Música/Efeitos/
   Interface) → baixar a MÚSICA a 0 e dar Play a um jogo com música
   (o AudioPlayer no barramento Música, ou o script `playSound(
   "audio/m.gi", 1, true, "musica")`) → RESULTADO ESPERADO: a música
   SILENCIA, os efeitos continuam; SAIR da app e VOLTAR A ENTRAR no
   projeto → o fader CONTINUA onde ficou (o project.goni guardou).
9. **O 3D**: um TIC com AudioPlayer selecionado → a aba mostra o
   toggle «3D» e as distâncias mín/máx; ligar e mexer → os WIREFRAMES
   dos raios no viewport acompanham (o desenho de sempre); o
   «barramento» com as 3 escolhas.
10. **O uiPressed()**: um TIC com o script `allmoments { when(
    uiPressed("iniciar")) { playSound("audio/salto.gi") } }` + um botão
    chamado «iniciar» → Play → tocar o botão → o clip TOCA (o evento
    chegou à V.ONI); tocar 2× → toca 2× (cada clique é 1 evento).
