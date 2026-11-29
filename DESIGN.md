# Wavetable Poly: 12HP Eurorack wavetable polysynth

Status: concept design, a first schematic and a placed board (rev 0.1), 2026-11-09.
The schematic passes KiCad's electrical rule check. All 80 parts are placed on the 12HP
board with their real footprints, every connection is routed, and the board passes
KiCad's design rule check and a scripted audio-layout review. No person has looked the
routing over yet. Numbers marked "estimate" are calculated, not tested.

Update 2026-11-28: five boards were made and one module has been built. It works: display,
knobs, MIDI and both outputs. Its output is quiet, which is not yet fixed. The build is
described in [docs/assembly.md](docs/assembly.md); the rest of this document is as written
before the build.

## 1. Verdict

**12HP is feasible.** A to-scale layout with a display, encoder, back button, nine
knobs and five jacks passes every clearance check
([tools/panel_layout.py](tools/panel_layout.py), drawing in
[docs/panel-12hp.svg](docs/panel-12hp.svg)). The real KiCad footprints of all 80 parts,
placed at those positions on a 58 x 108 mm board, pass KiCad's design rule check
(details in [docs/hardware.md](docs/hardware.md#board)), and the heights work out
against the makers' drawings ([tools/height_check.py](tools/height_check.py)). The
board is routed on four layers and passes the same check. A commercial module already does the same
job in the same width: the Knobula Poly Cinematic (12HP, 8 voices, TRS MIDI in, filter,
envelope, reverb).

What 12HP costs: one row of five jacks only (MIDI, two CV, stereo out), 12 mm knobs,
and one tight spot on the PCB (1.0 mm between the Daisy Seed header pads and the centre
pot column). Going to 14HP buys a second jack row or larger knobs but is not needed.

## 2. Requirements

| Requirement | How it is met |
|---|---|
| Wavetable polysynth | 8 voices (baseline), one oscillator per voice, morphing wavetable |
| 3.5 mm MIDI in | TRS Type A jack, opto-isolated, 31.25 kbaud |
| Wave display | 1.3" 128x64 OLED showing the current morphed cycle |
| All voices share one wave shape | One global table position; voices differ only in pitch, phase, envelope |
| Band-pass filter | Per-voice 2-pole state-variable filter, band-pass default, LP/HP selectable |
| Envelope | Per-voice ADSR driving amplitude, with a bipolar amount to filter cutoff |
| Reverb (nice to have) | Stereo plate reverb on the summed output |
| Manufacturable | One 4-layer PCB plus a PCB front panel; parts from LCSC, Thonk, Mouser |

## 3. Architecture

```
TRS MIDI -> optocoupler -> UART --+
9 pots, 2 CV in -> ADC -----------+-> Daisy Seed (STM32H750, 480 MHz, stereo codec)
encoder, button -> GPIO ----------+     |-> SPI -> OLED
                                        |-> line out L/R -> op-amp gain -> OUT L / OUT R
+-12 V bus -> protection, filtering -> Seed VIN (+12 V), op-amp rails
```

**Brain: Daisy Seed footprint (decided 2026-11-09).** It brings the MCU, 64 MB RAM, flash and
an audio codec on a tested board, so our PCB is only the "easy" analog and UI parts.
Two boards fit the same socket: the original Seed and the Seed3 (sold as pin-compatible).
The Seed2 DFM runs the same software but is a surface-mount module with a different
footprint, so using it means a PCB variant.

**Not chosen, kept as a fallback: custom RP2350 + PCM5102A DAC.** Every part is on LCSC, so JLCPCB can
assemble the whole board, at roughly half the cost. It has less DSP headroom (6 to 8
voices, simpler reverb; estimate) and needs more board design and bring-up work.

The DSP core is written as portable C++ with a thin hardware layer, so the brain can be
swapped without rewriting the synth.

## 4. Panel and mechanics

- Panel 60.6 x 128.5 mm, PCB 58 x 108 mm, one board, parallel to the panel.
- Front of PCB: OLED module, encoder, button, 9 Alpha 9 mm pots, 5 Thonkiconn jacks.
- Rear of PCB: all SMD parts, the Seed on sockets (vertical, straddling the centre pot
  column), power header behind the OLED.
- Depth behind the panel 29 mm to the top of the Seed, from the parts' drawings: 10 mm
  panel to board, 1.6 mm board, 8.5 mm sockets (assumed), 2.5 mm header, 1.6 mm Seed
  board, 5 mm Seed parts. The power cable's plug is not included.
- The OLED stands on a raised pin header, about 5 mm up, so its glass sits about 2 mm
  behind the panel. A standard socket is too tall for it.

Controls:

| Row | Left | Centre | Right |
|---|---|---|---|
| Top | OLED | | SELECT encoder (push), BACK button |
| Knobs 1 | WAVE (table position) | CUTOFF | RESO |
| Knobs 2 | ATTACK | DECAY | SUSTAIN |
| Knobs 3 | RELEASE | ENV AMT (to filter) | REVERB (mix) |
| Jacks | MIDI in | CV 1 (wave), CV 2 (cutoff) | OUT L, OUT R |

Menu (encoder + display): wavetable select, filter mode, key tracking, reverb size and
damping, voice count and unison detune, MIDI channel, CV assignment, stereo or mono
output.

## 5. Hardware blocks

**MIDI in.** Stereo Thonkiconn (PJ366ST). Tip = current sink, ring = current source
(MIDI TRS Type A). 220 ohm series resistor, Schottky reverse-protection diode, H11L1S
optocoupler (works at 3.3 V, logic output), 270 ohm pull-up to 3.3 V, into Seed USART1 RX
(pin D14).

**Display.** 1.3" SH1106 OLED on SPI1 (D8 clock, D10 data, D7 chip select, D9 used as
data/command, D11 for reset). SPI rather than I2C so full-frame redraws stay fast.

**Pots and CV.** Nine 10k linear pots between the Seed's 3.3 V analog rail and ground,
wiper to ADC with 100 nF. The Seed exposes 12 ADC pins: 9 pots + 2 CV = 11. CV inputs
accept +-5 V using the maker's reference circuit: an inverting MCP6002 stage (100k in,
33k feedback) offset by a -10 V reference through 200k, so -5 V to +5 V maps to 3.3 V
to 0 V. Firmware flips the sign. No clamp diodes are needed.

