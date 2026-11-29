// Envelope timing. The definitions of the three times are in core/envelope.h.
#include <cmath>

#include "../core/envelope.h"
#include "test.h"

using wtp::Adsr;
using wtp::AdsrParams;

namespace {

const float kSr = 48000.0f;

AdsrParams Params(float a, float d, float s, float r) {
  AdsrParams p;
  p.Set(a, d, s, r, kSr);
  return p;
}

// Samples until the envelope leaves `stage`, at most `limit`.
int SamplesUntilStageEnds(Adsr* env, const AdsrParams& p, Adsr::Stage stage, int limit) {
  int n = 0;
  while (env->stage() == stage && n < limit) {
    env->Next(p);
    ++n;
  }
  return n;
}

}  // namespace

TEST(env_attack_time) {
  const float times[] = {0.001f, 0.010f, 0.100f, 1.0f};
  for (float t : times) {
    const AdsrParams p = Params(t, 1.0f, 1.0f, 0.1f);
    Adsr env;
    env.GateOn();
    const int n = SamplesUntilStageEnds(&env, p, Adsr::kAttack, 10000000);
    const double expected = static_cast<double>(t) * kSr;
    CHECK_NEAR(n, expected, expected * 0.002 + 1.0);
    CHECK_NEAR(env.level(), 1.0, 0.0);  // ends exactly at 1, no overshoot
    testing::Note("attack %.3f s: reached full level after %d samples (%.4f s)",
                  static_cast<double>(t), n, n / 48000.0);
  }
}

TEST(env_attack_rises_without_overshoot) {
  const AdsrParams p = Params(0.05f, 1.0f, 1.0f, 0.1f);
  Adsr env;
  env.GateOn();
  float last = 0.0f;
  for (int i = 0; i < 2400; ++i) {
    const float level = env.Next(p);
    CHECK(level >= last);
    CHECK(level <= 1.0f);
    last = level;
  }
}

TEST(env_attack_is_an_exponential_curve) {
  const AdsrParams p = Params(0.1f, 1.0f, 1.0f, 0.1f);
  Adsr env;
  env.GateOn();
  for (int i = 0; i < 2400; ++i) env.Next(p);  // half the attack time
  // 1.3 * (1 - sqrt(0.3 / 1.3)): above the 0.5 a straight line would give.
  CHECK_NEAR(env.level(), 1.3 * (1.0 - std::sqrt(0.3 / 1.3)), 0.002);
}

TEST(env_decay_time) {
  const float decay = 0.2f, sustain = 0.4f;
  const AdsrParams p = Params(0.0f, decay, sustain, 0.1f);
  Adsr env;
  env.GateOn();
  env.Next(p);  // a zero attack takes one sample
  CHECK(env.stage() == Adsr::kDecay);
  CHECK_NEAR(env.level(), 1.0, 0.0);
  const int half = static_cast<int>(decay * kSr / 2);
  for (int i = 0; i < half; ++i) env.Next(p);
  // Half way in time: sqrt(0.001) of the distance is left.
  CHECK_NEAR(env.level() - sustain, 0.6 * std::sqrt(0.001), 0.6 * std::sqrt(0.001) * 0.02);
  for (int i = 0; i < half; ++i) env.Next(p);
  // After the decay time: 0.1% of the distance (-60 dB) is left.
  CHECK_NEAR(env.level() - sustain, 0.6 * 0.001, 0.6 * 0.001 * 0.1);
  testing::Note("decay 0.2 s to sustain 0.4: %.6f above sustain after 0.2 s (0.000600 expected)",
                static_cast<double>(env.level() - sustain));
}

