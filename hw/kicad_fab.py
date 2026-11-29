#!/usr/bin/env python3
"""Writes what a board maker needs, for both boards, into fab/:
  fab/main/    Gerbers (four copper layers, masks, paste, silkscreen, outline), drill files and
               drill map, and for assembly a placement file and parts list of the rear-side
               surface-mount parts, plus a list of the parts soldered by hand
  fab/panel/   Gerbers and drill files of the front panel
  fab/*.zip    Gerbers and drill files of each board zipped, as board makers take them
  fab/README.md  what to tell the maker, and what to check before ordering
It refuses to run unless every check on both boards passes, and it checks what it wrote: that
each file is there, that the outline in the Gerbers has the board's size, that the drill files
hold exactly the holes KiCad counts on the board, and that placement file and parts list agree.
Run: python3 hw/kicad_fab.py"""
import csv, json, re, shutil, subprocess, sys, zipfile
from collections import Counter
from pathlib import Path
HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / "tools")]
import sexpr as sx, kicad_libs as kl, panel_layout as pl
from pcb_place import ORIGIN

REV = "0.1"
FAB = HERE.parent / "fab"
SCH = kl.OUT / f"{kl.NAME}.kicad_sch"
BOARDS = {      # name: (board file, layers to plot, width, height)
    "main": (kl.OUT / f"{kl.NAME}.kicad_pcb", "F.Cu,In1.Cu,In2.Cu,B.Cu,F.Mask,B.Mask,F.Paste,B.Paste,F.SilkS,B.SilkS,Edge.Cuts", pl.PCB[2] - pl.PCB[0], pl.PCB[3] - pl.PCB[1]),
    "panel": (kl.OUT / "panel" / f"{kl.NAME}-panel.kicad_pcb", "F.Cu,B.Cu,F.Mask,B.Mask,F.SilkS,B.SilkS,Edge.Cuts", pl.PANEL_W, pl.PANEL_H),
}
CHECKS = ["hw/kicad_check.py", "hw/kicad_review.py", "hw/kicad_panel.py", "tools/height_check.py", "tools/panel_layout.py"]

def cli(*args):
    r = subprocess.run([str(sx.CLI), *map(str, args)], capture_output=True, text=True)
    if r.returncode: sys.exit(f"kicad-cli {' '.join(map(str, args))} failed:\n{r.stdout}{r.stderr}")

def export(name):
    board, layers, _, _ = BOARDS[name]
    out = FAB / name
    shutil.rmtree(out, ignore_errors=True); out.mkdir(parents=True)
    cli("pcb", "export", "gerbers", "-o", f"{out}/", "--layers", layers, "--subtract-soldermask", board)
    cli("pcb", "export", "drill", "-o", f"{out}/", "--format", "excellon", "--excellon-units", "mm", "--excellon-separate-th", "--generate-map", "--map-format", "pdf", board)
    cli("pcb", "export", "stats", "--format", "json", "-o", out / "board-statistics.json", board)
    return json.loads((out / "board-statistics.json").read_text())

def outline(gerber):
    """Width and height in mm of everything drawn in a Gerber file (used on the outline layer)."""
    text = gerber.read_text()
    digits = int(re.search(r"%FSLAX\d(\d)Y\d\d\*%", text).group(1))
    assert "%MOMM*%" in text, "Gerber is not in millimetres"
    pts = [(int(x) / 10 ** digits, int(y) / 10 ** digits) for x, y in re.findall(r"^X(-?\d+)Y(-?\d+)(?:I-?\d+J-?\d+)?D0[123]\*$", text, re.M)]
    xs, ys = zip(*pts)
    return max(xs) - min(xs), max(ys) - min(ys)

def gerbers(folder):
    return sorted(f for f in folder.iterdir() if re.fullmatch(r"\.g(tl|bl|\d+|ts|bs|tp|bp|to|bo|m1)", f.suffix.lower()))

