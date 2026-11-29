#!/usr/bin/env python3
"""Draws the two placement pictures for the assembly guide (docs/assembly.md) from the routed
board, docs/assembly-front.svg and docs/assembly-rear.svg, and checks the facts the guide's
text relies on: which parts are fitted by hand and on which side, which way round the power
header and the Seed go, the display's pin order, and why the order of the steps is what it is.
Outlines are parts fitted on the side shown; orange dots are the joints soldered on that side.
The rear picture is mirrored left to right, as the board looks when turned over sideways.
Needs KiCad's own Python; started with any python3 it restarts there.
Run: python3 hw/kicad_assembly.py"""
import csv, os, sys
from pathlib import Path
KIPY = "/Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/3.9/bin/python3.9"
try:
    import pcbnew
except ImportError:
    os.execv(KIPY, [KIPY, *sys.argv])
HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / "tools")]
import kicad_libs as kl, panel_layout as pl
from pcb_place import ORIGIN

DOCS, FAB = HERE.parent / "docs", HERE.parent / "fab"
S, MX, MY = 6.0, 56, 64                 # pixels per mm; margins left and top of the board
W, BOTTOM = int(2 * MX + (pl.PCB[2] - pl.PCB[0]) * S), int(MY + (pl.PCB[3] - pl.PCB[1]) * S)
INK, MUTED, JOINT, PART, BOARD, BADGE, RED = "#1f2933", "#5b6770", "#c2410c", "#e6edf5", "#f7f9f8", "#1d4ed8", "#b91c1c"
FONT = 'font-family="Helvetica, Arial, sans-serif"'
NAMES = dict(zip([f"RV{i + 1}" for i in range(9)] + ["J2", "J4", "J5", "J6", "J7", "SW1", "SW2"],
                 [n for row in pl.POT_NAMES for n in row] + pl.JACK_NAMES + ["SELECT", "BACK"]))

def load():
    """ref -> (rear?, [(pad number, x, y, net, pad width)]) for every part with through-hole pads, and
    [(ref, footprint name, x0, y0, x1, y1)] for the surface-mount parts (the box around their pads), in panel mm."""
    board, mm, out, smd = pcbnew.LoadBoard(str(kl.OUT / f"{kl.NAME}.kicad_pcb")), pcbnew.ToMM, {}, []
    for fp in board.GetFootprints():
        pads = [(p.GetNumber(), mm(p.GetPosition().x) - ORIGIN[0], mm(p.GetPosition().y) - ORIGIN[1], p.GetNetname().lstrip("/"), mm(p.GetBoundingBox().GetWidth()))
                for p in fp.Pads() if p.GetAttribute() == pcbnew.PAD_ATTRIB_PTH]
        if pads: out[fp.GetReference()] = (fp.IsFlipped(), pads)
        elif not fp.GetReference().startswith("TP"):
            xs = [mm(c) - ORIGIN[0] for p in fp.Pads() for c in (p.GetBoundingBox().GetLeft(), p.GetBoundingBox().GetRight())]
            ys = [mm(c) - ORIGIN[1] for p in fp.Pads() for c in (p.GetBoundingBox().GetTop(), p.GetBoundingBox().GetBottom())]
            smd.append((fp.GetReference(), str(fp.GetFPID().GetLibItemName()), min(xs), min(ys), max(xs), max(ys)))
    return out, smd

