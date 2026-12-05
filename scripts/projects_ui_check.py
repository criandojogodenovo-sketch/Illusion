#!/usr/bin/env python3
"""Contrato estrutural do Hub; não substitui screenshots ou testes em Android.

1.2.10 (FASE 3.2): o hub do mockup do dono — barra lateral
(Projetos/Instalar/Definições/Ajuda), pesquisa da lista, rodapé de versão;
o fundo animado SAI (EyeBackground proibido no HubPortal).
"""
import re
import sys
import pathlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
ACT = ROOT / "app/src/main/java/vv/goni/ProjectManagerActivity.kt"
PORTAL = ROOT / "app/src/main/java/vv/goni/hub/HubPortal.kt"
CHROME = ROOT / "app/src/main/java/vv/goni/hub/HubChrome.kt"
EYE = ROOT / "app/src/main/java/vv/goni/hub/EyeBackground.kt"
MANIFEST = ROOT / "app/src/main/AndroidManifest.xml"
VVP = ROOT / "app/src/main/java/vv/goni/VvProjects.java"


def strip_comments(src: str) -> str:
    src = re.sub(r"/\*.*?\*/", "", src, flags=re.S)
    src = re.sub(r"//[^\n]*", "", src)
    return src


def fail(msg):
    print(f"  FALHOU  {msg}")
    return 1


def main():
    activity, portal, chrome, eye, manifest, projects = [
        strip_comments(path.read_text(encoding="utf-8"))
        for path in (ACT, PORTAL, CHROME, EYE, MANIFEST, VVP)
    ]
    checks = [
        # ---- o contrato que JÁ existia (continua válido no hub novo) ----
        (all(f'"{label}"' in portal for label in ("Criar", "Importar", "Projetos", "Definições")), "páginas do hub"),
        ('"ILLUSION"' in portal and "letterSpacing" in portal and "softWrap = false" in portal, "marca numa linha"),
        (all(f'"{label}"' in activity for label in ("Novo projeto", "A partir de modelo", "Importar projeto", "Recentes", "Antigos", "Todos")), "ações e separadores"),
        ("StarterModel.EMPTY" in activity and "request.starter" in activity, "modelo chega ao fluxo de criação"),
        ("LazyColumn(" in activity and 'HubPill("Criar projeto", onClick = onCreate)' in activity, "lista rolável e ação no vazio"),
        ("Pasta em falta" in activity and "projectFolderExists" in activity, "estado de recuperação"),
        (all(f'Text("{label}"' in activity for label in ("Renomear", "Duplicar", "Apagar")) and "copyTreeInto" in projects and "confirmDelete" in activity, "ações e confirmação"),
        ("ProjectsFormat" in activity and "ProjectsFormat.relativeTime" in activity
         and not re.search(r"0x[0-9A-Fa-f]{6,8}", activity + portal + chrome), "formatador com tempo relativo e tokens"),
        ("runCatching" in portal and "hubAttempt" in activity and "CrashCaptureApplication" in manifest, "limites protegidos e capturador registado"),
        ("graphicsLayer" in eye and "reducedMotion" in eye and not re.search(r"Modifier\.blur\(|RenderEffect", portal + eye + chrome), "movimento reduzido e sem blur animado"),
        # ---- 1.2.10 (FASE 3.2): o contrato NOVO do hub do mockup do dono ----
        (all(f'"{label}"' in portal for label in ("Instalar", "Ajuda")), "itens novos da barra lateral (Instalar/Ajuda)"),
        ("IllusionDims.sideRailW" in portal and "IllusionDims.sideRailWCompact" in portal and "640.dp" in portal, "barra lateral com a regra de largura"),
        ("Pesquisar" in portal, "pesquisa da lista de projetos"),
        ("VERSION_NAME" in portal and "VERSION_CODE" in portal, "rodapé com a versão da app"),
        ("EyeBackground(" not in portal, "sem fundo animado no hub (o EyeBackground saiu do HubPortal)"),
    ]
    bad = sum(fail(label) for ok, label in checks if not ok)
    if bad:
        sys.exit(1)
    print("projects_ui_check: OK — contrato estrutural do Hub de entrada")


if __name__ == "__main__":
    main()
