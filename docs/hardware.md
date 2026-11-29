# Hardware: pin map and circuit values

Brain: Daisy Seed footprint (original Seed or Seed3). Decided 2026-11-09.

Where values come from:
- **Ref** = copied from the maker's open-hardware Seed3 Eurorack Dev Kit, Rev3 schematic
  (MIT licence), read on 2026-11-09.
- **Ours** = our own choice, not yet tested.

Nothing here has been built or measured.

## Schematic

- Source of truth: [../hw/netlist.py](../hw/netlist.py) lists every part, pin and net,
  runs the electrical checks and design calculations, and writes
  `hw/out/wavetable-poly.net` (KiCad netlist format), `hw/out/bom.csv` and
  `hw/out/nets.txt`.
- KiCad project: `hw/kicad/wavetable-poly.kicad_pro` (KiCad 10). Its schematic,
  `wavetable-poly.kicad_sch`, is written from the netlist by
  [../hw/kicad_sch.py](../hw/kicad_sch.py). Change the netlist and regenerate: edits
  made to the schematic in KiCad are overwritten.
- Drawings (rev 0.1): [schematic-kicad.pdf](schematic-kicad.pdf) is KiCad's own plot of
  that schematic. [schematic.svg](schematic.svg) is the earlier drawing from
  [../hw/draw.py](../hw/draw.py). Both come from the same netlist. Pins with the same
  net name are connected.

### Checked in KiCad

