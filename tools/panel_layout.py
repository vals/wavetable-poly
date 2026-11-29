#!/usr/bin/env python3
"""12HP fit check for the wavetable polysynth: places every panel part, checks
clearances, writes docs/panel-12hp.svg. Units mm, origin panel top-left, y down.
This file owns the panel positions; hw/kicad_pcb.py places the real KiCad footprints
at them. The part extents below are early estimates kept for the drawing: the fit of
the real footprints is checked in KiCad (hw/kicad_check.py)."""
import math, sys
from itertools import combinations
from pathlib import Path

PANEL_W, PANEL_H, RAIL = 60.6, 128.5, 10.0      # 12HP x 3U; rail keep-out top/bottom
PCB = (1.3, 10.25, 59.3, 118.25)                # 58 x 108 mm
MOUNT = [(x, y) for x in (7.5, 53.22) for y in (3.0, 125.5)]

# envelope around the shaft/bushing centre: (left, right, up, down)
POT, JACK = (5.7, 5.7, 6.0, 7.5), (4.5, 4.5, 6.0, 7.5)   # Alpha 9 mm vertical, Thonkiconn
ENC, BTN = (6.6, 6.6, 8.0, 8.0), (3.5, 3.5, 3.5, 3.5)    # EC11, 6x6 tact switch

def part(name, kind, cx, cy, ext, cap):
    l, r, u, d = ext
    return dict(name=name, kind=kind, cx=cx, cy=cy, cap=cap, fp=(cx - l, cy - u, cx + r, cy + d))

COLS, ROWS = [12.3, 30.3, 48.3], [54.0, 70.5, 87.0]
POT_NAMES = [["WAVE", "CUTOFF", "RESO"], ["ATTACK", "DECAY", "SUSTAIN"], ["RELEASE", "ENV AMT", "REVERB"]]
JACK_X, JACK_Y = [7.3, 18.8, 30.3, 41.8, 53.3], 108.0
JACK_NAMES = ["MIDI", "CV 1", "CV 2", "OUT L", "OUT R"]

parts = [part(POT_NAMES[r][c], "pot", COLS[c], ROWS[r], POT, 12.0) for r in range(3) for c in range(3)]
parts += [part(n, "jack", x, JACK_Y, JACK, 8.0) for n, x in zip(JACK_NAMES, JACK_X)]
parts += [part("SELECT", "enc", 49.0, 22.0, ENC, 13.0), part("BACK", "btn", 49.0, 38.0, BTN, 6.0)]

# 1.3" SH1106 SPI module, from Pololu's drawing for item 3760: board 35.4 x 33.5, header row
# 2.0 below its top edge, lit area 29.42 x 14.7 starting 7.35 below the top edge.
OLED_PCB = (2.55, 11.0, 37.95, 44.5)
OLED_WIN = (4.75, 16.65, 35.75, 33.85)  # panel cut-out: the lit area plus 0.8 all round, and 0.9 more at the top:
                                        # on the module in hand the picture seems to start 6.47 below the top edge
                                        # (glass at 5.25 plus a 1.22 border, measured by eye 2026-11-17), not 7.35
OLED_HDR = (11.6, 11.7, 28.9, 14.3)     # 7-pin header (through-hole), row at y = 13.0
SEED = (21.3, 47.5, 39.3, 98.5)         # rear: Daisy Seed 18 x 51, vertical
SEED_ROWS = [(x - 0.9, 48.0, x + 0.9, 98.0) for x in (22.68, 37.92)]  # 15.24 mm row spacing
PWR = (1.85, 23.6, 23.3, 33.6)          # rear: 2x5 shrouded eurorack power header (outline of the KiCad footprint)
USB_PLUG = (24.3, 22.5, 36.3, 47.5)     # rear: room for a USB plug into the Seed (USB end up)

# Panel holes, mm. Pot and jack: the thread in the makers' drawings (M7 and 6 mm) plus 0.3.
# Encoder and button are held by the board, not the panel, so their holes are looser; both
# diameters are assumed (7 mm bushing, 3.5 mm plunger): measure the parts before ordering.
HOLE = {"pot": 7.3, "jack": 6.3, "enc": 7.5, "btn": 4.5}
SLOT = (5.0, 3.2)                       # mounting slots for M3 screws
TEXT, TITLE = 1.6, 2.4                  # letter heights, mm

def labels():
    """The panel's lettering as (text, centre x, baseline y, letter height)."""
    out = [("WAVETABLE POLY", PANEL_W / 2, 6.6, TITLE)]
    for p in parts:
        out.append((p["name"], p["cx"], p["cy"] - 6.0 if p["kind"] == "jack" else p["cy"] + p["cap"] / 2 + 3.2, TEXT))
    return out

