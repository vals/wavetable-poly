#!/usr/bin/env python3
"""Height check for the wavetable polysynth: does everything fit between board and panel,
do the knobs line up, and how deep is the module? Millimetres throughout; a part's heights
are measured from the board face it stands on. Run: python3 tools/height_check.py

Where the numbers come from (read from the drawings on 2026-11-09):
  [A] Alpha 9 mm catalogue, outline drawing RD901F-40-00D; tolerances, nut and washer from
      Alpha spec SLH-211-414 for the same series (Tayda's copy)
      https://static.chipdip.ru/lib/057/DOC027057353.pdf
      https://www.taydaelectronics.com/datasheets/files/SP26020021_RD901F-40-15R1-B10K-0CD-1.pdf
  [T] Thonk's drawing of the Thonkiconn PJ398SM
      https://www.thonk.co.uk/wp-content/uploads/2018/07/Thonkiconn_Jack_Datasheet-new.jpg
  [E] Alps EC11 catalogue (April 2019), drawing 5: EC11E vertical with push switch
      https://resources.ampheo.com/static/datasheets/alps-alpine/ec11e1534408.pdf
  [P] Pololu dimension drawing, item 3760, 1.3 inch SH1106 SPI OLED (23 June 2021)
      https://www.pololu.com/file/0J1814/graphical-oled-display-128x64-1.3-white-spi-dimensions.pdf
  [S] Daisy Seed datasheet v1.0.5, technical drawing
      https://www.electrokit.com/upload/product/41020/41020659/Daisy_Seed_datasheet_v1.0.5.pdf
  [K] the name of KiCad's footprint SW_PUSH_6mm_H13mm
Numbers marked "assumed" are not from a drawing: check them on the parts you buy."""
import sys

PANEL, BOARD = 1.6, 1.6                 # FR4 panel and main board (docs/bom.md)

POT_FACE, POT_TOL = 10.0, 0.5           # [A] board to the face the panel rests on
POT_BUSHING, POT_SHAFT = 5.0, 15.0      # [A] threaded bushing; shaft length from that face (the -15F part)
POT_NUT = 2.0 + 0.4                     # [A] nut plus washer
JACK_FACE, JACK_BUSHING, JACK_PINS = 9.0, 5.5, 3.5      # [T] body, bushing above it, pins below it
JACK_NUT = 2.0                          # assumed
ENC_BODY, ENC_BUSHING, ENC_TIP = 4.5, 7.0, 24.5         # [E] body, plain bushing, shaft tip (20 mm shaft)
BUTTON_TOP = 13.0                       # [K]
OLED_GLASS, OLED_BOARD, OLED_UNDERSIDE = 1.5, 1.2, 1.2  # [P] glass, its board, parts on the back
OLED_LIFT = 2 * 2.54                    # underside of the display board above the main board: a pin header
                                        # with two plastic spacers (assumed 2.54 each), soldered in
POWER_TAILS = 1.5                       # assumed: power header pins showing on the front, under the display
SEED_SOCKET, SEED_SPACER = 8.5, 2.54    # assumed: standard socket strip; plastic of the Seed's pin header
SEED_BOARD, SEED_PARTS = 1.6, 5.0       # [S] board; tallest part on it (the debug header)

rows = []
def check(what, value, low, high=None, note=""):
    ok = value >= low and (high is None or value <= high)
    limit = f"min {low:g}" if high is None else f"{low:g} to {high:g}"
    rows.append((ok, f"{what}: {value:.2f} ({limit}){'  ' + note if note else ''}"))

# The pots are the tallest thing the panel can rest on, so they set the distance; everything
# else floats up to the panel or stops short of it. Worst cases use the pots' tolerance.
inside, lowest, highest = POT_FACE, POT_FACE - POT_TOL, POT_FACE + POT_TOL
front = inside + PANEL

check("pot: thread left above the panel for washer and nut", POT_BUSHING - PANEL - POT_NUT, 0.3)
check("jack: lifted off the board so its body meets the panel", inside - JACK_FACE, 0, 1.5, "solder it with the panel fitted")
check("jack: pins still showing through the board, tallest pots", JACK_PINS - (highest - JACK_FACE) - BOARD, 0.3)
check("jack: thread left above the panel for its nut", JACK_BUSHING - PANEL - JACK_NUT, 0.3)
check("encoder: bushing end below the panel front (it has no nut)", front - (ENC_BODY + ENC_BUSHING), -0.5, PANEL)
pot_knob, enc_knob = POT_FACE + POT_SHAFT - front, ENC_TIP - front
check("knobs: pot shaft above the panel", pot_knob, 10)
check("knobs: encoder shaft above the panel", enc_knob, 10)
check("knobs: pot and encoder shafts end at the same height, difference", abs(pot_knob - enc_knob), 0, 1.5)
check("button: plunger above the panel, tallest pots", BUTTON_TOP - (highest + PANEL), 0.5, 3)
glass = OLED_LIFT + OLED_BOARD + OLED_GLASS
check("display: gap between glass and panel, shortest pots", lowest - glass, 0.3, 3)
check("display: gap between its back and the power header pins", OLED_LIFT - OLED_UNDERSIDE - POWER_TAILS, 0.5)
lift_min, lift_max = POWER_TAILS + 0.5 + OLED_UNDERSIDE, lowest - 0.3 - OLED_BOARD - OLED_GLASS
check("display: height of its board above the main board", OLED_LIFT, lift_min, lift_max,
      f"a standard 8.5 mm socket would put it at {8.5 + 2.54:.1f}: too high")
depth = inside + BOARD + SEED_SOCKET + SEED_SPACER + SEED_BOARD + SEED_PARTS

if __name__ == "__main__":
    for ok, line in rows: print(f"{'PASS' if ok else 'FAIL'}  {line}")
    print(f"panel sits {inside:g} mm above the board ({lowest:g} to {highest:g} with the pots' tolerance); its front is at {front:g} mm")
    print(f"depth behind the panel, to the top of the Seed: {depth:.1f} mm (the power cable's plug is not included)")
    sys.exit(0 if all(ok for ok, _ in rows) else 1)
