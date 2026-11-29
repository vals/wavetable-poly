#!/usr/bin/env python3
"""Draw hw/netlist.py as a native KiCad schematic: hw/kicad/wavetable-poly.kicad_sch.
Label style: every pin gets a short wire and a net label, ground pins get a ground
symbol, unused pins a no-connect mark. Stock KiCad symbols throughout.
Run: python3 hw/kicad_sch.py   (hw/kicad_check.py then runs KiCad's own checks)"""
import math, subprocess, sys, uuid
import netlist as nl, sexpr as sx, kicad_libs as kl
from sexpr import q

NS = uuid.UUID("5b0e3c1a-7d2f-4c7e-9a51-0c7a3f2d9e10")
ROOT = str(uuid.uuid5(NS, "root"))
def uid(*key): return q(uuid.uuid5(NS, "/".join(map(str, key))))
def n(v):
    s = f"{v:.3f}".rstrip("0").rstrip(".")
    return "0" if s in ("", "-0") else s

STUB, CH, GRID = 2.54, 1.15, 2.54          # wire stub, text width per character, placement grid (mm)
FONT = ["font", ["size", "1.27", "1.27"]]

# symbol and rotation per part kind, then per reference
KIND = {"R": ("Device:R", 90), "C": ("Device:C", 90), "CP": ("Device:C_Polarized", 90), "FB": ("Device:FerriteBead", 90),
        "D": ("Device:D_Schottky", 180), "RV": ("Device:R_Potentiometer_MountingPin", 180),
        "TP": ("Connector:TestPoint", 0), "J": ("Connector_Audio:AudioJack2_SwitchT", 0)}
REF = {"J1": ("Connector_Generic:Conn_02x05_Odd_Even", 0), "J2": ("Connector_Audio:AudioJack3", 0),
       "J3": ("Connector_Generic:Conn_01x07", 0), "SW1": ("Device:RotaryEncoder_Switch_MP", 0), "SW2": ("Switch:SW_Push", 0),
       "U1": ("Amplifier_Operational:TL072", 0), "U2": ("Amplifier_Operational:MCP6002-xSN", 0), "U3": ("Isolator:H11L1", 0),
       "U4": (f"{kl.NAME}:{kl.REF_SYM}", 0), "A1": ("MCU_Module:Electrosmith_Daisy_Seed_Rev4", 0)}
TWO_PIN = ("R", "C", "CP", "FB", "D")
# nets that feed supply pins through passive parts: tell KiCad they are powered
FLAGS = {"#FLG01": "+12V", "#FLG02": "-12V", "#FLG03": "GND", "#FLG04": "SEED_VIN"}

LIB = {}
def libsym(lib_id):
    if lib_id not in LIB:
        lib, name = lib_id.split(":")
        LIB[lib_id] = kl.ref_symbol() if lib == kl.NAME else sx.lib_symbol(lib, name)
    return LIB[lib_id]

def rot(x, y, r):
    """Rotate a screen-coordinate offset (y down) by r degrees counter-clockwise."""
    return {0: (x, y), 90: (y, -x), 180: (-x, -y), 270: (-y, x)}[r]
OUTWARD = {0: (-1, 0), 180: (1, 0), 90: (0, 1), 270: (0, -1)}      # library pin angle -> direction away from the body
GND_ROT = {(0, 1): 0, (1, 0): 90, (0, -1): 180, (-1, 0): 270}      # ground symbol rotation per stub direction

def points(node, out):
    for c in node:
        if not isinstance(c, list): continue
        if c[0] == "circle":
            (cx, cy), rad = map(float, sx.find(c, "center")[1:3]), float(sx.find(c, "radius")[1])
            out += [(cx - rad, cy - rad), (cx + rad, cy + rad)]
        elif c[0] in ("xy", "start", "end", "mid"): out.append((float(c[1]), float(c[2])))
        elif c[0] != "pin": points(c, out)

