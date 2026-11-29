#!/usr/bin/env python3
"""Draws docs/schematic.svg from hw/netlist.py. Label style: pins that carry the same
net name are connected. Run: python3 hw/draw.py"""
from html import escape
from pathlib import Path
import netlist as nl

CELL, PINH, ROWH, GAP = 330, 15, 30, 14
LAYOUT = [  # page rows of (block, refs that start a new column)
    [("Power", ["FB2"]), ("Daisy Seed", []), ("MIDI in", []), ("Display", []), ("Encoder and button", [])],
    [("CV inputs", ["J5", "U2"]), ("Audio outputs", ["R17", "U1"])],
    [("Pots", ["RV4", "RV7"]), ("Notes", [])],
]
NOTES = [
    "Pins that carry the same net name are connected. A cross marks a pin left",
    "unconnected on purpose.",
    "Generated from hw/netlist.py. The KiCad project in hw/kicad has the same netlist.",
    "A1 pin numbers are the Daisy Seed's own 1 to 40 (pins 1 and 40 at the USB end).",
    "R15 and R18 set the output level. Fix them after measuring the Seed's output.",
    "Both CV stages and both output stages invert. Firmware flips the sign.",
    "J3 pin order varies between OLED modules (some swap GND and VCC). Check the",
    "module you buy before ordering boards.",
    "Spare Seed pins (D4 to D6, D12, D26, D27, A11): add test pads during layout.",
    "MIDI jack sleeve reaches ground only through C15, as in the reference design.",
]
POWER = {"+12V", "-12V", "+3V3A", "+3V3D", "SEED_VIN", "VIN_F1", "VREF_N10", "P12V_IN", "M12V_IN", "P12V_F", "M12V_F"}
TWO = ("R", "C", "CP", "D", "FB")
o = []

def T(x, y, s, size=10, anchor="start", fill="#222", weight="normal", mono=False):
    fam = ' font-family="Menlo,Consolas,monospace"' if mono else ""
    o.append(f'<text x="{x:.1f}" y="{y:.1f}" font-size="{size}" text-anchor="{anchor}" fill="{fill}" font-weight="{weight}"{fam}>{escape(str(s))}</text>')

def L(x1, y1, x2, y2, w=1.2):
    o.append(f'<line x1="{x1:.1f}" y1="{y1:.1f}" x2="{x2:.1f}" y2="{y2:.1f}" stroke="#222" stroke-width="{w}"/>')

def box(x, y, w, h, fill="#fff", stroke="#222", rx=0):
    o.append(f'<rect x="{x:.1f}" y="{y:.1f}" width="{w:.1f}" height="{h:.1f}" fill="{fill}" stroke="{stroke}" stroke-width="1.2" rx="{rx}"/>')

def label(x, y, net, anchor):
    if net == nl.NC:
        L(x - 3, y - 3, x + 3, y + 3); L(x - 3, y + 3, x + 3, y - 3)
        return
    colour = "#6b7280" if net == "GND" else "#b3261e" if net in POWER else "#17497f"
    T(x + (4 if anchor == "start" else -4), y + 3.3, net, 9.5, anchor, colour, "bold" if net in POWER else "normal", True)

