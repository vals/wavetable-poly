// MIDI byte-stream parser. Feed it the bytes as they arrive from the UART; it
// returns complete channel messages. Handles running status, real-time bytes
// in the middle of a message, and skips system exclusive and system common.
#ifndef WTP_MIDI_H_
#define WTP_MIDI_H_

#include <cstdint>

namespace wtp {

struct MidiMessage {
  enum Type : uint8_t {
    kNoteOff,
    kNoteOn,
    kPolyPressure,
    kControlChange,
    kProgramChange,
    kChannelPressure,
    kPitchBend
  };
  Type type;
  uint8_t channel;  // 0..15
  uint8_t data1;
  uint8_t data2;

  // Pitch bend as a signed 14-bit value: -8192 .. +8191, 0 = centre.
  int bend() const { return ((static_cast<int>(data2) << 7) | data1) - 8192; }
};

class MidiParser {
 public:
  MidiParser() { Reset(); }
  void Reset();

  // Returns true when `byte` completes a channel message, written to *out.
  // A note-on with velocity 0 is reported as a note-off.
  bool Parse(uint8_t byte, MidiMessage* out);

 private:
  uint8_t status_;   // running status, 0 = none
  uint8_t data_[2];
  uint8_t count_;
  bool in_sysex_;
};

}  // namespace wtp

#endif  // WTP_MIDI_H_
