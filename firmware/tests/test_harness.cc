// The desktop harness's own parts: MIDI files, the control script, PNG output.
#include <cstring>
#include <string>
#include <vector>

#include "../harness/control_script.h"
#include "../harness/midi_file.h"
#include "../harness/png_writer.h"
#include "helpers.h"
#include "test.h"

namespace {

MidiTrackEvent Event(uint32_t tick, int a, int b, int c) {
  MidiTrackEvent e;
  e.tick = tick;
  e.bytes[0] = static_cast<uint8_t>(a);
  e.bytes[1] = static_cast<uint8_t>(b);
  e.bytes[2] = static_cast<uint8_t>(c);
  e.size = 3;
  return e;
}

uint32_t Be32(const std::vector<uint8_t>& d, size_t at) {
  return (static_cast<uint32_t>(d[at]) << 24) | (static_cast<uint32_t>(d[at + 1]) << 16) |
         (static_cast<uint32_t>(d[at + 2]) << 8) | d[at + 3];
}

}  // namespace

TEST(midi_file_write_then_read) {
  std::vector<MidiTrackEvent> events = {
      Event(960, 0x80, 60, 64),  // given out of order: the writer sorts
      Event(0, 0x90, 60, 100),
      Event(480, 0xE0, 0x7F, 0x7F),
      Event(100000, 0xB0, 64, 127),  // a long gap: multi-byte delta time
  };
  const std::vector<uint8_t> file = EncodeMidiFile(events, 480, 500000);
  std::vector<MidiFileEvent> read;
  std::string error;
  CHECK(ParseMidiFile(file, &read, &error));
  CHECK_EQ(read.size(), 4);
  CHECK_EQ(read[0].bytes[0], 0x90);
  CHECK_NEAR(read[0].seconds, 0.0, 1e-9);
  CHECK_EQ(read[1].bytes[0], 0xE0);
  CHECK_NEAR(read[1].seconds, 0.5, 1e-9);  // 480 ticks at 120 beats a minute
  CHECK_EQ(read[2].bytes[0], 0x80);
  CHECK_NEAR(read[2].seconds, 1.0, 1e-9);
  CHECK_EQ(read[3].bytes[1], 64);
  CHECK_NEAR(read[3].seconds, 100000.0 / 960.0, 1e-9);
}

TEST(midi_file_two_tracks_tempo_change_running_status) {
  // Format 1, 96 ticks per quarter. Track 1: tempo doubles at tick 96.
  // Track 2: notes written with running status, a text event in between.
  const std::vector<uint8_t> file = {
      'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 1, 0, 2, 0, 96,
      'M', 'T', 'r', 'k', 0, 0, 0, 11,
      0x60, 0xFF, 0x51, 0x03, 0x03, 0xD0, 0x90,  // at tick 96: 250000 us per quarter
      0x00, 0xFF, 0x2F, 0x00,
      'M', 'T', 'r', 'k', 0, 0, 0, 23,
      0x00, 0x90, 60, 100,        // tick 0: note on
      0x60, 62, 100,              // tick 96: note on (running status)
      0x00, 0xFF, 0x01, 0x02, 'h', 'i',  // text
      0x60, 60, 0,                // tick 192: note on, velocity 0
      0x00, 0xC0, 5,              // program change: two bytes
      0x00, 0xFF, 0x2F, 0x00,
  };
  std::vector<MidiFileEvent> read;
  std::string error;
  CHECK(ParseMidiFile(file, &read, &error));
  CHECK_EQ(read.size(), 4);
  CHECK_NEAR(read[0].seconds, 0.0, 1e-9);
  CHECK_NEAR(read[1].seconds, 0.5, 1e-9);    // 96 ticks at the default 500000
  CHECK_EQ(read[1].bytes[0], 0x90);
  CHECK_EQ(read[1].bytes[1], 62);
  CHECK_NEAR(read[2].seconds, 0.75, 1e-9);   // 96 more at twice the speed
  CHECK_EQ(read[2].bytes[2], 0);
  CHECK_EQ(read[3].size, 2);
  CHECK_EQ(read[3].bytes[0], 0xC0);
}

