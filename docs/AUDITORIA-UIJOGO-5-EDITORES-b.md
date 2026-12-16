# AUDITORIA-UIJOGO-5-EDITORES-b — O EDITOR C++ CLÁSSICO + A MATRIZ DE PARIDADE (v1.3.8)

HEAD auditado: e069cb84eb5074d0da41e4ecb31af5edf4ee8d6f (tag v1.3.8-C33). Continuação de 5-EDITORES-a.

## 5.6 O EDITOR C++ CLÁSSICO DE UI — função a função

O modo UI clássico (separador "3D | UI" do EditorState — `app/src/main/cpp/ui/EditorUi.h:177` «bool   uiMode = false;          // separador "3D | UI": true = viewport 2D») desenha o viewport 2D WYSIWYG com o MESMO resolver/drawElement do Play. Funções de UiEditor.cpp (3836 linhas; lista completa em /tmp/h/simbolos.tsv — extraída por script, doc 0 §P4):

|ID| função | linha | papel | citação |
|---|---|---|---|---|
| 1 | anyOverlayOpen/fullscreenOverlay | 75/89 | algum overlay modal aberto | `app/src/main/cpp/ui/UiEditor.cpp:75` «bool anyOverlayOpen(const EditorState& st) {» |
| 2 | uiDeviceAspectName/Value/FrameRect | 108-126 | a moldura de proporção do device | `app/src/main/cpp/ui/UiEditor.cpp:126` «UiRect uiDeviceFrameRect(u32 aspect, f32 sw, f32 sh) {» |
| 3 | drawUiViewport | 160 | o viewport 2D: fundo BG, espelho da árvore, transform scale-to-fit, moldura do device, resolver, joysticks, elementos com clip e texto escalado | `app/src/main/cpp/ui/UiEditor.cpp:160` «void drawUiViewport(UiContext& ui, Scene& scene, EditorState& st,» |
| 4 | uiElementHasText/Action/Texture/Align | 804-823 | capacidades por tipo (Inspector) | `app/src/main/cpp/ui/UiEditor.cpp:804` «bool uiElementHasText(UiElement::Kind k) {» |
| 5 | uiPlusChoiceKind | 836 | o mapa «+»→Kind (1..7, 8=Joystick, 9/10 containers) | `app/src/main/cpp/ui/UiEditor.cpp:836` «int uiPlusChoiceKind(int choice) {» |
| 6 | uiInspectorPlan(Control) | 888/974 | o plano de linhas do Inspector (43 kinds de linha) | `app/src/main/cpp/ui/UiEditor.cpp:888` «u32 uiInspectorPlan(const UiElement& e, const TextMetrics& m, UiInspRow* rows,» |
| 7 | drawUiInspector | 1096 | desenha o Inspector e faz o dispatch das linhas (sliders/toggles/teclado) | `app/src/main/cpp/ui/UiEditor.cpp:1096` «bool drawUiInspector(UiContext& ui, Scene& scene, EditorState& st,» |
| 8 | uiAddElement | 1990 | o caminho LEGADO (UiCanvas; kinds 0..8) | `app/src/main/cpp/ui/UiEditor.cpp:1990` «bool uiAddElement(Scene& scene, EditorState& st, u32 kind, f32 sw, f32 sh) {» |
| 9 | ensureUiTic/ensureUiRoot | 2043/2070 | assegura o TIC "UI" (legado) / a RAIZ UIRoot (árvore) | `app/src/main/cpp/ui/UiEditor.cpp:2070` «Handle ensureUiRoot(Scene& scene, EditorState& st) {» |
| 10 | uiAddTreeElement | 2159 | cria o TIC filho com Control + defaults partilhados + cascata | `app/src/main/cpp/ui/UiEditor.cpp:2159` «bool uiAddTreeElement(Scene& scene, EditorState& st, u32 kind, f32 sw,» |
| 11 | uiAddTreeJoystick | 2223 | cria TIC joystick (Control + TouchControls + cascata 12%) | `app/src/main/cpp/ui/UiEditor.cpp:2223` «bool uiAddTreeJoystick(Scene& scene, EditorState& st) {» |
| 12 | uiDetachElement | 2272 | desliga do container conservando a posição | `app/src/main/cpp/ui/UiEditor.cpp:2272` «void uiDetachElement(UiCanvas& c, i32 element, f32 sw, f32 sh,» |
| 13 | uiGizmoScaleToRect | 2299 | o gizmo de escala (reancora ao rect) | `app/src/main/cpp/ui/UiEditor.cpp:2299` «void uiGizmoScaleToRect(UiElement& e, const UiRect& nr,» |
| 14 | drawContextMenu/drawRemoveDialog | 2331/2387 | menu ⋮ e confirmação de remoção | `app/src/main/cpp/ui/UiEditor.cpp:2331` «int drawContextMenu(UiContext& ui, const InputState& in, f32 sw, f32 sh,» |
| 15 | reparentTic/isDescendant/canReparentTo/collectSubtree/destroyWithChildren/duplicateWithChildren | 2529-2629 | as operações de ÁRVORE (0.11-H) | `app/src/main/cpp/ui/UiEditor.cpp:2551` «bool canReparentTo(const Scene& scene, Handle src, Handle newParent) {» |
| 16 | duplicateTic | 2673 | duplica por valor (nome único Godot) | `app/src/main/cpp/ui/UiEditor.cpp:2673` «Handle duplicateTic(Scene& scene, Handle h) {» |
| 17 | keyboardLayout | 2711 | a FONTE ÚNICA da geometria do teclado in-app (4×10 + linha de baixo) | `app/src/main/cpp/ui/UiEditor.cpp:2711` «KeyboardLayout keyboardLayout(f32 sw, f32 sh, const safe::Insets& ins) {» |
| 18 | drawTextInput | 2817 | o overlay do teclado (buffer no EditorState) | `app/src/main/cpp/ui/UiEditor.cpp:2817` «int drawTextInput(UiContext& ui, const InputState& in, f32 sw, f32 sh,» |
| 19 | openTextInput/commitTextInput | 2923/2939 | abre (propósito/tic/elemento) e aplica (renomear/texto/alvo/hex) | `app/src/main/cpp/ui/UiEditor.cpp:2939` «bool commitTextInput(Scene& scene, EditorState& st) {» |
| 20 | browserCrumbs/browserFilterEntries/drawFileBrowser | 3283-3377 | o navegador de ficheiros (picker de textura) | `app/src/main/cpp/ui/UiEditor.cpp:3377` «int drawFileBrowser(UiContext& ui, const InputState& in, f32 sw, f32 sh,» |
| 21 | drawAutosaveDialog/drawApplyDialog | 3733/3781 | diálogos de recuperação/import | `app/src/main/cpp/ui/UiEditor.cpp:3781` «int drawApplyDialog(UiContext& ui, const InputState& in, f32 sw, f32 sh,» |

Funções de EditorUi.cpp (5869 linhas — o chrome clássico; a Lista completa em /tmp/h/simbolos.tsv): as UI-relevantes lidas:

|ID| função | linha | papel | citação |
|---|---|---|---|---|
| 1 | drawHierarchy | 604 | a hierarquia de TICs (a árvore de UI vive aqui em modo clássico) | `app/src/main/cpp/ui/EditorUi.cpp:604` «bool drawHierarchy(UiContext& ui, Scene& scene, EditorState& st) {» |
| 2 | drawInspector | 1355 | o Inspector de TIC (Transform/Mesh/…) | `app/src/main/cpp/ui/EditorUi.cpp:1355` «bool drawInspector(UiContext& ui, Scene& scene, EditorState& st,» |
| 3 | drawTouchControlsAt | 3691 | O desenho partilhado dos controlos (base+knob+JUMP+ACAO2+OLHAR) | `app/src/main/cpp/ui/EditorUi.cpp:3691` «void drawTouchControlsAt(UiContext& ui, const TouchControls& tc, f32 ox,» |
| 4 | drawTouchControls | 3812 | o wrapper do Play (área útil + insets) | `app/src/main/cpp/ui/EditorUi.cpp:3812` «void drawTouchControls(UiContext& ui, const TouchControls& tc, f32 sw, f32 sh) {» |
| 5 | selectTic/clearSelection/selectionAudit | 3914-3925 | a FONTE ÚNICA da seleção (0.10.7) | `app/src/main/cpp/ui/EditorUi.cpp:3914` «Handle selectTic(EditorState& st, Handle h) {» |
| 6 | drawPlusMenu | 3954 | o «+» (1..10 = elementos/joystick/containers) | `app/src/main/cpp/ui/EditorUi.cpp:3954` «int drawPlusMenu(UiContext& ui, const InputState& in, f32 sw,» |
| 7 | drawAssetMenu/applyAssetPick/applyUiTexPick | 5055/5248/5632 | o seletor de assets + o pick de textura de ELEMENTO | `app/src/main/cpp/ui/EditorUi.cpp:5632` «UiTexPickOutcome applyUiTexPick(Scene& scene, Handle tic, i32 element, int pick,» |
| 8 | drawPlayBar | 5821 | a barra do Play clássico | `app/src/main/cpp/ui/EditorUi.cpp:5821` «bool drawPlayBar(UiContext& ui, const InputState& in, f32 sw, f32 sh,» |
| 9 | updateCameraOrbit | 5697 | a câmara de edição (orbit/pan/pinch) | `app/src/main/cpp/ui/EditorUi.cpp:5697` «void updateCameraOrbit(Camera& cam, OrbitState& st, const InputState& in,» |
| 10 | closeAllOverlays | 5673 | fecha tudo ao entrar em Play | `app/src/main/cpp/ui/EditorUi.cpp:5673` «void closeAllOverlays(EditorState& st) {» |

## 5.7 O TECLADO IN-APP e os propósitos de texto

O teclado clássico: geometria 4×10 + linha de baixo (espaço/caso/-/apaga/OK/cancelar) — `app/src/main/cpp/ui/UiEditor.h:329` «struct KeyboardLayout {». Os propósitos: 0 renomear TIC, 1 nome de cena, 2 TEXTO de elemento, 3 alvo de ação, 4 hex do elemento, 6 caixas numéricas, 8/9/10 pesquisas — `app/src/main/cpp/ui/EditorUi.h:224` «int    textPurpose = 0;         // 0 = renomear TIC, 1 = nome de cena,». O commit do propósito 2 escreve o texto no Control: `app/src/main/cpp/ui/UiEditor.cpp:2996` «cw->elem.text = st.textBuf;». Em Play o MESMO teclado escreve AO VIVO no InputText: `app/src/main/cpp/platform/main.cpp:10924-10931` «"ENTRADA DE TEXTO");».

## 5.8 A MATRIZ DE PARIDADE C++ vs Compose

|ID| funcionalidade | editor C++ clássico | Canva Compose | veredicto |
|---|---|---|---|---|
| 1 | criar elemento | «+» → uiPlusChoiceKind→uiAddTreeElement | paleta → uiAddElement (bridge) | PAR: MESMO caminho (bridge usa H.uiAddElement que liga ao mesmo ensureUiRoot) `app/src/main/cpp/editor-bridge/EditorBridge.h:191` «bridge — o MESMO caminho do «+» do editor C++ (ensureUiRoot +» |
| 2 | WYSIWYG drag | viewport 2D com transform partilhado | arrasto por engine rects (setComponentProp x/y) | PAR estrutural (o mesmo resolver) `app/src/main/java/vv/goni/editor/UiWorkspace.kt:11-12` «a edição viaja pela bridge (uiAddElement para criar pelo MESMO caminho» |
| 3 | rodar | gizmo ⊙ com snap 15° (`uiGizmoSnapRot`) | pega de rotação com snap 15° a ±3° | PAR (mesma regra) `app/src/main/cpp/ui/UiRuntime.cpp:1473` «return std::round(deg / 15.0f) * 15.0f;» |
| 4 | escalar | handle de canto + uiGizmoScaleToRect | 4 cantos 20dp | PAR (mesmo contrato) `app/src/main/cpp/ui/UiEditor.h:246-252` «reancora o elemento para o RECT de design dado» |
| 5 | editar texto | teclado in-app propósito 2 | campo «texto» das PROPRIEDADES (IME) | PAR de capacidade; DIVERGE no mecanismo — `app/src/main/java/vv/goni/editor/UiWorkspace.kt:1069` «val txtCampo = p.type == "s"» |
| 6 | cor | hex por teclado (propósito 4) + sliders | «cor» só via pincel/vidro; SEM color picker | FALTA no Compose: campo de cor editável `app/src/main/cpp/ui/UiEditor.cpp:3025-3030` «case 4: {   // 0.8.6: cor do ELEMENTO por hex» |
| 7 | textura do elemento | linha tex: + seletor + applyUiTexPick | SEM picker (só a prop «tex» como texto/asset) | FALTA o picker no Compose `app/src/main/cpp/ui/EditorUi.cpp:5632` «applyUiTexPick(Scene& scene, Handle tic, i32 element, int pick,» |
| 8 | âncoras | Inspector AnchorH/AnchorV cicla | publicadas (ax/ay) mas SEM controlo de mudança | FALTA no Compose — `app/src/main/cpp/ui/UiEditor.cpp:974` «u32 uiInspectorPlanControl» / `app/src/main/cpp/editor-bridge/EditorBridge.cpp:2866` «put(it, "ax", jnum(ax));» |
| 9 | z-order/camadas | a Hierarquia (ordem de slot) | a lista CAMADAS (leitura + olho) | PAR de leitura; SEM reordenação — `app/src/main/java/vv/goni/editor/UiWorkspace.kt:954` «items.asReversed().forEach { it ->» |
| 10 | joystick | proxy editável no viewport 2D + Inspector | arrasto por relX/relY + size | PAR — `app/src/main/java/vv/goni/editor/UiWorkspace.kt:536` «"TouchControls", "relX",» |
| 11 | moldura do device | seletor de proporção 16:9/18:9/20:9 | o PALCO usa o aspect das definições (fit) | DIVERGE em mecanismo, PAR em efeito — `app/src/main/cpp/ui/UiEditor.cpp:126` «UiRect uiDeviceFrameRect(u32 aspect, f32 sw, f32 sh) {» |
| 12 | preview render | mini-ecrã desenhado por drawElement directo | PNG blitado (drawUiTreePreview) | PAR de código — `app/src/main/cpp/ui/UiEditor.cpp:342` «const UiContext::ScopedTextScale scopedScale(ui, t.scale);» |
| 13 | undo/redo | UndoStack (menu Editar) | (a barra Compose manda undo/redo pela bridge) | PAR — `app/src/main/cpp/editor-bridge/EditorBridge.cpp:1598` «if (op == "undo"» |
| 14 | reordenar/agrupar | NÃO EXISTE (reparent ≠ reordenar) | NÃO EXISTE | FALTA em ambos — `app/src/main/cpp/editor-bridge/EditorBridge.cpp:1779` «if (op == "reparentTic") {» |
| 15 | snap | snap do editor (setSnap) | snap 8px LOCAL | DIVERGE — `app/src/main/cpp/editor-bridge/EditorBridge.cpp:1796` «if (op == "setSnap") {» / `app/src/main/java/vv/goni/editor/UiWorkspace.kt:199` «(kotlin.math.round(v / 8f) * 8f)» |

## 5.9 CONFLITOS E CÓDIGO DUPLICADO (o que coexiste hoje)

1. DOIS editores vivos: o chrome C++ clássico E o overlay Compose — o main escolhe por overlayActive/composeOn; com overlay activo os painéis C++ não desenham: `app/src/main/cpp/platform/main.cpp:9893` «const bool composeOn =».
2. DOIS espelhos da MESMA tabela de campos: o plano UiInspRow do Inspector C++ e a tabela kControl da bridge («o espelho do uiInspectorPlanControl» — `app/src/main/cpp/editor-bridge/ComponentProps.cpp:1378-1379` «CONTROL — o espelho do uiInspectorPlanControl do editor C++») — duplicação com risco de deriva (os 34 ids têm de casar).
3. TRÊS desenhos do mesmo canvas (clássico viewport 2D, preview PNG, Canva fallback) partilham drawElement — a paridade é ESTRUTURAL, mas o texto dos controlos diverge no preview (doc 3 §3.15).
4. DUAS seleções: a do EditorState (selectTic) e a da bridge (op select→H.selected) — a bridge escreve na MESMA fonte: `app/src/main/cpp/editor-bridge/EditorBridge.cpp:1190-1196` «if (op == "select") {» região com H.selected.
5. O estado do teclado vive no EditorState C++ (textBuf/textPurpose) mas em Play é usado pela via do main (10924) — o buffer é partilhado entre o editor clássico e o Play (conflito latente se os dois pedirem texto ao mesmo tempo — o playInputText desarma ao fechar: `app/src/main/cpp/platform/main.cpp:10939` «closePlayInputText();   // OK/X/toque fora»).
