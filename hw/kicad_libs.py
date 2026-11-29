#!/usr/bin/env python3
"""Project-local KiCad libraries: the two footprints and one symbol that the stock
libraries lack, plus the library tables and a minimal project file. Everything is
derived from the installed stock libraries, so it can be regenerated at any time.
Run: python3 hw/kicad_libs.py"""
import json, uuid
from pathlib import Path
import sexpr as sx
from sexpr import q

NAME = "wavetable-poly"
OUT = Path(__file__).parent / "kicad"
REF_SYM = "LM4040DBZ-10_Pin3"
OLED_FP = "OLED_1.3in_SPI_7pin_Socket"
ENC_FP = "RotaryEncoder_Alps_EC11E-Switch_Vertical_H20mm_LongSlots"

def rect(x0, y0, x1, y1, layer, width):
    key = f"{layer} {x0} {y0} {x1} {y1}"
    return ["fp_rect", ["start", f"{x0:g}", f"{y0:g}"], ["end", f"{x1:g}", f"{y1:g}"],
            ["stroke", ["width", f"{width:g}"], ["type", "solid"]], ["fill", "no"], ["layer", q(layer)],
            ["uuid", q(uuid.uuid5(uuid.NAMESPACE_URL, "wavetable-poly/" + key))]]

# 1.3 inch SPI OLED module, from Pololu's dimension drawing for item 3760 (23 June 2021): board
# 35.4 x 33.5 mm, 7-pin header centred along the top edge with its row 2.0 mm in, lit area
# 29.42 x 14.7 mm starting 7.35 mm below the top edge. Other sellers' modules differ slightly.
# Footprint axes: pins run along +y, so the module hangs towards -x (placed turned 90 degrees).
OLED_BOARD = (2.0 - 33.5, 7.62 - 17.7, 2.0, 7.62 + 17.7)
OLED_WINDOW = (2.0 - 22.05, 7.62 - 14.71, 2.0 - 7.35, 7.62 + 14.71)       # the lit area

def oled_outline(fp):
    """Make the courtyard the whole display module, so KiCad checks what sits beside it."""
    fp[:] = [c for c in fp if not (isinstance(c, list) and c[0].startswith("fp_") and sx.find(c, "layer")[1] == '"F.CrtYd"')]
    fp += [rect(*OLED_BOARD, "F.CrtYd", 0.05), rect(*OLED_BOARD, "F.Fab", 0.1), rect(*OLED_WINDOW, "F.Fab", 0.1)]

def lug_slots(fp):
    """The pot's two lug slots. Each lug is a strip of sheet metal standing across the line between the
    lugs, so the slots are long across that line, as in the stock footprint. Measured on a Tayda
    RD901F-40-15R1 (2026-11-14): 10.65 mm across the lugs' flat outer faces, 12.04 mm across their hooks.
    Slots 1.2 mm along the line (10.8 mm across their outer edges, so the hooks catch) and 2.4 mm across
    it: the stock 1.1 x 1.8 mm is shorter than the board maker's rule for plated slots (twice as long
    as wide). An earlier version turned the slots along the line, from a misreading of Alpha's drawing."""
    lugs = [c for c in fp if isinstance(c, list) and c[0] == "pad" and c[1] == '""']
    assert len(lugs) == 2 and all(sx.find(c, "drill")[1:] == ["oval", "1.1", "1.8"] and sx.find(c, "at")[3:] == ["90"] for c in lugs)
    for c in lugs:
        del sx.find(c, "at")[3:]                        # unturned: x is across the lug line, y along it
        sx.find(c, "size")[1:] = ["3", "2"]
        sx.find(c, "drill")[1:] = ["oval", "2.4", "1.2"]

def long_slots(fp):
    """The encoder's two lug slots, 2.8 x 1.5 mm in the stock footprint, lengthened to 3.0 mm for the same
    fab rule, with the pads grown to keep 0.25 mm of copper round them."""
    lugs = [c for c in fp if isinstance(c, list) and c[0] == "pad" and c[1] == '"MP"']
    assert len(lugs) == 2 and all(sx.find(c, "drill")[1:] == ["oval", "2.8", "1.5"] and sx.find(c, "size")[1:] == ["3.2", "2"] for c in lugs)
    for c in lugs:
        sx.find(c, "size")[1:] = ["3.5", "2"]
        sx.find(c, "drill")[1:] = ["oval", "3", "1.5"]