class Sheet:
    """One picture. Coordinates are panel millimetres; rear=True mirrors left to right."""
    def __init__(self, rear, title, sub):
        self.rear = rear
        self.rows = 0
        self.s = [f'<text x="{MX}" y="26" {FONT} font-size="15" font-weight="bold" fill="{INK}">{title}</text>',
                  f'<text x="{MX}" y="44" {FONT} font-size="11" fill="{MUTED}">{sub}</text>']
        self.rect(pl.PCB, BOARD, INK, 1.5, r=2)
    def x(self, x): return MX + ((pl.PCB[2] - x) if self.rear else (x - pl.PCB[0])) * S
    def y(self, y): return MY + (y - pl.PCB[1]) * S
    def rect(self, box, fill="none", stroke=INK, width=1.2, r=1.5, dash=""):
        x0, x1 = sorted((self.x(box[0]), self.x(box[2])))
        self.s.append(f'<rect x="{x0:.1f}" y="{self.y(box[1]):.1f}" width="{x1 - x0:.1f}" height="{(box[3] - box[1]) * S:.1f}" rx="{r}" fill="{fill}" '
                      f'stroke="{stroke}" stroke-width="{width}"' + (f' stroke-dasharray="{dash}"' if dash else "") + "/>")
    def dot(self, x, y, r, fill=JOINT, stroke="none"):
        self.s.append(f'<circle cx="{self.x(x):.1f}" cy="{self.y(y):.1f}" r="{r * S:.1f}" fill="{fill}" stroke="{stroke}" stroke-width="1.2"/>')
    def text(self, x, y, s, size=9, fill=INK, anchor="middle", bold=False):
        self.s.append(f'<text x="{self.x(x):.1f}" y="{self.y(y):.1f}" {FONT} font-size="{size}" fill="{fill}" text-anchor="{anchor}"'
                      + (' font-weight="bold"' if bold else "") + f'>{s}</text>')
    def badge(self, x, y, n, px=None):
        cx, cy = (px if px else (self.x(x), self.y(y)))
        self.s.append(f'<circle cx="{cx:.1f}" cy="{cy:.1f}" r="9" fill="{BADGE}"/><text x="{cx:.1f}" y="{cy + 3.8:.1f}" {FONT} font-size="11" '
                      f'font-weight="bold" fill="#ffffff" text-anchor="middle">{n}</text>')
    def legend(self, rows):
        self.rows = len(rows)
        for i, (n, s) in enumerate(rows):
            y = BOTTOM + 24 + i * 22
            self.badge(0, 0, n, (MX + 9, y))
            self.s.append(f'<text x="{MX + 26}" y="{y + 4}" {FONT} font-size="11" fill="{INK}">{s}</text>')
    def save(self, name):
        h = BOTTOM + 24 + self.rows * 22
        head = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {h}" width="{W}" height="{h}">', f'<rect width="{W}" height="{h}" fill="#ffffff"/>']
        (DOCS / name).write_text("\n".join(head + self.s + ["</svg>"]) + "\n")
        print(f"saved {DOCS / name}")

def box_at(cx, cy, ext): return (cx - ext[0], cy - ext[2], cx + ext[1], cy + ext[3])

def front(parts):
    d = Sheet(False, "Front", "Outlines: parts fitted on this side. Orange dots: joints you solder on this side.")
    d.rect(pl.OLED_PCB, PART)
    d.rect(pl.OLED_WIN, "#ffffff", MUTED, 1, dash="3 2")
    d.text(27.5, 23.3, "DISPLAY", 11, bold=True)
    d.text(27.5, 25.6, "(lit area dashed)", 8, MUTED)
    for _, x, y, _, _ in parts["J3"][1]: d.rect((x - 0.5, y - 0.5, x + 0.5, y + 0.5), INK, INK, 0.5, r=0)
    xs, ys = [p[1] for p in parts["J1"][1]], [p[2] for p in parts["J1"][1]]
    d.rect((min(xs) - 1.6, min(ys) - 1.6, max(xs) + 1.6, max(ys) + 1.6), "none", JOINT, 1, dash="3 2")
    for ref in ("J1", "A1"):
        for _, x, y, _, _ in parts[ref][1]: d.dot(x, y, 0.55)
    for p in pl.parts:
        ext = {"pot": pl.POT, "jack": pl.JACK, "enc": pl.ENC, "btn": pl.BTN}[p["kind"]]
        d.rect(box_at(p["cx"], p["cy"], ext), PART)
        d.dot(p["cx"], p["cy"], {"pot": 3.0, "jack": 1.8, "enc": 3.0, "btn": 1.75}[p["kind"]], "#ffffff", INK)
        d.text(p["cx"], p["cy"] + (ext[3] + 2.0 if p["kind"] == "btn" else 6.2), p["name"], 9)
    d.badge(max(xs) + 4.2, sum(ys) / len(ys), 1)
    for x in sorted({round(p[1], 2) for p in parts["A1"][1]}): d.badge(x, max(p[2] for p in parts["A1"][1]) + 2.6, 2)
    d.badge(33.6, 40.6, 4); d.badge(57.0, 70.5, 5)
    d.legend([(1, "Power header: fitted on the rear, soldered here, under the display"), (2, "Seed sockets: fitted on the rear, soldered here"),
              (4, "Display, on its raised pin header"), (5, "Button, encoder, pots and jacks: soldered on the rear, panel on")])
    d.save("assembly-front.svg")

