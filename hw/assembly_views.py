"""The exploded-view drawings for the assembly guide, one per step: docs/assembly-step*.svg.
Part positions come from the routed board (the pads hw/kicad_assembly.py reads) and from
tools/panel_layout.py; heights from tools/height_check.py; the drawing kit is hw/iso.py.
Blue parts are the ones fitted in that step. Rear views are mirrored left to right, as the
board looks when turned over sideways. Called by hw/kicad_assembly.py."""
import sys
from pathlib import Path
HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / "tools")]
import iso, panel_layout as pl, height_check as hc
from iso import Scene, Style, PART, DARK, NEW, PLATE, NEWPLATE, BOARD, ACCENT, RED, INK, MUTED, JOINT

W, B = pl.PANEL_W, pl.PCB
HOLE, SOLDER = "#93a0ab", "#7b8792"
GREEN = Style("#cfe8d4", "#9fcaa8", "#b7d9be", "#2f7d4a", 1.4)
PANEL_Z, LIFT = hc.POT_FACE, 20.0       # underside of the fitted panel above the board; how far a part hovers above its seat
POTS = [p for p in pl.parts if p["kind"] == "pot"]
JACKS = [p for p in pl.parts if p["kind"] == "jack"]
ENC = next(p for p in pl.parts if p["kind"] == "enc")
BTN = next(p for p in pl.parts if p["kind"] == "btn")

# ---------------- the board, seen from either side ----------------
def smd_part(sc, name, x0, y0, x1, y1):
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    if "CP_Elec" in name:
        sc.box(cx - 3.3, cy - 3.3, 0, cx + 3.3, cy + 3.3, 1.2, DARK); sc.cyl(cx, cy, 3.15, 1.2, 7.7, PART)
    elif "SOIC" in name or "SMDIP" in name:
        dx, dy = ((1.1, 0) if x1 - x0 > y1 - y0 else (0, 1.1))
        sc.box(x0 + dx, y0 + dy, 0, x1 - dx, y1 - dy, 3.6 if "SMDIP" in name else 1.6, DARK)
    else:
        sc.box(x0, y0, 0, x1, y1, 1.0 if "SO" in name else 0.6, DARK)

def rear_base(sc, parts, smd, joints=False, target=(), seats=()):
    """The rear of the board with its factory-fitted parts. joints=True marks the front parts' joints for soldering;
    holes of the parts in `target` are ringed in blue; `seats` are dashed outlines where this step's parts land."""
    dots = []
    for ref, (is_rear, pads) in parts.items():
        for _, x, y, _, w in pads:
            if ref in target: dots.append(("dot", W - x, y, 0.75, "#ffffff", ACCENT))
            elif joints and not is_rear and not ref.startswith("TP"): dots.append(("dot", W - x, y, 1.0 if w >= 2 else 0.75, JOINT, "none"))
            else: dots.append(("dot", W - x, y, 0.42, HOLE, "none"))
    sc.box(B[0], B[1], -hc.BOARD, B[2], B[3], 0, BOARD, dots + [("seat", *s, ACCENT) for s in seats])
    for _, name, x0, y0, x1, y1 in smd: smd_part(sc, name, W - x1, y0, W - x0, y1)

def front_base(sc, parts, target=(), seats=()):
    """The front of the board. Holes of the parts in `target` are ringed in blue; joints of the rear parts show as solder."""
    dots = []
    for ref, (is_rear, pads) in parts.items():
        for _, x, y, _, w in pads:
            if ref in target: dots.append(("dot", x, y, 1.0 if w >= 2 else 0.75, "#ffffff", ACCENT))
            elif is_rear: dots.append(("dot", x, y, 0.6, SOLDER, "none"))
            else: dots.append(("dot", x, y, 0.42, HOLE, "none"))
    sc.box(B[0], B[1], -hc.BOARD, B[2], B[3], 0, BOARD, dots + [("seat", *s, ACCENT) for s in seats])

def seat(p):
    """The outline of a front part's body on the board."""
    l, r, u, d = {"pot": (4.75, 4.75, 4.9, 6.5), "jack": (4.5, 4.5, 6.0, 4.5), "enc": (5.85, 5.85, 6.0, 6.0), "btn": (3.0, 3.0, 3.0, 3.0)}[p["kind"]]
    return (p["cx"] - l, p["cy"] - u, p["cx"] + r, p["cy"] + d)

