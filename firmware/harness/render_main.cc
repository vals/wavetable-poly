// wtp_render: plays a MIDI file through the sound engine on the desktop.
// Writes the audio as a WAV file and display frames as PNG files.
//
// The harness stands in for the analog circuits on the board
// (docs/hardware.md): CV voltages go through the inverting input stage to
// become ADC readings, and the codec samples go through the inverting output
// stage, so the WAV file is the signal at the OUT L / OUT R jacks (to scale:
// full scale = the codec's full scale).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "../core/board.h"
#include "../core/display.h"
#include "control_script.h"
#include "engine_host.h"
#include "midi_file.h"
#include "png_writer.h"
#include "wav_writer.h"

namespace {

const char kUsage[] =
    "usage: wtp_render --midi FILE.mid --wav OUT.wav [options]\n"
    "  --script FILE          timed knob, CV, setting and frame commands\n"
    "                         (format: harness/control_script.h)\n"
    "  --knob NAME=POSITION   knob position 0..1 at the start; names: wave cutoff\n"
    "                         reso attack decay sustain release envamt reverb\n"
    "  --cv1 VOLTS            voltage at the CV 1 jack at the start (-5..+5)\n"
    "  --cv2 VOLTS            voltage at the CV 2 jack at the start\n"
    "  --set NAME=VALUE       menu setting at the start: table filter keytrack\n"
    "                         reverb_size reverb_damping voices channel mono\n"
    "  --frames-dir DIR       where display frames go (default: beside the WAV)\n"
    "  --frame-every SECONDS  write a display frame at this interval\n"
    "  --frame-at SECONDS     write one display frame at this time (repeatable)\n"
    "  --frame-scale N        image pixels per display pixel (default 4)\n"
    "  --tail SECONDS         keep going after the last event (default 3)\n";

struct Capture {
  double time;
  std::string file;
};

struct Ramp {
  bool is_cv;
  int index;
  double start, from, to, duration;
};

bool SplitPair(const std::string& text, std::string* name, std::string* value) {
  const size_t eq = text.find('=');
  if (eq == std::string::npos || eq == 0 || eq + 1 >= text.size()) return false;
  *name = text.substr(0, eq);
  *value = text.substr(eq + 1);
  return true;
}

int Fail(const std::string& message) {
  std::fprintf(stderr, "wtp_render: %s\n", message.c_str());
  return 1;
}

}  // namespace

