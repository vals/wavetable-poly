// Demo for a bare Daisy Seed with nothing attached: the same engine as the
// module, playing by itself. Sound comes out of the Seed's own audio output
// pins (18 = left, 19 = right, 20 = ground), at line level.
//
// NEVER RUN ON HARDWARE (written 2026-11-10, no Seed available).
//
// No pot, CV, MIDI, encoder or display pin is touched, so floating pins do
// not matter. What it plays is in demo_sequence.h.
//
// The Seed's LED blinks once a second while the main loop is alive. Over the
// USB port (as a serial device) it prints the engine's processor load once a
// second: the figure DESIGN.md wants measured. Sound does not depend on the
// LED or the USB port; both are handled outside the audio interrupt.
#include <cstddef>
#include <cstdint>

#include "daisy_seed.h"
#include "util/CpuLoadMeter.h"

#include "../core/config.h"
#include "../core/synth.h"

#include "demo_sequence.h"
#include "engine.h"

namespace {

constexpr bool kBoostClock = false;  // as in module_main.cpp: 400 MHz

daisy::DaisySeed hw;
daisy::CpuLoadMeter load_meter;
wtp_seed::DemoSequence sequence;
wtp::Synth* synth = nullptr;

void AudioCallback(daisy::AudioHandle::InputBuffer /*in*/,
                   daisy::AudioHandle::OutputBuffer out,
                   size_t size) {
  if (size != static_cast<size_t>(wtp::kBlockSize)) {
    // The engine works in blocks of exactly kBlockSize. main() sets that
    // size, so this is not expected to happen; stay silent if it does.
    for (size_t i = 0; i < size; ++i) out[0][i] = out[1][i] = 0.0f;
    return;
  }
  load_meter.OnBlockStart();
  sequence.Tick();
  // The engine flips the sign of its output for the module's inverting
  // output stage. Here there is no such stage, so the Seed's pins carry the
  // sound upside down, which cannot be heard.
  synth->Process(out[0], out[1]);
  load_meter.OnBlockEnd();
}

}  // namespace

int main() {
  hw.Init(kBoostClock);
  hw.SetAudioSampleRate(daisy::SaiHandle::Config::SampleRate::SAI_48KHZ);
  hw.SetAudioBlockSize(wtp::kBlockSize);

  const uint32_t build_start_ms = daisy::System::GetNow();
  const wtp_seed::Engine engine = wtp_seed::StartEngine();
  const uint32_t build_ms = daisy::System::GetNow() - build_start_ms;
  synth = engine.synth;
  sequence.Start(synth, engine.bank->num_tables());

  load_meter.Init(static_cast<float>(wtp::kSampleRate), wtp::kBlockSize);
  hw.StartAudio(AudioCallback);

  hw.StartLog(false);  // USB serial; does not wait for a computer to listen
  bool led = false;
  for (;;) {
    daisy::System::Delay(500);
    led = !led;
    hw.SetLed(led);
    if (led) {
      // Load as a share of the 1 ms each block may take: the average over
      // about the last second, and the worst single block since start.
      // The chords have eight notes, so this is eight voices plus reverb.
      hw.PrintLine("load avg " FLT_FMT3 " %%, worst " FLT_FMT3
                   " %% | tables built in %d ms",
                   FLT_VAR3(load_meter.GetAvgCpuLoad() * 100.0f),
                   FLT_VAR3(load_meter.GetMaxCpuLoad() * 100.0f),
                   static_cast<int>(build_ms));
    }
  }
}
