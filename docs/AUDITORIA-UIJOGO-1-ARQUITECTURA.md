# AUDITORIA-UIJOGO-1-ARQUITECTURA — O MAPA DA UI DO JOGO (v1.3.8)

HEAD auditado: e069cb84eb5074d0da41e4ecb31af5edf4ee8d6f (tag v1.3.8-C33). O livro de leitura completo (149 ficheiros do âmbito, blob shas, blocos e sentinelas) vive no doc 0b-LIVRO.

## 1.1 O MAPA DOS FICHEIROS NÚCLEO (linhas, papel, funções principais)

|ID| ficheiro | linhas | papel | funções principais | quem chama |
|---|---|---|---|---|---|
| 1 | components/UiCanvas.h/.cpp | 284+210 | O TIPO: UiElement (29 campos) + UiCanvas legado + defaults por tipo | elementDefaults/elementDefaultText/setAnchor — `app/src/main/cpp/components/UiCanvas.h:241` «std::vector<UiElement> elements;» | Control, serializer, editor |
| 2 | components/Control.h | 237 | O TIPO da árvore: base 2D + UiElement por valor + Kind (15) + hook onInput | setKind/writeInputText — `app/src/main/cpp/components/Control.h:86` «UiElement elem;» | collectUiTree, bridge, V.ONI |
| 3 | components/UIRoot.h | 34 | o marcador da raiz | — `app/src/main/cpp/components/UIRoot.h:28` «class UIRoot : public Component {» | ensureUiRoot, colecta |
| 4 | components/TouchControls.h/.cpp | 142+239 | o INPUT do jogo: joystick/jump/acao2/olhar + layoutFor | touchBegin/Move/End, axis, action, lookPress — `app/src/main/cpp/components/TouchControls.h:69` «Layout layoutFor(f32 aw, f32 ah) const;» | main (feed), drawTouchControlsAt |
| 5 | components/InputMap.h + physics/InputSource.h | 20+24 | a ligação física: 0..1 fonte por TIC | `app/src/main/cpp/components/InputMap.h:17` «const InputSource* source = nullptr;» | PhysicsSystem |
| 6 | ui/UiRuntime.h/.cpp | 245+1477 | O LAYOUT + DESENHO + HIT + AÇÕES (fonte única) | elementRect/controlRect/resolveCanvasLayout/drawElement/drawCanvas/drawUiTree/drawUiTreePreview/collectUiTree/hitTestUiTree/applyUiAction — `app/src/main/cpp/ui/UiRuntime.cpp:368` «bool drawElement(UiContext& uictx, const UiElement& e, const UiRect& r,» | Play (main), editor, preview, bridge |
| 7 | ui/UiContext.h/.cpp | 776+1618 | os PRIMITIVOS + batches + tema + teclado de scroll + ScopedScreen/ScopedClip/ScopedTextScale | panel/frame/label/imageQuad/runs — `app/src/main/cpp/ui/UiContext.h:148` «void panel(f32 x, f32 y, f32 w, f32 h, const f32 color[4]);» | todo o desenho |
| 8 | ui/FontAtlas.h/.cpp + TextFit.h | 160+247+241 | a FONTE (atlas 28px) + o FIT do texto | loadFromPaths/glyphFor/widthOf; ellipsize/wrap — `app/src/main/cpp/ui/FontAtlas.h:117` «bool loadFromPaths(const char* const* paths, u32 count, f32 heightPx);» | UiContext |
| 9 | ui/PlayWidgets.h/.cpp | 121+391 | o INPUT dos widgets de jogo (InputText/Scroll/Slider/Toggle) | inputTextAt/inputTextSync/drawInputFocus/scrollAt/feedScrollDrag/feedValueWidgets — `app/src/main/cpp/ui/PlayWidgets.cpp:253` «u32 feedValueWidgets(Scene& scene, const InputState& in,» | main em Play |
| 10 | ui/DialogRuntime.h/.cpp + DialogComp.h | 141+373+137 | o PAINEL de diálogo em Play (falas/opções/condições V.ONI) | open/advance/choose/feed/draw/panelLayout — `app/src/main/cpp/ui/DialogRuntime.h:43` «namespace dlg {» | main em Play |
| 11 | components/HealthComp.h/.cpp | 58+62 | a VIDA do TIC (alimenta HealthBar por V.ONI) | healthPlayStep — `app/src/main/cpp/components/HealthComp.h:56` «void healthPlayStep(Scene& scene, f32 dt);» | main em Play |
| 12 | ui/UiEditor.h/.cpp | 418+3836 | O EDITOR C++ CLÁSSICO de UI (viewport 2D/Inspector/teclado/browser) | drawUiViewport/uiAddTree*/keyboardLayout/drawTextInput — `app/src/main/cpp/ui/UiEditor.cpp:160` «void drawUiViewport(UiContext& ui, Scene& scene, EditorState& st,» | main em modo UI |
| 13 | ui/EditorUi.h/.cpp + EditorLayout.h | 988+5869+1309 | o CHROME clássico + drawTouchControlsAt + estado do editor | drawHierarchy/drawInspector/drawTouchControlsAt/selectTic — `app/src/main/cpp/ui/EditorUi.cpp:3691` «void drawTouchControlsAt(UiContext& ui, const TouchControls& tc, f32 ox,» | main em editor |
| 14 | editor-bridge/EditorBridge.cpp (+ComponentProps.cpp 1924) | 3237+1924 | A PONTE: 61 ops + snapshot (uiTree/uiPreview/handles string) | execCommand/publish — `app/src/main/cpp/editor-bridge/EditorBridge.cpp:1377` «if (op == "uiAddElement") {» | EditorClient (poll/commands) |
| 15 | core/SceneSerializer.cpp | 3123 | A SERIALIZAÇÃO .goni (4 componentes UI + migração) | appendUiElementJson/fillUiElementJson/migrateUiCanvasToTree — `app/src/main/cpp/core/SceneSerializer.cpp:2931` «void migrateUiCanvasToTree(Scene& scene) {» | save/load |
| 16 | platform/main.cpp | 14274 | O HOST: play window, feeds, drawCanvasPlay, renderUiPreviewPng, bh.uiStage | drawCanvasPlay/renderUiPreviewPng/feedTouchControls — `app/src/main/cpp/platform/main.cpp:2340` «const char* renderUiPreviewPng(f32 maxW) {» | — |
| 17 | UiWorkspace.kt + EditorClient.kt | 1223+1376 | O CANVA COMPOSE + o cliente da ponte | CanvaCanvas/LayersRail/poll — `app/src/main/java/vv/goni/editor/UiWorkspace.kt:206` «internal fun UiWorkspace(visible: Boolean, onDismiss: () -> Unit) {» | — |

## 1.2 O FLUXO COMPLETO (diagrama de caixas em texto)

```
[.goni em disco]
   │ save: SceneSerializer (appendUiElementJson — 29 chaves por elemento)
   ▼
[Scene em memória: TICs] ── UIRoot (raiz) ── Control (elem por valor) ── TouchControls
   │ load: fillUiElementJson + migrateUiCanvasToTree (canvas→árvore, em memória)
   ▼
[collectUiTree — o espelho UiTreeView (cópia por valor; joystick rect DERIVADO)]
   │ resolveCanvasLayout (âncoras + containers + scroll; cap 32 do chamador)
   ▼
[drawElement (o MESMO código nos TRÊS caminhos)]
   ├── Play:      main.cpp drawCanvasPlay → drawUiTree (+drawTouchControlsAt) [ScopedScreen na janela]
   ├── Clássico:  UiEditor.cpp drawUiViewport (transform scale-to-fit + ScopedTextScale)
   └── Preview:   renderUiPreviewPng → drawUiTreePreview (k=alvo/sw) → glReadPixels → PNG → base64
                    ▲ uiPreview (a pedido: abrir/largar/aplicar)
   ══════════ A BRIDGE (EditorBridge.cpp — 61 ops) ══════════
   Comandos (fila):  uiAddElement/setComponentProp/renameTic/duplicateTic/deleteTic/select/…
   Snapshot (10 Hz): uiTree {w,h,root,items{x,y,w,ht,rot,vis,op,parent,ax,ay}} + uiPreview {v,png}
                     handles como STRING exacta (F1 1.3.8)
   ▲▼ JSON
[EditorClient.kt (poll 10 Hz → EditorSnapshot imutável)] → [UiWorkspace.kt (o Canva Compose)]
   │ toques → comandos;  bitmap do preview BLITADO no palco; gizmos 12dp/7dp/2dp
   ▼
[O DONO vê o JOGO no Canva (o MESMO drawElement do Play)]
```

## 1.3 ONDE VIVE CADA ESTADO E QUEM O MUTA

|ID| estado | onde vive | quem escreve | citação |
|---|---|---|---|---|
| 1 | os dados da UI | TICs da Scene (Control.elem por valor) | editor (bridge ops), V.ONI (texto/valor), Play (scroll/visible) | `app/src/main/cpp/components/Control.h:86` «UiElement elem;» |
| 2 | o layout RESOLVIDO | efémero por frame (CanvasLayout) | o resolver (puro) | `app/src/main/cpp/ui/UiRuntime.h:101` «struct CanvasLayout {» |
| 3 | a seleção | EditorState.selected (C++) E a bridge lê por H.selected | selectTic/op select (FONTE ÚNICA 0.10.7) | `app/src/main/cpp/ui/EditorUi.cpp:3914` «Handle selectTic(EditorState& st, Handle h) {» |
| 4 | o estado do gesto | TouchControls (slots) / PlayWidgets drags / EditorState (elDrag…) | os feeds do main | `app/src/main/cpp/components/TouchControls.h:94` «bool ownsSlot(u32 slot) const {» |
| 5 | o preview | S.uiPreviewB64/Version na bridge + cache por v no Kotlin | o op uiPreview | `app/src/main/cpp/editor-bridge/EditorBridge.cpp:2921` «put(pv, "png", jstr(S.uiPreviewB64));» |
| 6 | a janela de Play | g_playWindow (main) + o eco na PlayState | op playWindowRect (a UI Compose publica) | `app/src/main/cpp/editor-bridge/EditorBridge.cpp:1137` «if (op == "playWindowRect") {» |
| 7 | o estado Compose | snap.uiTree/uiPreview (imutável) + CanvaLocalState (snap/pincel) | o decode do snapshot + toques locais | `app/src/main/java/vv/goni/editor/UiWorkspace.kt:182` «var snapOn by mutableStateOf(true)» |
| 8 | o estado do editor clássico | EditorState (122+ campos: uiMode/selElement/textBuf/…) | os draws e o main | `app/src/main/cpp/ui/EditorUi.h:100` «struct EditorState {» |

## 1.4 CÓDIGO MORTO E DUPLICADO (UI)

1. O CAMINHO LEGADO UiCanvas: mantido para compat (o load converte e REMOVE — «o canvas sai (deprecated)» — `app/src/main/cpp/core/SceneSerializer.cpp:2990` «host->removeComponent<UiCanvas>();» região da migração); em produção os canvases ficam VAZIOS (a migração esvazia-os) — a persistência ainda o escreve se existir: `app/src/main/cpp/core/SceneSerializer.cpp:450` «void appendComponentJson(Json& arr, const UiCanvas* canvas) {».
2. CAMPOS MORTOS no draw: opacity/pivotX/pivotY/stretch (doc 2 §2.5 — greps vazios colados).
3. A DUPLICAÇÃO dos espelhos: plano UiInspRow (Inspector C++) × tabela kControl (bridge) × uiInspectorPlanControl — três descrições dos MESMOS campos: `app/src/main/cpp/editor-bridge/ComponentProps.cpp:1378` «CONTROL — o espelho do uiInspectorPlanControl do editor C++».
4. A Timeline dos alvos UiPos/UiColor/UiAlpha lê SÓ o legado (doc 6 D13) — caminho morto para a árvore: `app/src/main/cpp/ui/Timeline.cpp:34` «const UiCanvas* ui = tic.getComponent<UiCanvas>();».
5. O DRAW dos joystick/botão no drawElement: os kinds joystick NUNCA passam (rect derivado + visible=false no espelho) — `app/src/main/cpp/ui/UiRuntime.cpp:1121` «m.kind = UiElement::Kind::Panel;   // NUNCA passa no drawElement».