# ---------------- parts on the rear (mirrored coordinates) ----------------
def header_box(parts):
    """Outline, cavity, notch and pins of the power header in rear coordinates, from KiCad's box-header drawing."""
    j1 = {p[0]: (W - p[1], p[2]) for p in parts["J1"][1]}
    (x1, y1), along, across = j1["1"], (1 if j1["3"][0] > j1["1"][0] else -1), (1 if j1["2"][1] > j1["1"][1] else -1)
    span = lambda a, b, c, d: (min(x1 + a * along, x1 + b * along), min(y1 + c * across, y1 + d * across), max(x1 + a * along, x1 + b * along), max(y1 + c * across, y1 + d * across))
    return span(-5.1, 15.26, -3.18, 5.72), span(-3.91, 14.07, -1.98, 4.52), span(3.03, 7.13, -3.18, -1.98), j1

def header(sc, parts, z, st):
    outer, cavity, notch, pins = header_box(parts)
    marks = [("rect", cavity[0], cavity[1], cavity[2], cavity[3], st.side, st.stroke), ("rect", notch[0], notch[1] - 0.05, notch[2], notch[3] + 0.05, st.side, "none")]
    marks += [("dot", x, y, 0.55, RED if n in ("1", "2") else INK, "none") for n, (x, y) in pins.items()]
    sc.box(outer[0], outer[1], z, outer[2], outer[3], z + 9.0, st, marks)
    return outer, notch, pins

def socket_rows(parts):
    pads = [(W - p[1], p[2]) for p in parts["A1"][1]]
    xs = sorted({round(x, 2) for x, _ in pads})
    return xs, min(y for _, y in pads), max(y for _, y in pads), pads

def sockets(sc, parts, z, st):
    xs, y0, y1, pads = socket_rows(parts)
    for x in xs:
        sc.box(x - 1.27, y0 - 1.27, z, x + 1.27, y1 + 1.27, z + hc.SEED_SOCKET, st, [("dot", px, py, 0.45, HOLE, "none") for px, py in pads if abs(px - x) < 0.1])

def seed(sc, parts, z, st):
    """The Daisy Seed with the underside of its pin strips at height z, USB end towards the top edge."""
    xs, y0, y1, _ = socket_rows(parts)
    cx, cy, top = sum(xs) / 2, (y0 + y1) / 2, z + hc.SEED_SPACER + hc.SEED_BOARD
    for x in xs: sc.box(x - 1.27, y0 - 1.27, z, x + 1.27, y1 + 1.27, z + hc.SEED_SPACER, DARK if st is PART else st)
    sc.box(cx - 9, cy - 25.5, z + hc.SEED_SPACER, cx + 9, cy + 25.5, top, st)
    sc.box(cx - 4, cy - 26.5, top, cx + 4, cy - 20.9, top + 2.7, PART if st is NEW else DARK)       # the USB socket
    for a, b, c, d, h in ((-5, -9, 5, 1, 1.4), (-4, 4, 4, 15, 1.1), (-3.2, 18, 3.2, 23, 1.2)): sc.box(cx + a, cy + b, top, cx + c, cy + d, top + h, DARK)
    return cx, cy, top

# ---------------- parts on the front ----------------
def pot(sc, p, z, st):
    x, y = p["cx"], p["cy"]
    sc.box(x - 4.75, y - 4.9, z, x + 4.75, y + 6.5, z + hc.POT_FACE, st)
    sc.cyl(x, y, 3.5, z + hc.POT_FACE, z + hc.POT_FACE + hc.POT_BUSHING, st)
    sc.cyl(x, y, 3.0, z + hc.POT_FACE + hc.POT_BUSHING, z + hc.POT_FACE + hc.POT_SHAFT, st)

def jack(sc, p, z, st):
    x, y = p["cx"], p["cy"]
    sc.box(x - 4.5, y - 6.0, z, x + 4.5, y + 4.5, z + hc.JACK_FACE, st)
    sc.cyl(x, y, 3.0, z + hc.JACK_FACE, z + hc.JACK_FACE + hc.JACK_BUSHING, st, decals=[("dot", x, y, 1.8, st.side, st.stroke)])

