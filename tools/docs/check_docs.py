#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
# GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
# See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).
"""Check the documentation against docs/DOKU-STANDARD.md.

Usage: check_docs.py [--strict]

1. Every device README (firmware/<device>/README.md) that carries the marker
   "<!-- vannode-doc: device -->" must follow the device layout: title form, safety
   note, fact sheet rows, required sections in the fixed order, no central-only sections,
   base topic documented in docs/TOPICS.md.
2. Every relative link in every Markdown file of the repo must point to an existing file.

Without --strict, READMEs without the marker are only listed (migration in progress).
With --strict they are errors. Exit code 1 on any error. Standard library only.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MARKER = "<!-- vannode-doc: device -->"

# Fixed order of the level-2 sections; True = required
SECTIONS = [
    ("Funktionen", True),
    ("Hardware", True),
    ("Einrichten", True),
    ("Bedienung", False),
    ("MQTT", True),
    ("Fehlersuche", False),
    ("Selbst bauen", True),
    ("Technik", False),
    ("Lizenz", True),
]
# Topics that live in one central place only (docs/betrieb.md, docs/einrichten.md, ...)
CENTRAL = re.compile(
    r"sicheres.*update|updates ohne usb|aussperren|web-login|fertige firmware|^versionen$|sprache der webseite",
    re.I,
)
FACTS = ["Hardware", "Status", "Basis-Topic", "Setup-WLAN", "Mockup", "Versionen"]
STATUS = {"stabil", "im Test", "experimentell"}
# Every release target of a device (build.yml matrix) must show up in its fact sheet "Hardware"
TARGET_WORDS = {
    "esp32": ["ESP32"], "esp32c3": ["C3"], "esp32s3": ["S3", "4848S040"], "esp32s3-7": ["8048S070", "7″"],
    "esp8266": ["ESP8266"], "atoms3": ["AtomS3"], "core2": ["Core2"],
}


def build_targets():
    """device -> set of release targets from .github/workflows/build.yml."""
    wf = (ROOT / ".github" / "workflows" / "build.yml").read_text(encoding="utf-8")
    out = {}
    for m in re.finditer(r"- device: (\S+)\n((?:[ \t]+\w+:.*\n)+)", wf):
        t = re.search(r"target: (\S+)", m.group(2))
        if t:
            out.setdefault(m.group(1), set()).add(t.group(1))
    return out

SKIP_DIRS = {".git", "_local", "node_modules", "mockups", "microlink", "OpenMQTTGateway", ".venv", "_vorlagen", "geraete", "build"}
LINK = re.compile(r"(?<!!)\[[^\]]*\]\(([^)\s]+)(?:\s+\"[^\"]*\")?\)|!\[[^\]]*\]\(([^)\s]+)\)")
FENCE = re.compile(r"^(```|~~~)")


def device_dirs():
    for d in sorted((ROOT / "firmware").iterdir()):
        if d.is_dir() and d.name != "_common" and (d / "README.md").exists():
            yield d


def strip_code(text):
    """Text without fenced code blocks and inline code (links in code are not links)."""
    out, fenced = [], False
    for line in text.splitlines():
        if FENCE.match(line.strip()):
            fenced = not fenced
            out.append("")
            continue
        out.append("" if fenced else re.sub(r"`[^`]*`", "", line))
    return "\n".join(out)


def check_device(readme, topics, errors):
    rel = readme.relative_to(ROOT)
    text = readme.read_text(encoding="utf-8")
    plain = strip_code(text)
    lines = plain.splitlines()
    err = lambda msg: errors.append(f"{rel}: {msg}")

    h1 = next((l for l in lines if l.startswith("# ")), "")
    if not re.match(r"^# \S.*-Node – \S", h1):
        err(f"title must look like '# <Name>-Node – <short text>', is '{h1}'")

    first_h2 = next((i for i, l in enumerate(lines) if l.startswith("## ")), len(lines))
    head = "\n".join(lines[:first_h2])
    if "**Achtung:**" not in head:
        err("safety note '> **Achtung:** …' missing before the first section")

    facts = dict(re.findall(r"^\|\s*\*\*([^*]+)\*\*\s*\|\s*(.*?)\s*\|\s*$", head, re.M))
    found = [k for k in facts if k in FACTS]
    if found != FACTS:
        err(f"fact sheet rows must be {FACTS} in this order, found {list(facts)}")
    dev = readme.parent.name.lstrip("_")
    for target in sorted(build_targets().get(dev, ())):
        words = TARGET_WORDS.get(target)
        if words and not any(w in facts.get("Hardware", "") for w in words):
            err(f"build.yml builds target '{target}', but the fact sheet 'Hardware' does not name it ({' / '.join(words)})")
    if "Status" in facts and facts["Status"] not in STATUS:
        err(f"Status must be one of {sorted(STATUS)}, is '{facts['Status']}'")
    m = re.search(r"`(camper/[^`]+)`", text.split("\n## ", 1)[0])
    if not m:
        err("Basis-Topic `camper/<device>` missing in the fact sheet")
    elif m.group(1) not in topics:
        err(f"Basis-Topic {m.group(1)} not found in docs/TOPICS.md")

    h2 = [l[3:].strip() for l in lines if l.startswith("## ")]
    order = [name for name, _ in SECTIONS]
    for title in h2:
        if CENTRAL.search(title):
            err(f"section '## {title}' belongs in a central page (docs/DOKU-STANDARD.md, part 2)")
        elif title not in order:
            err(f"unknown section '## {title}' (allowed: {', '.join(order)}; use ### below them)")
    known = [t for t in h2 if t in order]
    if known != sorted(known, key=order.index) or len(known) != len(set(known)):
        err(f"sections out of order or duplicated: {known}")
    for name, required in SECTIONS:
        if required and name not in h2:
            err(f"required section '## {name}' missing")


def slug_set(md, cache={}):
    """GitHub-style anchors of all headings of a Markdown file."""
    if md not in cache:
        seen, out = {}, set()
        fenced = False
        for line in md.read_text(encoding="utf-8").splitlines():
            if FENCE.match(line.strip()):
                fenced = not fenced
            m = None if fenced else re.match(r"^#{1,6}\s+(.*?)\s*#*\s*$", line)
            if not m:
                continue
            text = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", m.group(1))
            s = re.sub(r"[^\w\- ]", "", text.lower().replace("`", "")).replace(" ", "-")
            n = seen.get(s, 0)
            seen[s] = n + 1
            out.add(s if n == 0 else f"{s}-{n}")
        cache[md] = out
    return cache[md]


def check_links(errors):
    count = 0
    for md in sorted(ROOT.rglob("*.md")):
        if any(p in SKIP_DIRS for p in md.relative_to(ROOT).parts):
            continue
        for n, line in enumerate(strip_code(md.read_text(encoding="utf-8")).splitlines(), 1):
            for a, b in LINK.findall(line):
                target = (a or b).strip("<>")
                if re.match(r"^[a-z][a-z0-9+.-]*:", target, re.I) or target.startswith(("#", "{{", "/")):
                    continue
                path, _, anchor = target.partition("#")
                path = path.split("?", 1)[0]
                if not path:
                    if anchor and md.suffix == ".md" and anchor.lower() not in slug_set(md) and "<a" not in md.read_text(encoding="utf-8"):
                        errors.append(f"{md.relative_to(ROOT)}:{n}: unknown anchor '#{anchor}'")
                    continue
                count += 1
                dest = (md.parent / path).resolve()
                if dest.is_relative_to(ROOT / "docs" / "geraete"):
                    continue  # generated in CI by tools/docs/site.py
                if not dest.exists():
                    # Pages served by the site only (flasher.html, mockups) exist as .md or in docs/
                    alt = dest.with_suffix(".md") if dest.suffix == ".html" else None
                    if not (alt and alt.exists()):
                        errors.append(f"{md.relative_to(ROOT)}:{n}: broken link '{target}'")
                        continue
                    dest = alt
                if anchor and dest.suffix == ".md" and anchor.lower() not in slug_set(dest):
                    errors.append(f"{md.relative_to(ROOT)}:{n}: unknown anchor '{target}'")
    return count


def main():
    strict = "--strict" in sys.argv[1:]
    topics = (ROOT / "docs" / "TOPICS.md").read_text(encoding="utf-8")
    errors, todo, done = [], [], []
    for d in device_dirs():
        readme = d / "README.md"
        if MARKER in readme.read_text(encoding="utf-8"):
            check_device(readme, topics, errors)
            done.append(d.name)
        else:
            todo.append(d.name)
    links = check_links(errors)

    if todo:
        msg = f"not yet on the device layout: {', '.join(todo)}"
        if strict:
            errors.append(msg)
        else:
            print("note:", msg)
    for e in errors:
        print(e)
    if errors:
        sys.exit(1)
    print(f"docs ok: {len(done)} device READMEs on the layout, {links} relative links")


if __name__ == "__main__":
    main()
