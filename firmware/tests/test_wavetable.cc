// Wavetable storage, band-limited levels, and the oscillator's two kinds of
// interpolation (between table samples, and between frames).
#include <cmath>
#include <complex>
#include <memory>
#include <vector>

#include "../core/oscillator.h"
#include "../core/wavetable.h"
#include "helpers.h"
#include "test.h"

using wtp::MorphPlan;
using wtp::Wavetable;

namespace {

// Amplitude of each harmonic of one stored cycle.
std::vector<double> Harmonics(const float* cycle, int size) {
  std::vector<std::complex<double>> x(static_cast<size_t>(size));
  for (int i = 0; i < size; ++i) x[static_cast<size_t>(i)] = cycle[i];
  Fft(&x);
  std::vector<double> amp(static_cast<size_t>(size / 2));
  for (int h = 0; h < size / 2; ++h) amp[static_cast<size_t>(h)] = 2.0 * std::abs(x[static_cast<size_t>(h)]) / size;
  return amp;
}

// What the oscillator should produce, worked out the slow way in double.
double Reference(const Wavetable& t, int level, double position, uint32_t phase) {
  int frame = static_cast<int>(position);
  if (frame > t.num_frames - 2) frame = t.num_frames - 2;
  if (frame < 0) frame = 0;
  const double mix = t.num_frames > 1 ? position - frame : 0.0;
  const int bits = wtp::LevelBits(level);
  const uint32_t idx = phase >> (32 - bits);
  const double frac = static_cast<double>(phase & ((1u << (32 - bits)) - 1)) /
                      static_cast<double>(1u << (32 - bits));
  const float* a = t.Level(frame, level);
  const float* b = t.Level(t.num_frames > 1 ? frame + 1 : frame, level);
  const double sa = a[idx] + frac * (static_cast<double>(a[idx + 1]) - a[idx]);
  const double sb = b[idx] + frac * (static_cast<double>(b[idx + 1]) - b[idx]);
  return sa + mix * (sb - sa);
}

uint32_t IncrementFor(double hz) {
  return static_cast<uint32_t>(hz / kFs * 4294967296.0);
}

// Renders a steady tone that repeats exactly every 4096 samples and returns
// the power of everything that is not one of its harmonics, in dB relative to
// the harmonics. level < 0 picks the level the engine would pick.
double NonHarmonicDb(const Wavetable& t, float position, int cycles, int level,
                     int* level_used) {
  const uint32_t inc = static_cast<uint32_t>(cycles) << 20;
  if (level < 0) level = wtp::LevelForIncrement(inc);
  if (level_used) *level_used = level;
  MorphPlan plan;
  plan.Build(position, position, t.num_frames);
  std::vector<std::complex<double>> x;
  uint32_t phase = 0;
  float buf[wtp::kBlockSize];
  while (x.size() < 4096) {
    wtp::RenderOscillator(t, plan, level, &phase, inc, 0, buf);
    for (float s : buf) x.push_back(s);
  }
  x.resize(4096);
  Fft(&x);
  double harmonic = 0.0, other = 0.0;
  for (int k = 0; k <= 2048; ++k) {
    const double p = std::norm(x[static_cast<size_t>(k)]);
    if (k > 0 && k % cycles == 0) {
      harmonic += p;
    } else {
      other += p;
    }
  }
  return 10.0 * std::log10(other / harmonic + 1e-30);
}

}  // namespace

TEST(table_level_layout) {
  const int bits[wtp::kNumLevels] = {11, 11, 11, 11, 10, 9, 8, 8, 8, 8, 8};
  const int harmonics[wtp::kNumLevels] = {1023, 512, 256, 128, 64, 32, 16, 8, 4, 2, 1};
  int offset = 0;
  for (int k = 0; k < wtp::kNumLevels; ++k) {
    CHECK_EQ(wtp::LevelBits(k), bits[k]);
    CHECK_EQ(wtp::LevelHarmonics(k), harmonics[k]);
    CHECK_EQ(wtp::kLevelOffsets[k], offset);
    offset += (1 << bits[k]) + 1;
  }
  CHECK_EQ(wtp::kFrameStride, offset);
  CHECK_EQ(wtp::kFrameStride, 11019);
  testing::Note("one frame with all its levels: %d floats; a 64-frame table: %.1f MB",
                wtp::kFrameStride, 64.0 * wtp::kFrameStride * 4 / 1e6);
}

