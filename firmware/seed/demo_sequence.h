// What the bare-Seed demo plays: fixed knob values, WAVE sweeping slowly,
// four strummed chords that repeat, and the next wavetable each time round.
//
// No hardware library is used here, so the same code runs on the desktop:
// tests/test_seed.cc checks it, and `make seed-demo-wav` renders it to
// demo/out/seed-demo.wav.
#ifndef WTP_SEED_DEMO_SEQUENCE_H_
#define WTP_SEED_DEMO_SEQUENCE_H_

#include <cstdint>

#include "../core/config.h"
#include "../core/synth.h"

namespace wtp_seed {
namespace demo {

// Knob positions, 0 = fully counter-clockwise, 1 = fully clockwise. These
// are the starting values of ../demo/demo.script.
constexpr float kKnobs[wtp::kNumPots] = {
    0.00f,  // WAVE (overridden by the sweep)
    0.47f,  // CUTOFF
    0.15f,  // RESO
    0.30f,  // ATTACK
    0.55f,  // DECAY
    0.70f,  // SUSTAIN
    0.50f,  // RELEASE
    0.62f,  // ENV AMT
    0.35f,  // REVERB
};

// Time is counted in audio blocks, 1 ms each. Every chord has eight notes, so
// all eight voices sound and the processor load printed by the demo is the
// figure for eight voices plus reverb.
constexpr int kNotesPerChord = 8;
constexpr int kNumChords = 4;
constexpr uint8_t kChords[kNumChords][kNotesPerChord] = {
    {45, 52, 57, 60, 64, 69, 72, 76},  // A minor
    {41, 48, 53, 57, 60, 65, 69, 72},  // F
    {36, 48, 52, 55, 60, 64, 67, 72},  // C
    {43, 50, 55, 59, 62, 67, 71, 74},  // G
};
constexpr uint8_t kVelocity = 104;
constexpr uint32_t kBarBlocks = 2000;     // one chord every 2 s
constexpr uint32_t kStrumBlocks = 60;     // the notes of a chord start 60 ms apart
constexpr uint32_t kNoteOffBlock = 1500;  // all eight released 1.5 s into the bar
// The table changes here, in the last bar, once the released notes have died
// away (a change under a sounding note can click).
constexpr uint32_t kTableChangeBlock = 1950;
constexpr uint32_t kLoopBlocks = kBarBlocks * kNumChords;  // 8 s

}  // namespace demo

class DemoSequence {
 public:
  // Sets the fixed knob values; the CV inputs read 0 V, as with nothing
  // plugged in.
  void Start(wtp::Synth* synth, int num_tables) {
    synth_ = synth;
    num_tables_ = num_tables;
    block_ = 0;
    for (int p = 0; p < wtp::kNumPots; ++p) synth_->SetPotAdc(p, demo::kKnobs[p]);
    for (int c = 0; c < wtp::kNumCvs; ++c) synth_->SetCvAdc(c, 0.5f);
  }

  // Call once per block, before Synth::Process().
  void Tick() {
    const uint32_t bar = block_ / demo::kBarBlocks;
    const uint32_t in_bar = block_ % demo::kBarBlocks;

    for (int n = 0; n < demo::kNotesPerChord; ++n) {
      if (in_bar == static_cast<uint32_t>(n) * demo::kStrumBlocks) {
        Send(0x90, demo::kChords[bar][n], demo::kVelocity);  // note on
      }
      if (in_bar == demo::kNoteOffBlock) {
        Send(0x80, demo::kChords[bar][n], 0);  // note off
      }
    }
    if (bar == demo::kNumChords - 1 && in_bar == demo::kTableChangeBlock) {
      wtp::Settings& settings = synth_->settings();
      settings.table = (settings.table + 1) % num_tables_;
    }

    // WAVE goes from one end of the table to the other and back, once per loop.
    const float phase = static_cast<float>(block_) / static_cast<float>(demo::kLoopBlocks);
    synth_->SetPotAdc(wtp::kPotWave, phase < 0.5f ? 2.0f * phase : 2.0f - 2.0f * phase);

    block_ = (block_ + 1) % demo::kLoopBlocks;
  }

 private:
  void Send(uint8_t status, uint8_t note, uint8_t velocity) {
    synth_->MidiByte(status);
    synth_->MidiByte(note);
    synth_->MidiByte(velocity);
  }

  wtp::Synth* synth_;
  int num_tables_;
  uint32_t block_;
};

}  // namespace wtp_seed

#endif  // WTP_SEED_DEMO_SEQUENCE_H_