class Cell:
    """One placed symbol unit with its stubs, labels and text, in coordinates relative to the symbol origin."""
    def __init__(self, key, ref, lib_id, r, unit, nunits, value, fp, mpn, netof, kind):
        self.__dict__.update(key=key, ref=ref, lib_id=lib_id, rot=r, unit=unit, value=value, fp=fp, mpn=mpn, kind=kind)
        sym, pts, self.pins = libsym(lib_id), [], []
        for sub in sx.find_all(sym, "symbol"):
            u, style = map(int, sx.unq(sub[1]).rsplit("_", 2)[-2:])
            if u in (0, unit) and style <= 1: points(sub, pts)
        box = [rot(x, -y, r) for x, y in pts]
        for u, num, _, typ, x, y, a, hidden in sx.pins(sym):
            if u not in (0, unit): continue
            net = netof[num]
            if typ == "no_connect":
                assert net == nl.NC, f"{ref} pin {num} is a no-connect pin in the symbol"
                continue
            (px, py), (dx, dy) = rot(x, -y, r), rot(*OUTWARD[a], r)
            self.pins.append(dict(num=num, x=px, y=py, dx=dx, dy=dy, net=net, len=STUB))
            box.append((px, py))
        self.body = (min(p[0] for p in box), min(p[1] for p in box), max(p[0] for p in box), max(p[1] for p in box))
        grounds = {(round(p["x"], 2), round(p["y"], 2), p["dx"]) for p in self.pins if p["net"] == "GND" and not p["dy"]}
        for p in self.pins:        # a label right under a sideways ground symbol starts beyond that symbol
            if not p["dy"] and p["net"] not in (nl.NC, "GND") and (round(p["x"], 2), round(p["y"] - 2.54, 2), p["dx"]) in grounds: p["len"] = 3 * STUB
        for side in (-1, 1):       # labelled pins on the top or bottom edge: stagger the stubs so labels do not collide
            vert = sorted((p for p in self.pins if p["dy"] == side and p["net"] not in (nl.NC, "GND")), key=lambda p: p["x"])
            for i, p in enumerate(vert): p["len"] = STUB * (len(vert) - i)
        for p in self.pins:
            p["ex"], p["ey"] = p["x"] + p["dx"] * p["len"], p["y"] + p["dy"] * p["len"]
            if p["net"] == nl.NC: box += [(p["x"] - 1, p["y"] - 1), (p["x"] + 1, p["y"] + 1)]
            elif p["net"] == "GND":
                tip = (p["ex"] + p["dx"] * 2.54, p["ey"] + p["dy"] * 2.54)
                box += [(tip[0] - abs(p["dy"]) * 1.4, tip[1] - abs(p["dx"]) * 1.4), (tip[0] + abs(p["dy"]) * 1.4, tip[1] + abs(p["dx"]) * 1.4)]
            else:
                w = len(p["net"]) * CH + 0.6
                box += [(p["ex"] - w if p["dx"] < 0 else p["ex"] + w, p["ey"] - 2.2), (p["ex"], p["ey"])]
        x0, y0, x1, y1 = min(p[0] for p in box), min(p[1] for p in box), max(p[0] for p in box), max(p[1] for p in box)
        shown = "" if ref.startswith("#") else ref + ("A" if nunits > 1 else "")
        if kind in TWO_PIN:        # reference above the body, value below, both centred
            self.ref_at, self.val_at = (0, self.body[1] - 1.4), (0, self.body[3] + 1.4)
            half = max(len(shown), len(value)) * CH / 2
            x0, y0, x1, y1 = min(x0, -half), min(y0, self.body[1] - 2.3), max(x1, half), max(y1, self.body[3] + 2.3)
        else:                      # one header line above everything: reference, then value
            vx = x0 + (len(shown) + 1.5) * CH if shown else x0
            self.ref_at, self.val_at = (x0 + len(shown) * CH / 2, y0 - 1.5), (vx + len(value) * CH / 2, y0 - 1.5)
            x1, y0 = max(x1, vx + len(value) * CH), y0 - 2.8
        self.x0, self.y0, self.x1, self.y1 = x0, y0, x1, y1

def cells():
    out = {}
    for p in nl.PARTS:
        lib_id, r = REF.get(p["ref"]) or KIND[p["kind"]]
        pins = sx.pins(libsym(lib_id))
        assert {x["num"] for x in p["pins"]} == {num for _, num, *_ in pins}, f"{p['ref']}: pins differ from symbol {lib_id}"
        units = sorted({u for u, *_ in pins if u}) or [1]
        for u in units:
            key = p["ref"] if len(units) == 1 else f"{p['ref']}.{u}"
            out[key] = Cell(key, p["ref"], lib_id, r, u, len(units), p["value"], p["fp"], p["mpn"], {x["num"]: x["net"] for x in p["pins"]}, p["kind"])
            out[key].lcsc = p["lcsc"]
    for ref, net in FLAGS.items():
        out[ref] = Cell(ref, ref, "power:PWR_FLAG", 0, 1, 1, "PWR_FLAG", "", "", {"1": net}, "FLG")
    return out

