#include "midi.h"

namespace wtp {

void MidiParser::Reset() {
  status_ = 0;
  data_[0] = data_[1] = 0;
  count_ = 0;
  in_sysex_ = false;
}

bool MidiParser::Parse(uint8_t byte, MidiMessage* out) {
  // Real-time bytes (clock, start, stop, active sensing...) may arrive between
  // the bytes of another message and must not disturb it.
  if (byte >= 0xF8) return false;

  if (byte & 0x80) {
    count_ = 0;
    if (byte == 0xF0) {
      in_sysex_ = true;
      status_ = 0;
    } else if (byte >= 0xF0) {
      // System common (F1..F6) and end of exclusive (F7): not used here.
      // They cancel running status, so their data bytes are dropped below.
      in_sysex_ = false;
      status_ = 0;
    } else {
      in_sysex_ = false;
      status_ = byte;
    }
    return false;
  }

  // Data byte.
  if (in_sysex_ || status_ == 0) return false;
  data_[count_++] = byte;
  const uint8_t kind = status_ & 0xF0;
  const uint8_t needed = (kind == 0xC0 || kind == 0xD0) ? 1 : 2;
  if (count_ < needed) return false;
  count_ = 0;  // status_ stays: running status

  out->channel = status_ & 0x0F;
  out->data1 = data_[0];
  out->data2 = needed == 2 ? data_[1] : 0;
  switch (kind) {
    case 0x80:
      out->type = MidiMessage::kNoteOff;
      break;
    case 0x90:
      out->type = out->data2 == 0 ? MidiMessage::kNoteOff : MidiMessage::kNoteOn;
      break;
    case 0xA0:
      out->type = MidiMessage::kPolyPressure;
      break;
    case 0xB0:
      out->type = MidiMessage::kControlChange;
      break;
    case 0xC0:
      out->type = MidiMessage::kProgramChange;
      break;
    case 0xD0:
      out->type = MidiMessage::kChannelPressure;
      break;
    default:
      out->type = MidiMessage::kPitchBend;
      break;
  }
  return true;
}

}  // namespace wtp
