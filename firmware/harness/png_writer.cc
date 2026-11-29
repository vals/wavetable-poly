#include "png_writer.h"

#include <cstdio>

namespace {

uint32_t Crc32(const uint8_t* data, size_t size) {
  static uint32_t table[256];
  static bool ready = false;
  if (!ready) {
    for (uint32_t n = 0; n < 256; ++n) {
      uint32_t c = n;
      for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      table[n] = c;
    }
    ready = true;
  }
  uint32_t c = 0xFFFFFFFFu;
  for (size_t i = 0; i < size; ++i) c = table[(c ^ data[i]) & 0xFF] ^ (c >> 8);
  return c ^ 0xFFFFFFFFu;
}

void PutBe32(std::vector<uint8_t>* out, uint32_t v) {
  for (int i = 3; i >= 0; --i) out->push_back(static_cast<uint8_t>(v >> (8 * i)));
}

void PutChunk(std::vector<uint8_t>* out, const char* type, const std::vector<uint8_t>& data) {
  PutBe32(out, static_cast<uint32_t>(data.size()));
  std::vector<uint8_t> body(type, type + 4);
  body.insert(body.end(), data.begin(), data.end());
  out->insert(out->end(), body.begin(), body.end());
  PutBe32(out, Crc32(body.data(), body.size()));
}

}  // namespace

std::vector<uint8_t> EncodePng1Bit(int width, int height, const std::vector<uint8_t>& pixels) {
  // Raw image: per row a filter byte (0 = none) and the pixels packed 8 to a
  // byte, leftmost in the top bit.
  const int row_bytes = (width + 7) / 8;
  std::vector<uint8_t> raw;
  raw.reserve(static_cast<size_t>(height) * (1 + row_bytes));
  for (int y = 0; y < height; ++y) {
    raw.push_back(0);
    for (int bx = 0; bx < row_bytes; ++bx) {
      uint8_t byte = 0;
      for (int bit = 0; bit < 8; ++bit) {
        const int x = bx * 8 + bit;
        if (x < width && pixels[static_cast<size_t>(y) * width + x]) {
          byte |= static_cast<uint8_t>(0x80 >> bit);
        }
      }
      raw.push_back(byte);
    }
  }

  // zlib stream of "stored" (uncompressed) deflate blocks.
  std::vector<uint8_t> z;
  z.push_back(0x78);
  z.push_back(0x01);
  size_t pos = 0;
  do {
    const size_t n = raw.size() - pos < 65535 ? raw.size() - pos : 65535;
    const bool last = pos + n == raw.size();
    z.push_back(last ? 1 : 0);
    z.push_back(static_cast<uint8_t>(n));
    z.push_back(static_cast<uint8_t>(n >> 8));
    z.push_back(static_cast<uint8_t>(~n));
    z.push_back(static_cast<uint8_t>(~n >> 8));
    z.insert(z.end(), raw.begin() + static_cast<long>(pos),
             raw.begin() + static_cast<long>(pos + n));
    pos += n;
  } while (pos < raw.size());
  uint32_t a = 1, b = 0;  // Adler-32 of the raw data
  for (size_t i = 0; i < raw.size(); ++i) {
    a = (a + raw[i]) % 65521;
    b = (b + a) % 65521;
  }
  PutBe32(&z, (b << 16) | a);

  std::vector<uint8_t> out = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  std::vector<uint8_t> header;
  PutBe32(&header, static_cast<uint32_t>(width));
  PutBe32(&header, static_cast<uint32_t>(height));
  header.push_back(1);  // bit depth
  header.push_back(0);  // greyscale
  header.push_back(0);  // deflate
  header.push_back(0);  // filter method
  header.push_back(0);  // not interlaced
  PutChunk(&out, "IHDR", header);
  PutChunk(&out, "IDAT", z);
  PutChunk(&out, "IEND", std::vector<uint8_t>());
  return out;
}

bool WriteFramePng(const std::string& path, const wtp::Frame& frame, int scale) {
  if (scale < 1) scale = 1;
  const int w = wtp::kDisplayWidth * scale;
  const int h = wtp::kDisplayHeight * scale;
  std::vector<uint8_t> pixels(static_cast<size_t>(w) * h);
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      pixels[static_cast<size_t>(y) * w + x] = frame.GetPixel(x / scale, y / scale) ? 1 : 0;
    }
  }
  const std::vector<uint8_t> png = EncodePng1Bit(w, h, pixels);
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  const bool ok = std::fwrite(png.data(), 1, png.size(), f) == png.size();
  return std::fclose(f) == 0 && ok;
}
