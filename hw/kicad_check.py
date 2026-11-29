#!/usr/bin/env python3
"""Check the KiCad project against hw/netlist.py using KiCad itself:
  1. every part's pins exist as pads on its footprint, and no named pad is left over
  2. KiCad's electrical rule check on the generated schematic
  3. the netlist KiCad extracts from the schematic equals ours, part by part and pin by pin
  4. KiCad's design rule check on the placed board, and that board and schematic agree
Also saves KiCad's own drawings: docs/schematic-kicad.pdf, docs/board-front.svg, docs/board-rear.svg.
Run: python3 hw/kicad_sch.py && python3 hw/kicad_pcb.py && python3 hw/kicad_check.py"""
import json, re, shutil, subprocess, sys, tempfile
from collections import Counter, defaultdict
from pathlib import Path
sys.path.append(str(Path(__file__).resolve().parent.parent / "tools"))
import netlist as nl, sexpr as sx, kicad_libs as kl, pcb_place
REAR = {ref for ref, m in pcb_place.MECH.items() if m[4]} | {r for refs_, _ in pcb_place.SMD for r in refs_.split()}

SCH, PCB = kl.OUT / f"{kl.NAME}.kicad_sch", kl.OUT / f"{kl.NAME}.kicad_pcb"
DOCS = Path(__file__).parent.parent / "docs"
PDF = DOCS / "schematic-kicad.pdf"
# Modules that stand on sockets, above the solder joints of parts mounted from the other side.
# KiCad reports each such joint ("through-hole pad inside courtyard"); under these two it is intended.
SOCKETED = {"J3": "the display", "A1": "the Seed"}

def cli(*args):
    r = subprocess.run([str(sx.CLI), *map(str, args)], capture_output=True, text=True)
    if r.returncode:
        sys.exit(f"kicad-cli {' '.join(map(str, args))} failed:\n{r.stdout}{r.stderr}")

def footprints():
    bad = []
    for p in nl.PARTS:
        lib, name = p["fp"].split(":")
        f = (kl.OUT if lib == kl.NAME else sx.FPDIR) / f"{lib}.pretty" / f"{name}.kicad_mod"
        if not f.exists():
            bad.append(f"{p['ref']}: no footprint {p['fp']}"); continue
        pads = {sx.unq(c[1]) for c in sx.parse(f.read_text()) if isinstance(c, list) and c[0] == "pad"} - {""}
        pins = {x["num"] for x in p["pins"]}
        if pins != pads: bad.append(f"{p['ref']}: pins without pad {sorted(pins - pads)}, pads without pin {sorted(pads - pins)}")
    return bad

def erc(tmp):
    out = Path(tmp) / "erc.json"
    cli("sch", "erc", "--format", "json", "--severity-all", "-o", out, SCH)
    found = [v for s in json.loads(out.read_text())["sheets"] for v in s["violations"]]
    return [f"{v['severity']} {v['type']}: {v['description']} ({'; '.join(i['description'] for i in v['items'])})" for v in found]

def field(node, key): return sx.unq(sx.find(node, key)[1])

def compare(tmp):
    out = Path(tmp) / "kicad.net"
    cli("sch", "export", "netlist", "--format", "kicadsexpr", "-o", out, SCH)
    net = sx.parse(out.read_text())
    theirs_parts = {field(c, "ref"): (field(c, "value"), field(c, "footprint")) for c in sx.find_all(sx.find(net, "components"), "comp")}
    ours_parts = {p["ref"]: (p["value"], p["fp"]) for p in nl.PARTS}
    bad = [f"part {r}: KiCad has {theirs_parts.get(r)}, netlist.py has {ours_parts.get(r)}"
           for r in sorted(set(theirs_parts) | set(ours_parts)) if theirs_parts.get(r) != ours_parts.get(r)]
    theirs, loose = {}, set()
    for x in sx.find_all(sx.find(net, "nets"), "net"):
        name, pins = field(x, "name"), {(field(nd, "ref"), field(nd, "pin")) for nd in sx.find_all(x, "node")}
        if name.startswith("unconnected-"): loose |= pins
        else: theirs[name.lstrip("/")] = pins
    ours = {name: {(p["ref"], pin["num"]) for p, pin in v} for name, v in nl.nets().items()}
    for name in sorted(set(theirs) | set(ours)):
        a, b = theirs.get(name, set()), ours.get(name, set())
        if a != b: bad.append(f"net {name}: only in KiCad {sorted(a - b)}, only in netlist.py {sorted(b - a)}")
    nc = {(p["ref"], pin["num"]) for p in nl.PARTS for pin in p["pins"] if pin["net"] == nl.NC}
    if loose != nc: bad.append(f"unconnected pins: only in KiCad {sorted(loose - nc)}, only in netlist.py {sorted(nc - loose)}")
    return bad, (len(theirs_parts), len(theirs), sum(map(len, theirs.values())), len(loose))

def drc(board, tmp, *extra):
    out = Path(tmp) / "drc.json"
    cli("pcb", "drc", "--severity-all", "--format", "json", *extra, "-o", out, board)
    return json.loads(out.read_text())

