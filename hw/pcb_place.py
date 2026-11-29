"""Where everything goes on the board. Positions are panel millimetres: origin at the panel's
top-left corner, seen from the front, as in tools/panel_layout.py (which owns the numbers)."""
import panel_layout as pl

_part = {p["name"]: p for p in pl.parts}
def _at(name): return _part[name]["cx"], _part[name]["cy"]

# Panel parts, Seed and power header. ref: (anchor, x, y, rotation, on the rear)
MECH = {}
for i, name in enumerate(n for row in pl.POT_NAMES for n in row):
    MECH[f"RV{i + 1}"] = ("lugs", *_at(name), 90, False)                # pins below the shaft
for ref, name in zip(("J2", "J4", "J5", "J6", "J7"), pl.JACK_NAMES):
    MECH[ref] = ("jack", *_at(name), 0, False)
MECH["SW1"] = ("lugs", *_at("SELECT"), 90, False)
MECH["SW2"] = ("all", *_at("BACK"), 0, False)
MECH["J3"] = ("pin1", (pl.OLED_HDR[0] + pl.OLED_HDR[2]) / 2 - 3 * 2.54, (pl.OLED_HDR[1] + pl.OLED_HDR[3]) / 2, 90, False)
_row = max((r[0] + r[2]) / 2 for r in pl.SEED_ROWS)                     # mirrored on the rear, so pin 1 is in the right-hand row
MECH["A1"] = ("pin1", _row, (pl.SEED[1] + pl.SEED[3]) / 2 - 9.5 * 2.54, 0, True)     # USB end up
MECH["J1"] = ("all", (pl.PWR[0] + pl.PWR[2]) / 2, (pl.PWR[1] + pl.PWR[3]) / 2, 90, True)
USB_ROOM = pl.USB_PLUG
# Where a part's printed name goes, as an offset from its position, when the footprint's own spot
# would land on other pads or off the board: pots at their shaft, the power header inside its shroud.
NAME_AT = {**{f"RV{i}": (0, 0) for i in range(1, 10)}, "J1": (-7.6, 0)}

ORIGIN = (100.0, 40.0)                  # KiCad position of the panel's top-left corner, on both boards

# Lettering printed on the rear, each piece at the free spot nearest its anchor.
LETTERING = [("-12V", ("J1", "1")), ("WAVETABLE POLY", (30.3, 113.0)), ("REV 0.1", (30.3, 115.0))]

# Smallest distance between two drilled holes, as the board maker states it for pad holes.
HOLE_GAP = 0.45

# Copper for routing. Four layers: parts and tracks on the two outer ones, both inner ones solid
# ground. The few supply rails run as wide tracks, so a second ground plane is worth more here
# than a supply plane. Track classes: name -> (track, clearance, via, via drill, nets), in mm.
# Ground has a class of its own so the autorouter can be told to leave it alone: every ground
# pad gets its own via to the planes instead of a track to its neighbour.
INNER_PLANES = "GND"
PLANE_GAP = 0.2         # planes keep this far from other nets' pads: tight enough to leave copper between the Seed's pins
TRACKS = {
    "Default": (0.25, 0.2, 0.6, 0.3, []),
    "Ground": (0.25, 0.2, 0.6, 0.3, ["GND"]),
    "Power": (0.5, 0.2, 0.8, 0.4, "+12V -12V P12V_IN M12V_IN P12V_F M12V_F VIN_F1 SEED_VIN".split()),
    "Supply": (0.4, 0.2, 0.6, 0.3, "+3V3A +3V3D VREF_N10".split()),
}

# What an audio layout needs kept short. Routed first, by the shortest path, before the autorouter
# runs (hw/kicad_route.py), and measured afterwards (hw/kicad_review.py).
INPUT_NODES = ["CV1_SUM", "CV2_SUM", "OUTL_SUM", "OUTR_SUM"]             # op-amp inverting inputs: high impedance
# (chip pin, capacitor pad, what it is, longest copper between them in mm)
DECOUPLING = [
    ("U1.8", "C29.1", "output op-amp +12 V", 10), ("U1.4", "C30.2", "output op-amp -12 V", 10),
    ("U2.8", "C10.1", "CV op-amp 3.3 V", 10), ("U3.6", "C12.1", "optocoupler 3.3 V", 10),
    ("U4.2", "C9.1", "-10 V reference", 10), ("J3.2", "C13.1", "display 3.3 V", 10),
    ("J3.2", "C14.1", "display 3.3 V, bulk", 40), ("A1.39", "C8.1", "Seed supply, bulk", 40),
]

# Clock and data lines, and the tracks that should not run beside them. The fast lines are laid
# before the autorouter too, keeping KEEP_AWAY from the op-amp input nodes; the review then counts
# how much of each sensitive net still runs within NEAR of a fast line (net: mm allowed).
FAST = ["SEED_SCK", "OLED_SCK", "SEED_MOSI", "OLED_MOSI", "OLED_DC", "OLED_CS", "MIDI_RX", "MIDI_TX"]
SENSITIVE = {**{n: 3.0 for n in INPUT_NODES + ["CV1_IN", "CV2_IN", "VREF_N10"]},
             **{n: 15.0 for n in ["SEED_OUT_L", "SEED_OUT_R", "OUTL_AMP", "OUTR_AMP", "OUT_L", "OUT_R", "CV1_ADC", "CV2_ADC"]}}
NEAR, KEEP_AWAY = 0.6, 1.0              # mm, copper edge to copper edge on the same layer

# Surface-mount parts, all on the rear. Each group is placed in order, every part at the free
# spot nearest the anchor: a panel position, or the pad of a part placed earlier as (ref, pad).
# Small parts are anchored at the chip pin they serve, decoupling capacitors first.
SMD = [
    ("C3 C6", (12.5, 19.0)),                            # bulk capacitors above the power header
    ("FB1 D1 C1 C2", ("J1", "9")),                      # +12 V input filter
    ("FB2 D2 C4 C5", ("J1", "1")),                      # -12 V input filter
    ("C8", ("A1", "39")),                               # last capacitor of the Seed's supply filter, at its supply pin
    ("R2 C7 R1", (11.5, 40.0)),                         # the rest of that filter, between the header and the Seed
    ("C13 C14", ("J3", "2")),
    ("R6", ("A1", "9")), ("R7", ("A1", "11")),
    ("C16", ("SW1", "A")), ("C17", ("SW1", "B")),
    ("TP1", ("A1", "14")),
    ("C11", ("A1", "21")),
    *((f"C{17 + i}", (f"RV{i}", "2")) for i in range(1, 10)),            # one capacitor at each pot wiper
    # MIDI in, between the MIDI and CV 1 jacks
    ("U3", (13.0, 108.5)), ("C12", ("U3", "6")), ("R5", ("U3", "4")), ("D3 R4", ("U3", "1")), ("C15", ("J2", "S")),
    # CV inputs, between the CV jacks, and their -10 V reference
    ("U2", (24.5, 108.5)), ("C10", ("U2", "8")), ("R10 C27 R8 R9", ("U2", "2")), ("R13 C28 R11 R12", ("U2", "6")),
    ("U4", (36.0, 106.0)), ("C9", ("U4", "2")), ("R3", ("U4", "2")),
    # audio outputs, between the output jacks
    ("U1", (47.5, 108.5)), ("C29", ("U1", "8")), ("C30", ("U1", "4")),
    ("R15 C31 R14", ("U1", "2")), ("R18 C32 R17", ("U1", "6")), ("R16", ("U1", "1")), ("R19", ("U1", "7")),
]
