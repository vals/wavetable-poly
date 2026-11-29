// Decides which voice plays a note. Pure bookkeeping, no audio.
//
// DESIGN.md section 6: "8 voices; when full, steal the quietest released
// voice, else the oldest."
//
// Order of choice for a new note:
//   1. a voice already sounding the same note (it is retriggered);   [CHOSEN]
//   2. the idle voice that has been idle longest;                    [CHOSEN]
//   3. the quietest voice in its release;                            [DESIGN]
//   4. the voice whose note started first.                           [DESIGN]
// A voice whose key is up but which the sustain pedal is holding does not
// count as released: it is still sounding at full level.
#ifndef WTP_VOICE_ALLOCATOR_H_
#define WTP_VOICE_ALLOCATOR_H_

#include <cstdint>

#include "config.h"

namespace wtp {

class VoiceAllocator {
 public:
  enum State : uint8_t {
    kIdle = 0,
    kHeld,       // key down
    kSustained,  // key up, held by the sustain pedal
    kReleased    // envelope in its release
  };

  void Init(int num_voices);

  // Changes the number of voices in use. Returns a bit mask of voices at or
  // above the new count that are still sounding; the caller fades them out.
  uint32_t SetNumVoices(int num_voices);
  int num_voices() const { return num_voices_; }

  // Chooses the voice for a new note. levels[v] is the current output level
  // of voice v. *was_sounding is set if the chosen voice was not idle.
  int NoteOn(uint8_t note, const float* levels, bool* was_sounding);

  // Each of these returns a bit mask of the voices that must start their
  // release now.
  uint32_t NoteOff(uint8_t note);
  uint32_t SetSustain(bool down);
  uint32_t AllKeysUp();   // as if every key were lifted; the pedal still holds
  uint32_t ReleaseAll();  // everything, pedal or not

  // The caller reports that a voice's envelope has reached zero.
  void VoiceFinished(int voice);

  State state(int voice) const { return slot_[voice].state; }
  uint8_t note(int voice) const { return slot_[voice].note; }
  bool sustain() const { return sustain_; }
  uint32_t ActiveMask() const;

 private:
  struct Slot {
    State state;
    uint8_t note;
    uint32_t stamp;  // sounding: when the note started. idle: when it went idle.
  };
  Slot slot_[kMaxVoices];
  int num_voices_;
  uint32_t clock_;
  bool sustain_;
};

}  // namespace wtp

#endif  // WTP_VOICE_ALLOCATOR_H_