TEST(table_level_chosen_is_the_lowest_without_aliasing) {
  // Every MIDI note, also bent two semitones each way.
  for (int note = 0; note < 128; ++note) {
    for (int bend = -2; bend <= 2; bend += 2) {
      const double hz = 440.0 * std::pow(2.0, (note + bend - 69) / 12.0);
      const uint32_t inc = IncrementFor(hz);
      const int level = wtp::LevelForIncrement(inc);
      const double cycles_per_sample = inc / 4294967296.0;
      // Highest harmonic kept stays below half the sample rate...
      CHECK(wtp::LevelHarmonics(level) * cycles_per_sample < 0.5);
      // ...and the level below would not.
      if (level > 0) CHECK((wtp::kMaxHarmonics >> (level - 1)) * cycles_per_sample >= 0.5);
    }
  }
  CHECK_EQ(wtp::LevelForIncrement(IncrementFor(20.0)), 0);
  CHECK_EQ(wtp::LevelForIncrement(IncrementFor(440.0)), 5);   // 32 harmonics, to 14 kHz
  CHECK_EQ(wtp::LevelForIncrement(IncrementFor(14000.0)), 10);
  CHECK_EQ(wtp::LevelForIncrement(1), 0);
  CHECK_EQ(wtp::LevelForIncrement(0xFFFFFFFFu), 10);
}

TEST(table_sine_frame_is_a_sine_at_every_level) {
  const Wavetable& t = SharedBank().table(0);
  double worst = 0.0;
  for (int k = 0; k < wtp::kNumLevels; ++k) {
    const int n = wtp::LevelSize(k);
    const float* x = t.Level(0, k);
    for (int i = 0; i < n; ++i) {
      worst = std::max(worst, std::fabs(x[i] - std::sin(2.0 * kPiD * i / n)));
    }
    CHECK_NEAR(x[n], x[0], 0.0);  // the extra sample repeats the first
  }
  CHECK(worst < 2e-5);
  testing::Note("stored sine against sin(): largest difference %.2g", worst);
}

TEST(table_levels_keep_low_harmonics_and_drop_high_ones) {
  const Wavetable& t = SharedBank().table(0);
  const int saw = 2;
  const std::vector<double> full = Harmonics(t.Level(saw, 0), wtp::LevelSize(0));
  // The full-bandwidth saw: harmonic h has 1/h of the fundamental.
  const int probe[] = {2, 3, 10, 100, 1000};
  for (int h : probe) CHECK_NEAR(full[static_cast<size_t>(h)] * h / full[1], 1.0, 1e-3);

  double worst_kept = 0.0, worst_dropped = 0.0;
  for (int k = 0; k < wtp::kNumLevels; ++k) {
    const int n = wtp::LevelSize(k);
    const int keep = wtp::LevelHarmonics(k);
    const std::vector<double> amp = Harmonics(t.Level(saw, k), n);
    for (int h = 1; h < n / 2; ++h) {
      if (h <= keep) {
        worst_kept = std::max(worst_kept, std::fabs(amp[static_cast<size_t>(h)] - full[static_cast<size_t>(h)]));
      } else {
        worst_dropped = std::max(worst_dropped, amp[static_cast<size_t>(h)]);
      }
    }
  }
  CHECK(worst_kept < 2e-5);
  CHECK(worst_dropped < 2e-5);
  testing::Note("saw, all 11 levels: kept harmonics within %.1g of the full table, "
                "dropped ones below %.1g (%.0f dB)",
                worst_kept, worst_dropped, 20.0 * std::log10(worst_dropped + 1e-12));
}

