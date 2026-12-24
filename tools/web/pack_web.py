#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
# GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
# See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).
"""Pack the web UI of every device: web/index.html -> data/index.html.gz.

The devices serve data/index.html.gz from LittleFS (uploaded in the web UI or with the
Arduino LittleFS upload). After editing web/index.html, run this script and commit both.

data/index.html.gz is the German page WITHOUT the English word lists (all vnI18nAdd(...)
blocks removed): smaller, LittleFS on the C3 boards is only 128 kB and an upload briefly
needs room for the old and the new page. The English page is a separate file, built with
--lang en (CI attaches it to every device release as <device>-node-web-en-v<version>.html.gz);
it keeps the word lists and starts in English (VN_PAGE_LANG).

  python3 tools/web/pack_web.py           pack all pages that changed
  python3 tools/web/pack_web.py temp      only these devices
  python3 tools/web/pack_web.py --check   compare only, exit code 1 if a .gz is outdated (CI)
  python3 tools/web/pack_web.py --lang en --out page-en.html.gz ble
                                          English page of one device (not stored in data/)

The check compares the unpacked content, so a .gz made with "gzip -9 -n" passes as well.
The display and the heater embed their page into the firmware instead (embed_web.py),
with both languages.
"""
import argparse
import gzip
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ADD = re.compile(r"""vnI18nAdd\(\s*(['"])(\w+)\1\s*,\s*\{""")


def _skip_braces(text: str, i: int) -> int:
    """text[i] is '{': return the index after the matching '}' (JS strings and comments aware)."""
    depth, n = 0, len(text)
    while i < n:
        c = text[i]
        if c in "'\"`":
            q, i = c, i + 1
            while i < n and text[i] != q:
                i += 2 if text[i] == "\\" else 1
        elif c == "/" and text.startswith("//", i):
            i = text.find("\n", i)
            i = n if i < 0 else i
            continue
        elif c == "/" and text.startswith("/*", i):
            i = text.find("*/", i + 2)
            i = n if i < 0 else i + 2
            continue
        elif c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
            if depth == 0:
                return i + 1
        i += 1
    raise ValueError("unbalanced braces in vnI18nAdd block")


def german(text: str) -> str:
    """Remove every vnI18nAdd('<lang>', {...}); block (the word lists) from the page."""
    out, pos = [], 0
    while True:
        m = ADD.search(text, pos)
        if not m:
            break
        end = _skip_braces(text, m.end() - 1)
        tail = re.match(r"\s*\)\s*;?[ \t]*\n?", text[end:])
        if not tail:
            raise ValueError("vnI18nAdd block without closing ')'")
        # drop the indentation in front of the call as well
        start = m.start()
        line = text.rfind("\n", 0, start) + 1
        if text[line:start].strip() == "":
            start = line
        out.append(text[pos:start])
        pos = end + tail.end()
    out.append(text[pos:])
    return "".join(out)


def english(text: str) -> str:
    """Whole page, starting in English: VN_PAGE_LANG in front of the first script."""
    tag = "<script>var VN_PAGE_LANG = 'en';</script>\n"
    i = text.find("<script")
    if i < 0:
        raise ValueError("page without <script>")
    return text[:i] + tag + text[i:]


COMMENT_LINE = re.compile(r"\n[ \t]*//[^\n]*")
INDENT = re.compile(r"\n[ \t\n]+")


def slim(text: str) -> str:
    """Drop what the browser does not need: whole-line // comments, indentation, empty lines.
    The source stays readable, only the copy on the device gets smaller."""
    return INDENT.sub("\n", COMMENT_LINE.sub("", text))


def build(src: bytes, lang: str) -> bytes:
    text = src.decode("utf-8")
    return slim(english(text) if lang == "en" else german(text)).encode("utf-8")


def pages():
    # every sketch with a data/ folder next to web/index.html
    for html in sorted(ROOT.glob("firmware/*/*/web/index.html")):
        data = html.parent.parent / "data"
        if data.is_dir():
            yield html, data / "index.html.gz"


def device_of(html: Path) -> str:
    return html.relative_to(ROOT).parts[1]


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("devices", nargs="*", help="device folders (default: all)")
    ap.add_argument("--check", action="store_true", help="compare only, do not write")
    ap.add_argument("--lang", choices=["de", "en"], default="de", help="language of the page (default de)")
    ap.add_argument("--out", help="write the page of ONE device to this file (with --lang)")
    args = ap.parse_args()

    if args.out:
        sel = [h for h, _ in pages() if device_of(h) in args.devices]
        if len(args.devices) != 1 or len(sel) != 1:
            print("--out needs exactly one device with a data/ folder")
            return 1
        packed = gzip.compress(build(sel[0].read_bytes(), args.lang), compresslevel=9, mtime=0)
        Path(args.out).write_bytes(packed)
        print(f"packed ({args.lang}): {args.out} ({len(packed)} bytes)")
        return 0
    if args.lang != "de":
        print("--lang en only together with --out (data/ always holds the German page)")
        return 1

    found = set()
    outdated = []
    for html, gz in pages():
        dev = device_of(html)
        if args.devices and dev not in args.devices:
            continue
        found.add(dev)
        src = build(html.read_bytes(), "de")
        try:
            same = gzip.decompress(gz.read_bytes()) == src
        except (OSError, EOFError):
            same = False
        if same:
            continue
        outdated.append(dev)
        if args.check:
            print(f"outdated: {gz.relative_to(ROOT)}")
            continue
        # mtime=0: identical input gives identical output (no git noise)
        packed = gzip.compress(src, compresslevel=9, mtime=0)
        gz.write_bytes(packed)
        print(f"packed: {gz.relative_to(ROOT)} ({len(src)} -> {len(packed)} bytes)")

    missing = sorted(set(args.devices) - found)
    if missing:
        print("no web page with data/ folder: " + ", ".join(missing))
        return 1
    if args.check:
        if outdated:
            print("Run: python3 tools/web/pack_web.py")
            return 1
        print("all web pages packed")
        return 0
    if not outdated:
        print("nothing to do")
    else:
        print("Bump FW_VERSION in config.h and tag: " + ", ".join(outdated))
    return 0


if __name__ == "__main__":
    sys.exit(main())
