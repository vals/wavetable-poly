// The sound engine. No hardware library is involved: bytes, ADC readings and
// settings go in, 48-sample blocks of codec samples and a description of what
// the display should show come out.
//
// How the future hardware layer is expected to use it:
//   - MidiByte() for every byte from the UART. It only queues the byte, so it
//     may be called from an interrupt or the main loop (one caller).
//   - SetPotAdc() / SetCvAdc() with raw readings, any time.
//   - Process() once per audio block, from the audio callback.
//   - settings() changed from the menu; picked up at the next block.
//   - GetDisplayState() from the main loop, then DrawMainScreen() (display.h).
#ifndef WTP_SYNTH_H_
#define WTP_SYNTH_H_

#include <atomic>
#include <cstdint>

#include "config.h"
#include "envelope.h"
#include "midi.h"
#include "oscillator.h"
#include "reverb.h"
#include "smoother.h"
#include "svf.h"
#include "voice_allocator.h"
#include "wavetable.h"

namespace wtp {

// What the menu will set (DESIGN.md section 4). Not in here yet: unison
// detune and CV assignment.
struct Settings {
  int table = 0;                             // wavetable select
  FilterMode filter_mode = kFilterBandPass;  // DESIGN: band-pass by default
  float key_tracking = 0.5f;                 // 0..1, 1 = cutoff follows pitch [default CHOSEN]
  float reverb_size = 0.5f;                  // 0..1
  float reverb_damping = 0.4f;               // 0..1
  int num_voices = kDefaultVoices;           // 1..kMaxVoices
  int midi_channel = 0;                      // 0 = every channel, 1..16 = that one
  bool mono = false;                         // sum left and right (no analog normalling)
};

// What the controls mean at the moment, in real units.
struct ParamValues {
  float position;        // table position 0..1: WAVE + CV 1 + mod wheel
  float cutoff_hz;       // CUTOFF + CV 2 (before envelope and key tracking)
  float q;               // RESO
  float attack_s;
  float decay_s;
  float sustain;         // 0..1
  float release_s;
  float env_amount_oct;  // ENV AMT, octaves of cutoff at envelope level 1
  float reverb_mix;      // 0..1
};

// Everything the display renderer needs.
struct DisplayState {
  const Wavetable* table;
  float frame_position;  // 0 .. num_frames - 1
  uint32_t voice_mask;   // bit v set = voice v is sounding
  int num_voices;
  int overlay_pot;       // the knob turned in the last kOverlayHoldS, or -1
  ParamValues values;
};

// tanh-like limiter: gain 1 for small signals, exactly +-1 from |x| = 3 up.
inline float SoftClip(float x) {
  if (x >= 3.0f) return 1.0f;
  if (x <= -3.0f) return -1.0f;
  const float x2 = x * x;
  const float y = x * (27.0f + x2) / (27.0f + 9.0f * x2);
  // The curve is flat where it meets +-1; keep rounding from overshooting.
  return y > 1.0f ? 1.0f : (y < -1.0f ? -1.0f : y);
}

class Synth {
 public:
  void Init(const WavetableBank* bank);

  // --- inputs ---
  void MidiByte(uint8_t byte);
  // Raw ADC readings as a fraction of full scale, 0 = 0 V, 1 = 3.3 V at the pin.
  void SetPotAdc(int pot, float adc);
  void SetCvAdc(int cv, float adc);
  Settings& settings() { return settings_; }
  const Settings& settings() const { return settings_; }

  // --- audio ---
  // Writes kBlockSize samples per channel, as they go to the codec: already
  // multiplied by -1 for the inverting output stage.
  void Process(float* codec_left, float* codec_right);

  // --- display ---
  void GetDisplayState(DisplayState* out) const;

  // --- for tests and the harness; same context as Process() ---
  void HandleMidi(const MidiMessage& message);
  const VoiceAllocator& allocator() const { return allocator_; }
  const ParamValues& values() const { return values_; }
  int ActiveVoices() const;
  float voice_level(int voice) const { return voice_[voice].level; }
  uint32_t clipped_samples() const { return clipped_samples_; }
  float bend_semitones() const { return bend_.value() * kPitchBendSemitones; }

 private:
  struct Voice {
    Adsr env;
    Svf svf;
    uint32_t phase;
    uint32_t increment;
    float note;
    float gain;   // from velocity
    float level;  // envelope x gain at the end of the last block
    float pan_l;
    float pan_r;
    bool active;
    bool fresh;   // started from silence: nothing to glide from
  };

  void DrainMidi();
  void ApplySettings();
  void UpdateControls();
  void NoteOn(uint8_t note, uint8_t velocity);
  void Release(uint32_t mask);
  void FastRelease(uint32_t mask);
  void SetPans();

  const WavetableBank* bank_;
  Settings settings_;

  // MIDI bytes waiting for the next block (single producer, single consumer).
  static constexpr uint32_t kMidiQueueSize = 256;
  uint8_t midi_queue_[kMidiQueueSize];
  std::atomic<uint32_t> midi_head_;
  std::atomic<uint32_t> midi_tail_;
  MidiParser parser_;

  VoiceAllocator allocator_;
  Voice voice_[kMaxVoices];
  PlateReverb reverb_;

  // Controls.
  float pot_adc_[kNumPots];
  float cv_adc_[kNumCvs];
  OnePole pot_[kNumPots];
  OnePole cv_[kNumCvs];
  OnePole mod_wheel_;
  OnePole bend_;
  float mod_wheel_target_;
  float bend_target_;
  float pot_anchor_[kNumPots];
  int overlay_pot_;
  int overlay_blocks_;
  bool primed_;

  // Derived once per block.
  ParamValues values_;
  AdsrParams adsr_;
  float cutoff_oct_;   // octaves above kCutoffMinHz
  float k_;            // 1 / Q
  int table_index_;
  int applied_voices_;
  float frame_position_;
  MorphPlan plan_;
  float dry_gain_;
  float wet_gain_;
  uint32_t clipped_samples_;
};

}  // namespace wtp

#endif  // WTP_SYNTH_H_