# ---- layout: rows of blocks, each block a few columns of parts ----
LAYOUT = [
    [("Power", ["J1 FB1 D1 C1 C2 C3 #FLG01 #FLG03", "FB2 D2 C4 C5 C6 #FLG02", "R1 C7 R2 C8 #FLG04 R3 U4 C9"]),
     ("Daisy Seed", ["A1 TP1"]),
     ("MIDI in", ["J2 C15 R4 D3 U3 C12 R5"]),
     ("Display", ["R6 R7 J3 C13 C14"]),
     ("Encoder and button", ["SW1 C16 C17 SW2"])],
    [("Pots", ["C11 RV1 C18 RV2 C19 RV3 C20", "RV4 C21 RV5 C22 RV6 C23", "RV7 C24 RV8 C25 RV9 C26"]),
     ("CV inputs", ["J4 R8 R9 R10 C27", "J5 R11 R12 R13 C28", "U2.1 U2.2 U2.3 C10"]),
     ("Audio outputs", ["R14 R15 C31 R16 J6", "R17 R18 C32 R19 J7", "U1.1 U1.2 U1.3 C29 C30"])],   # shortest block last: it sits above the title block
]
PAPER = ("A3", 420, 297)
MARGIN, PAD, HEAD, GAP, COLGAP, BLOCKGAP = 15.24, 3.81, 8.89, 2.54, 5.08, 5.08

def up(v): return math.ceil(v / GRID - 1e-9) * GRID

def place(cs):
    placed, frames, seen, y = [], [], [], MARGIN
    for row in LAYOUT:
        x, first = MARGIN, len(frames)
        for title, cols in row:
            cx, bottom = x + PAD, 0
            for col in cols:
                col = [cs[k] for k in col.split()]
                ox, cy = up(cx + max(-c.x0 for c in col)), y + HEAD
                for c in col:
                    oy = up(cy - c.y0)
                    placed.append((c, ox, oy)); seen.append(c.key)
                    cy = oy + c.y1 + GAP
                cx, bottom = ox + max(c.x1 for c in col) + COLGAP, max(bottom, cy)
            right = max(cx - COLGAP, x + PAD + len(title) * 2.3) + PAD
            frames.append([title, x, y, right, bottom - GAP + PAD]); x = right + BLOCKGAP
        y = max(f[4] for f in frames[first:]) + BLOCKGAP
    assert sorted(seen) == sorted(cs), f"not placed exactly once: {set(cs) ^ set(seen) or [k for k in seen if seen.count(k) > 1]}"
    return placed, frames

# ---- file writing ----
def prop(name, value, x, y, ang=0, hide=False):
    p = ["property", q(name), q(value), ["at", n(x), n(y), str(ang)], ["show_name", "no"], ["do_not_autoplace", "no"]]
    return p + ([["hide", "yes"]] if hide else []) + [["effects", FONT]]

def libprop(lib_id, name):
    return next((sx.unq(c[2]) for c in libsym(lib_id) if isinstance(c, list) and c[0] == "property" and c[1] == q(name)), "")

def symbol(key, lib_id, X, Y, r, unit, ref, value, fp="", mpn="", ref_at=(0, 0), val_at=(0, 0), hide_val=False, lcsc=""):
    fa = 90 if r in (90, 270) else 0           # field angles are relative to the symbol: this keeps the text horizontal
    node = ["symbol", ["lib_id", q(lib_id)], ["at", n(X), n(Y), str(r)], ["unit", str(unit)], ["body_style", "1"],
            ["exclude_from_sim", "no"], ["in_bom", "no" if ref.startswith("TP") else "yes"], ["on_board", "yes"], ["in_pos_files", "yes"], ["dnp", "no"], ["uuid", uid("sym", key)],
            prop("Reference", ref, X + ref_at[0], Y + ref_at[1], fa, ref.startswith("#")),
            prop("Value", value, X + val_at[0], Y + val_at[1], fa, hide_val),
            prop("Footprint", fp, X, Y, 0, True), prop("Datasheet", libprop(lib_id, "Datasheet") or "~", X, Y, 0, True),
            prop("Description", libprop(lib_id, "Description"), X, Y, 0, True)]
    if mpn: node.append(prop("MPN", mpn, X, Y, 0, True))
    if lcsc: node.append(prop("LCSC", lcsc, X, Y, 0, True))
    node += [["pin", q(num), ["uuid", uid("pin", key, num)]] for u, num, *_ in sx.pins(libsym(lib_id)) if u in (0, unit)]
    return node + [["instances", ["project", q(kl.NAME), ["path", q("/" + ROOT), ["reference", q(ref)], ["unit", str(unit)]]]]]

