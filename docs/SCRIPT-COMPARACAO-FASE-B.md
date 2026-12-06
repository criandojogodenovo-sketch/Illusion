# SCRIPT-COMPARACAO-FASE-B.md — comparação por capacidade com Godot, Unreal e CryEngine (Tarefa 3)

> (Renomeado na 1.2.25 — o nome original citava a palavra proibida
> pela ordem do dono; o conteúdo é o histórico da era, intocado.)

> Pedido do dono: comparar por CAPACIDADE (não sintaxe) a linguagem de
> script da engine com GDScript (Godot), Blueprints/C++ (Unreal) e o
> scripting do CryEngine (C++/C#); marcar cada linha existe/parcial/
> falta; classificar cada falta (essencial/importante/opcional/não faz
> sentido no telemóvel); estimar esforço S/M/L e dependências; propor
> uma ordem de implementação justificada. DOCUMENTO APENAS — nenhum
> código tocado; a ordem só arranca com confirmação.
>
> Base verificada: commit `1a887b9` (branch `flegen-script-game-core`
> criada de `origin/fase/anim-import-1.2.2-f1`, ILLUSION 1.2.2, vc 159).
> Fonte da linguagem: o registo central
> (`app/src/main/cpp/voni/VoniRegistry.cpp`, 141 entradas) e a
> referência gerada (`VONI_referencia.md`) — nada aqui fora do registo
> ou do código citado. As colunas dos motores externos comparam
> CAPACIDADE ao nível de conceito (o que a plataforma dá ao script),
> sem versões nem números de API; são o quadro de referência do dono,
> não um benchmark.

## §0 O estado de partida (o que a V.ONI já tem — resumo do registo)

- **Estrutura do script**: `central main` com `on moment` (1×) e
  `allmoments` (a cada passo fixo); código top-level corre antes do
  `on moment`.
- **Tipos**: Int, Num, Txt, Bool, Vec2, Vec3, TIC (inferido com `v++`,
  explícito com `v#`, Inspector com `@+`).
- **Controlo**: `exist/notexist` + cadeia `and(…) stopand`,
  `option/notoption`, `repeat`, `last` (+`with` contador), `continue`,
  `resume` — SEM if/else/switch/break por decisão da linguagem.
- **Funções**: `fn` com tipos e `return`; 15 funções do registo (abs,
  min, max, clamp, lerp, floor, ceil, round, sqrt, sin, cos, random,
  random_int, distance, spawn).
- **Relógios**: `every(seg)` (sem drift), `after(seg)` (1×),
  `when(cond)` (edge 1×).
- **Comandos**: `View P` (log universal), `move`, `Import.Animation`,
  `cena.transition.for`, `Deltatime.Increment`, `Explode.TIC.et/.er`
  (esconder/mostrar o dono), `Search.alvo.propriedade`, propriedades
  de TIC por pontos (pos/rot/escala/cor/name/visible/active).
- **Linkers/Tykers**: `linker(A)to(B)=RF(nome)` + `tyker{ find(RF) … }`
  com 13 componentes (follow, look, orbit, copy, map reservado, Change,
  point, play, stop, blend, limit, camrig, camdrag) + shading
  reservado.
- **Erros**: sempre com linha e com substituição sugerida (fixFrom/
  fixTo); erros-que-ensinam para quem vem de Python/JS; sandbox sem
  ficheiros/rede; budget de instruções na VM.
- **Física** (motor, não script): esfera/caixa/cápsula com sweep,
  gravidade, grounded, contacts — sem eventos expostos ao script.

## §1 Tipos e estruturas

| Capacidade | V.ONI | Godot (GDScript) | Unreal (BP/C++) | CryEngine (C++/C#) |
|---|---|---|---|---|
| Números/texto/booleanos tipados | existe | existe | existe | existe |
| Vetores 2D/3D como valores | existe | existe | existe | existe |
| Arrays/listas | falta | existe | existe (TArray) | existe |
| Dicionários/mapas | falta | existe (Dictionary) | existe (TMap/TSet) | existe |
| Enums | falta | existe | existe | existe |
| Structs/registos agregados | falta | existe (classe leve/Dictionary) | existe (structs) | existe |

**Falta → arrays: IMPORTANTE · M · sem dependências de motor** (a VM
precisa de um novo tipo de valor + coletor de ciclo; sem arrays não há
inventários, ondas de inimigos, filas). Dicionários: IMPORTANTE · M ·
após arrays (mesma infraestrutura de valores). Enums/structs: OPCIONAL
· M/L · podem nascer depois (enum como constantes nomeadas cobre 80%).

## §2 Classes e composição

| Capacidade | V.ONI | Godot | Unreal | CryEngine |
|---|---|---|---|---|
| Funções do utilizador | existe | existe | existe | existe |
| Classes de script com estado | falta | existe (classes/interno) | existe (Blueprint class/C++) | existe (C++/C#) |
| Herança | falta | existe | existe | existe |
| Composição por componentes | existe (tyker/linker é o modelo da casa) | existe | existe | existe |

**Falta → classes de script: OPCIONAL a médio prazo · L · depende da
decisão de modelo** (o par tyker+linker já dá comportamento composto
sem classes; classes só valem com muitos scripts por projeto; os
scripts actuais da casa são pequenos e por TIC). Herança: OPCIONAL · L
· após classes.

## §3 Sinais e eventos

| Capacidade | V.ONI | Godot | Unreal | CryEngine |
|---|---|---|---|---|
| Hooks de ciclo de vida fixos | existe (on moment/allmoments) | existe (_ready/_process) | existe (BeginPlay/Tick) | existe |
| Sinais/observadores (emitar/subscrever) | falta | existe (signals) | existe (delegates/events) | existe (signals C++) |
| Evento condicional edge | parcial (`when` — só uma condição própria) | existe (sinais + polling) | existe | existe |

**Falta → sinais entre TICs: IMPORTANTE · M/L · depende do registo de
TICs por nome** (hoje `Search`/linker leem por nome; um sinal precisa
de um barramento por cena). O `when` cobre condições internas; sinais
cobrem «o outro TIC avisou».

## §4 Corrotinas e temporizadores

| Capacidade | V.ONI | Godot | Unreal | CryEngine |
|---|---|---|---|---|
| Temporizador repetitivo sem drift | existe (`every`) | existe (Timer) | existe (timers) | existe |
| Temporizador de 1 disparo | existe (`after`) | existe | existe | existe |
| Corrotinas/await (pausar a função) | falta | existe (await) | existe (latent nodes) | existe (C# async; C++ flake) |

**Falta → corrotinas: OPCIONAL · L · sem dependências duras** (o trio
every/after/when + Deltatime.Increment cobre os padrões de jogo da
casa; await vale para sequências longas — diálogos, cutscenes).

## §5 Colisões e triggers

| Capacidade | V.ONI | Godot | Unreal | CryEngine |
|---|---|---|---|---|
| Corpos com sweep/gravidade (motor) | existe (esfera/caixa/cápsula; Character/Rigid) | existe | existe | existe |
| Colisores editáveis no editor | falta (BodyComp existe como componente mas não é editável no Inspector) | existe | existe | existe |
| Evento de colisão no script | falta | existe | existe | existe |
| Triggers/zonas (entrar/sair) | falta | existe | existe | existe |

**Falta → eventos de colisão/trigger: ESSENCIAL · L · DEPENDE dos
colisores editáveis** (dado do dono; a cadeia é: editar corpo no
Inspector → etiquetar pares que avisam → callback no script
`on colisão`). Triggers: ESSENCIAL · M · após colisores (zonas são o
caso mais barato e mais usado).

## §6 Raycasts e queries de física

| Capacidade | V.ONI | Godot | Unreal | CryEngine |
|---|---|---|---|---|
| Raycast por script | falta | existe | existe (line trace) | existe |
| Queries de área/forma | falta | existe | existe | existe |
| Altura/superfície sob um ponto | falta | existe | existe | existe |

**Falta → raycast: IMPORTANTE · M/L · depende da infraestrutura de
sweep existente** (o PhysicsSystem já faz sweeps entre corpos; um
raycast é expor isso ao Host). A query de altura é a que a ÁGUA
precisa para flutuação (docs/AGUA-AUDITORIA.md §5).

## §7 Input (toque, multitoque, gestos, acelerómetro)

| Capacidade | V.ONI | Godot | Unreal | CryEngine |
|---|---|---|---|---|
| Arrasto do dedo (olhar) | existe (`camdrag`) | existe | existe | existe |
| Joystick/botão virtual para o jogo | parcial (TouchControls alimenta a física/Character, não o script) | existe | existe | existe |
| Leitura de toque por script (slots, posições) | falta | existe | existe | existe |
| Multitoque | parcial (infraestrutura de slots existe; nada exposto ao script) | existe | existe | existe |
| Gestos (pinça, swipe) | falta | parcial | parcial (manual) | parcial |
| Acelerómetro | falta | existe | existe | parcial (por projeto) |

**Falta → leitura de toque/joystick por script: ESSENCIAL · M ·
depende de expor o InputState/TouchControls ao Host** (os dados já
chegam ao main; falta o comando do registo). Multitoque explícito:
IMPORTANTE · S/M · após a leitura (slots já existem). Gestos:
OPCIONAL · M · após multitoque. Acelerómetro: NÃO FAZ SENTIDO no
telemóvel PARA OS JOGOS DA CASA HOJE · S (o sensor existe no C33;
não há caso de uso nos projetos actuais — reavaliar com o primeiro
jogo que peça tilt).

## §8 Animação

| Capacidade | V.ONI | Godot | Unreal | CryEngine |
|---|---|---|---|---|
| Tocar/parar um clip | existe (Import.Animation/play/stop) | existe | existe | existe |
| Crossfade entre clips | existe (`blend(nome, seg)`) | existe | existe | existe |
| Máquina de estados de animação | falta | existe | existe | existe |
| Timeline TRS editável | existe (editor 1.2.2) | existe | existe | existe |
| Pele/ossos no runtime | existe (UBO de 128 bones; streaming com pele no F1) | existe | existe | existe |

**Falta → máquina de estados por script: IMPORTANTE · M/L · depende
das tags por TIC e do blend já existente** (o par play/blend cobre o
manual; estados organizam muitos clips — o F4 do ANIM-IMPORT da casa
anda no mesmo caminho na UI).

## §9 Áudio

| Capacidade | V.ONI | Godot | Unreal | CryEngine |
|---|---|---|---|---|
| Motor de áudio + import (.gi, OGG, MP3) | existe (AudioEngine/Oboe; AudioPlayer por TIC) | existe | existe | existe |
| Tocar/parar por script | falta | existe | existe | existe |
| Volume/pitch por script | falta | existe | existe | existe |

**Falta → comandos de áudio no script: ESSENCIAL · S/M · sem
dependências** (o AudioPlayer e o import existem; é EXPOR ao
VoniEngineHost + registo — o caminho igual ao que o spawn fez).

## §10 UI de jogo

| Capacidade | V.ONI | Godot | Unreal | CryEngine |
|---|---|---|---|---|
| Canvas de jogo na cena | existe (UiCanvas por TIC) | existe (Control) | existe (UMG) | parcial (por código) |
| Criar/alterar UI por script | falta | existe | existe (BP) | parcial |
| Texto/vida/pontos no ecrã | parcial (UiCanvas desenha; sem comandos de script) | existe | existe | parcial |

**Falta → UI por script: IMPORTANTE mas ATRASADA · M/L · depende da
decisão de modelo** (a casa tem o UiCanvas e o editor de UI 0.12-B; o
mínimo útil é um par de comandos para escrever texto/valor num widget
nomeado — UI completa por script NÃO FAZ SENTIDO no telemóvel como
prioridade, o editor resolve).

## §11 Cena (instanciar, destruir, grupos, tags)

| Capacidade | V.ONI | Godot | Unreal | CryEngine |
|---|---|---|---|---|
| Instanciar por script | parcial (`spawn` só primitivas "esfera"/"box") | existe (qualquer cena) | existe (qualquer classe) | existe |
| Destruir por script | falta | existe (free) | existe (DestroyActor) | existe |
| Transição de cena | existe (`cena.transition.for`) | existe | existe | existe |
| Grupos | falta | existe | parcial (por classe) | parcial |
| Tags por TIC | falta | parcial | existe (GameplayTag) | parcial |
| Procurar por nome | existe (`Search` + linker) | existe | existe | existe |

**Falta → destruir TIC: ESSENCIAL · S · sem dependências** (spawn
existe; falta o par — hoje `Explode.TIC.et` só esconde e não há
`novo.destroy()`; a E2 dos exemplos documenta a diferença). Spawn de
ASSETS (um .gmesh do projeto): ESSENCIAL · M · após o destroy (o
spawn actual é só primitiva). Tags: IMPORTANTE · S/M · sem
dependências (pares nome=valor no TIC; é o que filtra colisões e
grupos). Grupos: IMPORTANTE · S · após tags (ou junto).

## §12 Recursos e prefabs

| Capacidade | V.ONI | Godot | Unreal | CryEngine |
|---|---|---|---|---|
| Formatos próprios de mesh/textura/anim/áudio | existe (.gmesh/.gtext/.gm/.gi) | existe | existe | existe |
| Import glTF/GLB com pele | existe (F0/F1 da 1.2.2) | existe | existe | existe |
| Instanciar asset por script | falta | existe | existe | existe |
| Prefabs/templates reutilizáveis | falta | existe (PackedScene) | existe (Blueprints) | existe (prefabs) |

**Falta → spawn de asset por script: ESSENCIAL · M · depende do §11**
(é a mesma porta do spawn; a cena do jogo «inimigo» nasce de um
.gmesh). Prefabs: IMPORTANTE · M/L · decisão de formato (um TIC
guardado como template do projeto; o serializer já sabe gravar
sub-árvores).

## §13 Gravação e carregamento

| Capacidade | V.ONI | Godot | Unreal | CryEngine |
|---|---|---|---|---|
| Projeto/cena persistente (.goni round-trip) | existe | existe | existe | existe |
| Auto-save + recuperação | existe (180 s + [Recuperar]) | parcial (auto-save do editor) | parcial | parcial |
| Gravar/carregar estado de JOGO por script (recordes, progresso) | falta | existe (ConfigFile/Store) | existe (SaveGame) | parcial |

**Falta → gravação de recordes: ESSENCIAL para jogos · S/M · sem
dependências de motor** (o SAF/Storage da casa existe; é uma API
fechada de chave-valor POR PROJETO — sandbox sem rede, sem ficheiros
arbitrários; segue a regra de ouro da linguagem).

## §14 Depuração e erros (linha e coluna)

| Capacidade | V.ONI | Godot | Unreal | CryEngine |
|---|---|---|---|---|
| Erro com linha | existe (sempre) | existe | parcial (BP: nó; C++: linha) | existe |
| Erro com coluna | parcial (linha + faixa do token no fixFrom/fixTo) | existe | parcial | parcial |
| Erro que ensina (com correção sugerida) | existe (registo + botão Substituir) | parcial | parcial | parcial |
| Log do script | existe (`View P` com prefixo voni:) | existe | existe | existe |
| Teto de instruções (anti-loop infinito) | existe (budget na VM) | parcial | parcial | parcial |
| Breakpoints/passo a passo | falta | parcial (debugger externo) | existe (visual debugger) | existe (VS) |

**Falta → coluna exacta: OPCIONAL · S · sem dependências** (a faixa do
token já existe para a substituição; subir ao texto do erro é
cosmético). Breakpoints: NÃO FAZ SENTIDO no telemóvel COMO PRIORIDADE
· L (o padrão da casa — View P + erros com linha + budget — cobre o
fluxo num ecrã de 800×360 dp).

## §15 Autocompletar e erros em tempo real

| Capacidade | V.ONI | Godot | Unreal | CryEngine |
|---|---|---|---|---|
| Colorização | existe (VoniHighlight, do registo) | existe | existe | existe |
| Autocompletar | existe (esqueletos de Tab do registo) | existe | existe (BP: menu de nós) | parcial (IDE externo) |
| Ajuda da linguagem no editor | existe (strip de Docs 1:1 do registo) | existe | parcial | parcial |
| Erros em tempo real enquanto escreve | parcial (o erro nasce na compilação do Play; o editor não revalida a cada tecla) | existe (analisador ao vivo) | parcial | parcial |

**Falta → revalidação ao escrever: IMPORTANTE · M · depende do
compilador estar disponível no editor** (o compilador é determinístico
e rápido em desktop; revalidar por de-duelo ao escrever é custo de CPU
no C33 — pode ficar para o editor Compose com debounce; só arranca
com confirmação, é editor não motor).

## §16 Desempenho

| Capacidade | V.ONI | Godot | Unreal | CryEngine |
|---|---|---|---|---|
| Budget por frame (VM não rouba o frame) | existe (VoniVm) | parcial | parcial | parcial |
| Contadores de render partilhados | existe (DrawStats — a MESMA fonte para HUD/bench) | existe | existe | existe |
| Profiler por script (tempo da VM por TIC) | falta | parcial | existe | parcial |
| Bench no device | existe (R-017, Diagnóstico) | parcial | parcial | parcial |

**Falta → profiler da VM: IMPORTANTE · S/M · sem dependências** (o
budget já mede; expor o tempo por script no Diagnóstico é a cura do
«que script está a roubar o frame» no C33).

## §17 A tabela consolidada das faltas (classe, esforço, dependências)

| # | Falta | Classe | Esforço | Dependências |
|---|---|---|---|---|
| 1 | Áudio por script (tocar/parar/volume) | essencial | S/M | nenhuma (AudioPlayer existe) |
| 2 | Destruir TIC (o par do spawn) | essencial | S | nenhuma |
| 3 | Spawn de asset (.gmesh do projeto) | essencial | M | §11/§12 (a porta do spawn) |
| 4 | Leitura de input por script (toque/joystick/slots) | essencial | M | expor InputState/TouchControls ao Host |
| 5 | Gravação chave-valor por script (recordes) | essencial | S/M | nenhuma (SAF existe; sandbox) |
| 6 | Arrays | importante | M | coletor/valores na VM |
| 7 | Tags por TIC + grupos | importante | S/M | nenhuma |
| 8 | Eventos de colisão/trigger | essencial | L | colisores editáveis (não existem; fora deste pedido) |
| 9 | Raycast + query de altura | importante | M/L | infraestrutura de sweep existente |
| 10 | Dicionários | importante | M | após arrays |
| 11 | Máquina de estados de animação | importante | M/L | tags + blend existente |
| 12 | Sinais entre TICs | importante | M/L | barramento por cena |
| 13 | Profiler da VM no Diagnóstico | importante | S/M | nenhuma |
| 14 | Revalidação ao escrever (editor) | importante | M | editor Compose; decisão do dono |
| 15 | Enums (constantes nomeadas) | opcional | S/M | após arrays |
| 16 | Structs | opcional | M/L | após dicionários |
| 17 | Corrotinas/await | opcional | L | nenhuma dura |
| 18 | Classes de script + herança | opcional | L | decisão de modelo |
| 19 | Coluna exacta no erro | opcional | S | nenhuma |
| 20 | UI por script além do mínimo | opcional | M/L | decisão de modelo |
| 21 | Gestos (pinça/swipe) | opcional | M | após multitoque |
| 22 | Acelerómetro | não faz sentido hoje | S | primeiro jogo que peça tilt |
| 23 | Breakpoints/passo a passo | não faz sentido no telemóvel | L | desktop/prova de conceito fora do device |

## §18 A ordem de implementação proposta (justificada — aguarda confirmação)

**Bloco 1 — fechar o ciclo de vida do jogo (1 + 2 + 5):** áudio por
script, destruir TIC, gravação de recordes. Justificação: os três são
esforço S/M SEM dependências de motor, usam sistemas que já existem
(AudioPlayer, spawn, SAF) e juntos transformam os exemplos E2/E6 em
um jogo real: nasce, some, ganha som, guarda o recorde. É o maior
ganho por dia de trabalho e não abre nenhum risco de compat (novos
comandos do registo, zero mudança nos formatos).

**Bloco 2 — jogabilidade por toque (4 + 7):** leitura de input por
script + tags/grupos. Justificação: o joystick já alimenta a física;
expor ao script é o que falta para um jogo de verdade no C33 sem
camdrag-only. Tags são o par barato que depois filtra colisões.

**Bloco 3 — estruturas de dados (6 + 10 + 15):** arrays, depois
dicionários, depois enums. Justificação: um tipo de valor novo por
sub-fase, cada um com pins e sentinelas; a ordem interna segue a
dependência real (dicionário reusa a infraestrutura do array; enum é
açúcar após os dois).

**Bloco 4 — colisões e mundo (8 + 9):** raycast/altura primeiro,
eventos de colisão depois. Justificação: o raycast reusa o sweep
existente e é pré-requisito natural da ÁGUA (flutuação precisa da
altura da superfície — docs/AGUA-AUDITORIA.md §5); os eventos de
colisão ficam BLOQUEADOS pelos colisores editáveis (dado do dono) e
não arrancam sem essa campanha própria do editor.

**Bloco 5 — organização e instrumentos (11 + 12 + 13 + 14):**
máquina de estados, sinais, profiler da VM, revalidação ao escrever.
Justificação: são qualidade de vida para projetos GRANDES; com os
jogos pequenos a correr, passam a ter valor real.

**Fora da ordem (sem data):** classes/herança, corrotinas, structs,
UI completa por script, gestos, acelerómetro, breakpoints — cada um
só quando um projeto concreto pedir (o quadro da casa: scripts por
TIC + tykers cobrem o comportamento actual sem classes; every/after/
when cobrem os relógios).

**As três regras que a ordem respeita:** (a) um commit por bloco
pequeno com pins e sentinelas; (b) nenhum script existente quebra —
tudo é ADDIÇÃO ao registo (R-013 regenera a referência no mesmo
commit); (c) nada deste documento se executa sem o CONTINUAR do dono
(regra §5 do STATE.md).

## §19 O que este documento NÃO é

- Não é uma auditoria do código (a que existe é
  `docs/SCRIPT-NOME-INVENTARIO.md` para os nomes; a água está em
  `docs/AGUA-AUDITORIA.md`).
- Não compara SINTAXE (o briefing pediu por capacidade — as colunas
  externas dizem SE a plataforma dá a capacidade ao script, não como).
- Não promete prazos: os S/M/L são tamanho relativo de trabalho
  (S=1 sub-fase pequena, M=1 sub-fase com pins, L=campanha própria),
  não calendário.
- As colunas de Godot/Unreal/CryEngine são conhecimento de capacidade
  da plataforma, sem versões nem números — o dono não precisa de
  benchmark para decidir ordem; precisa de saber O QUE falta.
