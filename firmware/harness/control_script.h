// Knob, CV, menu-setting and display-capture commands for the desktop
// harness, from the command line or a script file.
//
// Script file: one command per line, '#' starts a comment.
//
//   <seconds> knob   <name> <position 0..1>
//   <seconds> ramp   <name> <from> <to> <duration in seconds>
//   <seconds> cv     <1|2> <volts at the jack, -5..+5>
//   <seconds> cvramp <1|2> <from> <to> <duration in seconds>
//   <seconds> set    <setting> <value>
//   <seconds> frame  <file.png>
//
// Knob names: wave cutoff reso attack decay sustain release envamt reverb
// Settings:   table (0..3 or BASIC PULSE SWEEP VOWEL), filter (bp lp hp),
//             keytrack (0..1), reverb_size (0..1), reverb_damping (0..1),
//             voices (1..16), channel (0 = all, 1..16), mono (0 1)
#ifndef WTP_HARNESS_CONTROL_SCRIPT_H_
#define WTP_HARNESS_CONTROL_SCRIPT_H_

#include <string>
#include <vector>

#include "../core/synth.h"
#include "../core/wavetable.h"

struct ScriptCommand {
  enum Kind { kKnob, kCv, kSet, kFrame };
  double time = 0.0;
  Kind kind = kKnob;
  int index = 0;          // knob: pot number; cv: 0 or 1
  bool ramp = false;      // move from `from` to `to` over `duration`
  double from = 0.0;
  double to = 0.0;        // knob position or volts
  double duration = 0.0;
  std::string name;       // set: setting name
  std::string value;      // set: value; frame: file name
};

// Returns the pot number for a knob name, or -1.
int PotFromName(const std::string& name);

bool ParseNumber(const std::string& text, double* out);

// Parses one script line. *empty is set for blank lines and comments.
bool ParseScriptLine(const std::string& line, ScriptCommand* command, bool* empty,
                     std::string* error);

// Reads a script file; commands come back sorted by time.
bool ReadScript(const std::string& path, std::vector<ScriptCommand>* commands,
                std::string* error);

// Changes one menu setting.
bool ApplySetting(const std::string& name, const std::string& value,
                  const wtp::WavetableBank& bank, wtp::Settings* settings,
                  std::string* error);

#endif  // WTP_HARNESS_CONTROL_SCRIPT_H_