TEST(midi_file_rejects_what_it_cannot_read) {
  std::vector<MidiFileEvent> read;
  std::string error;
  CHECK(!ParseMidiFile({'R', 'I', 'F', 'F', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, &read, &error));
  CHECK(!error.empty());
  // SMPTE time division.
  CHECK(!ParseMidiFile({'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, 0xE7, 40}, &read, &error));
  // A track that claims more bytes than the file has.
  CHECK(!ParseMidiFile({'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, 0, 96,
                        'M', 'T', 'r', 'k', 0, 0, 0, 50, 0x00, 0x90, 60, 100},
                       &read, &error));
}

TEST(script_lines) {
  ScriptCommand c;
  bool empty = false;
  std::string error;

  CHECK(ParseScriptLine("  # just a comment", &c, &empty, &error) && empty);
  CHECK(ParseScriptLine("", &c, &empty, &error) && empty);

  CHECK(ParseScriptLine("1.5 knob cutoff 0.25  # quarter", &c, &empty, &error) && !empty);
  CHECK(c.kind == ScriptCommand::kKnob && !c.ramp);
  CHECK_NEAR(c.time, 1.5, 0.0);
  CHECK_EQ(c.index, wtp::kPotCutoff);
  CHECK_NEAR(c.to, 0.25, 0.0);

  CHECK(ParseScriptLine("2 ramp envamt 0.5 1 3", &c, &empty, &error));
  CHECK(c.kind == ScriptCommand::kKnob && c.ramp);
  CHECK_EQ(c.index, wtp::kPotEnvAmt);
  CHECK_NEAR(c.from, 0.5, 0.0);
  CHECK_NEAR(c.to, 1.0, 0.0);
  CHECK_NEAR(c.duration, 3.0, 0.0);

  CHECK(ParseScriptLine("0 cv 2 -3.5", &c, &empty, &error));
  CHECK(c.kind == ScriptCommand::kCv);
  CHECK_EQ(c.index, 1);
  CHECK_NEAR(c.to, -3.5, 0.0);

  CHECK(ParseScriptLine("0 cvramp 1 -5 5 10", &c, &empty, &error));
  CHECK(c.kind == ScriptCommand::kCv && c.ramp && c.index == 0);

  CHECK(ParseScriptLine("4 set filter lp", &c, &empty, &error));
  CHECK(c.kind == ScriptCommand::kSet && c.name == "filter" && c.value == "lp");

  CHECK(ParseScriptLine("4 frame shot.png", &c, &empty, &error));
  CHECK(c.kind == ScriptCommand::kFrame && c.value == "shot.png");

  // Mistakes are reported, not guessed at.
  const char* bad[] = {"knob cutoff 0.5",      "1 knob volume 0.5", "1 knob cutoff 1.5",
                       "1 knob cutoff",        "1 cv 3 1.0",        "1 ramp cutoff 0 1",
                       "1 twiddle cutoff 0.5", "-1 knob cutoff 0.5", "1 knob cutoff abc"};
  for (const char* line : bad) CHECK(!ParseScriptLine(line, &c, &empty, &error));
}

TEST(script_settings) {
  wtp::Settings s;
  std::string error;
  const wtp::WavetableBank& bank = SharedBank();
  CHECK(ApplySetting("table", "sweep", bank, &s, &error) && s.table == 2);
  CHECK(ApplySetting("table", "3", bank, &s, &error) && s.table == 3);
  CHECK(!ApplySetting("table", "4", bank, &s, &error));
  CHECK(ApplySetting("filter", "hp", bank, &s, &error) && s.filter_mode == wtp::kFilterHighPass);
  CHECK(ApplySetting("filter", "BP", bank, &s, &error) && s.filter_mode == wtp::kFilterBandPass);
  CHECK(!ApplySetting("filter", "notch", bank, &s, &error));
  CHECK(ApplySetting("keytrack", "0.25", bank, &s, &error));
  CHECK_NEAR(s.key_tracking, 0.25, 1e-7);
  CHECK(!ApplySetting("keytrack", "2", bank, &s, &error));
  CHECK(ApplySetting("reverb_size", "0.9", bank, &s, &error));
  CHECK(ApplySetting("reverb_damping", "0.1", bank, &s, &error));
  CHECK(ApplySetting("voices", "16", bank, &s, &error) && s.num_voices == 16);
  CHECK(!ApplySetting("voices", "17", bank, &s, &error));
  CHECK(ApplySetting("channel", "10", bank, &s, &error) && s.midi_channel == 10);
  CHECK(ApplySetting("channel", "all", bank, &s, &error) && s.midi_channel == 0);
  CHECK(ApplySetting("mono", "1", bank, &s, &error) && s.mono);
  CHECK(!ApplySetting("unison", "2", bank, &s, &error));
}

TEST(png_file_structure) {
  // A 10 x 3 image with one white pixel at (9, 1).
  std::vector<uint8_t> pixels(30, 0);
  pixels[19] = 1;
  const std::vector<uint8_t> png = EncodePng1Bit(10, 3, pixels);
  const uint8_t signature[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  CHECK(std::memcmp(png.data(), signature, 8) == 0);
  CHECK_EQ(Be32(png, 8), 13);
  CHECK(std::memcmp(&png[12], "IHDR", 4) == 0);
  CHECK_EQ(Be32(png, 16), 10);  // width
  CHECK_EQ(Be32(png, 20), 3);   // height
  CHECK_EQ(png[24], 1);         // one bit per pixel
  CHECK_EQ(png[25], 0);         // greyscale
  CHECK_EQ(Be32(png, 29), 0x8246A3D8u);  // this header's CRC, from Python's zlib.crc32
  CHECK(std::memcmp(&png[37], "IDAT", 4) == 0);
  // zlib header, one stored block of 3 rows x (filter byte + 2 bytes).
  const size_t z = 41;
  CHECK_EQ(png[z], 0x78);
  CHECK_EQ(png[z + 2], 1);  // final block, stored
  CHECK_EQ(png[z + 3] | (png[z + 4] << 8), 9);
  CHECK_EQ((png[z + 5] | (png[z + 6] << 8)) ^ 0xFFFF, 9);
  const uint8_t rows[9] = {0, 0, 0, 0, 0x00, 0x40, 0, 0, 0};  // (9, 1): second byte, bit 6
  CHECK(std::memcmp(&png[z + 7], rows, 9) == 0);
  CHECK(std::memcmp(&png[png.size() - 8], "IEND", 4) == 0);
  CHECK_EQ(Be32(png, png.size() - 4), 0xAE426082u);  // the fixed CRC of an empty IEND
}
