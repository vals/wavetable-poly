#include "display.h"

#include "font5x7.h"

namespace wtp {

// ---------------------------------------------------------------- Frame

void Frame::Clear() {
  for (int p = 0; p < kPages; ++p) {
    for (int x = 0; x < kDisplayWidth; ++x) pages_[p][x] = 0;
  }
}

void Frame::SetPixel(int x, int y, bool on) {
  if (x < 0 || x >= kDisplayWidth || y < 0 || y >= kDisplayHeight) return;
  const uint8_t bit = static_cast<uint8_t>(1u << (y & 7));
  if (on) {
    pages_[y >> 3][x] |= bit;
  } else {
    pages_[y >> 3][x] &= static_cast<uint8_t>(~bit);
  }
}

bool Frame::GetPixel(int x, int y) const {
  if (x < 0 || x >= kDisplayWidth || y < 0 || y >= kDisplayHeight) return false;
  return (pages_[y >> 3][x] >> (y & 7)) & 1;
}

void Frame::HLine(int x, int y, int w, bool on) {
  for (int i = 0; i < w; ++i) SetPixel(x + i, y, on);
}

void Frame::VLine(int x, int y0, int y1, bool on) {
  if (y1 < y0) {
    const int t = y0;
    y0 = y1;
    y1 = t;
  }
  for (int y = y0; y <= y1; ++y) SetPixel(x, y, on);
}

void Frame::FillRect(int x, int y, int w, int h, bool on) {
  for (int j = 0; j < h; ++j) HLine(x, y + j, w, on);
}

void Frame::Rect(int x, int y, int w, int h) {
  HLine(x, y, w);
  HLine(x, y + h - 1, w);
  VLine(x, y, y + h - 1);
  VLine(x + w - 1, y, y + h - 1);
}

int Frame::DrawText(int x, int y, const char* text) {
  for (; *text; ++text) {
    int c = static_cast<unsigned char>(*text);
    if (c < kFontFirst || c > kFontLast) c = '?';
    const uint8_t* glyph = kFont5x7[c - kFontFirst];
    for (int col = 0; col < 5; ++col) {
      for (int row = 0; row < 7; ++row) {
        if (glyph[col] & (1u << row)) SetPixel(x + col, y + row);
      }
    }
    x += 6;
  }
  return x;
}

int Frame::TextWidth(const char* text) {
  int n = 0;
  while (text[n]) ++n;
  return n == 0 ? 0 : n * 6 - 1;
}

int Frame::LitPixels() const {
  int n = 0;
  for (int y = 0; y < kDisplayHeight; ++y) {
    for (int x = 0; x < kDisplayWidth; ++x) n += GetPixel(x, y) ? 1 : 0;
  }
  return n;
}

// ---------------------------------------------------------------- Text

namespace {

// Minimal number formatting, so the engine does not need printf with floats.
class Text {
 public:
  explicit Text(char* out) : p_(out), end_(out + 23) { *p_ = 0; }

  void Char(char c) {
    if (p_ < end_) {
      *p_++ = c;
      *p_ = 0;
    }
  }
  void Str(const char* s) {
    while (*s) Char(*s++);
  }
  void Int(int v) {
    if (v < 0) {
      Char('-');
      v = -v;
    }
    char digits[12];
    int n = 0;
    do {
      digits[n++] = static_cast<char>('0' + v % 10);
      v /= 10;
    } while (v);
    while (n) Char(digits[--n]);
  }
  // Rounded to `decimals` places.
  void Fixed(float v, int decimals) {
    if (v < 0.0f) {
      Char('-');
      v = -v;
    }
    int scale = 1;
    for (int i = 0; i < decimals; ++i) scale *= 10;
    const int scaled = static_cast<int>(v * static_cast<float>(scale) + 0.5f);
    Int(scaled / scale);
    if (decimals > 0) {
      Char('.');
      for (int d = scale / 10; d >= 1; d /= 10) {
        Char(static_cast<char>('0' + (scaled / d) % 10));
      }
    }
  }
  void Percent(float fraction) {
    Int(static_cast<int>(fraction * 100.0f + 0.5f));
    Char('%');
  }
  void Seconds(float s) {
    if (s < 0.00995f) {
      Fixed(s * 1000.0f, 1);
      Str("ms");
    } else if (s < 0.9995f) {
      Int(static_cast<int>(s * 1000.0f + 0.5f));
      Str("ms");
    } else {
      Fixed(s, 2);
      Char('s');
    }
  }

