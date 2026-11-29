#!/usr/bin/env python3
"""Writes hw/kicad/wavetable-poly.kicad_pcb: the 12HP board outline with every part placed
and no tracks, set up for routing (four layers, inner ground planes, track widths). Panel
parts sit where tools/panel_layout.py puts them (front). The Seed, the power header and all
surface-mount parts go on the rear. Parts, footprints and nets are read from the netlist
KiCad extracts from the schematic, so board and schematic agree.
Needs KiCad's own Python (for its pcbnew module); started with any python3 it restarts there.
Run: python3 hw/kicad_pcb.py      (add --force to overwrite a board that already has tracks)
     python3 hw/kicad_pcb.py --refresh   brings a routed board up to date with the schematic and the
                                         footprint libraries (fields, hole sizes, lettering) and moves nothing"""
import os, subprocess, sys, tempfile
from pathlib import Path
KIPY = "/Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/3.9/bin/python3.9"
try:
    import pcbnew
except ImportError:
    os.execv(KIPY, [KIPY, *sys.argv])
HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / "tools")]
import sexpr as sx, kicad_libs as kl, panel_layout as pl
from pcb_pack import Packer, grow, gap
from pcb_place import MECH, SMD, USB_ROOM, NAME_AT, TRACKS, INNER_PLANES, PLANE_GAP, LETTERING, HOLE_GAP

SCH, PCB = kl.OUT / f"{kl.NAME}.kicad_sch", kl.OUT / f"{kl.NAME}.kicad_pcb"
from pcb_place import ORIGIN
OX, OY = ORIGIN
PAD_ROOM, EDGE_ROOM, PART_ROOM = 0.5, 0.5, 1.0      # small parts keep this far from through-hole pads, the board edge
                                                    # and each other: room for a track or a via in between
MM, mm = pcbnew.FromMM, pcbnew.ToMM

def vec(x, y): return pcbnew.VECTOR2I(MM(x), MM(y))
def xy(v): return mm(v.x) - OX, mm(v.y) - OY                          # KiCad position -> panel mm
def box(bb): return (mm(bb.GetLeft()) - OX, mm(bb.GetTop()) - OY, mm(bb.GetRight()) - OX, mm(bb.GetBottom()) - OY)
def mean(pts): return tuple(sum(c) / len(pts) for c in zip(*pts))
def pads(fp, num=None): return [xy(p.GetPosition()) for p in fp.Pads() if num is None or p.GetNumber() == num]
def courtyard(fp):
    fp.BuildCourtyardCaches()
    return box(fp.GetCourtyard(pcbnew.B_CrtYd if fp.IsFlipped() else pcbnew.F_CrtYd).BBox())

ANCHOR = {      # the point of a footprint that a panel position refers to, worked out from its pads
    "lugs": lambda fp: mean(pads(fp, "MP")),                    # shaft of a pot or encoder: midway between its lugs
    "all": lambda fp: mean(pads(fp)),
    "pin1": lambda fp: pads(fp, "1")[0],
    "jack": lambda fp: tuple(s + (t - s) * 6.48 / 11.4 for s, t in zip(pads(fp, "S")[0], pads(fp, "T")[0])),  # bushing centre
}

def kicad_netlist():
    """Parts {ref: value, footprint, path, fields, flags} and pad nets {(ref, pad): net} as KiCad reads the schematic."""
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp) / "kicad.net"
        r = subprocess.run([str(sx.CLI), "sch", "export", "netlist", "--format", "kicadsexpr", "-o", str(out), str(SCH)], capture_output=True, text=True)
        if r.returncode: sys.exit(f"netlist export failed:\n{r.stdout}{r.stderr}")
        net = sx.parse(out.read_text())
    f = lambda node, key: sx.unq(sx.find(node, key)[1])
    text = lambda field: next((sx.unq(t) for t in field[2:] if isinstance(t, str)), "")
    parts = {f(c, "ref"): dict(value=f(c, "value"), fp=f(c, "footprint"), path=f(sx.find(c, "sheetpath"), "tstamps") + f(c, "tstamps"),
                               fields=[(f(x, "name"), text(x)) for x in sx.find_all(sx.find(c, "fields"), "field")],
                               flags={f(x, "name") for x in sx.find_all(c, "property")})
             for c in sx.find_all(sx.find(net, "components"), "comp")}
    padnet = {(f(nd, "ref"), f(nd, "pin")): f(x, "name") for x in sx.find_all(sx.find(net, "nets"), "net") for nd in sx.find_all(x, "node")}
    return parts, padnet

