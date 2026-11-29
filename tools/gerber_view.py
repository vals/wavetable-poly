#!/usr/bin/env python3
"""Draws the manufacturing files themselves (fab/*/*.g*, *.drl) as SVG pictures, without KiCad:
a second reading of the Gerber and drill files by a program that shares no code with the one
that wrote them. Understands what KiCad writes: circle, rectangle, obround and RoundRect
apertures, straight and arc draws, regions, clear polarity, drilled holes and slots.
Run: python3 tools/gerber_view.py OUTDIR      (writes OUTDIR/main-*.svg and OUTDIR/panel-*.svg)"""
import re, sys
from pathlib import Path
FAB = Path(__file__).resolve().parent.parent / "fab"

def gerber(path):
    """-> list of (dark?, svg element text) in file order, and the bounding box of what was drawn."""
    text = path.read_text()
    aps, out, box = {}, [], [1e9, 1e9, -1e9, -1e9]
    x = y = 0.0; ap = None; dark = True; mode = 1; region = None
    def grow(px, py, r=0.0):
        box[0], box[1], box[2], box[3] = min(box[0], px - r), min(box[1], py - r), max(box[2], px + r), max(box[3], py + r)
    def num(s): return int(s) / 1e6
    for raw in re.findall(r"%[^%]*%|[^*%]+\*", text):
        c = raw.strip().strip("%").rstrip("*").strip()
        if raw.startswith("%"):
            if c.startswith("FS"): assert c.startswith("FSLAX46Y46"), c
            elif c.startswith("MO"): assert c.startswith("MOMM"), c
            elif c.startswith("LP"): dark = c[2] == "D"
            elif c.startswith("ADD"):
                m = re.match(r"ADD(\d+)([A-Za-z]+),?(.*?)\*?$", c.split("*")[0]); aps[int(m[1])] = (m[2], [float(v) for v in m[3].split("X") if v])
            elif c.startswith("AM"): assert c.startswith("AMRoundRect"), f"unknown aperture macro in {path.name}: {c[:30]}"
            else: assert c[:2] in ("TF", "TA", "TD", "TO"), f"unknown command in {path.name}: {c[:30]}"
            continue
        if c.startswith("G04"): continue
        if c in ("G01", "G02", "G03"): mode = int(c[1:]); continue
        if c in ("G75", "M02", ""): continue
        if c == "G36": region = []; continue
        if c == "G37":
            for ring in region:
                if len(ring) > 2: out.append((dark, "<path d=\"M" + " L".join(f"{a:.4f},{b:.4f}" for a, b in ring) + "Z\" class=\"f\"/>"))
            region = None; continue
        m = re.fullmatch(r"D(\d+)", c)
        if m and int(m[1]) >= 10: ap = int(m[1]); continue
        m = re.fullmatch(r"(G0[123])?(?:X(-?\d+))?(?:Y(-?\d+))?(?:I(-?\d+))?(?:J(-?\d+))?(?:D0?([123]))?", c)
        assert m, f"cannot read {c!r} in {path.name}"
        if m[1]: mode = int(m[1][1:])
        nx, ny = num(m[2]) if m[2] else x, num(m[3]) if m[3] else y
        op = int(m[6]) if m[6] else 1
        if region is not None:
            assert mode == 1, "arc in a region"
            if op == 2: region.append([(nx, ny)])
            else: region[-1].append((nx, ny))
            grow(nx, ny)
        elif op == 1:
            kind, p = aps[ap]; assert kind == "C", f"draw with a {kind} aperture in {path.name}"
            w = max(p[0], 0.02)
            if mode == 1: out.append((dark, f'<line x1="{x:.4f}" y1="{y:.4f}" x2="{nx:.4f}" y2="{ny:.4f}" stroke-width="{w}" fill="none"/>'))
            else:
                i, j = num(m[4] or "0"), num(m[5] or "0"); r = (i * i + j * j) ** 0.5
                if abs(nx - x) < 1e-9 and abs(ny - y) < 1e-9: out.append((dark, f'<circle cx="{x + i:.4f}" cy="{y + j:.4f}" r="{r:.4f}" stroke-width="{w}" fill="none"/>'))
                else:
                    import math
                    a0, a1 = math.atan2(-j, -i), math.atan2(ny - y - j, nx - x - i)
                    sweep = (a1 - a0) % (2 * math.pi) if mode == 3 else (a0 - a1) % (2 * math.pi)
                    out.append((dark, f'<path d="M{x:.4f},{y:.4f} A{r:.4f},{r:.4f} 0 {int(sweep > math.pi)} {int(mode == 3)} {nx:.4f},{ny:.4f}" stroke-width="{w}" fill="none"/>'))
                grow(x + i, y + j, r)
            grow(x, y, w / 2); grow(nx, ny, w / 2)
        elif op == 3:
            kind, p = aps[ap]
            if kind == "C": out.append((dark, f'<circle cx="{nx:.4f}" cy="{ny:.4f}" r="{p[0] / 2}" class="f"/>')); r = p[0] / 2
            elif kind in ("R", "O"):
                rx = min(p[0], p[1]) / 2 if kind == "O" else 0
                out.append((dark, f'<rect x="{nx - p[0] / 2:.4f}" y="{ny - p[1] / 2:.4f}" width="{p[0]}" height="{p[1]}" rx="{rx}" class="f"/>')); r = max(p[0], p[1]) / 2
            else:
                assert kind == "RoundRect", kind
                pts = " ".join(f"{nx + p[k]:.4f},{ny + p[k + 1]:.4f}" for k in (1, 3, 5, 7))
                out.append((dark, f'<polygon points="{pts}" stroke-width="{2 * p[0]}" stroke-linejoin="round" class="rr"/>')); r = max(abs(v) for v in p[1:]) + p[0]
            grow(nx, ny, r)
        x, y = nx, ny
    return out, box

