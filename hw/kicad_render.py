#!/usr/bin/env python3
"""Makes 3D pictures of the module for showing: docs/renders/*.png.
KiCad's library has no 3D models for the pots, jacks, encoder, display or Seed, so simple ones
are built here from the dimensions in tools/height_check.py and tools/panel_layout.py, together
with the front panel and knobs. They go onto a temporary copy of the board, which KiCad's own
renderer then draws; the real board file is not touched. The panel's lettering is taken from
the panel board (hw/kicad_panel.py), stroke for stroke.
Needs KiCad's own Python; started with any python3 it restarts there.
Run: python3 hw/kicad_render.py"""
import math, os, re, subprocess, sys, tempfile
from pathlib import Path
KIPY = "/Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/3.9/bin/python3.9"
try:
    import pcbnew
except ImportError:
    os.execv(KIPY, [KIPY, *sys.argv])
HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / "tools")]
import sexpr as sx, kicad_libs as kl, panel_layout as pl, height_check as hc

OUT = HERE.parent / "docs" / "renders"
from pcb_place import ORIGIN
OX, OY = ORIGIN
PANEL_Z = hc.POT_FACE                   # underside of the panel above the board
BLACK, STEEL, KNOB, WHITE = (0.05, 0.05, 0.06), (0.75, 0.76, 0.78), (0.16, 0.17, 0.2), (0.95, 0.95, 0.95)
PANEL, GLASS, GLOW, SEED_YELLOW, GREEN = (0.1, 0.1, 0.12), (0.02, 0.02, 0.03), (0.3, 0.9, 1.0), (0.85, 0.7, 0.1), (0.1, 0.45, 0.2)

# A model is a list of (colour, shiny, points, faces). Coordinates are millimetres in the
# footprint's own frame as KiCad draws it in 2D (y down), z up from the board; flipped to
# KiCad's 3D convention (y up, units of 0.1 inch) only when written.
def box(c, x0, y0, x1, y1, z0, z1, shiny=0.2):
    p = [(x, y, z) for z in (z0, z1) for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))]
    return (c, shiny, p, [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)])

def cyl(c, cx, cy, r, z0, z1, shiny=0.2, n=40):
    ring = [(cx + r * math.cos(2 * math.pi * i / n), cy + r * math.sin(2 * math.pi * i / n)) for i in range(n)]
    p = [(x, y, z0) for x, y in ring] + [(x, y, z1) for x, y in ring]
    sides = [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)]
    return (c, shiny, p, sides + [tuple(range(n - 1, -1, -1)), tuple(range(n, 2 * n))])

def stroke(c, ax, ay, bx, by, w, z0, z1):
    """A straight line of width w as a thin flat bar."""
    d = math.hypot(bx - ax, by - ay) or 1.0
    nx, ny = -(by - ay) / d * w / 2, (bx - ax) / d * w / 2
    ex, ey = (bx - ax) / d * w / 2, (by - ay) / d * w / 2          # run the bar half a width past each end, like a round cap
    q = [(ax - ex - nx, ay - ey - ny), (bx + ex - nx, by + ey - ny), (bx + ex + nx, by + ey + ny), (ax - ex + nx, ay - ey + ny)]   # wound like box(), so it faces up
    return (c, 0.1, [(x, y, z) for z in (z0, z1) for x, y in q], [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)])

def lettering(tmp):
    """The panel board's lettering as [(ax, ay, bx, by, width)] in panel millimetres: KiCad plots the
    front silkscreen as a drawing, and its letter strokes are read back from that."""
    board = kl.OUT / "panel" / f"{kl.NAME}-panel.kicad_pcb"
    if not board.exists(): return []
    svg = Path(tmp) / "lettering.svg"
    subprocess.run([str(sx.CLI), "pcb", "export", "svg", "--mode-single", "--page-size-mode", "2", "--exclude-drawing-sheet", "--layers", "F.SilkS,Edge.Cuts",
                    "-o", str(svg), str(board)], capture_output=True, check=True)
    out = []
    for group in svg.read_text().split("<g style=")[1:]:
        width = re.search(r"stroke-width:([\d.]+)", group)
        for text in re.findall(r'<g class="stroked-text">(.*?)</g>', group, re.S):
            for d in re.findall(r'<path d="([^"]*)"', text):
                pts = [tuple(map(float, xy)) for xy in re.findall(r"[ML]\s*([\d.-]+)[ ,]+([\d.-]+)", d)]
                out += [(*a, *b, float(width.group(1))) for a, b in zip(pts, pts[1:])]
    return out

def write(path, model):
    out = ["#VRML V2.0 utf8"]
    for (r, g, b), shiny, pts, faces in model:
        glow = f" emissiveColor {r} {g} {b}" if (r, g, b) == GLOW else ""
        out.append(f"Shape {{ appearance Appearance {{ material Material {{ diffuseColor {r} {g} {b} specularColor {shiny} {shiny} {shiny} shininess {shiny}{glow} }} }}\n"
                   "geometry IndexedFaceSet { solid FALSE coord Coordinate { point [ "
                   + ", ".join(f"{x / 2.54:.4f} {-y / 2.54:.4f} {z / 2.54:.4f}" for x, y, z in pts) + " ] } coordIndex [ "
                   + ", ".join(",".join(map(str, reversed(f))) + ",-1" for f in faces) + " ] } }")
    path.write_text("\n".join(out) + "\n")