def quiet(fn, *args):
    """Run fn with error output muted: outside its app KiCad prints a harmless wx assertion on first use."""
    saved, null = os.dup(2), os.open(os.devnull, os.O_WRONLY)
    os.dup2(null, 2)
    try: return fn(*args)
    finally: os.dup2(saved, 2); os.close(saved); os.close(null)

def load(fpid):
    lib, name = fpid.split(":")
    fp = pcbnew.FootprintLoad(str((kl.OUT if lib == kl.NAME else sx.FPDIR) / f"{lib}.pretty"), name)
    fp.SetFPID(pcbnew.LIB_ID(lib, name))
    return fp

def put(fp, anchor, x, y, rot, rear):
    """Turn (and for the rear, mirror) the footprint, then move it so its anchor lands on panel x, y."""
    fp.SetPosition(vec(OX, OY))
    if rear: fp.Flip(vec(OX, OY), pcbnew.FLIP_DIRECTION_LEFT_RIGHT)
    fp.SetOrientationDegrees(rot + 180 if rear else rot)     # KiCad mirrors rear parts top to bottom; half a turn makes that left to right
    ax, ay = ANCHOR[anchor](fp)
    fp.SetPosition(vec(OX + x - ax, OY + y - ay))

def rectangle(board, r, layer, width=0.1):
    s = pcbnew.PCB_SHAPE(board)
    s.SetShape(pcbnew.SHAPE_T_RECT); s.SetStart(vec(OX + r[0], OY + r[1])); s.SetEnd(vec(OX + r[2], OY + r[3]))
    s.SetLayer(layer); s.SetWidth(MM(width)); board.Add(s)

def no_parts_area(board, r, name):
    z = pcbnew.ZONE(board)
    z.SetIsRuleArea(True); z.SetDoNotAllowFootprints(True)
    for off in (z.SetDoNotAllowTracks, z.SetDoNotAllowVias, z.SetDoNotAllowPads, z.SetDoNotAllowZoneFills): off(False)
    z.SetLayer(pcbnew.B_Cu); z.SetZoneName(name)
    o = z.Outline(); o.NewOutline()
    for x, y in ((r[0], r[1]), (r[2], r[1]), (r[2], r[3]), (r[0], r[3])): o.Append(MM(OX + x), MM(OY + y))
    board.Add(z)

def sync(fp, p):
    """Carry the symbol's fields and flags over to its footprint, as KiCad's own schematic-to-board update does."""
    for name, text in p["fields"]:
        if name != "Footprint": fp.SetField(name, text)
    for field in fp.GetFields():
        if field.GetName() != "Reference": field.SetVisible(False)      # values would only clutter a board this dense
    fp.SetExcludedFromBOM("exclude_from_bom" in p["flags"]); fp.SetDNP("dnp" in p["flags"])

def lettering(board, fps):
    """Print the rear-side lettering, clear of pads, holes, vias, parts and the parts' own markings."""
    blocked = [grow(box(p.GetBoundingBox()), 0.3) for fp in fps.values() for p in fp.Pads()]
    blocked += [grow(box(t.GetBoundingBox()), 0.2) for t in board.GetTracks() if t.Type() == pcbnew.PCB_VIA_T]
    blocked += [courtyard(fp) for fp in fps.values() if fp.IsFlipped()]
    blocked += [grow(box(g.GetBoundingBox()), 0.2) for fp in fps.values() if fp.IsFlipped() for g in fp.GraphicalItems() if g.GetLayer() == pcbnew.B_SilkS]
    packer = Packer(grow(pl.PCB, -1.0), blocked, 0.3)
    for text, anchor in LETTERING:
        if isinstance(anchor[0], str): anchor = pads(fps[anchor[0]], anchor[1])[0]
        t = pcbnew.PCB_TEXT(board)
        t.SetText(text); t.SetLayer(pcbnew.B_SilkS); t.SetMirrored(True)
        t.SetTextSize(pcbnew.VECTOR2I(MM(1.0), MM(1.0))); t.SetTextThickness(MM(0.15))
        t.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_CENTER); t.SetVertJustify(pcbnew.GR_TEXT_V_ALIGN_CENTER)
        board.Add(t)
        bb = t.GetBoundingBox()
        x, y, turn = packer.place(text, mm(bb.GetWidth()), mm(bb.GetHeight()), anchor)
        t.SetPosition(vec(OX + x, OY + y)); t.SetTextAngleDegrees(turn)