def encoder(sc, z, st):
    x, y = ENC["cx"], ENC["cy"]
    sc.box(x - 5.85, y - 6.0, z, x + 5.85, y + 6.0, z + hc.ENC_BODY, st)
    sc.cyl(x, y, 3.5, z + hc.ENC_BODY, z + hc.ENC_BODY + hc.ENC_BUSHING, st)
    sc.cyl(x, y, 3.0, z + hc.ENC_BODY + hc.ENC_BUSHING, z + hc.ENC_TIP, st)

def button(sc, z, st):
    x, y = BTN["cx"], BTN["cy"]
    sc.box(x - 3, y - 3, z, x + 3, y + 3, z + 3.5, st)
    sc.cyl(x, y, 1.75, z + 3.5, z + hc.BUTTON_TOP, st)

def display(sc, parts, z, st):
    """The display on its pin strip with two plastic spacers; z is the underside of the lower spacer."""
    xs, y = [p[1] for p in parts["J3"][1]], parts["J3"][1][0][2]
    for k in (0, 1): sc.box(min(xs) - 1.27, y - 1.27, z + 2.54 * k, max(xs) + 1.27, y + 1.27, z + 2.54 * (k + 1), st)
    o, top = pl.OLED_PCB, z + hc.OLED_LIFT + hc.OLED_BOARD
    sc.box(o[0], o[1], z + hc.OLED_LIFT, o[2], o[3], top, st, [("dot", x, y, 0.5, INK, "none") for x in xs])
    sc.box(o[0] + 0.45, o[1] + 5.25, top, o[2] - 0.45, o[1] + 28.25, top + hc.OLED_GLASS, st,
           [("rect", pl.OLED_WIN[0], pl.OLED_WIN[1], pl.OLED_WIN[2], pl.OLED_WIN[3], "#f6f8fb", st.stroke)])

def panel(sc, z, st):
    holes = [("dot", p["cx"], p["cy"], pl.HOLE[p["kind"]] / 2, "#aab4be", st.stroke) for p in pl.parts]
    holes += [("rect", x - pl.SLOT[0] / 2, y - pl.SLOT[1] / 2, x + pl.SLOT[0] / 2, y + pl.SLOT[1] / 2, "#aab4be", st.stroke) for x, y in pl.MOUNT]
    holes += [("rect", pl.OLED_WIN[0], pl.OLED_WIN[1], pl.OLED_WIN[2], pl.OLED_WIN[3], "#aab4be", st.stroke)]
    sc.box(0, 0, z, W, pl.PANEL_H, z + hc.PANEL, st, holes)

def pot_nut(sc, p, z, st): sc.cyl(p["cx"], p["cy"], 5.0, z, z + hc.POT_NUT, st, n=6, decals=[("dot", p["cx"], p["cy"], 3.5, st.side, st.stroke)])
def jack_nut(sc, p, z, st): sc.cyl(p["cx"], p["cy"], 4.0, z, z + hc.JACK_NUT, st, n=20, decals=[("dot", p["cx"], p["cy"], 3.0, st.side, st.stroke)])
def knob(sc, p, z, st): sc.cyl(p["cx"], p["cy"], 6.0, z, z + 14.0, st, decals=[("rect", p["cx"] - 0.5, p["cy"] - 5.2, p["cx"] + 0.5, p["cy"] - 1.5, st.stroke, "none")])

def seated(sc, parts, st=PART):
    """Everything on the front of the board, panel not yet fitted."""
    display(sc, parts, 0, st); button(sc, 0, st); encoder(sc, 0, st)
    for p in POTS: pot(sc, p, 0, st)
    for p in JACKS: jack(sc, p, 0, st)

def under(sc):
    """The fitted front, seen from the rear side: the panel and the parts between it and the board."""
    below = -hc.BOARD - PANEL_Z
    sc.box(0, 0, below - hc.PANEL, W, pl.PANEL_H, below, PLATE)
    for p in POTS: sc.box(W - p["cx"] - 4.75, p["cy"] - 4.9, below, W - p["cx"] + 4.75, p["cy"] + 6.5, -hc.BOARD, PART)
    for p in JACKS: sc.box(W - p["cx"] - 4.5, p["cy"] - 6.0, below, W - p["cx"] + 4.5, p["cy"] + 4.5, -hc.BOARD, PART)