def rear(parts):
    d = Sheet(True, "Rear (turned over sideways)", "Outlines: parts fitted on this side. Orange dots: joints you solder on this side.")
    seed = parts["A1"][1]
    for x in sorted({round(p[1], 2) for p in seed}):
        d.rect((x - 1.27, min(p[2] for p in seed) - 1.27, x + 1.27, max(p[2] for p in seed) + 1.27), PART)
    d.rect(pl.SEED, "none", MUTED, 1.2, dash="5 3")
    d.rect((26.3, pl.SEED[1], 34.3, pl.SEED[1] + 4.0), "#ffffff", MUTED, 1)
    d.text(30.3, pl.SEED[1] + 2.9, "USB", 9, MUTED)
    d.text(30.3, 42.0, "Daisy Seed: USB end up", 10, bold=True)
    one = next(p for p in seed if p[0] == "1")
    d.dot(one[1], one[2], 0.7, RED)
    d.text(one[1] + 2.0, one[2] + 0.6, "pin 1", 9, RED, "end", True)
    # the power header: KiCad's box-header outline and keying notch, placed from pins 1 and 2
    j1 = {p[0]: p for p in parts["J1"][1]}
    x1, y1 = j1["1"][1], j1["1"][2]
    along, across = (1 if j1["3"][1] > x1 else -1), (1 if j1["2"][2] > y1 else -1)
    body = (min(x1 - 5.1 * along, x1 + 15.26 * along), min(y1 - 3.18 * across, y1 + 5.72 * across),
            max(x1 - 5.1 * along, x1 + 15.26 * along), max(y1 - 3.18 * across, y1 + 5.72 * across))
    inner = (min(x1 - 3.91 * along, x1 + 14.07 * along), min(y1 - 1.98 * across, y1 + 4.52 * across),
             max(x1 - 3.91 * along, x1 + 14.07 * along), max(y1 - 1.98 * across, y1 + 4.52 * across))
    d.rect(body, PART); d.rect(inner, "#ffffff", INK, 1, r=0)
    edge = body[1] if across > 0 else body[3]       # the notch is in the wall beside the odd-numbered pins
    notch = (min(x1 + 3.03 * along, x1 + 7.13 * along), min(edge, inner[1] if across > 0 else inner[3]) - 0.15,
             max(x1 + 3.03 * along, x1 + 7.13 * along), max(edge, inner[1] if across > 0 else inner[3]) + 0.15)
    d.rect(notch, "#ffffff", "none", 0, r=0)
    d.text((notch[0] + notch[2]) / 2, edge - 1.0 * across, "notch", 8, MUTED)
    for n, p in j1.items(): d.rect((p[1] - 0.5, p[2] - 0.5, p[1] + 0.5, p[2] + 0.5), RED if n in "12" else INK, "none", 0, r=0)
    d.text(x1, body[3] + 2.6, "-12 V end:", 9, RED, bold=True)
    d.text(x1, body[3] + 4.5, "red stripe", 9, RED, bold=True)
    for ref, (is_rear, pads) in parts.items():
        if is_rear or ref.startswith("TP"): continue
        for _, x, y, _, w in pads: d.dot(x, y, 0.9 if w >= 2 else 0.6)
        if ref in NAMES:
            cx, cy = sum(p[1] for p in pads) / len(pads), (min(p[2] for p in pads) + max(p[2] for p in pads)) / 2
            if ref.startswith("J"): d.text(pads[0][1], max(p[2] for p in pads) - 3.4, NAMES[ref], 9, MUTED)
            else: d.text(sum(sorted(p[1] for p in pads)[i] for i in (0, -1)) / 2, cy + (0.9 if ref.startswith("RV") else 0.5), NAMES[ref], 9, MUTED)
    hx = [p[1] for p in parts["J3"][1]]
    d.text(sum(hx) / len(hx), parts["J3"][1][0][2] + 3.2, "display header", 9, MUTED)
    d.badge(body[2] + 2.8, (body[1] + body[3]) / 2, 1); d.badge(30.3, 101.0, 2); d.badge(min(hx) - 3.2, parts["J3"][1][0][2], 4)
    d.badge(56.6, 70.5, 5); d.badge(30.3, 36.5, 6)
    d.legend([(1, "Power header: notch towards the top edge, -12 V end on the right"), (2, "Seed sockets"),
              (4, "Display header joints (the display is on the front)"), (5, "Joints of button, encoder, pots and jacks: solder with the panel on"),
              (6, "Daisy Seed plugs in last: USB end up, pin 1 top left")])
    d.save("assembly-rear.svg")