def gap(a, b):                          # rect-to-rect distance, negative = overlap
    dx, dy = max(a[0] - b[2], b[0] - a[2]), max(a[1] - b[3], b[1] - a[3])
    return math.hypot(max(dx, 0), max(dy, 0)) if max(dx, dy) > 0 else max(dx, dy)

def inside(r, box):                     # smallest margin of r inside box
    return min(r[0] - box[0], r[1] - box[1], box[2] - r[2], box[3] - r[3])

def cap_rect(p):
    h = p["cap"] / 2
    return (p["cx"] - h, p["cy"] - h, p["cx"] + h, p["cy"] + h)

checks = []                             # (description, value, minimum)
front = [(p["name"], p["fp"]) for p in parts] + [("OLED", OLED_PCB)]
through = [(p["name"], p["fp"]) for p in parts] + [("OLED hdr", OLED_HDR)]
m = min(front, key=lambda f: inside(f[1], PCB))
checks.append((f"front footprints inside PCB (worst: {m[0]})", inside(m[1], PCB), 0.5))
a, b = min(combinations(front, 2), key=lambda ab: gap(ab[0][1], ab[1][1]))
checks.append((f"front footprint spacing (worst: {a[0]} / {b[0]})", gap(a[1], b[1]), 0.5))
a, b = min(combinations(parts, 2), key=lambda ab: math.dist((ab[0]["cx"], ab[0]["cy"]), (ab[1]["cx"], ab[1]["cy"])) - (ab[0]["cap"] + ab[1]["cap"]) / 2)
checks.append((f"knob/nut finger gap (worst: {a['name']} / {b['name']})",
               math.dist((a["cx"], a["cy"]), (b["cx"], b["cy"])) - (a["cap"] + b["cap"]) / 2, 3.0))
usable = (0.5, RAIL, PANEL_W - 0.5, PANEL_H - RAIL)
m = min(parts, key=lambda p: inside(cap_rect(p), usable))
checks.append((f"knobs/nuts clear of rails and panel edge (worst: {m['name']})", inside(cap_rect(m), usable), 0.0))
checks.append(("OLED window clear of rails/edge", inside(OLED_WIN, usable), 2.0))
checks.append(("OLED window to nearest knob", min(gap(OLED_WIN, cap_rect(p)) for p in parts), 2.0))
checks.append(("rear: Seed inside PCB", inside(SEED, PCB), 0.5))
a, b = min(((t, r) for t in through for r in SEED_ROWS), key=lambda tr: gap(tr[0][1], tr[1]))
checks.append((f"rear: Seed header pads vs front through-hole (worst: {a[0]})", gap(a[1], b), 0.5))
checks.append(("rear: power header vs Seed", gap(PWR, SEED), 1.0))
checks.append(("rear: power header vs front through-hole", min(gap(PWR, t[1]) for t in through), 0.5))
checks.append(("rear: power header inside PCB", inside(PWR, PCB), 0.5))
checks.append(("rear: USB plug room vs power header", gap(USB_PLUG, PWR), 1.0))
area = lambda r: (r[2] - r[0]) * (r[3] - r[1])
free = area(PCB) - sum(area(t[1]) for t in through) - sum(map(area, SEED_ROWS)) - area(PWR)
checks.append(("rear area left for SMD parts, mm^2 (need ~900)", free, 900.0))

