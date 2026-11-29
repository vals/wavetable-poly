#include "engine.h"

#include <cstdint>
#include <new>

#include "dev/sdram.h"

namespace wtp_seed {
namespace {

// Where things live (the regions are libDaisy's, core/STM32H750IB_flash.lds):
//
//   Wavetables, 4.5 MB of floats: external RAM (64 MB). Nothing else on the
//   Seed is big enough. They are computed at start-up, not stored in flash.
//
//   The temporary table builder, 33 kB: external RAM too. It is only used
//   during start-up.
//
//   The synth, 145 kB (mostly the reverb's delay lines): internal RAM, in
//   the 512 kB block where ordinary variables go.
//
// The external RAM is switched on inside DaisySeed::Init(), after the C++
// start-up code has run, so nothing with a constructor may be placed there
// directly. Each object below is therefore plain memory, and the object is
// constructed in it by StartEngine().
float DSY_SDRAM_BSS table_storage[wtp::kBuiltinStorageFloats];

alignas(wtp::WavetableBuilder) uint8_t DSY_SDRAM_BSS
    builder_memory[sizeof(wtp::WavetableBuilder)];

alignas(wtp::WavetableBank) uint8_t bank_memory[sizeof(wtp::WavetableBank)];
alignas(wtp::Synth) uint8_t synth_memory[sizeof(wtp::Synth)];

}  // namespace

Engine StartEngine() {
  wtp::WavetableBuilder* builder = new (builder_memory) wtp::WavetableBuilder;
  wtp::WavetableBank* bank = new (bank_memory) wtp::WavetableBank;
  bank->BuildBuiltins(table_storage, builder);

  wtp::Synth* synth = new (synth_memory) wtp::Synth;
  synth->Init(bank);

  Engine engine;
  engine.synth = synth;
  engine.bank = bank;
  return engine;
}

}  // namespace wtp_seed