TEST(env_sustain_holds_and_follows_the_knob) {
  AdsrParams p = Params(0.0f, 0.05f, 0.5f, 0.1f);
  Adsr env;
  env.GateOn();
  for (int i = 0; i < 48000; ++i) env.Next(p);
  CHECK_NEAR(env.level(), 0.5, 1e-4);
  CHECK(env.stage() == Adsr::kDecay);
  // SUSTAIN turned up while the key is held: the level follows.
  p = Params(0.0f, 0.05f, 0.8f, 0.1f);
  for (int i = 0; i < 4800; ++i) env.Next(p);
  CHECK_NEAR(env.level(), 0.8, 1e-3);
}

TEST(env_release_time_from_full_level) {
  const float times[] = {0.005f, 0.3f, 2.0f};
  for (float t : times) {
    const AdsrParams p = Params(0.0f, 0.1f, 1.0f, t);
    Adsr env;
    env.GateOn();
    env.Next(p);
    env.GateOff();
    const int n = SamplesUntilStageEnds(&env, p, Adsr::kRelease, 10000000);
    const double expected = static_cast<double>(t) * kSr;
    CHECK_NEAR(n, expected, expected * 0.005 + 1.0);
    CHECK_NEAR(env.level(), 0.0, 0.0);
    CHECK(!env.active());
    testing::Note("release %.3f s: silent after %d samples (%.4f s)", static_cast<double>(t), n,
                  n / 48000.0);
  }
}

TEST(env_release_from_a_lower_level_is_shorter) {
  const float release = 0.3f;
  const AdsrParams p = Params(0.0f, 0.001f, 0.25f, release);
  Adsr env;
  env.GateOn();
  for (int i = 0; i < 4800; ++i) env.Next(p);
  CHECK_NEAR(env.level(), 0.25, 1e-4);
  env.GateOff();
  const int n = SamplesUntilStageEnds(&env, p, Adsr::kRelease, 10000000);
  // The curve is the same one, joined lower down: ln(251) / ln(1001) of the time.
  const double expected = release * kSr * std::log(251.0) / std::log(1001.0);
  CHECK_NEAR(n, expected, expected * 0.005);
}

TEST(env_release_is_an_exponential_curve) {
  const AdsrParams p = Params(0.0f, 0.1f, 1.0f, 0.2f);
  Adsr env;
  env.GateOn();
  env.Next(p);
  env.GateOff();
  for (int i = 0; i < 4800; ++i) env.Next(p);  // half the release time
  const double expected = 1.001 * std::sqrt(0.001 / 1.001) - 0.001;  // 0.0306
  CHECK_NEAR(env.level(), expected, expected * 0.02);
}

TEST(env_retrigger_continues_from_the_present_level) {
  const AdsrParams p = Params(0.02f, 0.1f, 0.8f, 0.5f);
  Adsr env;
  env.GateOn();
  for (int i = 0; i < 9600; ++i) env.Next(p);
  env.GateOff();
  for (int i = 0; i < 4800; ++i) env.Next(p);
  const float before = env.level();
  CHECK(before > 0.05f && before < 0.8f);
  env.GateOn();
  const float after = env.Next(p);
  CHECK(after > before);            // goes up from where it was
  CHECK(after - before < 0.01f);    // and does not jump
  CHECK(env.stage() == Adsr::kAttack);
}

TEST(env_fast_off_takes_about_5_ms) {
  const AdsrParams p = Params(0.0f, 0.1f, 1.0f, 5.0f);  // RELEASE knob at 5 s
  Adsr env;
  env.GateOn();
  env.Next(p);
  env.FastOff();
  const int n = SamplesUntilStageEnds(&env, p, Adsr::kFastRelease, 100000);
  CHECK_NEAR(n, 240, 4);
  CHECK(!env.active());
}

TEST(env_idle_stays_at_zero) {
  const AdsrParams p = Params(0.01f, 0.1f, 0.5f, 0.1f);
  Adsr env;
  for (int i = 0; i < 100; ++i) CHECK_NEAR(env.Next(p), 0.0, 0.0);
  env.GateOff();  // a note-off with nothing playing changes nothing
  CHECK(!env.active());
}
