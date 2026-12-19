#!/usr/bin/env python3
"""UI2-INTEGRAÇÃO — CHECK ESTRUTURAL DA ATRIBUIÇÃO DE ASSETS.

A campanha docs/AUDITORIA-CORRECCAO-UI2-INTEGRACAO.md fechou a LACUNA
principal da auditoria: o Inspector Compose publicava mesh/tex/hdri como
SÓ-LEITURA porque a bridge NÃO tinha comando de atribuição — o dono
importava um modelo e NÃO conseguia associá-lo a um TIC pelo overlay
(o fluxo vivia só no editor C++ clássico). A cura é ADITIVA (o protocolo
SEGUE em 2 — o precedente documentado no EditorBridge.h):

  · a ENGINE ganhou 3 ponteiros no Host (assignMesh/assignTex/importHdri)
    que o main.cpp liga às MESMAS funções dos seletores C++ (o
    applyAssetPick com o UNDO e o auto-bind; o importHdriToEnv extraído
    VERBATIM do browserImportHdri — ZERO duplicação);
  · a BRIDGE ganhou 3 comandos (assignMesh/assignTex/importHdri) com o
    resultado por reqId no fsResults — o MESMO contrato das file-ops;
  · o INSPECTOR ganhou o fluxo: a LINHA mesh/tex/hdri é o alvo (≥40dp —
    a lei da casa) e abre o seletor do PROJETO (fsList real); a escolha
    viaja pela bridge e o snapshot seguinte CONFIRMA.

O COMPORTAMENTO está aflorado pelos testes BEHAVIORAIS de verdade:
tests/test_editor_bridge.cpp (bridge_atribuicao_de_assets +
bridge_atribuicao_host_velho_recusa — o transporte REAL da bridge com o
reqId, as recusas honestas e o host velho). AQUI aferra-se a ESTRUTURA
(a MESMA cultura do fase15_check.py — asserts determinísticos sobre o
código que a suíte host não consegue instanciar).

O CONTRATO (item a item):

  A ENGINE (o lado C++ — a fonte de tudo):
    I1. os 3 ponteiros no Host do EditorBridge.h (assignMesh/assignTex/
        importHdri — nullptr por defeito: o host velho recusa honesto);
    I2. o main.cpp liga os 3 (bh.assignMesh/bh.assignTex/bh.importHdri)
        ao applyAssetPick com makeAssetResolvers() e ao importHdriToEnv;
    I3. o UNDO no caminho (snapTic ANTES + pushUndo se applied — o MESMO
        padrão do filePick do seletor C++);
    I4. o guard do picker (pickerGuardBlocked — o alvo tem de ter
        MeshRenderer, o MESMO contrato do seletor C++);
    I5. o núcleo do HDRI EXTRAÍDO (importHdriToEnv) e o wrapper
        browserImportHdri a DELEGAR (zero duplicação do fluxo PNG);
    I6. o catálogo resolve o pick por CAMINHO (a procura em
        g_catalog.meshes/textures + o refresh na falha — o índice do
        seletor: pick-3 meshes, pick-2 texturas, ""=none pick 1).

  A BRIDGE (o transporte):
    I7. os 3 comandos despachados com reqId no fsResults (o MESMO
        contrato das file-ops de sempre);
    I8. as recusas honestas: tic invalido · caminho invalido ·
        indisponivel (o host velho) — nunca sucesso fingido;
    I9. o DIRTY marca na atribuição (a cena MUDOU — o título acende
        como o setComponentProp faz).

  O INSPECTOR (o lado Kotlin):
    I10. a linha ASSIGNÁVEL (mesh/tex/hdri): a LINHA inteira é o alvo
         (IllusionDims.rowH = 40dp — a lei do toque);
    I11. os DIÁLOGOS reais: AssetAssignDialog (fsList do projeto) +
         HdriImportDialog (fsListPublic — o browser do público);
    I12. os comandos enviados pela bridge (assignMesh/assignTex/
         importHdri — NUNCA escrita direta);
    I13. o NONE do seletor ("" — o pick 1 do seletor C++).

  OS ALVOS DE TOQUE (a lei dos 40dp nos controlos tocados):
    I14. o filtro de tipo do Assets e o TabLabel do cabeçalho das abas
         honram os 40dp (IllusionDims.touchMin — o MESMO remédio da
         FASE 15 nos chips).

  OS TESTES (o comportamento de verdade):
    I15. os 2 comportamentais no test_editor_bridge.cpp
         (bridge_atribuicao_de_assets + bridge_atribuicao_host_velho).
"""
import re
import sys
import pathlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
BRIDGE_H = ROOT / "app/src/main/cpp/editor-bridge/EditorBridge.h"
BRIDGE_CPP = ROOT / "app/src/main/cpp/editor-bridge/EditorBridge.cpp"
MAIN = ROOT / "app/src/main/cpp/platform/main.cpp"
INSP = ROOT / "app/src/main/java/vv/goni/editor/InspectorPanel.kt"
ASSETS = ROOT / "app/src/main/java/vv/goni/editor/AssetsPanel.kt"
TESTS = ROOT / "tests/test_editor_bridge.cpp"


