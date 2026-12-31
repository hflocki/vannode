#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
# GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
# See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).
"""Draw docs/bilder/vannode-camper.svg: the nodes in a camper, the display in the middle.

Usage: graphic.py   (standard library only; add a new node to NODES and run again)
"""
from pathlib import Path

W, H = 1000, 600
ACC, OK, WARN, BLUE, INK, INK2, MUTE, CARD, LINE, BG = "#4DA3F0", "#46B97C", "#E5A23B", "#8AB4F8", "#E7ECF0", "#B4BEC8", "#8B98A5", "#151B21", "#2F3A45", "#0D1115"
DX, DY = 440, 245  # display centre

def icon(kind, x, y, c):
    s = f'stroke="{c}" stroke-width="2" fill="none" stroke-linecap="round" stroke-linejoin="round"'
    t = f'transform="translate({x-12},{y-12})"'
    p = {
     "drop": '<path d="M12 3c4 5 6 8 6 11a6 6 0 0 1-12 0c0-3 2-6 6-11z"/>',
     "thermo": '<path d="M10 4a2 2 0 0 1 4 0v9a4 4 0 1 1-4 0z"/><path d="M12 9v7"/>',
     "switch": '<rect x="3" y="8" width="18" height="8" rx="4"/><circle cx="16" cy="12" r="2"/>',
     "bt": '<path d="M7 7l10 10-5 4V3l5 4L7 17"/>',
     "battery": '<rect x="3" y="7" width="16" height="10" rx="2"/><path d="M21 10v4M7 10v4M11 10v4"/>',
     "bolt": '<path d="M13 2L5 14h6l-1 8 8-12h-6z"/>',
     "flame": '<path d="M12 3c1 4 5 5 5 10a5 5 0 0 1-10 0c0-3 2-4 2-6 2 1 3 2 3 4 1-2 1-5 0-8z"/>',
     "radiator": '<path d="M5 6v12M9 6v12M13 6v12M17 6v12M3 18h18M3 6h18"/>',
     "fan": '<circle cx="12" cy="12" r="1.5"/><path d="M12 10c-1-4 1-7 3-6 2 1 0 4-3 6zM14 13c4 0 6 2 5 4-1 2-4 0-5-4zM10 13c-3 3-6 3-6 1 0-2 3-2 6-1z"/>',
     "level": '<rect x="2" y="9" width="20" height="6" rx="3"/><circle cx="12" cy="12" r="1.5"/><path d="M9 9v6M15 9v6"/>',
     "van": '<path d="M2 16V7h11l5 4h2l2 2v3h-2M7 16h8"/><circle cx="5" cy="16.5" r="2"/><circle cx="17.5" cy="16.5" r="2"/>',
    "antenna": '<path d="M12 12v9M8 21h8"/><circle cx="12" cy="10" r="2"/><path d="M7 5a7 7 0 0 0 0 10M17 5a7 7 0 0 1 0 10"/>',
    }[kind]
    return f'<g {t} {s}>{p}</g>'

NODES = [  # name, x, y, icon, colour
 ("maxxfan", 290, 95, "fan", WARN), ("ble", 590, 95, "bt", ACC),
 ("heater", 165, 200, "flame", WARN), ("alde", 165, 320, "radiator", WARN), ("inetx", 232, 262, "flame", WARN),
 ("temp", 300, 205, "thermo", OK), ("omg", 300, 320, "antenna", ACC),
 ("io", 610, 205, "switch", OK), ("powerstation", 610, 320, "bolt", ACC),
 ("tanklevel", 380, 390, "drop", OK), ("battery", 520, 390, "battery", ACC),
 ("level", 780, 350, "level", OK), ("can", 775, 260, "van", OK),
]

o = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" role="img" aria-label="VanNode im Camper: das Display in der Mitte, die Nodes drumherum, alle über MQTT verbunden" font-family="-apple-system,BlinkMacSystemFont,Segoe UI,Roboto,Helvetica,Arial,sans-serif">',
     f'<rect width="{W}" height="{H}" rx="22" fill="{BG}"/>',
     '<defs><radialGradient id="glow"><stop offset="0" stop-color="#4DA3F0" stop-opacity=".35"/><stop offset="1" stop-color="#4DA3F0" stop-opacity="0"/></radialGradient></defs>']
# ground and van
o.append(f'<path d="M30 452H970" stroke="{LINE}" stroke-width="2" stroke-dasharray="2 8" stroke-linecap="round"/>')
o.append(f'<path d="M70 410V150q0-30 30-30h610q28 0 46 20l92 108q22 26 22 60v72q0 30-30 30H100q-30 0-30-30z" fill="#11161B" stroke="{LINE}" stroke-width="3"/>')
o.append(f'<path d="M718 152h34l76 92H718z" fill="#1C242C" stroke="{LINE}" stroke-width="2"/>')
o.append(f'<path d="M690 140V430" stroke="{LINE}" stroke-width="2"/>')
for wx in (215, 735):
    o.append(f'<circle cx="{wx}" cy="440" r="38" fill="{BG}" stroke="{LINE}" stroke-width="3"/><circle cx="{wx}" cy="440" r="14" fill="#1C242C" stroke="{LINE}" stroke-width="2"/>')