def drill(path):
    out, tools, d = [], {}, None
    for line in path.read_text().splitlines():
        m = re.match(r"T(\d+)C([\d.]+)", line)
        if m: tools[int(m[1])] = float(m[2]); continue
        m = re.fullmatch(r"T(\d+)", line)
        if m: d = tools[int(m[1])]; continue
        m = re.fullmatch(r"X(-?[\d.]+)Y(-?[\d.]+)(?:G85X(-?[\d.]+)Y(-?[\d.]+))?", line)
        if m:
            x0, y0 = float(m[1]), float(m[2]); x1, y1 = (float(m[3]), float(m[4])) if m[3] else (x0, y0)
            out.append(f'<line x1="{x0}" y1="{y0}" x2="{x1}" y2="{y1}" stroke-width="{d}" fill="none"/>')
    return out

def sheet(box, layers, mirror=False, bg="#0b1a12", scale=16):
    """layers: [(colour, opacity, [(dark, element)] or [element])]"""
    x0, y0, x1, y1 = box[0] - 1, box[1] - 1, box[2] + 1, box[3] + 1
    w, h = x1 - x0, y1 - y0
    tf = f"translate({x1 if mirror else -x0:.4f},{y1:.4f}) scale({-1 if mirror else 1},-1)"
    s = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w:.3f} {h:.3f}" width="{w * scale:.0f}" height="{h * scale:.0f}">',
         f'<rect width="{w:.3f}" height="{h:.3f}" fill="{bg}"/>', f'<g transform="{tf}" stroke-linecap="round">']
    for colour, opacity, items in layers:
        s.append(f'<g opacity="{opacity}">')
        for it in items:
            dark, el = it if isinstance(it, tuple) else (True, it)
            col = colour if dark else bg
            if 'class="f"' in el: s.append(el.replace("/>", f' fill="{col}" stroke="none"/>'))
            elif 'class="rr"' in el: s.append(el.replace("/>", f' fill="{col}" stroke="{col}"/>'))
            else: s.append(el.replace("/>", f' stroke="{col}"/>'))
        s.append("</g>")
    return "\n".join(s + ["</g></svg>\n"])

def main(outdir):
    outdir.mkdir(parents=True, exist_ok=True)
    for board, stem in (("main", "wavetable-poly"), ("panel", "wavetable-poly-panel")):
        d = FAB / board
        L = {p.suffix[1:]: gerber(p) for p in sorted(d.glob(f"{stem}-*.g*")) if p.suffix != ".gbrjob"}
        box = L["gm1"][1]
        holes = drill(d / f"{stem}-PTH.drl") + drill(d / f"{stem}-NPTH.drl")
        edge, hole = ("#ffffff", 1, L["gm1"][0]), ("#000000", 1, holes)
        names = {"gtl": "F_Cu", "g1": "In1_Cu", "g2": "In2_Cu", "gbl": "B_Cu", "gts": "F_Mask", "gbs": "B_Mask", "gto": "F_Silk", "gbo": "B_Silk", "gtp": "F_Paste", "gbp": "B_Paste"}
        for ext, name in names.items():
            if ext not in L: continue
            rear = name.startswith("B_")
            (outdir / f"{board}-{name}.svg").write_text(sheet(box, [("#d9a441", 1, L[ext][0]), edge, hole], mirror=rear))
            print(f"{board}-{name}: {len(L[ext][0])} items, extent {L[ext][1][2] - L[ext][1][0]:.2f} x {L[ext][1][3] - L[ext][1][1]:.2f} mm" if L[ext][0] else f"{board}-{name}: empty")
        for side, cu, mask, silk, paste in (("front", "gtl", "gts", "gto", "gtp"), ("rear", "gbl", "gbs", "gbo", "gbp")):
            layers = [("#b8862e", 1, L[cu][0]), ("#e8e1c9", 0.55, L[mask][0]), ("#ffffff", 1, [i for i in L[silk][0] if i[0]]), edge, hole]     # without the shapes that cut lettering away over pads
            (outdir / f"{board}-{side}.svg").write_text(sheet(box, layers, mirror=side == "rear"))
        print(f"{board}: outline {box[2] - box[0]:.2f} x {box[3] - box[1]:.2f} mm, {len(holes)} holes and slots")

if __name__ == "__main__":
    main(Path(sys.argv[1]))