def strip_lettering():
    """Take the rear lettering off a board, ready to be printed afresh. In a process of its own: once the
    board's drawings have been gone through, KiCad's scripting no longer recognises pads or zones."""
    board = quiet(pcbnew.LoadBoard, str(PCB))
    for d in list(board.GetDrawings()):
        if d.Type() == pcbnew.PCB_TEXT_T and d.GetLayer() == pcbnew.B_SilkS: board.Remove(d)
    pcbnew.SaveBoard(str(PCB), board)

def refresh():
    """Bring a routed board up to date with the schematic and the footprint libraries without moving a
    thing: footprint names, fields and flags, pad and hole sizes, lettering. Returns what changed."""
    parts, _ = kicad_netlist()
    board = quiet(pcbnew.LoadBoard, str(PCB))
    board.GetDesignSettings().m_HoleToHoleMin = MM(HOLE_GAP)
    fps = {fp.GetReference(): fp for fp in board.GetFootprints()}
    assert set(fps) == set(parts), "board and schematic have different parts: regenerate instead"
    did = []
    for ref, fp in sorted(fps.items()):
        lib = load(parts[ref]["fp"])
        if fp.GetFPIDAsString() != parts[ref]["fp"]: did.append(f"{ref}: footprint is now {parts[ref]['fp']}")
        fp.SetFPID(lib.GetFPID()); sync(fp, parts[ref])
        shape = lambda pad: (pad.GetDrillSize().x, pad.GetDrillSize().y, pad.GetSize(pcbnew.F_Cu).x, pad.GetSize(pcbnew.F_Cu).y)
        theirs = {}                                     # pads that share a number (two lugs, say) must share a shape for this to work
        for b in lib.Pads():
            assert theirs.setdefault(b.GetNumber(), b) is b or shape(theirs[b.GetNumber()]) == shape(b), f"{ref}: pads {b.GetNumber()} differ in the library"
        assert {a.GetNumber() for a in fp.Pads()} == set(theirs), f"{ref}: pads differ from the library"
        for a in fp.Pads():
            b = theirs[a.GetNumber()]
            if shape(a) != shape(b):
                a.SetDrillSize(b.GetDrillSize()); a.SetSize(pcbnew.F_Cu, b.GetSize(pcbnew.F_Cu)); a.SetDrillShape(b.GetDrillShape())
                did.append(f"{ref} pad {a.GetNumber()}: hole {mm(shape(b)[0]):g} x {mm(shape(b)[1]):g}, pad {mm(shape(b)[2]):g} x {mm(shape(b)[3]):g} mm")
    lettering(board, fps)
    pcbnew.ZONE_FILLER(board).Fill([z for z in board.Zones() if not z.GetIsRuleArea()])
    pcbnew.SaveBoard(str(PCB), board)
    return did