int main(int argc, char** argv) {
  std::string midi_path, wav_path, script_path, frames_dir;
  std::vector<ScriptCommand> commands;
  std::vector<double> frame_at;
  double frame_every = 0.0;
  double tail = 3.0;
  int frame_scale = 4;

  // Knob positions when nothing else is said: a plain, audible patch.
  double pot[wtp::kNumPots] = {0.0, 0.6, 0.2, 0.05, 0.5, 0.7, 0.45, 0.5, 0.3};
  double cv[wtp::kNumCvs] = {0.0, 0.0};

  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--help" || arg == "-h") {
      std::fputs(kUsage, stdout);
      return 0;
    }
    if (i + 1 >= argc) return Fail("missing value after " + arg + "\n" + kUsage);
    const std::string value = argv[++i];
    double x = 0.0;
    std::string name, v;
    if (arg == "--midi") {
      midi_path = value;
    } else if (arg == "--wav") {
      wav_path = value;
    } else if (arg == "--script") {
      script_path = value;
    } else if (arg == "--frames-dir") {
      frames_dir = value;
    } else if (arg == "--knob") {
      const int p = SplitPair(value, &name, &v) ? PotFromName(name) : -1;
      if (p < 0 || !ParseNumber(v, &x) || x < 0.0 || x > 1.0) {
        return Fail("--knob needs NAME=POSITION with a position from 0 to 1, got " + value);
      }
      pot[p] = x;
    } else if (arg == "--cv1" || arg == "--cv2") {
      if (!ParseNumber(value, &x)) return Fail(arg + " needs a voltage");
      cv[arg == "--cv1" ? 0 : 1] = x;
    } else if (arg == "--set") {
      ScriptCommand c;
      c.kind = ScriptCommand::kSet;
      if (!SplitPair(value, &c.name, &c.value)) return Fail("--set needs NAME=VALUE");
      commands.push_back(c);
    } else if (arg == "--frame-every") {
      if (!ParseNumber(value, &frame_every) || frame_every <= 0.0) {
        return Fail("--frame-every needs a time in seconds");
      }
    } else if (arg == "--frame-at") {
      if (!ParseNumber(value, &x) || x < 0.0) return Fail("--frame-at needs a time in seconds");
      frame_at.push_back(x);
    } else if (arg == "--frame-scale") {
      if (!ParseNumber(value, &x) || x < 1.0 || x > 16.0) return Fail("--frame-scale is 1..16");
      frame_scale = static_cast<int>(x);
    } else if (arg == "--tail") {
      if (!ParseNumber(value, &tail) || tail < 0.0) return Fail("--tail needs a time in seconds");
    } else {
      return Fail("unknown option " + arg + "\n" + kUsage);
    }
  }
  if (midi_path.empty() || wav_path.empty()) return Fail(std::string("--midi and --wav are required\n") + kUsage);

  std::string error;
  std::vector<MidiFileEvent> midi;
  if (!ReadMidiFile(midi_path, &midi, &error)) return Fail(error);
  if (!script_path.empty() && !ReadScript(script_path, &commands, &error)) return Fail(error);

  if (frames_dir.empty()) {
    frames_dir = std::filesystem::path(wav_path).parent_path().string();
    if (frames_dir.empty()) frames_dir = ".";
  }

  // How long to run.
  double last = midi.empty() ? 0.0 : midi.back().seconds;
  for (const ScriptCommand& c : commands) last = std::max(last, c.time + c.duration);
  for (double t : frame_at) last = std::max(last, t);
  const double total = last + tail;
  const long blocks =
      static_cast<long>(std::ceil(total * wtp::kSampleRate / wtp::kBlockSize)) + 1;
  const double block_s = static_cast<double>(wtp::kBlockSize) / wtp::kSampleRate;

  // Display frames to capture.
  std::vector<Capture> captures;
  for (const ScriptCommand& c : commands) {
    if (c.kind == ScriptCommand::kFrame) captures.push_back({c.time, c.value});
  }
  for (double t : frame_at) {
    char name[64];
    std::snprintf(name, sizeof(name), "frame_at_%07.3fs.png", t);
    captures.push_back({t, name});
  }
  if (frame_every > 0.0) {
    int n = 1;
    for (double t = frame_every; t <= total; t += frame_every, ++n) {
      char name[64];
      std::snprintf(name, sizeof(name), "frame_%04d_%07.3fs.png", n, t);
      captures.push_back({t, name});
    }
  }
  std::stable_sort(captures.begin(), captures.end(),
                   [](const Capture& a, const Capture& b) { return a.time < b.time; });
  if (!captures.empty()) {
    std::error_code ec;
    std::filesystem::create_directories(frames_dir, ec);
  }

  EngineHost host;
  wtp::Synth& synth = *host.synth;

  std::vector<float> left, right;
  left.reserve(static_cast<size_t>(blocks) * wtp::kBlockSize);
  right.reserve(static_cast<size_t>(blocks) * wtp::kBlockSize);

  std::vector<Ramp> ramps;
  size_t next_command = 0, next_midi = 0, next_capture = 0;
  int frames_written = 0, max_voices = 0;
  double peak = 0.0, sum_squares = 0.0;
  float codec_l[wtp::kBlockSize], codec_r[wtp::kBlockSize];

  for (long b = 0; b < blocks; ++b) {
    const double t = static_cast<double>(b) * block_s;

    // Script commands due by now.
    for (; next_command < commands.size() && commands[next_command].time <= t; ++next_command) {
      const ScriptCommand& c = commands[next_command];
      if (c.kind == ScriptCommand::kSet) {
        if (!ApplySetting(c.name, c.value, host.bank, &synth.settings(), &error)) {
          return Fail(error);
        }
      } else if (c.kind == ScriptCommand::kKnob || c.kind == ScriptCommand::kCv) {
        const bool is_cv = c.kind == ScriptCommand::kCv;
        ramps.erase(std::remove_if(ramps.begin(), ramps.end(),
                                   [&](const Ramp& r) {
                                     return r.is_cv == is_cv && r.index == c.index;
                                   }),
                    ramps.end());
        if (c.ramp && c.duration > 0.0) {
          ramps.push_back({is_cv, c.index, c.time, c.from, c.to, c.duration});
        } else {
          (is_cv ? cv : pot)[c.index] = c.to;
        }
      }
    }
    for (size_t i = 0; i < ramps.size();) {
      const Ramp& r = ramps[i];
      const double u = std::min(1.0, std::max(0.0, (t - r.start) / r.duration));
      (r.is_cv ? cv : pot)[r.index] = r.from + (r.to - r.from) * u;
      if (u >= 1.0) {
        ramps.erase(ramps.begin() + static_cast<long>(i));
      } else {
        ++i;
      }
    }

    // The analog side: pots read their position, CVs pass the inverting stage.
    for (int p = 0; p < wtp::kNumPots; ++p) synth.SetPotAdc(p, static_cast<float>(pot[p]));
    for (int c = 0; c < wtp::kNumCvs; ++c) {
      synth.SetCvAdc(c, wtp::board::CvAdcFromVolts(static_cast<float>(cv[c])));
    }

    // MIDI bytes due by now (at most 200 a block; the rest waits one block).
    int sent = 0;
    for (; next_midi < midi.size() && midi[next_midi].seconds <= t && sent < 200; ++next_midi) {
      for (int i = 0; i < midi[next_midi].size; ++i) synth.MidiByte(midi[next_midi].bytes[i]);
      sent += midi[next_midi].size;
    }

    synth.Process(codec_l, codec_r);
    for (int i = 0; i < wtp::kBlockSize; ++i) {
      const float l = wtp::board::JackFromCodec(codec_l[i]);
      const float r = wtp::board::JackFromCodec(codec_r[i]);
      left.push_back(l);
      right.push_back(r);
      peak = std::max(peak, static_cast<double>(std::max(std::fabs(l), std::fabs(r))));
      sum_squares += static_cast<double>(l) * l + static_cast<double>(r) * r;
    }
    max_voices = std::max(max_voices, synth.ActiveVoices());

    // Display frames due by now.
    for (; next_capture < captures.size() && captures[next_capture].time <= t; ++next_capture) {
      wtp::DisplayState state;
      synth.GetDisplayState(&state);
      wtp::Frame frame;
      wtp::DrawMainScreen(state, &frame);
      std::filesystem::path path(captures[next_capture].file);
      if (path.is_relative()) path = std::filesystem::path(frames_dir) / path;
      if (!WriteFramePng(path.string(), frame, frame_scale)) {
        return Fail("cannot write " + path.string());
      }
      ++frames_written;
    }
  }

  if (!WriteWav24(wav_path, left, right, static_cast<int>(wtp::kSampleRate))) {
    return Fail("cannot write " + wav_path);
  }

  const double seconds = static_cast<double>(left.size()) / wtp::kSampleRate;
  const double rms = std::sqrt(sum_squares / (2.0 * static_cast<double>(left.size())));
  std::printf("%s: %.2f s, %zu MIDI messages\n", wav_path.c_str(), seconds, midi.size());
  std::printf("  peak %.1f dBFS, RMS %.1f dBFS, samples limited at full scale: %u\n",
              peak > 0.0 ? 20.0 * std::log10(peak) : -999.0,
              rms > 0.0 ? 20.0 * std::log10(rms) : -999.0, synth.clipped_samples());
  std::printf("  most voices sounding at once: %d of %d\n", max_voices,
              synth.settings().num_voices);
  std::printf("  display frames written: %d (in %s)\n", frames_written, frames_dir.c_str());
  return 0;
}
