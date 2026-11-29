#include "wav_writer.h"

#include <cmath>
#include <cstdint>
#include <cstdio>

namespace {

void Put32(std::vector<uint8_t>* out, uint32_t v) {
  for (int i = 0; i < 4; ++i) out->push_back(static_cast<uint8_t>(v >> (8 * i)));
}
void Put16(std::vector<uint8_t>* out, uint16_t v) {
  out->push_back(static_cast<uint8_t>(v));
  out->push_back(static_cast<uint8_t>(v >> 8));
}
void PutTag(std::vector<uint8_t>* out, const char* tag) {
  for (int i = 0; i < 4; ++i) out->push_back(static_cast<uint8_t>(tag[i]));
}
void Put24(std::vector<uint8_t>* out, float sample) {
  if (sample > 1.0f) sample = 1.0f;
  if (sample < -1.0f) sample = -1.0f;
  const int32_t v = static_cast<int32_t>(std::lround(static_cast<double>(sample) * 8388607.0));
  out->push_back(static_cast<uint8_t>(v));
  out->push_back(static_cast<uint8_t>(v >> 8));
  out->push_back(static_cast<uint8_t>(v >> 16));
}

}  // namespace

bool WriteWav24(const std::string& path, const std::vector<float>& left,
                const std::vector<float>& right, int sample_rate) {
  const size_t frames = left.size() < right.size() ? left.size() : right.size();
  const uint32_t data_bytes = static_cast<uint32_t>(frames * 6);
  std::vector<uint8_t> out;
  out.reserve(44 + data_bytes);
  PutTag(&out, "RIFF");
  Put32(&out, 36 + data_bytes);
  PutTag(&out, "WAVE");
  PutTag(&out, "fmt ");
  Put32(&out, 16);
  Put16(&out, 1);  // PCM
  Put16(&out, 2);  // channels
  Put32(&out, static_cast<uint32_t>(sample_rate));
  Put32(&out, static_cast<uint32_t>(sample_rate) * 6);  // bytes per second
  Put16(&out, 6);   // bytes per frame
  Put16(&out, 24);  // bits per sample
  PutTag(&out, "data");
  Put32(&out, data_bytes);
  for (size_t i = 0; i < frames; ++i) {
    Put24(&out, left[i]);
    Put24(&out, right[i]);
  }
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  const bool ok = std::fwrite(out.data(), 1, out.size(), f) == out.size();
  return std::fclose(f) == 0 && ok;
}
