#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
# GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
# See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).
"""Build the language file of a device page: <device>-node-lang-<xx>-v<version>.json.gz.

The page in LittleFS (data/index.html.gz) is German without word lists. A language file is
uploaded next to it on the update card (firmware: langfile.h, stored as /lang.json.gz); the
page loads GET /lang.json and translates in the browser (vannode-i18n.js).

Words of language <xx> for device <dev>, later sources win:
  1. every vnI18nAdd('<xx>', {...}) block in firmware/<dev>/<sketch>/web/index.html
     (the page's own words and the shared cards, pasted in by sync_common.py)
  2. i18n/<xx>/common.json      words of the shared cards (all devices)
  3. i18n/<xx>/<dev>.json       words of this device (battery and powerstation share the page of ble:
                                ble.json counts for them too, their own file wins)
The JSON files are plain objects {"German text": "translation", ...}; "*" is a wildcard as in
vnI18nAdd. English lives in the pages (also used by the English page and the embedded pages of
display and heater); new languages go to i18n/<xx>/.

  python3 tools/web/pack_lang.py --langs                 languages with words (for CI)
  python3 tools/web/pack_lang.py en temp                 -> temp-node-lang-en-v<version>.json.gz
  python3 tools/web/pack_lang.py en temp --out f.json.gz
  python3 tools/web/pack_lang.py --check                 parse every page and JSON file (CI)

Only the Python standard library.
"""
import argparse
import gzip
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
I18N = ROOT / "i18n"
sys.path.insert(0, str(ROOT / "tools" / "web"))
sys.path.insert(0, str(ROOT / "tools" / "release"))
import pack_web  # noqa: E402
import bundle  # noqa: E402

SAME_PAGE = {"battery": "ble", "powerstation": "ble"}   # page from firmware/_common/ble/web

ESC = {"n": "\n", "t": "\t", "r": "\r", "b": "\b", "f": "\f", "v": "\v", "0": "\0"}


def _string(text: str, i: int):
    """text[i] is a quote: return (value, index after the closing quote)."""
    q, i, out = text[i], i + 1, []
    while True:
        c = text[i]
        if c == q:
            return "".join(out), i + 1
        if c == "\\":
            e = text[i + 1]
            if e == "u":
                out.append(chr(int(text[i + 2:i + 6], 16)))
                i += 6
                continue
            if e == "x":
                out.append(chr(int(text[i + 2:i + 4], 16)))
                i += 4
                continue
            if e == "\n":
                i += 2
                continue
            out.append(ESC.get(e, e))
            i += 2
            continue
        if c == "\n" and q != "`":
            raise ValueError("line break in a string")
        out.append(c)
        i += 1


def parse_object(text: str, i: int):
    """text[i] is '{' of a word list: return (dict, index after '}'). Keys and values are strings."""
    words, i, key = {}, i + 1, None
    expect = "key"
    while True:
        c = text[i]
        if c.isspace() or c == ",":
            i += 1
        elif text.startswith("//", i):
            i = text.index("\n", i)
        elif text.startswith("/*", i):
            i = text.index("*/", i) + 2
        elif c == "}":
            if expect == "value":
                raise ValueError(f"key without value: {key!r}")
            return words, i + 1
        elif c == ":" and expect == "colon":
            expect, i = "value", i + 1
        elif c in "'\"`":
            s, i = _string(text, i)
            if expect == "key":
                key, expect = s, "colon"
            elif expect == "value":
                words[key], expect = s, "key"
            else:
                raise ValueError(f"':' missing after {key!r}")
        else:
            raise ValueError(f"unexpected {text[i:i + 30]!r}")


def page_words(html: Path, lang: str) -> dict:
    text = html.read_text(encoding="utf-8")
    words = {}
    for m in pack_web.ADD.finditer(text):
        line = text[text.rfind("\n", 0, m.start()) + 1:m.start()]
        if "//" in line or line.lstrip().startswith("*"):
            continue   # mentioned in a comment
        if m.group(2) == lang:
            w, _ = parse_object(text, m.end() - 1)
            words.update(w)
    return words


def json_words(path: Path) -> dict:
    if not path.is_file():
        return {}
    d = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(d, dict) or not all(isinstance(k, str) and isinstance(v, str) for k, v in d.items()):
        raise ValueError(f"{path.relative_to(ROOT)}: must be an object of strings")
    return d


def devices() -> dict:
    """device -> its page (devices with a page in LittleFS)"""
    return {pack_web.device_of(h): h for h, _ in pack_web.pages()}


def langs() -> list:
    found = set()
    for h in devices().values():
        found.update(m.group(2) for m in pack_web.ADD.finditer(h.read_text(encoding="utf-8")))
    if I18N.is_dir():
        found.update(p.name for p in I18N.iterdir() if p.is_dir() and any(p.glob("*.json")))
    found.discard("de")
    return sorted(found)


def words_for(lang: str, dev: str) -> dict:
    words = page_words(devices()[dev], lang)
    words.update(json_words(I18N / lang / "common.json"))
    if dev in SAME_PAGE:
        words.update(json_words(I18N / lang / f"{SAME_PAGE[dev]}.json"))
    words.update(json_words(I18N / lang / f"{dev}.json"))
    return words


def build(lang: str, dev: str) -> bytes:
    doc = {"lang": lang, "dev": dev, "ver": bundle.version(dev), "words": words_for(lang, dev)}
    data = json.dumps(doc, ensure_ascii=False, separators=(",", ":"), sort_keys=True).encode("utf-8")
    return gzip.compress(data, compresslevel=9, mtime=0)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("lang", nargs="?", help="language code, e.g. en, fr, nl")
    ap.add_argument("device", nargs="?", help="device folder, e.g. temp")
    ap.add_argument("--out", help="output file (default <device>-node-lang-<lang>-v<version>.json.gz)")
    ap.add_argument("--langs", action="store_true", help="print the languages with words, one per line")
    ap.add_argument("--check", action="store_true", help="parse every page and i18n/ file")
    args = ap.parse_args()

    if args.langs:
        print("\n".join(langs()))
        return 0
    if args.check:
        bad = 0
        for lang in langs():
            for dev in devices():
                try:
                    n = len(words_for(lang, dev))
                except (ValueError, IndexError, json.JSONDecodeError) as e:
                    print(f"{lang}/{dev}: {e}")
                    bad += 1
                    continue
                if n == 0:
                    print(f"{lang}/{dev}: no words")
                elif lang != "en":
                    # English in the page is the complete list; missing words stay German
                    miss = sorted(set(words_for("en", dev)) - set(words_for(lang, dev)))
                    if miss:
                        print(f"{lang}/{dev}: {len(miss)} not translated, e.g. {miss[0]!r}")
        if I18N.is_dir():
            for p in I18N.glob("*/*.json"):
                if p.stem != "common" and p.stem not in devices():
                    print(f"{p.relative_to(ROOT)}: unknown device")
                    bad += 1
        print("language files ok" if not bad else f"{bad} error(s)")
        return 1 if bad else 0
    if not re.fullmatch(r"[a-z]{2,3}", args.lang or "") or args.lang == "de" or not args.device:
        ap.error("needs a language code (not de) and a device")
    if args.device not in devices():
        print(f"no web page with data/ folder: {args.device}")
        return 1
    data = build(args.lang, args.device)
    out = Path(args.out or f"{args.device}-node-lang-{args.lang}-v{bundle.version(args.device)}.json.gz")
    out.write_bytes(data)
    print(f"packed ({args.lang}): {out} ({len(data)} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
