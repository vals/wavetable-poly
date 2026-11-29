// Filter response, measured by passing sine waves through the filter and
// compared with the response of the analog filter it models (with the
// frequency warping of the trapezoidal integrators taken into account).
#include <cmath>
#include <vector>

#include "../core/svf.h"
#include "helpers.h"
#include "test.h"

using wtp::FilterMode;
using wtp::Svf;

namespace {

// Steady-state gain of the filter for a sine at `hz`.
double MeasureGain(double cutoff_hz, double q, FilterMode mode, double hz) {
  Svf svf;
  const float g = wtp::SvfG(static_cast<float>(cutoff_hz), 48000.0f);
  const float k = static_cast<float>(1.0 / q);
  svf.Reset(g, k);
  // Let the start-up transient die away: 40 time constants of the resonance,
  // and at least 50 cycles of the test tone for the fit.
  const double tau = q / (kPiD * cutoff_hz);
  const size_t settle = static_cast<size_t>(40.0 * tau * kFs) + 4800;
  const size_t measure = static_cast<size_t>(std::max(50.0 * kFs / hz, 9600.0));
  const size_t blocks = (settle + measure) / wtp::kBlockSize + 1;
  std::vector<float> out;
  out.reserve(blocks * wtp::kBlockSize);
  float buf[wtp::kBlockSize];
  size_t n = 0;
  for (size_t b = 0; b < blocks; ++b) {
    for (int i = 0; i < wtp::kBlockSize; ++i, ++n) {
      buf[i] = static_cast<float>(std::sin(2.0 * kPiD * hz * static_cast<double>(n) / kFs));
    }
    svf.Process(buf, wtp::kBlockSize, g, k, mode);
    out.insert(out.end(), buf, buf + wtp::kBlockSize);
  }
  return SineAmplitude(out, settle, out.size(), hz);
}

// Gain of the analog two-pole filter at the same warped frequency.
double ExpectedGain(double cutoff_hz, double q, FilterMode mode, double hz) {
  const double w = std::tan(kPiD * hz / kFs) / std::tan(kPiD * cutoff_hz / kFs);
  const double den = std::sqrt((1.0 - w * w) * (1.0 - w * w) + (w / q) * (w / q));
  switch (mode) {
    case wtp::kFilterLowPass:
      return 1.0 / den;
    case wtp::kFilterHighPass:
      return w * w / den;
    default:
      return (w / q) / den;
  }
}

double Db(double gain) { return 20.0 * std::log10(gain); }

}  // namespace

TEST(svf_bandpass_gain_is_1_at_cutoff) {
  const double cutoffs[] = {100.0, 440.0, 1000.0, 5000.0, 10000.0};
  const double qs[] = {0.5, 0.707, 4.0, 12.0};
  double worst = 0.0;
  for (double fc : cutoffs) {
    for (double q : qs) {
      const double gain = MeasureGain(fc, q, wtp::kFilterBandPass, fc);
      CHECK_NEAR(gain, 1.0, 0.005);
      worst = std::max(worst, std::fabs(Db(gain)));
    }
  }
  testing::Note("band-pass gain at cutoff, 100 Hz..10 kHz, Q 0.5..12: within %.3f dB of 0 dB",
                worst);
}

TEST(svf_bandpass_response_at_several_frequencies) {
  const double fc = 1000.0, q = 4.0;
  const double freqs[] = {125.0, 250.0, 500.0, 800.0, 1000.0, 1250.0, 2000.0, 4000.0, 8000.0};
  for (double f : freqs) {
    const double gain = MeasureGain(fc, q, wtp::kFilterBandPass, f);
    const double expected = ExpectedGain(fc, q, wtp::kFilterBandPass, f);
    CHECK_NEAR(Db(gain), Db(expected), 0.05);
    testing::Note("band-pass 1 kHz, Q 4, tone at %5.0f Hz: %7.2f dB (model %7.2f dB)", f,
                  Db(gain), Db(expected));
  }
  // Well away from the cutoff a two-pole band-pass falls 6 dB per octave.
  const double low = Db(MeasureGain(fc, q, wtp::kFilterBandPass, 62.5)) -
                     Db(MeasureGain(fc, q, wtp::kFilterBandPass, 125.0));
  CHECK_NEAR(low, -6.0, 0.2);
}

