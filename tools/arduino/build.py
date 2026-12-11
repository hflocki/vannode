#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
# GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
# See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).
"""Build a VanNode device with arduino-cli and flash it over USB or over WiFi.

    python3 tools/arduino/build.py --list                      devices and targets of the CI matrix
    python3 tools/arduino/build.py --setup [<device>]          board packages + libraries like the CI
    python3 tools/arduino/build.py <device> [--target T]       compile -> build/<device>-<target>/
    python3 tools/arduino/build.py <device> --upload [--port /dev/ttyUSB0]      ... and flash over USB
    python3 tools/arduino/build.py <device> --ota 192.168.8.40 [--user admin --password admin]
    python3 tools/arduino/build.py <device> --ota <ip> --web   also send the web page (data/index.html.gz)
    python3 tools/arduino/build.py <device> --full             also make the -full.bin (first install)

Board (FQBN), libraries with their exact versions and extra flags come from the build matrix in
.github/workflows/build.yml, so a local build is the same as the release build. By default
arduino-cli runs in its own folder (~/.cache/vannode-arduino, see --home): board packages and
libraries there do not touch the Arduino IDE. --ide uses the normal arduino-cli / Arduino IDE
setup instead (whatever versions are installed there).

--ota sends the .bin to the device's update page (/api/update, heater / display / pocket:
/update), the same way as the "Firmware-Update" card: the device checks it (fwcheck) and
restarts. Login of the web page with --user / --password (default admin / admin).
config_local.h in the sketch folder is used if it exists (as in the Arduino IDE).
Standard library only; arduino-cli must be installed (on macOS the one inside the Arduino IDE
app is found as well).
"""
import argparse
import base64
import os
import re
import shutil
import subprocess
import sys
import urllib.error
import urllib.request
import uuid
from pathlib import Path

sys.dont_write_bytecode = True   # no __pycache__ in the repo
ROOT = Path(__file__).resolve().parents[2]
WORKFLOW = ROOT / ".github" / "workflows" / "build.yml"
DEFAULT_HOME = Path.home() / ".cache" / "vannode-arduino"
IDE_CLI = [   # arduino-cli shipped inside the Arduino IDE 2
    "/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli",
    str(Path.home() / "Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli"),
]
UPDATE_PATHS = {"heater": "/update", "display": "/update", "pocket": "/update"}   # others: /api/update


def die(msg):
    print(f"Fehler: {msg}", file=sys.stderr)
    sys.exit(1)


# ---- build matrix -------------------------------------------------------------------------

def workflow_env():
    text = WORKFLOW.read_text(encoding="utf-8")
    env = {}
    for key in ("ESP32_CORE", "ESP8266_CORE", "ESP32_URL", "ESP8266_URL"):
        m = re.search(rf"^\s+{key}:\s*(\S+)", text, re.M)
        if not m:
            die(f"{key} not found in {WORKFLOW.relative_to(ROOT)}")
        env[key] = m.group(1)
    m = re.search(r"COMMON_LIBS:\s*>-\s*\n((?:\s{4,}\S.*\n)+)", text)
    env["COMMON_LIBS"] = m.group(1).split() if m else []
    return env


def matrix():
    """Entries of the build matrix as dicts (device, target, fqbn, sketch, libs, flags)."""
    text = WORKFLOW.read_text(encoding="utf-8")
    start = text.index("include:")
    block = text[start:text.index("\n    steps:", start)]
    out = []
    for chunk in re.split(r"\n\s+- device:", "\n" + block)[1:]:
        e = {"device": chunk.split("\n", 1)[0].strip()}
        for key in ("target", "fqbn", "sketch", "libs", "flags"):
            m = re.search(rf"^\s+{key}:\s*(.*)$", chunk, re.M)
            e[key] = m.group(1).strip().strip("'\"") if m else ""
        out.append(e)
    return out


def select(device, target):
    entries = [e for e in matrix() if e["device"] == device]
    if not entries:
        die(f"unknown device '{device}' (--list shows all)")
    if target:
        entries = [e for e in entries if e["target"] == target]
        if not entries:
            die(f"{device} has no target '{target}' (--list shows all)")
    elif len(entries) > 1:
        names = ", ".join(e["target"] for e in entries)
        print(f"{device}: several targets ({names}), taking {entries[0]['target']} (choose with --target)")
    return entries[0]


def version(sketch):
    """FW_VERSION of the sketch (config.h, pocket: fw_id.h)."""
    for name in ("config.h", "fw_id.h"):
        p = ROOT / sketch / name
        if p.exists():
            m = re.search(r'#define\s+FW_VERSION\s+"([^"]+)"', p.read_text(encoding="utf-8", errors="replace"))
            if m:
                return m.group(1)
    return "dev"


# ---- arduino-cli ----------------------------------------------------------------------------