 private:
  char* p_;
  char* end_;
};

const char* const kPotNames[kNumPots] = {"WAVE",    "CUTOFF",  "RESO",
                                         "ATTACK",  "DECAY",   "SUSTAIN",
                                         "RELEASE", "ENV AMT", "REVERB"};

}  // namespace

const char* PotName(int pot) {
  return pot >= 0 && pot < kNumPots ? kPotNames[pot] : "?";
}

void FormatPot(int pot, const ParamValues& v, char* out) {
  Text t(out);
  t.Str(PotName(pot));
  t.Char(' ');
  switch (pot) {
    case kPotWave:
      t.Percent(v.position);
      break;
    case kPotCutoff:
      if (v.cutoff_hz < 999.5f) {
        t.Int(static_cast<int>(v.cutoff_hz + 0.5f));
        t.Str("Hz");
      } else {
        t.Fixed(v.cutoff_hz * 0.001f, v.cutoff_hz < 9995.0f ? 2 : 1);
        t.Str("kHz");
      }
      break;
    case kPotReso:
      t.Str("Q ");
      t.Fixed(v.q, 1);
      break;
    case kPotAttack:
      t.Seconds(v.attack_s);
      break;
    case kPotDecay:
      t.Seconds(v.decay_s);
      break;
    case kPotSustain:
      t.Percent(v.sustain);
      break;
    case kPotRelease:
      t.Seconds(v.release_s);
      break;
    case kPotEnvAmt:
      if (v.env_amount_oct > 0.0f) t.Char('+');
      t.Fixed(v.env_amount_oct, 1);
      t.Str("oct");
      break;
    case kPotReverb:
      t.Percent(v.reverb_mix);
      break;
    default:
      break;
  }
}

// ---------------------------------------------------------------- Screen

void DrawMainScreen(const DisplayState& s, Frame* f) {
  f->Clear();

  // Top line: table name on the left, a dot per sounding voice on the right.
  if (s.table != nullptr && s.table->name != nullptr) f->DrawText(0, 0, s.table->name);
  for (int v = 0; v < s.num_voices; ++v) {
    if (s.voice_mask & (1u << v)) {
      f->FillRect(VoiceDotX(v, s.num_voices), kVoiceDotY, kVoiceDotSize, kVoiceDotSize);
    }
  }

  // Dotted zero line.
  for (int x = 0; x < kDisplayWidth; x += 4) f->SetPixel(x, kWaveCentre);

  // The current morphed cycle: one cycle across the width. Each column covers
  // 16 samples of the full-bandwidth level and is drawn from their lowest to
  // their highest value, so steep edges and fine detail stay connected.
  if (s.table != nullptr && s.table->num_frames > 0) {
    const int frames = s.table->num_frames;
    int a_index = static_cast<int>(s.frame_position);
    if (a_index > frames - 2) a_index = frames - 2;
    if (a_index < 0) a_index = 0;
    const int b_index = a_index + 1 < frames ? a_index + 1 : a_index;
    float mix = s.frame_position - static_cast<float>(a_index);
    if (mix < 0.0f) mix = 0.0f;
    if (mix > 1.0f) mix = 1.0f;
    const float* a = s.table->Level(a_index, 0);
    const float* b = s.table->Level(b_index, 0);
    const int per_column = kFrameSize / kDisplayWidth;
    const float half = static_cast<float>(kWaveCentre - kWaveTop);
    for (int x = 0; x < kDisplayWidth; ++x) {
      float lo = 2.0f, hi = -2.0f;
      // One sample past the column's end, so neighbouring columns meet.
      for (int i = 0; i <= per_column; ++i) {
        const int n = x * per_column + i;
        const float value = a[n] + mix * (b[n] - a[n]);
        if (value < lo) lo = value;
        if (value > hi) hi = value;
      }
      int y_hi = static_cast<int>(static_cast<float>(kWaveCentre) - hi * half + 0.5f);
      int y_lo = static_cast<int>(static_cast<float>(kWaveCentre) - lo * half + 0.5f);
      if (y_hi < kWaveTop - 2) y_hi = kWaveTop - 2;
      if (y_lo > kWaveBottom) y_lo = kWaveBottom;
      if (y_hi > kWaveBottom) y_hi = kWaveBottom;
      if (y_lo < kWaveTop - 2) y_lo = kWaveTop - 2;
      f->VLine(x, y_hi, y_lo);
    }
  }

  // Name and value of the knob that was just turned.
  if (s.overlay_pot >= 0 && s.overlay_pot < kNumPots) {
    char text[24];
    FormatPot(s.overlay_pot, s.values, text);
    const int w = Frame::TextWidth(text) + 10;
    const int x = (kDisplayWidth - w) / 2;
    f->FillRect(x - 1, kOverlayY - 1, w + 2, kOverlayH + 2, false);
    f->Rect(x, kOverlayY, w, kOverlayH);
    f->DrawText(x + 5, kOverlayY + 4, text);
  }
}

}  // namespace wtp