# ---------------- the drawings ----------------
def step1(parts, smd):
    sc = Scene()
    outer = header_box(parts)[0]
    rear_base(sc, parts, smd, target=("J1",), seats=[outer])
    outer, notch, pins = header(sc, parts, LIFT, NEW)
    cy = (outer[1] + outer[3]) / 2
    sc.arrow(outer[0], outer[3], LIFT, 0)
    for x, y in ((outer[2], outer[3]), (outer[0], outer[1])): sc.drop(x, y, LIFT, 0)
    sc.label("Power header", (outer[2], cy, LIFT + 9), 26, -14, ACCENT, bold=True)
    sc.label("notch towards|the top edge", ((notch[0] + notch[2]) / 2, notch[1], LIFT + 9), -30, -40)
    sc.label("-12V end: the cable's|red stripe goes here", (pins["1"][0], pins["2"][1], LIFT + 9), 34, 22, RED)
    sc.label("top edge", (B[0] + 14, B[1], 0), -30, -26, MUTED); sc.label("jack end", (B[0] + 10, B[3], -hc.BOARD), -46, 40, MUTED)
    return sc

def step2(parts, smd):
    sc = Scene()
    xs, y0, y1, _ = socket_rows(parts)
    rear_base(sc, parts, smd, target=("A1",), seats=[(x - 1.27, y0 - 1.27, x + 1.27, y1 + 1.27) for x in xs]); header(sc, parts, 0, PART)
    sockets(sc, parts, LIFT, NEW)
    cx, cy, top = seed(sc, parts, LIFT + hc.SEED_SOCKET, PART)
    for x in xs: sc.arrow(x - 1.27, y1 + 1.27, LIFT, 0)
    sc.label("2 socket strips", (xs[0] - 1.27, cy + 16, LIFT + 3), -120, 60, ACCENT, bold=True)
    sc.label("the Seed, pushed into the|sockets to hold them straight", (cx + 9, cy - 4, top), 34, -30)
    sc.label("USB end towards|the top edge", (cx, cy - 26.5, top + 2.7), -40, -44)
    return sc

def step3(parts, smd):
    sc = Scene(); rear_base(sc, parts, smd); outer, notch, pins = header(sc, parts, 0, PART); sockets(sc, parts, 0, PART)
    cx, cy = (outer[0] + outer[2]) / 2, (outer[1] + outer[3]) / 2
    z = 9.0 + 16
    sc.box(outer[0] + 0.8, outer[1] + 1.2, z, outer[2] - 0.8, outer[3] - 1.2, z + 7, NEW)                 # the cable's plug
    right = pins["1"][0] > cx                                                                              # the ribbon's red edge is on pin 1's side
    lo, hi = cx - 6.35, cx + 6.35
    stripe = (hi - 1.1, hi) if right else (lo, lo + 1.1)
    sc.box(lo, outer[1] - 34, z + 5.2, hi, outer[1] + 1.2, z + 6.2, NEWPLATE, [("rect", stripe[0], outer[1] - 34, stripe[1], outer[1] + 1.2, RED, "none")])
    sc.arrow(outer[0] + 0.8, outer[3] - 1.2, z, 9.0)
    xs, y0, y1, _ = socket_rows(parts)
    gx = max(xs)                                                                                           # the right-hand socket, seen from the rear
    # The two probes go in holes at opposite corners of the sockets, never side by side: on 2026-11-27 probes in
    # the neighbouring holes 40 (ground) and 39 (Seed supply) touched and burned R1/R2.
    kx = min(xs)                                                                                           # the left-hand socket; its bottom hole is pin 20, ground
    sc.line((kx - 20, y1 + 6, 30), (kx, y1, hc.SEED_SOCKET), INK, 3.0)
    sc.line((gx + 24, y0 + 9, 30), (gx, y0 + 2.54, hc.SEED_SOCKET), RED, 3.0)
    sc.mark(kx, y1, hc.SEED_SOCKET, 2.6, INK); sc.mark(gx, y0 + 2.54, hc.SEED_SOCKET, 2.6, RED)
    sc.label("black probe: bottom hole of|the left-hand socket (ground)", (kx - 20, y1 + 6, 30), -150, 10)
    sc.label("red probe: right-hand socket,|second hole from the top,|expect +11.5 to +12 V", (gx + 24, y0 + 9, 30), 10, 6, RED)
    sc.label("red stripe at|the -12V end", ((stripe[0] + stripe[1]) / 2, outer[1] - 16, z + 6.2), 44, -34, RED)
    sc.label("power cable", (outer[0] + 0.8, cy, z + 3), -40, 30, ACCENT, bold=True)
    return sc

