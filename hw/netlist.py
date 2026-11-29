#!/usr/bin/env python3
"""Wavetable Poly circuit as data: every part, pin and net, with electrical checks
and exports (KiCad netlist, BOM, net list). Run: python3 hw/netlist.py
Pin numbers follow the KiCad footprint pad names listed for each part."""
import csv, math, re, sys, uuid
from collections import defaultdict
from pathlib import Path

NC = "NC"
PARTS, BYREF = [], {}

R0603, R0805 = "Resistor_SMD:R_0603_1608Metric", "Resistor_SMD:R_0805_2012Metric"
C0603, C1206 = "Capacitor_SMD:C_0603_1608Metric", "Capacitor_SMD:C_1206_3216Metric"
CELEC = "Capacitor_SMD:CP_Elec_6.3x7.7"
SOD323, SOIC8 = "Diode_SMD:D_SOD-323", "Package_SO:SOIC-8_3.9x4.9mm_P1.27mm"
JACK_M = "Connector_Audio:Jack_3.5mm_QingPu_WQP-PJ398SM_Vertical_CircularHoles"
# Three footprints are project-local (hw/kicad/wavetable-poly.pretty, made by hw/kicad_libs.py):
# the stock library has no stereo Thonkiconn, and its Alpha pot has unnamed mounting lugs.
JACK_S = "wavetable-poly:Jack_3.5mm_QingPu_WQP-PJ366ST_Vertical_CircularHoles"
POT_FP = "wavetable-poly:Potentiometer_Alpha_RD901F-40-00D_Single_Vertical_MP"
OLED_FP = "wavetable-poly:OLED_1.3in_SPI_7pin_Socket"     # stock 1x07 socket, courtyard = the whole module

def add(ref, value, fp, block, pins, kind="ic", mpn="", dip=False):
    assert ref not in BYREF, f"duplicate {ref}"
    p = dict(ref=ref, value=value, fp=fp, block=block, kind=kind, mpn=mpn, dip=dip,
             pins=[dict(num=str(n), name=nm, net=net, type=t) for n, nm, net, t in pins])
    assert len({x["num"] for x in p["pins"]}) == len(p["pins"]), f"duplicate pin on {ref}"
    PARTS.append(p)
    BYREF[ref] = p

def two(kind, ref, value, a, b, block, fp, mpn="", names=("1", "2")):
    add(ref, value, fp, block, [(1, names[0], a, "passive"), (2, names[1], b, "passive")], kind, mpn)

def R(ref, value, a, b, block, fp=R0603): two("R", ref, value, a, b, block, fp)
def C(ref, value, a, b, block, fp=C0603): two("C", ref, value, a, b, block, fp)
def CP(ref, value, plus, minus, block): two("CP", ref, value, plus, minus, block, CELEC, "100uF 25V", ("+", "-"))
def D(ref, anode, cathode, block): two("D", ref, "Schottky 1A", cathode, anode, block, SOD323, "NSR1020MW2T3G", ("K", "A"))
def FB(ref, a, b, block): two("FB", ref, "600R@100MHz", a, b, block, "Inductor_SMD:L_0603_1608Metric", "0603 ferrite, 500 mA min")
def jack(ref, value, tip, normal, block):
    add(ref, value, JACK_M, block, [("T", "tip", tip, "passive"), ("TN", "normal", normal, "passive"), ("S", "sleeve", "GND", "passive")], "J", "Thonkiconn PJ398SM")

# ---------------------------------------------------------------- Power
B = "Power"
add("J1", "Eurorack power 2x5", "Connector_IDC:IDC-Header_2x05_P2.54mm_Vertical", B,
    [(1, "-12V", "M12V_IN", "passive"), (2, "-12V", "M12V_IN", "passive")]
    + [(n, "GND", "GND", "passive") for n in range(3, 9)]
    + [(9, "+12V", "P12V_IN", "passive"), (10, "+12V", "P12V_IN", "passive")], "J", "2x5 shrouded header 2.54 mm")
FB("FB1", "P12V_IN", "P12V_F", B)
D("D1", "P12V_F", "+12V", B)
C("C1", "100n", "+12V", "GND", B)
C("C2", "10u", "+12V", "GND", B, C1206)
CP("C3", "100u", "+12V", "GND", B)
FB("FB2", "M12V_IN", "M12V_F", B)
D("D2", "-12V", "M12V_F", B)
C("C4", "100n", "GND", "-12V", B)
C("C5", "10u", "GND", "-12V", B, C1206)
CP("C6", "100u", "GND", "-12V", B)
R("R1", "3R3", "+12V", "VIN_F1", B, R0805)
CP("C7", "100u", "VIN_F1", "GND", B)
R("R2", "3R3", "VIN_F1", "SEED_VIN", B, R0805)
CP("C8", "100u", "SEED_VIN", "GND", B)
R("R3", "2k", "-12V", "VREF_N10", B)
add("U4", "LM4040 10V", "Package_TO_SOT_SMD:SOT-23", B,
    [(1, "K", "GND", "passive"), (2, "A", "VREF_N10", "passive"), (3, "tie to A", "VREF_N10", "passive")], mpn="LM4040DBZ-10")
