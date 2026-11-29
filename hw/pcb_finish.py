"""Routes what the autorouter should not or cannot, on a 0.1 mm grid over the two outer layers.
Before the autorouter (preroute): the connections that must be short, by the shortest path.
After it (finish):
  - removes vias and track stubs that lead nowhere, brings tracks thinner than the board
    minimum up to it, and slims a track where it sits a hair too close to another net
  - gives every ground pad or ground track still cut off from the planes a via of its own
  - routes any other open connection (shortest path, vias allowed, other nets kept at clearance)
What is left open is taken from KiCad's own rule check, and the caller runs that check again
afterwards, so nothing here is trusted on its own word. Used by hw/kicad_route.py."""
import heapq, json, math, re, subprocess, tempfile
from pathlib import Path
import pcbnew
import sexpr as sx

GRID, SLOP, VIA_COST = 0.1, 0.08, 40          # mm, mm, in grid steps
mm, MM = pcbnew.ToMM, pcbnew.FromMM
LAYERS = (pcbnew.F_Cu, pcbnew.B_Cu)

def drc(pcb):
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp) / "drc.json"
        subprocess.run([str(sx.CLI), "pcb", "drc", "--severity-all", "--format", "json", "-o", str(out), str(pcb)], capture_output=True, check=True)
        return json.loads(out.read_text())