def drilled(folder):
    """Holes per tool diameter in the Excellon files of a folder: {(diameter mm, plated): count}."""
    out = Counter()
    for f in folder.glob("*.drl"):
        plated, tools, tool = "NPTH" not in f.name, {}, None
        for line in f.read_text().splitlines():
            m = re.fullmatch(r"T(\d+)C([\d.]+)", line)
            if m: tools[m.group(1)] = float(m.group(2))
            elif re.fullmatch(r"T\d+", line): tool = tools[line[1:]]
            elif line.startswith(("X", "G00X", "G85")) or "G85" in line: out[(round(tool, 3), plated)] += 1
    return out

def positions(drl):
    """Centre of every hole in an Excellon file, in panel millimetres (a slot counts once, at its middle)."""
    out = []
    for line in drl.read_text().splitlines():
        pts = [(float(x) - ORIGIN[0], -float(y) - ORIGIN[1]) for x, y in re.findall(r"X(-?[\d.]+)Y(-?[\d.]+)", line)]
        if line.startswith("X") and pts: out.append(tuple(round(sum(c) / len(pts), 3) for c in zip(*pts)))
    return sorted(out)

def counted(stats):
    """The same table from KiCad's board statistics: a slot is drilled with a tool as wide as the slot."""
    out = Counter()
    for h in stats["drill_holes"]:
        x, y = float(h["x_size"].split()[0]), float(h["y_size"].split()[0])
        out[(round(min(x, y), 3), h["plated"])] += h["count"]
    return out

def assembly(out):
    """Placement file and parts lists for the main board. Returns (parts placed, parts by hand, lines of trouble)."""
    cli("pcb", "export", "pos", "--format", "csv", "--units", "mm", "--side", "back", "--smd-only", "--exclude-dnp", "-o", out / "placement-rear.csv", BOARDS["main"][0])
    cli("sch", "export", "bom", "--fields", "Reference,Value,Footprint,MPN,LCSC,${QUANTITY}", "--labels", "Designator,Comment,Footprint,MPN,LCSC,Quantity",
        "--group-by", "Value,Footprint,MPN,LCSC", "--ref-range-delimiter", "", "-o", out / "parts-all.csv", SCH)
    placed = {row["Ref"] for row in csv.DictReader((out / "placement-rear.csv").open())}
    rows = list(csv.DictReader((out / "parts-all.csv").open()))
    smd = [r for r in rows if set(r["Designator"].split(",")) <= placed]
    hand = [r for r in rows if not set(r["Designator"].split(",")) & placed]
    bad = [f"parts list line {r['Designator']} is partly placed, partly not" for r in rows if r not in smd and r not in hand]
    listed = {ref for r in smd for ref in r["Designator"].split(",")}
    if listed != placed: bad.append(f"placement file and parts list differ: {sorted(listed ^ placed)}")
    bad += [f"no supplier part number for {r['Designator']}" for r in smd if not re.fullmatch(r"C\d+", r["LCSC"])]
    for path, part, supplier in ((out / "parts-rear-smd.csv", smd, True), (out / "parts-by-hand.csv", hand, False)):
        with path.open("w", newline="") as f:
            w = csv.writer(f)
            w.writerow(["Comment", "Designator", "Footprint", *(["LCSC Part #"] if supplier else []), "MPN", "Quantity"])
            for r in part: w.writerow([r["Comment"], r["Designator"], r["Footprint"].split(":")[-1], *([r["LCSC"]] if supplier else []), r["MPN"], r["Quantity"]])
    # the same two lists under the column names JLCPCB's assembly upload asks for (its KiCad help article, read 2026-11-18)
    with (out / "jlcpcb-bom.csv").open("w", newline="") as f:
        w = csv.writer(f); w.writerow(["Comment", "Designator", "Footprint", "JLCPCB Part #"])
        for r in smd: w.writerow([r["Comment"], r["Designator"], r["Footprint"].split(":")[-1], r["LCSC"]])
    with (out / "jlcpcb-cpl.csv").open("w", newline="") as f:
        w = csv.writer(f); w.writerow(["Designator", "Mid X", "Mid Y", "Rotation", "Layer"])
        for r in csv.DictReader((out / "placement-rear.csv").open()):
            assert r["Side"] == "bottom", r
            # JLCPCB turns rear-side parts the other way round from KiCad: with KiCad's own angles its preview
            # (2026-11-18) showed every rear part at 0 or 180 degrees half a turn out and those at +-90 right
            # Its library also draws some packages at a different zero angle than KiCad's footprints; the extra
            # turns below are what its preview needed for pin 1 to land on pad 1 (same day).
            extra = next((a for k, a in (("SOIC-8", 270), ("SMDIP-6", 270), ("SOT-23", 180)) if r["Package"].startswith(k)), 0)
            rot = (180 - float(r["Rot"]) + extra) % 360
            w.writerow([r["Ref"], f"{float(r['PosX']):.4f}mm", f"{float(r['PosY']):.4f}mm", f"{rot:g}", "Bottom"])
    (out / "parts-all.csv").unlink()
    return len(placed), sum(int(r["Quantity"]) for r in hand), bad