def derive_footprint(lib, name, new, pads, note, edit=None):
    """Copy a stock footprint under a new name with some pads renamed."""
    fp = sx.parse((sx.FPDIR / f"{lib}.pretty" / f"{name}.kicad_mod").read_text())
    if edit: edit(fp)
    fp[1] = q(new)
    hit = set()
    for c in fp:
        if not isinstance(c, list): continue
        if c[0] == "descr": c[1] = q(sx.unq(c[1]) + " -- " + note)
        if c[0] == "property" and c[1] == '"Value"': c[2] = q(new)
        if c[0] == "pad" and sx.unq(c[1]) in pads:
            hit.add(sx.unq(c[1])); c[1] = q(pads[sx.unq(c[1])])
    assert hit == set(pads), f"{name}: pads {set(pads) - hit} not found"
    d = OUT / f"{NAME}.pretty"
    d.mkdir(parents=True, exist_ok=True)
    (d / f"{new}.kicad_mod").write_text(sx.dump(fp) + "\n")

def footprints():
    derive_footprint("Connector_Audio", "Jack_3.5mm_QingPu_WQP-PJ398SM_Vertical_CircularHoles",
                     "Jack_3.5mm_QingPu_WQP-PJ366ST_Vertical_CircularHoles", {"TN": "R"},
                     "stereo PJ366ST on the mono PJ398SM pattern, ring contact where the switch pin was. "
                     "The seller says the hole pattern is the same; WHICH PAD IS RING IS NOT CONFIRMED. "
                     "TEST A PART WITH A CONTINUITY METER BEFORE ORDERING BOARDS.")
    derive_footprint("Potentiometer_THT", "Potentiometer_Alpha_RD901F-40-00D_Single_Vertical",
                     "Potentiometer_Alpha_RD901F-40-00D_Single_Vertical_MP", {"": "MP"},
                     "mounting lugs named MP so the pot body can be grounded, lug slots sized from a measured part and lengthened for the board maker's slot rule.", lug_slots)
    derive_footprint("Rotary_Encoder", "RotaryEncoder_Alps_EC11E-Switch_Vertical_H20mm", ENC_FP, {},
                     "lug slots lengthened to twice their width, as the board maker asks of plated slots.", long_slots)
    derive_footprint("Connector_PinSocket_2.54mm", "PinSocket_1x07_P2.54mm_Vertical", OLED_FP, {},
                     "pin row for a 1.3 inch 7-pin SPI OLED module on a raised pin header, courtyard drawn around the "
                     "whole module (Pololu item 3760). MODULE SIZE AND PIN ORDER VARY BY SELLER: CHECK THE ONE YOU BUY.", oled_outline)

def ref_symbol():
    """Stock LM4040DBZ-10 with pin 3 as a visible passive pin, so it can be tied to the
    anode (the stock symbol marks it no-connect; TI allows float or tie to anode)."""
    s = sx.lib_symbol("Reference_Voltage", "LM4040DBZ-10")
    old, s[1] = sx.unq(s[1]), q(REF_SYM)
    for c in s[2:]:
        if c[0] == "property" and c[1] == '"Value"': c[2] = q(REF_SYM)
        if c[0] == "property" and c[1] == '"Description"': c[2] = q(sx.unq(c[2]) + ", pin 3 drawn so it can be tied to the anode")
        if c[0] != "symbol": continue
        c[1] = q(REF_SYM + sx.unq(c[1])[len(old):])
        for p in sx.find_all(c, "pin"):
            if sx.unq(sx.find(p, "number")[1]) != "3": continue
            p[1] = "passive"
            p[:] = [x for x in p if not (isinstance(x, list) and x[0] == "hide")]
            sx.find(p, "at")[1:] = ["-1.27", "-3.81", "90"]     # comes up to the anode side of the diode
            sx.find(p, "name")[1] = q("A3")
    return s

def write():
    OUT.mkdir(parents=True, exist_ok=True)
    footprints()
    lib = ["kicad_symbol_lib", ["version", "20251024"], ["generator", q("kicad_symbol_editor")], ["generator_version", q("10.0")], ref_symbol()]
    (OUT / f"{NAME}.kicad_sym").write_text(sx.dump(lib) + "\n")
    table = '({kind}_lib_table\n\t(version 7)\n\t(lib (name "{n}")(type "KiCad")(uri "${{KIPRJMOD}}/{n}.{ext}")(options "")(descr "Wavetable Poly project library"))\n)\n'
    (OUT / "sym-lib-table").write_text(table.format(kind="sym", n=NAME, ext="kicad_sym"))
    (OUT / "fp-lib-table").write_text(table.format(kind="fp", n=NAME, ext="pretty"))
    pro = OUT / f"{NAME}.kicad_pro"
    if not pro.exists():        # KiCad fills in the rest; never overwrite a project the user has edited
        pro.write_text(json.dumps({"meta": {"filename": pro.name, "version": 3}}, indent=2) + "\n")

if __name__ == "__main__":
    write()
    print("wrote", OUT)
