// Standard MIDI file reading (formats 0 and 1) and a minimal writer used to
// make the demo file.
#ifndef WTP_HARNESS_MIDI_FILE_H_
#define WTP_HARNESS_MIDI_FILE_H_

#include <cstdint>
#include <string>
#include <vector>

// A channel message with its time in seconds from the start of the file.
struct MidiFileEvent {
  double seconds;
  uint8_t bytes[3];
  int size;
};

// Reads every channel message of every track, merged in time order with the
// file's tempo changes applied. Meta and system exclusive events are skipped.
bool ReadMidiFile(const std::string& path, std::vector<MidiFileEvent>* events,
                  std::string* error);
bool ParseMidiFile(const std::vector<uint8_t>& data, std::vector<MidiFileEvent>* events,
                   std::string* error);

struct MidiTrackEvent {
  uint32_t tick;
  uint8_t bytes[3];
  int size;
};

// Format 0 file with one tempo. Events are sorted by tick (order kept within
// a tick).
std::vector<uint8_t> EncodeMidiFile(std::vector<MidiTrackEvent> events,
                                    int ticks_per_quarter, int us_per_quarter);
bool WriteMidiFile(const std::string& path, const std::vector<MidiTrackEvent>& events,
                   int ticks_per_quarter, int us_per_quarter);

#endif  // WTP_HARNESS_MIDI_FILE_H_