# links
def edge(x, y):
    # point where the line from the node to the display centre meets the display frame
    dx, dy = x - DX, y - DY
    k = min(84 / abs(dx) if dx else 9e9, 59 / abs(dy) if dy else 9e9)
    return DX + dx * k, DY + dy * k

for n, x, y, ic, c in NODES:
    ex, ey = edge(x, y)
    mx, my = (x + ex) / 2, (y + ey) / 2 - 12
    o.append(f'<path d="M{x} {y}Q{mx:.0f} {my:.0f} {ex:.0f} {ey:.0f}" stroke="{c}" stroke-opacity=".45" stroke-width="2" fill="none" stroke-dasharray="4 6"/>')
# pocket outside, link through the air
o.append(f'<path d="M905 295Q860 205 {DX+84} {DY-14}" stroke="{OK}" stroke-opacity=".45" stroke-width="2" fill="none" stroke-dasharray="4 6"/>')
# display
o.append(f'<circle cx="{DX}" cy="{DY}" r="120" fill="url(#glow)"/>')
o.append(f'<rect x="{DX-80}" y="{DY-55}" width="160" height="110" rx="12" fill="{CARD}" stroke="{ACC}" stroke-width="3"/>')
cols = [OK, WARN, ACC, OK, ACC, WARN]
for i, c in enumerate(cols):
    tx, ty = DX - 68 + (i % 3) * 46, DY - 43 + (i // 3) * 44
    o.append(f'<rect x="{tx}" y="{ty}" width="40" height="38" rx="6" fill="#1C242C"/><circle cx="{tx+11}" cy="{ty+11}" r="5" fill="{c}"/><rect x="{tx+7}" y="{ty+22}" width="24" height="5" rx="2.5" fill="{INK2}" opacity=".7"/>')
o.append(f'<rect x="{DX-78}" y="{DY+64}" width="156" height="40" rx="8" fill="#11161B"/>')
o.append(f'<text x="{DX}" y="{DY+80}" text-anchor="middle" font-size="16" font-weight="650" fill="{INK}">display</text>')
o.append(f'<text x="{DX}" y="{DY+98}" text-anchor="middle" font-size="12" fill="{MUTE}">zeigt und steuert alles</text>')
# nodes
for n, x, y, ic, c in NODES:
    o.append(f'<circle cx="{x}" cy="{y}" r="26" fill="{CARD}" stroke="{c}" stroke-width="2.5"/>' + icon(ic, x, y, c))
    o.append(f'<text x="{x}" y="{y+44}" text-anchor="middle" font-size="14" font-weight="600" fill="{INK2}">{n}</text>')
# pocket device
o.append(f'<rect x="905" y="270" width="52" height="64" rx="9" fill="{CARD}" stroke="{OK}" stroke-width="2.5"/><rect x="913" y="279" width="36" height="34" rx="4" fill="#1C242C"/><circle cx="931" cy="296" r="6" fill="none" stroke="{OK}" stroke-width="2"/><circle cx="931" cy="323" r="3" fill="{OK}"/>')
o.append(f'<text x="931" y="356" text-anchor="middle" font-size="14" font-weight="600" fill="{INK2}">pocket</text>')
# MQTT label
o.append(f'<rect x="{DX-34}" y="{DY-92}" width="68" height="22" rx="11" fill="#1C242C" stroke="{LINE}"/><text x="{DX}" y="{DY-77}" text-anchor="middle" font-size="12" font-weight="600" fill="{ACC}">MQTT</text>')
# claim
o.append(f'<text x="{W/2}" y="525" text-anchor="middle" font-size="24" font-weight="650" fill="{INK}">Du brauchst nicht alle. Fang mit einem an – jeder funktioniert auch allein.</text>')
o.append(f'<text x="{W/2}" y="556" text-anchor="middle" font-size="15" fill="{MUTE}">Jeder Node hat seine eigene Webseite. Über MQTT spielen sie zusammen – lokal, ohne Cloud.</text>')
# legend
for i, (c, t) in enumerate([(OK, "Sensoren &amp; Schalten"), (WARN, "Klima"), (ACC, "Bluetooth &amp; Energie")]):
    lx = (40, 200, 290)[i]
    o.append(f'<circle cx="{lx}" cy="40" r="6" fill="{c}"/><text x="{lx+14}" y="45" font-size="13" fill="{MUTE}">{t}</text>')
o.append('</svg>')
(Path(__file__).resolve().parents[2] / 'docs' / 'bilder' / 'vannode-camper.svg').write_text('\n'.join(o) + '\n')
