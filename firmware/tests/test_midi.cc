// MIDI byte-stream parsing.
#include <initializer_list>
#include <vector>

#include "../core/midi.h"
#include "test.h"

using wtp::MidiMessage;
using wtp::MidiParser;

namespace {

std::vector<MidiMessage> Feed(MidiParser* parser, std::initializer_list<int> bytes) {
  std::vector<MidiMessage> out;
  MidiMessage m;
  for (int b : bytes) {
    if (parser->Parse(static_cast<uint8_t>(b), &m)) out.push_back(m);
  }
  return out;
}

}  // namespace

TEST(midi_note_on_and_off) {
  MidiParser p;
  auto m = Feed(&p, {0x90, 60, 100, 0x80, 60, 64});
  CHECK_EQ(m.size(), 2);
  CHECK(m[0].type == MidiMessage::kNoteOn);
  CHECK_EQ(m[0].channel, 0);
  CHECK_EQ(m[0].data1, 60);
  CHECK_EQ(m[0].data2, 100);
  CHECK(m[1].type == MidiMessage::kNoteOff);
  CHECK_EQ(m[1].data1, 60);
}

TEST(midi_channel_number) {
  MidiParser p;
  auto m = Feed(&p, {0x93, 60, 100, 0x8F, 60, 0});
  CHECK_EQ(m.size(), 2);
  CHECK_EQ(m[0].channel, 3);
  CHECK_EQ(m[1].channel, 15);
}

TEST(midi_note_on_with_velocity_zero_is_note_off) {
  MidiParser p;
  auto m = Feed(&p, {0x90, 60, 0});
  CHECK_EQ(m.size(), 1);
  CHECK(m[0].type == MidiMessage::kNoteOff);
  CHECK_EQ(m[0].data1, 60);
}

TEST(midi_running_status) {
  MidiParser p;
  auto m = Feed(&p, {0x90, 60, 100, 62, 101, 64, 0});
  CHECK_EQ(m.size(), 3);
  CHECK(m[0].type == MidiMessage::kNoteOn && m[0].data1 == 60 && m[0].data2 == 100);
  CHECK(m[1].type == MidiMessage::kNoteOn && m[1].data1 == 62 && m[1].data2 == 101);
  CHECK(m[2].type == MidiMessage::kNoteOff && m[2].data1 == 64);
}

TEST(midi_realtime_bytes_inside_a_message) {
  MidiParser p;
  // Clock (F8) and active sensing (FE) between the bytes of a note-on.
  auto m = Feed(&p, {0x90, 0xF8, 60, 0xFE, 100});
  CHECK_EQ(m.size(), 1);
  CHECK(m[0].type == MidiMessage::kNoteOn && m[0].data1 == 60 && m[0].data2 == 100);
  // Running status survives them.
  m = Feed(&p, {0xF8, 61, 0xFA, 90});
  CHECK_EQ(m.size(), 1);
  CHECK(m[0].type == MidiMessage::kNoteOn && m[0].data1 == 61 && m[0].data2 == 90);
}

TEST(midi_pitch_bend_is_14_bit_lsb_first) {
  MidiParser p;
  auto m = Feed(&p, {0xE0, 0x00, 0x40});
  CHECK_EQ(m.size(), 1);
  CHECK(m[0].type == MidiMessage::kPitchBend);
  CHECK_EQ(m[0].bend(), 0);
  m = Feed(&p, {0xE0, 0x7F, 0x7F});
  CHECK_EQ(m[0].bend(), 8191);
  m = Feed(&p, {0xE0, 0x00, 0x00});
  CHECK_EQ(m[0].bend(), -8192);
  m = Feed(&p, {0xE0, 0x01, 0x40});  // one step above centre: the first byte is the fine one
  CHECK_EQ(m[0].bend(), 1);
  m = Feed(&p, {0xE0, 0x00, 0x41});
  CHECK_EQ(m[0].bend(), 128);
}

TEST(midi_control_change) {
  MidiParser p;
  auto m = Feed(&p, {0xB2, 1, 127, 64, 0});
  CHECK_EQ(m.size(), 2);
  CHECK(m[0].type == MidiMessage::kControlChange);
  CHECK_EQ(m[0].channel, 2);
  CHECK_EQ(m[0].data1, 1);
  CHECK_EQ(m[0].data2, 127);
  CHECK(m[1].type == MidiMessage::kControlChange && m[1].data1 == 64 && m[1].data2 == 0);
}

TEST(midi_one_data_byte_messages) {
  MidiParser p;
  // Program change and channel pressure carry one data byte; what follows
  // must still line up.
  auto m = Feed(&p, {0xC0, 5, 0x90, 60, 100, 0xD0, 50, 51});
  CHECK_EQ(m.size(), 4);
  CHECK(m[0].type == MidiMessage::kProgramChange && m[0].data1 == 5);
  CHECK(m[1].type == MidiMessage::kNoteOn && m[1].data1 == 60);
  CHECK(m[2].type == MidiMessage::kChannelPressure && m[2].data1 == 50);
  CHECK(m[3].type == MidiMessage::kChannelPressure && m[3].data1 == 51);
}

TEST(midi_system_exclusive_is_skipped) {
  MidiParser p;
  auto m = Feed(&p, {0xF0, 0x7E, 0x10, 60, 100, 0xF7, 0x90, 60, 100});
  CHECK_EQ(m.size(), 1);
  CHECK(m[0].type == MidiMessage::kNoteOn);
  // Data after the end of an exclusive message, with no new status: dropped.
  m = Feed(&p, {0xF0, 1, 2, 0xF7, 60, 100});
  CHECK_EQ(m.size(), 0);
  // A real-time byte inside an exclusive message does not end it.
  m = Feed(&p, {0xF0, 1, 0xF8, 60, 100, 0xF7});
  CHECK_EQ(m.size(), 0);
}

TEST(midi_system_common_cancels_running_status) {
  MidiParser p;
  // F2 (song position) has two data bytes, which must not be read as a note.
  auto m = Feed(&p, {0x90, 60, 100, 0xF2, 61, 100, 62, 100});
  CHECK_EQ(m.size(), 1);
  CHECK_EQ(m[0].data1, 60);
}

TEST(midi_data_without_status_is_ignored) {
  MidiParser p;
  auto m = Feed(&p, {60, 100, 61, 100});
  CHECK_EQ(m.size(), 0);
}

TEST(midi_new_status_abandons_a_half_message) {
  MidiParser p;
  auto m = Feed(&p, {0x90, 60, 0x80, 61, 0});
  CHECK_EQ(m.size(), 1);
  CHECK(m[0].type == MidiMessage::kNoteOff && m[0].data1 == 61);
}