def is_two(p): return p["kind"] in TWO
def height(p):
    if is_two(p): return ROWH
    n = len(p["pins"])
    return 36 + PINH * (n // 2 if p["dip"] else n)

def draw_two(p, x, y):
    a, b = p["pins"][::-1] if p["kind"] == "D" else p["pins"]      # diodes: anode on the left
    cx, wy, k = x + CELL / 2, y + 19, p["kind"]
    L(cx - 34, wy, cx - 14, wy); L(cx + 14, wy, cx + 34, wy)
    if k in ("R", "FB"):
        box(cx - 14, wy - 5, 28, 10, "#c9ccd1" if k == "FB" else "#fff")
    elif k in ("C", "CP"):
        L(cx - 14, wy, cx - 3, wy); L(cx + 3, wy, cx + 14, wy)
        L(cx - 3, wy - 7, cx - 3, wy + 7, 2); L(cx + 3, wy - 7, cx + 3, wy + 7, 2)
        if k == "CP": T(cx - 11, wy - 3, "+", 9, "middle")
    else:
        L(cx - 14, wy, cx - 6, wy); L(cx + 6, wy, cx + 14, wy); L(cx + 6, wy - 6, cx + 6, wy + 6, 2)
        o.append(f'<polygon points="{cx - 6:.1f},{wy - 6:.1f} {cx - 6:.1f},{wy + 6:.1f} {cx + 6:.1f},{wy:.1f}" fill="#222"/>')
    T(cx, y + 9, f'{p["ref"]}  {p["value"]}', 9, "middle")
    label(cx - 34, wy, a["net"], "end"); label(cx + 34, wy, b["net"], "start")

def draw_box(p, x, y):
    pins = p["pins"]
    if p["dip"]:
        half, bw = len(pins) // 2, 150
        left, right, bx = pins[:half], pins[half:][::-1], x + (CELL - 150) / 2
    else:
        left, right, bw, bx = [], pins, 96, x + 70
    by = y + 24
    T(bx, y + 16, p["ref"], 11, weight="bold")
    T(bx + 7.2 * len(p["ref"]) + 6, y + 16, p["value"], 10)
    box(bx, by, bw, PINH * max(len(left), len(right)) + 6, "#fffdf3")
    for side, group in ((-1, left), (1, right)):
        for i, pin in enumerate(group):
            py, ex = by + 3 + PINH * (i + 0.5), bx if side < 0 else bx + bw
            L(ex, py, ex + 14 * side, py)
            T(ex - 4 * side, py + 3, pin["name"], 8.5, "start" if side < 0 else "end", "#444")
            T(ex + 7 * side, py - 2.5, pin["num"], 7, "middle", "#888")
            label(ex + 14 * side, py, pin["net"], "end" if side < 0 else "start")

def columns(block, breaks):
    cols = [[]]
    for p in nl.PARTS:
        if p["block"] == block:
            if p["ref"] in breaks: cols.append([])
            cols[-1].append(p)
    return cols

def notes(x, y):
    lines = [("PASS" if not bad else "FAIL") + "  " + d for d, bad in nl.checks()]
    lines += [("PASS" if ok else "FAIL") + f"  {d}: {t}" for d, t, ok in nl.calcs()]
    T(x + 12, y + 44, "Checks run by hw/netlist.py", 10, weight="bold")
    for i, s in enumerate(lines):
        T(x + 12, y + 60 + 14 * i, s, 9.5)
    T(x + 520, y + 44, "Reading this drawing", 10, weight="bold")
    for i, s in enumerate(NOTES):
        T(x + 520, y + 60 + 14 * i, s, 9.5)
    return 60 + 14 * len(lines) + 4

def render():
    y, width = 56, 0
    for row in LAYOUT:
        specs = []
        for block, breaks in row:
            cols = [] if block == "Notes" else columns(block, breaks)
            h = 300 if block == "Notes" else 32 + max(sum(map(height, c)) for c in cols) + 6
            specs.append((block, cols, CELL * (len(cols) or 3), h))
        rowh, x = max(s[3] for s in specs), GAP
        for block, cols, w, h in specs:
            box(x, y, w, rowh, "#f6f7f9", "#c5c9d0", 6)
            T(x + 12, y + 20, block.upper(), 12, fill="#333", weight="bold")
            if block == "Notes": notes(x, y)
            for ci, col in enumerate(cols):
                cy = y + 30
                for p in col:
                    (draw_two if is_two(p) else draw_box)(p, x + ci * CELL, cy)
                    cy += height(p)
            x += w + GAP
        y, width = y + rowh + GAP, max(width, x)
    head = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{y}" viewBox="0 0 {width} {y}" font-family="Helvetica,Arial,sans-serif">',
            '<rect width="100%" height="100%" fill="#fff"/>',
            f'<text x="{GAP}" y="26" font-size="17" font-weight="bold" fill="#111">Wavetable Poly: schematic, rev 0.1 (2026-11-09)</text>',
            f'<text x="{GAP}" y="44" font-size="11" fill="#555">12HP Eurorack wavetable polysynth on a Daisy Seed. {len(nl.PARTS)} parts, {len(nl.nets())} nets. Source of truth: hw/netlist.py</text>']
    return "\n".join(head + o + ["</svg>"]) + "\n"

if __name__ == "__main__":
    out = Path(__file__).resolve().parent.parent / "docs" / "schematic.svg"
    out.write_text(render())
    print(f"wrote {out}")