# U4 pins checked against the TI datasheet (SLOS456Q, table 5-1): pin 3 floats or ties to the anode.
C("C9", "100n", "VREF_N10", "GND", B)

# ---------------------------------------------------------------- Daisy Seed
B = "Daisy Seed"
POTS = ["WAVE", "CUTOFF", "RESO", "ATTACK", "DECAY", "SUSTAIN", "RELEASE", "ENVAMT", "REVERB"]
add("A1", "Daisy Seed", "Module:Electrosmith_Daisy_Seed", B,
    [(1, "D0", "BTN_BACK", "io"), (2, "D1", "ENC_A", "io"), (3, "D2", "ENC_B", "io"), (4, "D3", "ENC_SW", "io"),
     (5, "D4", NC, "io"), (6, "D5", NC, "io"), (7, "D6", NC, "io"),
     (8, "D7 CS", "OLED_CS", "io"), (9, "D8 SCK", "SEED_SCK", "io"), (10, "D9", "OLED_DC", "io"),
     (11, "D10 MOSI", "SEED_MOSI", "io"), (12, "D11", "OLED_RST", "io"), (13, "D12", NC, "io"),
     (14, "D13 TX", "MIDI_TX", "io"), (15, "D14 RX", "MIDI_RX", "in"),
     (16, "AUDIO IN L", "GND", "in"), (17, "AUDIO IN R", "GND", "in"),
     (18, "AUDIO OUT L", "SEED_OUT_L", "out"), (19, "AUDIO OUT R", "SEED_OUT_R", "out"),
     (20, "AGND", "GND", "passive"), (21, "3V3A", "+3V3A", "pwr_out")]
    + [(22 + i, f"A{i}", f"POT_{n}", "in") for i, n in enumerate(POTS)]
    + [(31, "A9", "CV1_ADC", "in"), (32, "A10", "CV2_ADC", "in"),
       (33, "D26", NC, "io"), (34, "D27", NC, "io"), (35, "A11", NC, "io"), (36, "D29", NC, "io"), (37, "D30", NC, "io"),
       (38, "3V3D", "+3V3D", "pwr_out"), (39, "VIN", "SEED_VIN", "pwr_in"), (40, "DGND", "GND", "passive")],
    mpn="Daisy Seed or Seed3, on 2x 1x20 sockets", dip=True)
add("TP1", "MIDI TX pad", "TestPoint:TestPoint_Pad_D1.5mm", B, [(1, "1", "MIDI_TX", "passive")], "TP")

# ---------------------------------------------------------------- MIDI in
B = "MIDI in"
add("J2", "MIDI IN (TRS A)", JACK_S, B, [("T", "tip", "MIDI_K", "passive"), ("R", "ring", "MIDI_SRC", "passive"),
                                         ("S", "sleeve", "MIDI_SHLD", "passive")], "J", "Thonkiconn PJ366ST")
C("C15", "100n", "MIDI_SHLD", "GND", B)
R("R4", "220R", "MIDI_SRC", "MIDI_A", B)
D("D3", "MIDI_K", "MIDI_A", B)
add("U3", "H11L1S", "Package_DIP:SMDIP-6_W9.53mm", B,
    [(1, "A", "MIDI_A", "passive"), (2, "K", "MIDI_K", "passive"), (3, "NC", NC, "nc"),
     (4, "VO", "MIDI_RX", "oc"), (5, "GND", "GND", "passive"), (6, "VCC", "+3V3D", "pwr_in")], mpn="H11L1S", dip=True)
C("C12", "100n", "+3V3D", "GND", B)
R("R5", "270R", "+3V3D", "MIDI_RX", B)

# ---------------------------------------------------------------- Display
B = "Display"
R("R6", "47R", "SEED_SCK", "OLED_SCK", B)
R("R7", "47R", "SEED_MOSI", "OLED_MOSI", B)
add("J3", "OLED 1.3in SPI", OLED_FP, B,
    [(1, "GND", "GND", "passive"), (2, "VCC", "+3V3D", "pwr_in"), (3, "D0 SCK", "OLED_SCK", "in"), (4, "D1 MOSI", "OLED_MOSI", "in"),
     (5, "RES", "OLED_RST", "in"), (6, "DC", "OLED_DC", "in"), (7, "CS", "OLED_CS", "in")], "J", "Pololu 3761 (1.3in SH1106 SPI OLED) or identical, on a raised pin header")