def checks(parts):
    ok = True
    def report(desc, good, detail=""):
        nonlocal ok
        ok &= bool(good)
        print(f"{'PASS' if good else 'FAIL'}  {desc}" + (f"\n      {detail}" if detail and not good else ""))
    byhand = {r for row in csv.DictReader(open(FAB / "main" / "parts-by-hand.csv")) for r in row["Designator"].split(",")}
    board = {r for r in parts if not r.startswith("TP")}
    report(f"the {len(byhand)} hand-fitted parts in fab/main/parts-by-hand.csv are the board's through-hole parts", byhand == board, f"{sorted(byhand ^ board)}")
    report("only the Seed's sockets and the power header are fitted on the rear", {r for r in board if parts[r][0]} == {"A1", "J1"})
    joints = sum(len(parts[r][1]) for r in board)
    report(f"joints on the main board: {joints}, plus {len(parts['J3'][1])} on the display module", joints == 128)
    j1 = {p[0]: p for p in parts["J1"][1]}
    report("power header: pins 1 and 2 are -12 V, pins 9 and 10 are +12 V, the rest ground",
           [j1[str(n)][3] for n in range(1, 11)] == ["M12V_IN"] * 2 + ["GND"] * 6 + ["P12V_IN"] * 2)
    report("power header: seen from the rear the -12 V end is on the right and the notch faces the top edge",
           j1["1"][1] < j1["9"][1] and j1["1"][2] < j1["2"][2])
    o = pl.OLED_PCB
    report("power header: its joints lie under the display, so it is soldered before the display",
           all(o[0] < p[1] < o[2] and o[1] < p[2] < o[3] for p in parts["J1"][1]))
    a1 = {p[0]: p for p in parts["A1"][1]}
    report("Seed: pin 1 is at the top; seen from the rear it is in the left-hand row", a1["1"][2] == min(p[2] for p in a1.values()) and a1["1"][1] > a1["40"][1])
    report("Seed: pin 40 is ground and pin 39 is its supply, at the top of the other row", (a1["40"][3], a1["39"][3]) == ("GND", "SEED_VIN") and a1["40"][2] < a1["39"][2] < a1["38"][2])
    report("display header, left to right seen from the front: GND, 3.3 V, clock, data, reset, data/command, chip select",
           [p[3] for p in sorted(parts["J3"][1], key=lambda p: p[1])] == ["GND", "+3V3D", "OLED_SCK", "OLED_MOSI", "OLED_RST", "OLED_DC", "OLED_CS"])
    rows = sorted({round(p[1], 2) for p in parts["A1"][1]})
    mid = [p for r in ("RV2", "RV5", "RV8") for p in parts[r][1]]
    gap = min(min(abs(p[1] - x) for x in rows) - p[4] / 2 - 1.27 for p in mid)
    report(f"centre pots: all their joints lie between the two sockets, the nearest {gap:.1f} mm from a socket", all(rows[0] < p[1] < rows[1] for p in mid) and 0 < gap < 2)
    return ok

if __name__ == "__main__":
    parts, smd = load()
    good = checks(parts)
    front(parts); rear(parts)
    import assembly_views
    assembly_views.draw(parts, smd, DOCS)
    sys.exit(0 if good else 1)
