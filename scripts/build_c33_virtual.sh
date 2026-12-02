#!/bin/sh
# scripts/build_c33_virtual.sh — a build LOCAL do alvo c33_virtual (o MESMO
# que o CI compila com cmake): todos os GONI_CORE_SRCS + c33_virtual.cpp com
# os stubs de GLES3/EGL/android/jni do hospedeiro. 1.2.4.4: nasceu para
# CORRER o stress de 200 aqui na caixa (a curva prova-se no commit, não na
# promessa) — o g++ local substitui o cmake ausente com a MESMA lista de
# fontes do tests/CMakeLists.txt.
set -e
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="$ROOT/build-c33"
mkdir -p "$BUILD"

# o define da fixture da fonte (o cmake passa -DFONT_FIXTURE="..." com aspas;
# aqui as aspas vivem NUM HEADER incluído — imune ao eval da fila de comandos)
printf '#define FONT_FIXTURE "%s/tests/fixtures/fonts/LiberationSans-Regular.ttf"\n' \
  "$ROOT" > "$BUILD/font_fixture.h"
printf '#define FIXTURE_DIR "%s/tests/fixtures"\n' "$ROOT" >> "$BUILD/font_fixture.h"

INC="-I $ROOT/tests/stub -I $ROOT/app/src/main/cpp \
 -I $ROOT/app/src/main/cpp/vendor -I $ROOT/app/src/main/cpp/vendor/etcpak \
 -I $ROOT/app/src/main/cpp/vendor/astc-encoder \
 -include $BUILD/font_fixture.h"

# as fontes do alvo: o bloco GONI_CORE_SRCS do tests/CMakeLists.txt (os
# ${CORE_DIR}/x.cpp listados entre 'set(GONI_CORE_SRCS' e o ')' INDENTADO)
# + c33_virtual.cpp — os .cpp relativos a app/src/main/cpp saem limpos
cd "$ROOT"
awk '/^set\(GONI_CORE_SRCS/,/^[[:space:]]*\)[[:space:]]*$/' tests/CMakeLists.txt \
  | grep -E '^[[:space:]]*[$][{]CORE_DIR[}]/[A-Za-z0-9_/.-]+\.cpp([[:space:]]+#.*)?$' \
  | sed 's/^[[:space:]]*//;s/[$][{]CORE_DIR[}]\///;s/[[:space:]]*#.*$//;s/[[:space:]]*$//' \
  > "$BUILD/srcs.txt"
echo "tests/c33_virtual.cpp" >> "$BUILD/srcs.txt"
N=$(wc -l < "$BUILD/srcs.txt")

cd "$ROOT/app/src/main/cpp"
: > "$BUILD/cmds.txt"
while IFS= read -r s; do
  case "$s" in
    tests/*) src="$ROOT/$s" ;;
    *) src="$ROOT/app/src/main/cpp/$s" ;;
  esac
  printf "g++ -std=c++17 -O1 -fPIC -c %s -w '%s' -o '%s/%s.o'\n" \
    "$INC" "$src" "$BUILD" "$(echo "$s" | tr '/' '_')" >> "$BUILD/cmds.txt"
done < "$BUILD/srcs.txt"
xargs -a "$BUILD/cmds.txt" -d '\n' -P 8 -I CMD sh -c 'eval "CMD"'
g++ -std=c++17 -o "$BUILD/c33_virtual" "$BUILD"/*.o -lpthread -lz
echo "C33 VIRTUAL BUILD OK ($N TUs) → $BUILD/c33_virtual"
