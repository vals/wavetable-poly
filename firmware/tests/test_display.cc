// The 128x64 one-bit display picture.
#include <cstring>
#include <string>

#include "../core/display.h"
#include "../core/font5x7.h"
#include "helpers.h"
#include "test.h"

using namespace wtp;

namespace {

DisplayState State(int table, float frame_position) {
  DisplayState s;
  s.table = &SharedBank().table(table);
  s.frame_position = frame_position;
  s.voice_mask = 0;
  s.num_voices = 8;
  s.overlay_pot = -1;
  s.values = ParamValues();
  return s;
}

// Topmost and bottommost lit rows of a column inside the waveform area.
void ColumnSpan(const Frame& f, int x, int* top, int* bottom) {
  *top = -1;
  *bottom = -1;
  for (int y = kWaveTop - 2; y <= kWaveBottom; ++y) {
    if (f.GetPixel(x, y) && y != kWaveCentre) {
      if (*top < 0) *top = y;
      *bottom = y;
    }
  }
}

std::string Format(int pot, const ParamValues& v) {
  char text[24];
  FormatPot(pot, v, text);
  return text;
}

}  // namespace

TEST(frame_is_128_by_64_in_controller_page_layout) {
  Frame f;
  CHECK_EQ(Frame::kPages, 8);
  CHECK_EQ(f.LitPixels(), 0);
  f.SetPixel(0, 0);
  CHECK_EQ(f.page(0)[0], 0x01);  // bit 0 is the top row of a page
  f.SetPixel(127, 63);
  CHECK_EQ(f.page(7)[127], 0x80);
  f.SetPixel(5, 9);
  CHECK_EQ(f.page(1)[5], 0x02);
  CHECK(f.GetPixel(5, 9) && f.GetPixel(0, 0) && f.GetPixel(127, 63));
  CHECK(!f.GetPixel(6, 9));
  f.SetPixel(128, 0);  // outside: ignored
  f.SetPixel(0, 64);
  f.SetPixel(-1, -1);
  CHECK_EQ(f.LitPixels(), 3);
  f.SetPixel(5, 9, false);
  CHECK_EQ(f.LitPixels(), 2);
}

TEST(font_draws_characters) {
  Frame f;
  const int end = f.DrawText(10, 20, "A");
  CHECK_EQ(end, 16);
  const char* expected[7] = {".###.", "#...#", "#...#", "#...#", "#####", "#...#", "#...#"};
  for (int row = 0; row < 7; ++row) {
    for (int col = 0; col < 5; ++col) {
      CHECK(f.GetPixel(10 + col, 20 + row) == (expected[row][col] == '#'));
    }
  }
  CHECK_EQ(Frame::TextWidth("CUTOFF"), 35);
  CHECK_EQ(Frame::TextWidth(""), 0);
  // Every character from '!' to 'z' has a shape.
  for (int c = '!'; c <= 'z'; ++c) {
    int bits = 0;
    for (int col = 0; col < 5; ++col) bits |= kFont5x7[c - kFontFirst][col];
    CHECK(bits != 0);
  }
}

TEST(display_draws_a_dot_per_sounding_voice) {
  DisplayState s = State(0, 0.0f);
  s.voice_mask = 0x25;  // voices 0, 2 and 5
  Frame f;
  DrawMainScreen(s, &f);
  for (int v = 0; v < 8; ++v) {
    const bool lit = f.GetPixel(VoiceDotX(v, 8) + 1, kVoiceDotY + 1);
    CHECK(lit == ((s.voice_mask >> v) & 1));
  }
  // Sixteen voices fit as well, clear of an 8-letter table name.
  s.num_voices = 16;
  s.voice_mask = 0xFFFF;
  DrawMainScreen(s, &f);
  for (int v = 0; v < 16; ++v) CHECK(f.GetPixel(VoiceDotX(v, 16) + 1, kVoiceDotY + 1));
  CHECK(VoiceDotX(0, 16) > 8 * 6);
}

TEST(display_draws_the_table_name) {
  Frame with_name, reference;
  DrawMainScreen(State(1, 0.0f), &with_name);
  reference.DrawText(0, 0, "PULSE");
  for (int y = 0; y < 7; ++y) {
    for (int x = 0; x < 30; ++x) CHECK(with_name.GetPixel(x, y) == reference.GetPixel(x, y));
  }
}

TEST(display_draws_the_current_cycle) {
  Frame f;
  int top, bottom;

  // Sine: zero at the left edge, peak a quarter of the way across, trough at
  // three quarters.
  DrawMainScreen(State(0, 0.0f), &f);
  ColumnSpan(f, 32, &top, &bottom);
  CHECK(top >= kWaveTop && top <= kWaveTop + 1);
  ColumnSpan(f, 96, &top, &bottom);
  CHECK(bottom >= kWaveBottom - 1 && bottom <= kWaveBottom);
  ColumnSpan(f, 64, &top, &bottom);
  CHECK(top >= kWaveCentre - 2 && bottom <= kWaveCentre + 2);
  // Every column carries part of the trace.
  for (int x = 0; x < kDisplayWidth; ++x) {
    int lit = 0;
    for (int y = kWaveTop - 2; y <= kWaveBottom; ++y) lit += f.GetPixel(x, y) ? 1 : 0;
    CHECK(lit >= 1);
  }

  // Square: high for the first half, low for the second, an edge between.
  DrawMainScreen(State(0, 3.0f), &f);
  for (int x = 8; x < 56; x += 8) {
    ColumnSpan(f, x, &top, &bottom);
    CHECK(top >= kWaveTop - 2 && bottom <= kWaveTop + 6);
  }
  for (int x = 72; x < 120; x += 8) {
    ColumnSpan(f, x, &top, &bottom);
    CHECK(top >= kWaveBottom - 6 && bottom <= kWaveBottom);
  }
  ColumnSpan(f, 63, &top, &bottom);  // the falling edge spans the height
  int edge_top = top, edge_bottom = bottom;
  ColumnSpan(f, 64, &top, &bottom);
  if (top >= 0 && top < edge_top) edge_top = top;
  if (bottom > edge_bottom) edge_bottom = bottom;
  CHECK(edge_bottom - edge_top > 40);
}

