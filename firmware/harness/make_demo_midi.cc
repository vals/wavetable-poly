// Writes the demo MIDI file: about 20 seconds that use every MIDI feature the
// engine handles (notes, velocity, pitch bend, sustain pedal, mod wheel) and
// ask for more than 8 voices twice.
#include <cstdio>
#include <vector>

#include "midi_file.h"

namespace {

const int kTicksPerQuarter = 480;
const int kUsPerQuarter = 500000;  // 120 beats a minute: 960 ticks = 1 second

std::vector<MidiTrackEvent> g_events;

uint32_t Ticks(double seconds) { return static_cast<uint32_t>(seconds * 960.0 + 0.5); }

void Add(double seconds, int status, int d1, int d2) {
  MidiTrackEvent e;
  e.tick = Ticks(seconds);
  e.bytes[0] = static_cast<uint8_t>(status);
  e.bytes[1] = static_cast<uint8_t>(d1);
  e.bytes[2] = static_cast<uint8_t>(d2);
  e.size = 3;
  g_events.push_back(e);
}

void Note(double start, double length, int note, int velocity) {
  Add(start, 0x90, note, velocity);
  Add(start + length, 0x80, note, 64);
}

void Bend(double seconds, int value) {  // -8192 .. 8191
  const int v = value + 8192;
  Add(seconds, 0xE0, v & 0x7F, (v >> 7) & 0x7F);
}

void Controller(double seconds, int number, int value) { Add(seconds, 0xB0, number, value); }

}  // namespace

int main(int argc, char** argv) {
  if (argc != 2) {
    std::fprintf(stderr, "usage: make_demo_midi OUT.mid\n");
    return 1;
  }

  // 0-8 s: four chords, two seconds each, strummed 25 ms apart.
  const int chords[4][6] = {
      {45, 52, 60, 67, 71, 0},   // A minor 9
      {41, 48, 57, 64, 69, 0},   // F major 7
      {48, 55, 64, 67, 72, 0},   // C
      {43, 50, 59, 62, 67, 71},  // G
  };
  for (int c = 0; c < 4; ++c) {
    for (int n = 0; n < 6 && chords[c][n]; ++n) {
      Note(2.0 * c + 0.025 * n, (c == 3 ? 1.6 : 1.85) - 0.025 * n, chords[c][n], 84 + 6 * n);
    }
  }
  // Mod wheel up and back down over the third and fourth chords.
  for (int i = 0; i <= 64; ++i) {
    const int v = i <= 32 ? i * 127 / 32 : (64 - i) * 127 / 32;
    Controller(4.0 + 3.5 * i / 64.0, 1, v);
  }

  // 8-11.3 s: a melody over a held bass note, with a pitch bend.
  Note(8.0, 3.3, 45, 80);
  const int melody[][2] = {{76, 100}, {74, 90}, {72, 105}, {69, 95}, {67, 110}};
  const double starts[] = {8.0, 8.5, 9.0, 10.5, 10.9};
  const double lengths[] = {0.45, 0.45, 1.4, 0.35, 0.4};
  for (int i = 0; i < 5; ++i) Note(starts[i], lengths[i], melody[i][0], melody[i][1]);
  for (int i = 0; i <= 40; ++i) {  // bend up a whole tone and back during the long note
    const double t = 9.3 + 1.0 * i / 40.0;
    const int v = i <= 20 ? i * 8191 / 20 : (40 - i) * 8191 / 20;
    Bend(t, v);
  }

  // 12-16.2 s: sustain pedal down, then twelve notes: more than the 8 voices.
  Controller(12.0, 64, 127);
  const int arp[12] = {45, 52, 57, 60, 64, 69, 72, 76, 81, 84, 88, 93};
  for (int i = 0; i < 12; ++i) Note(12.1 + 0.3 * i, 0.2, arp[i], 70 + 4 * i);
  Controller(16.2, 64, 0);

  // 17.5-20 s: nine keys at once, soft to loud from the bottom.
  const int big[9] = {36, 43, 48, 52, 55, 60, 64, 67, 72};
  for (int i = 0; i < 9; ++i) Note(17.5, 2.5, big[i], 60 + 7 * i);

  if (!WriteMidiFile(argv[1], g_events, kTicksPerQuarter, kUsPerQuarter)) {
    std::fprintf(stderr, "make_demo_midi: cannot write %s\n", argv[1]);
    return 1;
  }
  std::printf("%s: %zu MIDI messages\n", argv[1], g_events.size());
  return 0;
}
