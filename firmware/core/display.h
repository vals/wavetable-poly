// Draws the 128x64 one-bit picture for the OLED (DESIGN.md section 6,
// "Display"): the current morphed cycle, a dot per sounding voice, and for a
// moment after a knob is turned, its name and value.
//
// The frame is kept in the byte layout SH1106 and SSD1306 controllers take:
// 8 pages of 128 bytes, one byte per column, bit 0 at the top of the page.
// The hardware layer can send the pages as they are.
#ifndef WTP_DISPLAY_H_
#define WTP_DISPLAY_H_

#include <cstdint>

#include "config.h"
#include "synth.h"

namespace wtp {

class Frame {
 public:
  static constexpr int kPages = kDisplayHeight / 8;

  Frame() { Clear(); }
  void Clear();
  void SetPixel(int x, int y, bool on = true);
  bool GetPixel(int x, int y) const;
  void HLine(int x, int y, int w, bool on = true);
  void VLine(int x, int y0, int y1, bool on = true);
  void FillRect(int x, int y, int w, int h, bool on = true);
  void Rect(int x, int y, int w, int h);

  // 5x7 characters in a 6-pixel pitch. Returns the x after the last one.
  int DrawText(int x, int y, const char* text);
  static int TextWidth(const char* text);

  const uint8_t* page(int p) const { return pages_[p]; }
  int LitPixels() const;

 private:
  uint8_t pages_[kPages][kDisplayWidth];
};

// Layout of the main screen, also used by the tests.
constexpr int kWaveTop = 11;      // row of a sample at +1
constexpr int kWaveCentre = 37;   // row of a sample at 0
constexpr int kWaveBottom = 63;   // row of a sample at -1
constexpr int kVoiceDotY = 2;
constexpr int kVoiceDotSize = 3;
constexpr int kVoiceDotPitch = 4;
constexpr int kOverlayY = 47;
constexpr int kOverlayH = 15;

// Left edge of the dot for voice v.
inline int VoiceDotX(int voice, int num_voices) {
  return kDisplayWidth - (num_voices - voice) * kVoiceDotPitch;
}

void DrawMainScreen(const DisplayState& state, Frame* frame);

// "CUTOFF 1.25kHz" and the like. `out` needs 24 bytes.
void FormatPot(int pot, const ParamValues& values, char* out);

const char* PotName(int pot);

}  // namespace wtp

#endif  // WTP_DISPLAY_H_