**Audio out.** Seed line outputs are 1 Vrms full scale with 100 ohm output impedance.
One dual op-amp (TL072 or OPA1678) on +-12 V, inverting, gain about 3.7 (22k in, 82k
feedback), gives roughly 10 V peak-to-peak, then 1k series resistors to the jacks. The
feedback resistor is set for good after measuring the Seed's real output level. There is
no analog mono normalling: a menu option sums left and right in firmware. (The first
draft said the OUT R jack switch could do this; it would need a third op-amp stage.)

**Power.** Copied from the maker's reference design: 2x5 Eurorack header, then per rail
a ferrite, a series Schottky diode and 100 nF + 10 uF + 100 uF. +12 V feeds Seed VIN
through two 3.3 ohm / 100 uF filter stages (the original Seed accepts 4 to 17 V and
regulates its digital 3.3 V with a switching regulator). Draw: about 100 to 180 mA on
+12 V, 10 to 15 mA on -12 V (estimate).

## 6. Sound engine

48 kHz, 48-sample blocks.

1. **MIDI and voices.** Note on/off, velocity, pitch bend, sustain pedal, mod wheel
   (mapped to table position). 8 voices; when full, steal the quietest released voice,
   else the oldest.
2. **Oscillator.** Tables of up to 64 frames x 2048 samples. Each frame is stored at
   several band-limited levels (one per octave) so high notes do not alias. The WAVE
   knob, CV 1 and the mod wheel set one global position; the oscillator crossfades the
   two nearest frames. Every voice reads the same position, so all voices have the same
   shape.
3. **Filter.** Per voice, zero-delay-feedback state-variable filter. Band-pass output by
   default. Cutoff = knob + CV 2 + envelope x ENV AMT + key tracking.
4. **Envelope.** Per-voice ADSR, exponential segments, scaled by velocity.
5. **Mix and reverb.** Voices sum to stereo (slight per-voice pan spread), soft clip,
   then a plate reverb written for this project (the DaisySP reverb is LGPL, which
   complicates closed or mixed licensing).

CPU load on the Seed for 8 voices plus reverb was estimated at about 16% from operation
counts. Measured on a Seed3 on 2026-11-19 with `wtp_demo`: about 28 to 34% on average,
worst 39% in the first ten seconds. Eight voices fit with room to spare; 16 voices or
unison would need the worst case measured first, since doubling the voices could pass 70%.

**Display.** Main screen draws the current morphed cycle, redrawn as WAVE moves. Turning
any knob briefly overlays its name and value. A dot per active voice shows polyphony.

## 7. Risks and open questions

