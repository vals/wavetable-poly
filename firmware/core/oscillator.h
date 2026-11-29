// The wavetable oscillator. One table position is shared by every voice
// (DESIGN.md section 6): the position is turned into a MorphPlan once per
// block, and each voice renders that same plan at its own pitch and phase.
#ifndef WTP_OSCILLATOR_H_
#define WTP_OSCILLATOR_H_

#include <cstdint>

#include "config.h"
#include "wavetable.h"

namespace wtp {

// A stretch of samples inside one block that crossfades the same two frames.
struct MorphSegment {
  int count;       // samples
  int frame;       // reads `frame` and `frame + 1`
  float mix;       // crossfade at the first sample: 0 = frame, 1 = frame + 1
  float mix_step;  // change per sample
};

// How the table position moves through one block. The position travels in a
// straight line from where the previous block ended; when that line crosses a
// frame boundary the block is split there, so the crossfade is always between
// the two frames nearest the position and never jumps.
struct MorphPlan {
  MorphSegment seg[kBlockSize];
  int num;

  // start, end: position in frames (0 .. num_frames - 1) at the end of the
  // previous block and at the end of this one.
  void Build(float start, float end, int num_frames) {
    num = 0;
    if (num_frames < 2) {
      seg[0].count = kBlockSize;
      seg[0].frame = 0;
      seg[0].mix = 0.0f;
      seg[0].mix_step = 0.0f;
      num = 1;
      return;
    }
    const float top = static_cast<float>(num_frames - 1);
    if (start < 0.0f) start = 0.0f;
    if (start > top) start = top;
    if (end < 0.0f) end = 0.0f;
    if (end > top) end = top;
    const float step = (end - start) / static_cast<float>(kBlockSize);
    for (int n = 0; n < kBlockSize; ++n) {
      // The last sample of the block lands exactly on `end`.
      const float x = n == kBlockSize - 1 ? end : start + step * static_cast<float>(n + 1);
      int frame = static_cast<int>(x);
      if (frame > num_frames - 2) frame = num_frames - 2;
      if (num > 0 && seg[num - 1].frame == frame) {
        ++seg[num - 1].count;
      } else {
        seg[num].count = 1;
        seg[num].frame = frame;
        seg[num].mix = x - static_cast<float>(frame);
        seg[num].mix_step = step;
        ++num;
      }
    }
  }
};

// Renders one block for one voice.
//   level       which band-limited level to read (LevelForIncrement)
//   phase       32-bit fraction of a cycle, updated
//   increment   phase step for the first sample
//   inc_step    change of the phase step per sample (pitch glides in a
//               straight line across the block)
inline void RenderOscillator(const Wavetable& table, const MorphPlan& plan, int level,
                             uint32_t* phase, uint32_t increment, int32_t inc_step,
                             float* out) {
  const int bits = LevelBits(level);
  const int shift = 32 - bits;
  const int last_frame = table.num_frames - 1;
  uint32_t ph = *phase;
  uint32_t inc = increment;
  const uint32_t dinc = static_cast<uint32_t>(inc_step);
  for (int s = 0; s < plan.num; ++s) {
    const MorphSegment& seg = plan.seg[s];
    const float* a = table.Level(seg.frame, level);
    const float* b = table.Level(seg.frame < last_frame ? seg.frame + 1 : last_frame, level);
    float mix = seg.mix;
    const float mix_step = seg.mix_step;
    for (int i = 0; i < seg.count; ++i) {
      const uint32_t idx = ph >> shift;
      // The bits below the index, as a fraction 0..1.
      const float fr =
          static_cast<float>((ph << bits) >> 8) * (1.0f / 16777216.0f);
      const float sa = a[idx] + fr * (a[idx + 1] - a[idx]);
      const float sb = b[idx] + fr * (b[idx + 1] - b[idx]);
      *out++ = sa + mix * (sb - sa);
      mix += mix_step;
      ph += inc;
      inc += dinc;
    }
  }
  *phase = ph;
}

}  // namespace wtp

#endif  // WTP_OSCILLATOR_H_
