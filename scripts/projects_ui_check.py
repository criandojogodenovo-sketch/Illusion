#!/usr/bin/env python3
"""0.9.0 — CHECK ESTRUTURAL da tela de projetos.

ILLUSION 1.0.0 (STAGE 1) — RECALIBRADO para o hub COMPOSE: a tela de
projetos foi reconstruída em Kotlin + Jetpack Compose (a Etapa 2 do
ROADMAP; a ProjectManagerActivity clássica de Views morreu). O CI não
tem instrumentação Android; aferimos a ESTRUTURA pelo fonte (a mesma
cultura do jni_parity.py — asserts determinísticos sobre o código que a
suíte host não consegue instanciar). O INTUITO de cada check segue o
MESMO da era Views (a recalibração legítima da casa — como a 0.12-C C-3):

  1. o cabeçalho de ações: Criar (fill) + Importar (contorno) + Definições
     + a pesquisa «pesquisar projetos» (o vocabulário de sempre);
  2. o ESTADO VAZIO com AÇÃO REAL (o botão «Criar projeto» DENTRO do
     vazio — a cláusula anti-superficialidade 0.12-C C-4);
  3. a GRELHA ADAPTÁVEL (GridCells.Adaptive — o AUTO_FIT de sempre);
  4. os ESTADOS do card: a pasta em falta (o estado F) com o rótulo
     honesto e o caminho de recuperação (reabrir por Importar);
  5. o menu de ações do cartão: Abrir/Renomear/Duplicar/Apagar (as 4 de
     sempre — o Duplicar copia o conteúdo pela VvProjects.copyTreeInto);
  6. APAGAR COM CONFIRMAÇÃO (AlertDialog danger) e SEM swipe-to-delete;
  7. a data pelo ProjectsFormat (o formatador PURO aferrado pela suíte
     JVM do CI — a fonte única continua Java/testável);
  8. o tema: os TOKENS do design system (nenhum hex inline no hub — o
     theme_hex_check aferra o IllusionTheme.kt);
  9. os DIÁLOGOS escuros (containerColor do tema — o ContextThemeWrapper
     de sempre, agora Material3);
 10. a MARCA: o OLHO da ILLUSION (o asset estático) + a tagline — o
     «G em chama» da era VV fica na história (o gone_logo PNG continua
     proibido em card — D7).
"""
import re
import sys
import pathlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
ACT = ROOT / "app/src/main/java/vv/goni/ProjectManagerActivity.kt"
VVP = ROOT / "app/src/main/java/vv/goni/VvProjects.java"


def strip_comments(src: str) -> str:
    src = re.sub(r"/\*.*?\*/", "", src, flags=re.S)
    src = re.sub(r"//[^\n]*", "", src)
    return src


def fail(msg):
    print(f"  FALHOU  {msg}")
    return 1