C("C13", "100n", "+3V3D", "GND", B)
C("C14", "10u", "+3V3D", "GND", B, C1206)

# ---------------------------------------------------------------- Encoder and button
B = "Encoder and button"
add("SW1", "EC11 encoder", "wavetable-poly:RotaryEncoder_Alps_EC11E-Switch_Vertical_H20mm_LongSlots", B,
    [("A", "A", "ENC_A", "passive"), ("B", "B", "ENC_B", "passive"), ("C", "common", "GND", "passive"),
     ("S1", "switch", "ENC_SW", "passive"), ("S2", "switch", "GND", "passive"), ("MP", "frame", "GND", "passive")], "SW", "Alps EC11E15244G1 or same heights: with switch, 20 mm D-shaft")
C("C16", "10n", "ENC_A", "GND", B)
C("C17", "10n", "ENC_B", "GND", B)
add("SW2", "BACK button", "Button_Switch_THT:SW_PUSH_6mm_H13mm", B,       # 13 mm tall: reaches through the panel
    [(1, "1", "BTN_BACK", "passive"), (2, "2", "GND", "passive")], "SW", "6x6 mm tactile switch, 13 mm tall")

# ---------------------------------------------------------------- Pots
B = "Pots"
C("C11", "1u", "+3V3A", "GND", B)
for i, n in enumerate(POTS):
    add(f"RV{i + 1}", f"10k lin {n}", POT_FP, B,
        [(1, "ccw", "GND", "passive"), (2, "wiper", f"POT_{n}", "passive"), (3, "cw", "+3V3A", "passive"), ("MP", "frame", "GND", "passive")],
        "RV", "Alpha RD901F-40-15F-B10K-00D")
    C(f"C{18 + i}", "100n", f"POT_{n}", "GND", B)

# ---------------------------------------------------------------- CV inputs
B = "CV inputs"
for ch, (jref, r0, cref) in enumerate([("J4", 8, "C27"), ("J5", 11, "C28")], 1):
    jack(jref, f"CV {ch} in", f"CV{ch}_IN", "GND", B)
    R(f"R{r0}", "100k", f"CV{ch}_IN", f"CV{ch}_SUM", B)
    R(f"R{r0 + 1}", "200k", "VREF_N10", f"CV{ch}_SUM", B)
    R(f"R{r0 + 2}", "33k", f"CV{ch}_SUM", f"CV{ch}_ADC", B)
    C(cref, "1n", f"CV{ch}_SUM", f"CV{ch}_ADC", B)
add("U2", "MCP6002", SOIC8, B,
    [(1, "OUT A", "CV1_ADC", "out"), (2, "IN A-", "CV1_SUM", "in"), (3, "IN A+", "GND", "in"), (4, "VSS", "GND", "passive"),
     (5, "IN B+", "GND", "in"), (6, "IN B-", "CV2_SUM", "in"), (7, "OUT B", "CV2_ADC", "out"), (8, "VDD", "+3V3A", "pwr_in")],
    mpn="MCP6002-I/SN", dip=True)
C("C10", "100n", "+3V3A", "GND", B)

# ---------------------------------------------------------------- Audio outputs
B = "Audio outputs"
for side, r0, cref, jref in [("L", 14, "C31", "J6"), ("R", 17, "C32", "J7")]:
    R(f"R{r0}", "22k", f"SEED_OUT_{side}", f"OUT{side}_SUM", B)
    R(f"R{r0 + 1}", "82k", f"OUT{side}_SUM", f"OUT{side}_AMP", B)
    C(cref, "22p", f"OUT{side}_SUM", f"OUT{side}_AMP", B)
    R(f"R{r0 + 2}", "1k", f"OUT{side}_AMP", f"OUT_{side}", B)
    jack(jref, f"OUT {side}", f"OUT_{side}", NC, B)
add("U1", "TL072", SOIC8, B,
    [(1, "OUT A", "OUTL_AMP", "out"), (2, "IN A-", "OUTL_SUM", "in"), (3, "IN A+", "GND", "in"), (4, "V-", "-12V", "pwr_in"),
     (5, "IN B+", "GND", "in"), (6, "IN B-", "OUTR_SUM", "in"), (7, "OUT B", "OUTR_AMP", "out"), (8, "V+", "+12V", "pwr_in")],
    mpn="TL072CDR", dip=True)