def readme(facts):
    m, p = facts["main"], facts["panel"]
    slots = sorted({f"{h['x_size'].split()[0].rstrip('0').rstrip('.')} x {h['y_size'].split()[0].rstrip('0').rstrip('.')}" for h in m["drill_holes"] if h["shape"] == "Slot"})
    return f"""# Fabrication files, rev {REV}

Written by `hw/kicad_fab.py` from the two KiCad boards. Do not edit: change the design and run it again.

## What is here

| File | For |
|---|---|
| `{kl.NAME}-main-rev{REV}.zip` | Main board: Gerbers and drill files, zipped for upload |
| `{kl.NAME}-panel-rev{REV}.zip` | Front panel: Gerbers and drill files, zipped for upload |
| `main/placement-rear.csv` | Assembly: where each rear-side surface-mount part goes |
| `main/parts-rear-smd.csv` | Assembly: the parts the maker fits ({facts['placed']} parts), each with its JLCPCB/LCSC part number |
| `main/jlcpcb-bom.csv`, `main/jlcpcb-cpl.csv` | The same parts list and placement file under the column names JLCPCB's upload form asks for |
| `main/parts-by-hand.csv` | The {facts['by_hand']} parts in the schematic that we solder ourselves |
| `main/*-drl_map.pdf`, `panel/*-drl_map.pdf` | Drawings of the holes, for checking by eye |
| `main/`, `panel/` | The unzipped Gerbers and drill files |

## What to tell the board maker

| | Main board | Front panel |
|---|---|---|
| Size | {m['board']['width'].split()[0].rstrip('0').rstrip('.')} x {m['board']['height'].split()[0].rstrip('0').rstrip('.')} mm | {p['board']['width'].split()[0].rstrip('0').rstrip('.')} x {p['board']['height'].split()[0].rstrip('0').rstrip('.')} mm |
| Copper layers | 4 (outer layers carry tracks, both inner layers are ground) | 2 as far as the order form goes; the files hold no copper |
| Thickness | 1.6 mm | 1.6 mm |
| Thinnest track, smallest gap | {float(m['board']['min_track_width'].split()[0]):.2f} mm, {float(m['board']['min_track_clearance'].split()[0]):.2f} mm | none |
| Smallest hole | {float(m['board']['min_drill_diameter'].split()[0]):.1f} mm (vias) | {min(pl.HOLE.values())} mm |
| Plated slots | {', '.join(slots)} mm | none |
| Unplated holes | none | {len(pl.parts)} round holes up to {max(pl.HOLE.values())} mm, 4 slots {pl.SLOT[0]:g} x {pl.SLOT[1]:g} mm, one cut-out {pl.OLED_WIN[2] - pl.OLED_WIN[0]:g} x {pl.OLED_WIN[3] - pl.OLED_WIN[1]:g} mm with 1 mm corners |
| Solder mask, lettering | green: JLCPCB's cheaper "Economic" assembly takes four-layer boards only in green | black mask, white lettering |
| Assembly | rear side only, {facts['placed']} surface-mount parts | none |

Checked against the limits JLCPCB publishes (its capabilities page, read 2026-11-09): tracks and
gaps of 0.2 mm against a minimum of 0.09 mm, via holes of 0.3 mm against 0.15 mm, plated slots at
least twice as long as wide, at least 0.45 mm between pad holes, lettering 1.0 mm high or more
with lines of 0.15 mm or more, rounded corners on the cut-out. That page does not say whether a
board with no copper at all is accepted: ask, or expect to add a copper fill to the panel.

## Before ordering

These are open in the design, not in these files. Details are in `docs/hardware.md` and `DESIGN.md`.

1. **MIDI jack.** Done 2026-11-14: a continuity test on a Tayda A-7897 and the maker's drawing both agree with the footprint. Not yet tried in a board.
2. **Pots.** Done 2026-11-17: a Tayda pot fits a 1:1 print of the main board's front. Not yet tried in a board. The lug holes were changed on 2026-11-14 after measuring a Tayda pot (10.65 mm across the lugs, each lug standing across the line between them). The pot's two metal standoff tabs rest on the board; on 2026-11-17 six tracks under RV2, RV5 and RV8 were moved so that no signal track is within 0.45 mm of a tab (`python3 tools/pot_tabs.py`).
3. **Display.** Measured 2026-11-17 on the module in hand: 35.43 x 33.54 mm, pin row about 1.9 mm below the top edge, pins labelled GND VCC CLK MOS RES DC CS, 2.93 mm thick with its film, all as drawn. The picture seems to start 6.47 mm below the top edge (glass at 5.25 mm plus a 1.22 mm border, by eye), not the 7.35 mm of the drawing, so the panel window was made 0.9 mm taller at the top to suit both.
4. **Encoder and button.** Measured 2026-11-17: encoder bushing 6.96 mm and button plunger 3.19 mm, for the panel's {pl.HOLE['enc']} and {pl.HOLE['btn']} mm holes. The encoder's pin rows (14.5 mm apart), lugs (11.3 mm apart, 2.42 mm wide) and shaft tip (24.5 mm) also match the footprint. Not tried in a board.
5. **Routing.** It passes KiCad's rule check and a scripted audio-layout review, and the Gerber and drill files were drawn with `tools/gerber_view.py` and looked over by the assistant; no person has looked it over. Open the board in KiCad.
6. **Assembly files.** The supplier part numbers were read off JLCPCB's part pages on 2026-11-09 (see `hw/suppliers.py`). Stock was looked at on 2026-11-10: every line had at least 1,000 in stock after R1 and R2 were changed to a part that is. Looked at again on 2026-11-18: all 24 part types in stock, the lowest being the 100 uF capacitor C82003 at 1,009 (4 per board) and the 3.3 ohm resistor C313912 at 5,580. The maker's preview must be checked for the turn of every part: placement files and part libraries often disagree by 90 or 180 degrees.
7. **Nothing has been built.** A first order is a prototype: order few.

## Ordering at JLCPCB

Two separate orders, each started by uploading a zip on jlcpcb.com's quote page. Order 1's options
were set on JLCPCB's form on 2026-11-18 and are written as the form names them; order 2's are as
remembered, not read off the form: where the form differs, go by the meaning. Anything not listed
stays at its default.

**Order 1: main board with assembly.** Upload `{kl.NAME}-main-rev{REV}.zip`.

| Option | Choose |
|---|---|
| Layers | 4 (should be detected) |
| Dimensions | 58 x 108 mm (should be detected) |
| Quantity | 5, the minimum |
| Thickness | 1.6 mm |
| Colour | green |
| Surface finish | lead-free HASL, or ENIG if the form requires it for this board |
| Copper weight | 1 oz outer, 0.5 oz inner |
| Via covering | plugged (the form's choice for 4 layers, no charge; tented is greyed out) |
| Impedance control | no |
| Mark on PCB | "remove mark", or leave the order number: it lands on a board nobody sees |
| PCB Assembly | on; type Economic; side **bottom**; quantity 5 (the form offers 2 or 5) |
| Tooling holes | added by JLCPCB |
| Confirm parts placement | yes, with *Do not confirm automatically* ticked |
| BOM file | `main/jlcpcb-bom.csv` |
| CPL file | `main/jlcpcb-cpl.csv` |

Then, before paying:

1. Parts list: all 24 lines matched to the part numbers in the file, none "shortfall" or unselected.
2. Placement preview (2D, Bottom): every part sits on its pads. Checked on 2026-11-18 with this
   placement file: the pin 1 dot of U1 to U4 is on pad 1, the cathode end of D1 to D3 is at the
   closed end of the outline, and the + of C3, C6, C7 and C8 is at the + on the board. KiCad's own
   angles were wrong there (rear parts half a turn out, chips a quarter turn), so `jlcpcb-cpl.csv`
   carries JLCPCB's angles; look again if a part or its JLCPCB number changes. R1 and R2 are drawn
   as chequered blocks (no picture in their library); they have no direction.
3. Gerber preview: the 18 pot lug holes and 2 encoder lug holes show as slots, not round holes.

**Order 2: front panel.** Upload `{kl.NAME}-panel-rev{REV}.zip`.

| Option | Choose |
|---|---|
| Layers | 2 |
| Dimensions | 60.6 x 128.5 mm (should be detected) |
| Quantity | 5, the minimum |
| Thickness | 1.6 mm |
| Colour | black, white lettering |
| Surface finish | lead-free HASL (there is no bare copper, so it does not matter) |
| Mark on PCB | **remove mark**: otherwise the order number is printed on the panel |
| PCB Assembly | off |

The panel has no copper at all. If the upload or JLCPCB's review objects to that, say so and a
copper fill can be added to its rear.
"""

