# AUDITORIA-UIJOGO-2-DADOS-b — TouchControls, UIRoot, componentes de jogo e o formato .goni (v1.3.8)

Continuação de AUDITORIA-UIJOGO-2-DADOS-a.md. HEAD auditado: e069cb84eb5074d0da41e4ecb31af5edf4ee8d6f (tag v1.3.8-C33).

## 2.8 CAMPOS DE TouchControls — UM POR UM

Struct/componente em `app/src/main/cpp/components/TouchControls.h:23` «class TouchControls : public Component, public InputSource {». Chaves .goni do escritor `appendComponentJson(Json&, const TouchControls*)` em `app/src/main/cpp/core/SceneSerializer.cpp:271` e leitor `fillTouchControls` em `app/src/main/cpp/core/SceneSerializer.cpp:1430`. Edição pela bridge: tabela `kTouchControls` (14 props) em `app/src/main/cpp/editor-bridge/ComponentProps.cpp:1296`.

|ID| campo | tipo | default | chave .goni | edição (min..máx) | consumo | estado |
|---|---|---|---|---|---|---|---|
| 1 | relX | f32 | 0.09375 (=150px/1600) | "pos"[0] | 0..1 (`app/src/main/cpp/editor-bridge/ComponentProps.cpp:1297` «num("relX", "pos x",») | layoutFor: `app/src/main/cpp/components/TouchControls.cpp:42` «l.joyCX = relX * aw;» | vivo |
| 2 | relY | f32 | 0.7361 (=530px/720) | "pos"[1] | 0..1 (`app/src/main/cpp/editor-bridge/ComponentProps.cpp:1299` «num("relY", "pos y",») | layoutFor joyCY | vivo |
| 3 | size | f32 | 1 | "size" (!=1) | 0.2..4 (`app/src/main/cpp/editor-bridge/ComponentProps.cpp:1301` «num("size", "tamanho",») | raio 75×size | vivo |
| 4 | sens | f32 | 1 | "sens" (!=1) | 0.1..4 (`app/src/main/cpp/editor-bridge/ComponentProps.cpp:1303` «num("sens", "sensibilidade",») | axis() | vivo |
| 5 | dead | f32 | 0 | "dead" (!=0) | 0..0.5 (`app/src/main/cpp/editor-bridge/ComponentProps.cpp:1305` «num("dead", "zona morta",») | axis() zona morta | vivo |
| 6 | colR/G/B | f32×3 | 0.1804×3 (LINE) | "color"[3] | sem linha própria (array) | `app/src/main/cpp/components/TouchControls.h:42` «f32 colR = 0.1804f» | vivo |
| 7 | btn2RelX | f32 | −1 (derivado) | "btn2pos"[0] | −1..1 (`app/src/main/cpp/editor-bridge/ComponentProps.cpp:1307` «num("btn2x", "ação2 x",») | layoutFor btn2X | vivo |
| 8 | btn2RelY | f32 | −1 (derivado) | "btn2pos"[1] | −1..1 (`app/src/main/cpp/editor-bridge/ComponentProps.cpp:1316` «num("btn2y", "ação2 y",») | layoutFor btn2Y | vivo |
| 9 | btn2Size | f32 | 1 | "btn2size" (!=1) | 0.2..4 (`app/src/main/cpp/editor-bridge/ComponentProps.cpp:1325` «num("btn2size", "ação2 tamanho",») | layoutFor btn2W/H | vivo |
| 10 | btn2R/G/B | f32×3 | 0.1804/0.4078/0.1804 (verde) | "btn2color"[3] | sem linha própria (array) | `app/src/main/cpp/components/TouchControls.h:51` «f32 btn2R = 0.1804f» | vivo |
| 11 | lookMode | i32 | 0 (livre) | "lookm" (!=0) | 0..2 (`app/src/main/cpp/editor-bridge/ComponentProps.cpp:1337` «num("lookm", "olhar: modo",») | lookPress/lookLayoutFor | vivo |
| 12 | lookX | f32 | 0.875 | "lookpos"[0] | 0..1 (`app/src/main/cpp/editor-bridge/ComponentProps.cpp:1353` «num("lookx", "olhar x",») | zona/stick de olhar | vivo |
| 13 | lookY | f32 | 0.55 | "lookpos"[1] | 0..1 (`app/src/main/cpp/editor-bridge/ComponentProps.cpp:1355` «num("looky", "olhar y",») | lookY da zona/stick | vivo |
| 14 | lookW | f32 | 0.25 | "lookw" (!=0.25) | 0.02..1 (`app/src/main/cpp/editor-bridge/ComponentProps.cpp:1357` «num("lookw", "olhar largura",») | lookLayoutFor | vivo |
| 15 | lookH | f32 | 0.80 | "lookh" (!=0.80) | 0.02..1 (`app/src/main/cpp/editor-bridge/ComponentProps.cpp:1360` «num("lookh", "olhar altura",») | lookLayoutFor | vivo |
| 16 | lookSens | f32 | 1 | "looksens" (!=1) | 0.1..5 (`app/src/main/cpp/editor-bridge/ComponentProps.cpp:1363` «num("looks", "olhar sens",») | lookDeltaScale | vivo |
| 17 | joySlot_/btnSlot_/btn2Slot_/lookSlot_ + knob/base/held | runtime | −1/0/false | NÃO serializam | — | estado do gesto por dedo | `app/src/main/cpp/components/TouchControls.h:94` «bool ownsSlot(u32 slot) const {» | vivo |
| 18 | Layout (struct derivado) | — | layoutFor(aw,ah) | — | — | `app/src/main/cpp/components/TouchControls.h:69` «Layout layoutFor(f32 aw, f32 ah) const;» | vivo |

Contagem cruzada (P5): 16 campos editáveis serializados + 4 runtime = o ficheiro declara os campos nas linhas 34-66 (16 campos): comando `sed -n '34,66p' app/src/main/cpp/components/TouchControls.h | grep -c 'f32\|i32'` → 16. A tabela kTouchControls tem 14 props: `grep -c 'num("' <(sed -n '1296,1366p' app/src/main/cpp/editor-bridge/ComponentProps.cpp)` → 14 (o static_assert confirma: `app/src/main/cpp/editor-bridge/ComponentProps.cpp:1867` «static_assert(sizeof(kTouchControls) / sizeof(PropDesc) == 14, "Touch");»).

A função `action()` lê «jump» e «acao2» por NOME: `app/src/main/cpp/components/TouchControls.cpp:147` «if (std::strcmp(name, "jump") == 0) {» — a V.ONI lê «acao» mapeado para "jump": `app/src/main/cpp/voni/VoniEngineHost.cpp:156` «TouchControls* tc = tic.getComponent<TouchControls>();» com «acao»/«acao2» no mesmo bloco 155-165.

## 2.9 UIRoot, HealthComp, DialogComp, InputMap (os apoios)

|ID| componente | papel | citação |
|---|---|---|---|
| 1 | UIRoot | marcador de raiz (sem dados) | `app/src/main/cpp/components/UIRoot.h:28` «class UIRoot : public Component {» |
| 2 | InputMap | liga 0..1 fonte de input | `app/src/main/cpp/components/InputMap.h:17` «const InputSource* source = nullptr;   // fonte ligada (não-dono; pode ser nula)» |
| 3 | HealthComp | hp/respawn por TIC (alimenta o HealthBar por V.ONI) | `app/src/main/cpp/components/HealthComp.h:32` «f32  hpMax = 100.0f;        // o teto de vida» |
| 4 | DialogComp | falas+opções+condições V.ONI | `app/src/main/cpp/components/DialogComp.h:72` «std::vector<Fala> falas;» |
| 5 | healthPlayStep | fonte única das transições de vida | `app/src/main/cpp/components/HealthComp.h:56` «void healthPlayStep(Scene& scene, f32 dt);» |

## 2.10 O FORMATO .GONI — escrita e leitura

Cada TIC do .goni é um objecto no array "tics"; componentes por nome "type". A UI viaja em 4 tipos de componente:

|ID| tipo | conteúdo | citação do escritor |
|---|---|---|---|
| 1 | "Control" | kind + o MESMO vocabulário do UiCanvas + base (stretch/ml/mt/mr/mb/px/py/op) | `app/src/main/cpp/core/SceneSerializer.cpp:482` «void appendComponentJson(Json& arr, const Control* ctl) {» |
| 2 | "UIRoot" | presença basta | `app/src/main/cpp/core/SceneSerializer.cpp:469` «void appendComponentJson(Json& arr, const UIRoot* root) {» |
| 3 | "TouchControls" | campos só quando != default | `app/src/main/cpp/core/SceneSerializer.cpp:271` «void appendComponentJson(Json& arr, const TouchControls* tc) {» |
| 4 | "UiCanvas" (legado) | elements[] por valor | `app/src/main/cpp/core/SceneSerializer.cpp:450` «void appendComponentJson(Json& arr, const UiCanvas* canvas) {» |

O leitor (dispatcher de componentes em `app/src/main/cpp/core/SceneSerializer.cpp:3080-3086`): «UiCanvas» → fillUiCanvas, «Control» → fillControl, «UIRoot» → marcador, «TouchControls» → fillTouchControls (`app/src/main/cpp/core/SceneSerializer.cpp:3086` «fillTouchControls(store.get<TouchControls>(h), jc);   // 0.7.3»).

Política de compat (forward-compat): campos ausentes = defaults — `app/src/main/cpp/core/SceneSerializer.cpp:1355` «Campos ausentes =». Kinds desconhecidos são IGNORADOS à leitura: `app/src/main/cpp/core/SceneSerializer.cpp:1390` «continue;   // kind desconhecido — ignora (forward-compat)».

## 2.11 MIGRAÇÕES

1. UiCanvas→árvore: `migrateUiCanvasToTree` em `app/src/main/cpp/core/SceneSerializer.cpp:2931` «void migrateUiCanvasToTree(Scene& scene) {» — corre ao CARREGAR (`app/src/main/cpp/core/SceneSerializer.cpp:3118` «migrateUiCanvasToTree(scene);»), promove o hospedeiro a UIRoot, cria um TIC filho por elemento com `ctl->elem = e` (`app/src/main/cpp/core/SceneSerializer.cpp:2970` «ctl->elem = e;                  // payload por valor (0.7.0)»), resolve containers por NOME e REMOVE o canvas («a migração é DE MEMÓRIA — o ficheiro no disco não é reescrito» em `app/src/main/cpp/core/SceneSerializer.cpp:3116-3117`).
2. Cura de auto-parent ao carregar (0.8.9): o .goni com parent==nome próprio é curado com erro legível — `app/src/main/cpp/core/SceneSerializer.cpp:1293` «era pai de SI MESMO no .goni».
3. Não há versão numérica do sub-formato UI: a compat é por PRESENÇA de chaves («só serializam != default»), sem número de versão do elemento — a política declarada em `app/src/main/cpp/components/UiCanvas.h:26` «(política forward-compat do SceneSerializer)».

## 2.12 ONDE SE EDITA (resumo dos três editores)

1. Canva Compose (produção, tablet do dono): envia `setComponentProp` com os ids da tabela kControl — os campos do §2.4; o joystick/botões por TouchControls relX/relY/btn2x/btn2y/size — `app/src/main/java/vv/goni/editor/UiWorkspace.kt:279` «EditorClient.setComponentProp(» (bloco commitMove do joystick).
2. Inspector C++ clássico (modo UI): plano de linhas UiInspRow com as 43 kinds de linha (PosX…Remove/Pads) — `app/src/main/cpp/ui/UiEditor.h:101` «enum class Kind : u8 {».
3. Bridge: TODA a edição passa pela lista branca kControl/kTouchControls — `app/src/main/cpp/editor-bridge/EditorBridge.cpp:1852` «(fora da lista branca de edição)».
