#!/usr/bin/env python3
"""Checks that no front track or via (other than ground) lies under or within 0.45 mm of a pot's two
metal standoff tabs. The tabs rest on the board and are joined to the pot's grounded frame, so only
solder mask would separate them from a track. Measured on a Tayda A-5589 (2026-11-17): tabs 2.96 mm
wide, centred on the pot; 8.28 mm between their inner faces; the pin-side tab's inner face 3.65 mm
in from the pins' outer faces. Assumed: tabs 0.5 mm thick, pins 0.5 mm thick.
Run: python3 tools/pot_tabs.py"""
import os, sys
KIPY = "/Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/3.9/bin/python3.9"
if sys.executable != KIPY: os.execv(KIPY, [KIPY, *sys.argv])
import pcbnew, math
from pathlib import Path
b = pcbnew.LoadBoard(str(Path(__file__).resolve().parent.parent / "hw/kicad/wavetable-poly.kicad_pcb"))
mm = pcbnew.ToMM
# footprint-local: pins on x=0, shaft centre (7.5, 2.5). Tabs 2.96 wide (y), assumed 0.5 thick (x).
TABS = {"near": (2.9, 3.4), "far": (11.68, 12.18)}
M, worst = 0.45, 9
for fp in sorted(b.GetFootprints(), key=lambda f: f.GetReference()):
    if not fp.GetReference().startswith("RV"): continue
    P = {}
    for p in fp.Pads(): P.setdefault(p.GetNumber(), []).append((mm(p.GetPosition().x), mm(p.GetPosition().y)))
    o = P["1"][0]; p3 = P["3"][0]; ey = ((p3[0]-o[0])/5, (p3[1]-o[1])/5)
    mp = [(a+c)/2 for a, c in zip(*P["MP"])]; p2 = P["2"][0]; ex = ((mp[0]-p2[0])/7.5, (mp[1]-p2[1])/7.5)
    loc = lambda q: ((q[0]-o[0])*ex[0]+(q[1]-o[1])*ex[1], (q[0]-o[0])*ey[0]+(q[1]-o[1])*ey[1])
    hits = {}
    for t in b.GetTracks():
        if t.GetNetname() == "GND": continue
        via = t.Type() == pcbnew.PCB_VIA_T
        if not via and t.GetLayer() != pcbnew.F_Cu: continue
        s = (mm(t.GetStart().x), mm(t.GetStart().y)); e = s if via else (mm(t.GetEnd().x), mm(t.GetEnd().y))
        w = mm(t.GetWidth(pcbnew.F_Cu)) if via else mm(t.GetWidth())
        n = max(1, int(math.dist(s, e)/0.05))
        for name, (x0, x1) in TABS.items():
            d = 9
            for k in range(n+1):
                x, y = loc((s[0]+(e[0]-s[0])*k/n, s[1]+(e[1]-s[1])*k/n))
                d = min(d, math.hypot(max(x0-x, 0, x-x1), max(1.02-y, 0, y-3.98)) - w/2)
            if d < M:
                key = (name, t.GetNetname(), "via" if via else "track"); hits[key] = min(hits.get(key, 9), d)
    for k, v in sorted(hits.items()): print(f"FAIL  {fp.GetReference()} {k[0]} tab: {k[1]} {k[2]}, gap {max(v, 0):.2f} mm"); worst = min(worst, v)
if worst == 9: print(f"PASS  nine pots: no signal track or via within {M} mm of a standoff tab")
sys.exit(worst != 9)
