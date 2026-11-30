#!/usr/bin/env python3
"""Valida a biblioteca do editor no APK final, sem modificar o ficheiro."""

import argparse
import re
import subprocess
import tempfile
import zipfile
from pathlib import Path


LIB = "lib/arm64-v8a/libgoni_vv.so"
SONAME = "libgoni_vv.so"


def check(apk: Path, tools: Path) -> None:
    with zipfile.ZipFile(apk) as archive, tempfile.TemporaryDirectory() as tmp:
        entries = [entry for entry in archive.infolist() if entry.filename == LIB]
        if len(entries) != 1:
            raise ValueError(f"esperada uma entrada {LIB}, encontradas {len(entries)}")
        if entries[0].compress_type != zipfile.ZIP_STORED:
            raise ValueError(f"{LIB} tem de estar Stored, não comprimida")
        so = Path(archive.extract(entries[0], tmp))
        print(f"{LIB}: Stored ({entries[0].file_size} bytes)", flush=True)
        subprocess.run([str(tools / "zipalign"), "-c", "-P", "16", "-v", "4", str(apk)],
                       check=True)
        dynamic = subprocess.check_output(["readelf", "-d", str(so)], text=True)
        print("\n".join(line for line in dynamic.splitlines()
                        if "(SONAME)" in line or "(NEEDED)" in line))
        sonames = re.findall(r"\(SONAME\)[^\n]*\[([^\]]+)\]", dynamic)
        if sonames != [SONAME]:
            raise ValueError(f"SONAME esperado: {SONAME}; encontrado: {sonames}")

    manifest = subprocess.check_output(
        [str(tools / "aapt2"), "dump", "xmltree", str(apk), "--file", "AndroidManifest.xml"],
        text=True,
    )
    extraction = [line.strip() for line in manifest.splitlines()
                  if "android:extractNativeLibs(" in line]
    if len(extraction) != 1 or not extraction[0].endswith("=false"):
        raise ValueError(f"esperado extractNativeLibs=false; encontrado: {extraction}")
    print(extraction[0])


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build_tools", type=Path, help="Diretório Android SDK Build-Tools")
    parser.add_argument("apk", type=Path, help="APK final")
    args = parser.parse_args()
    try:
        check(args.apk, args.build_tools.resolve())
    except (ValueError, OSError, RuntimeError, zipfile.BadZipFile, subprocess.CalledProcessError) as error:
        parser.exit(1, f"::error::Gate APK nativo: {error}\n")


if __name__ == "__main__":
    main()
