# AUDITORIA-UIJOGO-0c-SIMBOLOS-NAO-CITADOS — a lista P4 dos símbolos extraídos e NÃO citados

Extração P4: regex (ctags não existe no ambiente — verificado com `command -v ctags` → vazio) sobre os 28 ficheiros NÚCLEO; comando: `python3 /home/z/my-project/scripts/h/extra_simb.py` → total 863 símbolos (funções/métodos/structs/classes/enums/constantes). Citados nos documentos: 470 (54,5%). A lista abaixo (393) tem RAZÃO por categoria:

1. `inline` helpers de vocabulário/conversão (ex.: uiElementKindName, uiAlignName) — citados INDIRECTAMENTE pelas chaves/vocabulário que devolvem (doc 2) e pelos chamadores citados (Control.h:203); a citação directa duplicaria linhas sem nova informação.
2. Funções do UiContext.cpp (emit*/recordRun*/draw* internas do quad batch) — o doc 3 cita os PRIMITIVOS públicos e o mecanismo; os internos de emissão não são parte do desenho por tipo.
3. Membros de suporte (isContainer/isJoystick/getters) — cobertos pelos campos e kinds citados (doc 2).
4. Funções do chrome do editor clássico não-UI (drawSettingsMenu, drawImportMenu, centerRect, dividerInput…) — fora do caminho da UI de jogo (o doc 5-b cita as UI-relevantes).
5. Widgets internos de UiEditor.cpp/EditorUi.cpp (uiSliderRow, pressedOutside, wrapText3…) — auxiliares dos citados.

Lista completa (ficheiro:linha 	 nome 	 assinatura):