Run `python3 hw/kicad_sch.py && python3 hw/kicad_check.py`. Last run 2026-11-09 with
KiCad 10.0.8, all pass (the board checks are listed under [Board](#board)):

1. Every part's pins are the pads of its footprint, with no named pad left over
   (80 parts).
2. KiCad's electrical rule check on the schematic: no errors, no warnings.
3. The netlist KiCad extracts from the schematic equals `netlist.py`, part by part
   (value and footprint) and pin by pin: 80 parts, 52 nets, 242 connected pins, 12 pins
   left unconnected on purpose.

Symbols and footprints are KiCad's stock ones, including the Daisy Seed
(`MCU_Module:Electrosmith_Daisy_Seed_Rev4`, footprint `Module:Electrosmith_Daisy_Seed`),
whose pin functions agree with the pin map below. Five items are project-local, made
from stock parts by [../hw/kicad_libs.py](../hw/kicad_libs.py):

| Item | Made from | Change |
|---|---|---|
| Footprint for the stereo MIDI jack (PJ366ST) | Stock mono Thonkiconn PJ398SM footprint | Switch pad renamed to ring |
| Footprint for the pots | Stock Alpha RD901F footprint | Mounting lugs named so they can be grounded; lug slots sized from a measured pot (see [Heights](#heights)) |
| Footprint for the display | Stock 1x7 pin row | Outline drawn around the whole display module (35.4 x 33.5 mm, from Pololu's drawing), so KiCad checks what sits beside it |
| Footprint for the encoder | Stock Alps EC11E footprint | Lug slots lengthened from 2.8 to 3.0 mm: the board maker wants plated slots twice as long as wide |
| Symbol for the LM4040 | Stock LM4040DBZ-10 symbol | Pin 3 drawn, so it can be tied to the anode |

### Not done

- **The stereo jack's footprint is confirmed on paper.** The maker's drawing for the
  part bought (Qingpu WQP419GR, Tayda A-7897, read 2026-11-14) gives the three pins on
  one line, 3.1 mm and 11.4 mm from the outer pin, with the socket's centre 6.48 mm
  from it: the positions the footprint has. A continuity test on a part the same day
  found sleeve on the outer pin, ring in the middle, tip at the far end, as the
  footprint names them. Not yet tried: a part pushed into a board.
- The board is placed and routed, and the routing passes a scripted audio-layout
  review, but no person has looked it over yet: see [Board](#board).
- Schematic and board were checked with KiCad's command-line tool only; nobody has
  opened them in the KiCad window yet.

## Board

`hw/kicad/wavetable-poly.kicad_pcb`: the 58 x 108 mm board with all 80 parts placed and
every connection routed. Drawings: [board-front.svg](board-front.svg) and
[board-rear.svg](board-rear.svg) (rear seen from behind).

- Front (17 parts): pots, jacks, encoder, button and display socket, at the positions
  in [../tools/panel_layout.py](../tools/panel_layout.py).
- Rear (63 parts): the Seed on sockets, the power header and every surface-mount part,
  at least 1 mm apart so tracks and vias fit between them. Each small part sits at the
  chip pin it serves, decoupling capacitors first. Nothing is placed under the Seed.
- [../hw/kicad_pcb.py](../hw/kicad_pcb.py) writes the board from KiCad's own reading of
  the schematic; [../hw/pcb_place.py](../hw/pcb_place.py) holds the positions. It
  refuses to overwrite a board that has tracks unless run with `--force`, so routing
  done by hand in KiCad is not lost by accident.

### Routing

- Four copper layers: parts and tracks on the two outer ones, both inner ones solid
  ground. The supply rails are few and run as wide tracks, so a second ground plane is
  worth more here than a supply plane. The planes keep 0.2 mm from other nets' pins;
  KiCad's default of 0.5 mm would cut a slot along each row of the Seed's pins.
- Track widths: 0.25 mm for signals, 0.5 mm for the 12 V rails and the Seed's supply,
  0.4 mm for the 3.3 V rails and the -10 V reference. Clearance 0.2 mm throughout.
- [../hw/kicad_route.py](../hw/kicad_route.py) routes the board in three stages:
  1. What an audio layout needs short is laid first, by the shortest path: each supply
     pin to its decoupling capacitor, the op-amp input nodes, and the clock and data
     lines, which keep 1 mm from the input nodes. The lists are in
     [../hw/pcb_place.py](../hw/pcb_place.py).
  2. The Freerouting autorouter (v2.5.0), run without its window and with its usage
     reporting off, in repeated rounds, routes the rest around those tracks. On this
     board it stalls with 10 to 16 connections open, however much room it has.
  3. [../hw/pcb_finish.py](../hw/pcb_finish.py) closes what is left by shortest path,
     gives every ground pad its own via to the ground planes in place of the router's
     ground tracks, and removes the stubs, unused vias and under-width pieces.
- Nothing the stages produce is taken on trust: the board then goes through KiCad's
  rule check and the review, below.
- The router does not give the same answer twice, so the routed board file is the
  result to keep. To route afresh (about four minutes):
  `python3 hw/kicad_pcb.py --force && python3 hw/kicad_route.py && python3 hw/kicad_check.py`

### Checked in KiCad

Run `python3 hw/kicad_check.py`. Last run 2026-11-09, on the routed board:

1. KiCad's design rule check: no part outline overlaps another, no copper too close
   (tracks, vias and pads included), nothing in the space kept free for the USB plug.
2. Board and schematic agree: same parts, footprints, nets and fields.
3. KiCad also reports 25 through-hole solder joints under a part on the other side:
   10 power-header pins under the display and 15 pot pins under the Seed. Both modules
   stand on sockets above those joints, so this is intended. The check script accepts
   exactly these and fails on any other.
4. Every connection is routed: 778 track pieces (555 rear, 223 front) and 82 vias,
   none thinner than 0.2 mm.

Smallest gaps, measured by KiCad on the real footprints:

| Between | Gap | Where |
|---|---|---|
| Copper of different parts | 0.82 mm | A capacitor and the display header |
| Part outlines, front | 1.51 mm | Neighbouring jacks |
| Part outlines, rear | 0.11 mm | Small parts beside the Seed (outlines may touch, not overlap) |
| Part copper and board edge | 1.02 mm | A capacitor by the display header |

The check was tried on a deliberately broken copy (a capacitor on the op-amp, the
button pushed into the display, a resistor in the USB plug's space): KiCad reported
all three.

### Reviewed as an audio layout

[../hw/kicad_review.py](../hw/kicad_review.py) measures what KiCad's rule check cannot
judge (run `python3 hw/kicad_review.py`). The limits are rules of thumb for a board of
this kind, printed beside each measurement. Last run 2026-11-09: nothing flagged.

| Point | Measured | Limit used |
|---|---|---|
| Supply pin to its decoupling capacitor, along the copper | 3.2 to 5.2 mm; bulk capacitors 8.4 and 8.9 mm | 10 mm; bulk 40 mm |
| Capacitor's ground pad to the planes | 1.0 to 1.6 mm | 5 mm |
| Op-amp input nodes, total copper | 11 to 24 mm, no vias | 30 mm |
| Sensitive tracks within 0.6 mm of a clock or data line | 0 mm, except 0.8 mm of the reference and 2.7 mm of a CV line beside MIDI in | 3 mm (inputs), 15 mm (outputs) |
| Voltage lost along supply tracks | 6.6 mV on the Seed's supply at 150 mA; under 2 mV elsewhere | 10 mV |
| Ground planes | one piece each; copper between the Seed's pins in 33 of 38 gaps | one piece |

The first routed board failed this review on 13 points, and three causes were fixed:

- **Small parts were scattered round each chip.** Decoupling capacitors sat 5 to 32 mm
  from their pins and the op-amp input nodes were 26 to 52 mm long. Parts are now
  placed at the pin they serve and those connections are routed first.
- **Ground pads were chained by long tracks.** Capacitors reached the planes through up
  to 16 mm of track. Every ground pad now has its own via.
- **The ground planes were slotted.** With KiCad's default plane gap no copper was left
  between any of the Seed's pins, cutting a 48 mm slot along each row.

### Not checked

- **Noise itself.** The review measures the layout, not the result. Only the first
  build can show how quiet the outputs are with the Seed running beside them.
- **A person's eye.** The limits are mine and the review only sees what it was told to
  look for. Open the board in KiCad before ordering.
- **Build order.** The Seed's socket pins come through the front about 2.8 mm from the
  centre pots' bodies, so the sockets probably need soldering before the pots go in.

## Front panel

`hw/kicad/panel/wavetable-poly-panel.kicad_pcb`: the panel as a board of its own,
written by [../hw/kicad_panel.py](../hw/kicad_panel.py). KiCad's drawing of it:
[panel-kicad.svg](panel-kicad.svg).

- 60.6 x 128.5 mm (12HP, 3U), 1.6 mm FR4, no copper. Black solder mask and white
  lettering are options chosen when ordering, not part of the file.
- Unplated holes: pots 7.3 mm, jacks 6.3 mm, encoder 7.5 mm, button 4.5 mm; four
  5 x 3.2 mm mounting slots; a 31 x 17.2 mm display cut-out with 1 mm corner radius.
- Lettering in KiCad's stroke font, 1.6 mm high (title 2.4 mm), on the front. The
  revision is printed on the back.
- Positions, hole sizes and lettering come from
  [../tools/panel_layout.py](../tools/panel_layout.py), the file the main board is
  placed from, and the panel sits at the same KiCad coordinates as the main board.

Checked by the same script (`python3 hw/kicad_panel.py`), last run 2026-11-09, all pass:

1. KiCad's design rule check on the panel: no errors or warnings.
2. All 16 part holes sit over their parts on the main board (largest offset 0.00 mm).
3. The display's lit area is inside the cut-out with 0.74 mm to spare all round.
4. Lettering is clear of knobs, nuts, holes and edges: the closest is 0.73 mm.

Measured on the parts (2026-11-17): the encoder's bushing (6.96 mm) and the button's
plunger (3.19 mm), which set those two hole sizes. Assumed, not from a drawing: the 0.3 mm added to the pot and jack
threads. The earlier idea of a plated ground ring round the mounting slots is dropped:
with no copper the panel is simply unconnected.

## Fabrication files

`fab/`, written by [../hw/kicad_fab.py](../hw/kicad_fab.py) (`python3 hw/kicad_fab.py`).
[../fab/README.md](../fab/README.md) says what each file is for, what to tell the board
maker, and what to check before ordering.

- Main board: 11 Gerber files (four copper layers, masks, paste, lettering, outline),
  drill files, and for assembly a placement file and a parts list for the 60
  surface-mount parts on the rear, each line with its JLCPCB/LCSC part number. A second
  list holds the 19 parts soldered by hand.
- Front panel: 7 Gerber files and drill files.
- Each board's Gerbers and drill files are also zipped for upload.

The script refuses to write anything unless every check on both boards passes, and it
checks what it wrote. Last run 2026-11-09, all pass:

1. Every layer asked for has its Gerber file.
2. The outline in the Gerbers measures 58.00 x 108.00 mm and 60.60 x 128.50 mm.
3. The drill files hold exactly the holes KiCad counts: 210 plated on the main board,
   20 unplated on the panel.
4. Every hole in the panel's drill file is where the layout puts it.
5. Placement file and parts list agree on the same 60 parts, and every line has a
   supplier part number.

The 24 supplier part numbers are in [../hw/suppliers.py](../hw/suppliers.py). Each was
read off JLCPCB's own part page on 2026-11-09 (maker's part number, value, rating,
package). Sixteen are in its basic range; eight are "extended", which may cost extra to
have fitted: the 100 uF capacitors, the 1 nF capacitors, the diodes, the ferrite beads,
the 3.3 ohm resistors, the MCP6002, the optocoupler and the voltage reference. Four
lines differ from what the schematic first named, for reasons given in that file: the
Schottky diode is a B5819WS (40 V, 1 A), the TL072 is ST's, the 1 nF capacitors are
C0G, and the ferrite bead is a 1 A type. The optocoupler's pinout and pad layout were
checked against Everlight's datasheet.

Not done: stock was not checked, nobody has looked at the Gerbers in a viewer, and no
board maker has been sent the files. The design was compared with
the limits JLCPCB publishes; its page does not say whether a board with no copper (the
panel) is accepted.

Last changes made to the board for fabrication, without re-routing
(`python3 hw/kicad_pcb.py --refresh`): the lug slots above, the board's name, revision
and a -12V mark printed on the rear, and the MIDI test pad left out of the parts list.

## 3D pictures

[renders/front.png](renders/front.png), [renders/front-angle.png](renders/front-angle.png),
[renders/rear-angle.png](renders/rear-angle.png), [renders/board-front.png](renders/board-front.png)
and [renders/board-rear.png](renders/board-rear.png), drawn by KiCad's renderer from the
routed board (`python3 hw/kicad_render.py`). KiCad has no 3D models for the pots, jacks,
encoder, display or Seed, so the script builds simple ones from the dimensions under
[Heights](#heights), together with the panel and knobs. The lettering is read back from
the panel board, stroke for stroke. The knobs, panel colour and display picture are
illustrative.

## Heights

Checked against the makers' drawings by [../tools/height_check.py](../tools/height_check.py)
(run `python3 tools/height_check.py`; the file lists each source). All checks pass,
2026-11-09.

| Part | From the drawing |
|---|---|
| Pot (Alpha RD901F-40-00D) | Panel rests 10.0 mm above the board (+-0.5); 5 mm threaded bushing; 15 mm shaft |
| Jack (Thonkiconn PJ398SM) | Body 9.0 mm; 5.5 mm bushing; pins 3.5 mm |
| Encoder (Alps EC11E with switch) | Body 4.5 mm; plain 7 mm bushing, no nut; shaft tip 24.5 mm above the board |
| Button (6 x 6 mm, 13 mm version) | Plunger top 13 mm above the board |
| Display (Pololu item 3760) | Glass 1.5 mm, board 1.2 mm, parts on its back 1.2 mm |
| Seed (datasheet v1.0.5) | Board 1.6 mm, tallest part 5 mm, pins 8.4 mm |

What follows from them:

- **The pots set the panel distance: 10 mm.** The jacks are 1 mm shorter, so they are
  lifted to the panel and soldered with the panel fitted. Their pins then show 0.9 mm
  through the board, 0.4 mm if the pots are at the top of their tolerance. That passes,
  but it is the tightest number here.
- **Knobs line up.** Pot shafts end 13.4 mm above the panel, the encoder's 12.9 mm. This
  needs the encoder with the 20 mm shaft; a 15 mm one would sit 5 mm lower.
- **The button needs the 13 mm version**, which stands 1.4 mm proud of the panel. That
  is too little for a cap.
- **The display cannot go on a standard socket.** That would put its glass 3.7 mm above
  the inside of the panel. Its board has to sit 3.2 to 6.5 mm above the main board:
  high enough to clear the power header's pins beneath it, low enough for the glass to
  stay behind the panel. A pin header with a second plastic spacer (about 5.1 mm),
  soldered in, puts the glass about 2 mm behind the panel.
- **Depth behind the panel: 29 mm** to the top of the Seed. The power cable's plug is
  not included.

The drawings also changed three things that are not heights:

- **Pot standoff tabs.** Each pot rests on two metal tabs joined to its grounded frame:
  2.96 mm wide, on the pot's centre line, 8.28 mm between their inner faces, the pin-side
  one 3.65 mm in from the pins' outer faces (measured 2026-11-17; thickness assumed
  0.5 mm). Six front tracks ran under or beside them at RV2, RV5 and RV8 and were moved;
  `python3 tools/pot_tabs.py` checks that no signal track or via is within 0.45 mm.
- **Pot lug holes.** An earlier version turned the two mounting-lug slots to run along
  the line between the lugs, from a reading of Alpha's drawing. A pot measured on
  2026-11-14 showed that was wrong: each lug is a strip standing across that line,
  10.65 mm across the flat outer faces and 12.04 mm across the hooks. The slots now run
  across the line, as in KiCad's stock footprint, 1.2 x 2.4 mm (stock: 1.1 x 1.8, too
  short for the board maker's rule for plated slots), 10.8 mm across their outer edges.
  One MIDI track was moved by hand to clear a lug pad. A pot fits a 1:1 paper print (2026-11-17); not yet tried in a board.
  Also measured: the lug's flat part is 2.98 mm wide and ends 2.57 mm below the body,
  level with the standoff tabs, so it rests on the board; the hooked part that goes
  through the slot is 0.99 mm wide. From the tab tips to the face under the bushing is
  10.08 mm (the design assumes 10.0).
- **Display position.** Pololu's drawing puts the lit area 7.35 mm below the module's
  top edge. The panel window had been drawn 3 mm lower than that and would have hidden
  the top of the picture; it is moved.
- **Display pin order.** Pololu lists GND, VCC, clock, data, reset, data/command, chip
  select: the order the schematic assumes.

Still assumed, not from a drawing: 8.5 mm sockets under the Seed, 2.54 mm header
spacers, 1.5 mm of power-header pin showing on the front, 2 mm jack nuts, and that the
stereo MIDI jack has the heights of the mono one. The display in hand measures as
Pololu's drawing (35.43 x 33.54 mm, 2.93 mm thick with film, same pin order); its
picture seems to start 6.47 mm below the top edge, not 7.35 (measured by eye), so the
panel window is 0.9 mm taller at the top than the lit area needs. The encoder in hand matches the
footprint: pin rows 14.5 mm apart, lugs 11.3 mm apart and 2.42 mm wide in 3.0 mm slots,
shaft tip 24.5 mm.

## Seed placement

On the rear of the PCB, on sockets, long axis vertical, **USB end up**. That puts:
- pins 1 to 15 (encoder, button, display, MIDI) at the top, near those parts;
- pins 16 to 21 (audio, analog ground, analog 3.3 V) at the bottom, near the output jacks;
- pins 22 to 32 (analog inputs) alongside the pots;
- VIN and ground at the top, near the power header.

A 12 mm wide space above the Seed is kept free for a USB plug: on the board it is a
keep-out area, so KiCad reports any part placed there.

## Pin map

| Seed pin | Name | Use |
|---|---|---|
| 1 | D0 | BACK button to ground (internal pull-up) |
| 2 | D1 | Encoder A |
| 3 | D2 | Encoder B |
| 4 | D3 | Encoder push switch |
| 5 to 7 | D4 to D6 | Spare, test pads |
| 8 | D7 | OLED chip select |
| 9 | D8 | OLED clock (SPI1) |
| 10 | D9 | OLED data/command |
| 11 | D10 | OLED data (SPI1) |
| 12 | D11 | OLED reset |
| 13 | D12 | Spare |
| 14 | D13 | MIDI out (USART1 TX), pad only, not fitted |
| 15 | D14 | MIDI in (USART1 RX) |
| 16, 17 | Audio in L, R | Unused, tied to analog ground |
| 18, 19 | Audio out L, R | To output stage |
| 20 | AGND | Ground, joined to pin 40 |
| 21 | 3V3 analog | Pots, CV op-amp |
| 22 to 30 | A0 to A8 | Pots: WAVE, CUTOFF, RESO, ATTACK, DECAY, SUSTAIN, RELEASE, ENV AMT, REVERB |
| 31 | A9 | CV 1 |
| 32 | A10 | CV 2 |
| 33, 34 | D26, D27 | Spare |
| 35 | A11 | Spare analog input, test pad |
| 36, 37 | D29, D30 | Unused (shared with USB) |
| 38 | 3V3 digital | OLED, optocoupler |
| 39 | VIN | +12 V through the filter below |
| 40 | DGND | Ground |

Pin names and functions match both the original Seed datasheet and the Seed3 pinout
table. Eleven of the twelve analog inputs are used directly, so no multiplexer is needed
(the reference kit uses one for its pots).

## Circuits

### Power (Ref)

- Each rail: 0603 ferrite bead, series Schottky diode (the reference uses NSR1020MW2T3G;
  the parts list fits B5819WS, 40 V 1 A, which drops a little more), then
  100 nF + 10 uF + 100 uF to ground.
- +12 V to Seed VIN: 3.3 ohm, 100 uF to ground, 3.3 ohm, 100 uF to ground.
- -10 V reference for the CV inputs: LM4040 10 V shunt reference fed from -12 V through
  2k, with 100 nF across it. SOT-23 pins: 1 (cathode) to ground, 2 (anode) is the
  -10 V node, 3 tied to the anode, which TI recommends in noisy surroundings (checked
  against the TI datasheet, 2026-11-09).

At an estimated 150 mA the Seed sees about 10.7 V (1.0 V across the two resistors, about
0.3 V across the diode). Each 3.3 ohm resistor dissipates about 75 mW, so use 0805 or
larger.

### MIDI in (Ref)

- Jack: tip to optocoupler LED cathode, ring through 220 ohm to LED anode, sleeve to
  ground through 100 nF (not directly, to avoid a ground loop).
- Schottky diode reversed across the LED.
- H11L1 optocoupler powered from 3.3 V with 100 nF; output to D14 with a 270 ohm
  pull-up to 3.3 V.

### CV inputs (Ref)

One MCP6002 section per input, powered from the analog 3.3 V:
- jack tip through 100k to the inverting input;
- -10 V reference through 200k to the inverting input;
- feedback 33k in parallel with 1 nF;
- non-inverting input to ground.

Result: pin voltage = 1.65 V - 0.33 x input. -5 V gives 3.3 V, +5 V gives 0 V, and an
unplugged jack (tip normalled to ground) reads mid-scale. Firmware flips the sign. The
low-pass corner is 4.8 kHz and the input impedance is 100k. Out-of-range voltages just
saturate the op-amp, so no clamp diodes are needed.

This replaces the passive divider, buffer and clamp diodes in the first draft.

### Pots (Ref, without the multiplexer)

10k linear, analog 3.3 V to ground, wiper to the pin. A 100 nF footprint at each wiper
is ours; the reference has none.

### Audio out (Ref topology, our gain)

Per channel, half a TL072 on +-12 V (100 nF on each rail):
- Seed output through 22k to the inverting input;
- feedback resistor Rf in parallel with 22 pF;
- non-inverting input to ground;
- output through a series resistor to the jack tip.

| | Input resistor | Rf | Gain | Series resistor |
|---|---|---|---|---|
| Reference kit | 10k | 100k | 10 | 100 ohm |
| Ours, first build | 22k | 82k | 3.7 | 1k |

With the original Seed's 1 V RMS full scale (2.83 V peak to peak), this gives about
10.5 V peak to peak. The input resistor is 22k rather than 10k because the original
Seed's output is AC-coupled through 2.2 uF (its datasheet's audio schematic): 22k puts
the bass corner at 4.8 Hz, where 10k would give 8.7 Hz. The treble corner is 88 kHz. The reference kit's gain of 10 would clip an original Seed at full
scale, which suggests either the Seed3 puts out less or the kit accepts clipping. I
could not find the Seed3 figure, so Rf is the one value to set after measuring the
board we actually buy.

The stage inverts; firmware multiplies the output by -1.

No analog mono normalling. The first draft said the OUT R jack switch could fold right
into left; with two inverting stages that comes out with the wrong polarity, and fixing
it needs a third op-amp. A menu option sums the channels in firmware instead.

### Display, encoder, button (Ours)

- OLED: 7-pin SPI module, powered from digital 3.3 V. The firmware library's display
  driver takes these pins as settings. 47 ohm series resistors on clock and data,
  100 nF + 10 uF at the connector. Pin order: GND, VCC, clock, data, reset,
  data/command, chip select, as on Pololu's module. Some other modules swap GND and
  VCC, so check the one we buy. It stands on a raised pin header (see
  [Heights](#heights)).
- Encoder and button: switch to ground, internal pull-ups, 10 nF across each contact.
  Encoder with a 20 mm shaft, button 13 mm tall.

## To check at bring-up

1. Seed full-scale output level, then fix Rf.
2. Noise on the audio outputs with the Seed powered from +12 V.
3. Current on both rails.
4. CV input range and offset; store calibration in flash.
5. That a USB cable fits with the power cable connected.
