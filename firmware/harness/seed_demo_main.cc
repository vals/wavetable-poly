// Renders what the bare-Seed demo plays (../seed/demo_sequence.h) to a WAV
// file on the desktop, so there is something to compare a real Seed against.
//
//   render_seed_demo out.wav [loops]
//
// One loop is 8 s and uses one wavetable; the default of 4 goes through all
// four. The file holds the engine's output with the sign the module's jacks
// would have; a bare Seed's pins carry the opposite sign, which sounds the
// same.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "../core/board.h"
#include "../core/config.h"
#include "../seed/demo_sequence.h"
#include "engine_host.h"
#include "wav_writer.h"

int main(int argc, char** argv) {
  if (argc < 2 || argc > 3) {
    std::fprintf(stderr, "usage: %s out.wav [loops]\n", argv[0]);
    return 2;
  }
  const std::string path = argv[1];
  const int loops = argc == 3 ? std::atoi(argv[2]) : 4;
  if (loops < 1 || loops > 100) {
    std::fprintf(stderr, "loops must be 1 to 100\n");
    return 2;
  }

  EngineHost host;
  wtp::Synth& synth = *host.synth;
  wtp_seed::DemoSequence sequence;
  sequence.Start(&synth, host.bank.num_tables());

  std::vector<float> left, right;
  float l[wtp::kBlockSize], r[wtp::kBlockSize];
  float peak = 0.0f;
  int most_voices = 0;
  const uint32_t blocks = static_cast<uint32_t>(loops) * wtp_seed::demo::kLoopBlocks;
  for (uint32_t block = 0; block < blocks; ++block) {
    sequence.Tick();
    synth.Process(l, r);
    for (int i = 0; i < wtp::kBlockSize; ++i) {
      left.push_back(wtp::board::JackFromCodec(l[i]));
      right.push_back(wtp::board::JackFromCodec(r[i]));
      peak = std::max(peak, std::max(std::fabs(l[i]), std::fabs(r[i])));
    }
    most_voices = std::max(most_voices, synth.ActiveVoices());
  }

  if (!WriteWav24(path, left, right, static_cast<int>(wtp::kSampleRate))) {
    std::fprintf(stderr, "cannot write %s\n", path.c_str());
    return 1;
  }
  std::printf("%s: %.2f s, peak %.1f dBFS, %u samples limited, up to %d voices\n",
              path.c_str(), static_cast<double>(left.size()) / wtp::kSampleRate,
              20.0 * std::log10(static_cast<double>(peak)),
              static_cast<unsigned>(synth.clipped_samples()), most_voices);
  return 0;
}
