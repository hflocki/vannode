#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
# GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
# See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).
"""Screenshots of the mockups (docs/mockups) for the website, in the dark theme.

Usage (in a venv):
    python3 -m venv .venv && source .venv/bin/activate
    pip install -r tools/docs/requirements.txt && playwright install chromium
    python3 tools/docs/screens.py

Writes docs/bilder/geraete/<device>.png (phone size, one per mockup) and
docs/bilder/startseite.png (display web page, desktop size). Run again after
tools/mockups/make_mockups.py when a web UI changed.
"""
from pathlib import Path

from playwright.sync_api import sync_playwright

ROOT = Path(__file__).resolve().parents[2]
MOCK = ROOT / "docs" / "mockups"
OUT = ROOT / "docs" / "bilder"
# Drop the "mockup with sample data" banner, it is not part of the device page
HIDE_BANNER = """() => {
  let hit = null;  // deepest element whose text starts with the banner text
  for (const el of document.querySelectorAll('body *')) {
    if (/^(Mockup|Vorschau) mit Beispieldaten/.test(el.textContent.trim())) hit = el;
  }
  if (hit) (hit.tagName === 'B' || hit.tagName === 'SPAN' ? hit.parentElement : hit).remove();
}"""


def shot(browser, page_file, out, width, height):
    page = browser.new_page(viewport={"width": width, "height": height}, color_scheme="dark")
    page.goto(page_file.as_uri())
    page.wait_for_timeout(1200)
    page.evaluate(HIDE_BANNER)
    page.wait_for_timeout(200)
    page.screenshot(path=str(out))
    page.close()


def main():
    (OUT / "geraete").mkdir(parents=True, exist_ok=True)
    with sync_playwright() as p:
        browser = p.chromium.launch()
        for f in sorted(MOCK.glob("*.html")):
            if f.stem in ("index", "template"):
                continue
            shot(browser, f, OUT / "geraete" / f"{f.stem}.png", 390, 760)
            print("bilder/geraete/" + f.stem + ".png")
        shot(browser, MOCK / "display.html", OUT / "startseite.png", 1100, 680)
        print("bilder/startseite.png")
        browser.close()


if __name__ == "__main__":
    main()
