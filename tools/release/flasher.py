#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
# GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
# See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).
"""Prepare the web flasher on the GitHub Pages site (docs/flasher.html).

For every device the newest release (tag "<device>-v<version>") is taken, its
"-full.bin" files are downloaded with the GitHub CLI and copied next to the page,
together with one ESP Web Tools manifest per device and board.

The files have to live on the Pages site itself: browsers cannot fetch release
assets directly (no CORS headers on GitHub release downloads).

Usage (in CI, GH_TOKEN set):
    python3 tools/release/flasher.py --out docs/flasher
Also packs vannode-sd.zip: the update files of the same releases (<device>-node-<board>-v….bin
without -full, the German web page and the language files) in a folder "vannode", ready for the
SD card of the display (display firmware 2.39.0+, reads /vannode on the card).

Offline test with files already on disk:
    python3 tools/release/flasher.py --out docs/flasher --from-dir some/dir
"""
import argparse
import json
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

# Board target in the file name -> chip family for ESP Web Tools, readable board name
TARGETS = {
    "esp32": ("ESP32", "ESP32 (DevKit)"),
    "esp32c3": ("ESP32-C3", "ESP32-C3"),
    "esp32s3": ("ESP32-S3", "ESP32-S3"),
    "esp32s3-7": ("ESP32-S3", "ESP32-S3 7\" (ESP32-8048S070C)"),
    "esp8266": ("ESP8266", "ESP8266 (D1 mini / NodeMCU)"),
    "atoms3": ("ESP32-S3", "M5Stack AtomS3 Lite"),
    "core2": ("ESP32", "M5Stack Core2"),
}
# Recommended board, listed first; the other boards follow by name
PREFERRED = {"ble": "esp32s3"}

DEVICES = {
    "heater": "Heizung (Truma)",
    "alde": "Heizung (Alde)",
    "inetx": "Heizung am Truma iNet X",
    "temp": "Temperatur",
    "tanklevel": "Tankfüllstand",
    "level": "Wasserwaage",
    "can": "Fahrzeugdaten (CAN-Bus)",
    "io": "Ein-/Ausgänge",
    "maxxfan": "MaxxFan",
    "ble": "BLE-Node",
    "battery": "Batterie",
    "powerstation": "Powerstation (EcoFlow)",
    "display": "Display",
    "pocket": "Pocket-Node",
}

# Not offered: no device firmware, or renamed (ecoflow -> powerstation; its old releases stay on GitHub)
SKIP = {"template", "bundle", "emulator", "ecoflow"}
FULL_RE = re.compile(r"^(?P<device>[a-z0-9]+)-node-(?P<target>[a-z0-9-]+)-v(?P<ver>[0-9][0-9.]*)-full\.bin$")
TAG_RE = re.compile(r"^(?P<device>[a-z0-9]+)-v(?P<ver>[0-9][0-9.]*)$")


def gh(*args):
    return subprocess.run(["gh", *args], check=True, capture_output=True, text=True).stdout


def release_tags():
    """Non-draft, non-prerelease tags per device, newest first (gh lists the newest first)."""
    out = gh("release", "list", "--limit", "300", "--exclude-drafts", "--exclude-pre-releases",
             "--json", "tagName", "--jq", ".[].tagName")
    tags = {}
    for tag in out.split():
        m = TAG_RE.match(tag)
        if m and m["device"] not in SKIP:
            tags.setdefault(m["device"], []).append(tag)
    return tags


def download(tags, dest, tries=3):
    """Take the newest release of each device that has -full.bin files; devices without
    any (e.g. the emulator) or older releases from before -full.bin are skipped.
    Returns the chosen tag per device."""
    chosen = {}
    for device, device_tags in sorted(tags.items()):
        for tag in device_tags[:tries]:
            r = subprocess.run(["gh", "release", "download", tag, "--pattern", "*-full.bin",
                                "--dir", str(dest), "--clobber"], capture_output=True, text=True)
            if r.returncode == 0:
                print(f"{device}: {tag}")
                chosen[device] = tag
                break
            print(f"{device}: {tag} has no -full.bin ({r.stderr.strip()})", file=sys.stderr)
        else:
            print(f"warning: {device} skipped, no -full.bin in its newest {tries} releases", file=sys.stderr)
    return chosen


