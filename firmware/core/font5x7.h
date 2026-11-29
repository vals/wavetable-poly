// The common 5x7 dot-matrix character set, ASCII 32 (space) to 122 (z).
// Five bytes per character, one per column, bit 0 at the top.
#ifndef WTP_FONT5X7_H_
#define WTP_FONT5X7_H_

#include <cstdint>

namespace wtp {

constexpr int kFontFirst = 32;
constexpr int kFontLast = 122;

extern const uint8_t kFont5x7[kFontLast - kFontFirst + 1][5];

}  // namespace wtp

#endif  // WTP_FONT5X7_H_