class Cli:
    def __init__(self, home, ide):
        exe = shutil.which("arduino-cli") or next((p for p in IDE_CLI if os.path.exists(p)), None)
        if not exe:
            die("arduino-cli not found. Install: https://arduino.github.io/arduino-cli/latest/installation/ "
                "(macOS: brew install arduino-cli) or install the Arduino IDE 2")
        self.exe = exe
        self.cfg = []
        self.home = None
        if not ide:
            self.home = Path(home).expanduser()
            cfg = self.home / "arduino-cli.yaml"
            if not cfg.exists():
                self.home.mkdir(parents=True, exist_ok=True)
                cfg.write_text(
                    "directories:\n"
                    f"  data: {self.home / 'data'}\n"
                    f"  downloads: {self.home / 'staging'}\n"
                    f"  user: {self.home / 'sketchbook'}\n"
                    "library:\n  enable_unsafe_install: true\n", encoding="utf-8")
            self.cfg = ["--config-file", str(cfg)]

    def run(self, *args, check=True, capture=False):
        cmd = [self.exe, *self.cfg, *args]
        print("$ " + " ".join(f'"{a}"' if " " in a else a for a in cmd))
        r = subprocess.run(cmd, text=True, capture_output=capture)
        if check and r.returncode != 0:
            if capture:
                print(r.stdout + r.stderr)
            die(f"arduino-cli failed ({r.returncode})")
        return r

    def user_dir(self):
        r = self.run("config", "get", "directories.user", capture=True)
        return Path(r.stdout.strip())


def setup(cli, entries, env):
    """Board packages and libraries in the exact versions of the CI (git tags of the repos)."""
    if cli.home is None:
        print("Hinweis: --setup mit --ide installiert in deine normale Arduino-Umgebung "
              "(Bibliotheken gleichen Namens werden ersetzt).")
    cores = {env["ESP8266_CORE"] if e["target"] == "esp8266" else env["ESP32_CORE"] for e in entries}
    urls = ",".join([env["ESP32_URL"], env["ESP8266_URL"]])
    cli.run("core", "update-index", "--additional-urls", urls)
    for core in sorted(cores):
        cli.run("core", "install", core, "--additional-urls", urls)
    libdir = cli.user_dir() / "libraries"
    libdir.mkdir(parents=True, exist_ok=True)
    libs = []
    for e in entries:
        for lib in env["COMMON_LIBS"] + e["libs"].split():
            if lib not in libs:
                libs.append(lib)
    for lib in libs:
        url = lib.split("|", 1)[0]
        repo, _, tag = url.partition("#")
        dest = libdir / Path(repo).name.removesuffix(".git")
        have = subprocess.run(["git", "-C", str(dest), "describe", "--tags", "--exact-match"],
                              capture_output=True, text=True) if (dest / ".git").exists() else None
        if have and have.returncode == 0 and have.stdout.strip() == tag:
            print(f"  ok  {dest.name} {tag}")
            continue
        shutil.rmtree(dest, ignore_errors=True)
        print(f"  get {dest.name} {tag}")
        r = subprocess.run(["git", "-c", "advice.detachedHead=false", "clone", "-q", "--depth", "1",
                            "--branch", tag, repo, str(dest)])
        if r.returncode != 0:
            die(f"git clone {repo} {tag} failed")
    if any(e["device"] == "display" for e in entries):
        shutil.copy(ROOT / "firmware/display/lv_conf.h", libdir / "lv_conf.h")   # next to the lvgl folder
        print("  lv_conf.h -> libraries/")


def compile_(cli, e, full):
    out = ROOT / "build" / f"{e['device']}-{e['target']}"
    sketch = ROOT / e["sketch"]
    if not (sketch / "config_local.h").exists() and (sketch / "config_local.h.example").exists():
        print(f"Hinweis: kein {e['sketch']}/config_local.h – es gelten die Standardwerte aus config.h")
    if e["device"] == "display" and not (cli.user_dir() / "libraries" / "lv_conf.h").exists():
        die("lv_conf.h missing next to the lvgl library: run --setup display first")
    args = ["compile", "--fqbn", e["fqbn"], "--output-dir", str(out)]
    if e["flags"]:
        args += ["--build-property", f"compiler.cpp.extra_flags={e['flags']}"]
    cli.run(*args, str(sketch))
    ver = version(e["sketch"])
    bins = sorted(out.glob("*.ino.bin"))
    if not bins:
        die(f"no .ino.bin in {out}")
    bin_ = out / f"{e['device']}-node-{e['target']}-v{ver}.bin"
    shutil.copy(bins[0], bin_)
    print(f"-> {bin_.relative_to(ROOT)}")
    if full:
        fb = out / f"{e['device']}-node-{e['target']}-v{ver}-full.bin"
        cmd = [sys.executable, str(ROOT / "tools/release/fullbin.py"), "--build", str(out),
               "--target", e["target"], "--out", str(fb)]
        if (sketch / "data" / "index.html.gz").exists():
            cmd += ["--data", str(sketch / "data")]
        if subprocess.run(cmd).returncode != 0:
            die("fullbin.py failed")
        print(f"-> {fb.relative_to(ROOT)}")
    return out, bin_


# ---- flashing -------------------------------------------------------------------------------