if __name__ == "__main__":
    root = HERE.parent
    for script in CHECKS:
        r = subprocess.run([sys.executable, str(root / script)], capture_output=True, text=True)
        print(f"{'PASS' if r.returncode == 0 else 'FAIL'}  {script}")
        if r.returncode: sys.exit("A check fails, so no fabrication files were written. Run it to see why:\n  python3 " + script)
    ok, facts = True, {}
    def report(desc, bad):
        global ok
        ok &= not bad
        print(f"{'PASS' if not bad else 'FAIL'}  {desc}" + "".join(f"\n      {b}" for b in bad))
    for name, (board, layers, width, height) in BOARDS.items():
        facts[name] = stats = export(name)
        out = FAB / name
        files = gerbers(out)
        report(f"{name}: {len(files)} Gerber files, one per layer asked for", [] if len(files) == len(layers.split(",")) and all(f.stat().st_size > 200 for f in files) else [f"got {[f.name for f in files]}"])
        w, h = outline(next(f for f in out.iterdir() if f.suffix.lower() == ".gm1"))
        report(f"{name}: outline in the Gerbers is {w:.2f} x {h:.2f} mm", [] if abs(w - width) < 0.02 and abs(h - height) < 0.02 else [f"the board is {width:g} x {height:g} mm"])
        holes, want = drilled(out), counted(stats)
        report(f"{name}: drill files hold the {sum(want.values())} holes KiCad counts on the board ({sum(n for (d, pl_), n in want.items() if pl_)} plated, {sum(n for (d, pl_), n in want.items() if not pl_)} unplated)",
               [] if holes == want else [f"size {d:g} mm {'plated' if p else 'unplated'}: files {holes.get((d, p), 0)}, board {want.get((d, p), 0)}" for d, p in sorted(set(holes) | set(want)) if holes.get((d, p), 0) != want.get((d, p), 0)])
        with zipfile.ZipFile(FAB / f"{kl.NAME}-{name}-rev{REV}.zip", "w", zipfile.ZIP_DEFLATED) as z:
            for f in gerbers(out) + sorted(out.glob("*.drl")): z.write(f, f.name)
    want = sorted([(p["cx"], p["cy"]) for p in pl.parts] + [tuple(map(float, xy)) for xy in pl.MOUNT])
    got = positions(next((FAB / "panel").glob("*NPTH.drl")))
    report(f"panel: every drilled hole is where the layout puts it ({len(got)} holes)", [] if got == want else [f"files {got}", f"layout {want}"])
    facts["placed"], facts["by_hand"], bad = assembly(FAB / "main")
    smd = facts["main"]["components"]["smd"]["back"]
    report(f"main: placement file and parts list agree on {facts['placed']} rear-side parts (KiCad counts {smd} surface-mount parts there)", bad + ([] if facts["placed"] == smd else ["counts differ"]))
    (FAB / "README.md").write_text(readme(facts))
    print(f"wrote {FAB}: " + ", ".join(sorted(f.name for f in FAB.iterdir())))
    sys.exit(0 if ok else 1)
