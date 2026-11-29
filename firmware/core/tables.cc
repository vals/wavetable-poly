// The built-in wavetables, written as recipes of harmonics so that they are
// band-limited by construction. What they contain is [CHOSEN]: the design
// asks for a morphing wavetable but names no tables.
//
//   0 BASIC   5 frames   sine, triangle, saw, square, narrow pulse
//   1 PULSE   32 frames  pulse width from 50% down to 5%
//   2 SWEEP   64 frames  a saw through a resonant low-pass that opens up
//   3 VOWEL   5 frames   A, E, I, O, U
#include <cmath>

#include "wavetable.h"

namespace wtp {

namespace {

const float kPi = 3.14159265358979f;

// Pulse that is high from phase 0 for `duty` of the cycle.
void Pulse(WavetableBuilder* b, float duty) {
  float* s = b->sin_amp();
  float* c = b->cos_amp();
  for (int h = 1; h < kMaxHarmonics; ++h) {
    const float theta = kPi * static_cast<float>(h) * duty;
    const float a = 2.0f / (kPi * static_cast<float>(h)) * std::sin(theta);
    s[h] = a * std::sin(theta);
    c[h] = a * std::cos(theta);
  }
}

// Rising saw through zero at phase 0: sum of (-1)^(h+1) sin(h x) / h.
float SawHarmonic(int h) {
  return ((h & 1) ? 1.0f : -1.0f) / static_cast<float>(h);
}

void BuildBasic(WavetableBuilder* b) {
  float* s = b->sin_amp();

  b->ClearHarmonics();  // sine
  s[1] = 1.0f;
  b->AddFrame();

  b->ClearHarmonics();  // triangle
  for (int h = 1; h < kMaxHarmonics; h += 2) {
    const float sign = ((h / 2) & 1) ? -1.0f : 1.0f;
    s[h] = sign / static_cast<float>(h * h);
  }
  b->AddFrame();

  b->ClearHarmonics();  // saw
  for (int h = 1; h < kMaxHarmonics; ++h) s[h] = SawHarmonic(h);
  b->AddFrame();

  b->ClearHarmonics();  // square
  Pulse(b, 0.5f);
  b->AddFrame();

  b->ClearHarmonics();  // narrow pulse
  Pulse(b, 0.125f);
  b->AddFrame();
}

void BuildPulse(WavetableBuilder* b, int frames) {
  for (int i = 0; i < frames; ++i) {
    const float t = static_cast<float>(i) / static_cast<float>(frames - 1);
    b->ClearHarmonics();
    Pulse(b, 0.5f - 0.45f * t);
    b->AddFrame();
  }
}

void BuildSweep(WavetableBuilder* b, int frames) {
  const float q = 4.0f;
  float* s = b->sin_amp();
  for (int i = 0; i < frames; ++i) {
    const float t = static_cast<float>(i) / static_cast<float>(frames - 1);
    // Corner of the low-pass, in harmonics: 1.5 up to 96.
    const float corner = 1.5f * std::pow(2.0f, 6.0f * t);
    b->ClearHarmonics();
    for (int h = 1; h < kMaxHarmonics; ++h) {
      const float r = static_cast<float>(h) / corner;
      const float d = (1.0f - r * r) * (1.0f - r * r) + (r / q) * (r / q);
      s[h] = SawHarmonic(h) / std::sqrt(d);
    }
    b->AddFrame();
  }
}

void BuildVowel(WavetableBuilder* b) {
  // First three formants in Hz (Peterson and Barney's averages for men),
  // for a voice at 110 Hz.
  static const float kFormants[5][3] = {
      {730.0f, 1090.0f, 2440.0f},  // A
      {530.0f, 1840.0f, 2480.0f},  // E
      {270.0f, 2290.0f, 3010.0f},  // I
      {570.0f, 840.0f, 2410.0f},   // O
      {300.0f, 870.0f, 2240.0f},   // U
  };
  static const float kWidth[3] = {90.0f, 110.0f, 170.0f};
  static const float kGain[3] = {1.0f, 0.6f, 0.35f};
  const float f0 = 110.0f;
  float* s = b->sin_amp();
  for (int v = 0; v < 5; ++v) {
    b->ClearHarmonics();
    for (int h = 1; h < kMaxHarmonics; ++h) {
      const float f = f0 * static_cast<float>(h);
      if (f > 8000.0f) break;
      float env = 0.0f;
      for (int k = 0; k < 3; ++k) {
        const float x = (f - kFormants[v][k]) / kWidth[k];
        env += kGain[k] / (1.0f + x * x);
      }
      s[h] = (0.05f + env) / std::sqrt(static_cast<float>(h));
    }
    b->AddFrame();
  }
}

}  // namespace

void WavetableBank::BuildBuiltins(float* storage, WavetableBuilder* builder) {
  static const char* const kNames[kNumBuiltinTables] = {"BASIC", "PULSE", "SWEEP",
                                                        "VOWEL"};
  float* p = storage;
  for (int t = 0; t < kNumBuiltinTables; ++t) {
    const int frames = kBuiltinFrames[t];
    builder->Begin(p, frames);
    switch (t) {
      case 0:
        BuildBasic(builder);
        break;
      case 1:
        BuildPulse(builder, frames);
        break;
      case 2:
        BuildSweep(builder, frames);
        break;
      default:
        BuildVowel(builder);
        break;
    }
    Add(kNames[t], p, builder->num_frames());
    p += static_cast<size_t>(frames) * kFrameStride;
  }
}

}  // namespace wtp
