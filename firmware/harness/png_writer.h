#ifndef WTP_HARNESS_PNG_WRITER_H_
#define WTP_HARNESS_PNG_WRITER_H_

#include <cstdint>
#include <string>
#include <vector>

#include "../core/display.h"

// Encodes a one-bit image (pixels[y * width + x] is 0 or 1; 1 is white) as a
// PNG. No compression library is used: the image data is stored uncompressed.
std::vector<uint8_t> EncodePng1Bit(int width, int height, const std::vector<uint8_t>& pixels);

// Writes a display frame, lit pixels white on black, each display pixel
// `scale` x `scale` image pixels.
bool WriteFramePng(const std::string& path, const wtp::Frame& frame, int scale);

#endif  // WTP_HARNESS_PNG_WRITER_H_
