// Two-pole zero-delay-feedback state-variable filter (DESIGN.md section 6),
// in the trapezoidal-integrator form. One instance per voice.
//
// Output scaling [CHOSEN]:
//   band-pass  gain 1 at the cutoff frequency, whatever the resonance
//   low-pass   gain 1 well below cutoff, gain Q at cutoff
//   high-pass  gain 1 well above cutoff, gain Q at cutoff
#ifndef WTP_SVF_H_
#define WTP_SVF_H_

#include <cmath>
#include <cstdint>

#include "config.h"

namespace wtp {

enum FilterMode : uint8_t {
  kFilterBandPass = 0,  // the default (DESIGN.md section 2)
  kFilterLowPass,
  kFilterHighPass,
  kNumFilterModes
};

// Frequency limits the coefficient is computed for.
constexpr float kSvfMinHz = 16.0f;
constexpr float kSvfMaxHz = 21000.0f;

// g = tan(pi f / fs), the integrator gain for cutoff frequency f.
inline float SvfG(float hz, float sample_rate) {
  if (hz < kSvfMinHz) hz = kSvfMinHz;
  if (hz > kSvfMaxHz) hz = kSvfMaxHz;
  return std::tan(3.14159265358979f * hz / sample_rate);
}

class Svf {
 public:
  // Clears the state and sets the coefficients without a ramp.
  void Reset(float g, float k) {
    s1_ = s2_ = 0.0f;
    g_ = g;
    k_ = k;
  }

  // Filters n samples in place. g (cutoff) and k (= 1/Q) move in a straight
  // line from where the last call left them to the given values, and the
  // coefficients are worked out from them for every sample, so the filter is
  // a valid one at each step however fast the cutoff moves.
  void Process(float* buf, int n, float g_end, float k_end, FilterMode mode) {
    // out = c_in * in + c_band * k * band + c_low * low
    float c_in = 0.0f, c_band = 1.0f, c_low = 0.0f;
    if (mode == kFilterLowPass) {
      c_band = 0.0f;
      c_low = 1.0f;
    } else if (mode == kFilterHighPass) {
      c_in = 1.0f;
      c_band = -1.0f;
      c_low = -1.0f;
    }
    const float step = 1.0f / static_cast<float>(n);
    const float dg = (g_end - g_) * step;
    const float dk = (k_end - k_) * step;
    float g = g_, k = k_, s1 = s1_, s2 = s2_;
    for (int i = 0; i < n; ++i) {
      g += dg;
      k += dk;
      const float a1 = 1.0f / (1.0f + g * (g + k));
      const float a2 = g * a1;
      const float a3 = g * a2;
      const float in = buf[i];
      const float v3 = in - s2;
      const float band = a1 * s1 + a2 * v3;
      const float low = s2 + a2 * s1 + a3 * v3;
      s1 = 2.0f * band - s1;
      s2 = 2.0f * low - s2;
      buf[i] = c_in * in + c_band * k * band + c_low * low;
    }
    g_ = g_end;
    k_ = k_end;
    s1_ = s1;
    s2_ = s2;
  }

 private:
  float s1_ = 0.0f, s2_ = 0.0f;
  float g_ = 0.1f, k_ = 1.0f;
};

}  // namespace wtp

#endif  // WTP_SVF_H_