def main():
    bad = 0
    src = ACT.read_text(encoding="utf-8")
    vvp = strip_comments(VVP.read_text(encoding="utf-8"))
    code = strip_comments(src)

    # 1) o cabeçalho de ações + a pesquisa
    for frag, what in [
        ('Text("Criar projeto")', "o botão Criar (fill)"),
        ('Text("Importar")', "o botão Importar (contorno)"),
        ('Text("Definições")', "o botão Definições"),
        ('label = { Text("pesquisar projetos") }', "a pesquisa (o hint de sempre)"),
    ]:
        if frag not in code:
            bad += fail(f"cabeçalho: falta {what}")
    if bad == 0:
        print("OK  cabeçalho: Criar (fill) · Importar (contorno) · Definições · pesquisa")

    # 2) o vazio com AÇÃO REAL (0.12-C C-4)
    m = re.search(r"if \(entries\.isEmpty\(\)\)(.*?)} else if", src, re.S)
    if not m:
        bad += fail("o estado vazio dos projetos não existe")
    elif "Button(onClick = { createOpen = true })" not in m.group(1):
        bad += fail("empty_projetos: o vazio sem CTA real (a cláusula C-4)")
    else:
        print("OK  empty_projetos: o CTA «Criar projeto» DENTRO do vazio")

    # 3) a grelha adaptável (o AUTO_FIT de sempre em Compose)
    if "GridCells.Adaptive(" not in code:
        bad += fail("grelha adaptável ausente (GridCells.Adaptive)")
    else:
        print("OK  grelha ADAPTÁVEL (GridCells.Adaptive)")

    # 4) os estados do card (a pasta em falta — o estado F)
    for frag, what in [
        ("pasta em falta", "o rótulo honesto do em falta"),
        ("projectFolderExists", "a sonda de existência (o estado F)"),
        ("toque para recuperar", "o caminho de recuperação"),
    ]:
        if frag not in code:
            bad += fail(f"estados do card: falta {what}")
    if bad == 0:
        print("OK  card: o estado «pasta em falta» + a recuperação")

    # 5) as ações do cartão (as 4 de sempre — incl. o DUPLICAR REAL)
    for frag in ('Text("Renomear")', 'Text("Duplicar")', 'Text("Apagar"'):
        if frag not in code:
            bad += fail(f"menu do card: ação {frag} ausente")
    if "copyTreeInto" not in code:
        bad += fail("o Duplicar sem a cópia REAL (VvProjects.copyTreeInto)")
    if "copyTreeInto" not in vvp:
        bad += fail("VvProjects sem copyTreeInto (a cópia recursiva sumiu?)")
    if bad == 0:
        print("OK  ⋮: abrir/renomear/duplicar (cópia real)/apagar")

    # 6) apagar COM confirmação + SEM swipe
    if "confirmDelete" not in code:
        bad += fail("apagar sem o card de confirmação")
    if re.search(r"SwipeToDismiss|rememberSwipeToDismissBox", code):
        bad += fail("swipe-to-delete presente (PROIBIDO — spec F)")
    if bad == 0:
        print("OK  apagar: confirmação danger · SEM swipe-to-delete")

    # 7) a data pelo ProjectsFormat (a fonte única JVM-testável)
    if "ProjectsFormat" not in code:
        bad += fail("o hub não usa o ProjectsFormat (a fonte única da data/pasta)")
    else:
        print("OK  data/pasta pelo ProjectsFormat (a suíte JVM aferra)")

    # 8) o tema: os TOKENS do design system (zero hex inline no hub)
    if "IllusionTokens" not in code:
        bad += fail("o hub não referencia os tokens do design system")
    if re.search(r"0x[0-9A-Fa-f]{6,8}", code):
        bad += fail("hex inline no hub (as cores vivem no IllusionTheme.kt — R-030)")
    if bad == 0:
        print("OK  tema: os tokens do design system (zero hex inline)")

    # 9) os diálogos escuros (o Material3 do tema — o dark() de sempre)
    n_dialogs = len(re.findall(r"AlertDialog\(", code))
    n_dark = len(re.findall(r"containerColor = IllusionTokens\.elevated", code))
    if n_dialogs == 0:
        bad += fail("sem diálogos (a tela precisa: criar/renomear/apagar/definições)")
    elif n_dark != n_dialogs:
        bad += fail(f"diálogos sem o tema escuro ({n_dark}/{n_dialogs} com containerColor)")
    else:
        print(f"OK  os {n_dialogs} diálogos escuros (containerColor do tema)")

    # 10) a MARCA (REDESIGN UX/UI — recalibrado COM A MESMA INTENÇÃO:
    # o hub mostra O ASSET DA MARCA + a tagline; o asset é agora o
    # TRIÂNGULO ANIMADO em ecrã inteiro (o briefing: «preservar o
    # conceito triangular; NÃO utilizar um olho») — o
    # vv/goni/hub/TriangleBackground.kt, vectorial (zero PNGs por
    # frame); o eco estático (256) fica no VAZIO.
    # A INTENÇÃO do check segue: o hub mostra A MARCA da engine + a tagline)
    for frag, what in [
        ("TriangleBackground(", "a MARCA TRIANGULAR animada (a marca em ecrã inteiro)"),
        ('"A New Beginning."', "a tagline"),
        ("R.drawable.illusion_identity_256", "o eco estático da marca (o vazio)"),
        ("HubMotion", "o modo de movimento reduzido (a cláusula low-power)"),
    ]:
        if frag not in code:
            bad += fail(f"a marca: falta {what}")
    if "R.drawable.gone_logo" in code:
        bad += fail("card/header usa o PNG gone_logo — o ícone da app nunca "
                    "é conteúdo de card (D7)")
    if bad == 0:
        print("OK  a marca: o TRIÂNGULO animado + «A New Beginning.» + o modo reduzido")

    if bad:
        print(f"projects_ui_check: {bad} problema(s) — o hub Compose divergiu")
        sys.exit(1)
    print("projects_ui_check: OK — o hub Compose cumpre o contrato da tela")


if __name__ == "__main__":
    main()
