// Stereo plate reverb on the summed output (DESIGN.md section 6: "a plate
// reverb written for this project").
//
// The structure is the plate from Jon Dattorro, "Effect Design, Part 1:
// Reverberator and Other Filters", J. Audio Eng. Soc. 45(9), 1997: four input
// all-pass diffusers feeding a figure-of-eight tank of two halves, each with a
// modulated all-pass, a delay, a damping low-pass, a second all-pass and a
// second delay; the outputs are sums of taps inside the tank. The code is
// written from that description. Delay lengths and taps are the paper's,
// scaled from its 29761 Hz to 48 kHz.
//
// SIZE sets the decay (the tank's feedback gain); it does not change the
// delay lengths. [CHOSEN]
#ifndef WTP_REVERB_H_
#define WTP_REVERB_H_

#include "config.h"

namespace wtp {

class PlateReverb {
 public:
  void Init();

  void SetSize(float size);        // 0..1: short to long decay
  void SetDamping(float damping);  // 0..1: bright to dark tail

  // Mono-sums the input and writes the wet signal only. n <= kBlockSize.
  void Process(const float* in_l, const float* in_r, float* wet_l, float* wet_r, int n);

  float decay() const { return decay_; }

  // Total length of the tank loop in samples (both halves), for tests.
  static int LoopSamples();

 private:
  struct Line {
    float* buf;
    int len;
    int pos;
    // The sample written `len` steps ago.
    float Read() const { return buf[pos]; }
    // The sample written `delay` steps ago, 1 <= delay <= len.
    float Tap(int delay) const {
      int i = pos - delay;
      if (i < 0) i += len;
      return buf[i];
    }
    void Write(float x) {
      buf[pos] = x;
      if (++pos == len) pos = 0;
    }
  };

  enum {
    kIn1, kIn2, kIn3, kIn4,
    kModL, kDelayL1, kApL, kDelayL2,
    kModR, kDelayR1, kApR, kDelayR2,
    kNumLines
  };

  static const int kLengths[kNumLines];
  static constexpr int kMemSize = 36400;

  Line line_[kNumLines];
  float mem_[kMemSize];
  float decay_;
  float damp_;  // coefficient of the damping low-pass: 1 = no damping
  float lp_l_, lp_r_;
  float lfo_phase_l_, lfo_phase_r_;
  float mod_l_, mod_r_;  // modulated delays at the end of the last block
};

}  // namespace wtp

#endif  // WTP_REVERB_H_