TEST(table_built_from_a_sampled_cycle) {
  std::vector<float> cycle(wtp::kFrameSize);
  std::vector<double> ac(wtp::kFrameSize);  // the same without its DC offset
  double peak = 0.0;
  for (int i = 0; i < wtp::kFrameSize; ++i) {
    const double x = 2.0 * kPiD * i / wtp::kFrameSize;
    ac[static_cast<size_t>(i)] = 0.8 * std::sin(x) + 0.4 * std::cos(3 * x) - 0.2 * std::sin(50 * x + 0.7);
    cycle[static_cast<size_t>(i)] = static_cast<float>(0.3 + ac[static_cast<size_t>(i)]);
    peak = std::max(peak, std::fabs(ac[static_cast<size_t>(i)]));
  }
  std::vector<float> storage(wtp::kFrameStride);
  std::unique_ptr<wtp::WavetableBuilder> builder(new wtp::WavetableBuilder);
  builder->Begin(storage.data(), 1);
  CHECK(builder->AddFrameFromCycle(cycle.data()));
  CHECK(!builder->AddFrameFromCycle(cycle.data()));  // the storage holds one frame
  CHECK_EQ(builder->num_frames(), 1);
  const Wavetable t = {"TEST", 1, storage.data()};

  // Level 0: the cycle itself, DC removed, peak scaled to 1.
  double worst = 0.0;
  for (int i = 0; i < wtp::kFrameSize; ++i) {
    worst = std::max(worst, std::fabs(t.Level(0, 0)[i] - ac[static_cast<size_t>(i)] / peak));
  }
  CHECK(worst < 2e-5);
  // Level 6 keeps 16 harmonics in 256 samples: the 50th harmonic is gone, the
  // rest is unchanged.
  worst = 0.0;
  for (int i = 0; i < 256; ++i) {
    const double x = 2.0 * kPiD * i / 256;
    const double expected = (0.8 * std::sin(x) + 0.4 * std::cos(3 * x)) / peak;
    worst = std::max(worst, std::fabs(t.Level(0, 6)[i] - expected));
  }
  CHECK(worst < 2e-5);
}

TEST(tables_built_in) {
  const wtp::WavetableBank& bank = SharedBank();
  CHECK_EQ(bank.num_tables(), 4);
  const int frames[4] = {5, 32, 64, 5};
  for (int ti = 0; ti < bank.num_tables(); ++ti) {
    const Wavetable& t = bank.table(ti);
    CHECK_EQ(t.num_frames, frames[ti]);
    for (int f = 0; f < t.num_frames; ++f) {
      for (int k = 0; k < wtp::kNumLevels; ++k) {
        const int n = wtp::LevelSize(k);
        const float* x = t.Level(f, k);
        double peak = 0.0, sum = 0.0;
        bool finite = true;
        for (int i = 0; i < n; ++i) {
          finite = finite && std::isfinite(x[i]);
          peak = std::max(peak, static_cast<double>(std::fabs(x[i])));
          sum += x[i];
        }
        CHECK(finite);
        CHECK(std::fabs(sum / n) < 1e-4);         // no DC
        if (k == 0) CHECK_NEAR(peak, 1.0, 1e-4);  // full-bandwidth cycle peaks at 1
        CHECK(peak < 1.3);
      }
    }
  }
}

TEST(osc_interpolates_between_table_samples) {
  const Wavetable& t = SharedBank().table(0);
  const float* saw = t.Level(2, 0);
  MorphPlan plan;
  plan.Build(2.0f, 2.0f, t.num_frames);
  float out[wtp::kBlockSize];

  uint32_t phase = (700u << 21) + (1u << 20);  // half way between samples 700 and 701
  wtp::RenderOscillator(t, plan, 0, &phase, 0, 0, out);
  CHECK_NEAR(out[0], 0.5 * (static_cast<double>(saw[700]) + saw[701]), 1e-7);
  CHECK_NEAR(out[47], out[0], 0.0);

  phase = (700u << 21) + (1u << 19);  // a quarter of the way
  wtp::RenderOscillator(t, plan, 0, &phase, 0, 0, out);
  CHECK_NEAR(out[0], saw[700] + 0.25 * (static_cast<double>(saw[701]) - saw[700]), 1e-7);

  phase = (2047u << 21) + (1u << 20);  // between the last sample and the first
  wtp::RenderOscillator(t, plan, 0, &phase, 0, 0, out);
  CHECK_NEAR(out[0], 0.5 * (static_cast<double>(saw[2047]) + saw[0]), 1e-7);

  phase = 700u << 21;  // exactly on a sample
  wtp::RenderOscillator(t, plan, 0, &phase, 0, 0, out);
  CHECK_NEAR(out[0], saw[700], 0.0);
}