SD_README = """VanNode – Update-Dateien für die SD-Karte des Displays

Den Ordner "vannode" so, wie er ist, auf eine micro-SD-Karte (FAT32) kopieren und die Karte ins
Display stecken (4"-Board, Display-Firmware ab 2.39.0). Auf der Webseite des Displays unter
Geräte -> "Updates prüfen": neuere Versionen von der Karte werden auch ohne Internet angezeigt,
"Update holen" nimmt sie von der Karte. Das Display liest die Karte nur, es schreibt nie darauf.

Enthalten: die neueste Firmware jedes Geräts für jedes Board, dazu Webseite und Sprachdatei.
"""


def sd_zip(chosen, out):
    """vannode-sd.zip with the update files of the chosen releases, plus sd.json for the page."""
    with tempfile.TemporaryDirectory() as tmp:
        d = Path(tmp)
        for device, tag in sorted(chosen.items()):
            for pat in ("*-node-*-v*.bin", "*-node-web-v*.html.gz", "*-node-lang-*-v*.json.gz"):
                subprocess.run(["gh", "release", "download", tag, "--pattern", pat, "--dir", str(d), "--clobber"],
                               capture_output=True, text=True)
        files = sorted(f for f in d.iterdir() if f.is_file() and not f.name.endswith("-full.bin"))
        zpath = out / "vannode-sd.zip"
        with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED) as z:
            z.writestr("vannode/LIESMICH.txt", SD_README)
            for f in files:
                z.write(f, f"vannode/{f.name}")
    info = {"size": zpath.stat().st_size, "files": len(files),
            "versions": {dev: tag.split("-v", 1)[1] for dev, tag in sorted(chosen.items())}}
    (out / "sd.json").write_text(json.dumps(info, indent=2, ensure_ascii=False) + "\n")
    print(f"vannode-sd.zip: {len(files)} files, {info['size'] // 1024} kB")


def build(src, out):
    fw_dir = out / "firmware"
    mf_dir = out / "manifests"
    for d in (fw_dir, mf_dir):
        shutil.rmtree(d, ignore_errors=True)
        d.mkdir(parents=True)

    entries = []
    for f in sorted(src.glob("*-full.bin")):
        m = FULL_RE.match(f.name)
        if not m or m["device"] in SKIP:
            continue
        target = m["target"]
        if target not in TARGETS:
            print(f"warning: unknown board {target} in {f.name}, skipped", file=sys.stderr)
            continue
        chip, board = TARGETS[target]
        key = f"{m['device']}-{target}"
        shutil.copy2(f, fw_dir / f.name)
        manifest = {
            "name": f"VanNode {DEVICES.get(m['device'], m['device'])}",
            "version": m["ver"],
            "new_install_prompt_erase": True,
            "builds": [{"chipFamily": chip, "parts": [{"path": f"../firmware/{f.name}", "offset": 0}]}],
        }
        (mf_dir / f"{key}.json").write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n")
        entries.append({
            "device": m["device"],
            "label": DEVICES.get(m["device"], m["device"]),
            "target": target,
            "board": board,
            "version": m["ver"],
            "manifest": f"flasher/manifests/{key}.json",
        })

    order = list(DEVICES)
    entries.sort(key=lambda e: (order.index(e["device"]) if e["device"] in order else 99,
                                e["target"] != PREFERRED.get(e["device"]), e["target"]))
    (out / "devices.json").write_text(json.dumps(entries, indent=2, ensure_ascii=False) + "\n")
    print(f"{len(entries)} firmware files for the web flasher")
    return entries


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", required=True, type=Path, help="output folder on the Pages site, e.g. docs/flasher")
    ap.add_argument("--from-dir", type=Path, help="take the -full.bin files from this folder instead of the releases")
    args = ap.parse_args()

    if args.from_dir:
        build(args.from_dir, args.out)
        return
    with tempfile.TemporaryDirectory() as tmp:
        chosen = download(release_tags(), Path(tmp))
        build(Path(tmp), args.out)
        sd_zip(chosen, args.out)


if __name__ == "__main__":
    main()
