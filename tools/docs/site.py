#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
# GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
# See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).
"""Put the device READMEs on the website (docs/DOKU-STANDARD.md, part 6).

Usage: site.py [--out docs/geraete] [--docs]

Writes one page per device (firmware/<device>/README.md -> <out>/<device>.md) and an
overview <out>/index.md built from the fact sheets. Relative links are rewritten:
Markdown pages under docs/ become site pages (.html), everything else points to the
file on GitHub. With --docs the pages in docs/ get the same treatment in place (links to
the device READMEs, the repo README or other repo files). Runs in the Pages workflow;
the output folder is git-ignored, --docs changes tracked files and is meant for CI only.
Standard library only.
"""
import argparse
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
REPO = "https://github.com/hflocki/vannode"
MARKER = "<!-- vannode-doc: device -->"
LINK = re.compile(r"(!?)\[([^\]]*)\]\(([^)\s]+)\)")
ORDER = ["tanklevel", "temp", "io", "ble", "battery", "ecoflow", "heater", "alde",
         "maxxfan", "level", "omg", "display", "pocket"]


def excluded():
    """Files listed under exclude: in docs/_config.yml (not on the site)."""
    cfg = (ROOT / "docs" / "_config.yml").read_text(encoding="utf-8")
    m = re.search(r"^exclude:\n((?:\s+-.*\n?)+)", cfg, re.M)
    return {l.strip()[1:].strip() for l in m.group(1).splitlines()} if m else set()


def rewrite(text, src_dir, top):
    """Rewrite relative links of a file in src_dir for a site page; top = path to the site root."""
    skip = excluded()

    def fix(m):
        bang, label, target = m.groups()
        if re.match(r"^[a-z][a-z0-9+.-]*:", target, re.I) or target.startswith(("#", "/")):
            return m.group(0)
        path, _, anchor = target.partition("#")
        anchor = "#" + anchor if anchor else ""
        dest = (src_dir / path).resolve()
        try:
            rel = dest.relative_to(ROOT).as_posix()
        except ValueError:
            return m.group(0)
        parts = rel.split("/")
        if parts[0] == "firmware" and len(parts) >= 2 and (
                rel.endswith("/README.md") and len(parts) == 3 or len(parts) == 2 and dest.is_dir()):
            dev = parts[1]
            if not dev.startswith("_") and (ROOT / "firmware" / dev / "README.md").exists():
                return f"{bang}[{label}]({top}geraete/{dev}.html{anchor})"
        if rel == "README.md" and anchor == "#geräte":
            return f"{bang}[{label}]({top}geraete/index.html)"
        site = rel[len("docs/"):] if rel.startswith("docs/") else None
        if site and site not in skip and site.endswith(".md"):
            page = Path(site).with_suffix(".html").as_posix()
            return f"{bang}[{label}]({top}{page}{anchor})"
        if site and site not in skip and dest.exists():
            return f"{bang}[{label}]({top}{site}{anchor})"
        kind = "raw/main" if bang else ("tree/main" if dest.is_dir() else "blob/main")
        return f"{bang}[{label}]({REPO}/{kind}/{rel}{anchor})"
    out, fenced = [], False
    for line in text.splitlines():
        if line.strip().startswith(("```", "~~~")):
            fenced = not fenced
        out.append(line if fenced else LINK.sub(fix, line))
    return "\n".join(out) + "\n"


def facts(text):
    head = text.split("\n## ", 1)[0]
    rows = dict(re.findall(r"^\|\s*\*\*([^*]+)\*\*\s*\|\s*(.*?)\s*\|\s*$", head, re.M))
    title = next((l[2:].strip() for l in text.splitlines() if l.startswith("# ")), "")
    return title, rows


def readme_table():
    """Fallback until a device has its fact sheet: hardware and task from the README table."""
    rows = {}
    for line in (ROOT / "README.md").read_text(encoding="utf-8").splitlines():
        m = re.match(r"^\|\s*\[`firmware/([\w-]+)`\]\([^)]*\)\s*\|\s*(.*?)\s*\|\s*(.*?)\s*\|", line)
        if m:
            task = re.sub(r"\*\*[^*]+\*\*:\s*", "", m.group(3))
            task = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", task)
            task = re.split(r";|, (?:gleicher|in Entwicklung|basiert)| \(basiert", task)[0].strip()
            task = re.split(r" – |: ", task)[0]
            if len(task) > 70 and len(task.split(" (")[0]) >= 15:
                task = task.split(" (")[0]
            rows[m.group(1)] = (m.group(2), task)
    return rows


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default="docs/geraete")
    ap.add_argument("--docs", action="store_true",
                    help="also rewrite links leaving docs/ in docs/*.md in place (CI only)")
    args = ap.parse_args()
    out = (ROOT / args.out).resolve()
    if args.docs:
        for md in sorted((ROOT / "docs").glob("*.md")):
            if md.name not in excluded():
                md.write_text(rewrite(md.read_text(encoding="utf-8"), md.parent, ""), encoding="utf-8")
    out.mkdir(parents=True, exist_ok=True)
    devices = [d for d in (ROOT / "firmware").iterdir()
               if d.is_dir() and not d.name.startswith("_") and (d / "README.md").exists()]
    rank = {"stabil": 0, "im Test": 1, "experimentell": 2}

    def status(d):
        return rank.get(facts((d / "README.md").read_text(encoding="utf-8"))[1].get("Status", ""), 3)
    # stable devices first, then in the usual order
    devices.sort(key=lambda d: (status(d), ORDER.index(d.name) if d.name in ORDER else 99, d.name))

    rows, fallback = [], readme_table()
    for d in devices:
        text = (d / "README.md").read_text(encoding="utf-8")
        title, f = facts(text)
        short = title.split(" – ", 1)[-1] if " – " in title else ""
        body = rewrite(text, d, "../")
        page = (f"---\ntitle: {title.split(' – ')[0]}\n---\n\n"
                f"<a class=\"back\" href=\"index.html\">← Alle Geräte</a>\n\n"
                "{% raw %}\n" + body + "{% endraw %}\n\n"
                f"[Diese Seite auf GitHub]({REPO}/blob/main/firmware/{d.name}/README.md)\n")
        (out / f"{d.name}.md").write_text(page, encoding="utf-8")
        hw = f.get("Hardware") or fallback.get(d.name, ("", ""))[0]
        short = short or fallback.get(d.name, ("", ""))[1]
        status = f.get("Status", "") if MARKER in text else ""
        rows.append(f"| [{title.split(' – ')[0]}]({d.name}.html) | {short} | {hw} | {status} |")

    index = ("---\ntitle: Geräte\n---\n\n# Geräte\n\n"
             "Du brauchst nicht alle – jedes Gerät funktioniert auch allein. "
             "Die Tabelle nennt die Hauptbauteile; Teile, Pins und Verdrahtung stehen auf der Seite des Geräts.\n\n"
             "| Gerät | Aufgabe | Hardware | Status |\n| --- | --- | --- | --- |\n"
             + "\n".join(rows) + "\n")
    (out / "index.md").write_text(index, encoding="utf-8")
    print(f"{len(rows)} device pages in {out}")


if __name__ == "__main__":
    main()
