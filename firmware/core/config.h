// Wavetable Poly sound engine: fixed numbers.
//
// Values marked DESIGN come from DESIGN.md (section 6) or docs/hardware.md.
// Values marked CHOSEN are not given there; they were picked for this first
// stage and nobody has listened to the result yet. They are collected here so
// they can be changed in one place.
#ifndef WTP_CONFIG_H_
#define WTP_CONFIG_H_

#include <cstddef>
#include <cstdint>

namespace wtp {

// ---- Audio (DESIGN) ----
constexpr float kSampleRate = 48000.0f;
constexpr int kBlockSize = 48;  // one block = 1 ms

// ---- Voices ----
constexpr int kDefaultVoices = 8;  // DESIGN: 8 voices baseline
constexpr int kMaxVoices = 16;     // DESIGN: "room for 16 voices"; menu sets the count

// ---- Wavetables (DESIGN: up to 64 frames x 2048 samples, one level per octave) ----
constexpr int kFrameBits = 11;
constexpr int kFrameSize = 1 << kFrameBits;     // 2048
constexpr int kMaxFrames = 64;
constexpr int kMaxHarmonics = kFrameSize / 2;   // 1024
constexpr int kNumLevels = 11;                  // level k keeps 1024 >> k harmonics

// CHOSEN: a level is stored at 16 samples per kept harmonic, never shorter than
// 256 and never longer than 2048 samples. Linear interpolation then leaves
// images at least 47 dB below any harmonic (measured in the unit tests).
constexpr int kMinLevelBits = 8;
constexpr int kLevelOversampleBits = 4;

// ---- Controls (docs/hardware.md pin map, A0..A8 and A9, A10) ----
enum Pot {
  kPotWave = 0,
  kPotCutoff,
  kPotReso,
  kPotAttack,
  kPotDecay,
  kPotSustain,
  kPotRelease,
  kPotEnvAmt,
  kPotReverb,
  kNumPots
};
constexpr int kNumCvs = 2;  // CV 1 (wave), CV 2 (cutoff)

// ---- Parameter ranges (CHOSEN) ----
constexpr float kCutoffMinHz = 20.0f;
constexpr float kCutoffMaxHz = 20000.0f;
constexpr float kResoMinQ = 0.5f;
constexpr float kResoMaxQ = 20.0f;
constexpr float kAttackMinS = 0.001f;
constexpr float kAttackMaxS = 5.0f;
constexpr float kDecayMinS = 0.005f;
constexpr float kDecayMaxS = 10.0f;
constexpr float kReleaseMinS = 0.005f;
constexpr float kReleaseMaxS = 10.0f;
constexpr float kEnvAmtOctaves = 5.0f;     // ENV AMT fully clockwise: +5 octaves at envelope peak
constexpr float kEnvAmtDeadZone = 0.03f;   // half-width around the knob's centre that reads as zero
constexpr float kCv1PositionPerVolt = 0.2f;  // +5 V sweeps the whole table
constexpr float kCv2OctavesPerVolt = 1.0f;   // cutoff follows 1 V per octave
constexpr float kPitchBendSemitones = 2.0f;
constexpr float kKeyTrackRefNote = 60.0f;    // key tracking pivots on middle C

// ---- Mix (CHOSEN) ----
constexpr float kVoiceMixGain = 0.3f;  // one full-velocity voice peaks near -10 dBFS
constexpr float kPanSpread = 0.25f;    // outermost voice sits at +-25% of full pan

// ---- Smoothing time constants, seconds (CHOSEN) ----
constexpr float kPotSmoothS = 0.020f;
constexpr float kCvSmoothS = 0.002f;
constexpr float kMidiCcSmoothS = 0.020f;
constexpr float kBendSmoothS = 0.005f;

// ---- Display (DESIGN: 128x64, one bit per pixel) ----
constexpr int kDisplayWidth = 128;
constexpr int kDisplayHeight = 64;
constexpr float kOverlayHoldS = 1.2f;         // CHOSEN: how long a knob's name and value stay up
constexpr float kPotMoveThreshold = 0.015f;   // CHOSEN: knob travel that counts as "turned"

}  // namespace wtp

#endif  // WTP_CONFIG_H_
