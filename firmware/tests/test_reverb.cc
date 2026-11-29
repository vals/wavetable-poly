// The plate reverb: silence, decay rate, the two settings, stability.
#include <cmath>
#include <memory>
#include <vector>

#include "../core/reverb.h"
#include "helpers.h"
#include "test.h"

using wtp::PlateReverb;

namespace {

struct Tail {
  std::vector<float> l, r;
};

// Wet output for `seconds` after a single full-scale sample.
Tail Impulse(float size, float damping, double seconds) {
  std::unique_ptr<PlateReverb> reverb(new PlateReverb);
  reverb->Init();
  reverb->SetSize(size);
  reverb->SetDamping(damping);
  Tail tail;
  float in[wtp::kBlockSize] = {0.0f};
  float l[wtp::kBlockSize], r[wtp::kBlockSize];
  in[0] = 1.0f;
  const int blocks = static_cast<int>(seconds * 1000.0);
  for (int b = 0; b < blocks; ++b) {
    reverb->Process(in, in, l, r, wtp::kBlockSize);
    in[0] = 0.0f;
    tail.l.insert(tail.l.end(), l, l + wtp::kBlockSize);
    tail.r.insert(tail.r.end(), r, r + wtp::kBlockSize);
  }
  return tail;
}

double EnergyDb(const std::vector<float>& x, double from_s, double to_s) {
  const double rms = Rms(x, static_cast<size_t>(from_s * kFs), static_cast<size_t>(to_s * kFs));
  return 20.0 * std::log10(rms + 1e-30);
}

// Time to fall 60 dB, from the fall between two half-second windows.
double Rt60(const Tail& t, double a, double b) {
  const double fall = EnergyDb(t.l, a, a + 0.5) - EnergyDb(t.l, b, b + 0.5);
  return 60.0 * (b - a) / fall;
}

// What the loop gain alone predicts: four `decay` gains per trip.
double PredictedRt60(float size) {
  const double decay = 0.2 + 0.7 * size;
  const double loop_s = PlateReverb::LoopSamples() / kFs;
  return loop_s * 60.0 / (-20.0 * std::log10(decay * decay * decay * decay));
}

}  // namespace

TEST(reverb_silence_in_silence_out) {
  std::unique_ptr<PlateReverb> reverb(new PlateReverb);
  reverb->Init();
  const float in[wtp::kBlockSize] = {0.0f};
  float l[wtp::kBlockSize], r[wtp::kBlockSize];
  bool silent = true;
  for (int b = 0; b < 2000; ++b) {
    reverb->Process(in, in, l, r, wtp::kBlockSize);
    for (int i = 0; i < wtp::kBlockSize; ++i) silent = silent && l[i] == 0.0f && r[i] == 0.0f;
  }
  CHECK(silent);
}

TEST(reverb_decays_at_the_rate_its_loop_gain_predicts) {
  const float sizes[] = {0.25f, 0.5f, 0.75f};
  for (float size : sizes) {
    const double predicted = PredictedRt60(size);
    const Tail t = Impulse(size, 0.0f, predicted * 1.5 + 1.0);
    const double measured = Rt60(t, 0.3 * predicted, 1.2 * predicted);
    CHECK(measured > 0.7 * predicted && measured < 1.4 * predicted);
    testing::Note("size %.2f, no damping: 60 dB decay time %.2f s (loop gain predicts %.2f s)",
                  static_cast<double>(size), measured, predicted);
  }
}

TEST(reverb_size_lengthens_the_tail) {
  const double short_tail = Rt60(Impulse(0.1f, 0.0f, 3.0), 0.3, 1.0);
  const double mid_tail = Rt60(Impulse(0.5f, 0.0f, 5.0), 0.6, 2.5);
  const double long_tail = Rt60(Impulse(0.9f, 0.0f, 12.0), 2.0, 9.0);
  CHECK(short_tail < mid_tail);
  CHECK(mid_tail < long_tail);
  testing::Note("60 dB decay time: size 0.1 %.2f s, size 0.5 %.2f s, size 0.9 %.2f s", short_tail,
                mid_tail, long_tail);
}

TEST(reverb_damping_darkens_the_tail) {
  // Share of the tail's energy that is in its sample-to-sample changes: a
  // measure of how much treble is left.
  double brightness[2];
  const float dampings[2] = {0.0f, 1.0f};
  for (int i = 0; i < 2; ++i) {
    const Tail t = Impulse(0.6f, dampings[i], 4.0);
    double diff = 0.0, total = 0.0;
    for (size_t n = 48000; n < 96000; ++n) {
      const double d = static_cast<double>(t.l[n]) - t.l[n - 1];
      diff += d * d;
      total += static_cast<double>(t.l[n]) * t.l[n];
    }
    brightness[i] = diff / total;
  }
  CHECK(brightness[1] < 0.25 * brightness[0]);
  testing::Note("treble measure of the tail: %.3f with no damping, %.4f with full damping",
                brightness[0], brightness[1]);
}

TEST(reverb_is_stable_at_the_longest_setting) {
  std::unique_ptr<PlateReverb> reverb(new PlateReverb);
  reverb->Init();
  reverb->SetSize(1.0f);
  reverb->SetDamping(0.0f);
  float in[wtp::kBlockSize], l[wtp::kBlockSize], r[wtp::kBlockSize];
  uint32_t seed = 1;
  double peak = 0.0;
  bool finite = true;
  std::vector<float> out;
  for (int b = 0; b < 45000; ++b) {  // 10 s of full-scale noise, then 35 s of nothing
    for (int i = 0; i < wtp::kBlockSize; ++i) {
      seed = seed * 1664525u + 1013904223u;
      in[i] = b < 10000 ? static_cast<float>(seed >> 8) / 8388608.0f - 1.0f : 0.0f;
    }
    reverb->Process(in, in, l, r, wtp::kBlockSize);
    for (int i = 0; i < wtp::kBlockSize; ++i) {
      finite = finite && std::isfinite(l[i]) && std::isfinite(r[i]);
      peak = std::max(peak, static_cast<double>(std::max(std::fabs(l[i]), std::fabs(r[i]))));
    }
    out.insert(out.end(), l, l + wtp::kBlockSize);
  }
  CHECK(finite);
  CHECK(peak < 20.0);
  const double during = EnergyDb(out, 9.0, 10.0);
  const double after = EnergyDb(out, 44.0, 45.0);
  CHECK(after < during - 100.0);
  testing::Note("size 1.0, full-scale noise for 10 s: peak %.2f; 35 s later the tail is %.0f dB down",
                peak, during - after);
}

TEST(reverb_left_and_right_are_different) {
  const Tail t = Impulse(0.5f, 0.3f, 1.5);
  double lr = 0.0, ll = 0.0, rr = 0.0;
  for (size_t n = 9600; n < t.l.size(); ++n) {
    lr += static_cast<double>(t.l[n]) * t.r[n];
    ll += static_cast<double>(t.l[n]) * t.l[n];
    rr += static_cast<double>(t.r[n]) * t.r[n];
  }
  const double correlation = lr / std::sqrt(ll * rr);
  CHECK(std::fabs(correlation) < 0.3);
  CHECK(ll > 0.0 && rr > 0.0);
  testing::Note("correlation between left and right tails: %.3f", correlation);
}
