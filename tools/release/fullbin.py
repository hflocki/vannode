#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
# GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
# See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).
"""Build the "-full.bin" of a device: one file for the first install over USB at address 0x0.

Usage: fullbin.py --build <arduino-cli output dir> --target <matrix target> --out <file>
                  [--data <sketch data dir>] [--mklittlefs <path>]

ESP32: starts from <sketch>.ino.merged.bin (bootloader, partition table, boot_app0 and the app,
made by the board package). ESP8266: the .ino.bin is already written at 0x0.
With --data (devices whose web page lives in LittleFS) the folder is packed with mklittlefs
and placed at the LittleFS partition: ESP32 from <sketch>.ino.partitions.bin (data partition
"spiffs"), ESP8266 from the 4M1M layout of the CI build (0x300000, 1000 kB, 8 kB blocks).
Trailing 0xFF are cut off (rounded up to 4 kB), so the file stays small; erase the flash
in the flasher before the first install. Standard library only (plus the mklittlefs tool of the
board package).
"""
import argparse
import glob
import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ESP8266_FS = (0x300000, 0xFA000, 8192)   # offset, size, block size (eesz=4M1M, see build.yml)
ESP32_BLOCK = 4096
PAGE = 256


def find_one(build, pattern):
    hits = sorted(Path(build).glob(pattern))
    if not hits:
        sys.exit(f"fullbin: {pattern} not found in {build}")
    return hits[0]


def fs_partition(table):
    """(offset, size) of the LittleFS data partition from a binary partition table."""
    data = Path(table).read_bytes()
    found = None
    for i in range(0, len(data) - 31, 32):
        e = data[i:i + 32]
        if e[:2] != b"\xAA\x50":
            break   # 0xEBEB = MD5 entry, 0xFFFF = end
        ptype, sub, off, size = struct.unpack_from("<BBII", e, 2)
        label = e[12:28].split(b"\0", 1)[0].decode("ascii", "replace")
        if ptype == 1 and (label == "spiffs" or sub in (0x82, 0x83)) and found is None:
            found = (off, size)
            if label == "spiffs":
                break
    if not found:
        sys.exit("fullbin: no LittleFS (spiffs) partition in the partition table")
    return found


def find_mklittlefs(esp8266):
    """mklittlefs of the installed board package (esp32 or esp8266)."""
    base = os.path.expanduser("~/.arduino15/packages")
    pkg = "esp8266" if esp8266 else "esp32"
    exe = "mklittlefs.exe" if os.name == "nt" else "mklittlefs"
    for pattern in (f"{base}/{pkg}/tools/mklittlefs/*/{exe}", f"{base}/{pkg}/hardware/{pkg}/*/tools/mklittlefs/{exe}",
                    f"{base}/*/tools/mklittlefs/*/{exe}"):
        hits = sorted(glob.glob(pattern))
        if hits:
            return hits[-1]
    sys.exit("fullbin: mklittlefs not found (board package installed?)")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--build", required=True)
    ap.add_argument("--target", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--data")
    ap.add_argument("--mklittlefs")
    a = ap.parse_args()
    esp8266 = a.target == "esp8266"

    if esp8266:
        image = bytearray(find_one(a.build, "*.ino.bin").read_bytes())
    else:
        image = bytearray(find_one(a.build, "*.ino.merged.bin").read_bytes())
    if image[:1] not in (b"\xE9", b"\xFF"):
        sys.exit("fullbin: unexpected start of the image")

    end = len(image.rstrip(b"\xFF"))
    if a.data:
        if esp8266:
            off, size, block = ESP8266_FS
        else:
            off, size = fs_partition(find_one(a.build, "*.ino.partitions.bin"))
            block = ESP32_BLOCK
        tool = a.mklittlefs or find_mklittlefs(esp8266)
        with tempfile.TemporaryDirectory() as tmp:
            fs = Path(tmp) / "fs.bin"
            subprocess.run([tool, "-c", a.data, "-b", str(block), "-p", str(PAGE), "-s", str(size), str(fs)],
                           check=True, stdout=subprocess.DEVNULL)
            fsimg = fs.read_bytes()
        if len(fsimg) != size:
            sys.exit(f"fullbin: LittleFS image is {len(fsimg)} bytes, partition {size}")
        if end > off:
            sys.exit(f"fullbin: firmware ends at 0x{end:X}, after the LittleFS start 0x{off:X}")
        if len(image) < off + size:
            image.extend(b"\xFF" * (off + size - len(image)))
        image[off:off + size] = fsimg
        end = off + len(fsimg.rstrip(b"\xFF"))
        print(f"LittleFS from {a.data}: 0x{off:X}, {size // 1024} kB")

    end = (end + 4095) // 4096 * 4096
    Path(a.out).write_bytes(bytes(image[:end]))
    print(f"{a.out}: {end // 1024} kB (write at 0x0)")


if __name__ == "__main__":
    main()
