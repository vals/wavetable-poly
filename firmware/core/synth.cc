#include "synth.h"

#include <cmath>

#include "board.h"

namespace wtp {

namespace {

const float kPi = 3.14159265358979f;
const float kBlockRate = kSampleRate / static_cast<float>(kBlockSize);

inline float Clamp(float x, float lo, float hi) {
  return x < lo ? lo : (x > hi ? hi : x);
}

// Knob 0..1 to a value between lo and hi along an exponential curve.
inline float ExpMap(float lo, float hi, float x) { return lo * std::pow(hi / lo, x); }

}  // namespace

void Synth::Init(const WavetableBank* bank) {
  bank_ = bank;
  settings_ = Settings();
  midi_head_.store(0);
  midi_tail_.store(0);
  parser_.Reset();
  allocator_.Init(settings_.num_voices);
  applied_voices_ = settings_.num_voices;
  for (int v = 0; v < kMaxVoices; ++v) {
    Voice& vo = voice_[v];
    vo.env.Reset();
    vo.svf.Reset(0.1f, 1.0f);
    vo.phase = 0;
    vo.increment = 0;
    vo.note = 60.0f;
    vo.gain = 0.0f;
    vo.level = 0.0f;
    vo.active = false;
    vo.fresh = true;
  }
  SetPans();
  reverb_.Init();

  for (int p = 0; p < kNumPots; ++p) {
    pot_adc_[p] = 0.0f;
    pot_anchor_[p] = 0.0f;
    pot_[p].Init(kPotSmoothS, kBlockRate);
  }
  for (int c = 0; c < kNumCvs; ++c) {
    cv_adc_[c] = 0.5f;  // 0 V, what an unplugged jack reads
    cv_[c].Init(kCvSmoothS, kBlockRate);
  }
  mod_wheel_.Init(kMidiCcSmoothS, kBlockRate);
  bend_.Init(kBendSmoothS, kBlockRate);
  mod_wheel_target_ = 0.0f;
  bend_target_ = 0.0f;
  overlay_pot_ = -1;
  overlay_blocks_ = 0;
  primed_ = false;

  values_ = ParamValues();
  adsr_.Set(kAttackMinS, kDecayMinS, 1.0f, kReleaseMinS, kSampleRate);
  cutoff_oct_ = 0.0f;
  k_ = 1.0f;
  table_index_ = 0;
  frame_position_ = 0.0f;
  plan_.Build(0.0f, 0.0f, 1);
  dry_gain_ = 1.0f;
  wet_gain_ = 0.0f;
  clipped_samples_ = 0;
}

// Slight per-voice pan spread (DESIGN.md section 6). Voices are placed evenly
// across +-kPanSpread, nearest the centre first and alternating sides, so the
// first notes of a chord stay close to the middle.
void Synth::SetPans() {
  const int n = applied_voices_;
  for (int v = 0; v < kMaxVoices; ++v) {
    float p = 0.0f;
    if (n > 1 && v < n) {
      const float span = static_cast<float>(n - 1);
      if (n % 2 == 0) {
        p = static_cast<float>(2 * (v / 2) + 1) / span;
        if ((v & 1) == 0) p = -p;
      } else if (v > 0) {
        p = static_cast<float>(2 * ((v + 1) / 2)) / span;
        if (v & 1) p = -p;
      }
    }
    const float theta = (p * kPanSpread + 1.0f) * 0.25f * kPi;
    voice_[v].pan_l = std::cos(theta);
    voice_[v].pan_r = std::sin(theta);
  }
}

void Synth::MidiByte(uint8_t byte) {
  const uint32_t head = midi_head_.load(std::memory_order_relaxed);
  const uint32_t next = (head + 1) % kMidiQueueSize;
  if (next == midi_tail_.load(std::memory_order_acquire)) return;  // full: byte lost
  midi_queue_[head] = byte;
  midi_head_.store(next, std::memory_order_release);
}

void Synth::DrainMidi() {
  uint32_t tail = midi_tail_.load(std::memory_order_relaxed);
  const uint32_t head = midi_head_.load(std::memory_order_acquire);
  MidiMessage message;
  while (tail != head) {
    if (parser_.Parse(midi_queue_[tail], &message)) HandleMidi(message);
    tail = (tail + 1) % kMidiQueueSize;
  }
  midi_tail_.store(tail, std::memory_order_release);
}

void Synth::SetPotAdc(int pot, float adc) {
  if (pot >= 0 && pot < kNumPots) pot_adc_[pot] = adc;
}

void Synth::SetCvAdc(int cv, float adc) {
  if (cv >= 0 && cv < kNumCvs) cv_adc_[cv] = adc;
}

void Synth::HandleMidi(const MidiMessage& m) {
  if (settings_.midi_channel != 0 && m.channel != settings_.midi_channel - 1) return;
  switch (m.type) {
    case MidiMessage::kNoteOn:
      NoteOn(m.data1, m.data2);
      break;
    case MidiMessage::kNoteOff:
      Release(allocator_.NoteOff(m.data1));
      break;
    case MidiMessage::kPitchBend: {
      const int b = m.bend();
      bend_target_ = b < 0 ? static_cast<float>(b) / 8192.0f : static_cast<float>(b) / 8191.0f;
      break;
    }
    case MidiMessage::kControlChange:
      switch (m.data1) {
        case 1:  // mod wheel: table position
          mod_wheel_target_ = static_cast<float>(m.data2) / 127.0f;
          break;
        case 64:  // sustain pedal
          Release(allocator_.SetSustain(m.data2 >= 64));
          break;
        case 120:  // all sound off
          allocator_.SetSustain(false);
          FastRelease(allocator_.ReleaseAll());
          break;
        case 121:  // reset all controllers
          mod_wheel_target_ = 0.0f;
          bend_target_ = 0.0f;
          Release(allocator_.SetSustain(false));
          break;
        case 123:  // all notes off
          Release(allocator_.AllKeysUp());
          break;
        default:
          break;
      }
      break;
    default:
      break;
  }
}

void Synth::NoteOn(uint8_t note, uint8_t velocity) {
  float levels[kMaxVoices];
  for (int v = 0; v < kMaxVoices; ++v) levels[v] = voice_[v].level;
  bool was_sounding = false;
  const int v = allocator_.NoteOn(note, levels, &was_sounding);
  Voice& vo = voice_[v];

  // Velocity to gain: 40 dB over the range, the MIDI convention [CHOSEN].
  const float vel = static_cast<float>(velocity) / 127.0f;
  const float gain = vel * vel;

  if (was_sounding && vo.active) {
    // Taking over a sounding voice: phase and filter carry on, the pitch
    // glides within one block, and the envelope level is rescaled so the
    // output continues from where it was, then attacks from there.
    vo.env.set_level(vo.env.level() * vo.gain / gain);
  } else {
    vo.env.Reset();
    vo.phase = 0;
    vo.fresh = true;
  }
  vo.gain = gain;
  vo.note = static_cast<float>(note);
  vo.active = true;
  vo.env.GateOn();
}

void Synth::Release(uint32_t mask) {
  for (int v = 0; v < kMaxVoices; ++v) {
    if (mask & (1u << v)) voice_[v].env.GateOff();
  }
}

void Synth::FastRelease(uint32_t mask) {
  for (int v = 0; v < kMaxVoices; ++v) {
    if (mask & (1u << v)) voice_[v].env.FastOff();
  }
}

void Synth::ApplySettings() {
  int voices = settings_.num_voices;
  if (voices < 1) voices = 1;
  if (voices > kMaxVoices) voices = kMaxVoices;
  if (voices != applied_voices_) {
    FastRelease(allocator_.SetNumVoices(voices));
    applied_voices_ = voices;
    SetPans();
  }
  int table = settings_.table;
  if (table < 0) table = 0;
  if (table > bank_->num_tables() - 1) table = bank_->num_tables() - 1;
  table_index_ = table;
  reverb_.SetSize(settings_.reverb_size);
  reverb_.SetDamping(settings_.reverb_damping);
}

void Synth::UpdateControls() {
  float pot[kNumPots];
  for (int p = 0; p < kNumPots; ++p) {
    const float target = board::PotFromAdc(pot_adc_[p]);
    if (!primed_) {
      pot_[p].Snap(target);
      pot_anchor_[p] = target;
    }
    pot[p] = pot_[p].Process(target);
    // A knob counts as turned once it has travelled kPotMoveThreshold; while
    // its overlay is up, smaller movements keep it up.
    const bool showing = overlay_pot_ == p && overlay_blocks_ > 0;
    const float threshold = showing ? 0.2f * kPotMoveThreshold : kPotMoveThreshold;
    if (std::fabs(pot[p] - pot_anchor_[p]) > threshold) {
      pot_anchor_[p] = pot[p];
      overlay_pot_ = p;
      overlay_blocks_ = static_cast<int>(kOverlayHoldS * kBlockRate) + 1;
    }
  }
  float cv[kNumCvs];
  for (int c = 0; c < kNumCvs; ++c) {
    const float volts = board::CvVoltsFromAdc(cv_adc_[c]);
    if (!primed_) cv_[c].Snap(volts);
    cv[c] = cv_[c].Process(volts);
  }
  const float mod = mod_wheel_.Process(mod_wheel_target_);
  bend_.Process(bend_target_);
  primed_ = true;
  if (overlay_blocks_ > 0) --overlay_blocks_;

  // Table position: WAVE knob + CV 1 + mod wheel.
  values_.position = Clamp(pot[kPotWave] + cv[0] * kCv1PositionPerVolt + mod, 0.0f, 1.0f);

  // Cutoff: CUTOFF knob + CV 2. Envelope and key tracking are added per voice.
  cutoff_oct_ = pot[kPotCutoff] * std::log2(kCutoffMaxHz / kCutoffMinHz) +
                cv[1] * kCv2OctavesPerVolt;
  values_.cutoff_hz =
      Clamp(kCutoffMinHz * std::exp2(cutoff_oct_), kSvfMinHz, kSvfMaxHz);

  values_.q = ExpMap(kResoMinQ, kResoMaxQ, pot[kPotReso]);
  k_ = 1.0f / values_.q;

  values_.attack_s = ExpMap(kAttackMinS, kAttackMaxS, pot[kPotAttack]);
  values_.decay_s = ExpMap(kDecayMinS, kDecayMaxS, pot[kPotDecay]);
  values_.sustain = pot[kPotSustain];
  values_.release_s = ExpMap(kReleaseMinS, kReleaseMaxS, pot[kPotRelease]);
  adsr_.Set(values_.attack_s, values_.decay_s, values_.sustain, values_.release_s,
            kSampleRate);

  // ENV AMT is bipolar: centre is zero, with a small dead zone because the
  // knob has no detent.
  const float x = 2.0f * pot[kPotEnvAmt] - 1.0f;
  float a = (std::fabs(x) - kEnvAmtDeadZone) / (1.0f - kEnvAmtDeadZone);
  if (a < 0.0f) a = 0.0f;
  values_.env_amount_oct = (x < 0.0f ? -a : a) * kEnvAmtOctaves;

  // REVERB: dry at the left end, wet only at the right end.
  float mix = pot[kPotReverb];
  if (mix < 0.005f) mix = 0.0f;
  if (mix > 0.995f) mix = 1.0f;
  values_.reverb_mix = mix;
}

void Synth::Process(float* codec_left, float* codec_right) {
  // Settings first, so that a change of voice count or MIDI channel made
  // before this block applies to the notes that arrive with it.
  const bool first_block = !primed_;
  const int previous_table = table_index_;
  ApplySettings();
  DrainMidi();
  UpdateControls();

  // One table position for every voice.
  const Wavetable& table = bank_->table(table_index_);
  const float target = values_.position * static_cast<float>(table.num_frames - 1);
  if (first_block || table_index_ != previous_table) frame_position_ = target;
  plan_.Build(frame_position_, target, table.num_frames);
  frame_position_ = target;

  float mix_l[kBlockSize];
  float mix_r[kBlockSize];
  for (int i = 0; i < kBlockSize; ++i) mix_l[i] = mix_r[i] = 0.0f;

  const float bend = bend_.value() * kPitchBendSemitones;
  const float tracking = Clamp(settings_.key_tracking, 0.0f, 1.0f);
  const FilterMode mode =
      settings_.filter_mode < kNumFilterModes ? settings_.filter_mode : kFilterBandPass;
  const float inc_per_hz = 4294967296.0f / kSampleRate;
  const float max_hz = 0.45f * kSampleRate;

  float buf[kBlockSize];
  float env[kBlockSize];
  for (int v = 0; v < kMaxVoices; ++v) {
    Voice& vo = voice_[v];
    if (!vo.active) continue;

    // Pitch.
    const float semis = vo.note + bend;
    float hz = 440.0f * std::exp2((semis - 69.0f) * (1.0f / 12.0f));
    if (hz > max_hz) hz = max_hz;
    const uint32_t inc_end = static_cast<uint32_t>(hz * inc_per_hz);
    if (vo.fresh) vo.increment = inc_end;
    const int32_t inc_step =
        static_cast<int32_t>(inc_end - vo.increment) / kBlockSize;
    // Read the level that is safe for the higher of the two pitches.
    const int level =
        LevelForIncrement(inc_end > vo.increment ? inc_end : vo.increment);
    RenderOscillator(table, plan_, level, &vo.phase, vo.increment, inc_step, buf);
    vo.increment = inc_end;

    // Envelope, scaled by velocity. It drives the amplitude and, through
    // ENV AMT, the cutoff.
    vo.env.Render(adsr_, env, kBlockSize);
    for (int i = 0; i < kBlockSize; ++i) env[i] *= vo.gain;
    const float env_end = env[kBlockSize - 1];

    // Filter: cutoff = knob + CV 2 + envelope x ENV AMT + key tracking.
    const float oct = cutoff_oct_ + values_.env_amount_oct * env_end +
                      tracking * (semis - kKeyTrackRefNote) * (1.0f / 12.0f);
    const float g = SvfG(kCutoffMinHz * std::exp2(oct), kSampleRate);
    if (vo.fresh) vo.svf.Reset(g, k_);
    vo.svf.Process(buf, kBlockSize, g, k_, mode);

    // Amplifier and pan.
    for (int i = 0; i < kBlockSize; ++i) {
      const float s = buf[i] * env[i];
      mix_l[i] += s * vo.pan_l;
      mix_r[i] += s * vo.pan_r;
    }

    vo.level = env_end;
    vo.fresh = false;
    if (!vo.env.active()) {
      vo.active = false;
      vo.level = 0.0f;
      allocator_.VoiceFinished(v);
    }
  }

  // Sum, soft clip, reverb.
  float wet_l[kBlockSize];
  float wet_r[kBlockSize];
  for (int i = 0; i < kBlockSize; ++i) {
    mix_l[i] = SoftClip(mix_l[i] * kVoiceMixGain);
    mix_r[i] = SoftClip(mix_r[i] * kVoiceMixGain);
  }
  reverb_.Process(mix_l, mix_r, wet_l, wet_r, kBlockSize);

  // Equal-power dry/wet, moved in a straight line across the block.
  const float dry_end = std::cos(values_.reverb_mix * 0.5f * kPi);
  const float wet_end = std::sin(values_.reverb_mix * 0.5f * kPi);
  if (first_block) {
    dry_gain_ = dry_end;
    wet_gain_ = wet_end;
  }
  const float step = 1.0f / static_cast<float>(kBlockSize);
  const float d_dry = (dry_end - dry_gain_) * step;
  const float d_wet = (wet_end - wet_gain_) * step;
  float dry = dry_gain_;
  float wet = wet_gain_;
  const bool mono = settings_.mono;
  for (int i = 0; i < kBlockSize; ++i) {
    dry += d_dry;
    wet += d_wet;
    float l = mix_l[i] * dry + wet_l[i] * wet;
    float r = mix_r[i] * dry + wet_r[i] * wet;
    if (mono) l = r = 0.5f * (l + r);
    if (l > 1.0f || l < -1.0f) {
      l = l > 0.0f ? 1.0f : -1.0f;
      ++clipped_samples_;
    }
    if (r > 1.0f || r < -1.0f) {
      r = r > 0.0f ? 1.0f : -1.0f;
      ++clipped_samples_;
    }
    // The output stage inverts (docs/hardware.md), so the codec gets -signal.
    codec_left[i] = l * board::kCodecPolarity;
    codec_right[i] = r * board::kCodecPolarity;
  }
  dry_gain_ = dry_end;
  wet_gain_ = wet_end;
}

void Synth::GetDisplayState(DisplayState* out) const {
  out->table = &bank_->table(table_index_);
  out->frame_position = frame_position_;
  uint32_t mask = 0;
  for (int v = 0; v < kMaxVoices; ++v) {
    if (voice_[v].active) mask |= 1u << v;
  }
  out->voice_mask = mask;
  out->num_voices = applied_voices_;
  out->overlay_pot = overlay_blocks_ > 0 ? overlay_pot_ : -1;
  out->values = values_;
}

int Synth::ActiveVoices() const {
  int n = 0;
  for (int v = 0; v < kMaxVoices; ++v) n += voice_[v].active ? 1 : 0;
  return n;
}

}  // namespace wtp
