#!/bin/sh
# scripts/mutations_m79.sh — as PROVAS DE MUTAÇÃO do R-079 (1.2.4.4): o
# stress do c33_virtual é o gate — as mutações provam que ele APANHA.
# M-79A: o guard do WorldEnvironment FORA (a 1.2.4.2 simulada) → o stress
#        tem de ficar VERMELHO no «o 2.º WorldEnvironment é RECUSADO».
# M-79B: uma FUGA de memória simulada no enqueue (256KB por comando) → o
#        gate «a memória NÃO cresce sem parar» tem de disparar.
# A árvore NUNCA se toca com git (há trabalho não commitado): cópia →
# patch → build → run (de /tmp/mut, para o stress-curve.csv bom ficar) →
# copia de volta. O veredicto sai em /tmp/mut/m79-veredicto.txt.
set -x
ROOT=/home/z/my-project/Illusion
MUT=/tmp/mut
rm -rf "$MUT" && mkdir -p "$MUT/a" "$MUT/b"

# ---- M-79A: o guard fora -------------------------------------------------
cp "$ROOT/app/src/main/cpp/platform/main.cpp" "$MUT/main.cpp.bak"
python3 - "$ROOT" <<'EOF'
import sys
root = sys.argv[1]
p = root + '/app/src/main/cpp/platform/main.cpp'
src = open(p, encoding='utf-8').read()
guard = '''    if (kind == PresetKind::WorldEnvironment &&
        g_scene.components().environments().size() > 0) {
        elog::error("createTic: WorldEnvironment recusado — já existe um na "
                    "cena (o 1.º ativo manda); remova-o primeiro");
        return Handle::invalid();
    }
'''
assert guard in src, 'o guard não está no formato esperado'
open(p, 'w', encoding='utf-8').write(src.replace(guard, ''))
EOF
sh "$ROOT/scripts/build_c33_virtual.sh" > "$MUT/a/build.log" 2>&1
cd "$MUT/a" && "$ROOT/build-c33/c33_virtual" > run.txt 2>&1
cp "$MUT/main.cpp.bak" "$ROOT/app/src/main/cpp/platform/main.cpp"
grep -E 'o 2.º WorldEnvironment|HARNESS' "$MUT/a/run.txt" | head -3 > "$MUT/m79a.txt"

# ---- M-79B: a fuga simulada ---------------------------------------------
cp "$ROOT/app/src/main/cpp/editor-bridge/EditorBridge.cpp" "$MUT/bridge.cpp.bak"
python3 - "$ROOT" <<'EOF'
import sys
root = sys.argv[1]
p = root + '/app/src/main/cpp/editor-bridge/EditorBridge.cpp'
src = open(p, encoding='utf-8').read()
old = '    g.queue.emplace_back(json, len);'
assert old in src
# a fuga: 256KB retidos POR comando (nunca libertados — a memória só sobe)
leak = old + '''
    { static std::string leakRs; leakRs.append(262144, 'x'); }
'''
open(p, 'w', encoding='utf-8').write(src.replace(old, leak, 1))
EOF
sh "$ROOT/scripts/build_c33_virtual.sh" > "$MUT/b/build.log" 2>&1
cd "$MUT/b" && "$ROOT/build-c33/c33_virtual" > run.txt 2>&1
cp "$MUT/bridge.cpp.bak" "$ROOT/app/src/main/cpp/editor-bridge/EditorBridge.cpp"
grep -E 'a memória NÃO cresce|HARNESS' "$MUT/b/run.txt" | head -3 > "$MUT/m79b.txt"

cat "$MUT/m79a.txt" "$MUT/m79b.txt" > "$MUT/m79-veredicto.txt"
echo "MUTAÇÕES CONCLUÍDAS"
