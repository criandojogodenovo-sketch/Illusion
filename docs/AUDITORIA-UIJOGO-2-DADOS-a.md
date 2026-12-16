# AUDITORIA-UIJOGO-2-DADOS-a — O MODELO DE DADOS DA UI DO JOGO (v1.3.8)

Âmbito: TODOS os campos de `UiElement`, `Control`, os enums de tipo e o mapeamento entre eles, defaults de nascimento por tipo e os mortos. A parte «b» (AUDITORIA-UIJOGO-2-DADOS-b.md) cobre `TouchControls`, `UIRoot`, formato .goni/versões/migrações e os pontos de edição. HEAD auditado: e069cb84eb5074d0da41e4ecb31af5edf4ee8d6f (tag v1.3.8-C33).

## 2.1 OS DOIS MODELOS DE DADOS (e como coexistem)

A UI de jogo tem dois suportes de dados com OS MESMOS tipos de campo:

1. `UiCanvas` (0.7.0, legado): um componente com um vector de elementos por valor — `app/src/main/cpp/components/UiCanvas.h:241` «std::vector<UiElement> elements;» dentro de `app/src/main/cpp/components/UiCanvas.h:239` «class UiCanvas : public Component {». DEPRECATED: `app/src/main/cpp/components/UIRoot.h:21` «o UiCanvas fica DEPRECATED».
2. A ÁRVORE (0.12-B, produção): um TIC filho por elemento, cada um com um `Control` que CONTÉM um `UiElement` por valor — `app/src/main/cpp/components/Control.h:86` «UiElement elem;».

A criação nova usa SÓ a árvore: «a produção usa SÓ esta via» em `app/src/main/cpp/ui/UiEditor.cpp:2061` «A ÁRVORE DE UI». O caminho legado `uiAddElement` recusa kinds acima de 8: `app/src/main/cpp/ui/UiEditor.cpp:2012` «if (kind > 8) {».

## 2.2 O ENUM UiElement::Kind (o tipo do elemento) — completo

|ID| campo | valor | citação do código |
|---|---|---|---|
| 1 | Panel | 0 | `app/src/main/cpp/components/UiCanvas.h:36` «Panel  = 0,   // retângulo preenchido (fundo de HUD)» |
| 2 | Label | 1 | `app/src/main/cpp/components/UiCanvas.h:37` «Label  = 1,   // texto (uma linha, fitted) — FUNDO OPCIONAL (alpha)» |
| 3 | Button | 2 | `app/src/main/cpp/components/UiCanvas.h:38` «Button = 2,   // retângulo + texto + on-click declarativo» |
| 4 | Image | 3 | `app/src/main/cpp/components/UiCanvas.h:39` «Image  = 3,   // retângulo com textura do projeto (ref relativa)» |
| 5 | Menu | 4 | `app/src/main/cpp/components/UiCanvas.h:41` «Menu    = 4,  // lista vertical de botões (texto = linhas "label>alvo")» |
| 6 | Card | 5 | `app/src/main/cpp/components/UiCanvas.h:42` «Card    = 5,  // panel + borda + label (título no topo)» |
| 7 | Article | 6 | `app/src/main/cpp/components/UiCanvas.h:43` «Article = 6,  // texto multilinha com wrap pela largura» |
| 8 | VBox | 7 | `app/src/main/cpp/components/UiCanvas.h:45` «VBox = 7,     // coluna: filhos empilhados verticalmente» |
| 9 | HBox | 8 | `app/src/main/cpp/components/UiCanvas.h:46` «HBox = 8,     // linha: filhos lado a lado horizontalmente» |
| 10 | InputText | 9 | `app/src/main/cpp/components/UiCanvas.h:49` «InputText  = 9,   // campo de escrita (teclado in-app em Play)» |
| 11 | ScrollVert | 10 | `app/src/main/cpp/components/UiCanvas.h:50` «ScrollVert = 10,  // viewport de conteúdo longo (filhos + drag)» |
| 12 | Slider | 11 | `app/src/main/cpp/components/UiCanvas.h:55` «Slider    = 11,   // trilho + botão (vmin..vmax · value)» |
| 13 | Toggle | 12 | `app/src/main/cpp/components/UiCanvas.h:56` «Toggle    = 12,   // interruptor (value 0/1)» |
| 14 | HealthBar | 13 | `app/src/main/cpp/components/UiCanvas.h:57` «HealthBar = 13,   // barra de vida (value 0..1)» |

Nota de design: os ids ficam sempre NO FIM do enum para os .goni antigos abrirem — `app/src/main/cpp/components/UiCanvas.h:47` «kinds NO FIM — os ids».

Contagem cruzada (P5): 14 kinds no enum. Comando: `grep -c "= [0-9]*," app/src/main/cpp/components/UiCanvas.h` aplicado ao bloco 35-58 devolve 14 linhas com valor numérico (3 das quais são âncoras/ações, 14 são kinds no bloco Kind — contagem manual do bloco 36-57 confirma 14).

## 2.3 O ENUM Control::Kind (a árvore) + O MAPEAMENTO EXPLÍCITO

|ID| Control::Kind | id | UiElement::Kind espelhado | citação |
|---|---|---|---|---|
| 1 | Panel | 0 | Panel (0) | `app/src/main/cpp/components/Control.h:56` «Panel    = 0,» |
| 2 | Label | 1 | Label (1) | `app/src/main/cpp/components/Control.h:57` «Label    = 1,» |
| 3 | Button | 2 | Button (2) | `app/src/main/cpp/components/Control.h:58` «Button   = 2,» |
| 4 | Image | 3 | Image (3) | `app/src/main/cpp/components/Control.h:59` «Image    = 3,» |
| 5 | Menu | 4 | Menu (4) | `app/src/main/cpp/components/Control.h:60` «Menu     = 4,» |
| 6 | Card | 5 | Card (5) | `app/src/main/cpp/components/Control.h:61` «Card     = 5,» |
| 7 | Article | 6 | Article (6) | `app/src/main/cpp/components/Control.h:62` «Article  = 6,» |
| 8 | VBox | 7 | VBox (7) | `app/src/main/cpp/components/Control.h:63` «VBox     = 7,» |
| 9 | HBox | 8 | HBox (8) | `app/src/main/cpp/components/Control.h:64` «HBox     = 8,» |
| 10 | Joystick | 9 | elem.kind fica Panel; NÃO passa no drawElement | `app/src/main/cpp/components/Control.h:91` «joystick NUNCA passa no drawElement» |
| 11 | InputText | 10 | InputText (9) | `app/src/main/cpp/components/Control.h:68` «InputText  = 10,» com espelho `app/src/main/cpp/components/Control.h:130` «elem.kind = UiElement::Kind::InputText;» |
| 12 | ScrollVert | 11 | ScrollVert (10) | `app/src/main/cpp/components/Control.h:69` «ScrollVert = 11,» com espelho `app/src/main/cpp/components/Control.h:132` «elem.kind = UiElement::Kind::ScrollVert;» |
| 13 | Slider | 12 | Slider (11) | `app/src/main/cpp/components/Control.h:73` «Slider    = 12,» com espelho `app/src/main/cpp/components/Control.h:134` «elem.kind = UiElement::Kind::Slider;» |
| 14 | Toggle | 13 | Toggle (12) | `app/src/main/cpp/components/Control.h:74` «Toggle    = 13,   // interruptor on/off (value 0/1)» |
| 15 | HealthBar | 14 | HealthBar (13) | `app/src/main/cpp/components/Control.h:75` «HealthBar = 14,   // barra de vida (value 0..1)» |

O mapeamento é EXPLÍCITO no `setKind` — «um cast silencioso trocava-os» em `app/src/main/cpp/components/Control.h:127` «InputText/ScrollVert divergem — o mapeamento EXPLÍCITO» com o ramo em `app/src/main/cpp/components/Control.h:129` «if (k == Kind::InputText) {» e o cast directo dos 0..8 em `app/src/main/cpp/components/Control.h:140` «espelho p/ o draw».

## 2.4 CAMPOS DE UiElement — UM POR UM

Struct em `app/src/main/cpp/components/UiCanvas.h:96-160`; gerador .goni `appendUiElementJson` em `app/src/main/cpp/core/SceneSerializer.cpp:351`; leitor `fillUiElementJson` em `app/src/main/cpp/core/SceneSerializer.cpp:1243`; limites de edição da tabela kControl (34 props) em `app/src/main/cpp/editor-bridge/ComponentProps.cpp:1446`.

|ID| campo | tipo | default | chave .goni | consumo no desenho/input | estado |
|---|---|---|---|---|---|---|
| 1 | kind | u8 enum | Panel | "kind" | dispatch do drawElement | `app/src/main/cpp/components/UiCanvas.h:96` «Kind kind = Kind::Panel;» |
| 2 | anchorH | u8 | Left(0) | "ah" | `app/src/main/cpp/ui/UiRuntime.h:46` «case UiElement::AnchorH::Left:   x = ins.left + e.ox; break;» | vivo |
| 3 | anchorV | u8 | Top(0) | "av" | mesma fórmula vertical de elementRect | `app/src/main/cpp/components/UiCanvas.h:98` «AnchorV anchorV = AnchorV::Top;» |
| 4 | action | u8 | None(0) | "act" | `app/src/main/cpp/core/SceneSerializer.cpp:1312` «if (std::strcmp(act, "show") == 0)» (leitura) e `app/src/main/cpp/ui/UiRuntime.cpp:1321` «switch (e.action) {» | vivo |
| 5 | align | u8 | Start(0) | "align" | `app/src/main/cpp/ui/UiRuntime.cpp:261` «if (e.align == UiElement::Align::Center) {» | vivo |
| 6 | name | string | único Godot | "name" | identidade do TIC; alvo das ações | `app/src/main/cpp/components/UiCanvas.h:102` «std::string name;    // id do elemento (alvo de Show/Hide/Toggle)» |
| 7 | text | string | por tipo (§2.6) | "text" | fText de Label/Button/Menu/Card/Article/InputText | `app/src/main/cpp/components/UiCanvas.h:103` «std::string text;    // Label/Button/Card/Article/Menu ("linhas")» |
| 8 | image | string | "" | "image" | `app/src/main/cpp/ui/UiRuntime.cpp:480` «if (!e.image.empty() &&» | vivo |
| 9 | target | string | "" | "target" | findElementAnywhere das ações | `app/src/main/cpp/components/UiCanvas.h:106` «std::string target;  // alvo da ação: nome do elemento/preset/cena (Menu:» |
| 10 | param | string | "" | "param" | `app/src/main/cpp/components/UiCanvas.h:194` «e.param == "slide" ?» | `app/src/main/cpp/components/UiCanvas.h:108` «std::string param;   // 0.7.1: parâmetro da ação (TransitionScene:» |
| 11 | parent | string | "" | "parent" | resolver placeAt (filho de container) | `app/src/main/cpp/components/UiCanvas.h:110` «std::string parent;  // 0.7.4: nome do CONTAINER (VBox/HBox) que dispõe» |
| 12 | ox | f32 | 0 | "x" | elementRect + arrasto WYSIWYG | `app/src/main/cpp/components/UiCanvas.h:113` «f32 ox = 0.0f, oy = 0.0f;   // offset do ponto de âncora (px)» |
| 13 | oy | f32 | 0 | "y" | elementRect | `app/src/main/cpp/components/UiCanvas.h:113` «f32 ox = 0.0f, oy = 0.0f;   // offset do ponto de âncora (px)» |
| 14 | w | f32 | 200 | "w" | elementRect + gizmo de canto | `app/src/main/cpp/components/UiCanvas.h:114` «f32 w = 200.0f, h = 80.0f;  // tamanho (px)» |
| 15 | h | f32 | 80 | "h" | elementRect | `app/src/main/cpp/components/UiCanvas.h:114` «f32 w = 200.0f, h = 80.0f;  // tamanho (px)» |
| 16 | spacing | f32 | 0 | "spacing" | `app/src/main/cpp/ui/UiRuntime.cpp:101` «const f32 gaps = static_cast<f32>(n - 1u)» | vivo |
| 17 | pad | f32 | 8 | "pad" | resolver placeAt (2×pad + conteúdo) | `app/src/main/cpp/components/UiCanvas.h:117` «f32 pad = 8.0f;       // 0.7.4: VBox/HBox = resguardo interno (px)» |
| 18 | scroll | f32 | 0 | "scroll" | `app/src/main/cpp/ui/UiRuntime.cpp:252` «scrollParent ? e.scroll : 0.0f);» | vivo |
| 19 | color[4] | f32×4 | 0.1176…,1 (PANEL) | "color" | drawFill/estados | `app/src/main/cpp/components/UiCanvas.h:123` «f32 color[4] = {0.1176f, 0.1176f, 0.1176f, 1.0f};   // RGBA» |
| 20 | fontScale | f32 | 1 | "fscale" | `app/src/main/cpp/ui/UiRuntime.cpp:462` «uictx.labelStyled(x, baseY, buf, text, fs,» | vivo |
| 21 | textStyle | u8 | Normal(0) | "tstyle" | labelStyled (Normal/Bold/Italic/Outline) | `app/src/main/cpp/components/UiCanvas.h:128` «TextStyle textStyle = TextStyle::Normal;   // normal/negrito/itálico» |
| 22 | rot | f32 | 0 graus | "rot" | `app/src/main/cpp/ui/UiRuntime.cpp:443` «rotated ? e.rot : 0.0f);» | vivo |
| 23 | visible | bool | true | "visible" | guards de draw/hit-test | `app/src/main/cpp/components/UiCanvas.h:133` «bool visible = true;» |
| 24 | vmin | f32 | 0 | "vmin" | `app/src/main/cpp/ui/UiRuntime.cpp:716` «const f32 span = e.vmax - e.vmin;» | vivo |
| 25 | vmax | f32 | 1 | "vmax" | mesmo span do Slider | `app/src/main/cpp/components/UiCanvas.h:142` «f32 vmax = 1.0f;» |
| 26 | value | f32 | 0 | "valor" | frac de Slider/Toggle/HealthBar fill | `app/src/main/cpp/components/UiCanvas.h:143` «f32 value = 0.0f;» |
| 27 | radius | f32 | 0 | "raio" | `app/src/main/cpp/ui/UiRuntime.cpp:392` «const f32 rad = e.radius * k;» | vivo |
| 28 | shadow | f32 | 0 | "sombra" | `app/src/main/cpp/ui/UiRuntime.cpp:396` «const f32 sh[4] = {0.0f, 0.0f, 0.0f, 0.35f};» | vivo |
| 29 | inset | f32 | 10 | "inset" | `app/src/main/cpp/ui/UiRuntime.cpp:502` «fText(r.x + e.inset * k, baseline, e.text.c_str(),» | vivo |

Contagem cruzada (P5) das chaves escritas por elemento — 29. Comando e saída:

```
$ sed -n '351,445p' app/src/main/cpp/core/SceneSerializer.cpp | grep -c 'addMember("'
29
```

Onde se edita (todas pela bridge `setComponentProp`, tabela kControl em `app/src/main/cpp/editor-bridge/ComponentProps.cpp:1446`): x/y/w/h (sliders −4096..4096 / 1..4096), ah/av (escolha), stretch, ml/mt/mr/mb, rot (0..360), px/py (0..1), cor (RGBA 0..1), op (0..1), texto (string), letra (0.5..3, só com texto), estilo (4 escolhas), tex (asset), spacing (0..256, layout), pad (0..128, layout), align, visivel, acao (7 escolhas), alvo, param, scroll (0..100000, só ScrollVert), vmin/vmax/valor (±100000, só widgets de valor), raio (0..64), sombra (0..32), inset (0..64).

## 2.5 CAMPOS DA BASE Control (o que a árvore acrescenta ao UiElement)

Base 2D declarada em `app/src/main/cpp/components/Control.h:76-80`: «stretch/margens/pivô/rotação/visível/opacidade».

|ID| campo | tipo | default | chave .goni | consumo real | estado |
|---|---|---|---|---|---|---|
| 1 | stretch | bool | false | "stretch" | `app/src/main/cpp/ui/UiEditor.cpp:1770` «const UiRect rNow = ui::controlRect(» — só no desligar do toggle clássico | `app/src/main/cpp/components/Control.h:79` «bool stretch = false;    // âncora "esticar": preenche o pai − margens» | MORTO no draw da árvore |
| 2 | marginL | f32 | 0 | "ml" | `app/src/main/cpp/ui/UiEditor.cpp:1770` «const UiRect rNow = ui::controlRect(» | `app/src/main/cpp/components/Control.h:80` «f32  marginL = 0.0f, marginT = 0.0f;   // margens do esticar (design px)» | MORTO no draw da árvore |
| 3 | marginT | f32 | 0 | "mt" | o mesmo controlRect de UiEditor.cpp:1770 | `app/src/main/cpp/components/Control.h:80` «f32  marginL = 0.0f, marginT = 0.0f;   // margens do esticar (design px)» | MORTO no draw da árvore |
| 4 | marginR | f32 | 0 | "mr" | o mesmo controlRect de UiEditor.cpp:1770 | `app/src/main/cpp/components/Control.h:81` «f32  marginR = 0.0f, marginB = 0.0f;» | MORTO no draw da árvore |
| 5 | marginB | f32 | 0 | "mb" | o mesmo controlRect de UiEditor.cpp:1770 | `app/src/main/cpp/components/Control.h:81` «f32  marginR = 0.0f, marginB = 0.0f;» | MORTO no draw da árvore |
| 6 | pivotX | f32 | 0.5 | "px" | ver pesquisa negativa abaixo | `app/src/main/cpp/components/Control.h:82` «f32  pivotX = 0.5f, pivotY = 0.5f;     // pivô 0..1 (0.5/0.5 = centro)» | MORTO no desenho |
| 7 | pivotY | f32 | 0.5 | "py" | ver pesquisa negativa abaixo | `app/src/main/cpp/components/Control.h:82` «f32  pivotX = 0.5f, pivotY = 0.5f;     // pivô 0..1 (0.5/0.5 = centro)» | MORTO no desenho |
| 8 | opacity | f32 | 1 | "op" | ver pesquisa negativa abaixo | `app/src/main/cpp/components/Control.h:83` «f32  opacity = 1.0f;                   // 0..1 — multiplica o alfa no draw» | MORTO no desenho |
| 9 | elem | UiElement | por valor | (§2.4) | todo o draw/hit-test | `app/src/main/cpp/components/Control.h:86` «UiElement elem;» | vivo |
| 10 | kind_ | Kind | Panel | derivada de "kind" | setKind espelha (§2.3) | `app/src/main/cpp/components/Control.h:97` «kind_ = Kind::Panel;» | vivo |
| 11 | onInput | fn ptr | nullptr | NÃO serializa | `app/src/main/cpp/components/Control.h:176` «if (onInput && !onInput(buf, cap, onInputUser)) {» dentro de `app/src/main/cpp/components/Control.h:164` «inline bool Control::writeInputText(const char* s) {» | vivo |
| 12 | onInputUser | void* | nullptr | NÃO serializa | o hook de Control.h:176 | `app/src/main/cpp/components/Control.h:116` «onInputUser = nullptr;» | vivo |

PESQUISAS NEGATIVAS (P6) — os três «mortos no desenho». Comandos com saída vazia:

```
$ grep -rn "opacity" app/src/main/cpp/ui/UiRuntime.cpp app/src/main/cpp/ui/UiRuntime.h app/src/main/cpp/ui/UiContext.cpp
(sem saída)
$ grep -rn "pivotX\|pivotY" app/src/main/cpp/ui/UiRuntime.cpp app/src/main/cpp/ui/UiRuntime.h app/src/main/cpp/ui/UiContext.cpp
(sem saída)
$ grep -n "stretch" app/src/main/cpp/ui/UiRuntime.cpp
(sem saída)
```

Conclusão PROVADA: o desenho da árvore nunca lê `opacity`, `pivotX/Y` nem `stretch` — o espelho `collectUiTree` copia SÓ o `elem`: `app/src/main/cpp/ui/UiRuntime.cpp:1092` «m = ctl->elem;». O «op» publicado no uiTree é a VISIBILIDADE do TIC 0/1, NÃO a opacidade: `app/src/main/cpp/editor-bridge/EditorBridge.cpp:2846` «put(it, "op", jnum(t->visible ? 1.0 : 0.0));». Consequência prática: um elemento com opacidade 0.3 desenha-se TOTALMENTE opaco no Play e no preview.

## 2.6 DEFAULTS DE NASCIMENTO POR TIPO (fonte única partilhada)

Tamanhos (px de design) — função `defaultSize` em `app/src/main/cpp/components/UiCanvas.cpp:14`:

|ID| tipo | w×h | citação |
|---|---|---|---|
| 1 | Panel | 320×180 | `app/src/main/cpp/components/UiCanvas.cpp:16` «case UiElement::Kind::Panel:   w = 320.0f; h = 180.0f; break;» |
| 2 | Label | 240×44 | `app/src/main/cpp/components/UiCanvas.cpp:17` «case UiElement::Kind::Label:   w = 240.0f; h = 44.0f;  break;» |
| 3 | Button | 240×72 | `app/src/main/cpp/components/UiCanvas.cpp:18` «case UiElement::Kind::Button:  w = 240.0f; h = 72.0f;  break;» |
| 4 | Image | 256×256 | `app/src/main/cpp/components/UiCanvas.cpp:19` «case UiElement::Kind::Image:   w = 256.0f; h = 256.0f; break;» |
| 5 | Menu | 280×200 | `app/src/main/cpp/components/UiCanvas.cpp:20` «case UiElement::Kind::Menu:    w = 280.0f; h = 200.0f; break;» |
| 6 | Card | 300×160 | `app/src/main/cpp/components/UiCanvas.cpp:21` «case UiElement::Kind::Card:    w = 300.0f; h = 160.0f; break;» |
| 7 | Article | 360×200 | `app/src/main/cpp/components/UiCanvas.cpp:22` «case UiElement::Kind::Article: w = 360.0f; h = 200.0f; break;» |
| 8 | VBox | 280×200 | `app/src/main/cpp/components/UiCanvas.cpp:25` «case UiElement::Kind::VBox:    w = 280.0f; h = 200.0f; break;» |
| 9 | HBox | 360×96 | `app/src/main/cpp/components/UiCanvas.cpp:26` «case UiElement::Kind::HBox:    w = 360.0f; h = 96.0f;  break;» |
| 10 | InputText | 280×52 | `app/src/main/cpp/components/UiCanvas.cpp:30` «case UiElement::Kind::InputText:  w = 280.0f; h = 52.0f;  break;» |
| 11 | ScrollVert | 300×220 | `app/src/main/cpp/components/UiCanvas.cpp:31` «case UiElement::Kind::ScrollVert: w = 300.0f; h = 220.0f; break;» |
| 12 | Slider | 320×48 | `app/src/main/cpp/components/UiCanvas.cpp:35` «case UiElement::Kind::Slider:    w = 320.0f; h = 48.0f;  break;» |
| 13 | Toggle | 96×48 | `app/src/main/cpp/components/UiCanvas.cpp:36` «case UiElement::Kind::Toggle:    w = 96.0f;  h = 48.0f;  break;» |
| 14 | HealthBar | 280×36 | `app/src/main/cpp/components/UiCanvas.cpp:37` «case UiElement::Kind::HealthBar: w = 280.0f; h = 36.0f;  break;» |

Cor default por tipo — `defaultColor` em `app/src/main/cpp/components/UiCanvas.cpp:46`: containers/Panel/Card/Menu/Article/VBox/HBox/Slider/Toggle/HealthBar/ScrollVert/InputText nascem PANEL α1 (0.1176×3) — `app/src/main/cpp/components/UiCanvas.cpp:54` «out[0] = 0.1176f; out[1] = 0.1176f; out[2] = 0.1176f; out[3] = 1.0f;  // PANEL»; Label nasce TRANSPARENTE — `app/src/main/cpp/components/UiCanvas.cpp:72` «out[3] = 0.0f;» (RGB PANEL «para o caso de o utilizador LIGAR o fundo»); Button/Image nascem LINE α1 (0.1804×3).

Texto default — `elementDefaultText` em `app/src/main/cpp/components/UiCanvas.cpp:137`: Button→«Botão» `app/src/main/cpp/components/UiCanvas.cpp:139` «out = "Botão";   // texto default editável (teclado in-app)»; Label/Card→«Texto» `app/src/main/cpp/components/UiCanvas.cpp:141` «out = "Texto";»; Article→«Artigo com texto multilinha.» `app/src/main/cpp/components/UiCanvas.cpp:143`; Menu→«Jogar\nSair» `app/src/main/cpp/components/UiCanvas.cpp:145` «out = "Jogar\nSair";». (A string «Texto» vista nos prints E4/E5 nasce AQUI.)

Estilo default — `elementDefaultStyles` em `app/src/main/cpp/components/UiCanvas.cpp:121`: Button/Card nascem radius=8 (kRadiusCard), InputText radius=6, restantes 0; inset=10.

Posição de nascimento: centrado — `app/src/main/cpp/components/UiCanvas.cpp:90` «e.anchorH = UiElement::AnchorH::Center;» com ox=−w/2; na ÁRVORE o irmão novo desloca em cascata — `app/src/main/cpp/ui/UiEditor.cpp:2150` «e.ox += (n % 6u) * 48.0f;». Nome único: sufixo Godot — `app/src/main/cpp/components/UiCanvas.cpp:100` «"%s.%03u", base.c_str(), suffix».

## 2.7 OS RESTANTES ENUMS DE UiElement

|ID| enum | valores | citação |
|---|---|---|---|
| 1 | AnchorH/AnchorV | Left/Center/Right × Top/Middle/Bottom | `app/src/main/cpp/components/UiCanvas.h:60-62` «enum class AnchorV : u8 { Top = 0, Middle = 1, Bottom = 2 };» |
| 2 | Action | 7 valores 0..6 | `app/src/main/cpp/components/UiCanvas.h:67` «ShowPanel = 1,      // alvo = nome do elemento a mostrar» |
| 3 | Transition | Fade/Slide | `app/src/main/cpp/components/UiCanvas.h:76` «enum class Transition : u8 { Fade = 0, Slide = 1 };» |
| 4 | TextStyle | Normal/Bold/Italic/Outline | `app/src/main/cpp/components/UiCanvas.h:84` «enum class TextStyle : u8 { Normal = 0, Bold = 1, Italic = 2,» |
| 5 | State (NÃO serializa) | Normal/Hot/Down | `app/src/main/cpp/components/UiCanvas.h:90` «enum class State : u8 { Normal = 0, Hot = 1, Down = 2 };» |
| 6 | Align | Start/Center/End | `app/src/main/cpp/components/UiCanvas.h:94` «enum class Align : u8 { Start = 0, Center = 1, End = 2 };» |

Contagem cruzada (P5): `grep -c "enum class" app/src/main/cpp/components/UiCanvas.h` → 6.

A parte «b» cobre: `TouchControls` campo a campo, `UIRoot`, `HealthComp`/`DialogComp`, formato do ficheiro .goni, versões e migrações.
