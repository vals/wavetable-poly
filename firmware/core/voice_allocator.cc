#include "voice_allocator.h"

namespace wtp {

void VoiceAllocator::Init(int num_voices) {
  for (int v = 0; v < kMaxVoices; ++v) {
    slot_[v].state = kIdle;
    slot_[v].note = 0;
    slot_[v].stamp = static_cast<uint32_t>(v);  // first notes take voices 0, 1, 2...
  }
  clock_ = kMaxVoices;
  sustain_ = false;
  num_voices_ = kDefaultVoices;
  SetNumVoices(num_voices);
}

uint32_t VoiceAllocator::SetNumVoices(int num_voices) {
  if (num_voices < 1) num_voices = 1;
  if (num_voices > kMaxVoices) num_voices = kMaxVoices;
  num_voices_ = num_voices;
  uint32_t mask = 0;
  for (int v = num_voices_; v < kMaxVoices; ++v) {
    if (slot_[v].state != kIdle) {
      slot_[v].state = kReleased;
      mask |= 1u << v;
    }
  }
  return mask;
}

int VoiceAllocator::NoteOn(uint8_t note, const float* levels, bool* was_sounding) {
  int chosen = -1;

  // 1. Same note already sounding.
  for (int v = 0; v < num_voices_; ++v) {
    if (slot_[v].state != kIdle && slot_[v].note == note) {
      chosen = v;
      break;
    }
  }
  // 2. Idle for the longest time.
  if (chosen < 0) {
    for (int v = 0; v < num_voices_; ++v) {
      if (slot_[v].state == kIdle &&
          (chosen < 0 || slot_[v].stamp < slot_[chosen].stamp)) {
        chosen = v;
      }
    }
  }
  // 3. Quietest released.
  if (chosen < 0) {
    for (int v = 0; v < num_voices_; ++v) {
      if (slot_[v].state == kReleased &&
          (chosen < 0 || levels[v] < levels[chosen])) {
        chosen = v;
      }
    }
  }
  // 4. Oldest.
  if (chosen < 0) {
    chosen = 0;
    for (int v = 1; v < num_voices_; ++v) {
      if (slot_[v].stamp < slot_[chosen].stamp) chosen = v;
    }
  }

  if (was_sounding) *was_sounding = slot_[chosen].state != kIdle;
  slot_[chosen].state = kHeld;
  slot_[chosen].note = note;
  slot_[chosen].stamp = clock_++;
  return chosen;
}

uint32_t VoiceAllocator::NoteOff(uint8_t note) {
  uint32_t mask = 0;
  for (int v = 0; v < kMaxVoices; ++v) {
    if (slot_[v].state == kHeld && slot_[v].note == note) {
      if (sustain_) {
        slot_[v].state = kSustained;
      } else {
        slot_[v].state = kReleased;
        mask |= 1u << v;
      }
    }
  }
  return mask;
}

uint32_t VoiceAllocator::SetSustain(bool down) {
  sustain_ = down;
  uint32_t mask = 0;
  if (!down) {
    for (int v = 0; v < kMaxVoices; ++v) {
      if (slot_[v].state == kSustained) {
        slot_[v].state = kReleased;
        mask |= 1u << v;
      }
    }
  }
  return mask;
}

uint32_t VoiceAllocator::AllKeysUp() {
  uint32_t mask = 0;
  for (int v = 0; v < kMaxVoices; ++v) {
    if (slot_[v].state == kHeld) {
      if (sustain_) {
        slot_[v].state = kSustained;
      } else {
        slot_[v].state = kReleased;
        mask |= 1u << v;
      }
    }
  }
  return mask;
}

uint32_t VoiceAllocator::ReleaseAll() {
  uint32_t mask = 0;
  for (int v = 0; v < kMaxVoices; ++v) {
    if (slot_[v].state == kHeld || slot_[v].state == kSustained) {
      slot_[v].state = kReleased;
      mask |= 1u << v;
    } else if (slot_[v].state == kReleased) {
      mask |= 1u << v;
    }
  }
  return mask;
}

void VoiceAllocator::VoiceFinished(int voice) {
  slot_[voice].state = kIdle;
  slot_[voice].stamp = clock_++;
}

uint32_t VoiceAllocator::ActiveMask() const {
  uint32_t mask = 0;
  for (int v = 0; v < kMaxVoices; ++v) {
    if (slot_[v].state != kIdle) mask |= 1u << v;
  }
  return mask;
}

}  // namespace wtp
