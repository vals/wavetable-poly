# Fabrication files, rev 0.1

Written by `hw/kicad_fab.py` from the two KiCad boards. Do not edit: change the design and run it again.

## What is here

| File | For |
|---|---|
| `wavetable-poly-main-rev0.1.zip` | Main board: Gerbers and drill files, zipped for upload |
| `wavetable-poly-panel-rev0.1.zip` | Front panel: Gerbers and drill files, zipped for upload |
| `main/placement-rear.csv` | Assembly: where each rear-side surface-mount part goes |
| `main/parts-rear-smd.csv` | Assembly: the parts the maker fits (60 parts), each with its JLCPCB/LCSC part number |
| `main/jlcpcb-bom.csv`, `main/jlcpcb-cpl.csv` | The same parts list and placement file under the column names JLCPCB's upload form asks for |
| `main/parts-by-hand.csv` | The 19 parts in the schematic that we solder ourselves |
| `main/*-drl_map.pdf`, `panel/*-drl_map.pdf` | Drawings of the holes, for checking by eye |
| `main/`, `panel/` | The unzipped Gerbers and drill files |

## What to tell the board maker

| | Main board | Front panel |
|---|---|---|
| Size | 58 x 108 mm | 60.6 x 128.5 mm |
| Copper layers | 4 (outer layers carry tracks, both inner layers are ground) | 2 as far as the order form goes; the files hold no copper |
| Thickness | 1.6 mm | 1.6 mm |
| Thinnest track, smallest gap | 0.20 mm, 0.20 mm | none |
| Smallest hole | 0.3 mm (vias) | 4.5 mm |
| Plated slots | 2.4 x 1.2, 3 x 1.5 mm | none |
| Unplated holes | none | 16 round holes up to 7.5 mm, 4 slots 5 x 3.2 mm, one cut-out 31 x 17.2 mm with 1 mm corners |
| Solder mask, lettering | green: JLCPCB's cheaper "Economic" assembly takes four-layer boards only in green | black mask, white lettering |
| Assembly | rear side only, 60 surface-mount parts | none |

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
4. **Encoder and button.** Measured 2026-11-17: encoder bushing 6.96 mm and button plunger 3.19 mm, for the panel's 7.5 and 4.5 mm holes. The encoder's pin rows (14.5 mm apart), lugs (11.3 mm apart, 2.42 mm wide) and shaft tip (24.5 mm) also match the footprint. Not tried in a board.
5. **Routing.** It passes KiCad's rule check and a scripted audio-layout review, and the Gerber and drill files were drawn with `tools/gerber_view.py` and looked over by the assistant; no person has looked it over. Open the board in KiCad.
6. **Assembly files.** The supplier part numbers were read off JLCPCB's part pages on 2026-11-09 (see `hw/suppliers.py`). Stock was looked at on 2026-11-10: every line had at least 1,000 in stock after R1 and R2 were changed to a part that is. Looked at again on 2026-11-18: all 24 part types in stock, the lowest being the 100 uF capacitor C82003 at 1,009 (4 per board) and the 3.3 ohm resistor C313912 at 5,580. The maker's preview must be checked for the turn of every part: placement files and part libraries often disagree by 90 or 180 degrees.
7. **Nothing has been built.** A first order is a prototype: order few.

## Ordering at JLCPCB

Two separate orders, each started by uploading a zip on jlcpcb.com's quote page. Order 1's options
were set on JLCPCB's form on 2026-11-18 and are written as the form names them; order 2's are as
remembered, not read off the form: where the form differs, go by the meaning. Anything not listed
stays at its default.

**Order 1: main board with assembly.** Upload `wavetable-poly-main-rev0.1.zip`.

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

**Order 2: front panel.** Upload `wavetable-poly-panel-rev0.1.zip`.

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