| Item | Why it matters | Plan |
|---|---|---|
| Seed3 out of stock at the maker (2026-11-09), Seed2 DFM in stock (82 units) | Availability of the one non-commodity part | Socket takes original Seed or Seed3; Seed2 DFM variant or RP2350 as fallback |
| Original Seed is guaranteed in production only until January 2027 (its datasheet) | The board we can buy today may not be the one we can buy for a later run | Design for the shared socket; treat Seed3 as the long-term part |
| Seed3 dimensions and output level not confirmed from a datasheet | Layout and output gain assume it matches the original Seed | Measure the board we buy before fixing the output gain resistor; check the footprint in the dev kit KiCad files |
| 0.57 mm of copper clearance between the Seed's socket pads and the centre pots' mounting lugs (measured in KiCad on the real footprints) | Passes KiCad's rule check, but it is the tightest spot on the board and awkward to hand-solder | Solder the sockets before the pots; SMD sockets on the rear remain the fallback |
| +12 V into Seed VIN | Bus noise into the codec | Settled on paper: the maker's Seed3 reference design does this through two filter stages, which we copy. Confirm by measuring noise |
| Jack pins show only 0.4 to 0.9 mm through the board | The pots hold the panel 10 mm up, 1 mm above the jacks, so the jacks are lifted to meet it | Solder the jacks with the panel fitted; check on the first build |
| Some heights are assumed, not from drawings: Seed sockets, header spacers, power-header pins, the stereo jack | They feed the height check | Measure the parts we buy and re-run tools/height_check.py |
| Pot lug slots were first drawn a quarter turn out, from a misreading of Alpha's drawing | The pots would not have seated | Fixed 2026-11-14 from a measured pot; a pot fits a 1:1 paper print (2026-11-17). Not yet tried in a board |
| The board was routed by scripts and an autorouter | It passes KiCad's rule check and a scripted review of decoupling, input-node length, clock lines near sensitive tracks, supply drops and plane integrity, but the limits are rules of thumb and no person has looked it over | Open it in KiCad before ordering; measure noise on the first build |
| Display size, lit-area position and pin order follow Pololu's drawing for its module | Another seller's module may put the picture elsewhere behind the window | Buy that module, or measure the one we buy and adjust the window |
| MIDI jack (PJ366ST) footprint is the mono Thonkiconn pattern with the switch pad used as ring | The seller confirms the hole pattern is the same, but not which pad is ring and which is sleeve. If they are swapped, MIDI in does not work | Test a part with a continuity meter before ordering boards |
| CPU estimate unmeasured | Voice count | Benchmark the DSP core on a bare Seed first |

## 8. Roadmap

1. DSP core in portable C++ with a desktop harness: MIDI file in, WAV out, display
   frames to PNG, unit tests, benchmark.
   First version written, tests pass, and the demo was listened to and liked on
   2026-11-10: [firmware/README.md](firmware/README.md).
2. Run it on a bare Daisy Seed on a breadboard with a MIDI input circuit and OLED.
   Prepared on 2026-11-10, not run: three Seed programs compile and link (the module's
   firmware, a self-playing demo for a bare Seed, and a breadboard version), with the
   Arm compiler and libDaisy v9.0.0. No Seed has been flashed, and the processor load is
   still unmeasured.
3. Schematic and PCB in KiCad, reusing the open-hardware Seed3 dev kit power and output
   stages where they fit. Panel as a second PCB.
4. Order 5 boards with SMD assembly; hand-solder pots, jacks, OLED, sockets.
5. Bring-up, calibration, noise and current measurements; revise.

Roadmap step 3 is done on paper: the schematic is rule-checked, and the board is placed,
routed and passes KiCad's design rule check and the audio-layout review. Still to do
before ordering: a look at the routing in KiCad and the checks in the risk table above.
The front panel is a second KiCad board with its lettering
([docs/panel-kicad.svg](docs/panel-kicad.svg)), and the fabrication files for both
boards are in `fab/` ([fab/README.md](fab/README.md)), with a supplier part number on
every line of the assembly parts list. Pictures for showing:
[docs/renders/](docs/renders/). Board drawings: [docs/board-front.svg](docs/board-front.svg),
[docs/board-rear.svg](docs/board-rear.svg).

Schematic: [docs/schematic-kicad.pdf](docs/schematic-kicad.pdf), plotted by KiCad from
the project in `hw/kicad/`, which is generated from [hw/netlist.py](hw/netlist.py). Pin map and circuit values: [docs/hardware.md](docs/hardware.md). Parts and
manufacturing: [docs/bom.md](docs/bom.md).