class Board:
    def __init__(self, board):
        self.board = board
        ds = board.GetDesignSettings()
        self.classes, self.min_track, self.edge_room = ds.m_NetSettings, mm(ds.m_TrackMinWidth), mm(ds.m_CopperEdgeClearance)
        e = board.GetBoardEdgesBoundingBox()
        self.x0, self.y0 = mm(e.GetLeft()), mm(e.GetTop())
        self.w, self.h = int(mm(e.GetWidth()) / GRID) + 1, int(mm(e.GetHeight()) / GRID) + 1
        self.copper()

    def copper(self):
        """Every piece of copper on the outer layers as (net, layers, ax, ay, bx, by, radius, kind).
        Kinds "track", "via" and "pad" (round or oval through-hole pad): the line a-b made `radius` fat.
        Kinds "box" and "smd": the rectangle a-b with radius 0 (other pads, by their bounding box)."""
        self.items = []
        for t in self.board.GetTracks():
            a, b = t.GetStart(), t.GetEnd()
            layers = (0, 1) if t.Type() == pcbnew.PCB_VIA_T else (LAYERS.index(t.GetLayer()),)
            width = t.GetWidth(pcbnew.F_Cu) if t.Type() == pcbnew.PCB_VIA_T else t.GetWidth()
            self.items.append((t.GetNetname(), layers, mm(a.x), mm(a.y), mm(b.x), mm(b.y), mm(width) / 2, "via" if len(layers) == 2 else "track"))
        for fp in self.board.GetFootprints():
            for p in fp.Pads():
                bb, c = p.GetBoundingBox(), p.GetPosition()
                layers = tuple(i for i, l in enumerate(LAYERS) if p.IsOnLayer(l))
                if not layers: continue
                w, h, smd = mm(bb.GetWidth()), mm(bb.GetHeight()), len(layers) == 1
                if p.GetShape(LAYERS[layers[0]]) in (pcbnew.PAD_SHAPE_CIRCLE, pcbnew.PAD_SHAPE_OVAL) and not smd:
                    r, half = min(w, h) / 2, (max(w, h) - min(w, h)) / 2
                    dx, dy = (half, 0) if w >= h else (0, half)
                    self.items.append((p.GetNetname(), layers, mm(c.x) - dx, mm(c.y) - dy, mm(c.x) + dx, mm(c.y) + dy, r, "pad"))
                else:
                    self.items.append((p.GetNetname(), layers, mm(bb.GetLeft()), mm(bb.GetTop()), mm(bb.GetRight()), mm(bb.GetBottom()), 0, "smd" if smd else "box"))
            if "Jack_3.5mm" in fp.GetFPIDAsString():                          # the footprint's no-track circle under the barrel
                s, t = (next(p.GetPosition() for p in fp.Pads() if p.GetNumber() == n) for n in ("S", "T"))
                x, y = mm(s.x) + (mm(t.x) - mm(s.x)) * 6.48 / 11.4, mm(s.y) + (mm(t.y) - mm(s.y)) * 6.48 / 11.4
                self.items.append(("(keep out)", (0,), x, y, x, y, 1.5, "track"))

    def cell(self, x, y): return round((x - self.x0) / GRID), round((y - self.y0) / GRID)
    def point(self, ix, iy): return self.x0 + ix * GRID, self.y0 + iy * GRID

    def paint(self, grid, ax, ay, bx, by, r, value, kind="track"):
        (ix0, iy0), (ix1, iy1) = self.cell(min(ax, bx) - r, min(ay, by) - r), self.cell(max(ax, bx) + r, max(ay, by) + r)
        if kind in ("box", "smd"):                                             # a plain rectangle, grown by r
            for iy in range(max(iy0, 0), min(iy1, self.h - 1) + 1):
                a, n = iy * self.w + max(ix0, 0), min(ix1, self.w - 1) - max(ix0, 0) + 1
                if n > 0: grid[a:a + n] = bytes([value]) * n
            return
        dx, dy = bx - ax, by - ay
        ll = dx * dx + dy * dy
        for iy in range(max(iy0, 0), min(iy1, self.h - 1) + 1):
            y = self.y0 + iy * GRID
            for ix in range(max(ix0, 0), min(ix1, self.w - 1) + 1):
                x = self.x0 + ix * GRID
                t = 0 if not ll else max(0, min(1, ((x - ax) * dx + (y - ay) * dy) / ll))
                if (x - ax - t * dx) ** 2 + (y - ay - t * dy) ** 2 <= r * r: grid[iy * self.w + ix] = value

    def maps(self, net, room, own_pads=None, shy=((), 0)):
        """Per layer: where the centre of something needing `room` to other nets may not go (1). With
        own_pads, pads and vias of the same net are kept that far away too (no via in a pad or on a hole)."""
        out = []
        for layer in (0, 1):
            g = bytearray(self.w * self.h)
            edge = int((self.edge_room + room) / GRID) + 1
            for iy in range(self.h):
                if iy < edge or iy >= self.h - edge: g[iy * self.w:(iy + 1) * self.w] = b"\x01" * self.w
                else: g[iy * self.w:iy * self.w + edge] = b"\x01" * edge; g[(iy + 1) * self.w - edge:(iy + 1) * self.w] = b"\x01" * edge
            for n, layers, ax, ay, bx, by, r, kind in self.items:
                if layer not in layers: continue
                if n != net: self.paint(g, ax, ay, bx, by, r + room + (shy[1] if n.lstrip("/") in shy[0] else 0), 1, kind)
                elif own_pads is not None and kind != "track": self.paint(g, ax, ay, bx, by, r + own_pads, 1, kind)
            out.append(g)
        return out

    def search(self, net, start, goal=None, shy=((), 0)):
        """Cheapest path from start (x, y, layers) to goal (x, y, layers), or with no goal to the nearest
        spot where a via fits. shy = (nets, mm): extra distance to keep from those nets' copper.
        Returns [(layer, x, y)] or None."""
        nc = self.classes.GetEffectiveNetClass(net)
        width, gap, via = mm(nc.GetTrackWidth()), mm(nc.GetClearance()), mm(nc.GetViaDiameter())
        track, vias = self.maps(net, gap + width / 2 + SLOP, shy=shy), self.maps(net, gap + via / 2 + SLOP, via / 2 + SLOP, shy)
        for n, layers, ax, ay, bx, by, r, kind in self.items:                  # carve own copper back out of the track maps
            if n == net:
                for layer in layers: self.paint(track[layer], ax, ay, bx, by, r, 0, kind)
        w, size = self.w, self.w * self.h
        via_ok = lambda i: not vias[0][i] and not vias[1][i]
        sx_, sy_ = self.cell(start[0], start[1])
        gx, gy = self.cell(goal[0], goal[1]) if goal else (0, 0)
        heap, best, came = [], {}, {}
        for layer in start[2]:
            k = layer * size + sy_ * w + sx_
            best[k] = 0; heapq.heappush(heap, (0, k))
        steps = ((1, 0, 10), (-1, 0, 10), (0, 1, 10), (0, -1, 10), (1, 1, 14), (1, -1, 14), (-1, 1, 14), (-1, -1, 14))
        while heap:
            f, k = heapq.heappop(heap)
            layer, i = divmod(k, size)
            iy, ix = divmod(i, w)
            g = best[k]
            if (goal and ix == gx and iy == gy and layer in goal[2]) or (not goal and via_ok(i)):
                path = [k]
                while path[-1] in came: path.append(came[path[-1]])
                return [(q // size, *self.point((q % size) % w, (q % size) // w)) for q in reversed(path)]
            moves = [(layer, ix + dx, iy + dy, c) for dx, dy, c in steps]
            if via_ok(i): moves.append((1 - layer, ix, iy, 10 * VIA_COST))
            for l2, x2, y2, c in moves:
                if not (0 <= x2 < w and 0 <= y2 < self.h) or track[l2][y2 * w + x2]: continue
                k2, g2 = l2 * size + y2 * w + x2, g + c
                if g2 < best.get(k2, 1 << 60):
                    best[k2], came[k2] = g2, k
                    hx, hy = abs(x2 - gx), abs(y2 - gy)
                    heapq.heappush(heap, (g2 + (10 * max(hx, hy) + 4 * min(hx, hy) if goal else 0), k2))
        return None

    def lay(self, net, path, ends, via_at_end=False):
        """Turn a path into tracks and vias. `ends` are the exact end points to land on."""
        nc, code = self.classes.GetEffectiveNetClass(net), self.board.FindNet(net)
        pts = [(path[0][0], *ends[0])] + path[1:-1] + [(path[-1][0], *(ends[1] or path[-1][1:]))]
        def via(x, y):
            v = pcbnew.PCB_VIA(self.board)
            v.SetPosition(pcbnew.VECTOR2I(MM(x), MM(y))); v.SetWidth(pcbnew.F_Cu, nc.GetViaDiameter()); v.SetDrill(nc.GetViaDrill())
            v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu); v.SetNet(code); self.board.Add(v)
        run = [pts[0]]
        for prev, cur in zip(pts, pts[1:]):
            if cur[0] != prev[0]:
                if len(run) == 2: self.segment(code, nc, run[0], run[1])
                via(prev[1], prev[2]); run = [cur]; continue
            if len(run) >= 2:                                                   # same direction as the last piece: just extend it
                (_, x1, y1), (_, x2, y2) = run[-2], run[-1]
                if abs((x2 - x1) * (cur[2] - y2) - (y2 - y1) * (cur[1] - x2)) < 1e-9: run[-1] = cur; continue
            run.append(cur)
            if len(run) == 3: self.segment(code, nc, run[0], run[1]); run = run[1:]
        if len(run) == 2: self.segment(code, nc, run[0], run[1])
        if via_at_end: via(pts[-1][1], pts[-1][2])

    def segment(self, code, nc, a, b):
        if a[1:] == b[1:]: return
        t = pcbnew.PCB_TRACK(self.board)
        t.SetStart(pcbnew.VECTOR2I(MM(a[1]), MM(a[2]))); t.SetEnd(pcbnew.VECTOR2I(MM(b[1]), MM(b[2])))
        t.SetWidth(nc.GetTrackWidth()); t.SetLayer(LAYERS[a[0]]); t.SetNet(code); self.board.Add(t)

def end(item):
    """(net, x, y, layers) of one end of an open connection as KiCad's report describes it."""
    d = item["description"]
    layers = (0, 1) if d.startswith(("PTH", "Via")) else tuple(i for i, n in enumerate(("F.Cu", "B.Cu")) if f"on {n}" in d)
    return re.search(r"\[(.*?)\]", d).group(1), item["pos"]["x"], item["pos"]["y"], layers, d.startswith("PTH")

def finish(pcb, ground="GND"):
    """One pass over what KiCad reports. Returns a list of sentences saying what was done."""
    report = drc(pcb)
    board = pcbnew.LoadBoard(str(pcb))
    b, did = Board(board), []
    near = lambda t, pos: abs(mm(t.GetPosition().x) - pos["x"]) < 0.01 and abs(mm(t.GetPosition().y) - pos["y"]) < 0.01
    dangling = [v["items"][0]["pos"] for v in report["violations"] if v["type"] == "via_dangling"]
    gone = [t for t in board.GetTracks() if t.Type() == pcbnew.PCB_VIA_T and any(near(t, p) for p in dangling)]
    for t in gone: board.Remove(t)
    thin = [t for t in board.GetTracks() if t.Type() != pcbnew.PCB_VIA_T and mm(t.GetWidth()) < b.min_track - 1e-6]
    for t in thin: t.SetWidth(MM(b.min_track))
    stubs = [v["items"][0]["pos"] for v in report["violations"] if v["type"] == "track_dangling"]
    loose = [t for t in board.GetTracks() if t.Type() != pcbnew.PCB_VIA_T and any(near(t, p) for p in stubs)]
    for t in loose: board.Remove(t)
    if gone or loose: did.append(f"removed {len(gone)} vias and {len(loose)} track stubs that led nowhere")
    if thin: did.append(f"widened {len(thin)} track pieces to the {b.min_track:g} mm minimum")
    for v in report["violations"]:                                              # a track a hair too close: slim it by the shortfall
        m = re.search(r"clearance ([\d.]+) mm; actual ([\d.]+) mm", v["description"])
        spot = next((i["pos"] for i in v["items"] if i["description"].startswith("Track")), None)
        if v["type"] != "clearance" or not m or not spot: continue
        t = next((t for t in board.GetTracks() if t.Type() != pcbnew.PCB_VIA_T and near(t, spot)), None)
        slim = mm(t.GetWidth()) - 2 * (float(m.group(1)) - float(m.group(2))) - 0.002 if t else 0
        if t and slim >= b.min_track - 1e-6: t.SetWidth(MM(slim)); did.append(f"slimmed a {t.GetNetname()} track piece to {slim:.2f} mm for clearance")
        else: did.append(f"CLEARANCE PROBLEM left at {spot['x'] - b.x0:.1f}, {spot['y'] - b.y0:.1f}: {v['description']}")
    b.copper()
    grounded = set()
    for v in report["unconnected_items"]:
        ends = [end(i) for i in v["items"][:2]]
        net = ends[0][0]
        if net == ground:                                                       # a via to the planes for each end that is not a through-hole pad
            for _, x, y, layers, pth in ends:
                if pth or (round(x, 2), round(y, 2)) in grounded: continue
                grounded.add((round(x, 2), round(y, 2)))
                path = b.search(net, (x, y, layers))
                if path: b.lay(net, path, ((x, y), None), via_at_end=True); did.append(f"ground via at {path[-1][1] - b.x0:.1f}, {path[-1][2] - b.y0:.1f}")
                else: did.append(f"NO ROOM for a ground via near {x:.1f}, {y:.1f}")
        else:
            (_, x1, y1, l1, _), (_, x2, y2, l2, _) = ends
            path = b.search(net, (x1, y1, l1), (x2, y2, l2))
            if path: b.lay(net, path, ((x1, y1), (x2, y2))); did.append(f"routed {net} ({sum(math.dist(p[1:], q[1:]) for p, q in zip(path, path[1:])):.0f} mm)")
            else: did.append(f"NO PATH for {net}")
        b.copper()
    pcbnew.ZONE_FILLER(board).Fill([z for z in board.Zones() if not z.GetIsRuleArea()])
    pcbnew.SaveBoard(str(pcb), board)
    return did

def strip(pcb, net="GND"):
    """Remove every track and via of one net: the autorouter's ground wiring, before each ground pad
    gets a via of its own. Returns how many pieces went."""
    board = pcbnew.LoadBoard(str(pcb))
    gone = [t for t in board.GetTracks() if t.GetNetname() == net]
    for t in gone: board.Remove(t)
    if gone:
        pcbnew.ZONE_FILLER(board).Fill([z for z in board.Zones() if not z.GetIsRuleArea()])
        pcbnew.SaveBoard(str(pcb), board)
    return len(gone)

def preroute(pcb, nets, pairs, fast=(), shy=((), 0)):
    """Shortest-path tracks between each (pad, pad) of `pairs`, for every open connection of `nets`, and
    then of the `fast` nets, which keep `shy` away from the nets named there. Laid before the autorouter
    runs: KiCad hands existing tracks to the router as fixed, so they stay."""
    report = drc(pcb)
    board = pcbnew.LoadBoard(str(pcb))
    b, did, pads = Board(board), [], {}
    for fp in board.GetFootprints():
        for p in fp.Pads():
            pads.setdefault(f"{fp.GetReference()}.{p.GetNumber()}", (p.GetNetname(), mm(p.GetPosition().x), mm(p.GetPosition().y),
                                                                     tuple(i for i, l in enumerate(LAYERS) if p.IsOnLayer(l))))
    jobs = [(pads[a][0], pads[a][1:], pads[c][1:], f"{a} to {c}") for a, c in pairs]
    open_ = [[end(i) for i in v["items"][:2]] for v in report["unconnected_items"]]
    for group in (nets, fast):
        jobs += [(a[0], a[1:4], c[1:4], a[0].lstrip("/")) for a, c in open_ if a[0].lstrip("/") in group]
    for net, start, goal, what in jobs:
        path = b.search(net, start, goal, shy if net.lstrip("/") in fast else ((), 0))
        if not path: did.append(f"NO PATH for {what}"); continue
        b.lay(net, path, (start[:2], goal[:2]))
        did.append(f"{what}: {sum(math.dist(p[1:], q[1:]) for p, q in zip(path, path[1:])):.1f} mm")
        b.copper()
    pcbnew.ZONE_FILLER(board).Fill([z for z in board.Zones() if not z.GetIsRuleArea()])
    pcbnew.SaveBoard(str(pcb), board)
    return did
