# Wavetable Poly

A 12HP Eurorack wavetable polysynth: eight voices that share one wave shape, a band-pass
filter and envelope, a reverb, a small display that draws the wave, and MIDI in on a
3.5 mm jack. The brain is an Electrosmith Daisy Seed3 on sockets.

<img src="docs/renders/front-angle.png" width="330" alt="The module, drawn from the design files">

**Status (2026-11-28):** board rev 0.1. Five boards were made and one module has been
built. It works: display, knobs, MIDI and both outputs. Its output is quiet, which is not
yet fixed in the firmware. Most of the design has been checked by scripts and on that one
build only; each document says what was and was not tested.

| Where | What |
|---|---|
| [DESIGN.md](DESIGN.md) | The concept, the feasibility of 12HP, the choices made and why |
| [docs/hardware.md](docs/hardware.md) | The circuit, block by block, and the Seed pin map |
| [docs/bom.md](docs/bom.md) | Parts list |
| [docs/assembly.md](docs/assembly.md) | How to build one from a factory-assembled board |
| [docs/prompts.md](docs/prompts.md) | Every prompt the owner typed to Claude while the module was designed and built |
| [hw/](hw/) | The hardware as code: `netlist.py` generates the KiCad schematic, board and checks |
| [fab/](fab/) | Files for the board maker (Gerbers, parts list, placement), with ordering notes |
| [firmware/](firmware/README.md) | The sound engine, a desktop test harness, and the programs for the Seed |
| [tools/](tools/) | Layout, clearance and Gerber checks |

The firmware uses Electrosmith's libDaisy (MIT licence) as a git submodule:

```bash
git clone --recursive <this repository>
```

## Licence

MIT, for everything in this repository: the hardware design files, the firmware and the
documents. See [LICENSE](LICENSE). libDaisy, linked as a submodule, is Electrosmith's and
carries its own MIT licence.
