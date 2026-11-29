# Wavetable Poly firmware: sound engine, desktop harness, Daisy Seed programs

Roadmap steps 1 and 2 of [../DESIGN.md](../DESIGN.md), as far as they go without hardware.

- **Stage 1 (2026-11-09):** the sound engine as portable C++, run on a desktop computer.
- **Stage 2 (2026-11-10):** the same engine compiled and linked for the Daisy Seed, with
  the hardware layer around it. `wtp_demo` has run on a Daisy Seed3 (2026-11-19, see
  Flashing below). `wtp_module` runs in the one module built so far (2026-11-28): display,
  knobs, MIDI and both outputs work, and it is quiet (see below). `wtp_breadboard` builds;
  that is all that is known about it.

The desktop demo, [demo/out/demo.wav](demo/out/demo.wav), has been listened to once, by
the project's owner (2026-11-10: "sounds great"). What was and was not checked is listed
[below](#verified).

## Build, test, run on the desktop

Needs a C++ compiler and `make`, nothing else. Built here with Apple clang 21.0.0 and
GNU Make 3.81 (CMake is not installed on this Mac, so there is a plain `Makefile`).

```bash
cd firmware
make                 # build the desktop programs into build/
make test            # 110 unit tests
make demo            # writes demo/demo.mid, then demo/out/demo.wav and seven PNG frames
make bench           # time per 48-sample block on this computer
make sanitize        # the unit tests again under the address and undefined-behaviour sanitizers
make seed-demo-wav   # what the bare-Seed demo plays, as demo/out/seed-demo.wav (32 s)
```

Play another MIDI file:

```bash
build/wtp_render --midi song.mid --wav out.wav --knob cutoff=0.7 --knob reverb=0.4 \
    --set table=SWEEP --cv1 2.5 --frame-every 1 --frames-dir frames
```

`build/wtp_render --help` lists the options. Knob and CV moves over time, menu settings
and display captures go in a script file (`--script`); the format is at the top of
[harness/control_script.h](harness/control_script.h) and [demo/demo.script](demo/demo.script)
is an example.

One thing about this Mac: its default SDK lookup finds a Command Line Tools SDK (macOS 27)
that Xcode's linker cannot read. The Makefile asks `xcrun` for the SDK that belongs to
the active toolchain instead. Nothing was installed or reconfigured for the desktop build.

## Build for the Daisy Seed

Two things are needed besides `make`, both already on this Mac (downloaded 2026-11-10
with the owner's agreement, by the session that coordinates the project):

- **Arm GNU Toolchain 13.3.Rel1**, unpacked at `~/toolchains/arm-gnu-toolchain-13.3.rel1`.
  It is not on `PATH`. The Makefile looks for it there; anywhere else, pass
  `GCC_PATH=/path/to/its/bin`.
- **libDaisy v9.0.0** (commit 0808720) in `third_party/libDaisy`, as a git submodule. After
  cloning this repository, fetch it with `git submodule update --init --recursive` and
  build it once:
  `make -C third_party/libDaisy GCC_PATH=$HOME/toolchains/arm-gnu-toolchain-13.3.rel1/bin`.

```bash
make seed              # the module          -> build/seed-module/wtp_module.bin
make seed-demo         # a bare Seed         -> build/seed-demo/wtp_demo.bin
make seed-breadboard   # module, no pots/CVs -> build/seed-breadboard/wtp_breadboard.bin
```

| Program | For | What it does |
|---|---|---|
| `wtp_module` | The finished board | Everything: nine pots, two CVs, MIDI in, encoder, BACK button, display |
| `wtp_demo` | A Seed with nothing attached | Plays by itself through the Seed's own audio pins: 18 left, 19 right, 20 ground, line level. Uses no other pin on the Seed's edge. Blinks the Seed's LED once a second and prints the processor load over USB |
| `wtp_breadboard` | A Seed with only the MIDI input circuit and the display wired (roadmap step 2) | The module's program with the pots and CVs left unread, since those eleven pins would float: knobs fixed at the demo's values, CVs at 0 V. **Not asked for; added because roadmap step 2 needs it.** It is one `#ifdef` in `seed/module_main.cpp` and one block in `seed/Makefile` |

Plain `make`, `make test` and `make demo` do not build these and do not need the Arm
compiler.

### Flashing: done on a Seed3 (2026-11-19 and 2026-11-28)

`wtp_demo` was flashed to a Daisy Seed3 over USB-C with `dfu-util` 0.11 (Homebrew) and runs.
`wtp_module` was flashed on 2026-11-28 with the maker's web page (below) and runs in the
finished module. Its output is quiet: the output module after it had to be at full gain,
and softly played keys are much quieter, because key velocity scales the level directly.
One reading was taken at the output jack, 0.05 V AC for a softly played note; nothing else
about the audio has been measured. `wtp_breadboard` has not been flashed.

- Before flashing, the first 128 kB of the Seed's internal flash were read out to
  `factory/seed3-internal-flash-as-shipped.bin` (112 kB of it not blank; the file is the
  maker's program and is kept out of the git repository), in case the factory
  program is wanted back: `dfu-util -a 0 -s 0x08000000:leave -D` that file restores it.
- `dfu-util` ends with `Error during download get_status` and make reports error 74. The
  flash succeeded all the same ("File downloaded successfully"): the Seed restarts before it
  answers the last question.
- Measured from the serial port (`/dev/cu.usbmodem*`, "Daisy Seed Built In"): tables built in
  2656 ms; load for eight voices plus reverb about 28 to 34 % on average, worst 38.8 % in the
  first ten seconds.

1. Connect the Seed by USB and put it in its built-in loader mode with its two buttons
   (hold BOOT, press and release RESET, release BOOT). `dfu-util -l` then lists it as
   `0483:df11`.
2. Flash, using libDaisy's own rule:

   ```bash
   make -C seed APP=demo program-dfu
   ```

   Run dry (`make -n`), that rule prints
   `dfu-util -a 0 -s 0x08000000:leave -D ../build/seed-demo/wtp_demo.bin -d ,0483:df11`.
   Use `APP=module` or `APP=breadboard` for the other two.

The maker also has a web page (flash.daisy.audio, in Chrome) that flashes a `.bin` file
with nothing installed. `wtp_module.bin` was flashed to a Seed3 that way on 2026-11-28.

**What to expect from `wtp_demo`:** after the tables are built (2.7 s), strummed eight-note chords, A minor, F, C, G, two seconds each, with the WAVE
position sweeping; every 8 s the next wavetable (BASIC, PULSE, SWEEP, VOWEL). The program
switches the user LED once a second, but on the Seed3 nothing blinks: its two LEDs by the
buttons stay lit and it seems to have no user LED (seen 2026-11-19; not confirmed from the
maker's documents). Use the USB report to see that the program is alive. [demo/out/seed-demo.wav](demo/out/seed-demo.wav) is the same
sequence rendered on the desktop, to compare against. On the USB serial port, once a
second, a line like `load avg 29.534 %, worst 36.472 % | tables built in 2656 ms`. That load figure, for eight voices plus reverb, is the one
DESIGN.md wants measured.

## What is here

| Folder | Contents |
|---|---|
| `core/` | The engine. Includes only `<cmath>`, `<cstdint>`, `<cstddef>`, `<atomic>`; no heap, no exceptions, no printf. Built as C++14 with `-fno-exceptions -fno-rtti`. Unchanged since stage 1 |
| `harness/` | Desktop only: MIDI file reader, WAV and PNG writers, control script, `wtp_render`, the demo MIDI generator, `render_seed_demo` |
| `tests/` | Unit tests with a small framework of their own |
| `bench/` | `wtp_bench` |
| `demo/` | Demo MIDI file, control script, and the rendered output in `demo/out/` |
| `seed/` | The Daisy Seed layer, written against libDaisy: [pins.h](seed/pins.h), [module_main.cpp](seed/module_main.cpp), [demo_main.cpp](seed/demo_main.cpp), [engine.cpp](seed/engine.cpp) (memory), and two headers with no hardware in them that the desktop tests also use, [demo_sequence.h](seed/demo_sequence.h) and [frame_copy.h](seed/frame_copy.h) |
| `third_party/libDaisy/` | The maker's hardware library, v9.0.0, MIT licence. Not ours; not modified |

## The Daisy Seed layer

### Where the program and the tables live

libDaisy offers three layouts (`APP_TYPE` in [seed/Makefile](seed/Makefile)). All three
were tried at the link step:

| Layout | Program in | Result for `wtp_module` |
|---|---|---|
| **`BOOT_NONE` (chosen)** | Processor's internal flash, 128 kB. Starts at reset; no bootloader | Fits: 106,248 B, 81% |
| `BOOT_QSPI` | External flash, 7.9 MB. Needs the maker's bootloader installed first | Links: 106,164 B, 1.3% |
| `BOOT_SRAM` | Copied into internal RAM by the bootloader | Does not link: this layout puts ordinary variables in a 128 kB block, ours need 164 kB (32,992 B over) |

`BOOT_NONE` is chosen because the program fits, and it is the simplest thing to put on a
new Seed: one flashing step, no bootloader, and the code runs from the processor's own
flash. 24.8 kB are free. Of the 106 kB, 18 kB is the engine and this layer; a libDaisy
program that only switches a pin is already 68 kB. If the program outgrows 128 kB (menu
screens will add a few kB; loading wavetables from an SD card would add much more),
changing `APP_TYPE` to `BOOT_QSPI` is the way out, at the price of the bootloader.

Memory use of the three programs, from the linker (regions are libDaisy's):

| Region | Size | `wtp_module` | `wtp_demo` | `wtp_breadboard` | What is in it |
|---|---|---|---|---|---|
| Internal flash | 128 kB | 106,248 B (81.1%) | 105,308 B (80.3%) | 100,908 B (77.0%) | Program and constants |
| SRAM | 512 kB | 164,064 B (31.3%) | 173,480 B (33.1%) | 162,424 B (31.0%) | The synth (145 kB, mostly reverb delay lines) and the library's variables |
| RAM_D2 | 288 kB | 16,960 B (5.8%) | 16,384 B (5.6%) | 16,640 B (5.6%) | Buffers the audio, ADC and MIDI hardware fill by themselves |
| External RAM | 64 MB | 4,704,836 B (7.0%) | same | same | The four wavetables (4.67 MB) and the builder used at start-up (33 kB) |
| DTCM | 128 kB | 0 B | 0 B | 0 B | Only the stack. Our deepest functions use about 2 kB (`main`) and 1.3 kB (`Synth::Process`) |

The wavetables are not part of the program. They are computed at start-up into the
external RAM, the only memory on the Seed that can hold them (internal RAM is about
1 MB in total). The external RAM is switched on inside the library's start-up call, so
nothing with a constructor may be placed there directly;
[seed/engine.cpp](seed/engine.cpp) reserves plain memory and constructs the objects in
it afterwards. How long the build takes on the Seed, and how fast the oscillator reads
tables from that RAM, are unknown.

### What the layer does

Pins are in [seed/pins.h](seed/pins.h), copied from `docs/hardware.md` ("Pin map").
`docs/hardware.md` and `hw/netlist.py` agree on every pin used; no disagreement to report.

| Engine side | Hardware side (libDaisy v9.0.0) |
|---|---|
| `Process()` | The library's audio callback, 48 kHz, 48-sample blocks: both are the library's Seed defaults and are also set explicitly. The engine writes straight into the callback's output buffers |
| `SetPotAdc()`, `SetCvAdc()` | `AdcHandle`, eleven channels in engine order (A0 to A8 pots, A9 and A10 CVs), read at the start of every block. Raw readings are passed on; the CV sign flip stays in `core/board.h` |
| `MidiByte()` | `UartHandler` on USART1 (D14 in, D13 out to the unfitted pad), 31250 baud, in the same background-receive mode the library's own MIDI class uses. Bytes go to the engine from the UART interrupt |
| `GetDisplayState()`, `DrawMainScreen()` | `SH11064WireSpi128x64Driver` on SPI1, redrawn about 30 times a second from the main loop. Interrupts are held off for the moment the state is copied |
| Encoder, BACK | `Encoder` and `Switch`, read once per block (the library's debouncers want 1 kHz), internal pull-ups |

Choices made in this layer, none tried on hardware:

- **Encoder and BACK without menu screens.** The menu is out of scope for this stage, so
  as a stopgap turning the encoder steps through the four wavetables (the main screen
  shows the table's name). Its push switch and the BACK button are read and counted but
  do nothing yet. Marked `INTERIM` in `seed/module_main.cpp`.
- **Processor clock: 400 MHz**, the library's default. DESIGN.md's block diagram says
  480 MHz, which the library offers as a "boost" setting (`kBoostClock`). Left at the
  default until the load has been measured.
- **ADC sampling time.** Pots keep the library's short default, since each has 100 nF at
  its pin. The CV pins are driven directly by an op-amp, so they get a longer sampling
  time (64.5 ADC clock cycles). With the library's default averaging of 32 conversions,
  all eleven inputs should come round in the order of 1000 times a second (calculated
  from the library's clock settings, not measured); the engine reads them 1000 times a
  second.
- **Display.** The library's SH1106 driver is used with its default SPI settings
  (3.1 MHz by the library's clock settings; the pins are the library's defaults except
  reset, which is D11 on our board). A constant, `kRotateDisplay180`, turns the picture
  half a turn in software if it comes out upside down.
- **Start-up.** The display shows "WAVETABLE POLY / BUILDING TABLES" until the tables
  are built, then sound starts.

## How the design is met

| DESIGN.md section 6 | Status |
|---|---|
| 48 kHz, 48-sample blocks | Done |
| Note on/off, velocity, pitch bend, sustain pedal, mod wheel to table position | Done. Also all-notes-off, all-sound-off, reset-controllers |
| 8 voices; steal the quietest released voice, else the oldest | Done; voice count is a setting, 1 to 16 |
| Tables up to 64 frames x 2048 samples, band-limited level per octave | Done: 11 levels. Four built-in tables (5, 32, 64, 5 frames) |
| One global position; crossfade the two nearest frames | Done |
| Per-voice zero-delay-feedback state-variable filter, band-pass default, LP/HP | Done |
| Cutoff = knob + CV 2 + envelope x ENV AMT + key tracking | Done |
| Per-voice ADSR, exponential segments, scaled by velocity | Done |
| Sum to stereo with pan spread, soft clip, plate reverb | Done. Reverb is written here from Dattorro's published plate structure (1997), no library code |
| Display: morphed cycle, knob name and value overlay, dot per voice | Done, as a 128x64 one-bit frame |
| Menu settings | In the engine: table, filter type, key tracking, reverb size and damping, voice count, MIDI channel, mono. **Not done:** unison detune, CV assignment, and the menu screens themselves |

## Chosen here, because the design gives no number

All in [core/config.h](core/config.h) unless noted. Apart from the one listen to the
demo, none of these has been judged by ear.

- Knob ranges: cutoff 20 Hz to 20 kHz; resonance Q 0.5 to 20; attack 1 ms to 5 s; decay
  and release 5 ms to 10 s; ENV AMT up to 5 octaves either way, with a small dead zone
  at the centre because the knob has no detent; REVERB is an equal-power dry/wet mix.
- CV 1: +5 V sweeps the whole table. CV 2: 1 V per octave of cutoff. Pitch bend: 2 semitones.
- Position = WAVE + CV 1 + mod wheel, held between the table's ends.
- Envelope: what "attack time", "decay time" and "release time" mean for exponential
  segments is defined in [core/envelope.h](core/envelope.h).
- Velocity: gain = (velocity / 127) squared.
- Band-pass has gain 1 at the cutoff whatever the resonance, so high resonance makes it
  narrower, not louder. Low-pass and high-pass peak at Q.
- Key tracking defaults to 50%. Reverb size and damping default to 0.5 and 0.4.
- Voice choice beyond the design's rule: a key played again retriggers its own voice;
  free voices are used longest-idle first; a taken-over voice keeps its phase and level
  and glides to the new pitch in 1 ms, so it does not click.
- Mix level (one loud voice peaks near -10 dBFS), pan spread (25%), smoothing times.
- The four tables (BASIC, PULSE, SWEEP, VOWEL): [core/tables.cc](core/tables.cc).
- Stored size of the band-limited levels: 256 to 2048 samples, 2.8 MB for a 64-frame table.

## Unclear or inconsistent in the design documents

- **"Scaled by velocity"** (section 6) does not say whether velocity scales only loudness
  or also the envelope's effect on the filter. Here it scales both.
- **"Steal the quietest released voice"** does not say whether a voice held only by the
  sustain pedal counts as released. Here it does not: it is still at full level.
- **Menu lists "unison detune"** but nothing says how many voices play in unison, and
  **"CV assignment"** but not what the choices are. Neither is implemented.
- **Soft clip before the reverb** (section 6) means dry plus wet can still exceed full
  scale. The engine limits hard at full scale as a last resort: never in either demo,
  but 2415 of 192000 sample values in a test with 16 loud resonant voices. A second soft
  clip after the reverb would be gentler; it is not in the design, so it is not added.
- **Display controller.** DESIGN.md names an SH1106. Stage 1 left open whether the
  library drives one. It does: libDaisy v9.0.0 has an SH1106 driver, which is its
  SSD130x driver with the SH1106's two-column offset, and its frame buffer has the same
  layout as the engine's picture (checked by a desktop test). Still open: its start-up
  commands are the SSD130x ones, and whether they suit the module that gets bought can
  only be seen on the module.
- **480 MHz** in DESIGN.md's block diagram against the library's 400 MHz default: see
  "Choices made in this layer" above.
- **Roadmap step 1 in DESIGN.md** still says "not yet listened to". This stage was told
  to write only inside `firmware/`, so that line is unchanged.
- No contradiction was found between `DESIGN.md`, `docs/hardware.md` and `hw/netlist.py`
  on the points the firmware depends on: pin order, CV scaling and both sign flips agree.

<a name="verified"></a>
## What was verified

### Stage 1, the engine on the desktop

On this Mac (Apple M4 Pro, macOS 27.0.1), first on 2026-11-09, all repeated on
2026-11-10 after stage 2:

- **Builds** with no warnings (`-Wall -Wextra -Wpedantic -Wshadow`, engine also
  `-Wdouble-promotion`).
- **110 unit tests pass** (19413 checks), also under the address and undefined-behaviour
  sanitizers: the 107 from stage 1, unchanged, and 3 new ones for the Seed layer (below).
  Measured in the 107:
  - MIDI parsing: running status, real-time bytes inside a message, velocity-0 note-on,
    14-bit pitch bend, system exclusive skipped.
  - Voice stealing: quietest released first, then oldest; pedal, retrigger, voice count.
  - Envelope: attack, decay and release times within 1 sample or 0.5% of the set time.
  - Filter: band-pass gain at cutoff within 0.001 dB of 0 dB from 100 Hz to 10 kHz;
    band-pass, low-pass and high-pass within 0.05 dB of the analog model at 6 to 9
    frequencies each; stable with the cutoff jumping every block at Q 20.
  - Wavetable: every level holds exactly its harmonics (others below -150 dB);
    interpolation between samples and between frames matches a reference calculation;
    aliasing and interpolation error together are -65 dB or lower for saw, square, pulse
    and the brightest sweep frame (-12.6 dB without the band-limited levels).
  - Pitch: six notes from 55 Hz to 2637 Hz within 0.001 cent; full pitch bend lands two
    semitones away within 0.1 cent.
  - Sign flips: the jack shows a sine starting upwards, the codec gets the opposite; a
    positive CV, read through the inverting stage, raises position and cutoff.
  - No step in the output when REVERB or WAVE jumps or a voice is stolen.
  - Reverb: decay time within 8% of what its loop gain predicts (1.4 s, 2.1 s, 3.8 s at
    size 0.25, 0.5, 0.75); stable at the longest setting; silent with no input.
  - Display: pixel layout, font, voice dots, wave shape, overlay appearing and timing out.
- **Demo** rendered from a MIDI file made by `build/make_demo_midi`: 23 s, peak
  -5.4 dBFS, no sample limited, 8 voices in use with 12 and 9 notes asked for. The WAV
  opens in macOS's `afinfo` (48 kHz, 24-bit, stereo); the seven PNGs decode with Python's
  zlib with correct checksums, and I looked at them, and at a specimen of the whole font.
  The owner listened to the WAV on 2026-11-10.
- **Benchmark** (`make bench`, 20000 blocks per row, `-O2`). The figures move from run
  to run with whatever else the Mac is doing; these are the ranges over one run on
  2026-11-09 and three on 2026-11-10:

  | | Mean per block | Worst block |
  |---|---|---|
  | 8 voices + reverb | 2.5 to 3.0 us | 20 to 36 us |
  | 16 voices + reverb | 4.4 to 4.5 us | 18 to 40 us |
  | No voices (reverb and control work) | 0.5 us | 10 to 16 us |

  That is 330 to 400 times faster than real time for 8 voices, on this Mac. **It says
  nothing reliable about the Daisy Seed**, whose figure has to be measured on the board
  (budget: 1000 us per block). The 16% estimate in DESIGN.md is still unmeasured.

### Stage 2, for the Daisy Seed

On the same Mac, 2026-11-10, with Arm GNU Toolchain 13.3.Rel1 (`arm-none-eabi-g++`
13.3.1) and libDaisy v9.0.0. Everything here is about building; nothing ran.

- **All three programs compile and link** to `.elf`, `.bin` and `.hex`, from a clean
  build folder, with `-O2` (the library's default). Sizes are in the memory table above.
- **No warnings in our code**: `core/` with `-Wall -Wextra -Wpedantic -Wshadow
  -Wdouble-promotion`, `seed/` with the same less `-Wpedantic`. Each build prints 8
  warnings that are not ours: 1 in libDaisy's start-up file, 6 from the C library about
  file functions that do nothing on this chip, 1 from the linker about libDaisy's link
  script. A stock libDaisy example (`GPIO_Output`), built the same way into a scratch
  folder, prints the same 8.
- **The engine is still free of hardware code.** For the Seed, `core/` is compiled with
  every libDaisy and STM32 header folder removed from the compiler's search path, so it
  could not include one. What the compiled engine needs from outside is nine functions
  of the C library (`sinf cosf tanf powf exp2f expm1f sqrtf memset strlen`): no
  double-precision arithmetic and no library support for its atomic variables.
- **`core/` is byte-for-byte what stage 1 left**, and so are `harness/`, `tests/`,
  `bench/` and `demo/` except for what was added: `harness/seed_demo_main.cc`,
  `tests/test_seed.cc`, `demo/out/seed-demo.wav`, and new targets in the `Makefile`.
  `make demo` reproduces `demo.wav` and the seven PNGs bit for bit (SHA-256 compared
  before and after).
- **The built files look as they should**: the program starts at 0x08000000 with the
  stack pointer set to the top of the DTCM block and the reset entry inside the flash;
  the 4.7 MB of external RAM take no space in the `.bin`; the interrupt handlers for
  audio, ADC, UART and its receive buffer are present.
- **Pins**: every pin in `seed/pins.h` compared by hand with `docs/hardware.md` and with
  part A1 in `hw/netlist.py`; the pot order is tied to the engine's by a compile-time
  check. Read in libDaisy's source: the eleven analog pins are ones its ADC driver
  knows, the SPI and UART pins are its own defaults for SPI1 and USART1 on the Seed, and
  audio, ADC, UART and SPI use different DMA channels.
- **3 desktop tests for the parts of `seed/` that contain no hardware code:**
  - The display copy puts every pixel where libDaisy's driver expects it (its
    `DrawPixel` formula), for a full main screen; turned half a turn, every pixel lands
    at the opposite corner.
  - The bare-Seed demo sequence, run through the engine for five loops: all 8 voices
    sound, every table gets its turn, the table only changes while no voice sounds, no
    sample is limited, peak between -10.1 and -5.7 dBFS depending on the table.
- **The flashing command** was read from a dry run of libDaisy's rule. It was not run.

## What was not verified

- **Anything on a Daisy Seed.** No Seed, no flashing tool, no emulator. Unknown until
  tried, roughly in the order they will show up:
  - whether the programs start at all, and flashing itself;
  - how long the tables take to build at start-up;
  - **processor load**, including the speed of reading 4.5 MB of tables from external
    RAM, which the level sizes were chosen with in mind but which is a guess, and
    whether very quiet reverb tails slow the processor down;
  - audio: level and polarity at the Seed's pins;
  - display: whether the library's start-up commands suit the module, which way up the
    picture is, whether 30 redraws a second look right;
  - pots and CVs: noise (a noisy pot reading could make the knob overlay flicker), the
    CV sampling time chosen above, the real update rate;
  - MIDI in: the whole path from the jack. One thing read in the library, not
    observed: received bytes are handed over when the sender pauses, so a sender that
    never pauses for 82 ms straight would overrun the 256-byte receive buffer;
  - encoder: which direction counts up, and how many clicks make one step;
  - 400 MHz against 480 MHz.
- **The sound, beyond one listen.** The owner listened to `demo.wav` once. Nobody has
  listened to `seed-demo.wav`. The ranges and levels chosen above have not been judged
  one by one, and the tests cannot show that the reverb sounds like a plate.
- **Real MIDI input.** Only MIDI files written by this project's own writer, plus
  hand-made byte sequences in the tests. No file from a sequencer or keyboard was tried.
- **Calling from two contexts.** `MidiByte()` (UART interrupt) and `GetDisplayState()`
  (main loop) are called from outside the audio interrupt on the Seed; that was designed
  for, not exercised.

## Known limits

- Changing table, filter type, voice count or mono while notes sound takes effect at
  once and can click. The demo script makes those changes in silent gaps; turning the
  encoder on the module while notes sound does not.
- A pitch that crosses from one band-limited level to the next (a bend across an octave
  boundary) gains or loses its harmonics above 12 kHz in one step.
- MIDI takes effect at the next block, so up to 1 ms late.
- Only the main screen is drawn; there are no menu screens.