def knob(cx, cy, d, top):
    z0 = PANEL_Z + hc.PANEL + 2.6
    # the pointer runs along the footprint's +x, which is "up" on the panel once the part is turned into place
    return [cyl(KNOB, cx, cy, d / 2, z0, top, 0.3), box(WHITE, cx + 1.0, cy - 0.5, cx + d / 2 - 0.6, cy + 0.5, top, top + 0.15)]

def pot():                              # footprint frame: pin 1 at 0,0, shaft at 7.5, 2.5
    x, y = 7.5, 2.5
    return [box(STEEL, x - 6.5, y - 4.75, x + 4.9, y + 4.75, 0, hc.POT_FACE, 0.6), cyl(STEEL, x, y, 3.5, hc.POT_FACE, hc.POT_FACE + hc.POT_BUSHING, 0.6),
            cyl(STEEL, x, y, 5.0, PANEL_Z + hc.PANEL, PANEL_Z + hc.PANEL + 2.4, 0.6, 6), cyl(STEEL, x, y, 3.0, 0, hc.POT_FACE + hc.POT_SHAFT, 0.6)]

def jack(nut):                          # footprint frame: sleeve pad at 0,0, hole centre at 0, 6.48
    y, lift = 6.48, PANEL_Z - hc.JACK_FACE
    return [box(BLACK, -4.5, y - 6.0, 4.5, y + 4.5, lift, PANEL_Z), cyl(STEEL, 0, y, 3.0, PANEL_Z, PANEL_Z + hc.JACK_BUSHING, 0.6),
            cyl(nut, 0, y, 4.0, PANEL_Z + hc.PANEL, PANEL_Z + hc.PANEL + hc.JACK_NUT, 0.6), cyl(BLACK, 0, y, 1.8, PANEL_Z, PANEL_Z + hc.JACK_BUSHING + 0.05)]

def encoder():                          # footprint frame: pad A at 0,0, shaft at 7.5, 2.5
    x, y, top = 7.5, 2.5, hc.ENC_BODY + hc.ENC_BUSHING
    return [box(STEEL, x - 5.85, y - 6.0, x + 5.85, y + 6.0, 0, hc.ENC_BODY, 0.6), cyl(STEEL, x, y, 3.5, hc.ENC_BODY, top, 0.6), cyl(STEEL, x, y, 3.0, top, hc.ENC_TIP, 0.6)]

def oled():                             # footprint frame: pin 1 at 0,0, pins along +y, module towards -x
    z, top, mid = hc.OLED_LIFT, 2.0, 7.62
    wave = [(top - 14.7 + 4.5 * (0.62 * math.sin(2 * math.pi * i / 60) + 0.3 * math.sin(6 * math.pi * i / 60 + 0.6) + 0.14 * math.sin(14 * math.pi * i / 60)),
             mid - 13.5 + 27.0 * i / 60) for i in range(61)]
    return ([box(BLACK, -1.27, -1.27, 1.27, 16.51, 0, z), box((0.05, 0.1, 0.35), top - 33.5, mid - 17.7, top, mid + 17.7, z, z + hc.OLED_BOARD),
             box(GLASS, top - 28.25, mid - 17.25, top - 5.25, mid + 17.25, z + hc.OLED_BOARD, z + hc.OLED_BOARD + hc.OLED_GLASS, 0.8)]
            + [box(GLOW, min(a[0], b[0]) - 0.2, min(a[1], b[1]) - 0.05, max(a[0], b[0]) + 0.2, max(a[1], b[1]) + 0.05,
                   z + hc.OLED_BOARD + hc.OLED_GLASS, z + hc.OLED_BOARD + hc.OLED_GLASS + 0.05) for a, b in zip(wave, wave[1:])])

def seed():                             # footprint frame: pin 1 at 0,0, pin 40 at 15.24, 0, pin 20 at 0, 48.26
    z = hc.SEED_SOCKET + hc.SEED_SPACER
    cx, cy = 7.62, 24.13
    return ([box(BLACK, x - 1.27, -1.27, x + 1.27, 49.53, 0, z) for x in (0, 15.24)]
            + [box(SEED_YELLOW, cx - 9, cy - 25.5, cx + 9, cy + 25.5, z, z + hc.SEED_BOARD), box(STEEL, cx - 4, cy - 26.5, cx + 4, cy - 20.9, z + hc.SEED_BOARD, z + hc.SEED_BOARD + 2.7, 0.7),
               box(BLACK, cx - 5, cy - 9, cx + 5, cy + 1, z + hc.SEED_BOARD, z + hc.SEED_BOARD + 1.4), box(BLACK, cx - 4, cy + 4, cx + 4, cy + 15, z + hc.SEED_BOARD, z + hc.SEED_BOARD + 1.1),
               box(BLACK, cx - 3.2, cy + 18, cx + 3.2, cy + 23, z + hc.SEED_BOARD, z + hc.SEED_BOARD + 1.2)])