TEST(osc_sine_is_accurate_at_any_pitch) {
  const Wavetable& t = SharedBank().table(0);
  MorphPlan plan;
  plan.Build(0.0f, 0.0f, t.num_frames);
  const double freqs[] = {27.5, 440.0, 4186.0, 12543.9};
  for (double hz : freqs) {
    const uint32_t inc = IncrementFor(hz);
    const int level = wtp::LevelForIncrement(inc);
    uint32_t phase = 0;
    uint32_t ref_phase = 0;
    float out[wtp::kBlockSize];
    double worst = 0.0;
    for (int b = 0; b < 20; ++b) {
      wtp::RenderOscillator(t, plan, level, &phase, inc, 0, out);
      for (int i = 0; i < wtp::kBlockSize; ++i) {
        worst = std::max(worst, std::fabs(out[i] - std::sin(2.0 * kPiD * ref_phase / 4294967296.0)));
        ref_phase += inc;
      }
    }
    CHECK_EQ(phase, ref_phase);
    // The error of straight-line interpolation in a table of this size, plus
    // rounding.
    const double step = 2.0 * kPiD / wtp::LevelSize(level);
    CHECK(worst < step * step / 8.0 * 1.05 + 5e-6);
    testing::Note("sine at %8.1f Hz (level %2d, %4d samples): largest error %.2g (%.0f dB)", hz,
                  level, wtp::LevelSize(level), worst, 20.0 * std::log10(worst));
  }
}

TEST(osc_crossfades_the_two_nearest_frames) {
  const Wavetable& t = SharedBank().table(0);  // sine, triangle, saw, square, pulse
  const uint32_t inc = IncrementFor(97.3);
  const int level = wtp::LevelForIncrement(inc);
  const float positions[] = {0.0f, 0.5f, 1.25f, 2.0f, 2.5f, 3.75f, 4.0f};
  for (float position : positions) {
    MorphPlan plan;
    plan.Build(position, position, t.num_frames);
    uint32_t phase = 0x12345678u;
    uint32_t ref_phase = phase;
    float out[wtp::kBlockSize];
    double worst = 0.0;
    for (int b = 0; b < 12; ++b) {
      wtp::RenderOscillator(t, plan, level, &phase, inc, 0, out);
      for (int i = 0; i < wtp::kBlockSize; ++i) {
        worst = std::max(worst, std::fabs(out[i] - Reference(t, level, position, ref_phase)));
        ref_phase += inc;
      }
    }
    CHECK(worst < 2e-6);
  }
  // Half way between saw and square is the average of the two.
  MorphPlan plan;
  plan.Build(2.5f, 2.5f, t.num_frames);
  uint32_t phase = 300u << 21;
  float out[wtp::kBlockSize];
  wtp::RenderOscillator(t, plan, 0, &phase, 0, 0, out);
  CHECK_NEAR(out[0], 0.5 * (static_cast<double>(t.Level(2, 0)[300]) + t.Level(3, 0)[300]), 1e-7);
  // The top of the table is the last frame alone.
  plan.Build(4.0f, 4.0f, t.num_frames);
  phase = 300u << 21;
  wtp::RenderOscillator(t, plan, 0, &phase, 0, 0, out);
  CHECK_NEAR(out[0], t.Level(4, 0)[300], 1e-7);
}

TEST(morph_plan_splits_a_block_at_frame_boundaries) {
  MorphPlan p;
  p.Build(0.2f, 0.2f, 5);  // not moving
  CHECK_EQ(p.num, 1);
  CHECK_EQ(p.seg[0].count, 48);
  CHECK_EQ(p.seg[0].frame, 0);
  CHECK_NEAR(p.seg[0].mix, 0.2, 1e-6);
  CHECK_NEAR(p.seg[0].mix_step, 0.0, 0.0);

  p.Build(1.9f, 2.15f, 5);  // upwards across frame 2
  CHECK_EQ(p.num, 2);
  CHECK_EQ(p.seg[0].frame, 1);
  CHECK_EQ(p.seg[0].count, 19);
  CHECK_EQ(p.seg[1].frame, 2);
  CHECK_EQ(p.seg[1].count, 29);
  CHECK_NEAR(p.seg[0].mix, 0.9 + 0.25 / 48, 1e-5);
  CHECK_NEAR(p.seg[1].mix, 20 * 0.25 / 48 - 0.1, 1e-5);
  // The last sample of the block is exactly at the end position.
  CHECK_NEAR(p.seg[1].frame + p.seg[1].mix + 28 * p.seg[1].mix_step, 2.15, 1e-5);

  p.Build(2.15f, 1.9f, 5);  // and back down
  CHECK_EQ(p.num, 2);
  CHECK_EQ(p.seg[0].frame, 2);
  CHECK_EQ(p.seg[0].count, 28);
  CHECK_EQ(p.seg[1].frame, 1);
  CHECK_EQ(p.seg[1].count, 20);

  p.Build(0.5f, 60.5f, 64);  // a very fast sweep: a new pair almost every sample
  int total = 0;
  for (int s = 0; s < p.num; ++s) {
    total += p.seg[s].count;
    CHECK(p.seg[s].mix >= 0.0f && p.seg[s].mix <= 1.0f);
    CHECK(p.seg[s].frame >= 0 && p.seg[s].frame <= 62);
    if (s > 0) CHECK(p.seg[s].frame > p.seg[s - 1].frame);
  }
  CHECK_EQ(total, 48);
  CHECK(p.num > 40);

  p.Build(-1.0f, 99.0f, 5);  // out of range: held to 0 .. 4
  CHECK_EQ(p.seg[p.num - 1].frame, 3);
  CHECK_NEAR(p.seg[p.num - 1].mix + (p.seg[p.num - 1].count - 1) * p.seg[p.num - 1].mix_step,
             1.0, 1e-5);

  p.Build(0.0f, 0.0f, 1);  // a table with a single frame
  CHECK_EQ(p.num, 1);
  CHECK_EQ(p.seg[0].frame, 0);
  CHECK_NEAR(p.seg[0].mix, 0.0, 0.0);
}

