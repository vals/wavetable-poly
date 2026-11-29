#include "wavetable.h"

#include <cmath>

namespace wtp {

const int kLevelOffsets[kNumLevels] = {
    LevelOffset(0), LevelOffset(1), LevelOffset(2), LevelOffset(3),
    LevelOffset(4), LevelOffset(5), LevelOffset(6), LevelOffset(7),
    LevelOffset(8), LevelOffset(9), LevelOffset(10)};

namespace {
const float kTwoPi = 6.28318530717959f;
}

WavetableBuilder::WavetableBuilder()
    : storage_(nullptr), max_frames_(0), num_frames_(0) {
  for (int i = 0; i < kFrameSize / 2; ++i) {
    const float a = kTwoPi * static_cast<float>(i) / static_cast<float>(kFrameSize);
    tw_cos_[i] = std::cos(a);
    tw_sin_[i] = std::sin(a);
  }
  ClearHarmonics();
}

void WavetableBuilder::Begin(float* storage, int max_frames) {
  storage_ = storage;
  max_frames_ = max_frames;
  num_frames_ = 0;
}

void WavetableBuilder::ClearHarmonics() {
  for (int h = 0; h < kMaxHarmonics; ++h) sin_[h] = cos_[h] = 0.0f;
}

// In-place radix-2 FFT of re_/im_, length 1 << bits. Not scaled either way:
//   forward  X[k] = sum x[n] exp(-j 2 pi k n / N)
//   inverse  x[n] = sum X[k] exp(+j 2 pi k n / N)
void WavetableBuilder::Fft(int bits, bool inverse) {
  const int n = 1 << bits;
  for (int i = 1, j = 0; i < n; ++i) {
    int bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) {
      float t = re_[i];
      re_[i] = re_[j];
      re_[j] = t;
      t = im_[i];
      im_[i] = im_[j];
      im_[j] = t;
    }
  }
  for (int len = 2; len <= n; len <<= 1) {
    const int half = len >> 1;
    const int stride = kFrameSize / len;
    for (int i = 0; i < n; i += len) {
      for (int j = 0; j < half; ++j) {
        const float wr = tw_cos_[j * stride];
        const float wi = inverse ? tw_sin_[j * stride] : -tw_sin_[j * stride];
        const float xr = re_[i + j + half];
        const float xi = im_[i + j + half];
        const float vr = xr * wr - xi * wi;
        const float vi = xr * wi + xi * wr;
        const float ur = re_[i + j];
        const float ui = im_[i + j];
        re_[i + j] = ur + vr;
        im_[i + j] = ui + vi;
        re_[i + j + half] = ur - vr;
        im_[i + j + half] = ui - vi;
      }
    }
  }
}

// Puts harmonics 1..max_harmonic of the current frame into re_/im_ as the
// spectrum of a real cycle of length 1 << bits, ready for the inverse FFT.
void WavetableBuilder::LoadSpectrum(int bits, int max_harmonic, float scale) {
  const int n = 1 << bits;
  for (int i = 0; i < n; ++i) re_[i] = im_[i] = 0.0f;
  for (int h = 1; h <= max_harmonic; ++h) {
    // a sin + b cos  <->  X[h] = (b - j a) / 2, X[N - h] = (b + j a) / 2
    const float a = 0.5f * scale * sin_[h];
    const float b = 0.5f * scale * cos_[h];
    re_[h] = b;
    im_[h] = -a;
    re_[n - h] = b;
    im_[n - h] = a;
  }
}

bool WavetableBuilder::AddFrame() {
  if (storage_ == nullptr || num_frames_ >= max_frames_) return false;

  // Full-bandwidth cycle first, to find the peak. Every level of the frame is
  // then scaled by the same factor so that this cycle peaks at 1.
  LoadSpectrum(LevelBits(0), LevelHarmonics(0), 1.0f);
  Fft(LevelBits(0), true);
  float peak = 0.0f;
  for (int i = 0; i < LevelSize(0); ++i) {
    const float a = std::fabs(re_[i]);
    if (a > peak) peak = a;
  }
  const float scale = peak > 1e-9f ? 1.0f / peak : 0.0f;

  float* frame = storage_ + static_cast<size_t>(num_frames_) * kFrameStride;
  for (int level = 0; level < kNumLevels; ++level) {
    const int bits = LevelBits(level);
    const int size = 1 << bits;
    LoadSpectrum(bits, LevelHarmonics(level), scale);
    Fft(bits, true);
    float* dst = frame + kLevelOffsets[level];
    for (int i = 0; i < size; ++i) dst[i] = re_[i];
    dst[size] = re_[0];  // guard sample
  }
  ++num_frames_;
  return true;
}

bool WavetableBuilder::AddFrameFromCycle(const float* cycle) {
  for (int i = 0; i < kFrameSize; ++i) {
    re_[i] = cycle[i];
    im_[i] = 0.0f;
  }
  Fft(kFrameBits, false);
  const float norm = 2.0f / static_cast<float>(kFrameSize);
  sin_[0] = cos_[0] = 0.0f;
  for (int h = 1; h < kMaxHarmonics; ++h) {
    cos_[h] = norm * re_[h];
    sin_[h] = -norm * im_[h];
  }
  return AddFrame();
}

int WavetableBank::Add(const char* name, const float* data, int num_frames) {
  if (num_tables_ >= kMaxTables || num_frames < 1) return -1;
  tables_[num_tables_].name = name;
  tables_[num_tables_].data = data;
  tables_[num_tables_].num_frames = num_frames;
  return num_tables_++;
}

}  // namespace wtp