def panel(strokes):                     # panel frame: its top-left corner at 0,0
    x0, y0, x1, y1 = pl.OLED_WIN
    top = PANEL_Z + hc.PANEL
    slabs = [(0, 0, pl.PANEL_W, y0), (0, y1, pl.PANEL_W, pl.PANEL_H), (0, y0, x0, y1), (x1, y0, pl.PANEL_W, y1)]
    return [box(PANEL, *s, PANEL_Z, top, 0.25) for s in slabs] + [stroke(WHITE, *seg, top, top + 0.03) for seg in strokes] + [cyl((0.45, 0.46, 0.48), x, y, 2.6, PANEL_Z + hc.PANEL, PANEL_Z + hc.PANEL + 1.2, 0.7) for x, y in pl.MOUNT]

def dress(board, models, with_panel):
    """Hang the home-made models on the footprints of an in-memory board."""
    def give(fp, name):
        fp.Models().clear()
        m = pcbnew.FP_3DMODEL()
        m.m_Filename = str(models / f"{name}.wrl")
        fp.Add3DModel(m)
    for fp in board.GetFootprints():
        ref = fp.GetReference()
        name = "pot" if ref.startswith("RV") else "encoder" if ref == "SW1" else "oled" if ref == "J3" else "seed" if ref == "A1" else \
               "jack_midi" if ref == "J2" else "jack" if ref in ("J4", "J5", "J6", "J7") else None
        if name: give(fp, name + ("_knob" if with_panel and name in ("pot", "encoder") else ""))
    if with_panel:
        fp = pcbnew.FOOTPRINT(board)
        fp.SetReference("PANEL"); fp.SetAttributes(pcbnew.FP_BOARD_ONLY); fp.Reference().SetVisible(False)
        board.Add(fp); fp.SetPosition(pcbnew.VECTOR2I(pcbnew.FromMM(OX), pcbnew.FromMM(OY)))
        give(fp, "panel")

# picture name: (with panel and knobs, kicad-cli side, rotation "x,y,z", zoom, perspective)
# The straight-on views are drawn without perspective, so the display sits squarely in its window.
VIEWS = {"front": (True, "top", "0,0,0", 0.72, False), "front-angle": (True, "top", "-38,0,-28", 0.68, True), "rear-angle": (True, "bottom", "-38,0,-28", 0.72, True),
         "board-front": (False, "top", "-38,0,-28", 0.8, True), "board-rear": (False, "bottom", "0,0,0", 0.9, False)}

if __name__ == "__main__":
    which = sys.argv[1] if len(sys.argv) > 1 else ""
    if which in ("--with-panel", "--bare"):     # one in-memory board per process
        tmp = Path(sys.argv[2])
        board = pcbnew.LoadBoard(str(kl.OUT / f"{kl.NAME}.kicad_pcb"))
        dress(board, tmp / "3d", which == "--with-panel")
        pcbnew.SaveBoard(str(tmp / f"{which[2:]}.kicad_pcb"), board)
        sys.exit(0)
    OUT.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        (tmp / "3d").mkdir()
        knobs = {"pot": knob(7.5, 2.5, 12.0, PANEL_Z + hc.PANEL + 15.0), "encoder": knob(7.5, 2.5, 13.0, PANEL_Z + hc.PANEL + 15.0)}
        parts = {"pot": pot(), "encoder": encoder(), "oled": oled(), "seed": seed(), "jack": jack(STEEL), "jack_midi": jack(GREEN), "panel": panel(lettering(tmp))}
        for name, model in parts.items(): write(tmp / "3d" / f"{name}.wrl", model)
        for name, extra in knobs.items(): write(tmp / "3d" / f"{name}_knob.wrl", parts[name] + extra)
        for flag in ("--with-panel", "--bare"): subprocess.run([KIPY, str(Path(__file__).resolve()), flag, str(tmp)], check=True, capture_output=True)
        for name, (with_panel, side, rotate, zoom, perspective) in VIEWS.items():
            r = subprocess.run([str(sx.CLI), "pcb", "render", "--side", side, "--rotate", rotate, "--zoom", str(zoom), *(["--perspective"] if perspective else []), "--quality", "high",
                                "--background", "opaque", "-w", "2000", "-h", "2000", "-o", str(OUT / f"{name}.png"),
                                str(tmp / ("with-panel.kicad_pcb" if with_panel else "bare.kicad_pcb"))], capture_output=True, text=True)
            print(("saved " if r.returncode == 0 else "FAILED ") + str(OUT / f"{name}.png") + ("" if r.returncode == 0 else "\n" + r.stderr[-400:]))
