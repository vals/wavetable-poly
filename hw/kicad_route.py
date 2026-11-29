#!/usr/bin/env python3
"""Routes the placed board:
  0. lays the connections an audio layout needs short (op-amp input nodes, supply pin to
     decoupling capacitor: the lists in hw/pcb_place.py) by the shortest path
  1. writes hw/out/wavetable-poly.dsn (Specctra) from the board, those tracks included as fixed
  2. runs the Freerouting autorouter on it, without its window and with its usage reporting
     switched off, and told to leave ground alone
  3. brings the tracks back into the board, refills the ground planes and saves
  4. finishes by its own means what the router leaves undone, and gives every ground pad its
     own via to the ground planes (hw/pcb_finish.py)
Steps 1 to 3 repeat while connections are left and each round still makes progress: the
router gives up early but gets a little further when started again. It still stalls with
around ten connections open on this board, which is what step 4 is for.
It refuses a board that already has tracks: regenerate first (python3 hw/kicad_pcb.py --force).
Needs KiCad's own Python; started with any python3 it restarts there.
Run: python3 hw/kicad_route.py"""
import os, re, shutil, subprocess, sys, tempfile
from pathlib import Path
KIPY = "/Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/3.9/bin/python3.9"
try:
    import pcbnew
except ImportError:
    os.execv(KIPY, [KIPY, *sys.argv])
HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / "tools")]
import kicad_libs as kl
from pcb_place import INPUT_NODES, DECOUPLING, FAST, SENSITIVE, KEEP_AWAY

ROUTER = "/Applications/freerouting.app/Contents/MacOS/freerouting"
PCB = kl.OUT / f"{kl.NAME}.kicad_pcb"
DSN, SES, LOG = (HERE / "out" / f"{kl.NAME}.{ext}" for ext in ("dsn", "ses", "freerouting.log"))
MAX_ROUNDS = 8
# Router settings (names from Freerouting's settings documentation).
SETTINGS = {"router.autorouter.max_passes": 100, "router.automatic_neckdown": "false", "router.autorouter.ignore_net_classes": "Ground",
            "gui.enabled": "false", "api_server.enabled": "false"}
MM, mm = pcbnew.FromMM, pcbnew.ToMM

def export():
    board = pcbnew.LoadBoard(str(PCB))
    # The router keeps only the track clearance from the outline. Pull the outline in for the
    # export so that its tracks keep KiCad's larger distance to the real board edge.
    ds = board.GetDesignSettings()
    inset = ds.m_CopperEdgeClearance - ds.m_NetSettings.GetDefaultNetclass().GetClearance() + MM(0.05)
    for d in board.GetDrawings():
        if d.GetLayer() == pcbnew.Edge_Cuts:
            s, e = d.GetStart(), d.GetEnd()
            d.SetStart(pcbnew.VECTOR2I(min(s.x, e.x) + inset, min(s.y, e.y) + inset))
            d.SetEnd(pcbnew.VECTOR2I(max(s.x, e.x) - inset, max(s.y, e.y) - inset))
    # Areas that only bar parts (the USB plug's room) would be exported as no-track areas. Dropping
    # them comes last: once the zones are touched, KiCad's scripting stops recognising its own types.
    for z in list(board.Zones()):
        if z.GetIsRuleArea() and not z.GetDoNotAllowTracks(): board.Remove(z)
    if not pcbnew.ExportSpecctraDSN(board, str(DSN)): sys.exit("KiCad could not write the Specctra file")

def route(first):
    """Run the router; returns (connections left unrouted, violations) as it reports them. Its fan-out
    stage (short escapes from the surface-mount pads) only runs in the first round: on a board that
    already has tracks it takes ten minutes and adds nothing."""
    SES.unlink(missing_ok=True)
    with tempfile.TemporaryDirectory() as data:         # its settings and logs go here, not into the user's own Freerouting folder
        r = subprocess.run([ROUTER, "-de", str(DSN), "-do", str(SES), "-da", f"--user_data_path={data}",
                            *(f"--{k}={v}" for k, v in {**SETTINGS, "router.fanout.enabled": str(first).lower()}.items())],
                           capture_output=True, text=True)
    LOG.write_text(r.stdout + r.stderr)
    done = re.findall(r"Auto-routing stage completed.*?\((\d+) unrouted and (\d+) violations\)", r.stdout + r.stderr)
    if r.returncode or not SES.exists() or not done: sys.exit(f"Freerouting failed, see {LOG}")
    return tuple(map(int, done[-1]))

def bring_back():
    board = pcbnew.LoadBoard(str(PCB))
    if not pcbnew.ImportSpecctraSES(board, str(SES)): sys.exit("KiCad could not read the router's session file")
    tracks = list(board.GetTracks())
    vias = sum(t.Type() == pcbnew.PCB_VIA_T for t in tracks)
    pcbnew.ZONE_FILLER(board).Fill([z for z in board.Zones() if not z.GetIsRuleArea()])
    pcbnew.SaveBoard(str(PCB), board)
    print(f"  board now has {len(tracks) - vias} track segments and {vias} vias")

def finish():
    import pcb_finish
    for line in pcb_finish.finish(PCB): print("  " + line)

def preroute():
    import pcb_finish
    pairs = [(pin, cap) for pin, cap, _, _ in DECOUPLING]
    for line in pcb_finish.preroute(PCB, INPUT_NODES, pairs, FAST, (set(SENSITIVE), KEEP_AWAY)): print("  " + line)

def strip_ground():
    import pcb_finish
    print(f"  removed the autorouter's {pcb_finish.strip(PCB)} pieces of ground wiring: each ground pad gets its own via instead")

if __name__ == "__main__":
    step = {"--export": export, "--bring-back": bring_back, "--finish": finish, "--preroute": preroute,
            "--strip-ground": strip_ground}.get(sys.argv[1] if len(sys.argv) > 1 else "")
    if step:                            # each KiCad step in a process of its own: see the notes in export()
        step()
        sys.exit(0)
    if "(segment" in PCB.read_text(): sys.exit(f"{PCB} already has tracks. To route afresh: python3 hw/kicad_pcb.py --force")
    if not Path(ROUTER).exists(): sys.exit(f"Freerouting not found at {ROUTER}")
    kicad = lambda arg: subprocess.run([KIPY, str(Path(__file__).resolve()), arg], check=True)
    print("laid first, by the shortest path:", flush=True)
    kicad("--preroute")
    best, stalled = None, 0
    for n in range(1, MAX_ROUNDS + 1):
        kicad("--export")
        left, violations = route(n == 1)
        print(f"round {n}: Freerouting leaves {left} connections unrouted, {violations} violations", flush=True)
        kicad("--bring-back")
        stalled = 0 if best is None or left < best else stalled + 1
        best = left if best is None else min(best, left)
        if left == 0 or stalled == 2: break
    print(f"log of the router's last round: {LOG}")
    kicad("--strip-ground")
    for n in range(1, 7):               # finishing passes, until one finds nothing left to do
        done = subprocess.run([KIPY, str(Path(__file__).resolve()), "--finish"], capture_output=True, text=True, check=True).stdout
        if not done.strip(): break
        print(f"finishing pass {n}:\n{done.rstrip()}", flush=True)