def svg():
    S, pad, sep = 5.0, 24.0, 60.0
    ox2, oy = pad + PANEL_W * S + sep, pad
    W, H = 2 * PANEL_W * S + sep + 2 * pad, PANEL_H * S + 2 * pad + 26
    o = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W:.0f} {H:.0f}" font-family="Helvetica,Arial,sans-serif">',
         '<rect width="100%" height="100%" fill="#f4f2ee"/>']
    at = lambda kw: " ".join(f'{k.replace("_", "-")}="{v}"' for k, v in kw.items())
    def R(ox, r, **kw):
        o.append(f'<rect x="{ox + r[0] * S:.1f}" y="{oy + r[1] * S:.1f}" width="{(r[2] - r[0]) * S:.1f}" height="{(r[3] - r[1]) * S:.1f}" {at(kw)}/>')
    def C(ox, cx, cy, d, **kw):
        o.append(f'<circle cx="{ox + cx * S:.1f}" cy="{oy + cy * S:.1f}" r="{d / 2 * S:.1f}" {at(kw)}/>')
    def T(ox, x, y, s, size=8, **kw):
        o.append(f'<text x="{ox + x * S:.1f}" y="{oy + y * S:.1f}" font-size="{size}" text-anchor="middle" {at(kw)}>{s}</text>')
    full = (0, 0, PANEL_W, PANEL_H)
    # --- front panel ---
    R(pad, full, fill="#1d1f24", rx=3)
    for r in ((0, 0, PANEL_W, RAIL), (0, PANEL_H - RAIL, PANEL_W, PANEL_H)):
        R(pad, r, fill="#ffffff", opacity=0.06)
    for x, y in MOUNT:
        R(pad, (x - 2.5, y - 1.6, x + 2.5, y + 1.6), fill="#f4f2ee", rx=8)
    for text, x, y, size in labels():
        T(pad, x, y, text, 9 if size == TITLE else 8, fill="#e8e8e8", **({"font_weight": "bold", "letter_spacing": 1} if size == TITLE else {}))
    R(pad, OLED_WIN, fill="#000", stroke="#555")
    x0, y0, x1, y1 = OLED_WIN
    wave = [(x0 + 1.5 + i / 127 * (x1 - x0 - 3),
             (y0 + y1) / 2 - 5.5 * (0.62 * math.sin(2 * math.pi * i / 127) + 0.3 * math.sin(6 * math.pi * i / 127 + 0.6) + 0.14 * math.sin(14 * math.pi * i / 127)))
            for i in range(128)]
    o.append('<polyline fill="none" stroke="#7fe3ff" stroke-width="1.4" points="' + " ".join(f"{pad + x * S:.1f},{oy + y * S:.1f}" for x, y in wave) + '"/>')
    for p in parts:
        cx, cy, cap = p["cx"], p["cy"], p["cap"]
        if p["kind"] == "jack":
            C(pad, cx, cy, cap, fill="#b9bcc2", stroke="#777")
            C(pad, cx, cy, 3.6, fill="#111")
        else:
            C(pad, cx, cy, cap, fill="#3a3f49", stroke="#9aa0aa")
            if p["kind"] != "btn":
                o.append(f'<line x1="{pad + cx * S:.1f}" y1="{oy + cy * S:.1f}" x2="{pad + (cx - cap * 0.3) * S:.1f}" y2="{oy + (cy - cap * 0.38) * S:.1f}" stroke="#fff" stroke-width="2"/>')
    # --- PCB view (seen from the front) ---
    R(ox2, full, fill="none", stroke="#bbb", rx=3)
    R(ox2, PCB, fill="#14553a")
    R(ox2, OLED_PCB, fill="#7fe3ff", fill_opacity=0.15, stroke="#7fe3ff")
    T(ox2, 20.25, 41.0, "OLED module (front)", fill="#bff1ff")
    for name, r in through:
        R(ox2, r, fill="none", stroke="#ffd166")
    for p in parts:
        C(ox2, p["cx"], p["cy"], 1.2, fill="#ffd166")
    R(ox2, SEED, fill="#ffffff", fill_opacity=0.12, stroke="#fff", stroke_dasharray="5 3")
    for r in SEED_ROWS:
        R(ox2, r, fill="#fff", fill_opacity=0.55)
    R(ox2, PWR, fill="#ffffff", fill_opacity=0.12, stroke="#fff", stroke_dasharray="5 3")
    R(ox2, USB_PLUG, fill="none", stroke="#fff", stroke_dasharray="2 4")
    T(ox2, 30.3, 36.0, "USB plug", 7, fill="#fff")
    T(ox2, 30.3, 50.5, "USB end", 6, fill="#fff")
    T(ox2, 12.6, 29.3, "power (rear)", 7, fill="#fff")
    T(ox2, 30.3, 79.5, "DAISY SEED (rear)", 7, fill="#fff")
    cap_y = PANEL_H + 5.5
    T(pad, PANEL_W / 2, cap_y, "Front panel, 12HP: 60.6 x 128.5 mm", 9, fill="#333")
    T(ox2, PANEL_W / 2, cap_y, "PCB 58 x 108 mm. Yellow: front parts. Dashed: rear.", 9, fill="#333")
    o.append("</svg>")
    return "\n".join(o)

if __name__ == "__main__":
    ok = True
    for desc, value, minimum in checks:
        good = value >= minimum
        ok &= good
        print(f"{'PASS' if good else 'FAIL'}  {desc}: {value:.2f} (min {minimum:g})")
    out = Path(__file__).resolve().parent.parent / "docs" / "panel-12hp.svg"
    out.parent.mkdir(exist_ok=True)
    out.write_text(svg())
    print(f"wrote {out}")
    sys.exit(0 if ok else 1)
