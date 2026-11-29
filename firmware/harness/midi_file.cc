#include "midi_file.h"

#include <algorithm>
#include <cstdio>

namespace {

struct Reader {
  const std::vector<uint8_t>& d;
  size_t pos;
  size_t end;
  bool ok;

  uint8_t U8() {
    if (pos >= end) {
      ok = false;
      return 0;
    }
    return d[pos++];
  }
  uint32_t Be(int bytes) {
    uint32_t v = 0;
    for (int i = 0; i < bytes; ++i) v = (v << 8) | U8();
    return v;
  }
  uint32_t VarLen() {
    uint32_t v = 0;
    for (int i = 0; i < 4; ++i) {
      const uint8_t b = U8();
      v = (v << 7) | (b & 0x7F);
      if (!(b & 0x80)) break;
    }
    return v;
  }
  void Skip(size_t n) {
    if (pos + n > end) {
      ok = false;
      pos = end;
    } else {
      pos += n;
    }
  }
};

struct RawEvent {
  uint32_t tick;
  bool is_tempo;
  uint32_t tempo;
  uint8_t bytes[3];
  int size;
};

void PutVarLen(std::vector<uint8_t>* out, uint32_t v) {
  uint8_t buf[5];
  int n = 0;
  buf[n++] = v & 0x7F;
  while ((v >>= 7) != 0) buf[n++] = static_cast<uint8_t>((v & 0x7F) | 0x80);
  while (n) out->push_back(buf[--n]);
}

void PutBe(std::vector<uint8_t>* out, uint32_t v, int bytes) {
  for (int i = bytes - 1; i >= 0; --i) out->push_back(static_cast<uint8_t>(v >> (8 * i)));
}

}  // namespace

bool ParseMidiFile(const std::vector<uint8_t>& data, std::vector<MidiFileEvent>* events,
                   std::string* error) {
  events->clear();
  Reader r{data, 0, data.size(), true};
  if (data.size() < 14 || data[0] != 'M' || data[1] != 'T' || data[2] != 'h' ||
      data[3] != 'd') {
    *error = "not a standard MIDI file (no MThd header)";
    return false;
  }
  r.pos = 4;
  const uint32_t header_len = r.Be(4);
  const uint32_t format = r.Be(2);
  const uint32_t tracks = r.Be(2);
  const uint32_t division = r.Be(2);
  if (header_len < 6) {
    *error = "bad header length";
    return false;
  }
  r.Skip(header_len - 6);
  if (format > 1) {
    *error = "MIDI file format 2 is not supported";
    return false;
  }
  if (division & 0x8000 || division == 0) {
    *error = "SMPTE time division is not supported";
    return false;
  }

  std::vector<RawEvent> raw;
  for (uint32_t t = 0; t < tracks && r.ok && r.pos + 8 <= data.size(); ++t) {
    const bool is_track = data[r.pos] == 'M' && data[r.pos + 1] == 'T' &&
                          data[r.pos + 2] == 'r' && data[r.pos + 3] == 'k';
    r.pos += 4;
    const uint32_t len = r.Be(4);
    if (r.pos + len > data.size()) {
      *error = "track runs past the end of the file";
      return false;
    }
    if (!is_track) {  // unknown chunk
      r.pos += len;
      --t;
      continue;
    }
    Reader tr{data, r.pos, r.pos + len, true};
    r.pos += len;
    uint32_t tick = 0;
    uint8_t status = 0;
    while (tr.ok && tr.pos < tr.end) {
      tick += tr.VarLen();
      uint8_t b = tr.U8();
      if (b == 0xFF) {
        const uint8_t type = tr.U8();
        const uint32_t n = tr.VarLen();
        if (type == 0x51 && n == 3) {
          RawEvent e{};
          e.tick = tick;
          e.is_tempo = true;
          e.tempo = tr.Be(3);
          raw.push_back(e);
        } else {
          tr.Skip(n);
        }
        if (type == 0x2F) break;
        continue;
      }
      if (b == 0xF0 || b == 0xF7) {
        tr.Skip(tr.VarLen());
        continue;
      }
      RawEvent e{};
      e.tick = tick;
      if (b & 0x80) {
        status = b;
        b = tr.U8();
      } else if (status == 0) {
        *error = "data byte with no status";
        return false;
      }
      const uint8_t kind = status & 0xF0;
      e.bytes[0] = status;
      e.bytes[1] = b;
      e.size = 2;
      if (kind != 0xC0 && kind != 0xD0) {
        e.bytes[2] = tr.U8();
        e.size = 3;
      }
      raw.push_back(e);
    }
    if (!tr.ok) {
      *error = "track is cut short";
      return false;
    }
  }

  std::stable_sort(raw.begin(), raw.end(),
                   [](const RawEvent& a, const RawEvent& b) { return a.tick < b.tick; });
  double seconds = 0.0;
  double us_per_quarter = 500000.0;
  uint32_t last_tick = 0;
  for (const RawEvent& e : raw) {
    seconds += static_cast<double>(e.tick - last_tick) * us_per_quarter /
               static_cast<double>(division) * 1e-6;
    last_tick = e.tick;
    if (e.is_tempo) {
      us_per_quarter = static_cast<double>(e.tempo);
      continue;
    }
    MidiFileEvent out;
    out.seconds = seconds;
    out.size = e.size;
    for (int i = 0; i < 3; ++i) out.bytes[i] = e.bytes[i];
    events->push_back(out);
  }
  return true;
}

bool ReadMidiFile(const std::string& path, std::vector<MidiFileEvent>* events,
                  std::string* error) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) {
    *error = "cannot open " + path;
    return false;
  }
  std::vector<uint8_t> data;
  uint8_t buf[4096];
  size_t n;
  while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) data.insert(data.end(), buf, buf + n);
  std::fclose(f);
  return ParseMidiFile(data, events, error);
}

std::vector<uint8_t> EncodeMidiFile(std::vector<MidiTrackEvent> events,
                                    int ticks_per_quarter, int us_per_quarter) {
  std::stable_sort(
      events.begin(), events.end(),
      [](const MidiTrackEvent& a, const MidiTrackEvent& b) { return a.tick < b.tick; });
  std::vector<uint8_t> track;
  PutVarLen(&track, 0);
  track.push_back(0xFF);
  track.push_back(0x51);
  track.push_back(3);
  PutBe(&track, static_cast<uint32_t>(us_per_quarter), 3);
  uint32_t tick = 0;
  for (const MidiTrackEvent& e : events) {
    PutVarLen(&track, e.tick - tick);
    tick = e.tick;
    for (int i = 0; i < e.size; ++i) track.push_back(e.bytes[i]);
  }
  PutVarLen(&track, 0);
  track.push_back(0xFF);
  track.push_back(0x2F);
  track.push_back(0);

  std::vector<uint8_t> out = {'M', 'T', 'h', 'd'};
  PutBe(&out, 6, 4);
  PutBe(&out, 0, 2);  // format 0
  PutBe(&out, 1, 2);  // one track
  PutBe(&out, static_cast<uint32_t>(ticks_per_quarter), 2);
  out.insert(out.end(), {'M', 'T', 'r', 'k'});
  PutBe(&out, static_cast<uint32_t>(track.size()), 4);
  out.insert(out.end(), track.begin(), track.end());
  return out;
}

bool WriteMidiFile(const std::string& path, const std::vector<MidiTrackEvent>& events,
                   int ticks_per_quarter, int us_per_quarter) {
  const std::vector<uint8_t> data = EncodeMidiFile(events, ticks_per_quarter, us_per_quarter);
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  const bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size();
  return std::fclose(f) == 0 && ok;
}
