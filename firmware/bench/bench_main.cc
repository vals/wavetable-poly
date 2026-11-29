// wtp_bench: how long the engine takes per 48-sample block on this computer.
//
// The figure that matters, the Daisy Seed's, cannot be had here: it has to be
// measured on the board (DESIGN.md section 7, "CPU estimate unmeasured").
// One block is 1 ms of audio, so on the Seed the budget is 1000 microseconds.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>

#include "../core/synth.h"
#include "../core/wavetable.h"

namespace {

using Clock = std::chrono::steady_clock;

struct Case {
  const char* name;
  int voices;       // notes held
  int max_voices;   // voice-count setting
  bool moving;      // WAVE and CUTOFF swept while measuring
};

struct Stats {
  double mean_us, median_us, p99_us, max_us;
};

Stats Measure(const wtp::WavetableBank& bank, const Case& c, int blocks, double* checksum) {
  std::unique_ptr<wtp::Synth> synth(new wtp::Synth);
  synth->Init(&bank);
  synth->settings().num_voices = c.max_voices;
  // Saw through the default band-pass, some resonance, reverb half up.
  float pot[wtp::kNumPots] = {0.5f, 0.6f, 0.3f, 0.1f, 0.5f, 1.0f, 0.4f, 0.7f, 0.5f};
  for (int p = 0; p < wtp::kNumPots; ++p) synth->SetPotAdc(p, pot[p]);
  float l[wtp::kBlockSize], r[wtp::kBlockSize];
  synth->Process(l, r);
  // Notes spread over four octaves, so the voices read different levels.
  const int notes[16] = {36, 43, 48, 55, 60, 64, 67, 72, 76, 79, 84, 40, 52, 58, 70, 88};
  for (int i = 0; i < c.voices; ++i) {
    synth->MidiByte(0x90);
    synth->MidiByte(static_cast<uint8_t>(notes[i]));
    synth->MidiByte(100);
  }
  for (int b = 0; b < 2000; ++b) synth->Process(l, r);  // settle and warm up

  std::vector<double> us(static_cast<size_t>(blocks));
  for (int b = 0; b < blocks; ++b) {
    if (c.moving) {
      const float t = static_cast<float>(b % 2000) / 2000.0f;
      const float tri = t < 0.5f ? 2.0f * t : 2.0f - 2.0f * t;
      synth->SetPotAdc(wtp::kPotWave, tri);
      synth->SetPotAdc(wtp::kPotCutoff, 0.3f + 0.5f * tri);
    }
    const Clock::time_point t0 = Clock::now();
    synth->Process(l, r);
    const Clock::time_point t1 = Clock::now();
    us[static_cast<size_t>(b)] = std::chrono::duration<double, std::micro>(t1 - t0).count();
    *checksum += l[0] + r[wtp::kBlockSize - 1];
  }
  if (synth->ActiveVoices() != c.voices) {
    std::fprintf(stderr, "wtp_bench: expected %d voices sounding, found %d\n", c.voices,
                 synth->ActiveVoices());
    std::exit(1);
  }
  Stats s;
  double sum = 0.0;
  for (double x : us) sum += x;
  s.mean_us = sum / blocks;
  std::sort(us.begin(), us.end());
  s.median_us = us[us.size() / 2];
  s.p99_us = us[us.size() * 99 / 100];
  s.max_us = us.back();
  return s;
}

}  // namespace

int main(int argc, char** argv) {
  const int blocks = argc > 1 ? std::atoi(argv[1]) : 20000;
  if (blocks < 100) {
    std::fprintf(stderr, "usage: wtp_bench [blocks to time, default 20000]\n");
    return 1;
  }

  std::vector<float> storage(wtp::kBuiltinStorageFloats);
  wtp::WavetableBank bank;
  const Clock::time_point t0 = Clock::now();
  {
    std::unique_ptr<wtp::WavetableBuilder> builder(new wtp::WavetableBuilder);
    bank.BuildBuiltins(storage.data(), builder.get());
  }
  const double build_ms =
      std::chrono::duration<double, std::milli>(Clock::now() - t0).count();

  const Case cases[] = {
      {"8 voices + reverb", 8, 8, false},
      {"8 voices + reverb, WAVE and CUTOFF moving", 8, 8, true},
      {"no voices (reverb and control work only)", 0, 8, false},
      {"16 voices + reverb", 16, 16, false},
  };

  std::printf("Wavetable Poly engine, time per %d-sample block (%d blocks timed per row)\n",
              wtp::kBlockSize, blocks);
  std::printf("compiler: %s\n\n", __VERSION__);
  std::printf("%-44s %9s %9s %9s %9s %12s\n", "", "mean us", "median", "99th pct", "worst",
              "x real time");
  double checksum = 0.0;
  for (const Case& c : cases) {
    const Stats s = Measure(bank, c, blocks, &checksum);
    std::printf("%-44s %9.2f %9.2f %9.2f %9.2f %12.0f\n", c.name, s.mean_us, s.median_us,
                s.p99_us, s.max_us, 1000.0 / s.mean_us);
  }
  std::printf("\nbuilding the %d built-in wavetable frames at start-up: %.0f ms\n",
              wtp::kBuiltinTotalFrames, build_ms);
  std::printf("engine state: %.0f kB; wavetable storage: %.1f MB\n",
              sizeof(wtp::Synth) / 1024.0, wtp::kBuiltinStorageFloats * 4 / 1048576.0);
  std::printf(
      "\nThese figures are for this computer. One block is 1 ms of audio, so on the\n"
      "Daisy Seed the budget is 1000 us per block. The Seed's own figure is not\n"
      "known: it has to be measured on the board.\n");
  return checksum == 12345.678 ? 2 : 0;  // keeps the audio from being optimised away
}