C("C29", "100n", "+12V", "GND", B)
C("C30", "100n", "GND", "-12V", B)

# ================================================================ supplier parts
# Every part the board maker fits gets its supplier number and the exact part chosen (hw/suppliers.py).
from suppliers import JLC
_used = set()
for _p in PARTS:
    _key = (_p["value"], _p["fp"].split(":")[-1])
    _fitted = _p["kind"] in ("R", "C", "CP", "D", "FB") or _p["ref"].startswith("U")
    assert _fitted == (_key in JLC), f"{_p['ref']} {_key}: {'no supplier part' if _fitted else 'unexpected supplier part'}"
    _p["lcsc"] = JLC[_key][0] if _fitted else ""
    if _fitted: _p["mpn"] = JLC[_key][1]; _used.add(_key)
assert _used == set(JLC), f"supplier parts nobody uses: {set(JLC) - _used}"

# ================================================================ analysis
MULT = {"R": 1, "k": 1e3, "M": 1e6, "p": 1e-12, "n": 1e-9, "u": 1e-6}
def val(ref):
    m = re.fullmatch(r"(\d+)([RkMpnu])(\d*)", BYREF[ref]["value"])
    return float(f"{m[1]}.{m[3] or 0}") * MULT[m[2]]

def nets():
    out = defaultdict(list)
    for p in PARTS:
        for pin in p["pins"]:
            if pin["net"] != NC:
                out[pin["net"]].append((p, pin))
    return out

def netset(p): return {pin["net"] for pin in p["pins"]}

def checks():
    N, res = nets(), []
    def chk(desc, bad): res.append((desc, list(bad)))
    chk("every net joins at least two pins", (n for n, v in N.items() if len(v) < 2))
    chk("no net has two outputs", (n for n, v in N.items() if sum(pin["type"] in ("out", "pwr_out") for _, pin in v) > 1))
    drive = ("out", "pwr_out", "passive", "io", "oc")
    chk("every input pin has something driving it",
        (f'{p["ref"]}.{pin["num"]}' for v in N.values() for p, pin in v
         if pin["type"] in ("in", "pwr_in") and not any(q["type"] in drive for _, q in v)))
    cap = lambda net: any(p["kind"] in ("C", "CP") and netset(p) == {net, "GND"} for p in PARTS)
    chk("every supply pin has a capacitor to ground", (f'{p["ref"]}.{pin["num"]}' for p in PARTS for pin in p["pins"]
                                                       if pin["type"] == "pwr_in" and not cap(pin["net"])))
    pull = lambda net: any(p["kind"] == "R" and net in netset(p) and netset(p) & {"+3V3D", "+3V3A"} for p in PARTS)
    chk("open-collector outputs have a pull-up", (n for n, v in N.items() if any(pin["type"] == "oc" for _, pin in v) and not pull(n)))
    level = {"+12V": 12, "VIN_F1": 11.5, "SEED_VIN": 11, "GND": 0, "-12V": -12}
    chk("polarised capacitors are the right way round",
        (p["ref"] for p in PARTS if p["kind"] == "CP" and not level[p["pins"][0]["net"]] > level[p["pins"][1]["net"]]))
    net_of = lambda ref, num: next(pin["net"] for pin in BYREF[ref]["pins"] if pin["num"] == num)
    fb = lambda a, b: any(p["kind"] == "R" and netset(p) == {a, b} for p in PARTS)
    chk("every op-amp has a feedback resistor from output to inverting input",
        (f"{u}.{o}" for u, i, o in [("U1", "2", "1"), ("U1", "6", "7"), ("U2", "2", "1"), ("U2", "6", "7")] if not fb(net_of(u, i), net_of(u, o))))
    chk("Seed analog pins never connect straight to a 12 V rail",
        (pin["num"] for pin in BYREF["A1"]["pins"] if pin["net"] in ("+12V", "-12V", "P12V_IN", "M12V_IN")))
    return res

