// Copies the engine's display picture into the frame buffer of libDaisy's
// SH1106/SSD130x drivers, the right way up or turned half a turn.
//
// Both use one byte per column and 8 pages of 128 bytes with bit 0 at the top:
// libDaisy sets pixel (x, y) with  buffer[x + (y / 8) * 128] |= 1 << (y % 8).
// No hardware library is used here, so tests/test_seed.cc checks this code on
// the desktop.
#ifndef WTP_SEED_FRAME_COPY_H_
#define WTP_SEED_FRAME_COPY_H_

#include <cstdint>

#include "../core/config.h"
#include "../core/display.h"

namespace wtp_seed {

constexpr int kFrameBytes = wtp::Frame::kPages * wtp::kDisplayWidth;  // 1024

// `out` holds kFrameBytes bytes.
inline void CopyFrame(const wtp::Frame& frame, bool half_turn, uint8_t* out) {
  for (int p = 0; p < wtp::Frame::kPages; ++p) {
    const uint8_t* src = frame.page(p);
    for (int x = 0; x < wtp::kDisplayWidth; ++x) {
      const int index = p * wtp::kDisplayWidth + x;
      if (!half_turn) {
        out[index] = src[x];
      } else {
        // Half a turn: the last byte comes first, and each byte's bits are
        // reversed, so the top row becomes the bottom row.
        uint8_t b = src[x];
        b = static_cast<uint8_t>(((b & 0xF0) >> 4) | ((b & 0x0F) << 4));
        b = static_cast<uint8_t>(((b & 0xCC) >> 2) | ((b & 0x33) << 2));
        b = static_cast<uint8_t>(((b & 0xAA) >> 1) | ((b & 0x55) << 1));
        out[kFrameBytes - 1 - index] = b;
      }
    }
  }
}

}  // namespace wtp_seed

#endif  // WTP_SEED_FRAME_COPY_H_