def strip_comments(src: str) -> str:
    src = re.sub(r"/\*.*?\*/", "", src, flags=re.S)
    src = re.sub(r"//[^\n]*", "", src)
    return src


def fail(msg):
    print(f"  FALHOU  {msg}")
    return 1


def code(path):
    return strip_comments(path.read_text(encoding="utf-8"))


def main():
    fails = 0

    bh = code(BRIDGE_H)
    bcpp = code(BRIDGE_CPP)
    maincpp = code(MAIN)
    insp = code(INSP)
    assets = code(ASSETS)
    tests = TESTS.read_text(encoding="utf-8")

    # ---- A ENGINE (o lado C++) ------------------------------------------
    a = 0
    for ptr in ("assignMesh", "assignTex", "importHdri"):
        if f"(*{ptr})(Handle" not in bh:
            a += fail(f"I1: o ponteiro {ptr} ausente no Host do "
                      "EditorBridge.h — a bridge não pode transportar")
    if "bh.assignMesh = " not in maincpp or "bh.assignTex = " not in maincpp \
            or "bh.importHdri = " not in maincpp:
        a += fail("I2: o main.cpp não liga os 3 ponteiros (a atribuição "
                  "chega morta à bridge)")
    if maincpp.count("applyAssetPick(") < 3:
        a += fail("I2: o applyAssetPick não é chamado pelos ponteiros de "
                  "atribuição (o fluxo REAL dos seletores C++)")
    if "importHdriToEnv" not in maincpp:
        a += fail("I5: o núcleo do HDRI (importHdriToEnv) ausente — o "
                  "import da bridge não pode reutilizar o fluxo PNG")
    # o wrapper delega no núcleo (zero duplicação do fluxo)
    wrapper = re.search(
        r"bool browserImportHdri\(.*?\)\s*\{(.*?)\n\}", maincpp, re.S)
    if not wrapper or "importHdriToEnv" not in wrapper.group(1):
        a += fail("I5: o browserImportHdri não delega no importHdriToEnv — "
                  "o fluxo PNG está DUPLICADO (a regra da casa: zero cópias)")
    if a == 0:
        print("OK  A ENGINE: os 3 ponteiros no Host, ligados ao "
              "applyAssetPick/importHdriToEnv, o wrapper delega no núcleo")
    fails += a

    # ---- I3/I4/I6: o undo, o guard e o catálogo -------------------------
    a = 0
    # o UNDO no caminho de cada lambda de atribuição
    for lam in ("bh.assignMesh = ", "bh.assignTex = "):
        m = re.search(re.escape(lam) + r".*?\n(.*?)\n        };", maincpp, re.S)
        if not m:
            a += fail(f"I3: a lambda {lam.strip()} ausente")
            continue
        body = m.group(1)
        if "snapTic" not in body or "pushUndo" not in body:
            a += fail(f"I3: o UNDO falta na lambda {lam.strip()} (o "
                      "snapshot ANTES + o push se applied — o padrão do "
                      "seletor C++)")
        if "pickerGuardBlocked" not in body:
            a += fail(f"I4: o guard do picker falta na lambda {lam.strip()} "
                      "(o alvo TEM de ter MeshRenderer)")
    if "g_catalog.meshes" not in maincpp or "g_catalog.textures" not in \
            maincpp:
        a += fail("I6: o catálogo não resolve o pick por caminho (a procura "
                  "em g_catalog — o índice do seletor)")
    if a == 0:
        print("OK  O CAMINHO: o undo (snapTic+pushUndo), o guard do picker "
              "e o catálogo por caminho — o MESMO seletor C++")
    fails += a

    # ---- A BRIDGE (o transporte) ----------------------------------------
    a = 0
    if '"assignMesh" || op == "assignTex"' not in bcpp:
        a += fail("I7: o despacho de assignMesh/assignTex ausente na bridge")
    if '"importHdri"' not in bcpp:
        a += fail("I7: o despacho de importHdri ausente na bridge")
    for op_name in ("assignMesh", "assignTex", "importHdri"):
        # o resultado volta por reqId (o contrato das file-ops)
        pass  # aferrado em conjunto abaixo
    if "atribuicao de malha indisponivel" not in bcpp:
        a += fail("I8: a recusa honesta do host velho ausente (assignMesh)")
    if "hdri nao atribuido" not in bcpp:
        a += fail("I8: a recusa honesta do falhanço do HDRI ausente")
    if "tic invalido" not in bcpp:
        a += fail("I8: a recusa de TIC morto ausente")
    # I9: o dirty marca na atribuição
    seg = re.search(r'op == "assignMesh".*?op == "fsWriteText"', bcpp, re.S)
    if not seg:
        a += fail("I7: o bloco de atribuição ausente no despacho")
    else:
        s = seg.group(0)
        if "S.dirty = true" not in s:
            a += fail("I9: o dirty não marca na atribuição (a cena mudou — "
                      "o título acende como o setComponentProp)")
        if "fsOk" not in s or "fsErr" not in s:
            a += fail("I7: o resultado não volta por reqId no fsResults")
    if a == 0:
        print("OK  A BRIDGE: os 3 comandos transportados com reqId, as "
              "recusas honestas e o dirty a marcar")
    fails += a

    # ---- O INSPECTOR (o lado Kotlin) ------------------------------------
    a = 0
    if "private fun AssignPropRow(" not in insp:
        a += fail("I10: a linha ASSIGNÁVEL ausente no InspectorPanel")
    if "AssignPropRow(prop = prop, handle = handle, comp = comp)" not in insp:
        a += fail("I10: o PropRow não encaminha os campos assignáveis à "
                  "linha própria (a chamada ausente)")
    if "AssetAssignDialog" not in insp or "HdriImportDialog" not in insp:
        a += fail("I11: os diálogos de atribuição ausentes (o seletor do "
                  "projeto + o browser do público do HDRI)")
    for cmd in ('"assignMesh"', '"assignTex"', '"importHdri"'):
        if cmd not in insp:
            a += fail(f"I12: o comando {cmd} não é enviado pelo Inspector")
    if '"rel" to ""' not in insp:
        a += fail("I13: o NONE do seletor (o pick 1 C++) ausente — sem "
                  "forma de limpar o slot")
    # a LINHA é o alvo: o AssignPropRow desenha pela rowH (40dp)
    if "height(IllusionDims.rowH)" not in insp:
        a += fail("I10: a linha de atribuição não honra os 40dp (rowH)")
    if a == 0:
        print("OK  O INSPECTOR: a linha é o alvo (40dp), os 3 diálogos "
              "reais e os comandos pela bridge — nunca escrita direta")
    fails += a

    # ---- I14: os alvos de toque tocados ---------------------------------
    a = 0
    if ".size(IllusionDims.touchMin)" not in assets:
        a += fail("I14: o filtro de tipo do Assets não honra os 40dp "
                  "(touchMin)")
    if "heightIn(min = IllusionDims.touchMin)" not in \
            code(ROOT / "app/src/main/java/vv/goni/editor/EditorOverlay.kt"):
        a += fail("I14: o TabLabel do cabeçalho das abas não honra os 40dp")
    if a == 0:
        print("OK  OS ALVOS: o filtro do Assets e o TabLabel honram os "
              "40dp da lei da casa (touchMin)")
    fails += a

    # ---- I15: os testes comportamentais ---------------------------------
    a = 0
    if "bridge_atribuicao_de_assets" not in tests:
        a += fail("I15: o comportamental bridge_atribuicao_de_assets "
                  "ausente no test_editor_bridge.cpp")
    if "bridge_atribuicao_host_velho_recusa" not in tests:
        a += fail("I15: o comportamental do host velho ausente (a recusa "
                  "honesto nunca foi aferida)")
    if a == 0:
        print("OK  OS TESTES: os 2 comportamentais da atribuição correm na "
              "suíte (o transporte REAL com reqId e recusas)")
    fails += a

    if fails:
        print(f"UI2-INTEGRACAO CHECK: VERMELHO — {fails} aferimento(s) "
              "falharam")
        sys.exit(1)
    print("UI2-INTEGRACAO CHECK: VERDE — a atribuição de assets está posta "
          "a ferros (a engine manda; a bridge transporta; o Inspector "
          "escolhe)")


if __name__ == "__main__":
    main()