def calcs():
    out = []
    def calc(desc, text, ok): out.append((desc, text, ok))
    g, off = val("R10") / val("R8"), val("R10") / val("R9") * 10.0
    adc = lambda v: off - g * v
    calc("CV pin voltage at -5 / 0 / +5 V in", f"{adc(-5):.2f} / {adc(0):.2f} / {adc(5):.2f} V", -0.01 <= adc(5) and adc(-5) <= 3.31)
    calc("CV low-pass corner", f"{1 / (2 * math.pi * val('R10') * val('C27')) / 1e3:.1f} kHz", True)
    gain = val("R15") / (val("R14") + 100)
    vpp = 2 * math.sqrt(2) * gain
    calc("audio out gain, level for a 1 V RMS Seed", f"x{gain:.2f}, {vpp:.1f} V peak to peak", 9 <= vpp <= 11)
    load = 1 / (1 / 47e3 + 1 / (100 + val("R14")))
    calc("audio out bass corner (Seed's 2.2 uF into our load)", f"{1 / (2 * math.pi * 2.2e-6 * load):.1f} Hz", 1 / (2 * math.pi * 2.2e-6 * load) < 10)
    calc("audio out treble corner", f"{1 / (2 * math.pi * val('R15') * val('C31')) / 1e3:.0f} kHz", 1 / (2 * math.pi * val("R15") * val("C31")) > 40e3)
    led = (5 - 1.2) / (440 + val("R4")) * 1e3
    calc("MIDI LED current from a 5 V sender (needs 1.6 mA)", f"{led:.1f} mA", led > 3.2)
    sink = 3.3 / val("R5") * 1e3
    calc("optocoupler output sink current (max 16 mA)", f"{sink:.1f} mA", sink < 16)
    vin = 12 - 0.3 - 0.15 * (val("R1") + val("R2"))
    calc("Seed VIN at an estimated 150 mA (allowed 4 to 17 V)", f"{vin:.1f} V", 4 < vin < 17)
    iref = ((11.4 - 0.3 - 10) / val("R3") - 2 * 10 / val("R9")) * 1e3
    calc("-10 V reference bias at a low -11.4 V rail (needs 0.1 mA)", f"{iref:.2f} mA", iref > 0.2)
    calc("load on the Seed's analog 3.3 V", f"{(9 * 3.3 / 10e3 + 0.3e-3) * 1e3:.1f} mA", True)
    return out

# ================================================================ exports
def kicad_netlist():
    q = lambda s: '"' + str(s).replace('"', "'") + '"'
    o = ['(export (version "E")', '  (design (source "hw/netlist.py") (tool "wavetable-poly netlist.py"))', "  (components"]
    for p in PARTS:
        o.append(f'    (comp (ref {q(p["ref"])}) (value {q(p["value"])}) (footprint {q(p["fp"])})'
                 f' (tstamps {q(uuid.uuid5(uuid.NAMESPACE_DNS, "wtpoly." + p["ref"]))}))')
    o += ["  )", "  (nets"]
    for i, (name, nodes) in enumerate(sorted(nets().items()), 1):
        o.append(f"    (net (code {q(i)}) (name {q(name)})")
        o += [f'      (node (ref {q(p["ref"])}) (pin {q(pin["num"])}))' for p, pin in nodes]
        o.append("    )")
    return "\n".join(o + ["  )", ")"]) + "\n"

def bom_rows():
    groups = defaultdict(list)
    for p in PARTS:
        value = "10k lin" if p["kind"] == "RV" else "3.5 mm mono jack" if p["mpn"].endswith("PJ398SM") else p["value"]
        groups[(p["kind"], value, p["fp"], p["mpn"])].append(p["ref"])
    num = lambda r: int(re.sub(r"\D", "", r))
    return [(len(refs), " ".join(sorted(refs, key=num)), value, mpn, fp)
            for (kind, value, fp, mpn), refs in sorted(groups.items(), key=lambda kv: (kv[0][0], num(kv[1][0])))]

if __name__ == "__main__":
    out = Path(__file__).resolve().parent / "out"
    out.mkdir(exist_ok=True)
    ok = True
    for desc, bad in checks():
        ok &= not bad
        print(f"{'PASS' if not bad else 'FAIL'}  {desc}" + (f": {', '.join(map(str, bad))}" if bad else ""))
    for desc, text, good in calcs():
        ok &= good
        print(f"{'PASS' if good else 'FAIL'}  {desc}: {text}")
    N = nets()
    (out / "wavetable-poly.net").write_text(kicad_netlist())
    (out / "nets.txt").write_text("".join(
        f"{name}\n" + "".join(f"    {p['ref']}.{pin['num']}  ({p['value']}, {pin['name']})\n" for p, pin in nodes) for name, nodes in sorted(N.items())))
    with open(out / "bom.csv", "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["Qty", "References", "Value", "Part", "Footprint"])
        w.writerows(bom_rows())
    unused = sum(pin["net"] == NC for p in PARTS for pin in p["pins"])
    print(f"{len(PARTS)} parts, {len(N)} nets, {unused} pins deliberately unconnected; wrote {out}")
    sys.exit(0 if ok else 1)
