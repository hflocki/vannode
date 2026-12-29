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
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import devices  # noqa: E402  (fact sheets, sorting)

ROOT = Path(__file__).resolve().parents[2]
REPO = "https://github.com/hflocki/vannode"
MARKER = "<!-- vannode-doc: device -->"
LINK = re.compile(r"(!?)\[([^\]]*)\]\(([^)\s]+)\)")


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
        if parts[0] == "firmware" and len(parts) == 4 and parts[2] == "doku" and rel.endswith(".md"):
            return f"{bang}[{label}]({top}geraete/{parts[1]}/{parts[3][:-3]}.html{anchor})"
        if rel == "README.md" and anchor == "#nodes":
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


def page(title, back, body, github):
    return (f"---\ntitle: {title}\n---\n\n{back}\n\n" "{% raw %}\n" + body + "{% endraw %}\n\n"
            f"[Diese Seite auf GitHub]({REPO}/blob/main/{github})\n")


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

    rows = {True: [], False: []}   # displays, all other nodes
    for d in devices.load():
        src = ROOT / "firmware" / d["id"]
        body = rewrite((src / "README.md").read_text(encoding="utf-8"), src, "../")
        if d["shot"]:
            # screenshot of the web UI next to the fact sheet
            m = re.search(r"^\| \*\*Versionen\*\* \|.*\n", body, re.M)
            img = f'\n<img class="shot" src="../{d["shot"]}" alt="Web-Oberfläche von {d["name"]} (Mockup)">\n'
            body = body[:m.end()] + img + body[m.end():] if m else body
        (out / f"{d['id']}.md").write_text(
            page(d["name"], '<a class="back" href="index.html">← Alle Nodes</a>', body,
                 f"firmware/{d['id']}/README.md"), encoding="utf-8")
        for sub in sorted((src / "doku").glob("*.md")):
            (out / d["id"]).mkdir(exist_ok=True)
            text = sub.read_text(encoding="utf-8")
            title = next((l[2:].strip() for l in text.splitlines() if l.startswith("# ")), sub.stem)
            (out / d["id"] / f"{sub.stem}.md").write_text(
                page(title, f'<a class="back" href="../{d["id"]}.html">← {d["name"]}</a>',
                     rewrite(text, sub.parent, "../../"), f"firmware/{d['id']}/doku/{sub.name}"), encoding="utf-8")
        rows[d["screen"]].append(f"| [{d['name']}]({d['id']}.html) | {d['task']} | {d['hardware']} | {d['status']} |")

    index = ("---\ntitle: Nodes\n---\n\n# Nodes\n\n"
             "Du brauchst nicht alle – jeder Node funktioniert auch allein. "
             "Die Tabellen nennen die Hauptbauteile; Teile, Pins und Verdrahtung stehen auf der Seite des Nodes.\n"
             + "".join(f"\n## {title}\n\n| Node | Aufgabe | Hardware | Status |\n| --- | --- | --- | --- |\n"
                       + "\n".join(rows[screen]) + "\n" for screen, title in devices.GROUPS))
    (out / "index.md").write_text(index, encoding="utf-8")
    print(f"{sum(map(len, rows.values()))} node pages in {out}")


if __name__ == "__main__":
    main()
