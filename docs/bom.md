# Parts and manufacturing

Prices and stock were read from the sellers' own pages on 2026-11-10, for a buyer in the
United States. They exclude sales tax and the US shops' shipping, which none of the
shops shows before checkout. Since then the boards (five, with the rear parts fitted) and
the panels were ordered from JLCPCB on 2026-11-18; the figures below are still the ones
read on 2026-11-10.

## What to buy, and where (per module)

| Part | Qty | Buy | Seller | Each | Per module |
|---|---|---|---|---|---|
| DSP board | 1 | Daisy Seed3, 65MB (SKU SEED-3) | [daisy.audio](https://daisy.audio/products/seed3), the maker | $34.99 | $34.99 |
| Display | 1 | Item 3761: 1.3" OLED, 128x64, SH1106, SPI, black board | [Pololu](https://www.pololu.com/product/3761) | $19.95 (5 or more: $18.35) | $19.95 |
| Pots | 9 | A-5589, Alpha RD901F-40-15F-B10K: 9 mm, 10k linear, 15 mm D-shaft | [Tayda](https://www.taydaelectronics.com/10k-ohm-linear-taper-potentiometer-d-shaft-pcb-9mm.html) | $1.21 | $10.89 |
| Mono jacks | 4 | A-7896, WQP518MA (the same part as PJ398SM) | [Tayda](https://www.taydaelectronics.com/hardware-tools/3-5mm-plugs-jacks/wqp-wqp518ma-3-5mm-mono-phone-jack-without-nut.html) | $0.39 | $1.56 |
| Stereo jack (MIDI) | 1 | A-7897, WQP419GR (sold elsewhere as PJ366ST) | [Tayda](https://www.taydaelectronics.com/hardware-tools/3-5mm-plugs-jacks/wqp-wqp419gr-3-5mm-stereo-phone-jack-without-nut.html) | $0.42 | $0.42 |
| Jack nuts | 5 | A-7900, knurled (the jacks come without) | Tayda | $0.04 | $0.20 |
| Knobs | 10 | A-8463, Davies 1900H clone, black, D-shaft, 12.7 mm | [Tayda](https://www.taydaelectronics.com/knob-davies-1900h-clone-black-d-shaft.html) | $0.32 | $3.20 |
| Button | 1 | A-5156, tact switch 6x6 mm, 13 mm | [Tayda](https://www.taydaelectronics.com/tact-switch-6-6mm-13mm-through-hole-spst-no.html) | $0.07 | $0.07 |
| Sockets for the Seed | 2 | A-1310, 1x20 female header | [Tayda](https://www.taydaelectronics.com/20-pin-2-54-mm-single-row-female-pin-header.html) | $0.14 | $0.28 |
| Display header | 1 | A-197, 1x40 pin strip: cut 7 pins, and use a spare piece of its plastic as the second spacer | [Tayda](https://www.taydaelectronics.com/40-pin-2-54-mm-single-row-pin-header-strip.html) | $0.15 | $0.15 |
| Power header | 1 | A-2939, 2x5 box header | [Tayda](https://www.taydaelectronics.com/10-pin-box-header-connector-2-54mm.html) | $0.14 | $0.14 |
| Panel screws | 4 | A-1250, M3 x 6 mm | Tayda | $0.02 | $0.08 |
| Encoder | 1 | Alps EC11E15244G1 (Mouser 688-EC11E15244G1) | [Mouser](https://www.mouser.com/c/?q=EC11E15244G1) | $5.02 | $5.02 |
| Power cable | 1 | 10-to-16-pin, 20 cm (PWRCBL1016EURO20) | [Synthcube](https://synthcube.com/power-cable-and-headers-for-eurorack-format/) | $1.22 | $1.22 |
| **Hand-fitted parts** | | | | | **$78.17** |
| Main board and panel, with the 60 rear parts fitted | 1 of 5 | see the next section | JLCPCB | | $30.58 |

One Tayda order covers everything from the pots to the screws: $16.99 per module.

Other sellers that had the part in stock, if one of these runs out:

- Pots: Amplified Parts R-VAV-B10K-D, $1.95, listed as vertical with nut and washer;
  Mouser 311-1940F-15F-B10K, $4.41; Thonk (UK), £1.69.
- Jacks: Amplified Parts W-QP-518MA $0.50 and W-QP-419GR $0.55, nut W-QP-NUT-K $0.19;
  Thonk (UK) £0.38 and £0.49.
- Knobs: Love My Switches Davies 1900 clone for 6 mm D-shaft, $0.90; Amplified Parts
  Rogan 1P, $1.65.
- Encoder: Newark 75T6680, $5.40 with duties included; LCSC C370970, $2.42, ships from China.
- Power cable: Modular Addict, 15 cm, $2.00.
- The original Daisy Seed is no longer sold by the maker, and no shop that ships to the
  US had it in stock. The Seed3 is stated by the maker to have the same pinout and
  footprint.

Not confirmed from the listings:

- Tayda's pot listing never uses the word "vertical" (the photo shows a vertical pot) and
  does not say a nut is included.
- No header listing states the 8.5 mm socket height the height check assumes.
- The Seed3 page does not say in words that its pin headers come soldered; the photo and
  the datasheet drawing show them fitted.
- Pololu's display comes without a pin header (hence the strip above).
- Mouser notes that a 30% tariff "may be applied" to the encoder.

## The JLCPCB order (5 sets)

JLCPCB makes at least 5 bare boards per order and will fit parts on 2 or more of them.

| | |
|---|---|
| Main board: 5 pieces, 4 layers, 58 x 108 mm, 1.6 mm, green, lead-free finish | $34.10 |
| Front panel: 5 pieces, 2 layers, 60.6 x 128.5 mm, black | $7.80 |
| Assembly set-up and stencil ("Economic" service) | $9.71 |
| Fee for the 8 part types outside the basic range, $3.07 each | $24.56 |
| The 60 parts per board, for 5 boards, with JLCPCB's spares and minimums | $16.30 |
| Soldering, 137 joints per board at $0.0016 | $1.10 |
| **Goods** | **$93.57** |
| US import duty, collected by JLCPCB at 35% | $32.75 |
| Shipping, UPS with duty paid (calculator's estimate for a parcel under 0.3 kg) | $26.60 |
| **Total, before sales tax** | **$152.91** |

Fitting parts on only 2 of the 5 main boards would come to $142.40, so there is little
to save that way.

Sources: board prices and shipping from JLCPCB's quote calculator; fees from its
[assembly price page](https://jlcpcb.com/help/article/pcb-assembly-price) (updated
2026-10-22); part prices from each part's page; duty from its
[US tariff FAQ](https://jlcpcb.com/help/article/us-tariff-policy-faq) (updated 2026-10-29).

Open points on this order:

- R1 and R2 (3.3 ohm) were changed on 2026-11-10: the part first chosen, C16257, had 18
  in stock and an order needs 20. They are now Vishay CRCW08053R30FKEAHP, C313912: same
  value and size, 6,451 in stock, rated 500 mW instead of 125 mW, $0.09 instead of
  $0.005. The parts line above assumes JLCPCB charges the same 20 pieces for it.
- The "Economic" service takes a 4-layer board only with green solder mask, so the main
  board has to be green. The panel can be black.
- The assembly price could not be read from the calculator itself, which wants the
  Gerber files uploaded first; it is added up here from the published fees. Whether the
  35% is charged on the parts as well as on boards and assembly is not confirmed; it is
  assumed here.
- JLCPCB also collects state sales tax at checkout in most states.
- A parcel with both boards is heavier than the one the shipping estimate was read for.
- A 4-layer board no longer than 100 mm falls under a special offer ($8.00 instead of
  $28.90 for five). Ours is 108 mm.

## Cost per module

| | Build 1 | Build 5 |
|---|---|---|
| JLCPCB order (5 sets either way) | $152.91 | $152.91 |
| Hand-fitted parts | $78.17 | $382.85 (display at the 5-piece price) |
| **Total** | **$231.08** | **$535.76** |
| **Per working module** | **$231** | **$107** |

Add sales tax and shipping from the five US sellers. The DSP board and the display are
about half of the per-module cost at 5 units. A generic 1.3" SH1106 SPI module costs a
fraction of the Pololu one, but the footprint and panel cut-out follow Pololu's drawing,
so any other module has to be measured first.

## What the fab does, and what we do

**Fab (JLCPCB or PCBWay, standard service):**
- Main PCB, 4 layers (signal, ground, ground, signal), one-sided SMD assembly on the
  rear: op-amps, optocoupler, diodes, passives, optionally SMD sockets and power header.
- Front panel as a second PCB order: no copper, unplated holes, black solder mask,
  white silkscreen lettering on the front.

**By hand (about 135 joints per unit; step by step in [assembly.md](assembly.md)):**
- Pots, jacks, encoder, button and OLED on the front. They are soldered with the panel
  fitted so everything lines up with the holes. This matters for the jacks: they are
  1 mm shorter than the pots and must be lifted to the panel before soldering
  (see "Heights" in [hardware.md](hardware.md#heights)).
- Seed sockets first, before the pots: their pins sit close to the centre pots.
- Plug in the Seed, flash firmware over USB.

A fully hands-off build is possible later: JLCPCB does through-hole assembly, but the
Thonkiconn and Alpha parts would need to be consigned or swapped for LCSC equivalents,
and the Seed would still be plugged in by hand.

## Files a fab needs

1. Gerbers and drill files for the main PCB and the panel (from KiCad).
2. BOM (CSV) with supplier part numbers for the assembled parts.
3. Pick-and-place file (CSV) for the rear side.

All three are generated in `fab/` by `hw/kicad_fab.py`, for both boards: see
[../fab/README.md](../fab/README.md). The assembly parts list carries a JLCPCB/LCSC
part number on every line (`hw/suppliers.py`).

## Availability notes (2026-11-10)

- Daisy Seed3, 65MB: in stock at the maker (432 pieces when read), $34.99 since
  2026-11-01. The 1MB version is sold out.
- Original Daisy Seed: gone from the maker's store; out of stock at every US seller
  checked.
- Pololu 3761: 26 in stock, more "on site". Item 3760 is the same display on a blue
  board and is discontinued.
- JLCPCB assembly parts: every line had at least 1,000 in stock (the fewest: the 100 uF
  capacitor C82003, 1,009).
- Everything else is commodity and multi-sourced.
