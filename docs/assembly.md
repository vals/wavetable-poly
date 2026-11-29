# Assembly guide (board rev 0.1)

How to turn one main board from the board maker, one front panel and a bag of parts into
a working module. The board maker has already fitted the 60 small parts on the rear; you
fit 19 parts by hand, about 135 solder joints, all of them large through-hole pins.

**One module has been built with this guide** (2026-11-27 and 28, by the project's owner).
It powers up, shows the waveform, answers to every knob and to MIDI, and plays from both
outputs. The part positions, pin orders and which way round things go are also checked
against the board file by `hw/kicad_assembly.py`. Advice that the one build did not put to
the test still says "not tried".

Two things that build found:

- Its output is quiet: the output module after it had to be at full gain, and softly
  played keys are much quieter still. The level has not been measured properly, and the
  firmware has not been changed for it.
- On that board R2 is a wire link. The resistor burned during step 3 because of how the
  meter was connected; the note under step 3 says how to avoid it.

<img src="renders/front-angle.png" width="330" alt="The finished module, drawn from the design files">

## Before the first build

The first board is also the test of the design. Four checks from
[../fab/README.md](../fab/README.md) ("Before ordering") are done with parts in your
hand, and should be done before any soldering:

- [x] The MIDI jack's ring and sleeve pins are where the board expects them.
      (Measured on a Tayda part, 2026-11-14: sleeve at one end, ring in the middle, tip
      at the other end, as on the board. The pin spacing was not measured.)
- [x] A pot snaps into its holes on the board. (The lug holes were redrawn on
      2026-11-14 from a measured pot. On 2026-11-17 a pot fitted a 1:1 paper print of
      [board-front.svg](board-front.svg); not yet tried in a real board.)
- [x] The display is the module the board was drawn for: 35.4 x 33.5 mm, pins in the
      order GND, VCC, clock, data, reset, data/command, chip select. (Measured
      2026-11-17: 35.43 x 33.54 mm, labels GND VCC CLK MOS RES DC CS. The picture seems
      to start 0.9 mm higher than drawn; the panel window was made taller to suit.)
- [x] The encoder's bushing and the button's plunger pass through the panel's holes.
      (Measured 2026-11-17: 6.96 mm for a 7.5 mm hole, 3.19 mm for a 4.5 mm hole.)

## What you need

Parts for one module (where to buy them: [bom.md](bom.md)):

| Part | Qty | Note |
|---|---|---|
| Main board, small parts fitted | 1 | |
| Front panel | 1 | |
| Box header, 2x5 | 1 | power |
| Socket strip, 1x20 | 2 | for the Seed |
| Display module, 1.3" | 1 | |
| Pin strip, 1x40 | 1 | 7 pins and a spare piece of its plastic are used |
| Button, 6x6 mm, 13 mm tall | 1 | |
| Encoder with 20 mm shaft | 1 | |
| Pot, 10k linear | 9 | with washer and nut each |
| Mono jack | 4 | with nut each |
| Stereo jack (green) | 1 | with nut; this is the MIDI jack |
| Knob | 10 | |
| Daisy Seed3 | 1 | plugs in, not soldered |
| Eurorack power cable, 10-to-16-pin | 1 | |

Tools: a soldering iron with a fine tip, solder, flush cutters, small pliers, a
multimeter, masking tape, a Eurorack power supply, and a USB cable for the Seed.

If you have not soldered before: practise on a spare piece of pin strip in one of the
spare boards first. Hold the tip against the pad and the pin together for a second or
two, feed the solder to the joint and not to the iron, and stop when the solder has
flowed into a small shiny cone around the pin. Lead-free solder wants about 350 °C.

## The two sides

"Front" is the side that faces the panel. "Rear" is the side with the small
factory-fitted parts. The rear picture is mirrored, as the board looks when you turn it
over sideways. The numbers in the blue circles are the steps below.

| Front | Rear |
|---|---|
| ![Front of the board: where each part goes](assembly-front.svg) | ![Rear of the board, mirrored](assembly-rear.svg) |

Two parts go on the rear (the power header and the Seed's sockets); everything else
goes on the front. A part is always soldered on the side opposite to the one it sits on.

Each step below has its own drawing. In those, the blue parts are the ones you fit in
that step, dashed outlines on the board show where they land, and already-fitted parts
are white. Drawings of the rear are mirrored in the same way as the picture above.

## Before you solder

- [ ] Check the parts against the list.
- [ ] Look over the rear of the board for anything missing, crooked or bridged with solder.
- [ ] With the meter on resistance, measure at the power header's ten holes: between the
      pair marked "-12V" and the middle six, then between the pair at the other end and
      the middle six. The reading climbs as the capacitors charge. A reading that stays
      near zero is a short: stop.
- [ ] Put one pot, one jack, the encoder and the button into the bare board, lay the
      panel over them, and see that everything passes through its hole. Take them out again.
- [ ] If your pots have a small metal tab standing up beside the threaded bushing, snip
      it off flush. The panel has no hole for it.

## Step 1: power header (rear)

The header's joints end up underneath the display, so it goes in first.

![Step 1: the power header is lowered onto the rear of the board, notch towards the top edge](assembly-step1.svg)

- [ ] Put the box header into its ten holes **on the rear**. Its notch faces the top
      edge of the board, the end away from the jacks, and matches the outline printed on
      the board.
- [ ] Tape it down so it sits flat, turn the board over, and solder one pin on the front.
- [ ] Check that it is flat and the right way round. Then solder the other nine.
- [ ] If more than about 1.5 mm of pin stands up on the front, trim it: the display sits
      2 to 3 mm above these pins.

## Step 2: Seed sockets (rear)

Their joints run right beside the centre pots on the front, so they go in before the pots.

![Step 2: the two socket strips, held straight by the Seed, are lowered onto the rear](assembly-step2.svg)

- [ ] Push the two socket strips onto the Seed's two rows of pins. The Seed keeps them
      straight and the right distance apart.
- [ ] Lower the sockets into the two rows of holes **on the rear**, turn the board over,
      and solder one pin at each end of each socket on the front.
- [ ] Check that both sockets sit flat on the board. Then solder the other 36 pins.
- [ ] Pull the Seed out again, rocking it gently end to end. It stays out until step 6.

## Step 3: power test without the Seed

This finds a power fault before the Seed and the display are at risk. It covers the
+12 V path only.

![Step 3: power cable with its red stripe at the -12V end; black probe at the bottom of the left-hand socket, red probe near the top of the right-hand one](assembly-step3.svg)

- [ ] Plug the power cable into the header, **red stripe at the end marked "-12V"**, and
      switch the supply on.
- [ ] Meter on DC volts, **red lead in the meter's socket marked V** (not the one marked
      10A or mA: there the meter is a dead short between its probes). Check it on a
      battery first: an AA cell reads about 1.5 V. Seen from the rear, put the **black probe in the bottom hole of
      the left-hand socket** (ground, the Seed's pin 20) and leave it there. A clip lead
      or a bit of wire pushed into the hole frees a hand.
- [ ] Red probe in the **second hole from the top of the right-hand socket** (the Seed's
      supply, pin 39): expect about +11.5 to +12 V. The hole above it is ground: keep the
      probe tip inside the one hole.
- [ ] Touch the red probe to each of the other socket holes. Each should read within
      about a volt of zero. If any of them shows several volts, switch off and do not fit
      the Seed.

Keep the two probes out of neighbouring holes; an earlier version of this step had them in
the top two holes of the right-hand socket. On the first build (2026-11-27) R2, one of the
two 3.3 ohm resistors below the power header, burned twice during this step. The cause was
the meter's red lead in its 10A socket, which makes the meter a short between the Seed's
supply and ground whatever the dial says.
- [ ] Switch off and unplug the cable.

## Step 4: display (front)

The display must not go on an ordinary socket: that would hold it too high for the
panel. It stands on a pin strip with two plastic spacers, 5 mm above the board.

![Step 4: the display is lowered onto the seven holes at the top of the front](assembly-step4.svg)

![Step 4, side view: two plastic spacers hold the display 5 mm above the board](assembly-step4-detail.svg)

- [ ] Read the labels printed beside the display's seven pins. Seen from the front, left
      to right, the board expects: GND, VCC (3.3 V), clock, data, reset, data/command,
      chip select. Some displays that look the same swap GND and VCC: do not fit one.
- [ ] Cut a 7-pin piece from the pin strip. From a spare piece, pull the pins out with
      pliers and keep the plastic. Slide that plastic over the long ends of the 7-pin
      piece, so that two plastic spacers are stacked.
- [ ] Put the short ends into the seven holes at the top of the board, from the front.
      Lower the display onto the long ends, glass facing you, until it rests on the spacer.
- [ ] Prop the display's lower edge so that it lies parallel to the board. Solder one pin
      on the display, check that it is seated and level, then solder the other six. Keep
      the iron away from the glass.
- [ ] Turn the board over, resting its edges on two books so that no weight is on the
      display, and solder the seven pins on the rear.
- [ ] Leave the protective film on the glass.

Not tried: whether the display's free lower edge needs a support behind it in use.

## Step 5: button, encoder, pots and jacks, with the panel on (front)

These are soldered with the panel fitted, so that they line up with its holes. This
matters most for the jacks: they are 1 mm shorter than the pots and have to be held up
against the panel while they are soldered.

| Button, encoder, pots | Jacks |
|---|---|
| ![Step 5: button, encoder and nine pots are lowered onto the front](assembly-step5a.svg) | ![Step 5: the five jacks; the green stereo jack goes at MIDI](assembly-step5b.svg) |

- [ ] Fit, without soldering: the button (either way round), the encoder, the nine pots
      and the five jacks. The pots and the encoder snap in: press until each pot rests
      on its two metal tabs and the encoder's body sits flat on the board. The green stereo jack goes at MIDI, far left seen from the
      front; the four mono jacks go in the other positions.

![Step 5: the panel is lowered over the parts, then a nut goes on every pot and jack](assembly-step5c.svg)

- [ ] Lower the panel over them. Put a washer and nut on every pot and a nut on every
      jack, finger-tight. Tightening a jack's nut lifts the jack off the board until its
      body touches the back of the panel. That is intended.
- [ ] Check: the panel is parallel to the board, 10 mm above it all round; the encoder's
      shaft and the button are in the middle of their holes; the display's picture area
      is inside its window (it may sit up to 1 mm above or below centre).

![Step 5: the module turned over; solder at the orange dots](assembly-step5d.svg)

- [ ] Turn the module over so it rests on the pot shafts. Solder **one pin of each part**.
- [ ] Turn it back and check again. A part that sits crooked can still be moved by
      reheating its one joint.
- [ ] Solder the rest: three pins and two lugs on each pot, five pins and two lugs on
      the encoder, four pins on the button, three on each jack. The lugs are large and
      need more heat and more solder than the pins.
- [ ] Tighten the nuts gently with pliers.

Two things to expect here, both not tried:

- **Jack pins barely reach through the board**, by less than 1 mm. Feed solder into the
  hole until it forms a small cone; no pin tip will stand out of it.
- **The centre pots (CUTOFF, DECAY, ENV AMT) are soldered between the two sockets.**
  Their outer lugs are about half a millimetre from the sockets' plastic. Lean the
  iron towards the middle of the gap, away from the socket.

## Step 6: knobs, Seed, firmware

| Knobs | Seed |
|---|---|
| ![Step 6: a knob on each pot and on the encoder](assembly-step6a.svg) | ![Step 6: the Seed plugs into its sockets, USB socket towards the top edge](assembly-step6b.svg) |

- [ ] Push a knob onto each pot and onto the encoder.
- [ ] Put the firmware on the Seed while it is on its own, connected only by USB. The
      commands are in [../firmware/README.md](../firmware/README.md) under "Flashing";
      the first build instead used the Seed maker's web page (flash.daisy.audio, in
      Chrome) with the file `build/seed-module/wtp_module.bin`, which worked.
      The program for the finished module is `wtp_module`.
- [ ] Unplug the USB cable. Plug the Seed into its sockets on the rear, **USB socket
      towards the top of the module**, the end away from the jacks. Check that all 40
      pins are in and that no row is shifted along by one hole. Plugged in the other way
      round, the Seed gets its supply on the wrong pins.
- [ ] Peel the film off the display.

## Step 7: first power-up

- [ ] Plug in the power cable, red stripe at the end marked "-12V", and switch on.
- [ ] The display should show "WAVETABLE POLY / BUILDING TABLES", then a waveform.
- [ ] Turn each knob: the display shows its name and value. Turning SELECT steps through
      the four wavetables.
- [ ] Connect a MIDI source to the MIDI jack (a 3.5 mm TRS cable, "Type A" wiring) and
      OUT L and OUT R to a mixer. Play a note.

If nothing happens, switch off first. Then check, in this order: the red stripe, the
Seed's direction and that no pin missed its hole, the supply voltage from step 3, and
the solder joints of the Seed's sockets.

What to measure once it runs is listed in [hardware.md](hardware.md) under "To check at
bring-up": output level, noise, the current on both rails, the CV inputs, and whether a
USB cable still fits with the power cable connected.

## Where this guide comes from

All the drawings and the facts below are produced and checked by
`python3 hw/kicad_assembly.py`, which reads the routed board (the step drawings are
composed in `hw/assembly_views.py`):

- which 19 parts are fitted by hand, and that only the power header and the Seed's
  sockets are on the rear;
- the power header's pin order, its notch, and that its joints lie under the display;
- the Seed's direction, and which socket holes are ground and supply;
- the display's pin order;
- that the centre pots' joints lie between the sockets.

The heights behind steps 4 and 5 are checked against the makers' drawings by
`python3 tools/height_check.py`.