def upload_usb(cli, e, out, port):
    if not port:
        r = cli.run("board", "list", capture=True, check=False)
        ports = [l.split()[0] for l in r.stdout.splitlines()[1:]
                 if l.strip() and ("usb" in l.lower() or "serial" in l.lower())]
        if len(ports) != 1:
            print(r.stdout)
            die("choose the USB port with --port (list above)")
        port = ports[0]
    cli.run("upload", "--fqbn", e["fqbn"], "--port", port, "--input-dir", str(out), str(ROOT / e["sketch"]))


def post_file(url, path, user, password):
    boundary = uuid.uuid4().hex
    data = path.read_bytes()
    body = (f"--{boundary}\r\nContent-Disposition: form-data; name=\"firmware\"; filename=\"{path.name}\"\r\n"
            "Content-Type: application/octet-stream\r\n\r\n").encode() + data + f"\r\n--{boundary}--\r\n".encode()
    req = urllib.request.Request(url, data=body, method="POST")
    req.add_header("Content-Type", f"multipart/form-data; boundary={boundary}")
    req.add_header("Authorization", "Basic " + base64.b64encode(f"{user}:{password}".encode()).decode())
    try:
        with urllib.request.urlopen(req, timeout=180) as r:
            return r.status, r.read().decode(errors="replace")
    except urllib.error.HTTPError as err:
        return err.code, err.read().decode(errors="replace")
    except (urllib.error.URLError, TimeoutError, ConnectionError) as err:
        die(f"{url}: {err}")


def upload_ota(e, path, host, user, password):
    host = host.removeprefix("http://").rstrip("/")
    url = f"http://{host}{UPDATE_PATHS.get(e['device'], '/api/update')}"
    print(f"OTA {path.name} ({path.stat().st_size // 1024} kB) -> {url}")
    code, text = post_file(url, path, user, password)
    if code == 401:
        die("login refused (--user / --password)")
    if code != 200:
        die(f"device answered {code}: {text.strip()}")
    print(f"OK: {text.strip()} – das Gerät startet neu")


# ---- main -----------------------------------------------------------------------------------

def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter,
                                 epilog=__doc__.split("\n\n", 1)[1])
    ap.add_argument("device", nargs="?", help="device id, e.g. heater, display, ble, tanklevel")
    ap.add_argument("--target", help="matrix target, e.g. esp32c3, esp32, esp32s3-7 (default: first)")
    ap.add_argument("--list", action="store_true", help="show devices and targets")
    ap.add_argument("--setup", action="store_true", help="install board packages and libraries like the CI")
    ap.add_argument("--upload", action="store_true", help="flash over USB after compiling")
    ap.add_argument("--port", help="USB port for --upload (default: the only USB port found)")
    ap.add_argument("--ota", metavar="HOST", help="send the firmware to the device's update page")
    ap.add_argument("--web", action="store_true", help="with --ota: also send data/index.html.gz")
    ap.add_argument("--user", default="admin", help="web login for --ota (default admin)")
    ap.add_argument("--password", default="admin", help="web password for --ota (default admin)")
    ap.add_argument("--full", action="store_true", help="also make the -full.bin for the first install")
    ap.add_argument("--no-build", action="store_true", help="flash the last build without compiling")
    ap.add_argument("--ide", action="store_true", help="use the normal arduino-cli / Arduino IDE setup")
    ap.add_argument("--home", default=str(DEFAULT_HOME), help=f"own arduino-cli folder (default {DEFAULT_HOME})")
    a = ap.parse_args()

    if a.list:
        for e in matrix():
            print(f"  {e['device']:10s} {e['target']:10s} v{version(e['sketch']):8s} {e['fqbn']}")
        return
    if a.web and not a.ota:
        die("--web only together with --ota")
    if not a.device and not a.setup:
        ap.print_help()
        return

    # arduino-cli is only needed for setup, compiling and USB; --no-build --ota works without it
    cli = Cli(a.home, a.ide) if (a.setup or not a.no_build or a.upload) else None
    env = workflow_env()
    if a.setup:
        entries = [e for e in matrix() if not a.device or e["device"] == a.device]
        if not entries:
            die(f"unknown device '{a.device}'")
        setup(cli, entries, env)
        if not (a.upload or a.ota or a.full) and not a.target:
            return
        if not a.device:
            return

    e = select(a.device, a.target)
    if a.no_build:
        out = ROOT / "build" / f"{e['device']}-{e['target']}"
        bin_ = out / f"{e['device']}-node-{e['target']}-v{version(e['sketch'])}.bin"
        if not bin_.exists():
            die(f"{bin_.relative_to(ROOT)} not built yet")
    else:
        out, bin_ = compile_(cli, e, a.full)

    if a.upload:
        upload_usb(cli, e, out, a.port)
    if a.ota:
        if a.web:
            page = ROOT / e["sketch"] / "data" / "index.html.gz"
            if not page.exists():
                die(f"{e['device']} has no separate web page (it is built into the firmware)")
            upload_ota(e, page, a.ota, a.user, a.password)
        upload_ota(e, bin_, a.ota, a.user, a.password)


if __name__ == "__main__":
    main()