TEST(osc_moving_position_follows_a_straight_line) {
  // The position crosses from triangle/saw into saw/square inside one block.
  const Wavetable& t = SharedBank().table(0);
  const uint32_t inc = IncrementFor(440.0);
  const int level = wtp::LevelForIncrement(inc);
  MorphPlan plan;
  plan.Build(1.9f, 2.15f, t.num_frames);
  uint32_t phase = 12345678u;
  uint32_t ref_phase = phase;
  float out[wtp::kBlockSize];
  wtp::RenderOscillator(t, plan, level, &phase, inc, 0, out);
  double worst = 0.0;
  for (int i = 0; i < wtp::kBlockSize; ++i) {
    const double position = 1.9 + 0.25 * (i + 1) / 48.0;
    worst = std::max(worst, std::fabs(out[i] - Reference(t, level, position, ref_phase)));
    ref_phase += inc;
  }
  CHECK(worst < 5e-6);
}

TEST(osc_pitch_glide_within_a_block) {
  const Wavetable& t = SharedBank().table(0);
  MorphPlan plan;
  plan.Build(0.0f, 0.0f, t.num_frames);
  const uint32_t from = IncrementFor(440.0), to = IncrementFor(660.0);
  const int32_t step = static_cast<int32_t>(to - from) / wtp::kBlockSize;
  uint32_t phase = 0;
  float out[wtp::kBlockSize];
  wtp::RenderOscillator(t, plan, wtp::LevelForIncrement(to), &phase, from, step, out);
  // The phase has advanced by the sum of the 48 increments.
  uint32_t expected = 0, inc = from;
  for (int i = 0; i < wtp::kBlockSize; ++i) {
    expected += inc;
    inc += static_cast<uint32_t>(step);
  }
  CHECK_EQ(phase, expected);
}

TEST(osc_no_aliasing) {
  const wtp::WavetableBank& bank = SharedBank();
  struct Case {
    int table;
    float position;
    const char* what;
    int cycles;  // per 4096 samples: the pitch is cycles * 11.72 Hz
  };
  const Case cases[] = {
      {0, 2.0f, "saw", 37},     {0, 2.0f, "saw", 129},     {0, 2.0f, "saw", 181},
      {0, 2.0f, "saw", 255},    {0, 2.0f, "saw", 1021},    {0, 3.0f, "square", 181},
      {0, 4.0f, "pulse", 181},  {2, 63.0f, "sweep, top frame", 37},
      {2, 63.0f, "sweep, top frame", 181},
  };
  for (const Case& c : cases) {
    int level = 0;
    const double db = NonHarmonicDb(bank.table(c.table), c.position, c.cycles, -1, &level);
    CHECK(db < -60.0);
    testing::Note("%-17s %7.1f Hz, level %2d: everything that is not a harmonic %6.1f dB", c.what,
                  c.cycles * kFs / 4096.0, level, db);
  }
  // The same measurement reading the full-bandwidth level, as an oscillator
  // without band-limited levels would: this is what the levels prevent.
  const double naive = NonHarmonicDb(bank.table(0), 2.0f, 181, 0, nullptr);
  CHECK(naive > -40.0);
  testing::Note("saw at 2121.1 Hz read from level 0 instead (no band-limiting): %6.1f dB", naive);
}