```
app/src/main/cpp/components/UiCanvas.h:158	uiElementKindName	inline const char* uiElementKindName(
app/src/main/cpp/components/UiCanvas.h:179	uiActionName	inline const char* uiActionName(
app/src/main/cpp/components/UiCanvas.h:193	uiElementTransition	inline UiElement::Transition uiElementTransition(
app/src/main/cpp/components/UiCanvas.h:199	uiElementIsContainer	inline bool uiElementIsContainer(
app/src/main/cpp/components/UiCanvas.h:206	uiElementIsLayoutParent	inline bool uiElementIsLayoutParent(
app/src/main/cpp/components/UiCanvas.h:207	uiElementIsContainer	return uiElementIsContainer(
app/src/main/cpp/components/UiCanvas.h:211	uiAlignName	inline const char* uiAlignName(
app/src/main/cpp/components/UiCanvas.h:221	uiTextStyleName	inline const char* uiTextStyleName(
app/src/main/cpp/components/UiCanvas.h:231	uiTextStyleFromName	inline UiElement::TextStyle uiTextStyleFromName(
app/src/main/cpp/components/UiCanvas.h:264	reanchor	static void reanchor(
app/src/main/cpp/components/UiCanvas.cpp:179	reanchor	void UiCanvas::reanchor(
app/src/main/cpp/components/Control.h:98	isContainer	bool isContainer(
app/src/main/cpp/components/Control.h:102	isJoystick	bool isJoystick(
app/src/main/cpp/components/Control.h:105	isLayoutParent	bool isLayoutParent(
app/src/main/cpp/components/Control.h:106	isContainer	return isContainer(
app/src/main/cpp/components/Control.h:147	posX	f32 posX(
app/src/main/cpp/components/Control.h:148	posY	f32 posY(
app/src/main/cpp/components/Control.h:151	setPos	void setPos(
app/src/main/cpp/components/Control.h:155	setSize	void setSize(
app/src/main/cpp/components/Control.h:184	controlKindName	inline const char* controlKindName(
app/src/main/cpp/components/Control.h:203	uiElementKindName	return uiElementKindName(
app/src/main/cpp/components/Control.h:205	controlKindFromName	inline Control::Kind controlKindFromName(
app/src/main/cpp/components/TouchControls.h:77	touchMove	void touchMove(
app/src/main/cpp/components/TouchControls.h:78	touchEnd	void touchEnd(
app/src/main/cpp/components/TouchControls.h:88	joystickActive	bool joystickActive(
app/src/main/cpp/components/TouchControls.h:89	knobX	f32  knobX(
app/src/main/cpp/components/TouchControls.h:90	knobY	f32  knobY(
app/src/main/cpp/components/TouchControls.h:91	buttonHeld	bool buttonHeld(
app/src/main/cpp/components/TouchControls.h:92	button2Held	bool button2Held(
app/src/main/cpp/components/TouchControls.h:99	baseX	f32  baseX(
app/src/main/cpp/components/TouchControls.h:110	lookEnd	void lookEnd(
app/src/main/cpp/components/TouchControls.h:111	ownsLook	bool ownsLook(
app/src/main/cpp/components/TouchControls.h:120	lookJoyActive	bool lookJoyActive(
app/src/main/cpp/components/TouchControls.h:121	lookKnobX	f32  lookKnobX(
app/src/main/cpp/components/TouchControls.h:122	lookKnobY	f32  lookKnobY(
app/src/main/cpp/components/TouchControls.cpp:95	touchMove	void TouchControls::touchMove(
app/src/main/cpp/components/TouchControls.cpp:102	touchEnd	void TouchControls::touchEnd(
app/src/main/cpp/components/TouchControls.cpp:215	lookEnd	void TouchControls::lookEnd(
app/src/main/cpp/ui/UiRuntime.h:79	menuLineAt	bool menuLineAt(
app/src/main/cpp/ui/UiRuntime.h:130	uiRotatedRectHit	bool uiRotatedRectHit(
app/src/main/cpp/ui/UiRuntime.h:134	uiGizmoCornerRect	UiRect uiGizmoCornerRect(
app/src/main/cpp/ui/UiRuntime.h:136	uiGizmoRotateHandleRect	UiRect uiGizmoRotateHandleRect(
app/src/main/cpp/ui/UiRuntime.h:160	hitTestCanvas	CanvasHit hitTestCanvas(
app/src/main/cpp/ui/UiRuntime.h:215	SceneSwap	enum class SceneSwap
app/src/main/cpp/ui/UiRuntime.h:229	UiActionResult	struct UiActionResult
app/src/main/cpp/ui/UiRuntime.cpp:21	uiRotatedRectHit	bool uiRotatedRectHit(
app/src/main/cpp/ui/UiRuntime.cpp:22	uiGizmoCornerRect	UiRect uiGizmoCornerRect(
app/src/main/cpp/ui/UiRuntime.cpp:23	uiGizmoRotateHandleRect	UiRect uiGizmoRotateHandleRect(
app/src/main/cpp/ui/UiRuntime.cpp:31	inRect	bool inRect(
app/src/main/cpp/ui/UiRuntime.cpp:37	ScopedQuadXform	struct ScopedQuadXform
app/src/main/cpp/ui/UiRuntime.cpp:64	menuLineAt	bool menuLineAt(
app/src/main/cpp/ui/UiRuntime.cpp:143	isChildOf	inline bool isChildOf(
app/src/main/cpp/ui/UiRuntime.cpp:442	xform	const ScopedQuadXform xform(
app/src/main/cpp/ui/UiRuntime.cpp:875	hitTestCanvas	CanvasHit hitTestCanvas(
app/src/main/cpp/ui/UiRuntime.cpp:997	slotMap	void slotMap(
app/src/main/cpp/ui/UiRuntime.cpp:1185	clipPalco	const UiContext::ScopedClip clipPalco(
app/src/main/cpp/ui/UiRuntime.cpp:1199	clipP	const UiContext::ScopedClip clipP(
app/src/main/cpp/ui/UiRuntime.cpp:1441	uiRotatedRectHit	bool uiRotatedRectHit(
app/src/main/cpp/ui/UiRuntime.cpp:1443	inRect	return inRect(
app/src/main/cpp/ui/UiRuntime.cpp:1452	inRect	return inRect(
app/src/main/cpp/ui/UiRuntime.cpp:1456	uiGizmoCornerRect	UiRect uiGizmoCornerRect(
app/src/main/cpp/ui/UiRuntime.cpp:1465	uiGizmoRotateHandleRect	UiRect uiGizmoRotateHandleRect(
app/src/main/cpp/ui/UiContext.h:130	setFont	void setFont(
app/src/main/cpp/ui/UiContext.h:144	setTextScale	void setTextScale(
app/src/main/cpp/ui/UiContext.h:157	sdfWidget	void sdfWidget(
app/src/main/cpp/ui/UiContext.h:164	sdfWidgetGlass	void sdfWidgetGlass(
app/src/main/cpp/ui/UiContext.h:170	sdfFireBorder	void sdfFireBorder(
app/src/main/cpp/ui/UiContext.h:174	fireGlowBelow	void fireGlowBelow(
app/src/main/cpp/ui/UiContext.h:181	drawEmbers	void drawEmbers(
app/src/main/cpp/ui/UiContext.h:188	fireBorder2D	void fireBorder2D(
app/src/main/cpp/ui/UiContext.h:208	panelRoundedGradientV	void panelRoundedGradientV(
app/src/main/cpp/ui/UiContext.h:214	glassTopLine	void glassTopLine(
app/src/main/cpp/ui/UiContext.h:219	focusGlow	void focusGlow(
app/src/main/cpp/ui/UiContext.h:224	dividerGradientV	void dividerGradientV(
app/src/main/cpp/ui/UiContext.h:240	setQuadXform	void setQuadXform(
app/src/main/cpp/ui/UiContext.h:247	clearQuadXform	void clearQuadXform(
app/src/main/cpp/ui/UiContext.h:250	drawLine	void drawLine(
app/src/main/cpp/ui/UiContext.h:292	labelFitted	void labelFitted(
app/src/main/cpp/ui/UiContext.h:299	labelFittedStyled	void labelFittedStyled(
app/src/main/cpp/ui/UiContext.h:308	buttonCompact	bool buttonCompact(
app/src/main/cpp/ui/UiContext.h:318	auditRowFloorNext	void auditRowFloorNext(
app/src/main/cpp/ui/UiContext.h:322	auditOverlayBegin	void auditOverlayBegin(
app/src/main/cpp/ui/UiContext.h:323	auditOverlayEnd	void auditOverlayEnd(
app/src/main/cpp/ui/UiContext.h:329	auditFitByDesignNext	void auditFitByDesignNext(
app/src/main/cpp/ui/UiContext.h:335	widgetHit	bool widgetHit(
app/src/main/cpp/ui/UiContext.h:343	dragHandle	bool dragHandle(
app/src/main/cpp/ui/UiContext.h:351	dragClaim	bool dragClaim(
app/src/main/cpp/ui/UiContext.h:356	releaseClaim	void releaseClaim(
app/src/main/cpp/ui/UiContext.h:365	pointerDownAt	bool pointerDownAt(
app/src/main/cpp/ui/UiContext.h:377	pointerPos	bool pointerPos(
app/src/main/cpp/ui/UiContext.h:393	sliderCore	bool sliderCore(
app/src/main/cpp/ui/UiContext.h:401	beginScroll	void beginScroll(
app/src/main/cpp/ui/UiContext.h:402	endScroll	void endScroll(
app/src/main/cpp/ui/UiContext.h:403	scrollOffset	f32  scrollOffset(
app/src/main/cpp/ui/UiContext.h:407	scrollTap	bool scrollTap(
app/src/main/cpp/ui/UiContext.h:411	scrollSetOffset	void scrollSetOffset(
app/src/main/cpp/ui/UiContext.h:419	auditBegin	void auditBegin(
app/src/main/cpp/ui/UiContext.h:422	auditEnd	void auditEnd(
app/src/main/cpp/ui/UiContext.h:423	auditRecord	const layout::Record& auditRecord(
app/src/main/cpp/ui/UiContext.h:424	auditing	bool auditing(
app/src/main/cpp/ui/UiContext.h:429	solidsForTest	const QuadBatch& solidsForTest(
app/src/main/cpp/ui/UiContext.h:430	glyphsForTest	const QuadBatch& glyphsForTest(
app/src/main/cpp/ui/UiContext.h:432	sdfForTest	const SdfBatch& sdfForTest(
app/src/main/cpp/ui/UiContext.h:436	imagesForTest	const QuadBatch& imagesForTest(
app/src/main/cpp/ui/UiContext.h:437	imageBatchCountForTest	u32 imageBatchCountForTest(
app/src/main/cpp/ui/UiContext.h:442	setImageResolver	void setImageResolver(
app/src/main/cpp/ui/UiContext.h:458	runCountForTest	u32 runCountForTest(
app/src/main/cpp/ui/UiContext.h:459	runTexForTest	u32 runTexForTest(
app/src/main/cpp/ui/UiContext.h:462	runFirstVertexForTest	u32 runFirstVertexForTest(
app/src/main/cpp/ui/UiContext.h:465	runVertexCountForTest	u32 runVertexCountForTest(
app/src/main/cpp/ui/UiContext.h:546	scrollOffsetForTest	f32 scrollOffsetForTest(
app/src/main/cpp/ui/UiContext.h:563	hasFont	bool hasFont(
app/src/main/cpp/ui/UiContext.h:575	fontWidthCode	f32  fontWidthCode(
app/src/main/cpp/ui/UiContext.h:594	screenWidth	f32  screenWidth(
app/src/main/cpp/ui/UiContext.h:595	screenHeight	f32  screenHeight(
app/src/main/cpp/ui/UiContext.h:599	statusLine	void statusLine(
app/src/main/cpp/ui/UiContext.h:614	contentHeightPx	f32 contentHeightPx(
app/src/main/cpp/ui/UiContext.h:617	toolbarRect	UiRect toolbarRect(
app/src/main/cpp/ui/UiContext.h:618	toolbarRect	return safe::toolbarRect(
app/src/main/cpp/ui/UiContext.h:620	statusRect	UiRect statusRect(
app/src/main/cpp/ui/UiContext.h:621	statusRect	return safe::statusRect(
app/src/main/cpp/ui/UiContext.h:623	viewportRect	UiRect viewportRect(
app/src/main/cpp/ui/UiContext.h:624	viewportRect	return safe::viewportRect(
app/src/main/cpp/ui/UiContext.h:633	emitTo	bool emitTo(
app/src/main/cpp/ui/UiContext.h:638	emitGradientV	bool emitGradientV(
app/src/main/cpp/ui/UiContext.h:643	emitGlyphCorners	void emitGlyphCorners(
app/src/main/cpp/ui/UiContext.h:649	recordRun	void recordRun(
app/src/main/cpp/ui/UiContext.h:651	recordRunSdf	void recordRunSdf(
app/src/main/cpp/ui/UiContext.h:654	emitQuadCornersClipped	void emitQuadCornersClipped(
app/src/main/cpp/ui/UiContext.h:660	setGlassTexture	void setGlassTexture(
app/src/main/cpp/ui/UiContext.h:661	glassTexture	u32  glassTexture(
app/src/main/cpp/ui/UiContext.h:663	setMonoFont	void setMonoFont(
app/src/main/cpp/ui/UiContext.h:664	monoMode	void monoMode(
app/src/main/cpp/ui/UiContext.h:665	monoActive	bool monoActive(
app/src/main/cpp/ui/UiContext.h:724	ScrollSlot	struct ScrollSlot
app/src/main/cpp/ui/UiContext.h:761	auditAdd_	void auditAdd_(
app/src/main/cpp/ui/UiContext.h:762	auditLabel_	void auditLabel_(
app/src/main/cpp/ui/UiContext.cpp:63	emitTo	bool UiContext::emitTo(
app/src/main/cpp/ui/UiContext.cpp:102	emitGlyphCorners	void UiContext::emitGlyphCorners(
app/src/main/cpp/ui/UiContext.cpp:150	recordRun	void UiContext::recordRun(
app/src/main/cpp/ui/UiContext.cpp:163	recordRunSdf	void UiContext::recordRunSdf(
app/src/main/cpp/ui/UiContext.cpp:176	auditBegin	void UiContext::auditBegin(
app/src/main/cpp/ui/UiContext.cpp:192	auditEnd	void UiContext::auditEnd(
app/src/main/cpp/ui/UiContext.cpp:194	auditAdd_	void UiContext::auditAdd_(
app/src/main/cpp/ui/UiContext.cpp:226	auditLabel_	void UiContext::auditLabel_(
app/src/main/cpp/ui/UiContext.cpp:300	kCornerSteps	constexpr int kCornerSteps
app/src/main/cpp/ui/UiContext.cpp:301	cornerInset	inline f32 cornerInset(
app/src/main/cpp/ui/UiContext.cpp:362	emitGradientV	bool UiContext::emitGradientV(
app/src/main/cpp/ui/UiContext.cpp:390	panelRoundedGradientV	void UiContext::panelRoundedGradientV(
app/src/main/cpp/ui/UiContext.cpp:449	glassTopLine	void UiContext::glassTopLine(
app/src/main/cpp/ui/UiContext.cpp:471	focusGlow	void UiContext::focusGlow(
app/src/main/cpp/ui/UiContext.cpp:496	dividerGradientV	void UiContext::dividerGradientV(
app/src/main/cpp/ui/UiContext.cpp:537	kArcSeg	const int kArcSeg
app/src/main/cpp/ui/UiContext.cpp:581	fprintf	std::fprintf(
app/src/main/cpp/ui/UiContext.cpp:662	labelFittedStyled	void UiContext::labelFittedStyled(
app/src/main/cpp/ui/UiContext.cpp:691	labelFitted	void UiContext::labelFitted(
app/src/main/cpp/ui/UiContext.cpp:698	widgetHit	bool UiContext::widgetHit(
app/src/main/cpp/ui/UiContext.cpp:733	dragHandle	bool UiContext::dragHandle(
app/src/main/cpp/ui/UiContext.cpp:755	dragClaim	bool UiContext::dragClaim(
app/src/main/cpp/ui/UiContext.cpp:779	sdfWidget	void UiContext::sdfWidget(
app/src/main/cpp/ui/UiContext.cpp:827	sdfWidgetGlass	void UiContext::sdfWidgetGlass(
app/src/main/cpp/ui/UiContext.cpp:871	sdfFireBorder	void UiContext::sdfFireBorder(
app/src/main/cpp/ui/UiContext.cpp:914	fireGlowBelow	void UiContext::fireGlowBelow(
app/src/main/cpp/ui/UiContext.cpp:943	drawEmbers	void UiContext::drawEmbers(
app/src/main/cpp/ui/UiContext.cpp:952	kCount	constexpr int kCount
app/src/main/cpp/ui/UiContext.cpp:1057	emitQuadCornersClipped	void UiContext::emitQuadCornersClipped(
app/src/main/cpp/ui/UiContext.cpp:1101	drawButtonVisual	void drawButtonVisual(
app/src/main/cpp/ui/UiContext.cpp:1221	buttonCompact	bool UiContext::buttonCompact(
app/src/main/cpp/ui/UiContext.cpp:1238	sliderCore	return sliderCore(
app/src/main/cpp/ui/UiContext.cpp:1243	sliderCore	bool UiContext::sliderCore(
app/src/main/cpp/ui/UiContext.cpp:1289	beginScroll	void UiContext::beginScroll(
app/src/main/cpp/ui/UiContext.cpp:1365	dragTo	scroll::dragTo(
app/src/main/cpp/ui/UiContext.cpp:1394	endScroll	void UiContext::endScroll(
app/src/main/cpp/ui/UiContext.cpp:1406	beginDrag	scroll::beginDrag(
app/src/main/cpp/ui/UiContext.cpp:1431	scrollOffset	f32 UiContext::scrollOffset(
app/src/main/cpp/ui/UiContext.cpp:1439	scrollTap	bool UiContext::scrollTap(
app/src/main/cpp/ui/UiContext.cpp:1454	scrollSetOffset	void UiContext::scrollSetOffset(
app/src/main/cpp/ui/UiContext.cpp:1463	statusLine	void UiContext::statusLine(
app/src/main/cpp/ui/UiContext.cpp:1478	centeredBaseline	theme::centeredBaseline(
app/src/main/cpp/ui/UiContext.cpp:1531	fireBorder2D	void UiContext::fireBorder2D(
app/src/main/cpp/ui/FontAtlas.h:55	utf8Decode	inline u32 utf8Decode(
app/src/main/cpp/ui/FontAtlas.h:139	hasGlyph	bool hasGlyph(
app/src/main/cpp/ui/FontAtlas.cpp:58	readFile	bool readFile(
app/src/main/cpp/ui/FontAtlas.cpp:63	fseek	std::fseek(
app/src/main/cpp/ui/FontAtlas.cpp:65	fseek	std::fseek(
app/src/main/cpp/ui/FontAtlas.cpp:67	fclose	std::fclose(
app/src/main/cpp/ui/FontAtlas.cpp:72	fclose	std::fclose(
app/src/main/cpp/ui/FontAtlas.cpp:76	makeTexture	u32 makeTexture(
app/src/main/cpp/ui/FontAtlas.cpp:79	onCreated	gldbg::onCreated(
app/src/main/cpp/ui/FontAtlas.cpp:92	kRangeSize	constexpr u32 kRangeSize(
app/src/main/cpp/ui/FontAtlas.cpp:107	onDestroyed	gldbg::onDestroyed(
app/src/main/cpp/ui/TextFit.h:87	ellipsizeMiddle	inline const char* ellipsizeMiddle(
app/src/main/cpp/ui/PlayWidgets.h:64	ScrollView	struct ScrollView
app/src/main/cpp/ui/PlayWidgets.h:99	ValueWidgetDrag	struct ValueWidgetDrag
app/src/main/cpp/ui/PlayWidgets.cpp:20	inRect	bool inRect(
app/src/main/cpp/ui/PlayWidgets.cpp:190	dragTo	scroll::dragTo(
app/src/main/cpp/ui/PlayWidgets.cpp:212	dragTo	scroll::dragTo(
app/src/main/cpp/ui/PlayWidgets.cpp:233	beginDrag	scroll::beginDrag(
app/src/main/cpp/ui/DialogRuntime.h:79	activeName	std::string activeName(
app/src/main/cpp/ui/DialogRuntime.h:84	refreshConds	void refreshConds(
app/src/main/cpp/ui/DialogRuntime.h:100	PanelLayout	struct PanelLayout
app/src/main/cpp/ui/DialogRuntime.h:109	inside	bool inside(
app/src/main/cpp/ui/DialogRuntime.h:112	insideA	bool insideA(
app/src/main/cpp/ui/DialogRuntime.h:116	insideB	bool insideB(
app/src/main/cpp/ui/DialogRuntime.cpp:28	dialogTicByName	const Tic* dialogTicByName(
app/src/main/cpp/ui/DialogRuntime.cpp:57	condShows	bool condShows(
app/src/main/cpp/ui/DialogRuntime.cpp:116	activeName	std::string activeName(
app/src/main/cpp/ui/DialogRuntime.cpp:124	refreshConds	void refreshConds(
app/src/main/cpp/ui/UiEditor.h:57	fullscreenOverlayOpen	bool fullscreenOverlayOpen(
app/src/main/cpp/ui/UiEditor.h:61	drawModalBackdrop	void drawModalBackdrop(
app/src/main/cpp/ui/UiEditor.h:66	ViewportTransform	struct ViewportTransform
app/src/main/cpp/ui/UiEditor.h:71	uiViewportTransform	inline ViewportTransform uiViewportTransform(
app/src/main/cpp/ui/UiEditor.h:82	uiViewportToDesignX	inline f32 uiViewportToDesignX(
app/src/main/cpp/ui/UiEditor.h:85	uiViewportToDesignY	inline f32 uiViewportToDesignY(
app/src/main/cpp/ui/UiEditor.h:145	uiElementHasAction	bool uiElementHasAction(
app/src/main/cpp/ui/UiEditor.h:148	uiElementHasTexture	bool uiElementHasTexture(
app/src/main/cpp/ui/UiEditor.h:150	uiElementHasAlign	bool uiElementHasAlign(
app/src/main/cpp/ui/UiEditor.h:157	uiInspectorRowCount	u32 uiInspectorRowCount(
app/src/main/cpp/ui/UiEditor.h:160	uiInspectorContentHeight	f32  uiInspectorContentHeight(
app/src/main/cpp/ui/UiEditor.h:172	uiInspectorContentHeightControl	f32  uiInspectorContentHeightControl(
app/src/main/cpp/ui/UiEditor.h:234	uiDeviceAspectValue	f32  uiDeviceAspectValue(
app/src/main/cpp/ui/UiEditor.h:240	UiCanvasChips	struct UiCanvasChips
app/src/main/cpp/ui/UiEditor.h:243	uiCanvasChipsRect	UiCanvasChips uiCanvasChipsRect(
app/src/main/cpp/ui/UiEditor.h:248	uiGizmoAngleAt	inline f32 uiGizmoAngleAt(
app/src/main/cpp/ui/UiEditor.h:309	countSubtree	u32 countSubtree(
app/src/main/cpp/ui/UiEditor.h:337	keyLabel	static const char* keyLabel(
app/src/main/cpp/ui/UiEditor.h:361	uiTextCharAllowed	bool uiTextCharAllowed(
app/src/main/cpp/ui/UiEditor.h:364	uiHexFormat	void uiHexFormat(
app/src/main/cpp/ui/UiEditor.h:365	uiHexParse	bool uiHexParse(
app/src/main/cpp/ui/UiEditor.h:374	BrowserCrumb	struct BrowserCrumb
app/src/main/cpp/ui/UiEditor.h:389	browserEmptyMessage	std::string browserEmptyMessage(
app/src/main/cpp/ui/UiEditor.cpp:37	deg2radLocal	constexpr float deg2radLocal(
app/src/main/cpp/ui/UiEditor.cpp:52	uiSliderRow	bool uiSliderRow(
app/src/main/cpp/ui/UiEditor.cpp:89	fullscreenOverlayOpen	bool fullscreenOverlayOpen(
app/src/main/cpp/ui/UiEditor.cpp:100	drawModalBackdrop	void drawModalBackdrop(
app/src/main/cpp/ui/UiEditor.cpp:117	uiDeviceAspectValue	f32 uiDeviceAspectValue(
app/src/main/cpp/ui/UiEditor.cpp:142	uiCanvasChipsRect	UiCanvasChips uiCanvasChipsRect(
app/src/main/cpp/ui/UiEditor.cpp:166	centerRect	safe::centerRect(
app/src/main/cpp/ui/UiEditor.cpp:221	drawEmptyState	bottom::drawEmptyState(
app/src/main/cpp/ui/UiEditor.cpp:244	drawEmptyState	bottom::drawEmptyState(
app/src/main/cpp/ui/UiEditor.cpp:255	kEmptyCanvas	static const UiCanvas kEmptyCanvas
app/src/main/cpp/ui/UiEditor.cpp:340	clipJ	const UiContext::ScopedClip clipJ(
app/src/main/cpp/ui/UiEditor.cpp:375	clipJ	const UiContext::ScopedClip clipJ(
app/src/main/cpp/ui/UiEditor.cpp:420	clipP	const UiContext::ScopedClip clipP(
app/src/main/cpp/ui/UiEditor.cpp:634	uiGizmoCornerRect	ui::uiGizmoCornerRect(
app/src/main/cpp/ui/UiEditor.cpp:811	uiElementHasAction	bool uiElementHasAction(
app/src/main/cpp/ui/UiEditor.cpp:816	uiElementHasTexture	bool uiElementHasTexture(
app/src/main/cpp/ui/UiEditor.cpp:823	uiElementHasAlign	bool uiElementHasAlign(
app/src/main/cpp/ui/UiEditor.cpp:830	uiElementHasPadding	inline bool uiElementHasPadding(
app/src/main/cpp/ui/UiEditor.cpp:831	uiElementIsContainer	return uiElementIsContainer(
app/src/main/cpp/ui/UiEditor.cpp:849	uiInspectorRowCount	u32 uiInspectorRowCount(
app/src/main/cpp/ui/UiEditor.cpp:958	uiInspectorContentHeight	f32 uiInspectorContentHeight(
app/src/main/cpp/ui/UiEditor.cpp:1086	uiInspectorContentHeightControl	f32 uiInspectorContentHeightControl(
app/src/main/cpp/ui/UiEditor.cpp:1256	drawIcon	icons::drawIcon(
app/src/main/cpp/ui/UiEditor.cpp:1382	drawVisSwitch	editor::drawVisSwitch(
app/src/main/cpp/ui/UiEditor.cpp:1454	drawIcon	icons::drawIcon(
app/src/main/cpp/ui/UiEditor.cpp:1467	drawVisSwitch	editor::drawVisSwitch(
app/src/main/cpp/ui/UiEditor.cpp:1597	drawIcon	icons::drawIcon(
app/src/main/cpp/ui/UiEditor.cpp:1792	reanchor	UiCanvas::reanchor(
app/src/main/cpp/ui/UiEditor.cpp:1811	reanchor	UiCanvas::reanchor(
app/src/main/cpp/ui/UiEditor.cpp:2095	uniqueNewTicName	std::string uniqueNewTicName(
app/src/main/cpp/ui/UiEditor.cpp:2118	seedPosFromSelection	void seedPosFromSelection(
app/src/main/cpp/ui/UiEditor.cpp:2137	cascadePosFromSiblings	static void cascadePosFromSiblings(
app/src/main/cpp/ui/UiEditor.cpp:2337	kItems	const int kItems
app/src/main/cpp/ui/UiEditor.cpp:2459	slotTable	std::vector<const Tic*> slotTable(
app/src/main/cpp/ui/UiEditor.cpp:2473	cloneTicInto	Handle cloneTicInto(
app/src/main/cpp/ui/UiEditor.cpp:2513	uniqueTicName	std::string uniqueTicName(
app/src/main/cpp/ui/UiEditor.cpp:2612	countSubtree	u32 countSubtree(
app/src/main/cpp/ui/UiEditor.cpp:2640	cloneBySlot	std::vector<Handle> cloneBySlot(
app/src/main/cpp/ui/UiEditor.cpp:2681	cloneTicInto	return cloneTicInto(
app/src/main/cpp/ui/UiEditor.cpp:2688	keyLabel	const char* KeyboardLayout::keyLabel(
app/src/main/cpp/ui/UiEditor.cpp:2765	uiTextCharAllowed	bool uiTextCharAllowed(
app/src/main/cpp/ui/UiEditor.cpp:2773	uiHexFormat	void uiHexFormat(
app/src/main/cpp/ui/UiEditor.cpp:2785	uiHexParse	bool uiHexParse(
app/src/main/cpp/ui/UiEditor.cpp:2871	keyLabel	KeyboardLayout::keyLabel(
app/src/main/cpp/ui/UiEditor.cpp:3227	toEuler	Quat::toEuler(
app/src/main/cpp/ui/UiEditor.cpp:3351	tolower	std::tolower(
app/src/main/cpp/ui/UiEditor.cpp:3352	tolower	std::tolower(
app/src/main/cpp/ui/UiEditor.cpp:3369	browserEmptyMessage	std::string browserEmptyMessage(
app/src/main/cpp/ui/UiEditor.cpp:3513	drawIcon	icons::drawIcon(
app/src/main/cpp/ui/UiEditor.cpp:3669	drawIcon	icons::drawIcon(
app/src/main/cpp/ui/UiEditor.cpp:3689	drawIcon	icons::drawIcon(
app/src/main/cpp/ui/EditorUi.h:73	VoniSystem	class VoniSystem
app/src/main/cpp/ui/EditorUi.h:94	AssetCatalog	struct AssetCatalog
app/src/main/cpp/ui/EditorUi.h:408	ScriptVarView	struct ScriptVarView
app/src/main/cpp/ui/EditorUi.h:430	hierCollapsedToggle	inline void hierCollapsedToggle(
app/src/main/cpp/ui/EditorUi.h:445	centerRect	UiRect centerRect(
app/src/main/cpp/ui/EditorUi.h:447	centerRect	UiRect centerRect(
app/src/main/cpp/ui/EditorUi.h:450	centerRect	UiRect centerRect(
app/src/main/cpp/ui/EditorUi.h:453	centerRect	UiRect centerRect(
app/src/main/cpp/ui/EditorUi.h:458	centerRect	UiRect centerRect(
app/src/main/cpp/ui/EditorUi.h:464	resolveEditorPanels	safe::PanelBudget resolveEditorPanels(
app/src/main/cpp/ui/EditorUi.h:487	TransformBudget	struct TransformBudget
app/src/main/cpp/ui/EditorUi.h:495	transformRowBudget	TransformBudget transformRowBudget(
app/src/main/cpp/ui/EditorUi.h:500	transformValueSpace	inline f32 transformValueSpace(
app/src/main/cpp/ui/EditorUi.h:519	HierChipSlot	struct HierChipSlot
app/src/main/cpp/ui/EditorUi.h:523	hierChipSlot	HierChipSlot hierChipSlot(
app/src/main/cpp/ui/EditorUi.h:546	formatNum	void formatNum(
app/src/main/cpp/ui/EditorUi.h:558	drawVisSwitch	void drawVisSwitch(
app/src/main/cpp/ui/EditorUi.h:569	inspectorCollapsed	inline bool inspectorCollapsed(
app/src/main/cpp/ui/EditorUi.h:582	dividerInput	void dividerInput(
app/src/main/cpp/ui/EditorUi.h:584	drawPanelDividers	void drawPanelDividers(
app/src/main/cpp/ui/EditorUi.h:592	hierIconFor	icons::Icon hierIconFor(
app/src/main/cpp/ui/EditorUi.h:668	viewportTapClearsSelection	bool viewportTapClearsSelection(
app/src/main/cpp/ui/EditorUi.h:679	pickerGuardBlocked	bool pickerGuardBlocked(
app/src/main/cpp/ui/EditorUi.h:686	revalidateSelection	Handle revalidateSelection(
app/src/main/cpp/ui/EditorUi.h:777	drawFileMenu	int drawFileMenu(
app/src/main/cpp/ui/EditorUi.h:782	drawHierMenu	int drawHierMenu(
app/src/main/cpp/ui/EditorUi.h:842	AssetPickOutcome	struct AssetPickOutcome
app/src/main/cpp/ui/EditorUi.h:901	drawSettingsMenu	int drawSettingsMenu(
app/src/main/cpp/ui/EditorUi.h:907	drawStorageDialog	int drawStorageDialog(
app/src/main/cpp/ui/EditorUi.h:920	drawScenesMenu	int drawScenesMenu(
app/src/main/cpp/ui/EditorUi.h:928	kScenesActBase	constexpr int kScenesActBase
app/src/main/cpp/ui/EditorUi.h:929	kSceneActRename	constexpr int kSceneActRename
app/src/main/cpp/ui/EditorUi.h:930	kSceneActDuplicate	constexpr int kSceneActDuplicate
app/src/main/cpp/ui/EditorUi.h:931	kSceneActDelete	constexpr int kSceneActDelete
app/src/main/cpp/ui/EditorUi.h:932	sceneActionPick	inline int sceneActionPick(
app/src/main/cpp/ui/EditorUi.h:940	sceneRenamePath	bool sceneRenamePath(
app/src/main/cpp/ui/EditorUi.h:947	sceneUniqueName	std::string sceneUniqueName(
app/src/main/cpp/ui/EditorUi.h:955	sceneDeleteAction	inline int sceneDeleteAction(
app/src/main/cpp/ui/EditorUi.h:964	sceneDisplayName	const char* sceneDisplayName(
app/src/main/cpp/ui/EditorUi.h:971	sceneRowIcon	icons::Icon sceneRowIcon(
app/src/main/cpp/ui/EditorUi.h:976	drawImportMenu	int drawImportMenu(
app/src/main/cpp/ui/EditorUi.h:982	drawLogViewer	void drawLogViewer(
app/src/main/cpp/components/DialogComp.h:67	hasOptions	bool hasOptions(
app/src/main/cpp/components/DialogComp.h:76	clampFields	void clampFields(
app/src/main/cpp/components/DialogComp.h:116	compName	static const char* compName(
app/src/main/cpp/components/DialogComp.h:128	resolveNext	inline i32 resolveNext(
app/src/main/java/vv/goni/editor/UiWorkspace.kt:193	clearStyle	fun clearStyle
app/src/main/java/vv/goni/editor/UiWorkspace.kt:430	PaletteRow	private fun PaletteRow
app/src/main/java/vv/goni/editor/UiWorkspace.kt:506	stageToLocal	fun stageToLocal
app/src/main/java/vv/goni/editor/UiWorkspace.kt:507	localToStage	fun localToStage
app/src/main/java/vv/goni/editor/UiWorkspace.kt:508	centroLocal	fun centroLocal
app/src/main/java/vv/goni/editor/UiWorkspace.kt:510	pegaRotacaoLocal	fun pegaRotacaoLocal
app/src/main/java/vv/goni/editor/EditorClient.kt:47	TicNode	data class TicNode
app/src/main/java/vv/goni/editor/EditorClient.kt:58	PresetInfo	data class PresetInfo
app/src/main/java/vv/goni/editor/EditorClient.kt:73	CompInfo	data class CompInfo
app/src/main/java/vv/goni/editor/EditorClient.kt:85	PropChoice	data class PropChoice
app/src/main/java/vv/goni/editor/EditorClient.kt:102	numbers	fun numbers
app/src/main/java/vv/goni/editor/EditorClient.kt:108	TicComponent	data class TicComponent
app/src/main/java/vv/goni/editor/EditorClient.kt:119	ScriptExport	data class ScriptExport
app/src/main/java/vv/goni/editor/EditorClient.kt:120	ScriptDiagnostic	data class ScriptDiagnostic
app/src/main/java/vv/goni/editor/EditorClient.kt:126	InspectorState	data class InspectorState
app/src/main/java/vv/goni/editor/EditorClient.kt:159	ViewportEcho	data class ViewportEcho
app/src/main/java/vv/goni/editor/EditorClient.kt:165	ViewportRender	data class ViewportRender
app/src/main/java/vv/goni/editor/EditorClient.kt:184	ViewportLayers	data class ViewportLayers
app/src/main/java/vv/goni/editor/EditorClient.kt:201	ScenesState	data class ScenesState
app/src/main/java/vv/goni/editor/EditorClient.kt:213	AutosaveAsk	data class AutosaveAsk
app/src/main/java/vv/goni/editor/EditorClient.kt:220	SculptState	data class SculptState
app/src/main/java/vv/goni/editor/EditorClient.kt:255	UiTreeState	data class UiTreeState
app/src/main/java/vv/goni/editor/EditorClient.kt:266	UiPreviewState	data class UiPreviewState
app/src/main/java/vv/goni/editor/EditorClient.kt:277	AudioClipInfo	data class AudioClipInfo
app/src/main/java/vv/goni/editor/EditorClient.kt:283	AudioMixerState	data class AudioMixerState
app/src/main/java/vv/goni/editor/EditorClient.kt:290	AudioPreviewState	data class AudioPreviewState
app/src/main/java/vv/goni/editor/EditorClient.kt:297	AudioTabState	data class AudioTabState
app/src/main/java/vv/goni/editor/EditorClient.kt:305	DialogFala	data class DialogFala
app/src/main/java/vv/goni/editor/EditorClient.kt:319	DialogNpcState	data class DialogNpcState
app/src/main/java/vv/goni/editor/EditorClient.kt:329	DialogsTabState	data class DialogsTabState
app/src/main/java/vv/goni/editor/EditorClient.kt:335	DialogFalaSelecionado	data class DialogFalaSelecionado
app/src/main/java/vv/goni/editor/EditorClient.kt:341	AuthoredLighting	data class AuthoredLighting
app/src/main/java/vv/goni/editor/EditorClient.kt:359	EngineStats	data class EngineStats
app/src/main/java/vv/goni/editor/EditorClient.kt:370	EnginePerf	data class EnginePerf
app/src/main/java/vv/goni/editor/EditorClient.kt:382	ImportState	data class ImportState
app/src/main/java/vv/goni/editor/EditorClient.kt:389	FsEntry	data class FsEntry
app/src/main/java/vv/goni/editor/EditorClient.kt:399	FsResult	data class FsResult
app/src/main/java/vv/goni/editor/EditorClient.kt:408	AttachResult	data class AttachResult
app/src/main/java/vv/goni/editor/EditorClient.kt:417	ConsoleLine	data class ConsoleLine
app/src/main/java/vv/goni/editor/EditorClient.kt:432	AssetsCatalog	data class AssetsCatalog
app/src/main/java/vv/goni/editor/EditorClient.kt:446	BootState	data class BootState
app/src/main/java/vv/goni/editor/EditorClient.kt:498	emptySnapshot	private fun emptySnapshot
app/src/main/java/vv/goni/editor/EditorClient.kt:515	nativeBridgePing	private fun nativeBridgePing
app/src/main/java/vv/goni/editor/EditorClient.kt:516	nativeBridgeSnapshot	private fun nativeBridgeSnapshot
app/src/main/java/vv/goni/editor/EditorClient.kt:517	nativeBridgeCommand	private fun nativeBridgeCommand
app/src/main/java/vv/goni/editor/EditorClient.kt:518	nativeBridgeBlob	private fun nativeBridgeBlob
app/src/main/java/vv/goni/editor/EditorClient.kt:527	bridgeProbe	fun bridgeProbe
app/src/main/java/vv/goni/editor/EditorClient.kt:592	ackConsoleErrors	fun ackConsoleErrors
app/src/main/java/vv/goni/editor/EditorClient.kt:698	commandJson	private fun commandJson
app/src/main/java/vv/goni/editor/EditorClient.kt:715	sendChecked	internal fun sendChecked
app/src/main/java/vv/goni/editor/EditorClient.kt:726	requestFs	internal suspend fun requestFs
app/src/main/java/vv/goni/editor/EditorClient.kt:728	failure	fun failure
app/src/main/java/vv/goni/editor/EditorClient.kt:739	listProject	internal suspend fun listProject
app/src/main/java/vv/goni/editor/EditorClient.kt:792	assignAsset	suspend fun assignAsset
app/src/main/java/vv/goni/editor/EditorClient.kt:806	importTerrainHeightmap	suspend fun importTerrainHeightmap
app/src/main/java/vv/goni/editor/EditorClient.kt:823	importEnvHdri	suspend fun importEnvHdri
app/src/main/java/vv/goni/editor/EditorClient.kt:831	attachComponent	suspend fun attachComponent
app/src/main/java/vv/goni/editor/EditorClient.kt:866	detachComponent	fun detachComponent
app/src/main/java/vv/goni/editor/EditorClient.kt:874	setSculpt	fun setSculpt
app/src/main/java/vv/goni/editor/EditorClient.kt:902	decodeLighting	private fun decodeLighting
app/src/main/java/vv/goni/editor/EditorClient.kt:1253	decodeHierarchy	private fun decodeHierarchy
app/src/main/java/vv/goni/editor/EditorClient.kt:1255	decodeNodes	fun decodeNodes
app/src/main/java/vv/goni/editor/EditorClient.kt:1279	decodeProperty	private fun decodeProperty
app/src/main/java/vv/goni/editor/EditorClient.kt:1309	decodeInspector	private fun decodeInspector
app/src/main/java/vv/goni/editor/EditorClient.kt:1350	decodeFsResults	private fun decodeFsResults
```

