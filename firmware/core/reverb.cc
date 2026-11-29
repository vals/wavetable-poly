#include "reverb.h"

#include <cmath>

namespace wtp {

namespace {

// The paper's lengths at 29761 Hz, times 48000 / 29761 and rounded.
constexpr int kModBaseL = 1084;  // 672
constexpr int kModBaseR = 1464;  // 908
constexpr int kModDepth = 26;    // 16 samples of excursion

const float kInputDiffusion1 = 0.75f;
const float kInputDiffusion2 = 0.625f;
const float kDecayDiffusion1 = 0.70f;
const float kDecayDiffusion2 = 0.50f;
const float kWetGain = 0.6f;

// Modulation rates in Hz [CHOSEN: the paper says "about 1 Hz"].
const float kLfoHzL = 1.0f;
const float kLfoHzR = 0.77f;

const float kTwoPi = 6.28318530717959f;

constexpr int kLenIn1 = 229;       // 142  input diffuser 1
constexpr int kLenIn2 = 173;       // 107  input diffuser 2
constexpr int kLenIn3 = 611;       // 379  input diffuser 3
constexpr int kLenIn4 = 447;       // 277  input diffuser 4
constexpr int kLenModL = kModBaseL + kModDepth + 2;  // left modulated all-pass
constexpr int kLenDelayL1 = 7182;  // 4453 left delay 1
constexpr int kLenApL = 2903;      // 1800 left all-pass
constexpr int kLenDelayL2 = 6000;  // 3720 left delay 2
constexpr int kLenModR = kModBaseR + kModDepth + 2;  // right modulated all-pass
constexpr int kLenDelayR1 = 6801;  // 4217 right delay 1
constexpr int kLenApR = 4284;      // 2656 right all-pass
constexpr int kLenDelayR2 = 5101;  // 3163 right delay 2
constexpr int kLenTotal = kLenIn1 + kLenIn2 + kLenIn3 + kLenIn4 + kLenModL + kLenDelayL1 +
                          kLenApL + kLenDelayL2 + kLenModR + kLenDelayR1 + kLenApR +
                          kLenDelayR2;

}  // namespace

// Buffer lengths: the paper's, scaled. The two modulated all-passes get room
// for the excursion plus the extra sample that interpolation reads.
const int PlateReverb::kLengths[PlateReverb::kNumLines] = {
    kLenIn1, kLenIn2, kLenIn3, kLenIn4,
    kLenModL, kLenDelayL1, kLenApL, kLenDelayL2,
    kLenModR, kLenDelayR1, kLenApR, kLenDelayR2,
};

int PlateReverb::LoopSamples() {
  return kModBaseL + kLenDelayL1 + kLenApL + kLenDelayL2 + kModBaseR + kLenDelayR1 +
         kLenApR + kLenDelayR2;
}

void PlateReverb::Init() {
  static_assert(kLenTotal <= kMemSize, "reverb delay lines do not fit their memory");
  int offset = 0;
  for (int i = 0; i < kNumLines; ++i) {
    line_[i].buf = mem_ + offset;
    line_[i].len = kLengths[i];
    line_[i].pos = 0;
    offset += kLengths[i];
  }
  for (int i = 0; i < kMemSize; ++i) mem_[i] = 0.0f;
  lp_l_ = lp_r_ = 0.0f;
  lfo_phase_l_ = 0.0f;
  lfo_phase_r_ = 0.25f * kTwoPi;
  mod_l_ = static_cast<float>(kModBaseL);
  mod_r_ = static_cast<float>(kModBaseR);
  SetSize(0.5f);
  SetDamping(0.4f);
}

void PlateReverb::SetSize(float size) {
  if (size < 0.0f) size = 0.0f;
  if (size > 1.0f) size = 1.0f;
  // The signal passes four `decay` gains per trip round the 0.73 s loop, so
  // 0.2 .. 0.9 gives a 60 dB decay time of roughly 0.8 s to 12 s (the unit
  // tests measure it).
  decay_ = 0.2f + 0.7f * size;
}

void PlateReverb::SetDamping(float damping) {
  if (damping < 0.0f) damping = 0.0f;
  if (damping > 1.0f) damping = 1.0f;
  damp_ = 1.0f - 0.85f * damping;
}

void PlateReverb::Process(const float* in_l, const float* in_r, float* wet_l,
                          float* wet_r, int n) {
  // The two modulated delays move in a straight line across the block.
  const float block_s = static_cast<float>(n) / kSampleRate;
  lfo_phase_l_ += kTwoPi * kLfoHzL * block_s;
  lfo_phase_r_ += kTwoPi * kLfoHzR * block_s;
  if (lfo_phase_l_ > kTwoPi) lfo_phase_l_ -= kTwoPi;
  if (lfo_phase_r_ > kTwoPi) lfo_phase_r_ -= kTwoPi;
  const float mod_l_end =
      static_cast<float>(kModBaseL) + static_cast<float>(kModDepth) * std::sin(lfo_phase_l_);
  const float mod_r_end =
      static_cast<float>(kModBaseR) + static_cast<float>(kModDepth) * std::sin(lfo_phase_r_);
  const float inv_n = 1.0f / static_cast<float>(n);
  const float dmod_l = (mod_l_end - mod_l_) * inv_n;
  const float dmod_r = (mod_r_end - mod_r_) * inv_n;
  float mod_l = mod_l_;
  float mod_r = mod_r_;

  const float decay = decay_;
  const float damp = damp_;
  float lp_l = lp_l_;
  float lp_r = lp_r_;

  Line& in1 = line_[kIn1];
  Line& in2 = line_[kIn2];
  Line& in3 = line_[kIn3];
  Line& in4 = line_[kIn4];
  Line& ml = line_[kModL];
  Line& l1 = line_[kDelayL1];
  Line& al = line_[kApL];
  Line& l2 = line_[kDelayL2];
  Line& mr = line_[kModR];
  Line& r1 = line_[kDelayR1];
  Line& ar = line_[kApR];
  Line& r2 = line_[kDelayR2];

  for (int i = 0; i < n; ++i) {
    mod_l += dmod_l;
    mod_r += dmod_r;

    // Input diffusion: four all-passes in series.
    float x = 0.5f * (in_l[i] + in_r[i]);
    float d, u;
    d = in1.Read(); u = x - kInputDiffusion1 * d; in1.Write(u); x = d + kInputDiffusion1 * u;
    d = in2.Read(); u = x - kInputDiffusion1 * d; in2.Write(u); x = d + kInputDiffusion1 * u;
    d = in3.Read(); u = x - kInputDiffusion2 * d; in3.Write(u); x = d + kInputDiffusion2 * u;
    d = in4.Read(); u = x - kInputDiffusion2 * d; in4.Write(u); x = d + kInputDiffusion2 * u;

    // Each half is fed by the input and by the end of the other half.
    const float from_r = r2.Read();
    const float from_l = l2.Read();

    // Left half.
    float t = x + decay * from_r;
    {
      const int di = static_cast<int>(mod_l);
      const float fr = mod_l - static_cast<float>(di);
      const float d0 = ml.Tap(di);
      d = d0 + fr * (ml.Tap(di + 1) - d0);
      u = t + kDecayDiffusion1 * d;
      ml.Write(u);
      t = d - kDecayDiffusion1 * u;
    }
    d = l1.Read(); l1.Write(t); t = d;
    lp_l += damp * (t - lp_l);
    t = lp_l * decay;
    d = al.Read(); u = t - kDecayDiffusion2 * d; al.Write(u); t = d + kDecayDiffusion2 * u;
    l2.Write(t);

    // Right half.
    t = x + decay * from_l;
    {
      const int di = static_cast<int>(mod_r);
      const float fr = mod_r - static_cast<float>(di);
      const float d0 = mr.Tap(di);
      d = d0 + fr * (mr.Tap(di + 1) - d0);
      u = t + kDecayDiffusion1 * d;
      mr.Write(u);
      t = d - kDecayDiffusion1 * u;
    }
    d = r1.Read(); r1.Write(t); t = d;
    lp_r += damp * (t - lp_r);
    t = lp_r * decay;
    d = ar.Read(); u = t - kDecayDiffusion2 * d; ar.Write(u); t = d + kDecayDiffusion2 * u;
    r2.Write(t);

    // Output taps (the paper's tap positions, scaled to 48 kHz).
    wet_l[i] = kWetGain * (r1.Tap(429) + r1.Tap(4797) - ar.Tap(3085) + r2.Tap(3219) -
                           l1.Tap(3210) - al.Tap(302) - l2.Tap(1719));
    wet_r[i] = kWetGain * (l1.Tap(569) + l1.Tap(5850) - al.Tap(1981) + l2.Tap(4311) -
                           r1.Tap(3405) - ar.Tap(540) - r2.Tap(195));
  }

  mod_l_ = mod_l_end;
  mod_r_ = mod_r_end;
  lp_l_ = lp_l;
  lp_r_ = lp_r;
}

}  // namespace wtp
