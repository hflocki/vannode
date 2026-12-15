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

DEVICES = {
    "heater": "Heizung (Truma)",
    "alde": "Heizung (Alde)",
    "temp": "Temperatur",
    "tanklevel": "Tankfüllstand",
    "level": "Wasserwaage",
    "io": "Ein-/Ausgänge",
    "maxxfan": "MaxxFan",
    "ble": "BLE-Node",
    "battery": "Batterie",
    "ecoflow": "EcoFlow",
    "display": "Display",
    "pocket": "Pocket-Node",
}

SKIP = {"template", "bundle", "emulator"}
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
    any (e.g. the emulator) or older releases from before -full.bin are skipped."""
    for device, device_tags in sorted(tags.items()):
        for tag in device_tags[:tries]:
            r = subprocess.run(["gh", "release", "download", tag, "--pattern", "*-full.bin",
                                "--dir", str(dest), "--clobber"], capture_output=True, text=True)
            if r.returncode == 0:
                print(f"{device}: {tag}")
                break
            print(f"{device}: {tag} has no -full.bin ({r.stderr.strip()})", file=sys.stderr)
        else:
            print(f"warning: {device} skipped, no -full.bin in its newest {tries} releases", file=sys.stderr)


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
    entries.sort(key=lambda e: (order.index(e["device"]) if e["device"] in order else 99, e["target"]))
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
        download(release_tags(), Path(tmp))
        build(Path(tmp), args.out)


if __name__ == "__main__":
    main()
