// Gives the engine its memory on the Daisy Seed and starts it. Shared by the
// module build and the bare-Seed demo.
#ifndef WTP_SEED_ENGINE_H_
#define WTP_SEED_ENGINE_H_

#include "../core/synth.h"
#include "../core/wavetable.h"

namespace wtp_seed {

struct Engine {
  wtp::Synth* synth;
  const wtp::WavetableBank* bank;
};

// Builds the wavetables and starts the synth. Call once, after
// daisy::DaisySeed::Init(): the tables live in the Seed's external RAM, which
// cannot be touched before that.
Engine StartEngine();

}  // namespace wtp_seed

#endif  // WTP_SEED_ENGINE_H_
