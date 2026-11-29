// Desktop stand-in for what the hardware layer will do at start-up: give the
// engine memory for its wavetables, build them, and start the synth.
#ifndef WTP_HARNESS_ENGINE_HOST_H_
#define WTP_HARNESS_ENGINE_HOST_H_

#include <memory>
#include <vector>

#include "../core/synth.h"
#include "../core/wavetable.h"

struct EngineHost {
  std::vector<float> storage;
  wtp::WavetableBank bank;
  std::unique_ptr<wtp::Synth> synth;

  EngineHost() : storage(wtp::kBuiltinStorageFloats), synth(new wtp::Synth) {
    std::unique_ptr<wtp::WavetableBuilder> builder(new wtp::WavetableBuilder);
    bank.BuildBuiltins(storage.data(), builder.get());
    synth->Init(&bank);
  }
};

#endif  // WTP_HARNESS_ENGINE_HOST_H_
