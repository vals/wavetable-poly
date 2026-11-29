// Wavetable storage and the code that builds it.
//
// A table has up to 64 frames; a frame is one cycle of 2048 samples
// (DESIGN.md section 6). Each frame is stored at 11 band-limited levels, one
// per octave of pitch: level k keeps harmonics 1 .. 1024 >> k, so a note that
// reads the right level has no harmonic above half the sample rate.
//
// Level sizes [CHOSEN]: 16 samples per kept harmonic, at least 256 and at most
// 2048 samples. Each level carries one extra sample (a copy of the first) so
// the oscillator can read index + 1 without wrapping.
//
// Nothing here allocates memory: the caller hands in the storage. On the
// Daisy Seed that will be the external RAM; a full 64-frame table needs
// 64 * kFrameStride floats = 2.8 MB.
#ifndef WTP_WAVETABLE_H_
#define WTP_WAVETABLE_H_

#include <cstddef>
#include <cstdint>

#include "config.h"

namespace wtp {

constexpr int LevelBits(int level) {
  return (kFrameBits - 1 - level + kLevelOversampleBits) > kFrameBits
             ? kFrameBits
             : ((kFrameBits - 1 - level + kLevelOversampleBits) < kMinLevelBits
                    ? kMinLevelBits
                    : (kFrameBits - 1 - level + kLevelOversampleBits));
}
constexpr int LevelSize(int level) { return 1 << LevelBits(level); }

// Highest harmonic kept at a level. Level 0 stops one short of 1024 because
// harmonic 1024 of a 2048-sample cycle cannot hold a phase.
constexpr int LevelHarmonics(int level) {
  return (kMaxHarmonics >> level) < (LevelSize(level) / 2)
             ? (kMaxHarmonics >> level)
             : (LevelSize(level) / 2 - 1);
}

// Offset of a level inside one frame's block of storage.
constexpr int LevelOffset(int level) {
  int offset = 0;
  for (int k = 0; k < level; ++k) offset += LevelSize(k) + 1;
  return offset;
}

// Floats of storage per frame, all levels together.
constexpr int kFrameStride = LevelOffset(kNumLevels);

extern const int kLevelOffsets[kNumLevels];

inline int BitLength(uint32_t x) {
#if defined(__GNUC__) || defined(__clang__)
  return x == 0 ? 0 : 32 - __builtin_clz(x);
#else
  int n = 0;
  while (x) {
    ++n;
    x >>= 1;
  }
  return n;
#endif
}

// The level to read for a phase increment (a 32-bit fraction of a cycle per
// sample). It is the lowest level whose highest harmonic stays strictly below
// half the sample rate: (1024 >> level) * increment < 0.5.
inline int LevelForIncrement(uint32_t increment) {
  int level = BitLength(increment) - (32 - kFrameBits);
  if (level < 0) level = 0;
  if (level > kNumLevels - 1) level = kNumLevels - 1;
  return level;
}

struct Wavetable {
  const char* name;
  int num_frames;
  const float* data;  // num_frames * kFrameStride floats

  const float* Level(int frame, int level) const {
    return data + static_cast<size_t>(frame) * kFrameStride + kLevelOffsets[level];
  }
};

// Turns frames into their band-limited levels. About 33 kB; create it only
// while tables are being built.
class WavetableBuilder {
 public:
  WavetableBuilder();

  // Starts a table in `storage`, which holds max_frames * kFrameStride floats.
  void Begin(float* storage, int max_frames);

  // A frame given by its harmonics:
  //   cycle(x) = sum over h of sin_amp()[h] sin(h x) + cos_amp()[h] cos(h x)
  // for h = 1 .. kMaxHarmonics - 1 (index 0 is ignored). Call ClearHarmonics,
  // fill the two arrays, then AddFrame.
  void ClearHarmonics();
  float* sin_amp() { return sin_; }
  float* cos_amp() { return cos_; }
  bool AddFrame();

  // A frame given as kFrameSize samples of one cycle. Its average (DC) is
  // removed.
  bool AddFrameFromCycle(const float* cycle);

  int num_frames() const { return num_frames_; }

 private:
  void Fft(int bits, bool inverse);
  void LoadSpectrum(int bits, int max_harmonic, float scale);

  float* storage_;
  int max_frames_;
  int num_frames_;
  float sin_[kMaxHarmonics];
  float cos_[kMaxHarmonics];
  float re_[kFrameSize];
  float im_[kFrameSize];
  float tw_cos_[kFrameSize / 2];
  float tw_sin_[kFrameSize / 2];
};

// The built-in tables.
constexpr int kNumBuiltinTables = 4;
constexpr int kBuiltinFrames[kNumBuiltinTables] = {5, 32, 64, 5};
constexpr int kBuiltinTotalFrames = 5 + 32 + 64 + 5;
constexpr size_t kBuiltinStorageFloats =
    static_cast<size_t>(kBuiltinTotalFrames) * kFrameStride;

constexpr int kMaxTables = 8;

class WavetableBank {
 public:
  WavetableBank() : num_tables_(0) {}

  // Builds the built-in tables into `storage` (kBuiltinStorageFloats floats).
  void BuildBuiltins(float* storage, WavetableBuilder* builder);

  // Adds a table built elsewhere. Returns its index, or -1 if the bank is full.
  int Add(const char* name, const float* data, int num_frames);

  int num_tables() const { return num_tables_; }
  const Wavetable& table(int index) const { return tables_[index]; }

 private:
  Wavetable tables_[kMaxTables];
  int num_tables_;
};

}  // namespace wtp

#endif  // WTP_WAVETABLE_H_
