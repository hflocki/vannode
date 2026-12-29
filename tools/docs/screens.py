#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
# GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
# See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).
"""Screenshots of the mockups (docs/mockups) for the website and the device READMEs, dark theme.

Usage (in a venv):
    python3 -m venv .venv && source .venv/bin/activate
    pip install -r tools/docs/requirements.txt && playwright install chromium
    python3 tools/docs/screens.py              # all pictures
    python3 tools/docs/screens.py temp level   # only these devices

Writes docs/bilder/geraete/<device>.png (phone size, one per mockup), docs/bilder/startseite.png
(display web page, desktop size) and the pictures of the web pages in the device READMEs (README
below). Run again after tools/mockups/make_mockups.py when a web UI changed. The pictures of the
display panel (firmware/display/docs/display-*.png) come from tools/panel/panel.py.
"""
import sys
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


# README pictures: device -> [(file below firmware/, tab, settings posted before, full page)]
TANK = "tanklevel/images/tab-"
ALL = {"water_enabled": True, "gas_enabled": True, "grey_enabled": True, "black_enabled": True}
README = {
    "tanklevel": [
        (TANK + "live.png", "live", {**ALL, "grey_enabled": False, "black_enabled": False}, False),
        (TANK + "live-all.png", "live", ALL, False),
        (TANK + "live-water-only.png", "live", {**ALL, "gas_enabled": False, "grey_enabled": False, "black_enabled": False}, False),
        (TANK + "live-gas-only.png", "live", {**ALL, "water_enabled": False, "grey_enabled": False, "black_enabled": False}, False),
        (TANK + "water.png", "tanks:water", ALL, True),
        (TANK + "gas.png", "tanks:gas", ALL, True),
        (TANK + "grey.png", "tanks:grey", {**ALL, "grey_type": 0}, True),
        (TANK + "grey-fl.png", "tanks:grey", {**ALL, "grey_type": 1}, True),
        (TANK + "net.png", "net", ALL, True),
        (TANK + "simarine.png", "tanks:water", {**ALL, "fresh_type": 4}, True)],
    "temp": [(f"temp/images/tab-{t}.png", t, None, True) for t in ("live", "sensors", "net")],
    "level": [(f"level/docs/web-{t}.png", t, None, True) for t in ("live", "vehicle", "tare")],
    "heater": [(f"heater/docs/mockup/ui-{t}.png", t, None, t != "sys") for t in ("heat", "timer", "net", "sys")],
}
# display web page: file -> page id
DISPLAY = {"web-overview.png": "overview", "web-heizung.png": "heater", "web-eigene-seite.png": "p0"}


def open_page(browser, name, width, height, scale):
    page = browser.new_page(viewport={"width": width, "height": height}, device_scale_factor=scale, color_scheme="dark")
    page.goto((MOCK / f"{name}.html").as_uri())
    page.wait_for_timeout(900)
    return page


def readme(browser, name):
    for out, tab, cfg, full in README.get(name, []):
        page = open_page(browser, name, 390, 844, 2)
        if cfg:
            page.evaluate("async c => { await postConfig(c); await loadSetup(); }", cfg)
        tab, _, tank = tab.partition(":")
        page.evaluate("t => document.querySelector(`.tab[data-tab=${t}]`).click()", tab)
        if tank:   # page below the tab "Tanks"
            page.evaluate("t => document.querySelector(`[data-tank=${t}]`).click()", tank)
        page.wait_for_timeout(1200)
        page.evaluate(HIDE_BANNER)
        page.wait_for_timeout(200)
        page.screenshot(path=str(ROOT / "firmware" / out), full_page=full)
        print("firmware/" + out)
        page.close()
    if name == "display":
        for out, pid in DISPLAY.items():
            page = open_page(browser, name, 390, 844, 2)
            page.evaluate("p => go(p)", pid)
            page.wait_for_timeout(900)
            page.evaluate(HIDE_BANNER)
            page.wait_for_timeout(200)
            page.screenshot(path=str(ROOT / "firmware" / "display" / "docs" / out))
            print("firmware/display/docs/" + out)
            page.close()


def main():
    only = sys.argv[1:]
    (OUT / "geraete").mkdir(parents=True, exist_ok=True)
    with sync_playwright() as p:
        browser = p.chromium.launch()
        for f in sorted(MOCK.glob("*.html")):
            if f.stem in ("index", "template") or (only and f.stem not in only):
                continue
            shot(browser, f, OUT / "geraete" / f"{f.stem}.png", 390, 760)
            print("bilder/geraete/" + f.stem + ".png")
            readme(browser, f.stem)
        if not only or "display" in only:
            shot(browser, MOCK / "display.html", OUT / "startseite.png", 1100, 680)
            print("bilder/startseite.png")
        browser.close()


if __name__ == "__main__":
    main()
