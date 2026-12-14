#!/usr/bin/env python3
"""1.3.7 — GATE ESTRUTURAL do Canva que desenha com o código do jogo
(AUDITORIA-UI §4): o print do dono 1.3.4 «elementos da UI todos
rectângulos VAZIOS (sem texto/raio/borda/imagem), os novos EMPILHAM no
mesmo sítio, o painel de propriedades CORTADO».

O CI não tem ecrã nem Compose: esta prova afere a ESTRUTURA que garante o
comportamento (o molde dos gates check_135/check_136 — a verificação
VISUAL e o PIXEL no C33 são do dono, a lista §5 do RELATORIO-1.3.7.md).

Aferido (fonte = verdade):
  1. C1 — o CANVA desenha com o MESMO código do Play: a engine RENDERIZA
     (drawUiTreePreview — o drawElement) e devolve PNG base64 (bridge
     «uiPreview» → snapshot {v,png}); o Canva Compose BLITA o bitmap;
  2. C2 — o default que NÃO EMPILHA: a cascata de nascimento (48px por
     irmão; o seed sobe de 24 para 48) e o joystick deslocado;
  3. C3 — os ESTILOS REAIS: radius/shadow/inset NO UiElement (só != default
     serializa), o TextStyle Outline, o drawElement com panelRounded/
     frameRounded/panelPill, o inset PROP, o ESTADO Down (o armed do Play)
     e o nascimento COM RAIO (elementDefaultStyles);
  4. C4 — os GIZMOS: os 4 CANTOS de resize, o SNAP de 15° da rotação e a
     ANCORa publicada (ax/ay) com a cruz no Canva;
  5. C5 — o painel de propriedades ROLA com as 34 props do Control.
"""
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
KT = ROOT / 'app/src/main/java/vv/goni/editor'
CPP = ROOT / 'app/src/main/cpp'
erros = []


def exige(cond, msg):
    if not cond:
        erros.append(msg)


# 1 — C1: o PREVIEW do Canva (a engine desenha; o Kotlin blita)
main = (CPP / 'platform/main.cpp').read_text()
exige('const char* renderUiPreviewPng(f32 maxW)' in main,
      '1.3.7-C1: o render do preview (renderUiPreviewPng) não vive no main')
exige('bh.uiPreviewRender = ' in main,
      '1.3.7-C1: o hook uiPreviewRender não está instalado no host')
exige('ui::drawUiTreePreview(pv, g_scene, sw, sh, insets, alvo)' in main,
      '1.3.7-C1: o preview não desenha pela drawUiTreePreview (o MESMO '
      'código do Play)')
exige('drawTouchControlsAt(pv, tcs.at(i)' in main,
      '1.3.7-C1: os joysticks não entram no preview (a mesma cara do Play)')
exige('thumb::b64Encode(png.data(), png.size())' in main,
      '1.3.7-C1: o PNG do preview não viaja em base64')
bridge = (CPP / 'editor-bridge/EditorBridge.cpp').read_text()
exige('if (op == "uiPreview")' in bridge,
      '1.3.7-C1: o comando uiPreview não existe na bridge')
exige('put(root, "uiPreview", std::move(pv))' in bridge,
      '1.3.7-C1: o snapshot não publica o uiPreview {v, png}')
uruntime = (CPP / 'ui/UiRuntime.cpp').read_text()
exige('u32 drawUiTreePreview(' in uruntime,
      '1.3.7-C1: a drawUiTreePreview não existe no runtime')
workspace = (KT / 'UiWorkspace.kt').read_text()
exige('Base64.decode(p.png' in workspace and
      'BitmapFactory.decodeByteArray' in workspace,
      '1.3.7-C1: o Canva não descodifica o PNG do preview')
exige('preview.asImageBitmap()' in workspace,
      '1.3.7-C1: o Canva não BLITA o bitmap da engine (drawImage)')
exige('EditorClient.send("uiPreview")' in workspace,
      '1.3.7-C1: o Canva nunca pede o preview à engine')

# 2 — C2: o default que NÃO EMPILHA
ueditor = (CPP / 'ui/UiEditor.cpp').read_text()
exige('cascadePosFromSiblings' in ueditor,
      '1.3.7-C2: a cascata de nascimento não existe (o print «os novos '
      'EMPILHAM no mesmo sítio»)')
exige('e.ox = c->elem.ox + 48.0f;' in ueditor,
      '1.3.7-C2: o seed do irmão não subiu a 48px (o +24 era invisível)')
exige('tc->relX = std::clamp(' in ueditor,
      '1.3.7-C2: o 2.º joystick não nasce deslocado')

# 3 — C3: os ESTILOS REAIS (o drawElement é a FONTE ÚNICA do Play)
ucanvas = (CPP / 'components/UiCanvas.h').read_text()
exige('f32 radius = 0.0f;' in ucanvas and 'f32 shadow = 0.0f;' in ucanvas
      and 'f32 inset = 10.0f;' in ucanvas,
      '1.3.7-C3: os campos radius/shadow/inset não vivem no UiElement')
