#include "control_script.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace {

std::string Lower(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

bool ParseCvIndex(const std::string& text, int* index) {
  if (text == "1") {
    *index = 0;
    return true;
  }
  if (text == "2") {
    *index = 1;
    return true;
  }
  return false;
}

bool InRange(double v, double lo, double hi) { return v >= lo && v <= hi; }

}  // namespace

int PotFromName(const std::string& name) {
  static const char* const kNames[wtp::kNumPots] = {
      "wave", "cutoff", "reso", "attack", "decay", "sustain", "release", "envamt", "reverb"};
  const std::string n = Lower(name);
  for (int p = 0; p < wtp::kNumPots; ++p) {
    if (n == kNames[p]) return p;
  }
  return -1;
}

bool ParseNumber(const std::string& text, double* out) {
  if (text.empty()) return false;
  char* end = nullptr;
  *out = std::strtod(text.c_str(), &end);
  return end != nullptr && *end == '\0';
}

bool ParseScriptLine(const std::string& line, ScriptCommand* command, bool* empty,
                     std::string* error) {
  std::string text = line.substr(0, line.find('#'));
  std::istringstream in(text);
  std::vector<std::string> word;
  for (std::string w; in >> w;) word.push_back(w);
  *empty = word.empty();
  if (*empty) return true;

  ScriptCommand c;
  if (word.size() < 2 || !ParseNumber(word[0], &c.time) || c.time < 0.0) {
    *error = "expected '<seconds> <command> ...'";
    return false;
  }
  const std::string verb = Lower(word[1]);
  const size_t args = word.size() - 2;

  if (verb == "knob" || verb == "ramp") {
    c.kind = ScriptCommand::kKnob;
    c.ramp = verb == "ramp";
    if (args != (c.ramp ? 4u : 2u)) {
      *error = c.ramp ? "ramp needs: <name> <from> <to> <seconds>"
                      : "knob needs: <name> <position>";
      return false;
    }
    c.index = PotFromName(word[2]);
    if (c.index < 0) {
      *error = "unknown knob '" + word[2] + "'";
      return false;
    }
    bool ok;
    if (c.ramp) {
      ok = ParseNumber(word[3], &c.from) && ParseNumber(word[4], &c.to) &&
           ParseNumber(word[5], &c.duration) && c.duration >= 0.0 &&
           InRange(c.from, 0.0, 1.0);
    } else {
      ok = ParseNumber(word[3], &c.to);
    }
    if (!ok || !InRange(c.to, 0.0, 1.0)) {
      *error = "knob positions are numbers from 0 to 1";
      return false;
    }
  } else if (verb == "cv" || verb == "cvramp") {
    c.kind = ScriptCommand::kCv;
    c.ramp = verb == "cvramp";
    if (args != (c.ramp ? 4u : 2u)) {
      *error = c.ramp ? "cvramp needs: <1|2> <from> <to> <seconds>" : "cv needs: <1|2> <volts>";
      return false;
    }
    if (!ParseCvIndex(word[2], &c.index)) {
      *error = "CV input must be 1 or 2";
      return false;
    }
    bool ok;
    if (c.ramp) {
      ok = ParseNumber(word[3], &c.from) && ParseNumber(word[4], &c.to) &&
           ParseNumber(word[5], &c.duration) && c.duration >= 0.0;
    } else {
      ok = ParseNumber(word[3], &c.to);
    }
    if (!ok) {
      *error = "CV values are voltages";
      return false;
    }
  } else if (verb == "set") {
    c.kind = ScriptCommand::kSet;
    if (args != 2) {
      *error = "set needs: <setting> <value>";
      return false;
    }
    c.name = word[2];
    c.value = word[3];
  } else if (verb == "frame") {
    c.kind = ScriptCommand::kFrame;
    if (args != 1) {
      *error = "frame needs: <file.png>";
      return false;
    }
    c.value = word[2];
  } else {
    *error = "unknown command '" + word[1] + "'";
    return false;
  }
  *command = c;
  return true;
}

bool ReadScript(const std::string& path, std::vector<ScriptCommand>* commands,
                std::string* error) {
  std::ifstream in(path);
  if (!in) {
    *error = "cannot open " + path;
    return false;
  }
  std::string line;
  int number = 0;
  while (std::getline(in, line)) {
    ++number;
    ScriptCommand c;
    bool empty = false;
    std::string why;
    if (!ParseScriptLine(line, &c, &empty, &why)) {
      *error = path + ":" + std::to_string(number) + ": " + why;
      return false;
    }
    if (!empty) commands->push_back(c);
  }
  std::stable_sort(commands->begin(), commands->end(),
                   [](const ScriptCommand& a, const ScriptCommand& b) { return a.time < b.time; });
  return true;
}

bool ApplySetting(const std::string& name, const std::string& value,
                  const wtp::WavetableBank& bank, wtp::Settings* s, std::string* error) {
  const std::string n = Lower(name);
  const std::string v = Lower(value);
  double x = 0.0;
  const bool numeric = ParseNumber(v, &x);

  if (n == "table") {
    for (int t = 0; t < bank.num_tables(); ++t) {
      if (v == Lower(bank.table(t).name)) {
        s->table = t;
        return true;
      }
    }
    if (numeric && x == static_cast<int>(x) && InRange(x, 0, bank.num_tables() - 1)) {
      s->table = static_cast<int>(x);
      return true;
    }
    *error = "table must be 0.." + std::to_string(bank.num_tables() - 1) + " or a table name";
    return false;
  }
  if (n == "filter") {
    if (v == "bp") {
      s->filter_mode = wtp::kFilterBandPass;
    } else if (v == "lp") {
      s->filter_mode = wtp::kFilterLowPass;
    } else if (v == "hp") {
      s->filter_mode = wtp::kFilterHighPass;
    } else {
      *error = "filter must be bp, lp or hp";
      return false;
    }
    return true;
  }
  if (n == "keytrack" || n == "reverb_size" || n == "reverb_damping") {
    if (!numeric || !InRange(x, 0.0, 1.0)) {
      *error = n + " must be a number from 0 to 1";
      return false;
    }
    const float f = static_cast<float>(x);
    if (n == "keytrack") {
      s->key_tracking = f;
    } else if (n == "reverb_size") {
      s->reverb_size = f;
    } else {
      s->reverb_damping = f;
    }
    return true;
  }
  if (n == "voices") {
    if (!numeric || x != static_cast<int>(x) || !InRange(x, 1, wtp::kMaxVoices)) {
      *error = "voices must be 1.." + std::to_string(wtp::kMaxVoices);
      return false;
    }
    s->num_voices = static_cast<int>(x);
    return true;
  }
  if (n == "channel") {
    if (v == "all" || v == "omni") {
      s->midi_channel = 0;
      return true;
    }
    if (!numeric || x != static_cast<int>(x) || !InRange(x, 0, 16)) {
      *error = "channel must be 0 (all) or 1..16";
      return false;
    }
    s->midi_channel = static_cast<int>(x);
    return true;
  }
  if (n == "mono") {
    if (v == "1" || v == "on") {
      s->mono = true;
    } else if (v == "0" || v == "off") {
      s->mono = false;
    } else {
      *error = "mono must be 0 or 1";
      return false;
    }
    return true;
  }
  *error = "unknown setting '" + name + "'";
  return false;
}
