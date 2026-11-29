// Per-voice ADSR with exponential segments (DESIGN.md section 6).
//
// How the times are defined [CHOSEN, the design only says "exponential"]:
//   attack   the level rises along an exponential aimed at 1.3 and is cut off
//            at 1.0; "attack time" is how long that takes from zero.
//   decay    the level approaches the sustain level; after "decay time" the
//            remaining distance is 0.1% (-60 dB) of the starting distance.
//            There is no separate sustain stage: the level keeps following
//            the SUSTAIN knob at the decay rate.
//   release  the level falls along an exponential aimed slightly below zero
//            and stops at zero; "release time" is how long that takes from 1.0
//            (less from a lower level).
#ifndef WTP_ENVELOPE_H_
#define WTP_ENVELOPE_H_

#include <cmath>
#include <cstdint>

namespace wtp {

constexpr float kEnvAttackTarget = 1.3f;
constexpr float kEnvReleaseFloor = 0.001f;  // release aims at -0.001
constexpr float kEnvFastReleaseS = 0.005f;  // used when a voice has to be cut

// Per-sample coefficients, shared by all voices and recomputed once a block.
struct AdsrParams {
  float attack_coef;
  float decay_coef;
  float release_coef;
  float fast_release_coef;
  float sustain;

  void Set(float attack_s, float decay_s, float sustain_level, float release_s,
           float sample_rate) {
    // level(t) = target - (target - start) exp(-t / tau)
    const float attack_span =
        std::log(kEnvAttackTarget / (kEnvAttackTarget - 1.0f));
    const float release_span =
        std::log((1.0f + kEnvReleaseFloor) / kEnvReleaseFloor);
    const float decay_span = std::log(1000.0f);
    attack_coef = Coef(attack_s, attack_span, sample_rate);
    decay_coef = Coef(decay_s, decay_span, sample_rate);
    release_coef = Coef(release_s, release_span, sample_rate);
    fast_release_coef = Coef(kEnvFastReleaseS, release_span, sample_rate);
    sustain = sustain_level < 0.0f ? 0.0f : (sustain_level > 1.0f ? 1.0f : sustain_level);
  }

 private:
  // Coefficient of level += coef * (target - level) so that `span` time
  // constants pass in `seconds`.
  static float Coef(float seconds, float span, float sample_rate) {
    const float samples = seconds * sample_rate;
    if (samples < 1.0f) return 1.0f;
    return -std::expm1(-span / samples);
  }
};

class Adsr {
 public:
  enum Stage : uint8_t { kIdle = 0, kAttack, kDecay, kRelease, kFastRelease };

  void Reset() {
    stage_ = kIdle;
    level_ = 0.0f;
  }

  // Starts the attack from the present level, so retriggering does not jump.
  void GateOn() { stage_ = level_ >= 1.0f ? kDecay : kAttack; }

  void GateOff() {
    if (stage_ == kAttack || stage_ == kDecay) stage_ = kRelease;
  }

  // Fades out in about 5 ms whatever the RELEASE knob says.
  void FastOff() {
    if (stage_ != kIdle) stage_ = kFastRelease;
  }

  // Used when a sounding voice is taken over at a different velocity: the
  // caller rescales the level so the voice's output does not step.
  void set_level(float level) { level_ = level; }

  float level() const { return level_; }
  Stage stage() const { return stage_; }
  bool active() const { return stage_ != kIdle; }

  inline float Next(const AdsrParams& p) {
    switch (stage_) {
      case kAttack:
        level_ += p.attack_coef * (kEnvAttackTarget - level_);
        if (level_ >= 1.0f) {
          level_ = 1.0f;
          stage_ = kDecay;
        }
        break;
      case kDecay:
        level_ += p.decay_coef * (p.sustain - level_);
        break;
      case kRelease:
        level_ += p.release_coef * (-kEnvReleaseFloor - level_);
        if (level_ <= 0.0f) Reset();
        break;
      case kFastRelease:
        level_ += p.fast_release_coef * (-kEnvReleaseFloor - level_);
        if (level_ <= 0.0f) Reset();
        break;
      case kIdle:
        break;
    }
    return level_;
  }

  void Render(const AdsrParams& p, float* out, int n) {
    for (int i = 0; i < n; ++i) out[i] = Next(p);
  }

 private:
  Stage stage_ = kIdle;
  float level_ = 0.0f;
};

}  // namespace wtp

#endif  // WTP_ENVELOPE_H_
