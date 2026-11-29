// Shared tools for the tests: an engine with knobs, and a few measurements.
#ifndef WTP_TESTS_HELPERS_H_
#define WTP_TESTS_HELPERS_H_

#include <cmath>
#include <complex>
#include <cstdint>
#include <memory>
#include <vector>

#include "../core/board.h"
#include "../core/synth.h"
#include "../harness/engine_host.h"

constexpr double kPiD = 3.14159265358979323846;
constexpr double kFs = 48000.0;

// The built-in wavetables, built once for all tests.
inline const wtp::WavetableBank& SharedBank() {
  static EngineHost host;
  return host.bank;
}

// A synth with its nine knobs, played through the stand-in for the analog
// stages: `left` and `right` hold the signal at the jacks.
// Starting patch: sine (BASIC, position 0), low-pass wide open, no key
// tracking, fastest attack, full sustain, no reverb.
struct Rig {
  std::unique_ptr<wtp::Synth> owned;
  wtp::Synth& synth;
  float pot[wtp::kNumPots];
  float cv_volts[wtp::kNumCvs];
  std::vector<float> left, right;

  Rig() : owned(new wtp::Synth), synth(*owned) {
    synth.Init(&SharedBank());
    const float start[wtp::kNumPots] = {0.0f, 1.0f, 0.0f, 0.0f, 0.5f, 1.0f, 0.2f, 0.5f, 0.0f};
    for (int p = 0; p < wtp::kNumPots; ++p) pot[p] = start[p];
    cv_volts[0] = cv_volts[1] = 0.0f;
    synth.settings().filter_mode = wtp::kFilterLowPass;
    synth.settings().key_tracking = 0.0f;
  }

  void Run(int blocks) {
    float l[wtp::kBlockSize], r[wtp::kBlockSize];
    for (int b = 0; b < blocks; ++b) {
      for (int p = 0; p < wtp::kNumPots; ++p) synth.SetPotAdc(p, pot[p]);
      for (int c = 0; c < wtp::kNumCvs; ++c) {
        synth.SetCvAdc(c, wtp::board::CvAdcFromVolts(cv_volts[c]));
      }
      synth.Process(l, r);
      for (int i = 0; i < wtp::kBlockSize; ++i) {
        left.push_back(wtp::board::JackFromCodec(l[i]));
        right.push_back(wtp::board::JackFromCodec(r[i]));
      }
    }
  }
  void RunSeconds(double s) { Run(static_cast<int>(s * 1000.0 + 0.5)); }
  void Clear() {
    left.clear();
    right.clear();
  }

  void Bytes(int a, int b, int c) {
    synth.MidiByte(static_cast<uint8_t>(a));
    synth.MidiByte(static_cast<uint8_t>(b));
    synth.MidiByte(static_cast<uint8_t>(c));
  }
  void NoteOn(int note, int velocity = 100, int channel = 0) {
    Bytes(0x90 | channel, note, velocity);
  }
  void NoteOff(int note, int channel = 0) { Bytes(0x80 | channel, note, 64); }
  void Controller(int number, int value) { Bytes(0xB0, number, value); }
  void Bend(int value) {  // -8192 .. 8191
    const int v = value + 8192;
    Bytes(0xE0, v & 0x7F, (v >> 7) & 0x7F);
  }
};

// Amplitude of the sinusoid of a known frequency in x[begin, end), by least
// squares.
inline double SineAmplitude(const std::vector<float>& x, size_t begin, size_t end,
                            double hz) {
  double ss = 0, sc = 0, cc = 0, xs = 0, xc = 0;
  for (size_t n = begin; n < end; ++n) {
    const double w = 2.0 * kPiD * hz * static_cast<double>(n) / kFs;
    const double s = std::sin(w), c = std::cos(w);
    ss += s * s;
    sc += s * c;
    cc += c * c;
    xs += x[n] * s;
    xc += x[n] * c;
  }
  const double det = ss * cc - sc * sc;
  const double a = (xs * cc - xc * sc) / det;
  const double b = (xc * ss - xs * sc) / det;
  return std::sqrt(a * a + b * b);
}

// Frequency from the upward zero crossings in x[begin, end).
inline double MeasureHz(const std::vector<float>& x, size_t begin, size_t end) {
  double first = -1, last = -1;
  int count = 0;
  for (size_t n = begin + 1; n < end; ++n) {
    if (x[n - 1] < 0.0f && x[n] >= 0.0f) {
      const double t = static_cast<double>(n - 1) +
                       static_cast<double>(-x[n - 1]) / static_cast<double>(x[n] - x[n - 1]);
      if (count == 0) first = t;
      last = t;
      ++count;
    }
  }
  return count < 2 ? 0.0 : (count - 1) / (last - first) * kFs;
}

inline double Rms(const std::vector<float>& x, size_t begin, size_t end) {
  double sum = 0;
  for (size_t n = begin; n < end; ++n) sum += static_cast<double>(x[n]) * x[n];
  return std::sqrt(sum / static_cast<double>(end - begin));
}

inline double MaxAbs(const std::vector<float>& x, size_t begin, size_t end) {
  double m = 0;
  for (size_t n = begin; n < end; ++n) m = std::max(m, static_cast<double>(std::fabs(x[n])));
  return m;
}

// Largest change from one sample to the next in x[begin, end).
inline double MaxStep(const std::vector<float>& x, size_t begin, size_t end) {
  double m = 0;
  for (size_t n = begin + 1; n < end; ++n) {
    m = std::max(m, static_cast<double>(std::fabs(x[n] - x[n - 1])));
  }
  return m;
}

// In-place FFT, length a power of two.
inline void Fft(std::vector<std::complex<double>>* data) {
  std::vector<std::complex<double>>& a = *data;
  const size_t n = a.size();
  for (size_t i = 1, j = 0; i < n; ++i) {
    size_t bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) std::swap(a[i], a[j]);
  }
  for (size_t len = 2; len <= n; len <<= 1) {
    const double ang = -2.0 * kPiD / static_cast<double>(len);
    const std::complex<double> wl(std::cos(ang), std::sin(ang));
    for (size_t i = 0; i < n; i += len) {
      std::complex<double> w(1.0, 0.0);
      for (size_t j = 0; j < len / 2; ++j) {
        const std::complex<double> u = a[i + j], v = a[i + j + len / 2] * w;
        a[i + j] = u + v;
        a[i + j + len / 2] = u - v;
        w *= wl;
      }
    }
  }
}

#endif  // WTP_TESTS_HELPERS_H_