TEST(display_changes_as_the_position_moves) {
  Frame a, b, c;
  DrawMainScreen(State(0, 0.0f), &a);   // sine
  DrawMainScreen(State(0, 0.5f), &b);   // between sine and triangle
  DrawMainScreen(State(0, 2.0f), &c);   // saw
  int ab = 0, ac = 0;
  for (int y = 0; y < kDisplayHeight; ++y) {
    for (int x = 0; x < kDisplayWidth; ++x) {
      ab += a.GetPixel(x, y) != b.GetPixel(x, y) ? 1 : 0;
      ac += a.GetPixel(x, y) != c.GetPixel(x, y) ? 1 : 0;
    }
  }
  CHECK(ab > 10);
  CHECK(ac > ab);
}

TEST(display_overlay_follows_knob_turns) {
  Rig r;
  DisplayState s;
  r.Run(20);
  r.synth.GetDisplayState(&s);
  CHECK_EQ(s.overlay_pot, -1);  // nothing at power-up, wherever the knobs are

  r.pot[kPotCutoff] = 0.5f;  // CUTOFF turned
  r.Run(30);
  r.synth.GetDisplayState(&s);
  CHECK_EQ(s.overlay_pot, kPotCutoff);
  Frame with, without;
  DrawMainScreen(s, &with);
  s.overlay_pot = -1;
  DrawMainScreen(s, &without);
  // The box: a frame line across, cleared inside, with text.
  int border = 0;
  for (int x = 0; x < kDisplayWidth; ++x) border += with.GetPixel(x, kOverlayY) ? 1 : 0;
  CHECK(border > 60);
  int differing = 0;
  for (int y = kOverlayY; y < kOverlayY + kOverlayH; ++y) {
    for (int x = 0; x < kDisplayWidth; ++x) {
      differing += with.GetPixel(x, y) != without.GetPixel(x, y) ? 1 : 0;
    }
  }
  CHECK(differing > 100);
  for (int y = 0; y < kOverlayY - 1; ++y) {  // nothing above the box changes
    for (int x = 0; x < kDisplayWidth; ++x) CHECK(with.GetPixel(x, y) == without.GetPixel(x, y));
  }

  r.pot[kPotReverb] = 0.6f;  // another knob takes over
  r.Run(30);
  r.synth.GetDisplayState(&s);
  CHECK_EQ(s.overlay_pot, kPotReverb);

  r.RunSeconds(kOverlayHoldS + 0.3);  // and it goes away
  r.synth.GetDisplayState(&s);
  CHECK_EQ(s.overlay_pot, -1);

  r.pot[kPotReverb] += 0.004f;  // jitter smaller than the threshold: no overlay
  r.Run(50);
  r.synth.GetDisplayState(&s);
  CHECK_EQ(s.overlay_pot, -1);
}

TEST(display_formats_knob_values) {
  ParamValues v = ParamValues();
  v.position = 0.37f;
  CHECK(Format(kPotWave, v) == "WAVE 37%");
  v.cutoff_hz = 440.0f;
  CHECK(Format(kPotCutoff, v) == "CUTOFF 440Hz");
  v.cutoff_hz = 1250.0f;
  CHECK(Format(kPotCutoff, v) == "CUTOFF 1.25kHz");
  v.cutoff_hz = 12500.0f;
  CHECK(Format(kPotCutoff, v) == "CUTOFF 12.5kHz");
  v.q = 2.5f;
  CHECK(Format(kPotReso, v) == "RESO Q 2.5");
  v.attack_s = 0.0012f;
  CHECK(Format(kPotAttack, v) == "ATTACK 1.2ms");
  v.attack_s = 0.012f;
  CHECK(Format(kPotAttack, v) == "ATTACK 12ms");
  v.decay_s = 1.5f;
  CHECK(Format(kPotDecay, v) == "DECAY 1.50s");
  v.release_s = 10.0f;
  CHECK(Format(kPotRelease, v) == "RELEASE 10.00s");
  v.sustain = 0.7f;
  CHECK(Format(kPotSustain, v) == "SUSTAIN 70%");
  v.env_amount_oct = 2.5f;
  CHECK(Format(kPotEnvAmt, v) == "ENV AMT +2.5oct");
  v.env_amount_oct = -1.24f;
  CHECK(Format(kPotEnvAmt, v) == "ENV AMT -1.2oct");
  v.env_amount_oct = 0.0f;
  CHECK(Format(kPotEnvAmt, v) == "ENV AMT 0.0oct");
  v.reverb_mix = 0.3f;
  CHECK(Format(kPotReverb, v) == "REVERB 30%");
  // The longest text fits the display with its box.
  v.env_amount_oct = -5.0f;
  CHECK(Frame::TextWidth(Format(kPotEnvAmt, v).c_str()) + 10 <= kDisplayWidth);
}
