#!/usr/bin/env python3
"""Reviews the routed board as an audio layout. KiCad's rule check says the board is connected
and nothing is too close; this looks at what that check cannot judge:
  1. how far each chip's supply pin is from its decoupling capacitor, along the copper
  2. how long the high-impedance nodes are (the op-amp inputs)
  3. how much of each sensitive track runs right beside a clock or data line
  4. the voltage lost along the supply tracks
  5. whether each ground plane is in one piece, with copper left between the Seed's pins
The limits are rules of thumb for an audio board of this kind, not hard requirements; each
line prints the measured number so it can be judged on its own. LOOK marks what misses a limit.
Needs KiCad's own Python; started with any python3 it restarts there.
Run: python3 hw/kicad_review.py"""
import heapq, math, os, sys
from collections import defaultdict
from pathlib import Path
KIPY = "/Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/3.9/bin/python3.9"
try:
    import pcbnew
except ImportError:
    os.execv(KIPY, [KIPY, *sys.argv])
HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / "tools")]
import kicad_libs as kl
from pcb_place import INPUT_NODES, DECOUPLING, FAST, SENSITIVE, NEAR

mm = pcbnew.ToMM
SHEET = 0.49e-3                         # ohms per square of 35 um (1 oz) copper

# About 1 pF per 10 mm of track against the plane: 30 mm adds some 3 pF to a node that already
# carries the op-amp's own input capacitance of a few pF.
INPUT_MAX, GROUND_MAX = 30.0, 5.0       # mm: copper of an op-amp input node; capacitor's ground pad to the planes
# (from pad, to pad, amps, what it is): one supply path, added up over the nets it crosses
SUPPLY, DROP_MAX = [
    ([("J1.9", "FB1.1"), ("FB1.2", "D1.2"), ("D1.1", "R1.1"), ("R1.2", "R2.1"), ("R2.2", "A1.39")], 0.15, "power header to Seed supply pin"),
    ([("D1.1", "U1.8")], 0.01, "+12 V to the output op-amp"), ([("D2.2", "U1.4")], 0.01, "-12 V to the output op-amp"),
    ([("A1.21", "U2.8")], 0.005, "analog 3.3 V to the CV op-amp"), ([("A1.38", "J3.2")], 0.03, "digital 3.3 V to the display"),
], 10.0                                 # mV

def load():
    board = pcbnew.LoadBoard(str(kl.OUT / f"{kl.NAME}.kicad_pcb"))
    name = lambda t: t.GetNetname().lstrip("/")
    segs, vias, pads, planes = defaultdict(list), defaultdict(list), {}, {}
    for t in board.GetTracks():
        if t.Type() == pcbnew.PCB_VIA_T: vias[name(t)].append((mm(t.GetPosition().x), mm(t.GetPosition().y)))
        else: segs[name(t)].append((board.GetLayerName(t.GetLayer()), mm(t.GetStart().x), mm(t.GetStart().y), mm(t.GetEnd().x), mm(t.GetEnd().y), mm(t.GetWidth())))
    for fp in board.GetFootprints():
        for p in fp.Pads():
            bb = p.GetBoundingBox()
            layers = [l for l in ("F.Cu", "B.Cu") if p.IsOnLayer(board.GetLayerID(l))]
            pads.setdefault(f"{fp.GetReference()}.{p.GetNumber()}", []).append(
                (name(p), layers, mm(p.GetPosition().x), mm(p.GetPosition().y), mm(bb.GetLeft()), mm(bb.GetTop()), mm(bb.GetRight()), mm(bb.GetBottom())))
    seed = {int(k.split(".")[1]): v[0] for k, v in pads.items() if k.startswith("A1.")}
    gaps = [((seed[n][2] + seed[n + 1][2]) / 2, (seed[n][3] + seed[n + 1][3]) / 2) for n in range(1, 40) if n != 20]
    for z in board.Zones():             # last: touching the zones upsets KiCad's scripting
        if not z.GetIsRuleArea():
            layer = z.GetLayer()
            fill = z.GetFilledPolysList(layer)
            areas = sorted((mm(mm(fill.Outline(i).Area())) for i in range(fill.OutlineCount())), reverse=True)
            between = sum(fill.Contains(pcbnew.VECTOR2I(pcbnew.FromMM(x), pcbnew.FromMM(y))) for x, y in gaps)
            planes[board.GetLayerName(layer)] = (areas, between, len(gaps))
    return segs, vias, pads, planes