def step4(parts, smd):
    sc = Scene()
    xs, y = [p[1] for p in parts["J3"][1]], parts["J3"][1][0][2]
    front_base(sc, parts, ("J3",), [(min(xs) - 1.27, y - 1.27, max(xs) + 1.27, y + 1.27)])
    display(sc, parts, LIFT, NEW)
    sc.arrow(min(xs) - 1.27, y + 1.27, LIFT, 0)
    o = pl.OLED_PCB
    sc.label("Display, glass up", (o[2], o[1] + 20, LIFT + hc.OLED_LIFT + 1.2), 30, -22, ACCENT, bold=True)
    sc.label("7-pin strip with two|plastic spacers: 5 mm", (min(xs) - 1.27, y, LIFT + 2.5), -40, -30)
    sc.label("power header pins,|already soldered", (parts["J1"][1][0][1], parts["J1"][1][1][2], 0), -46, 44, MUTED)
    return sc

def lowered(sc, group):
    for p in group:
        s = seat(p); sc.drop(s[0], s[3], LIFT, 0, head=True)

def step5a(parts, smd):
    sc = Scene(); group = POTS + [ENC, BTN]
    front_base(sc, parts, ["SW1", "SW2"] + [f"RV{i}" for i in range(1, 10)], [seat(p) for p in group])
    display(sc, parts, 0, PART)
    button(sc, LIFT, NEW); encoder(sc, LIFT, NEW)
    for p in POTS: pot(sc, p, LIFT, NEW)
    lowered(sc, group)
    sc.label("9 pots", (POTS[2]["cx"] + 4.75, POTS[2]["cy"] + 2, LIFT + 6), 60, -10, ACCENT, bold=True)
    sc.label("encoder", (ENC["cx"] + 3, ENC["cy"], LIFT + hc.ENC_TIP), 26, -16, ACCENT, bold=True)
    sc.label("button", (BTN["cx"] + 1.75, BTN["cy"], LIFT + hc.BUTTON_TOP - 2), 70, -34, ACCENT, bold=True)
    sc.label("display,|already fitted", (pl.OLED_PCB[0], pl.OLED_PCB[1] + 10, hc.OLED_LIFT), -34, -24, MUTED)
    return sc

def step5b(parts, smd):
    sc = Scene()
    front_base(sc, parts, ["J2", "J4", "J5", "J6", "J7"], [seat(p) for p in JACKS])
    display(sc, parts, 0, PART); button(sc, 0, PART); encoder(sc, 0, PART)
    for p in POTS: pot(sc, p, 0, PART)
    for p in JACKS: jack(sc, p, LIFT, GREEN if p["name"] == "MIDI" else NEW)
    lowered(sc, JACKS)
    midi, last = JACKS[0], JACKS[-1]
    sc.label("green stereo jack|at MIDI", (midi["cx"] - 4.5, midi["cy"], LIFT + 5), -30, 30, GREEN.stroke, bold=True)
    sc.label("4 mono jacks", (last["cx"] + 4.5, last["cy"], LIFT + 5), 20, 20, ACCENT, bold=True)
    return sc

def step5c(parts, smd):
    sc = Scene(); front_base(sc, parts); seated(sc, parts)
    z = PANEL_Z + 26
    panel(sc, z, NEWPLATE)
    for p in POTS: pot_nut(sc, p, z + 16, NEW)
    for p in JACKS: jack_nut(sc, p, z + 16, NEW)
    for x, y in ((0, pl.PANEL_H), (W, pl.PANEL_H), (0, 0)): sc.arrow(x, y, z, PANEL_Z + 2)
    sc.label("Panel", (W, 8, z + hc.PANEL), 30, -30, ACCENT, bold=True)
    sc.label("washer and nut|on every pot", (POTS[2]["cx"] + 5, POTS[2]["cy"], z + 17), 50, -34, ACCENT)
    sc.label("nut on every jack: tighten until|the jack meets the panel", (JACKS[-1]["cx"] + 4, JACKS[-1]["cy"], z + 17), 16, 30, ACCENT)
    return sc

