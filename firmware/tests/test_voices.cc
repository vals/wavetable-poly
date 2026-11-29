// Voice allocation and stealing (DESIGN.md section 6: "when full, steal the
// quietest released voice, else the oldest").
#include "../core/voice_allocator.h"
#include "test.h"

using wtp::VoiceAllocator;

namespace {

struct Fixture {
  VoiceAllocator a;
  float level[wtp::kMaxVoices];
  explicit Fixture(int voices = 8) {
    a.Init(voices);
    for (float& l : level) l = 1.0f;
  }
  int On(int note, bool* was_sounding = nullptr) {
    return a.NoteOn(static_cast<uint8_t>(note), level, was_sounding);
  }
  // Notes 60..67 on voices 0..7.
  void Fill() {
    for (int i = 0; i < 8; ++i) On(60 + i);
  }
};

}  // namespace

TEST(voices_first_eight_notes_get_eight_voices) {
  Fixture f;
  for (int i = 0; i < 8; ++i) {
    bool was_sounding = true;
    CHECK_EQ(f.On(60 + i, &was_sounding), i);
    CHECK(!was_sounding);
  }
  CHECK_EQ(f.a.ActiveMask(), 0xFF);
}

TEST(voices_steal_quietest_released) {
  Fixture f;
  f.Fill();
  CHECK_EQ(f.a.NoteOff(61), 1u << 1);
  CHECK_EQ(f.a.NoteOff(63), 1u << 3);
  CHECK_EQ(f.a.NoteOff(65), 1u << 5);
  f.level[1] = 0.5f;
  f.level[3] = 0.1f;  // the quietest of the released ones
  f.level[5] = 0.3f;
  f.level[0] = 0.01f;  // quieter still, but its key is down: not a candidate
  bool was_sounding = false;
  CHECK_EQ(f.On(80, &was_sounding), 3);
  CHECK(was_sounding);
  CHECK_EQ(f.On(81), 5);
  CHECK_EQ(f.On(82), 1);
  // No released voice is left: now the oldest goes.
  CHECK_EQ(f.On(83), 0);
}

TEST(voices_steal_oldest_when_none_is_released) {
  Fixture f;
  f.Fill();
  f.level[5] = 0.001f;  // level plays no part when every key is down
  CHECK_EQ(f.On(80), 0);
  CHECK_EQ(f.On(81), 1);
  CHECK_EQ(f.On(82), 2);
  CHECK_EQ(f.a.note(0), 80);
  CHECK_EQ(f.a.note(3), 63);
}

TEST(voices_a_released_voice_goes_before_an_older_held_one) {
  Fixture f;
  f.Fill();
  f.a.NoteOff(66);
  f.level[6] = 0.99f;  // still loud, but it is the only one in release
  CHECK_EQ(f.On(80), 6);
}

TEST(voices_idle_voice_used_before_any_stealing) {
  Fixture f;
  f.Fill();
  f.a.NoteOff(62);
  f.a.NoteOff(64);
  f.a.VoiceFinished(4);  // voice 4's release has ended; voice 2 is still releasing
  bool was_sounding = true;
  CHECK_EQ(f.On(80, &was_sounding), 4);
  CHECK(!was_sounding);
}

TEST(voices_longest_idle_voice_first) {
  Fixture f;
  f.Fill();
  for (int n = 60; n < 68; ++n) f.a.NoteOff(n);
  f.a.VoiceFinished(5);
  f.a.VoiceFinished(2);
  f.a.VoiceFinished(7);
  CHECK_EQ(f.On(70), 5);
  CHECK_EQ(f.On(71), 2);
  CHECK_EQ(f.On(72), 7);
}

TEST(voices_same_note_retriggers_its_voice) {
  Fixture f;
  CHECK_EQ(f.On(60), 0);
  CHECK_EQ(f.On(64), 1);
  bool was_sounding = false;
  CHECK_EQ(f.On(60, &was_sounding), 0);
  CHECK(was_sounding);
  CHECK_EQ(f.a.ActiveMask(), 0x03);
  // Also while it is in its release.
  f.a.NoteOff(64);
  CHECK_EQ(f.On(64, &was_sounding), 1);
  CHECK(was_sounding);
  CHECK(f.a.state(1) == VoiceAllocator::kHeld);
}

TEST(voices_sustain_pedal_holds_released_keys) {
  Fixture f;
  CHECK_EQ(f.a.SetSustain(true), 0u);
  f.On(60);
  f.On(64);
  CHECK_EQ(f.a.NoteOff(60), 0u);  // nothing starts its release
  CHECK(f.a.state(0) == VoiceAllocator::kSustained);
  CHECK(f.a.state(1) == VoiceAllocator::kHeld);
  // Pedal up: only the voice whose key is up is released.
  CHECK_EQ(f.a.SetSustain(false), 1u << 0);
  CHECK(f.a.state(0) == VoiceAllocator::kReleased);
  CHECK(f.a.state(1) == VoiceAllocator::kHeld);
  CHECK_EQ(f.a.NoteOff(64), 1u << 1);
}

TEST(voices_pedal_held_voices_are_not_released_voices) {
  Fixture f;
  f.a.SetSustain(true);
  f.Fill();
  for (int n = 60; n < 68; ++n) f.a.NoteOff(n);
  f.level[6] = 0.01f;  // quiet, but held by the pedal, so not "released"
  CHECK_EQ(f.On(80), 0);  // the oldest
  CHECK_EQ(f.On(81), 1);
}

TEST(voices_note_off_for_a_note_not_playing) {
  Fixture f;
  f.On(60);
  CHECK_EQ(f.a.NoteOff(99), 0u);
  CHECK_EQ(f.a.ActiveMask(), 0x01);
}

TEST(voices_all_keys_up_and_release_all) {
  Fixture f;
  f.a.SetSustain(true);
  f.On(60);
  f.On(62);
  f.a.NoteOff(60);
  CHECK_EQ(f.a.AllKeysUp(), 0u);  // the pedal still holds both
  CHECK(f.a.state(1) == VoiceAllocator::kSustained);
  CHECK_EQ(f.a.ReleaseAll(), 0x03u);
  CHECK(f.a.state(0) == VoiceAllocator::kReleased);
  CHECK(f.a.state(1) == VoiceAllocator::kReleased);
}

TEST(voices_voice_count_can_be_reduced) {
  Fixture f;
  f.Fill();
  CHECK_EQ(f.a.SetNumVoices(4), 0xF0u);  // voices 4..7 must be faded out
  for (int v = 4; v < 8; ++v) f.a.VoiceFinished(v);
  for (int i = 0; i < 6; ++i) CHECK(f.On(80 + i) < 4);
  CHECK_EQ(f.a.ActiveMask(), 0x0F);
}

TEST(voices_sixteen_voices) {
  Fixture f(16);
  for (int i = 0; i < 16; ++i) CHECK_EQ(f.On(40 + i), i);
  CHECK_EQ(f.On(90), 0);
}
