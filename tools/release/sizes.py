#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
# GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
# See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).
"""Size check after a build (CI): warns early, before a firmware or web page gets too big.

  python3 tools/release/sizes.py --name <device>-<target> --build <arduino output dir> [--web <index.html.gz>]

Firmware: share of the app partition, read from the partition table of the build (not on the
ESP8266). Web page: the packed file, old and new page plus a language file have to fit into the
128 kB of LittleFS on the ESP32-C3 during an upload. Only warnings ("::warning::"), never an
error: a firmware over 100 % already fails in the compiler. In GitHub Actions the row also goes
into the summary of the run. Only the Python standard library.
"""
import argparse
import os
import struct
import sys
from pathlib import Path

WARN_APP = 92          # percent of the app partition
WARN_WEB = 48 * 1024   # bytes, packed


def app_partition(table: Path) -> int:
    """Size of the smallest app partition in a binary partition table, 0 = none found."""
    data, sizes = table.read_bytes(), []
    for i in range(0, len(data) - 31, 32):
        if data[i:i + 2] != b"\xAA\x50":
            break   # 0xEBEB = MD5 entry, 0xFFFF = end
        ptype, _sub, _off, size = struct.unpack_from("<BBII", data, i + 2)
        if ptype == 0:
            sizes.append(size)
    return min(sizes, default=0)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--name", required=True)
    ap.add_argument("--build", required=True)
    ap.add_argument("--web", default="")
    args = ap.parse_args()

    build = Path(args.build)
    app = next(iter(sorted(build.glob("*.ino.bin"))), None)
    table = next(iter(sorted(build.glob("*.partitions.bin"))), None)
    fw = "–"
    if app:
        size = app.stat().st_size
        fw = f"{size / 1024:.0f} kB"
        part = app_partition(table) if table else 0
        if part:
            pct = size * 100 / part
            fw += f" ({pct:.0f} % von {part / 1024:.0f} kB)"
            if pct > WARN_APP:
                print(f"::warning::{args.name}: firmware uses {pct:.1f} % of the app partition (warning above {WARN_APP} %)")
    web = "–"
    if args.web and Path(args.web).is_file():
        size = Path(args.web).stat().st_size
        web = f"{size / 1024:.1f} kB"
        if size > WARN_WEB:
            print(f"::warning::{args.name}: packed web page has {size / 1024:.1f} kB (warning above {WARN_WEB // 1024} kB)")

    row = f"| {args.name} | {fw} | {web} |"
    print(row)
    summary = os.environ.get("GITHUB_STEP_SUMMARY")
    if summary:
        with open(summary, "a", encoding="utf-8") as f:
            f.write("| Gerät | Firmware | Webseite gepackt |\n| --- | --- | --- |\n" + row + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