def step5d(parts, smd):
    sc = Scene(); under(sc); rear_base(sc, parts, smd, joints=True); header(sc, parts, 0, PART); sockets(sc, parts, 0, PART)
    mid = next(p for p in POTS if p["name"] == "DECAY")
    sc.label("solder at the orange dots:|one pin of each part first", (W - POTS[0]["cx"] + 4.8, POTS[0]["cy"], 0), 40, -50, JOINT, bold=True)
    sc.label("centre pots: between|the two sockets", (W - mid["cx"], mid["cy"] + 7.5, 0), -110, 120, JOINT)
    sc.label("panel, underneath", (4, pl.PANEL_H, -hc.BOARD - PANEL_Z), -30, 26, MUTED)
    return sc

def step6a(parts, smd):
    sc = Scene(); top = PANEL_Z + hc.PANEL
    front_base(sc, parts)
    for p in POTS + JACKS: sc.box(*seat(p)[:2], 0, *seat(p)[2:], PANEL_Z, PART)
    panel(sc, PANEL_Z, PLATE)
    for p in POTS:
        pot_nut(sc, p, top, PART); sc.cyl(p["cx"], p["cy"], 3.0, top + hc.POT_NUT, hc.POT_FACE + hc.POT_SHAFT, PART)
    for p in JACKS:
        jack_nut(sc, p, top, PART); sc.cyl(p["cx"], p["cy"], 3.0, top + hc.JACK_NUT, PANEL_Z + hc.JACK_BUSHING, PART, decals=[("dot", p["cx"], p["cy"], 1.8, PART.side, PART.stroke)])
    sc.cyl(ENC["cx"], ENC["cy"], 3.0, top, hc.ENC_TIP, PART); sc.cyl(BTN["cx"], BTN["cy"], 1.75, top, hc.BUTTON_TOP, PART)
    hover = hc.POT_FACE + hc.POT_SHAFT + 14
    for p in POTS + [ENC]:
        knob(sc, p, hover, NEW); sc.drop(p["cx"] - 6, p["cy"], hover, top + 1, head=True)
    sc.label("10 knobs: nine pots|and the encoder", (ENC["cx"] + 6, ENC["cy"], hover + 14), 20, -22, ACCENT, bold=True)
    return sc

def step6b(parts, smd):
    sc = Scene(); under(sc); rear_base(sc, parts, smd); header(sc, parts, 0, PART); sockets(sc, parts, 0, PART)
    cx, cy, top = seed(sc, parts, hc.SEED_SOCKET + LIFT, NEW)
    xs, y0, y1, _ = socket_rows(parts)
    for x in xs: sc.arrow(x - 1.27, y1 + 1.27, hc.SEED_SOCKET + LIFT, hc.SEED_SOCKET)
    sc.label("Daisy Seed", (cx + 9, cy, top), 30, -10, ACCENT, bold=True)
    sc.label("USB socket towards|the top edge", (cx, cy - 26.5, top + 2.7), -40, -46, ACCENT)
    sc.label("all 40 pins in,|no row shifted", (xs[0] - 1.27, y1 - 8, hc.SEED_SOCKET), -150, 96)
    return sc