def build():
    parts, padnet = kicad_netlist()
    assert set(MECH) | {r for refs, _ in SMD for r in refs.split()} == set(parts), "placement lists and schematic differ"
    board = quiet(pcbnew.CreateEmptyBoard)
    nets = {}
    for name in sorted(set(padnet.values())):
        nets[name] = pcbnew.NETINFO_ITEM(board, name); board.Add(nets[name])
    fps = {}
    def add(ref, anchor, x, y, rot, rear):
        p, fp = parts[ref], load(parts[ref]["fp"])
        fp.SetReference(ref); fp.SetValue(p["value"]); fp.SetPath(pcbnew.KIID_PATH(p["path"]))
        sync(fp, p)
        board.Add(fp); fps[ref] = fp                    # on the board first: mirroring needs to know the board's layers
        put(fp, anchor, x, y, rot, rear)
        for pad in fp.Pads():
            if (ref, pad.GetNumber()) in padnet: pad.SetNet(nets[padnet[(ref, pad.GetNumber())]])
        return fp
    for ref, (anchor, x, y, rot, rear) in MECH.items():
        fp = add(ref, anchor, x, y, rot, rear)
        if ref in NAME_AT:
            fp.Reference().SetPosition(vec(OX + x + NAME_AT[ref][0], OY + y + NAME_AT[ref][1])); fp.Reference().SetTextAngleDegrees(0)

    pcb = pl.PCB
    usb = (*USB_ROOM[:3], min(USB_ROOM[3], courtyard(fps["A1"])[1] - 0.1))     # stop just short of the Seed itself
    blocked = [grow(box(p.GetBoundingBox()), PAD_ROOM) for fp in fps.values() for p in fp.Pads()]
    blocked += [courtyard(fp) for fp in fps.values() if fp.IsFlipped()] + [usb]
    blocked += [grow(box(g.GetBoundingBox()), 0.1) for fp in fps.values() if fp.IsFlipped()      # printed marks outside the outline, such as a pin 1 arrow
                for g in fp.GraphicalItems() if g.GetLayer() == pcbnew.B_SilkS]
    packer = Packer(grow(pcb, -EDGE_ROOM), blocked, PART_ROOM)
    for refs, anchor in SMD:
        if isinstance(anchor[0], str): anchor = pads(fps[anchor[0]], anchor[1])[0]
        for ref in refs.split():
            c = courtyard(load(parts[ref]["fp"]))
            x, y, rot = packer.place(ref, c[2] - c[0], c[3] - c[1], anchor)
            add(ref, "all", x, y, rot, True).Reference().SetVisible(False)   # too dense for printed names; they stay on the fab layer

    rectangle(board, pcb, pcbnew.Edge_Cuts)
    rectangle(board, (0, 0, pl.PANEL_W, pl.PANEL_H), pcbnew.Dwgs_User)
    no_parts_area(board, usb, "Room for the USB plug")
    lettering(board, fps)
    ds = board.GetDesignSettings(); ds.SetAuxOrigin(vec(OX, OY)); ds.SetGridOrigin(vec(OX, OY))
    tb = board.GetTitleBlock()
    tb.SetTitle("Wavetable Poly"); tb.SetRevision("0.1"); tb.SetDate("2026-11-09")
    tb.SetComment(0, "Placement only, no tracks. Generated by hw/kicad_pcb.py.")
    return board, fps

