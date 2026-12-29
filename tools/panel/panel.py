#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
# GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
# See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).
"""Pictures of the display panel, drawn on the PC by the real UI code with sample data.

Builds firmware/display/camper_display/ui.cpp and the files it needs with g++, the string class of
the Arduino core, LVGL and ArduinoJson, runs sim.cpp once per page and puts the pages together:
firmware/display/docs/display-seiten.png and display-warnung.png, and the picture for the website,
docs/bilder/geraete/display-panel.png.

Usage (Linux or macOS with g++/clang, in a venv with Pillow):
    python3 tools/panel/panel.py --libs ~/Arduino/libraries --core <folder of the ESP32 core>
    python3 tools/panel/panel.py ... --page Truma --out truma.png       # one page only

--libs  folder with the libraries lvgl (9.2.2) and ArduinoJson
--core  folder that holds cores/esp32/WString.cpp (core 3.3.x), for example
        ~/.arduino15/packages/esp32/hardware/esp32/3.3.2
"""
import argparse
import hashlib
import json
import os
import shutil
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent
SKETCH = ROOT / "firmware" / "display" / "camper_display"
DOCS = ROOT / "firmware" / "display" / "docs"
SOURCES = ("ui datastore settings sensors tileview bledev gas alerts depart rules netdev icons "
           "lv_mem_psram").split()
FLAGS = ["-O1", "-w", "-DLV_CONF_INCLUDE_SIMPLE"]
CPP = ["-std=gnu++20", "-fpermissive", "-DARDUINOJSON_ENABLE_ARDUINO_STRING=1",
       "-DARDUINOJSON_ENABLE_ARDUINO_STREAM=0", "-DARDUINOJSON_ENABLE_ARDUINO_PRINT=0"]

VALUES = {
    "tank_status": "online", "water_pct": 68, "water_l": 68, "grey_pct": 35, "grey_l": 28,
    "gas_pct": 57, "gas_l": 6.3, "gas_bat": 88,
    "lvl_status": "online", "lvl_pitch": 1.2, "lvl_roll": -0.4, "lvl_ok": "OFF", "lvl_tol": 0.5,
    "lvl_fl": 0, "lvl_fr": 1.4, "lvl_rl": 6.8, "lvl_rr": 8.2,
    "heat_status": "online", "heat_alive": "ON", "heat_room": 18.6, "heat_set": 21, "heat_hvac": "heat",
    "heat_action": "heating", "heat_fan": "eco", "heat_wmode": "eco", "heat_water": 42, "heat_op": "on",
    "heat_err": 0, "heat_errflag": "OFF", "heat_decoke": "OFF",
    "fan_status": "online", "fan_hold": "OFF", "fan_led": "ON",
    "temp_status": "online",
    "temp_list": json.dumps([{"id": "temp1", "name": "Kühlschrank", "t": 5.1, "alarm": 0},
                             {"id": "temp2", "name": "Gefrierfach", "t": -17.9, "alarm": 0},
                             {"id": "temp3", "name": "Innenraum", "t": 18.2, "alarm": 0}], ensure_ascii=False),
    "bat_status": "online",
    "bat_list": json.dumps([{"name": "Aufbau", "ok": True, "soc": 74, "v": 13.31, "w": 92, "rt": None, "st": "", "p": False},
                            {"name": "Starter", "ok": True, "soc": 82, "v": 12.62, "w": None, "rt": None,
                             "st": "Normal", "p": False}]),
    "home": "water,gas,heater,level,fan,weather,temp,bat,status",
}
STORM = {"wx_code": 95, "wx_gust": 68}
PAGES = [("Home", {}), ("Truma", {}), ("MaxxFan", {}), ("Level", {}),
         ("Temperatur", {}), ("Batterie", {}), ("Wetter", {}), ("System", {})]


def run(cmd):
    r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
    if r.returncode:
        raise SystemExit(" ".join(str(c) for c in cmd[:2]) + " ... failed:\n" + r.stderr[:4000])


def build(libs, core, out):
    out.mkdir(parents=True, exist_ok=True)
    ard = out / "core"
    ard.mkdir(exist_ok=True)
    for name in ("WString.cpp", "WString.h", "stdlib_noniso.c", "stdlib_noniso.h", "pgmspace.h"):
        shutil.copy(core / "cores" / "esp32" / name, ard / name)   # only these, not the whole core
    lvgl = libs / "lvgl"
    inc = ["-I" + str(p) for p in (HERE / "shim", ard, SKETCH, SKETCH.parent, lvgl, libs / "ArduinoJson" / "src")]
    jobs = [(f, False) for f in sorted((lvgl / "src").rglob("*.c"))]
    jobs += [(f, True) for f in sorted(SKETCH.glob("font_*.c")) + [SKETCH / "logo_img.c", ard / "stdlib_noniso.c"]]
    jobs += [(SKETCH / (n + ".cpp"), True) for n in SOURCES] + [(ard / "WString.cpp", True), (HERE / "sim.cpp", True)]
    objects = []

    def compile_one(job):
        src, always = job
        obj = out / (src.stem + "-" + hashlib.md5(str(src).encode()).hexdigest()[:8] + ".o")
        objects.append(obj)
        if always or not obj.exists():   # LVGL itself does not change
            run((["g++", *CPP] if src.suffix == ".cpp" else ["gcc"]) + [*FLAGS, *inc, "-c", src, "-o", obj])

    with ThreadPoolExecutor(os.cpu_count()) as pool:
        list(pool.map(compile_one, jobs))
    run(["g++", "-o", out / "sim", *objects, "-lm"])
    return out / "sim"


def draw(sim, tmp, page, extra):
    values = tmp / "values.txt"
    values.write_text("".join(f"{k}={v}\n" for k, v in {**VALUES, **extra}.items()), encoding="utf-8")
    ppm = tmp / "page.ppm"
    run([sim, values, "0" if page == "Home" else page, ppm])
    return Image.open(ppm).copy()


def sheet(images, columns, out, gap_color="white"):
    w, h = images[0].size
    gap = 10
    rows = -(-len(images) // columns)
    pic = Image.new("RGB", (columns * w + (columns - 1) * gap, rows * h + (rows - 1) * gap), gap_color)
    for i, im in enumerate(images):
        pic.paste(im, (i % columns * (w + gap), i // columns * (h + gap)))
    pic.save(out)
    print(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--libs", type=Path, required=True)
    ap.add_argument("--core", type=Path, required=True)
    ap.add_argument("--build", type=Path, default=HERE / "build")
    ap.add_argument("--page")
    ap.add_argument("--set", action="append", default=[], metavar="KEY=VALUE")
    ap.add_argument("--out", type=Path, default=Path("panel.png"))
    a = ap.parse_args()
    sim = build(a.libs.expanduser(), a.core.expanduser(), a.build)
    with tempfile.TemporaryDirectory() as t:
        tmp = Path(t)
        if a.page:
            draw(sim, tmp, a.page, dict(s.split("=", 1) for s in a.set)).save(a.out)
            return
        pages = [draw(sim, tmp, p, x) for p, x in PAGES]
        sheet(pages, 4, DOCS / "display-seiten.png")
        sheet(pages[:2], 2, ROOT / "docs" / "bilder" / "geraete" / "display-panel.png", (47, 58, 69))   # card on the website
        sheet([draw(sim, tmp, "Home", STORM), draw(sim, tmp, "Wetter", STORM)], 2, DOCS / "display-warnung.png")


if __name__ == "__main__":
    main()