TEST(svf_bandpass_width_follows_q) {
  // The -3 dB points of the analog filter sit at w = sqrt(1 + 1/(4 Q^2)) -+ 1/(2 Q)
  // times the cutoff; mapped through the same warping they must measure -3 dB.
  const double fc = 2000.0;
  const double qs[] = {1.0, 4.0, 10.0};
  for (double q : qs) {
    const double root = std::sqrt(1.0 + 1.0 / (4.0 * q * q));
    const double edges[2] = {root - 0.5 / q, root + 0.5 / q};
    for (double w : edges) {
      const double f = std::atan(w * std::tan(kPiD * fc / kFs)) * kFs / kPiD;
      CHECK_NEAR(Db(MeasureGain(fc, q, wtp::kFilterBandPass, f)), -3.0103, 0.05);
    }
  }
}

TEST(svf_lowpass_response) {
  const double fc = 1000.0, q = 0.707;
  const double freqs[] = {50.0, 200.0, 1000.0, 2000.0, 4000.0, 8000.0};
  for (double f : freqs) {
    const double gain = MeasureGain(fc, q, wtp::kFilterLowPass, f);
    CHECK_NEAR(Db(gain), Db(ExpectedGain(fc, q, wtp::kFilterLowPass, f)), 0.05);
    testing::Note("low-pass 1 kHz, Q 0.707, tone at %5.0f Hz: %7.2f dB", f, Db(gain));
  }
  CHECK_NEAR(Db(MeasureGain(fc, q, wtp::kFilterLowPass, 50.0)), 0.0, 0.05);  // passes lows
  CHECK_NEAR(MeasureGain(fc, 6.0, wtp::kFilterLowPass, fc), 6.0, 0.05);      // gain Q at cutoff
  CHECK(Db(MeasureGain(fc, q, wtp::kFilterLowPass, 8000.0)) < -36.0);       // 12 dB per octave
}

TEST(svf_highpass_response) {
  const double fc = 1000.0, q = 0.707;
  const double freqs[] = {125.0, 250.0, 500.0, 1000.0, 4000.0, 12000.0};
  for (double f : freqs) {
    const double gain = MeasureGain(fc, q, wtp::kFilterHighPass, f);
    CHECK_NEAR(Db(gain), Db(ExpectedGain(fc, q, wtp::kFilterHighPass, f)), 0.05);
    testing::Note("high-pass 1 kHz, Q 0.707, tone at %5.0f Hz: %7.2f dB", f, Db(gain));
  }
  CHECK_NEAR(Db(MeasureGain(fc, q, wtp::kFilterHighPass, 12000.0)), 0.0, 0.05);  // passes highs
  const double slope = Db(MeasureGain(fc, q, wtp::kFilterHighPass, 125.0)) -
                       Db(MeasureGain(fc, q, wtp::kFilterHighPass, 250.0));
  CHECK_NEAR(slope, -12.0, 0.3);
}

TEST(svf_stays_bounded_when_cutoff_jumps_every_block) {
  // Highest resonance, cutoff thrown between the ends of its range each
  // block, driven by a full-scale square wave.
  Svf svf;
  const float k = 1.0f / wtp::kResoMaxQ;
  svf.Reset(wtp::SvfG(20.0f, 48000.0f), k);
  float buf[wtp::kBlockSize];
  double peak = 0.0;
  bool finite = true;
  uint32_t seed = 12345;
  for (int b = 0; b < 4000; ++b) {
    seed = seed * 1664525u + 1013904223u;
    const float hz = 20.0f * std::pow(1000.0f, static_cast<float>(seed >> 8) / 16777216.0f);
    for (int i = 0; i < wtp::kBlockSize; ++i) buf[i] = ((b * wtp::kBlockSize + i) / 55) % 2 ? 1.0f : -1.0f;
    svf.Process(buf, wtp::kBlockSize, wtp::SvfG(hz, 48000.0f), k, wtp::kFilterLowPass);
    for (float x : buf) {
      finite = finite && std::isfinite(x);
      peak = std::max(peak, static_cast<double>(std::fabs(x)));
    }
  }
  CHECK(finite);
  CHECK(peak < 100.0);
  testing::Note("Q 20, random cutoff 20 Hz..20 kHz every block, 4 s: peak output %.1f", peak);
}

TEST(svf_cutoff_limits) {
  // Outside 16 Hz .. 21 kHz the coefficient stops moving.
  CHECK_NEAR(wtp::SvfG(1.0f, 48000.0f), wtp::SvfG(16.0f, 48000.0f), 0.0);
  CHECK_NEAR(wtp::SvfG(30000.0f, 48000.0f), wtp::SvfG(21000.0f, 48000.0f), 0.0);
  CHECK_NEAR(wtp::SvfG(12000.0f, 48000.0f), 1.0, 1e-5);  // tan(pi / 4)
}