def routing_setup():
    """Reopen the saved board with its project and add what a router needs: four copper layers with
    the inner two as ground planes, and the track classes. Saving this way also writes the project file."""
    board = quiet(pcbnew.LoadBoard, str(PCB))
    board.GetDesignSettings().m_HoleToHoleMin = MM(HOLE_GAP)
    board.SetCopperLayerCount(4)
    for layer, kind in ((pcbnew.F_Cu, pcbnew.LT_SIGNAL), (pcbnew.In1_Cu, pcbnew.LT_POWER), (pcbnew.In2_Cu, pcbnew.LT_POWER), (pcbnew.B_Cu, pcbnew.LT_SIGNAL)):
        board.SetLayerType(layer, kind)
    settings = board.GetDesignSettings().m_NetSettings
    settings.ClearNetclasses(); settings.ClearNetclassPatternAssignments()
    names = {n.GetNetname() for n in board.GetNetInfo().NetsByName().values()}
    for name, (track, clearance, via, drill, nets) in TRACKS.items():
        nc = settings.GetDefaultNetclass() if name == "Default" else pcbnew.NETCLASS(name)
        nc.SetTrackWidth(MM(track)); nc.SetClearance(MM(clearance)); nc.SetViaDiameter(MM(via)); nc.SetViaDrill(MM(drill))
        if name != "Default": settings.SetNetclass(name, nc)
        for net in nets:
            full = net if net in names else "/" + net          # nets from power symbols have no leading slash
            assert full in names, f"track class {name}: no net {net} on the board"
            settings.SetNetclassPatternAssignment(full, name)
    ground, edge = board.FindNet(INNER_PLANES), board.GetBoardEdgesBoundingBox()
    for layer in (pcbnew.In1_Cu, pcbnew.In2_Cu):
        z = pcbnew.ZONE(board)
        z.SetLayer(layer); z.SetNet(ground); z.SetZoneName("Ground plane"); z.SetLocalClearance(MM(PLANE_GAP))
        o = z.Outline(); o.NewOutline()
        for x, y in ((edge.GetLeft(), edge.GetTop()), (edge.GetRight(), edge.GetTop()), (edge.GetRight(), edge.GetBottom()), (edge.GetLeft(), edge.GetBottom())): o.Append(x, y)
        board.Add(z)
    pcbnew.ZONE_FILLER(board).Fill([z for z in board.Zones() if not z.GetIsRuleArea()])
    pcbnew.SaveBoard(str(PCB), board)

def checks(fps):
    """Things worth asserting about the result that KiCad's rule check does not cover."""
    P = lambda ref, pad: pads(fps[ref], pad)[0]
    shaft = lambda ref: ANCHOR["lugs"](fps[ref])
    assert all(P(f"RV{i}", "2")[1] > shaft(f"RV{i}")[1] for i in range(1, 10)), "pot pins should point down"
    assert P("J3", "7")[0] > P("J3", "1")[0] and abs(P("J3", "7")[1] - P("J3", "1")[1]) < 0.01, "OLED header should run left to right"
    assert gap(courtyard(fps["J3"]), pl.OLED_PCB) < 0 and max(abs(a - b) for a, b in zip(courtyard(fps["J3"]), pl.OLED_PCB)) < 0.1, "OLED module outline differs from panel_layout.py"
    assert P("A1", "1")[0] > P("A1", "40")[0] and P("A1", "20")[1] > P("A1", "1")[1], "Seed should have pin 1 top right (seen from the front)"
    worst = min(((min(c[0] - pl.PCB[0], c[1] - pl.PCB[1], pl.PCB[2] - c[2], pl.PCB[3] - c[3]), ref) for ref, c in ((r, courtyard(f)) for r, f in fps.items())))
    assert worst[0] > 0, f"{worst[1]} hangs over the board edge by {-worst[0]:.2f} mm"
    return worst

if __name__ == "__main__":
    if "--setup" in sys.argv:           # second pass, in a process of its own (see below)
        routing_setup()
        sys.exit(0)
    if "--strip-lettering" in sys.argv:
        strip_lettering()
        sys.exit(0)
    if "--refresh" in sys.argv:
        subprocess.run([KIPY, str(Path(__file__).resolve()), "--strip-lettering"], check=True)
        did = refresh()
        print(f"refreshed {PCB}: " + ("\n  ".join(["these changed:"] + did) if did else "footprints already up to date") + "; lettering reprinted")
        sys.exit(0)
    if PCB.exists() and "(segment" in PCB.read_text() and "--force" not in sys.argv:
        sys.exit(f"{PCB} already has tracks. Re-running would delete them; add --force if that is what you want.")
    board, fps = build()
    margin, ref = checks(fps)
    pcbnew.SaveBoard(str(PCB), board)
    rear = sum(fp.IsFlipped() for fp in fps.values())
    # KiCad only loads (and so only saves) the project file when a board is the first thing a
    # process opens, so the routing setup runs in a fresh one.
    subprocess.run([KIPY, str(Path(__file__).resolve()), "--setup"], check=True)
    print(f"wrote {PCB}: {len(fps)} parts placed ({len(fps) - rear} front, {rear} rear), no tracks; "
          f"4 copper layers, inner two ground; nearest part outline to the board edge: {ref}, {margin:.2f} mm")
