#!/usr/bin/env python3
# scripts/reload_concurrency_check.py — CHECK ESTRUTURAL do fix REG-001/R-005.
#
# ILLUSION 1.0.0 (STAGE 1) — RECALIBRADO para o hub COMPOSE: a tela de
# projetos foi reconstruída em Kotlin + Jetpack Compose (a ProjectManager-
# Activity clássica de Views morreu com a Etapa 2 do ROADMAP). O CONTRATO
# continua o MESMO da era Views (o mecanismo do crash original não pode
# voltar), agora aferido sobre o fonte Kotlin:
#
#   1. o IO NUNCA corre na main thread: TODO VvProjects.load do hub vive
#      DENTRO de withContext(Dispatchers.IO) (LaunchedEffect/reload) — o
#      equivalente Compose do confinamento io.execute da era Views;
#   2. a publicação é o ESTADO Compose (o snapshot system é thread-safe —
#      o equivalente do main.post; as listas nunca são mutadas de fora);
#   3. o portão ReloadGate CONTINUA: o ficheiro existe intacto e é o mesmo
#      que a suíte JVM do CI aferra (o teste ReloadGateTest não mudou);
#   4. try/catch por leitura (corrompido = saltado, nunca crash);
#   5. o teto das miniaturas MANTIDO (LruCache 24 — Problema 3);
#   6. a memória do arranque logada (Debug.getMemoryInfo — Problema 3)
#      no Gestor E no editor (VvActivity).
import re
import sys
import pathlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
ACT = ROOT / "app/src/main/java/vv/goni/ProjectManagerActivity.kt"
VVA = ROOT / "app/src/main/java/vv/goni/VvActivity.java"
GATE = ROOT / "app/src/main/java/vv/goni/ReloadGate.java"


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
    vva = strip_comments(VVA.read_text(encoding="utf-8"))
    gate = strip_comments(GATE.read_text(encoding="utf-8"))
    code = strip_comments(src)

    if not GATE.is_file():
        print("  FALHOU  ReloadGate.java ausente (o portão do REG-001)")
        return 1

    # ---- 1) CONFINAMENTO: todo load despachado em Dispatchers.IO ---------
    # cada ocorrência de VvProjects.load tem de estar DENTRO de um bloco
    # despachado: withContext(Dispatchers.IO) { .. } ou ioScope.launch { .. }
    # (o scope da activity é Construtora em Dispatchers.IO — ver declaração)
    loads = [m.start() for m in re.finditer(r"VvProjects\.load\(", code)]
    if not loads:
        return fail("VvProjects.load não encontrado (a lista sumiu?)")

    def block_span(opener_re):
        """(ini, fim) do bloco {..} que segue cada casamento do opener."""
        spans = []
        for m in re.finditer(opener_re, code):
            j = code.find("{", m.end() - 1)
            if j < 0:
                continue
            depth = 0
            k = j
            while k < len(code):
                if code[k] == "{":
                    depth += 1
                elif code[k] == "}":
                    depth -= 1
                    if depth == 0:
                        spans.append((j, k))
                        break
                k += 1
        return spans

    dispatched_spans = block_span(r"withContext\(\s*kotlinx\.coroutines\.Dispatchers\.IO")
    # REPARAÇÃO CI: a forma CURTA withContext(Dispatchers.IO) é o MESMO
    # confinamento — o import kotlinx.coroutines.Dispatchers (aferido abaixo
    # nos imports do ficheiro) resolve ao MESMO dispatcher; a 1.2.2 calçou
    # um call-site na forma curta e o gate acusava R-005.2 num load que
    # JÁ estava no IO
    if re.search(r"^import kotlinx\.coroutines\.Dispatchers$", code, re.M):
        dispatched_spans += block_span(r"withContext\(\s*Dispatchers\.IO")
    dispatched_spans += block_span(r"ioScope\.launch")
    # REPARAÇÃO CI (ANIM-IMPORT): a 1.2.2 calçou os loads do hub no helper
    # launchHubIo(label) { .. } — o confinamento é O MESMO (o corpo do
    # helper é ioScope.launch, e o ioScope é CoroutineScope(Dispatchers.IO)
    # — aferido logo abaixo pelo ioScope = CoroutineScope(Dispatchers.IO));
    # o gate não conhecia o helper e acusava R-005.2 em TODOS os loads que
    # JÁ estavam confinados. O span do launchHubIo conta como despachado.
    dispatched_spans += block_span(r"launchHubIo\(")
    if "ioScope = kotlinx.coroutines.CoroutineScope(" not in code or \
       "Dispatchers.IO" not in code.split("ioScope = ")[1][:120]:
        bad = fail("R-005.2: o ioScope da activity não é Dispatchers.IO")
    # e o CORPO do helper tem de SER o ioScope.launch (confiança ZERO: o
    # span conta porque o helper despacha, e o despacho é aferido AQUI)
    if "ioScope.launch" not in code.split("private fun launchHubIo(")[1][:80]:
        bad = fail("R-005.2: o launchHubIo não despacha no ioScope "
                   "(o confinamento mentiria)")

    for pos in loads:
        if not any(a <= pos <= b for a, b in dispatched_spans):
            bad = fail("R-005.2: VvProjects.load FORA do Dispatchers.IO — "
                       "o IO na main thread é exatamente o mecanismo do "
                       "crash original (o confinamento é a lei)")

    # ---- 2) a publicação pelo ESTADO (nunca mutação externa) --------------
    # o Compose publica por assignment de `entries` (o snapshot é seguro);
    # listas mutáveis partilhadas entre threads são PROIBIDAS
    if "mutableStateOf<List<VvProjects.Entry>>(emptyList())" not in code and \
       "mutableStateOf(VvProjects.load" in code:
        bad = fail("R-005.3: a lista nasce no estado VAZIO (nunca load "
                   "síncrono na composição)")
    for forbidden in ("runBlocking", "Thread.sleep"):
        if forbidden in code:
            bad = fail(f"R-005.3: {forbidden} no hub (bloquear a UI nunca)")

    # ---- 3) o PORTÃO segue vivo (a suíte JVM aferra-o) --------------------
    if "running.compareAndSet(false, true)" not in gate:
        bad = fail("R-005.7: ReloadGate sem compareAndSet single-flight")
    if "queued.set(true)" not in gate:
        bad = fail("R-005.7: ReloadGate sem coalesce trailing (queued)")
    if "queued.compareAndSet(true, false)" not in gate:
        bad = fail("R-005.7: ReloadGate sem despacho do trailing (finished)")
    if "abandon" not in gate or "safeRun" not in gate:
        bad = fail("R-005.7: ReloadGate sem abertura de emergência "
                   "(abandon/safeRun)")
    gate_raw = GATE.read_text(encoding="utf-8")
    for linha in re.findall(r"^\s*import\s+(.+)$", gate_raw, re.M):
        if not linha.startswith("java.util.concurrent"):
            bad = fail(f"R-005.7: import não-puro no ReloadGate: {linha}")

    # ---- 4) try/catch por leitura (corrompido nunca crasha) ---------------
    if "catch (_: Throwable)" not in code and "catch (Throwable" not in code:
        bad = fail("R-005.4: as leituras sem try/catch (corrompido = salta)")

    # ---- 5) o teto das miniaturas mantido ----------------------------------
    if "LruCache<String, android.graphics.Bitmap>(24)" not in code:
        bad = fail("P3.2: o teto do THUMBS (LruCache 24) foi removido")

    # ---- 6) a memória do arranque logada -----------------------------------
    if "logStartupMemory" not in code or "Debug.getMemoryInfo" not in code:
        bad = fail("P3.3: o Gestor não loga a memória do arranque")
    if "Debug.getMemoryInfo" not in vva:
        bad = fail("P3.3: o editor (VvActivity) não loga a memória do arranque")

    if bad == 0:
        print("reload_concurrency_check: OK — o contrato R-005 está intacto "
              "no hub Compose (IO despachado + estado Compose + portão "
              "ReloadGate vivo + try/catch + teto 24 + memória)")
    else:
        print("reload_concurrency_check: VERMELHO — o contrato R-005 foi "
              "enfraquecido (ver acima)")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
