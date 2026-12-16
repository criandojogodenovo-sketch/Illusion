#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
python3 scripts/overlay_diag_format_check.py
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
compiler="${KOTLINC:-kotlinc}"
if ! command -v "$compiler" >/dev/null; then
    curl -fsSL --retry 3 https://github.com/JetBrains/kotlin/releases/download/v2.0.21/kotlin-compiler-2.0.21.zip -o "$tmp/compiler.zip"
    unzip -q "$tmp/compiler.zip" -d "$tmp"
    compiler="$tmp/kotlinc/bin/kotlinc"
fi
"$compiler" app/src/main/java/vv/goni/editor/OverlayDiagnostics.kt \
    app/src/main/java/vv/goni/editor/EditorHeightBudget.kt \
    app/src/main/java/vv/goni/editor/ViewportTouchTracker.kt \
    app/src/main/java/vv/goni/editor/EditorListIdentity.kt \
    app/src/main/java/vv/goni/editor/ConsoleWire.kt \
    app/src/main/java/vv/goni/editor/ColorMath.kt \
    tests-java/overlay-diag/*.kt -include-runtime -d "$tmp/test.jar"
java -jar "$tmp/test.jar"
