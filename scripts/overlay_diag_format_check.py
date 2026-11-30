#!/usr/bin/env python3
"""OverlayDiag must use typed interpolation, never a positional formatter."""
import re
import sys
from pathlib import Path

source = Path("app/src/main/java/vv/goni/editor/OverlayDiagnostics.kt")
pattern = re.compile(r"\b(?:format\s*\(|Formatter\b)")
bad = [(i, line) for i, line in enumerate(source.read_text().splitlines(), 1)
       if pattern.search(line)]
for line_no, line in bad:
    print(f"::error file={source},line={line_no}::Use interpolação, não formatadores posicionais: {line.strip()}")
if not bad:
    print("OverlayDiag: sem formatadores posicionais (%d/Float inclusive)")
sys.exit(bool(bad))