exige('Outline = 3' in ucanvas,
      '1.3.7-C3: o TextStyle não tem o valor Outline (o texto com contorno)')
exige('enum class State : u8' in ucanvas,
      '1.3.7-C3: o UiElement::State (as três caras) não existe')
exige('elementDefaultStyles' in ucanvas,
      '1.3.7-C3: os defaults de estilo por tipo não estão declarados')
ucanvascpp = (CPP / 'components/UiCanvas.cpp').read_text()
exige('radius = 8.0f;' in ucanvascpp and 'radius = 6.0f;' in ucanvascpp,
      '1.3.7-C3: o elemento novo não nasce com o raio do tema (8/6)')
exige('uictx.panelRounded(r.x, r.y, r.w, r.h, rad, col)' in uruntime,
      '1.3.7-C3: o drawElement não usa o panelRounded (o raio no JOGO — '
      'o print «a casa desenha QUADRADOS»)')
exige('uictx.frameRounded(r.x, r.y, r.w, r.h, t, rad, col)' in uruntime,
      '1.3.7-C3: a moldura do elemento não arredonda (frameRounded)')
exige('uictx.panelPill(knobX' in uruntime,
      '1.3.7-C3: o botão do slider/toggle não redonda (panelPill)')
exige('e.inset * k' in uruntime,
      '1.3.7-C3: o inset do texto não é PROP (o 10 GRAMADO de sempre)')
exige('ui::drawUiTree(g_ui, g_scene, w, h, g_ui.safeArea(),' in main,
      '1.3.7-C3: o Play não passa o armed à drawUiTree (o Down nunca acende)')
exige('down ? brasa : text' in uruntime,
      '1.3.7-C3: o ESTADO Down não acende a brasa no drawElement')
uicontext = (CPP / 'ui/UiContext.cpp').read_text()
exige('const bool outline = style == static_cast<u8>(3);' in uicontext,
      '1.3.7-C3: o CONTORNO do texto não vive no labelStyled')
serializer = (CPP / 'core/SceneSerializer.cpp').read_text()
exige('je.addMember("raio"' in serializer and
      'je.addMember("sombra"' in serializer and
      'je.addMember("inset"' in serializer,
      '1.3.7-C3: o .goni não grava os estilos (raio/sombra/inset)')
exige('e.radius = readF("raio", 0.0f);' in serializer,
      '1.3.7-C3: o .goni não lê o raio ao carregar')
cprops = (CPP / 'editor-bridge/ComponentProps.cpp').read_text()
exige('num("raio", "raio"' in cprops and 'num("sombra", "sombra"' in cprops
      and 'num("inset", "inset"' in cprops,
      '1.3.7-C3/C5: o Inspector não publica raio/sombra/inset')
exige('"contorno", "Contorno"' in cprops,
      '1.3.7-C3: o Inspector não oferece o estilo Contorno')
exige('kControl, 34' in cprops,
      '1.3.7-C5: a tabela do Control não cresceu a 34 props (o painel '
      'que ROLA)')
b64 = (CPP / 'render/ThumbPng.cpp').read_text()
exige('std::string b64Encode(const u8* data, size_t n)' in b64,
      '1.3.7-C1: o b64Encode não vive no ThumbPng (a viagem do PNG)')

# 4 — C4: os GIZMOS do Canva (4 cantos + snap 15° + âncora)
exige('kotlin.math.round(rot / 15f) * 15f' in workspace,
      '1.3.7-C4: a rotação do Canva não SNAPA aos 15° (o uiGizmoSnapRot '
      'do C++ existe e não era usado)')
exige('commitResize(it: UiTreeItem, dxLocal: Float, dyLocal: Float,\n'
      '                     corner: Int' in workspace,
      '1.3.7-C4: o resize do Canva não sabe o CANTO agarrado')
exige('it.anchorX.isFinite() && it.anchorY.isFinite()' in workspace,
      '1.3.7-C4: a cruz da âncora não desenha no Canva (ax/ay da engine)')
ebcpp = (CPP / 'editor-bridge/EditorBridge.cpp').read_text()
exige('put(it, "ax", jnum(ax));' in ebcpp and
      'put(it, "ay", jnum(ay));' in ebcpp,
      '1.3.7-C4: a bridge não publica o PONTO de âncora (ax/ay)')
clientkt = (KT / 'EditorClient.kt').read_text()
exige('val anchorX: Float' in clientkt,
      '1.3.7-C4: o UiTreeItem do Kotlin não lê a âncora publicada')

# 5 — C5: o painel de propriedades ROLA (o print «CORTADO»)
insp = (KT / 'InspectorPanel.kt').read_text()
exige('.verticalScroll(rememberScrollState())' in insp,
      '1.3.7-C5: o Inspector não ROLA (as 34 props cortam-se)')

if erros:
    for e in erros:
        print(f'  FALHOU: {e}')
    print(f'== GATE 1.3.7 VERMELHO ({len(erros)} falha(s)) — release BLOQUEADA ==')
    sys.exit(1)
print('== GATE 1.3.7 VERDE: o Canva com o código do jogo (o preview + os '
      'estilos + os gizmos + a cascata) ==')