def build():
    cs = cells()
    placed, frames = place(cs)
    w, h = max(f[3] for f in frames), max(f[4] for f in frames)
    assert w <= PAPER[1] - 10 and h <= PAPER[2] - 10, f"drawing is {w:.0f} x {h:.0f} mm, too big for {PAPER[0]}"
    body = [["lib_symbols"] + [[libsym(i)[0], q(i)] + libsym(i)[2:] for i in sorted({c.lib_id for c in cs.values()} | {"power:GND"})]]
    for title, x0, y0, x1, y1 in frames:
        body.append(["rectangle", ["start", n(x0), n(y0)], ["end", n(x1), n(y1)], ["stroke", ["width", "0"], ["type", "dash"]],
                     ["fill", ["type", "none"]], ["uuid", uid("frame", title)]])
        body.append(["text", q(title), ["exclude_from_sim", "no"], ["at", n(x0 + PAD), n(y0 + 5.6), "0"],
                     ["effects", ["font", ["size", "2.5", "2.5"], ["bold", "yes"]], ["justify", "left", "bottom"]], ["uuid", uid("title", title)]])
    gnd = 0
    for c, X, Y in placed:
        for p in c.pins:
            a, b = (X + p["x"], Y + p["y"]), (X + p["ex"], Y + p["ey"])
            if p["net"] == nl.NC:
                body.append(["no_connect", ["at", n(a[0]), n(a[1])], ["uuid", uid("nc", c.key, p["num"])]])
                continue
            body.append(["wire", ["pts", ["xy", n(a[0]), n(a[1])], ["xy", n(b[0]), n(b[1])]],
                         ["stroke", ["width", "0"], ["type", "solid"]], ["uuid", uid("wire", c.key, p["num"])]])
            if p["net"] == "GND":
                gnd += 1
                body.append(symbol(f"gnd/{c.key}/{p['num']}", "power:GND", b[0], b[1], GND_ROT[(p["dx"], p["dy"])], 1, f"#PWR{gnd:03d}", "GND", hide_val=True))
            else:
                left = p["dx"] < 0
                body.append(["label", q(p["net"]), ["at", n(b[0]), n(b[1]), "180" if left else "0"],
                             ["effects", FONT, ["justify", "right" if left else "left", "bottom"]], ["uuid", uid("label", c.key, p["num"])]])
        body.append(symbol(c.key, c.lib_id, X, Y, c.rot, c.unit, c.ref, c.value, c.fp, c.mpn, c.ref_at, c.val_at, lcsc=getattr(c, "lcsc", "")))
    head = [["version", "20260306"], ["generator", q("eeschema")], ["generator_version", q("10.0")], ["uuid", q(ROOT)], ["paper", q(PAPER[0])],
            ["title_block", ["title", q("Wavetable Poly - 12HP eurorack wavetable polysynth")], ["date", q("2026-11-09")], ["rev", q("0.1")],
             ["comment", "1", q("Change the netlist and regenerate: edits made here are overwritten.")],
             ["comment", "2", q("Generated from hw/netlist.py by hw/kicad_sch.py.")]]]
    return ["kicad_sch"] + head + body + [["sheet_instances", ["path", q("/"), ["page", q("1")]]], ["embedded_fonts", "no"]], (w, h, len(placed), gnd)

def main():
    kl.write()
    root, (w, h, nsym, gnd) = build()
    out = kl.OUT / f"{kl.NAME}.kicad_sch"
    out.write_text(sx.dump(root) + "\n")
    r = subprocess.run([str(sx.CLI), "sch", "upgrade", "--force", str(out)], capture_output=True, text=True)   # KiCad rewrites it in its own layout
    print(f"wrote {out}: {nsym} symbols, {gnd} ground symbols, drawing {w:.0f} x {h:.0f} mm on {PAPER[0]}")
    if r.returncode: print("kicad-cli sch upgrade failed:", r.stdout, r.stderr, sep="\n")
    return r.returncode

if __name__ == "__main__":
    sys.exit(main())
