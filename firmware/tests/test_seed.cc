// The parts of the Daisy Seed layer (../seed) that use no hardware library:
// the display frame copy, and what the bare-Seed demo plays. Everything else
// in ../seed needs a Seed and is not tested here.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>

#include "../core/display.h"
#include "../core/synth.h"
#include "../seed/demo_sequence.h"
#include "../seed/frame_copy.h"
#include "helpers.h"
#include "test.h"

using namespace wtp;

namespace {

// How libDaisy's SSD130x and SH1106 drivers address their frame buffer
// (third_party/libDaisy/src/dev/oled_ssd130x.h, DrawPixel).
bool DriverPixel(const uint8_t* buffer, int x, int y) {
  return (buffer[x + (y / 8) * 128] >> (y % 8)) & 1;
}

DisplayState SomeScreen() {
  DisplayState s;
  s.table = &SharedBank().table(3);
  s.frame_position = 1.3f;
  s.voice_mask = 0x25;
  s.num_voices = 8;
  s.overlay_pot = kPotCutoff;
  s.values = ParamValues();
  s.values.cutoff_hz = 1250.0f;
  return s;
}

}  // namespace

TEST(seed_frame_copy_is_the_drivers_pixel_layout) {
  CHECK_EQ(wtp_seed::kFrameBytes, 1024);
  Frame frame;
  DrawMainScreen(SomeScreen(), &frame);
  frame.SetPixel(0, 0);
  frame.SetPixel(127, 63);
  CHECK(frame.LitPixels() > 200);

  uint8_t buffer[wtp_seed::kFrameBytes];
  std::memset(buffer, 0xAA, sizeof(buffer));
  wtp_seed::CopyFrame(frame, false, buffer);
  int wrong = 0;
  for (int y = 0; y < kDisplayHeight; ++y) {
    for (int x = 0; x < kDisplayWidth; ++x) {
      if (DriverPixel(buffer, x, y) != frame.GetPixel(x, y)) ++wrong;
    }
  }
  CHECK_EQ(wrong, 0);
}

TEST(seed_frame_copy_half_turn) {
  Frame frame;
  DrawMainScreen(SomeScreen(), &frame);
  frame.SetPixel(0, 0);  // top left, to end up bottom right

  uint8_t turned[wtp_seed::kFrameBytes];
  std::memset(turned, 0xAA, sizeof(turned));
  wtp_seed::CopyFrame(frame, true, turned);
  CHECK(DriverPixel(turned, 127, 63));
  int wrong = 0;
  for (int y = 0; y < kDisplayHeight; ++y) {
    for (int x = 0; x < kDisplayWidth; ++x) {
      if (DriverPixel(turned, x, y) != frame.GetPixel(127 - x, 63 - y)) ++wrong;
    }
  }
  CHECK_EQ(wrong, 0);
}

TEST(seed_demo_sequence_uses_eight_voices_and_every_table) {
  std::unique_ptr<Synth> owned(new Synth);
  Synth& synth = *owned;
  const int tables = SharedBank().num_tables();
  synth.Init(&SharedBank());
  wtp_seed::DemoSequence sequence;
  sequence.Start(&synth, tables);

  float l[kBlockSize], r[kBlockSize];
  // Once round every table, and the first one again.
  for (int loop = 0; loop <= tables; ++loop) {
    float peak = 0.0f;
    double squares = 0.0;
    int most_voices = 0;
    for (uint32_t block = 0; block < wtp_seed::demo::kLoopBlocks; ++block) {
      const int table_before = synth.settings().table;
      sequence.Tick();
      if (synth.settings().table != table_before) {
        // The table only changes while nothing sounds, so it cannot click.
        CHECK_EQ(synth.ActiveVoices(), 0);
        CHECK_EQ(synth.settings().table, (table_before + 1) % tables);
      }
      // The table in use is the same all the way through a loop's notes.
      if (block == wtp_seed::demo::kLoopBlocks / 2) {
        CHECK_EQ(synth.settings().table, loop % tables);
      }
      synth.Process(l, r);
      for (int i = 0; i < kBlockSize; ++i) {
        peak = std::max(peak, std::max(std::fabs(l[i]), std::fabs(r[i])));
        squares += static_cast<double>(l[i]) * l[i] + static_cast<double>(r[i]) * r[i];
      }
      most_voices = std::max(most_voices, synth.ActiveVoices());
    }
    const double rms =
        std::sqrt(squares / (2.0 * kBlockSize * wtp_seed::demo::kLoopBlocks));
    CHECK_EQ(most_voices, 8);
    CHECK(peak < 0.9f);   // clear of full scale
    CHECK(peak > 0.1f);   // and not faint
    CHECK(rms > 0.01);
    testing::Note("table %-6s peak %5.1f dBFS, RMS %5.1f dBFS, up to %d voices",
                  SharedBank().table(loop % tables).name,
                  20.0 * std::log10(static_cast<double>(peak)), 20.0 * std::log10(rms),
                  most_voices);
  }
  CHECK_EQ(synth.clipped_samples(), 0);
}
