#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
# GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
# See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).
"""Device lists from the fact sheets of the device READMEs (docs/DOKU-STANDARD.md).

Usage: devices.py [--check]

The fact sheet of every firmware/<device>/README.md is the only source for name, task,
hardware, status and base topic. This writes the node tables in README.md and the
node cards in docs/index.md between their "<!-- devices:start -->" and
"<!-- devices:end -->" markers, displays first, then by status (stable first). --check only reports
whether both are up to date (CI). Also used by site.py. Standard library only.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ORDER = ["tanklevel", "temp", "io", "ble", "battery", "powerstation", "heater", "alde", "inetx", "can",
         "maxxfan", "level", "omg", "display", "pocket"]
RANK = {"stabil": 0, "im Test": 1, "experimentell": 2}
SCREENS = ("display", "pocket")   # listed first, in a group of their own
GROUPS = ((True, "Displays"), (False, "Sensoren und Steuerung"))
START, END = "<!-- devices:start -->", "<!-- devices:end -->"


def facts(text):
    """(title, fact rows) of a device README."""
    head = text.split("\n## ", 1)[0]
    rows = dict(re.findall(r"^\|\s*\*\*([^*]+)\*\*\s*\|\s*(.*?)\s*\|\s*$", head, re.M))
    title = next((l[2:].strip() for l in text.splitlines() if l.startswith("# ")), "")
    return title, rows


def load():
    """All devices with a README (not _common/_template), stable first."""
    out = []
    for d in (ROOT / "firmware").iterdir():
        readme = d / "README.md"
        if not d.is_dir() or d.name.startswith("_") or not readme.exists():
            continue
        title, f = facts(readme.read_text(encoding="utf-8"))
        name, _, task = title.partition(" – ")
        pics = [f"bilder/geraete/{d.name}{x}.png" for x in ("-panel", "")]   # own screen, web page
        panel, shot = [p if (ROOT / "docs" / p).exists() else "" for p in pics]
        topic = re.search(r"`([^`]+)`", f.get("Basis-Topic", ""))
        out.append({
            "id": d.name, "name": name, "task": task, "hardware": f.get("Hardware", ""),
            "status": f.get("Status", ""), "topic": topic.group(1) if topic else "",
            "mockup": "mockups/" + d.name + ".html" if "](" in f.get("Mockup", "") else "",
            "screen": d.name in SCREENS, "panel": panel, "shot": shot,
        })
    out.sort(key=lambda x: (0 if x["screen"] else RANK.get(x["status"], 3), ORDER.index(x["id"]) if x["id"] in ORDER else 99, x["id"]))
    return out


def readme_table(devs):
    rows = []
    for screen, title in GROUPS:
        rows += ["", f"### {title}", "", "| Node | Aufgabe | Hardware | Status | Basis-Topic |", "| --- | --- | --- | --- | --- |"]
        rows += [f"| [{d['name']}](firmware/{d['id']}/README.md) | {d['task']} | {d['hardware']} | {d['status']} | `{d['topic']}` |"
                 for d in devs if d["screen"] == screen]
    return "\n".join(rows) + "\n"


def cards(devs):
    return "\n\n".join(f"### {title}\n\n" + grid([d for d in devs if d["screen"] == screen], screen)
                       for screen, title in GROUPS)


def grid(devs, screen):
    out = ['<div class="nodes screens">' if screen else '<div class="nodes">']
    for d in devs:
        pic = d["panel"] or d["shot"]
        img = f'<img src="{pic}" alt="" loading="lazy">' if pic else ""
        mock = f'<a href="{d["mockup"]}">Mockup</a>' if d["mockup"] else ""
        out.append(f'<div class="node">{img}<h3>{d["name"]}</h3><div class="hw">{d["hardware"]}</div>'
                   f'<p>{d["task"]}</p><div class="links"><span class="st st-{RANK.get(d["status"], 3)}">{d["status"]}</span>'
                   f'<a href="geraete/{d["id"]}.html">Doku</a>{mock}</div></div>')
    out.append("</div>")
    return "\n".join(out)


def fill(path, block):
    text = path.read_text(encoding="utf-8")
    i, j = text.index(START) + len(START), text.index(END)
    return text, text[:i] + "\n" + block + "\n" + text[j:]


def main():
    devs = load()
    stale = []
    for path, block in ((ROOT / "README.md", readme_table(devs)), (ROOT / "docs" / "index.md", cards(devs))):
        old, new = fill(path, block)
        if old != new:
            stale.append(path.relative_to(ROOT).as_posix())
            if "--check" not in sys.argv:
                path.write_text(new, encoding="utf-8")
    if "--check" in sys.argv and stale:
        print("device lists out of date, run python3 tools/docs/devices.py:", ", ".join(stale))
        sys.exit(1)
    print(f"{len(devs)} devices" + (f", updated {', '.join(stale)}" if stale and "--check" not in sys.argv else ""))


if __name__ == "__main__":
    main()