def say(v): return f"{v['severity']} {v['type']}: {v['description']} ({'; '.join(i['description'] for i in v['items'])})"
def refs(v): return [m.group(1) for i in v["items"] for m in [re.search(r"(?:of|Footprint) (\S+)", i["description"])] if m]

def board(tmp):
    """Clashes, schematic differences, joints under socketed modules {ref: count}, connections not yet routed."""
    d = drc(PCB, tmp, "--schematic-parity")
    intended = lambda v: v["type"] == "pth_inside_courtyard" and refs(v)[-1] in SOCKETED
    return ([say(v) for v in d["violations"] if not intended(v)], [say(v) for v in d["schematic_parity"]],
            Counter(refs(v)[-1] for v in d["violations"] if intended(v)), len(d["unconnected_items"]))

def gaps(tmp):
    """Smallest gaps between the parts {kind: (mm, parts)}, read back from a run with deliberately strict
    limits on a copy of the board without its tracks and planes."""
    t = Path(tmp) / "strict"
    t.mkdir()
    bare = [c for c in sx.parse(PCB.read_text()) if not (isinstance(c, list) and c[0] in ("segment", "arc", "via", "zone"))]
    (t / "strict.kicad_pcb").write_text(sx.dump(bare) + "\n")
    (t / "strict.kicad_dru").write_text('(version 1)\n(rule "strict" (constraint clearance (min 2mm))'
                                        ' (constraint courtyard_clearance (min 5mm)) (constraint edge_clearance (min 3mm)))\n')
    best = {}
    for v in drc(t / "strict.kicad_pcb", t)["violations"]:
        m, r = re.search(r"actual (-?[\d.]+) mm", v["description"]), sorted(set(refs(v)))
        if not m or not r or (len(r) < 2 and v["type"] != "copper_edge_clearance"): continue     # skip gaps inside one part, and the planes
        kind = v["type"]
        if kind == "courtyards_overlap": kind = "outlines, rear" if r[0] in REAR else "outlines, front"
        best[kind] = min(best.get(kind, (9, "")), (float(m.group(1)), " / ".join(r)))
    return best

def copper():
    """Track pieces per layer, vias, and the thinnest track, read from the board file."""
    text = PCB.read_text()
    pieces = re.findall(r'\(segment\s+\(start [^)]*\)\s+\(end [^)]*\)\s+\(width ([\d.]+)\)\s+\(layer "([^"]+)"\)', text)
    return Counter(layer for _, layer in pieces), len(re.findall(r"\n\t\(via\s", text)), min((float(w) for w, _ in pieces), default=0)

def plots():
    for side, layers, mirror in (("front", "F.Cu,F.Fab,F.CrtYd,F.SilkS,Edge.Cuts", []), ("rear", "B.Cu,B.Fab,B.CrtYd,B.SilkS,Edge.Cuts", ["--mirror"])):
        cli("pcb", "export", "svg", "--mode-single", "--page-size-mode", "2", "--exclude-drawing-sheet", "--layers", layers, *mirror,
            "-o", DOCS / f"board-{side}.svg", PCB)
        print("saved", DOCS / f"board-{side}.svg")

if __name__ == "__main__":
    ok = True
    def report(desc, bad):
        global ok
        ok &= not bad
        print(f"{'PASS' if not bad else 'FAIL'}  {desc}" + "".join(f"\n      {b}" for b in bad))
    with tempfile.TemporaryDirectory() as tmp:
        report(f"all {len(nl.PARTS)} parts: pins match the pads of their KiCad footprint", footprints())
        report("KiCad electrical rule check, all severities: no errors or warnings", erc(tmp))
        bad, (parts, nets, pins, loose) = compare(tmp)
        report(f"netlist extracted by KiCad equals hw/netlist.py ({parts} parts, {nets} nets, {pins} connected pins, {loose} unconnected)", bad)
        if PCB.exists():
            clashes, differences, under, unrouted = board(tmp)
            report("KiCad design rule check on the board: nothing overlaps or sits too close", clashes)
            report("board and schematic agree (parts, footprints, nets, fields)", differences)
            if under: print(f"NOTE  {sum(under.values())} solder joints sit under socketed modules, as intended: "
                            + ", ".join(f"{n} under {SOCKETED[r]} ({r})" for r, n in sorted(under.items())))
            layers, vias, thinnest = copper()
            if layers:
                report("every connection is routed", [f"{unrouted} connections are still open"] if unrouted else [])
                print("INFO  " + ", ".join(f"{n} track pieces on {l}" for l, n in sorted(layers.items())) + f", {vias} vias; thinnest track {thinnest:g} mm")
            else:
                print(f"NOTE  {unrouted} connections are still to be routed (the board has no tracks yet)")
            names = {"clearance": "copper of different parts", "copper_edge_clearance": "copper to board edge"}
            for kind, (value, who) in sorted(gaps(tmp).items()):
                print(f"INFO  smallest gap between parts, {names.get(kind, kind)}: {value:.2f} mm ({who})")
    cli("sch", "export", "pdf", "-o", PDF, SCH)
    print("saved", PDF)
    if PCB.exists(): plots()
    sys.exit(0 if ok else 1)
