#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
# GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
# See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).
"""Build clickable mockups of all device web pages into docs/mockups/.

Each mockup is the real page from the firmware plus a simulated device API
(tools/mockups/mock/core.js + one script per device), so the pages can be tried
in any browser without hardware. docs/mockups/index.html links them all.

Run from anywhere after changing a web page:
    python3 tools/mockups/make_mockups.py
Standard library only.
"""
import json
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
MOCK = pathlib.Path(__file__).resolve().parent / "mock"
OUT = ROOT / "docs" / "mockups"

# id, title, description, web page source (None = built by the device's own generator)
DEVICES = [
    ("display", "Display Node", "Wandpanel: Übersicht, Truma, MaxxFan, Level, Temperatur, Batterie, eigene Kacheln, Einstellungen",
     "firmware/display/camper_display/web/index.html"),
    ("heater", "Truma Heizung", "iNet-Box-Emulation am CP Plus: Heizung, Warmwasser, Timer, Modellauswahl, LIN-Log",
     None),
    ("alde", "Alde-Heizung", "Compact 3020 / 3030: Heizbus mitlesen, Bedienteil-Bus lesen, steuern oder mithören",
     "firmware/alde/camper_alde/web/index.html"),
    ("inetx", "iNet X", "Heizung am Truma-iNet-X-Panel per Bluetooth: Werte, Koppeln, Log",
     "firmware/inetx/camper_inetx/web/index.html"),
    ("can", "Fahrzeug (CAN)", "Kilometerstand, Tank, Zündung, Türen und mehr vom Karosserie-CAN-Bus, nur mitlesen",
     "firmware/can/camper_can/web/index.html"),
    ("tanklevel", "Tanks", "Frischwasser, Grauwasser und Gasflasche (BLE) mit Kalibrierung",
     "firmware/tanklevel/camper_tanklevel/web/index.html"),
    ("temp", "Temperatur", "DS18B20-Sensoren mit Min/Max und Alarmgrenzen",
     "firmware/temp/camper_temp/web/index.html"),
    ("io", "IO Node", "Relais (GPIO, 74HC595, I2C-Expander), Eingänge, DS18B20 und Analogwerte, alles im Browser eingerichtet",
     "firmware/io/camper_io/web/index.html"),
    ("level", "Level", "Wasserwaage mit Keilhöhen und Tara",
     "firmware/level/camper_level/web/index.html"),
    ("maxxfan", "MaxxFan", "Dachlüfter: Öffnen, Schließen, Stufe, Auto-Hold",
     "firmware/maxxfan/camper_maxxfan/web/index.html"),
    ("ble", "BLE Node", "Alle Plugins auf einmal: Dachhaube RV Tech, Pumpe CaraWater, Kühlschrank WCS, Alarm WiPro, "
     "OBD2, SuperSense, Reifendruck, Gas (DIMES, Mopeka), Govee, BTHome, eigener Sensor",
     "firmware/ble/ble_node/web/index.html"),
    ("battery", "Battery Node", "Batterien Daly BMS, Ective BM X und BM2 (gleiche Oberfläche wie der BLE Node)",
     "firmware/battery/battery_node/web/index.html"),
    ("powerstation", "Powerstation Node", "Powerstation EcoFlow Delta 2 Max: Ausgänge, Ladegrenzen, AC-Laden, Energiereserve "
     "(gleiche Oberfläche wie der BLE Node)",
     "firmware/powerstation/powerstation_node/web/index.html"),
    ("pocket", "Pocket-Node", "M5Stack Core2: Update-Seite im Browser (die Anzeige am Gerät zeichnet die Firmware)",
     "firmware/pocket/pocket/webota.cpp"),
    ("template", "Vorlage", "Muster für ein neues Gerät (firmware/_template)",
     "firmware/_template/camper_example/web/index.html"),
]


def page_of(src: str) -> str:
    """Web page of a device: an HTML file, or the raw string R"HTML(...)HTML" in a .cpp file."""
    text = (ROOT / src).read_text(encoding="utf-8")
    if not src.endswith(".cpp"):
        return text
    start = text.index('R"HTML(') + len('R"HTML(')
    return text[start:text.index(')HTML"', start)]


def inject(html: str, script: str) -> str:
    """Put the simulation in front of the page's own scripts."""
    tag = "<script>\n" + script + "\n</script>\n"
    i = html.lower().find("<head>")
    if i < 0:
        raise SystemExit("no <head> found")
    i += len("<head>")
    return html[:i] + "\n" + tag + html[i:]


def build_heater() -> str:
    gen = ROOT / "firmware" / "heater" / "docs" / "gen_mockup.py"
    subprocess.run([sys.executable, str(gen)], check=True, cwd=gen.parent.parent, stdout=subprocess.DEVNULL)
    return (ROOT / "firmware" / "heater" / "docs" / "mockup" / "truma-heater-mockup.html").read_text(encoding="utf-8")


def versions() -> dict:
    """FW_VERSION of every node (config.h / fw_id.h), so the sample data never shows old versions."""
    out = {}
    for f in sorted((ROOT / "firmware").glob("*/*/*.h")):
        if f.name not in ("config.h", "fw_id.h"):
            continue
        m = re.search(r'^#define\s+FW_VERSION\s+"([^"]+)"', f.read_text(encoding="utf-8"), re.M)
        if m:
            out[f.parts[-3].replace("_template", "template")] = m.group(1)
    return out


def card(dev_id, title, desc):
    return (f'<a class="dev" href="{dev_id}.html" data-id="{dev_id}">'
            f'<b>{title}</b><span>{desc}</span></a>')


def build_index():
    cards = "\n".join(card(d, t, x) for d, t, x, _ in DEVICES)
    return (MOCK / "index.html").read_text(encoding="utf-8").replace("<!--DEVICES-->", cards)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    core = (MOCK / "core.js").read_text(encoding="utf-8")
    vers = versions()
    for dev_id, _title, _desc, src in DEVICES:
        if src is None:
            html = build_heater()
        else:
            page = page_of(src)
            sim = (MOCK / f"{dev_id}.js").read_text(encoding="utf-8")
            # "// base: <id>" in the first line: that device's script comes first (battery on ble)
            first = sim.split("\n", 1)[0]
            if first.startswith("// base: "):
                sim = (MOCK / f"{first[9:].strip()}.js").read_text(encoding="utf-8") + "\n" + sim
            head = "const VERS = " + json.dumps(vers) + ";   // versions of all nodes, from config.h"
            html = inject(page, head + "\n" + sim + "\n" + core)
        (OUT / f"{dev_id}.html").write_text(html, encoding="utf-8")
        print(f"docs/mockups/{dev_id}.html")
    (OUT / "index.html").write_text(build_index(), encoding="utf-8")
    print("docs/mockups/index.html")


if __name__ == "__main__":
    main()
