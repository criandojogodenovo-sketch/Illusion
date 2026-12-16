# AUDITORIA-UIJOGO-3-DESENHO — O DESENHO DE CADA TIPO DE ELEMENTO (v1.3.8)

Caminho comum (Play): `app/src/main/cpp/platform/main.cpp:2307` «void drawCanvasPlay(f32 w, f32 h) {» → `app/src/main/cpp/platform/main.cpp:2320` «ui::drawUiTree(g_ui, g_scene, w, h, g_ui.safeArea(),» → collectUiTree (espelho) → resolveCanvasLayout → drawElement. No ecrã de referência 1600×720 (densidade 2.0: dp(v)=2v — `app/src/main/cpp/ui/Theme.h:327` «inline f32  dp(f32 v) { return v * g_density; }»; textK=1.0 — `app/src/main/cpp/ui/Theme.h:346` «inline f32 textK() { return g_density / 2.0f; }») o factor de contexto k=1 no Play: `app/src/main/cpp/ui/UiRuntime.cpp:383` «const f32 k = uictx.textScale();». No PREVIEW do Canva k = 480/1600 = 0.3 (`app/src/main/cpp/ui/UiRuntime.cpp:1180` «const f32 k = (targetW > 0.0f && sw > targetW) ? targetW / sw : 1.0f;»).

Primitivos (UiContext): panel `app/src/main/cpp/ui/UiContext.h:148` «void panel(f32 x, f32 y, f32 w, f32 h, const f32 color[4]);»; panelRounded (escadaria 4 degraus/canto) `app/src/main/cpp/ui/UiContext.h:197` «ESCADARIA de quads (4 degraus»; frameRounded `app/src/main/cpp/ui/UiContext.h:228` «void frameRounded(f32 x, f32 y, f32 w, f32 h, f32 t, f32 radius,»; panelPill `app/src/main/cpp/ui/UiContext.h:232` «void panelPill(f32 x, f32 y, f32 w, f32 h, const f32 color[4]);»; labelStyled `app/src/main/cpp/ui/UiContext.h:235` «void labelStyled(f32 xBaseline, f32 yBaseline, const char* text,»; imageQuad `app/src/main/cpp/ui/UiContext.h:447` «bool imageQuad(f32 x, f32 y, f32 w, f32 h, const std::string& ref,».

Cores usadas pelo desenho (tokens de `app/src/main/cpp/ui/UiContext.h:48-61`): BG #0B0B0D α1 `:48` «constexpr f32 BG[4]»; PANEL #121215 α0.85 `:49` «constexpr f32 PANEL[4]»; LINE #26262C α1 `:53` «constexpr f32 LINE[4]»; TEXT #E8E6E3 α1 `:54` «constexpr f32 TEXT[4]»; ACCENT (brasa) #FF5A1F α1 `:55` «constexpr f32 ACCENT[4]»; ACCENT2 #E0440F `:60` «constexpr f32 ACCENT2[4]».

Os três helpers de estado em drawElement: drawShadow `app/src/main/cpp/ui/UiRuntime.cpp:393` «auto drawShadow = [&]() {»; drawFill `:403` «auto drawFill = [&](const f32 col[4]) {»; drawFrame `:410` «auto drawFrame = [&](f32 t, const f32 col[4]) {»; o estado Down mistura 25% de brasa `:425-428` «const f32 mix = down ? 0.25f : (hot ? 0.12f : 0.0f);» (do read do bloco 401-428).

## 3.1 PAINEL (Kind::Panel)

|ID| passo | função/argumentos em 1600×720 (k=1) | citação |
|---|---|---|---|
| 1 | sombra (se e.shadow>0) | panel ou panelRounded deslocado e.shadow px, cor RGBA {0,0,0,0.35} | `app/src/main/cpp/ui/UiRuntime.cpp:396` «const f32 sh[4] = {0.0f, 0.0f, 0.0f, 0.35f};» |
| 2 | fundo texturado (se e.image) | imageQuad(r, tint branco×alpha do elemento) | `app/src/main/cpp/ui/UiRuntime.cpp:480` «if (!e.image.empty() &&» |
| 3 | fundo sólido | drawFill(e.color) = panel(rect, e.color) | `app/src/main/cpp/ui/UiRuntime.cpp:485` «drawFill(e.color);» |
| 4 | moldura | drawFrame(1×k, LINE #26262C) = 1px | `app/src/main/cpp/ui/UiRuntime.cpp:479-487` «drawShadow();» |

## 3.2 LABEL (Kind::Label)

|ID| passo | função/argumentos em 1600×720 | citação |
|---|---|---|---|
| 1 | fundo OPCIONAL | só se e.color[3]>0.001: shadow+fill | `app/src/main/cpp/ui/UiRuntime.cpp:493-496` «drawShadow();» |
| 2 | texto | fText em x+inset×k (10px), baseline centrada por métricas, fitted a w−2×inset | `app/src/main/cpp/ui/UiRuntime.cpp:502` «fText(r.x + e.inset * k, baseline, e.text.c_str(),» |

O texto de default nasce «Texto» (doc 2 §2.6); a truncação usa ellipsize com «…» U+2026 — `app/src/main/cpp/ui/TextFit.h:29` «constexpr const char* kEllipsis = ".

## 3.3 BUTTON (Kind::Button)

|ID| passo | função/argumentos em 1600×720 | citação |
|---|---|---|---|
| 1 | sombra | como §3.1 passo 1 | `app/src/main/cpp/ui/UiRuntime.cpp:512` «drawShadow();» |
| 2 | fundo | texturado (image+tint) OU drawFill(stateFillInto(e.color)) — Down: cor×0.75 + brasa×0.25 | `app/src/main/cpp/ui/UiRuntime.cpp:516-518` «drawFill(stateFillInto(e.color));» |
| 3 | moldura | drawFrame(2×k, Down? brasa #FF5A1F : TEXT #E8E6E3) = 2px | `app/src/main/cpp/ui/UiRuntime.cpp:519` «drawFrame(2.0f * k, stateFrameColor);» |
| 4 | texto | fText inset 10px, centrado verticalmente, fitted | `app/src/main/cpp/ui/UiRuntime.cpp:520` «const TextMetrics tmE = fMetrics();» |

## 3.4 IMAGE (Kind::Image)

|ID| passo | função/argumentos | citação |
|---|---|---|---|
| 1 | sombra | igual a §3.1 passo 1 (quad α0.35 offset e.shadow) | `app/src/main/cpp/ui/UiRuntime.cpp:533` «drawShadow();» |
| 2 | textura | imageQuad(r, tint branco×e.color[3]) | `app/src/main/cpp/ui/UiRuntime.cpp:534-536` «uictx.imageQuad(r.x, r.y, r.w, r.h, e.image, texTint(e))» |
| 3 | fallback | fill e.color + frame 2×k LINE + rótulo «(sem imagem)» centrado ou a ref falhada | `app/src/main/cpp/ui/UiRuntime.cpp:537-551` «"(sem imagem)", text, r.w - 8.0f * k);» |

O uv do quad texturado é 0..1: «uv 0..1, cor = tint» — `app/src/main/cpp/ui/UiContext.h:444-447` «emite um quad TEXTURADO com a textura resolvida da ref (uv 0..1,».

## 3.5 MENU (Kind::Menu)

|ID| passo | função/argumentos | citação |
|---|---|---|---|
| 1 | sombra do bloco | igual a §3.1 passo 1 (quad α0.35) | `app/src/main/cpp/ui/UiRuntime.cpp:563` «drawShadow();» |
| 2 | linhas | n = menuLineCount (texto por '\n'); menuItemRect: rowH=(h−(n−1)×spacing)/n | `app/src/main/cpp/ui/UiRuntime.cpp:101` «const f32 gaps = static_cast<f32>(n - 1u)» |
| 3 | fundo das linhas | só se e.color[3]>0.001: panel(stateFillInto)+frame 1×k (Down: brasa) | `app/src/main/cpp/ui/UiRuntime.cpp:568-572` «uictx.panel(row.x, row.y, row.w, row.h,» |
| 4 | texto por linha | inset 10px; alinhamento start/center/end (tw = fontWidth×fontScale) | `app/src/main/cpp/ui/UiRuntime.cpp:575-585` «const f32 tw = uictx.fontWidth(label.c_str()) * e.fontScale;» |

## 3.6 CARD (Kind::Card)

|ID| passo | função/argumentos | citação |
|---|---|---|---|
| 1 | sombra+fill+frame | fill e.color; frame 2×k TEXT | `app/src/main/cpp/ui/UiRuntime.cpp:598-600` «drawFill(e.color);» |
| 2 | separador do título | panel(x, y+titleH, w, 1×k, LINE); titleH = métricas+12×k | `app/src/main/cpp/ui/UiRuntime.cpp:601-603` «uictx.panel(r.x, r.y + titleH, r.w, 1.0f * k, line);» |
| 3 | título | fText inset 10px centrado no título | `app/src/main/cpp/ui/UiRuntime.cpp:604-606` «fText(r.x + e.inset * k, baseline,» |

## 3.7 ARTICLE (Kind::Article)

|ID| passo | função/argumentos | citação |
|---|---|---|---|
| 1 | sombra+fill | igual a §3.1 passo 1 (quad α0.35) | `app/src/main/cpp/ui/UiRuntime.cpp:613-614` «drawFill(e.color);» |
| 2 | wrap greedy por palavras | rowH = bloco+4×k; maxW = w−2×inset; palavras ≤96 chars, linha ≤256 | `app/src/main/cpp/ui/UiRuntime.cpp:616` «const f32 rowH = tmE.block() + 4.0f * k;» |
| 3 | clip vertical | só enquanto cy+block ≤ r.y+r.h (o resto corta) | `app/src/main/cpp/ui/UiRuntime.cpp:623` «while (*p && cy + tmE.block() <= r.y + r.h) {» |

## 3.8 CONTAINERS VBox/HBox (Kind 7/8) e SCROLLVERT (Kind 10)

|ID| passo | função/argumentos | citação |
|---|---|---|---|
| 1 | fundo OPCIONAL | só se alpha>0.001: shadow+fill+frame 1×k LINE | `app/src/main/cpp/ui/UiRuntime.cpp:668-670` «drawShadow();» |
| 2 | filhos | desenhados pelo CHAMADOR com rects do resolver, clip ao rect do pai | `app/src/main/cpp/ui/UiRuntime.cpp:829` «const UiContext::ScopedClip clip(uictx, pr);» |
| 3 | thumb do ScrollVert | indicador LINE 3px à direita, altura ∝ rácio visível (só com overflow) | `app/src/main/cpp/ui/UiRuntime.cpp:862` «scroll::indicator(L[i].rect, contentH, e.scroll,» |

## 3.9 INPUTTEXT (Kind::InputText)

|ID| passo | função/argumentos | citação |
|---|---|---|---|
| 1 | sombra+fill+frame | frame 2×k LINE; nasce com raio 6 (kRadiusField) | `app/src/main/cpp/ui/UiRuntime.cpp:680-682` «drawFrame(2.0f * k, line);» |
| 2 | texto (valor) | fText se não vazio | `app/src/main/cpp/ui/UiRuntime.cpp:683-686` «if (!e.text.empty()) {» |
| 3 | anel de foco + caret | em Play: frame 2×k ACCENT + caret 2×block piscando 0.6s/1s | `app/src/main/cpp/ui/PlayWidgets.cpp:84` «uictx.frame(r.x, r.y, r.w, r.h, 2.0f, theme::ACCENT);» |

## 3.10 SLIDER (Kind::Slider)

|ID| passo | função/argumentos em 1600×720 (320×48 default) | citação |
|---|---|---|---|
| 1 | sombra+fill+frame | fill e.color; frame 1×k LINE | `app/src/main/cpp/ui/UiRuntime.cpp:713-715` «drawFill(e.color);» |
| 2 | trilho | trackH = h×0.25 = 12px centrado; percorrido: panel brasa; vazio: panel LINE; x+4px, largura w−8px | `app/src/main/cpp/ui/UiRuntime.cpp:722` «const f32 trackH = r.h * 0.25f;» |
| 3 | botão | quadrado h/2 = 24px (pill se radius>0) TEXT com moldura LINE, na posição frac | `app/src/main/cpp/ui/UiRuntime.cpp:731` «const f32 knobS = r.h * 0.5f;» |

## 3.11 TOGGLE (Kind::Toggle)

|ID| passo | função/argumentos em 1600×720 (96×48 default) | citação |
|---|---|---|---|
| 1 | corpo | pill (raio, radius>0) OU panel+frame 1×k LINE | `app/src/main/cpp/ui/UiRuntime.cpp:751-756` «uictx.panelPill(r.x, r.y, r.w, r.h, e.color);» |
| 2 | trilho de metades | metade ON brasa / OFF LINE: panel(x+2px, y+2px, halfW−2px, h−4px) | `app/src/main/cpp/ui/UiRuntime.cpp:757-760` «halfW - 2.0f * k, r.h - 4.0f * k,» |
| 3 | knob | quadrado h−8px = 40px (pill se radius), ON à direita/OFF à esquerda | `app/src/main/cpp/ui/UiRuntime.cpp:762` «const f32 knobS = r.h - 8.0f * k;» |

## 3.12 HEALTHBAR (Kind::HealthBar)

|ID| passo | função/argumentos em 1600×720 (280×36 default) | citação |
|---|---|---|---|
| 1 | sombra+fill+frame | fill e.color; frame 1×k LINE | `app/src/main/cpp/ui/UiRuntime.cpp:782-784` «drawFill(e.color);» |
| 2 | preenchimento | frac clampado 0..1; fillW=(w−4px)×frac; panel/panelRounded brasa em (x+2, y+2, fillW, h−4), raio/2 se radius | `app/src/main/cpp/ui/UiRuntime.cpp:787` «const f32 fillW = (r.w - 4.0f * k) * frac;» |

## 3.13 TEXTO E FONTES (o caminho completo)

1. O atlas assa UMA fonte de sistema a 28px — `app/src/main/cpp/ui/FontAtlas.h:117` «bool loadFromPaths(const char* const* paths, u32 count, f32 heightPx);» com o bake 1024×512 R8 — `app/src/main/cpp/ui/FontAtlas.cpp:123` «constexpr i32 kW = 1024;» e `:119` «constexpr i32 kH = 512;».
2. Gama de glifos: ASCII 32..126 + Latin-1 (0xA0..0xFF) + Latin Ext-A + U+2026 — `app/src/main/cpp/ui/FontAtlas.h:103` «static constexpr u32 kRanges[][2] = {».
3. Largura por UTF-8 (code point a code point) — `app/src/main/cpp/ui/FontAtlas.cpp:222-236` «f32 FontAtlas::widthOf(const char* text) const {».
4. Estilos por elemento: Normal (1 draw), Bold (duplo-draw do glifo embutido), Italic (cisalhamento dos vértices), Outline (4 draws deslocados no tom BG + centro) — `app/src/main/cpp/components/UiCanvas.h:79` «// normal | negrito (duplo-draw do glifo, embutido no atlas) | itálico».
5. O choke point de escala: fontWidth/fontHeight/textMetrics multiplicam por textScale_×textK() — `app/src/main/cpp/ui/UiContext.h:565` «return fnt() ? fnt()->widthOf(text) * textScale_ * theme::textK()».
6. Escolha de FAMÍLIA de fonte por elemento: NÃO EXISTE — pesquisa negativa (P6):

```
$ grep -rIn "fontFamily\|familiaFonte\|fontFamilyChoice" --include=*.cpp --include=*.h --include=*.kt app/src/main
(sem saída)
```

7. Fundo do texto: só o ALPHA da cor do elemento (Label «SÓ TEXTO por default» — `app/src/main/cpp/components/UiCanvas.cpp:43` «// 0.7.4 — Label: SÓ TEXTO por default (fundo TRANSPARENTE, alpha 0 — o fix»).

## 3.14 ORDEM DE CAMADAS E CLIPPING

1. Ordem de desenho = ordem do array/árvore (o último fica por cima): «a ordem de desenho é a ordem dos TICs/elementos» — `app/src/main/cpp/ui/UiRuntime.h:157` «elemento interativo (Button / item de Menu) sob o toque — o TOPO ganha».
2. Filhos desenham clipados ao rect do pai: `app/src/main/cpp/ui/UiRuntime.cpp:829` «const UiContext::ScopedClip clip(uictx, pr);».
3. Submissão em runs sequenciais (sólidos↔texturas intercalados; glifos sempre por último) — `app/src/main/cpp/ui/UiContext.h:450` «// 0.7.4 — SUBMISSÃO EM ORDEM (z correto sólidos↔texturas). Antes os» e `:443` «Glifos continuam por último (texto sempre legível — decisão do tema)».
4. Em Play a UI desenha POR CIMA da cena (pass UI sem depth): `app/src/main/cpp/components/UiCanvas.h:5` «POR CIMA da cena em modo Play».

## 3.15 O CAMINHO DO PREVIEW (Canva Compose)

1. O pedido: op "uiPreview" — `app/src/main/cpp/editor-bridge/EditorBridge.cpp:1398` «if (op == "uiPreview") {» com maxW default 480 (`:1403` «? static_cast<f32>(mw->number) : 480.0f;»).
2. O render: renderUiPreviewPng — palco do ecrã (ou janela de Play/aspecto), k=alvo/sw (480/1600=0.3), viewport (0,0,pw,ph): `app/src/main/cpp/platform/main.cpp:2369` «g_renderer.beginUiPass(static_cast<i32>(pw), static_cast<i32>(ph));».
3. A árvore: drawUiTreePreview (MESMO drawElement, rects×k, ScopedTextScale(k)) — `app/src/main/cpp/ui/UiRuntime.cpp:1170` «u32 drawUiTreePreview(UiContext& uictx, const Scene& scene, f32 sw, f32 sh,».
4. Os joysticks: drawTouchControlsAt(pv, tc, insets×k, aw, ah, k) — `app/src/main/cpp/platform/main.cpp:2398` «editor::drawTouchControlsAt(pv, tcs.at(i),».
5. Readback: glReadPixels + flip + PNG + base64 — `app/src/main/cpp/platform/main.cpp:2408` «glReadPixels(0, 0, static_cast<GLsizei>(pw), static_cast<GLsizei>(ph),» e `:2412` «thumb::encodePngRgba(rgba.data(), pw, ph);».
6. O snapshot publica {v, png} só quando a versão avança — `app/src/main/cpp/editor-bridge/EditorBridge.cpp:2918-2924` «put(pv, "png", jstr(S.uiPreviewB64));».
7. O Kotlin blita o bitmap no palco — `app/src/main/java/vv/goni/editor/UiWorkspace.kt:741` «drawImage(» com cache por versão `:246-256` «LaunchedEffect(snap.uiPreview) {».

DEFICITÊNCIA PROVADA (doc 6 §6.x): os rótulos «JUMP»/«ACAO2»/«OLHAR» do drawTouchControlsAt medem a fonte pelo CONTEXTO (pv) que, no preview, corre SEM o ScopedTextScale — os botões desenham-se a escala k=0.3 mas os rótulos ficam à escala 1.0 do atlas 28px → texto ~5× maior que o botão (o «ACA0ØMP» sobreposto do print E2). No editor C++ clássico e no Play NÃO acontece (o ScopedTextScale(t.scale) envolve a chamada — `app/src/main/cpp/ui/UiEditor.cpp:342` «const UiContext::ScopedTextScale scopedScale(ui, t.scale);»). NÃO VERIFICADO — decide-se com: render preview no C33 com um TouchControls e medição do rótulo vs botão.
