// One-pole smoothing for control values, run once per audio block. Within a
// block the engine then moves each audio-rate quantity in a straight line
// (oscillator pitch, table position, filter coefficients, reverb mix), so a
// knob or controller step never reaches the output as a step.
#ifndef WTP_SMOOTHER_H_
#define WTP_SMOOTHER_H_

#include <cmath>

namespace wtp {

class OnePole {
 public:
  void Init(float time_constant_s, float update_rate_hz) {
    const float steps = time_constant_s * update_rate_hz;
    coef_ = steps < 0.01f ? 1.0f : -std::expm1(-1.0f / steps);
    value_ = 0.0f;
  }
  void Snap(float x) { value_ = x; }
  float Process(float target) {
    value_ += coef_ * (target - value_);
    return value_;
  }
  float value() const { return value_; }

 private:
  float coef_ = 1.0f;
  float value_ = 0.0f;
};

}  // namespace wtp

#endif  // WTP_SMOOTHER_H_
