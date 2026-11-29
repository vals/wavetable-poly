// Which Daisy Seed pin does what on the Wavetable Poly board.
//
// Copied from docs/hardware.md, "Pin map" (2026-11-10). hw/netlist.py, part
// A1, is the source of truth; the two agree. "Seed pin" is the number printed
// along the Seed's edge, 1 to 40.
#ifndef WTP_SEED_PINS_H_
#define WTP_SEED_PINS_H_

#include "daisy_seed.h"

#include "../core/config.h"

namespace wtp_seed {
namespace pins {

// Controls. Both switches and both encoder contacts close to ground; the
// Seed's internal pull-ups are used.
constexpr daisy::Pin kBack = daisy::seed::D0;           // Seed pin 1
constexpr daisy::Pin kEncoderA = daisy::seed::D1;       // Seed pin 2
constexpr daisy::Pin kEncoderB = daisy::seed::D2;       // Seed pin 3
constexpr daisy::Pin kEncoderSwitch = daisy::seed::D3;  // Seed pin 4

// Display: SH1106 on SPI1.
constexpr daisy::Pin kOledChipSelect = daisy::seed::D7;  // Seed pin 8
constexpr daisy::Pin kOledClock = daisy::seed::D8;       // Seed pin 9
constexpr daisy::Pin kOledDataCommand = daisy::seed::D9; // Seed pin 10
constexpr daisy::Pin kOledData = daisy::seed::D10;       // Seed pin 11
constexpr daisy::Pin kOledReset = daisy::seed::D11;      // Seed pin 12

// MIDI: USART1. Only the input is fitted; the output goes to a pad.
constexpr daisy::Pin kMidiOut = daisy::seed::D13;  // Seed pin 14
constexpr daisy::Pin kMidiIn = daisy::seed::D14;   // Seed pin 15

// Analog inputs, in the engine's order (core/config.h): Seed pins 22 to 30
// are the pots, 31 and 32 the CV inputs.
constexpr daisy::Pin kPot[wtp::kNumPots] = {
    daisy::seed::A0,  // WAVE
    daisy::seed::A1,  // CUTOFF
    daisy::seed::A2,  // RESO
    daisy::seed::A3,  // ATTACK
    daisy::seed::A4,  // DECAY
    daisy::seed::A5,  // SUSTAIN
    daisy::seed::A6,  // RELEASE
    daisy::seed::A7,  // ENV AMT
    daisy::seed::A8,  // REVERB
};
constexpr daisy::Pin kCv[wtp::kNumCvs] = {
    daisy::seed::A9,   // CV 1
    daisy::seed::A10,  // CV 2
};

// The list above is only right while the engine numbers its pots this way.
static_assert(wtp::kNumPots == 9 && wtp::kNumCvs == 2, "pin list out of step with the engine");
static_assert(wtp::kPotWave == 0 && wtp::kPotCutoff == 1 && wtp::kPotReso == 2 &&
                  wtp::kPotAttack == 3 && wtp::kPotDecay == 4 && wtp::kPotSustain == 5 &&
                  wtp::kPotRelease == 6 && wtp::kPotEnvAmt == 7 && wtp::kPotReverb == 8,
              "pot order out of step with the engine");

}  // namespace pins
}  // namespace wtp_seed

#endif  // WTP_SEED_PINS_H_