class Net:
    """One net's copper as a graph: track ends, vias and pads are nodes; edges carry (mm, squares)."""
    def __init__(self, net, segs, vias, pads):
        self.edges, key = defaultdict(list), lambda l, x, y: (l, round(x, 3), round(y, 3))
        link = lambda a, b, d, w: (self.edges[a].append((b, d, d / w)), self.edges[b].append((a, d, d / w)))
        ends = []
        for l, x1, y1, x2, y2, w in segs.get(net, []):
            a, b = key(l, x1, y1), key(l, x2, y2)
            link(a, b, math.hypot(x2 - x1, y2 - y1), w); ends += [(a, w), (b, w)]
        for x, y in vias.get(net, []):
            link(key("F.Cu", x, y), key("B.Cu", x, y), 0.0, 1.0); ends += [(key("F.Cu", x, y), 0.6), (key("B.Cu", x, y), 0.6)]
        for (l, x, y), w in ends:       # an end that lands on the middle of another track joins it there
            for l2, x1, y1, x2, y2, w2 in segs.get(net, []):
                d1, d2, full = math.hypot(x - x1, y - y1), math.hypot(x - x2, y - y2), math.hypot(x2 - x1, y2 - y1)
                if l2 == l and d1 > 0.01 and d2 > 0.01 and d1 + d2 - full < 0.01:
                    link((l, x, y), key(l2, x1, y1), d1, w2); link((l, x, y), key(l2, x2, y2), d2, w2)
        self.plane = {k for k, _ in ends if net == "GND" and any(k[1:] == (round(x, 3), round(y, 3)) for x, y in vias.get(net, []))}
        for ref, copies in pads.items():
            for n, layers, x, y, x0, y0, x1, y1 in copies:
                if n != net: continue
                for (l, ex, ey), w in ends:
                    if l in layers and x0 - 0.01 <= ex <= x1 + 0.01 and y0 - 0.01 <= ey <= y1 + 0.01: link(ref, (l, ex, ey), math.hypot(ex - x, ey - y), w)
                if net == "GND" and len(layers) == 2: self.plane.add(ref)

    def path(self, start, goals):
        """(mm, squares) along the copper from start to the nearest of goals, or None."""
        best, heap = {start: (0.0, 0.0)}, [(0.0, 0.0, 0, start)]
        while heap:
            d, sq, _, k = heapq.heappop(heap)
            if k in goals: return d, sq
            for k2, d2, sq2 in self.edges[k]:
                if d + d2 < best.get(k2, (1e9,))[0]: best[k2] = (d + d2, sq + sq2); heapq.heappush(heap, (d + d2, sq + sq2, id(k2), k2))
        return None

def beside(victim, fast):
    """mm of the victim's tracks that run within NEAR of the fast tracks on the same layer."""
    total = 0.0
    for l, x1, y1, x2, y2, w in victim:
        n = max(1, int(math.hypot(x2 - x1, y2 - y1) / 0.2))
        for i in range(n):
            x, y = x1 + (x2 - x1) * (i + 0.5) / n, y1 + (y2 - y1) * (i + 0.5) / n
            for l2, a1, b1, a2, b2, w2 in fast:
                if l2 != l: continue
                dx, dy = a2 - a1, b2 - b1
                t = max(0, min(1, ((x - a1) * dx + (y - b1) * dy) / (dx * dx + dy * dy))) if dx or dy else 0
                if math.hypot(x - a1 - t * dx, y - b1 - t * dy) - w / 2 - w2 / 2 < NEAR:
                    total += math.hypot(x2 - x1, y2 - y1) / n; break
    return total

if __name__ == "__main__":
    segs, vias, pads, planes = load()
    nets, looks = {}, 0
    net = lambda n: nets.setdefault(n, Net(n, segs, vias, pads))
    padnet = lambda ref: pads[ref][0][0]
    def line(ok, text):
        global looks
        looks += not ok
        print(f"{'OK  ' if ok else 'LOOK'}  {text}")
    print("Decoupling: copper from the supply pin to its capacitor, and from the capacitor to the ground planes")
    for pin, cap, what, limit in DECOUPLING:
        d = net(padnet(pin)).path(pin, {cap})
        ground = f"{cap.split('.')[0]}.{'2' if cap.endswith('.1') else '1'}"
        g = net("GND").path(ground, net("GND").plane) if padnet(ground) == "GND" else None
        line(d is not None and d[0] <= limit and (g is None or g[0] <= GROUND_MAX),
             f"{what}: {pin} to {cap} {d[0]:.1f} mm (limit {limit:g})" + (f"; capacitor to planes {g[0]:.1f} mm (limit {GROUND_MAX:g})" if g else ""))
    print("Op-amp input nodes: total copper")
    for n in INPUT_NODES:
        total = sum(math.hypot(x2 - x1, y2 - y1) for _, x1, y1, x2, y2, _ in segs[n])
        line(total <= INPUT_MAX, f"{n}: {total:.1f} mm, {len(vias[n])} vias (limit {INPUT_MAX:g} mm)")
    print(f"Sensitive tracks within {NEAR} mm of a clock or data line on the same layer")
    fast = [s for n in FAST for s in segs[n]]
    for n, limit in SENSITIVE.items():
        each = {f: beside(segs[n], segs[f]) for f in FAST}
        worst = max(each, key=each.get)
        line(beside(segs[n], fast) <= limit, f"{n}: {beside(segs[n], fast):.1f} mm (limit {limit:g})" + (f", mostly beside {worst}" if each[worst] > 0 else ""))
    print("Supply tracks: voltage lost at the stated current")
    for hops, amps, what in SUPPLY:
        found = [net(padnet(a)).path(a, {b}) for a, b in hops]
        mv = sum(sq for _, sq in found) * SHEET * amps * 1000
        line(mv <= DROP_MAX, f"{what}: {sum(d for d, _ in found):.0f} mm of track, {mv:.1f} mV at {amps * 1000:g} mA (limit {DROP_MAX:g} mV)")
    print("Ground planes")
    for layer, (areas, between, gaps) in sorted(planes.items()):
        # slivers hanging on a ground pin between other pins do no harm; a real split or a slot along the Seed would
        line(areas[0] >= 0.99 * sum(areas) and between >= 0.8 * gaps,
             f"{layer}: one piece of {areas[0]:.0f} mm2" + (f" plus {len(areas) - 1} slivers of {sum(areas[1:]):.1f} mm2 in all" if len(areas) > 1 else "")
             + f"; copper passes between the Seed's pins in {between} of {gaps} gaps (the rest are beside its own ground pins)")
    print(f"{looks} point{'s' if looks != 1 else ''} to look at" if looks else "nothing flagged")
    sys.exit(1 if looks else 0)