def detail4(parts, smd):
    """Side view of the display's pin strip: two plastic spacers hold the display 5 mm above the board, clear of the power header's pins."""
    s, x0, base = 10.0, 30, 190                      # pixels per mm; left edge; top of the main board
    def rect(x, y, w, h, fill, stroke=INK, width=1.1): return f'<rect x="{x:.1f}" y="{y:.1f}" width="{w:.1f}" height="{h:.1f}" fill="{fill}" stroke="{stroke}" stroke-width="{width}"/>'
    def text(x, y, t, colour=INK, anchor="start", bold=False): return (f'<text x="{x:.1f}" y="{y:.1f}" {iso.FONT} font-size="14" fill="{colour}" text-anchor="{anchor}"'
                                                                    + (' font-weight="bold"' if bold else "") + f'>{t}</text>')
    def lead(x1, y1, x2, y2, colour=INK): return f'<line x1="{x1:.1f}" y1="{y1:.1f}" x2="{x2:.1f}" y2="{y2:.1f}" stroke="{colour}" stroke-width="0.9"/><circle cx="{x1:.1f}" cy="{y1:.1f}" r="1.8" fill="{colour}"/>'
    lift, db, glass, sp = hc.OLED_LIFT * s, hc.OLED_BOARD * s, hc.OLED_GLASS * s, 2.54 * s
    length = (pl.OLED_PCB[3] - pl.OLED_PCB[1]) * s
    out = [rect(x0 - 12, base, length + 50, hc.BOARD * s, BOARD.top),                                  # main board
           rect(x0 + 20, base - 6, 5, hc.BOARD * s + 16 + 6, DARK.side, INK, 0.8),                     # pin, below the board
           rect(x0 + 10, base - sp, sp, sp, PART.top), rect(x0 + 10, base - 2 * sp, sp, sp, NEW.top, ACCENT, 1.4),
           rect(x0, base - lift - db, length, db, NEW.top, ACCENT, 1.4),                               # the display's board
           rect(x0 + 20, base - lift - db - 22, 5, 22, DARK.side, INK, 0.8),                           # pin, above the display's board
           rect(x0 + 52, base - lift - db - glass, length - 62, glass, "#f6f8fb", ACCENT, 1.4)]
    for i in range(5): out.append(rect(x0 + 130 + i * 25.4, base - hc.POWER_TAILS * s, 6, hc.POWER_TAILS * s, SOLDER, INK, 0.8))
    dx = x0 + length + 18
    out += [f'<line x1="{dx}" y1="{base - lift:.1f}" x2="{dx}" y2="{base}" stroke="{ACCENT}" stroke-width="1.4"/>',
            f'<line x1="{dx - 5}" y1="{base - lift:.1f}" x2="{dx + 5}" y2="{base - lift:.1f}" stroke="{ACCENT}" stroke-width="1.4"/>',
            f'<line x1="{dx - 5}" y1="{base}" x2="{dx + 5}" y2="{base}" stroke="{ACCENT}" stroke-width="1.4"/>',
            text(dx + 9, base - lift / 2 + 4, "5 mm", ACCENT, bold=True),
            text(x0 + 60, base - lift - db - glass - 12, "display, glass up", ACCENT, bold=True),
            lead(x0 + 10 + sp, base - 1.5 * sp, x0 + 78, base - 1.5 * sp - 6, ACCENT), text(x0 + 82, base - 1.5 * sp - 2, "second spacer, from a spare strip", ACCENT),
            lead(x0 + 10 + sp, base - 0.5 * sp, x0 + 58, base + 36), text(x0 + 44, base + 52, "the strip's own spacer"),
            lead(x0 + 130 + 4 * 25.4 + 3, base - hc.POWER_TAILS * s / 2, x0 + 262, base + 36), text(x0 + 222, base + 52, "power header pins"),
            text(x0 + 110, base + 12.5, "main board", MUTED), text(x0 - 12, 20, "Side view", INK, bold=True)]
    w, h = x0 + length + 90, base + hc.BOARD * s + 46
    return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w:.0f} {h:.0f}" width="{w:.0f}" height="{h:.0f}"><title>Step 4: the two spacers, from the side</title><rect width="{w:.0f}" height="{h:.0f}" fill="#ffffff"/>' + "\n".join(out) + "</svg>\n"

VIEWS = [("step1", step1, "Step 1: the power header goes on the rear"), ("step2", step2, "Step 2: the Seed's sockets, held by the Seed"),
         ("step3", step3, "Step 3: power cable and meter probes"), ("step4", step4, "Step 4: the display on its raised pin strip"), ("step4-detail", detail4, ""),
         ("step5a", step5a, "Step 5: button, encoder and pots"), ("step5b", step5b, "Step 5: jacks"), ("step5c", step5c, "Step 5: panel and nuts"),
         ("step5d", step5d, "Step 5: where to solder, from the rear"), ("step6a", step6a, "Step 6: knobs"), ("step6b", step6b, "Step 6: the Seed plugs in")]

def draw(parts, smd, docs):
    for name, fn, title in VIEWS:
        made = fn(parts, smd)
        (docs / f"assembly-{name}.svg").write_text(made if isinstance(made, str) else made.svg(title))
        print(f"saved {docs / f'assembly-{name}.svg'}")
