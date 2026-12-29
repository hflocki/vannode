#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
# GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
# See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).
"""Picture of the pocket-node screen, drawn on the PC by the real drawing code with sample data.

Cuts the state and the drawing functions out of firmware/pocket/pocket/pocket.ino, builds them
with M5GFX (pocket_sim.cpp) and puts two pages next to each other:
docs/bilder/geraete/pocket-panel.png (card on the website, README of the node).

Usage (Linux with g++, in a venv with Pillow):
    python3 tools/panel/pocket.py --m5gfx <clone of m5stack/M5GFX> --core <folder of the ESP32 core>
"""
import argparse
import shutil
import subprocess
import tempfile
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent
INO = ROOT / "firmware" / "pocket" / "pocket" / "pocket.ino"
OUT = ROOT / "docs" / "bilder" / "geraete" / "pocket-panel.png"
PAGES = ("water", "level")
GAP = (47, 58, 69)


def between(text, start, end):
    i = text.index(start)
    return text[i:text.index(end, i)]


def cut():
    """State, small helpers and pages; without credentials, setup page and update screen."""
    t = INO.read_text(encoding="utf-8")
    return "\n".join([
        '#include "config.h"',
        '#include "logo_img.h"',
        between(t, "// Mobile signal of the router for the header", "// Login for the update page"),
        between(t, "WiFiClient espClient;", "// ---------- Topics"),
        "uint8_t cfgPages = 0xFF;",
        between(t, "enum PageBit", "uint8_t cfgPages"),
        between(t, "const unsigned long UPDATE_AWAKE_MS", "// Safety wake-up"),
        between(t, "// ---------- State ----------", "void putIfChanged("),
        between(t, "bool pageVisible(int i)", "// ---------- Battery page"
                if "// ---------- Battery page" in t else "uint16_t socColor("),
    ])


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--m5gfx", required=True, type=Path)
    ap.add_argument("--core", required=True, type=Path)
    a = ap.parse_args()
    core, src = a.core.expanduser() / "cores" / "esp32", a.m5gfx.expanduser() / "src"
    with tempfile.TemporaryDirectory() as tmp:
        d = Path(tmp)
        (d / "pocket_cut.h").write_text(cut(), encoding="utf-8")
        for name in ("WString.cpp", "WString.h", "stdlib_noniso.c", "stdlib_noniso.h", "pgmspace.h"):
            shutil.copy(core / name, d / name)   # only these, not the whole core
        inc = [f"-I{p}" for p in (HERE / "shim", d, INO.parent, src)]
        cpp = [HERE / "pocket_sim.cpp", d / "WString.cpp",
               *sorted((src / "lgfx" / "v1").glob("*.cpp")), *sorted((src / "lgfx" / "v1" / "misc").glob("*.cpp"))]
        c = sorted((src / "lgfx").rglob("*.c")) + [d / "stdlib_noniso.c"]
        objs = []
        for f in [*c, *cpp]:
            o = d / f"{len(objs)}_{f.name}.o"
            cc = ["gcc"] if f.suffix == ".c" else ["g++", "-std=gnu++20", "-fpermissive"]
            subprocess.run([*cc, "-O1", "-w", "-DLGFX_LINUX_FB", *inc, "-c", str(f), "-o", str(o)], check=True)
            objs.append(str(o))
        subprocess.run(["g++", *objs, "-lpthread", "-o", str(d / "sim")], check=True)
        subprocess.run([str(d / "sim"), str(d)], check=True)
        gap, scale = 10, 2   # 2: sharp on phones and on GitHub
        w, h = 320 * scale, 240 * scale
        img = Image.new("RGB", (w * len(PAGES) + gap * (len(PAGES) - 1), h), GAP)
        for i, p in enumerate(PAGES):
            img.paste(Image.open(d / f"{p}.ppm").resize((w, h), Image.LANCZOS), (i * (w + gap), 0))
        img.save(OUT)
    print(OUT.relative_to(ROOT))


if __name__ == "__main__":
    main()
