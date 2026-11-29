// The engine as a whole: MIDI in, knobs and CVs in, audio out.
#include <cmath>
#include <complex>
#include <memory>
#include <string>
#include <vector>

#include "../core/board.h"
#include "../core/synth.h"
#include "helpers.h"
#include "test.h"

using namespace wtp;

namespace {

double NoteHz(double note) { return 440.0 * std::pow(2.0, (note - 69.0) / 12.0); }

// True if x[from, to) has no step bigger than a tone of `hz` and the local
// level could make: the largest change per sample of A sin(2 pi hz t) is
// 2 A sin(pi hz / fs). Checked in windows of 10 ms.
bool NoSteps(const std::vector<float>& x, size_t from, size_t to, double hz, double* worst_ratio) {
  const double per_amp = 2.0 * std::sin(kPiD * hz / kFs);
  bool ok = true;
  *worst_ratio = 0.0;
  for (size_t w = from; w + 480 <= to; w += 240) {
    const double limit = per_amp * MaxAbs(x, w, w + 480) * 1.25 + 2e-5;
    const double step = MaxStep(x, w, w + 480);
    *worst_ratio = std::max(*worst_ratio, step / limit);
    ok = ok && step <= limit;
  }
  return ok;
}

}  // namespace

TEST(synth_is_silent_with_no_notes) {
  Rig r;
  r.pot[kPotReverb] = 1.0f;
  r.Run(300);
  CHECK(MaxAbs(r.left, 0, r.left.size()) == 0.0);
  CHECK(MaxAbs(r.right, 0, r.right.size()) == 0.0);
}

TEST(synth_midi_bytes_take_effect_at_the_next_block) {
  Rig r;
  r.Run(2);
  r.NoteOn(60);
  CHECK_EQ(r.synth.ActiveVoices(), 0);
  r.Run(1);
  CHECK_EQ(r.synth.ActiveVoices(), 1);
}

TEST(synth_note_sounds_then_stops) {
  Rig r;
  r.Run(5);
  r.NoteOn(69);
  r.Run(200);
  CHECK(Rms(r.left, 4800, r.left.size()) > 0.05);
  CHECK(Rms(r.right, 4800, r.right.size()) > 0.05);
  r.NoteOff(69);
  r.RunSeconds(0.5);  // RELEASE at 0.2 is 23 ms
  CHECK_EQ(r.synth.ActiveVoices(), 0);
  CHECK(MaxAbs(r.left, r.left.size() - 4800, r.left.size()) == 0.0);
}

TEST(synth_note_off_stops_only_its_own_note) {
  Rig r;
  r.NoteOn(60);
  r.NoteOn(64);
  r.Run(20);
  r.NoteOff(60);
  r.RunSeconds(0.3);
  CHECK_EQ(r.synth.ActiveVoices(), 1);
  CHECK_EQ(r.synth.allocator().note(1), 64);
  CHECK(r.synth.allocator().state(1) == VoiceAllocator::kHeld);
}

TEST(synth_pitch) {
  const int notes[] = {33, 45, 60, 69, 84, 100};
  for (int note : notes) {
    Rig r;
    r.NoteOn(note);
    r.RunSeconds(1.5);
    const double hz = MeasureHz(r.left, 9600, r.left.size());
    const double expected = NoteHz(note);
    CHECK_NEAR(hz, expected, expected * 5e-5);
    testing::Note("MIDI note %3d: %9.3f Hz (%.3f expected, %+.3f cents)", note, hz, expected,
                  1200.0 * std::log2(hz / expected));
  }
}

TEST(synth_pitch_bend) {
  Rig r;
  r.NoteOn(69);
  r.Run(50);
  r.Bend(8191);
  r.RunSeconds(1.2);
  double hz = MeasureHz(r.left, r.left.size() - 48000, r.left.size());
  CHECK_NEAR(hz, NoteHz(71), NoteHz(71) * 5e-5);
  testing::Note("A4 bent fully up: %.3f Hz (%.3f = two semitones up)", hz, NoteHz(71));
  r.Bend(-8192);
  r.RunSeconds(1.2);
  hz = MeasureHz(r.left, r.left.size() - 48000, r.left.size());
  CHECK_NEAR(hz, NoteHz(67), NoteHz(67) * 5e-5);
  r.Bend(0);
  r.RunSeconds(1.2);
  hz = MeasureHz(r.left, r.left.size() - 48000, r.left.size());
  CHECK_NEAR(hz, NoteHz(69), NoteHz(69) * 5e-5);
}

TEST(synth_pitch_bend_is_smoothed) {
  Rig r;
  r.Run(5);
  r.Bend(8191);
  r.Run(1);
  CHECK(r.synth.bend_semitones() > 0.1f);
  CHECK(r.synth.bend_semitones() < 1.0f);  // one block later it is only part of the way
  r.Run(80);
  CHECK_NEAR(r.synth.bend_semitones(), 2.0, 1e-3);
}

TEST(synth_output_is_inverted_for_the_output_stage) {
  // A sine started at phase 0 goes up first. That is what the jack must show,
  // so the codec, which feeds an inverting stage, must get the opposite.
  std::unique_ptr<Synth> synth(new Synth);
  synth->Init(&SharedBank());
  const float pots[kNumPots] = {0.0f, 1.0f, 0.0f, 0.0f, 0.5f, 1.0f, 0.2f, 0.5f, 0.0f};
  for (int p = 0; p < kNumPots; ++p) synth->SetPotAdc(p, pots[p]);
  synth->settings().filter_mode = kFilterLowPass;
  synth->MidiByte(0x90);
  synth->MidiByte(45);  // 110 Hz: the first half cycle lasts 218 samples
  synth->MidiByte(127);
  float l[kBlockSize], r[kBlockSize];
  double codec_sum = 0.0, jack_sum = 0.0;
  for (int b = 0; b < 3; ++b) {
    synth->Process(l, r);
    for (int i = 0; i < kBlockSize; ++i) {
      codec_sum += l[i] + r[i];
      jack_sum += board::JackFromCodec(l[i]) + board::JackFromCodec(r[i]);
    }
  }
  CHECK(codec_sum < -1.0);
  CHECK(jack_sum > 1.0);
  CHECK_NEAR(board::kCodecPolarity, -1.0, 0.0);
}

TEST(synth_cv_inputs_flip_the_sign) {
  // The CV stage inverts: +5 V reads 0, -5 V reads full scale, 0 V half.
  CHECK_NEAR(board::CvVoltsFromAdc(0.0f), 5.0, 1e-6);
  CHECK_NEAR(board::CvVoltsFromAdc(1.0f), -5.0, 1e-6);
  CHECK_NEAR(board::CvVoltsFromAdc(0.5f), 0.0, 1e-6);
  // docs/hardware.md: pin voltage = 1.65 V - 0.33 x input. +2 V gives 0.99 V,
  // which is 0.3 of the 3.3 V range.
  CHECK_NEAR(board::CvVoltsFromAdc(0.99f / 3.3f), 2.0, 1e-5);
  CHECK_NEAR(board::CvAdcFromVolts(2.0f), 0.3, 1e-6);
  CHECK_NEAR(board::CvAdcFromVolts(9.0f), 0.0, 0.0);  // the op-amp saturates
  CHECK_NEAR(board::CvAdcFromVolts(-9.0f), 1.0, 0.0);

  // CV 1 adds to the table position: a reading below half scale is a
  // positive voltage and moves the position up.
  std::unique_ptr<Synth> synth(new Synth);
  synth->Init(&SharedBank());
  float l[kBlockSize], r[kBlockSize];
  synth->SetPotAdc(kPotWave, 0.2f);
  synth->SetCvAdc(0, 0.25f);  // +2.5 V
  for (int b = 0; b < 100; ++b) synth->Process(l, r);
  CHECK_NEAR(synth->values().position, 0.2 + 2.5 * kCv1PositionPerVolt, 1e-4);
  synth->SetCvAdc(0, 0.55f);  // -0.5 V
  for (int b = 0; b < 100; ++b) synth->Process(l, r);
  CHECK_NEAR(synth->values().position, 0.2 - 0.5 * kCv1PositionPerVolt, 1e-4);
}

TEST(synth_cv2_moves_cutoff_one_octave_per_volt) {
  Rig r;
  r.pot[kPotCutoff] = 0.5f;
  r.Run(300);
  const double base = r.synth.values().cutoff_hz;
  CHECK_NEAR(base, 20.0 * std::sqrt(1000.0), 0.5);  // half way: 632 Hz
  r.cv_volts[1] = 1.0f;
  r.Run(100);
  CHECK_NEAR(r.synth.values().cutoff_hz, 2.0 * base, 1.0);
  r.cv_volts[1] = -2.0f;
  r.Run(100);
  CHECK_NEAR(r.synth.values().cutoff_hz, 0.25 * base, 0.5);
  r.cv_volts[1] = 0.0f;  // an unplugged jack reads 0 V: no offset
  r.Run(100);
  CHECK_NEAR(r.synth.values().cutoff_hz, base, 0.5);
}

TEST(synth_mod_wheel_sets_table_position) {
  Rig r;
  r.pot[kPotWave] = 0.3f;
  r.Controller(1, 64);
  r.Run(300);
  CHECK_NEAR(r.synth.values().position, 0.3 + 64.0 / 127.0, 1e-4);
  r.Controller(1, 127);
  r.Run(300);
  CHECK_NEAR(r.synth.values().position, 1.0, 0.0);  // knob + wheel is held at the top
  r.Controller(1, 0);
  r.Run(300);
  CHECK_NEAR(r.synth.values().position, 0.3, 1e-4);
}

TEST(synth_knob_ranges) {
  Rig r;
  for (int p = 0; p < kNumPots; ++p) r.pot[p] = 0.0f;
  r.Run(400);
  const ParamValues lo = r.synth.values();
  CHECK_NEAR(lo.position, 0.0, 1e-6);
  CHECK_NEAR(lo.cutoff_hz, 20.0, 0.01);
  CHECK_NEAR(lo.q, 0.5, 1e-4);
  CHECK_NEAR(lo.attack_s, 0.001, 1e-6);
  CHECK_NEAR(lo.decay_s, 0.005, 1e-6);
  CHECK_NEAR(lo.sustain, 0.0, 1e-6);
  CHECK_NEAR(lo.release_s, 0.005, 1e-6);
  CHECK_NEAR(lo.env_amount_oct, -5.0, 1e-4);
  CHECK_NEAR(lo.reverb_mix, 0.0, 0.0);

  for (int p = 0; p < kNumPots; ++p) r.pot[p] = 1.0f;
  r.Run(400);
  const ParamValues hi = r.synth.values();
  CHECK_NEAR(hi.position, 1.0, 1e-6);
  CHECK_NEAR(hi.cutoff_hz, 20000.0, 5.0);
  CHECK_NEAR(hi.q, 20.0, 1e-2);
  CHECK_NEAR(hi.attack_s, 5.0, 1e-3);
  CHECK_NEAR(hi.decay_s, 10.0, 1e-2);
  CHECK_NEAR(hi.sustain, 1.0, 1e-6);
  CHECK_NEAR(hi.release_s, 10.0, 1e-2);
  CHECK_NEAR(hi.env_amount_oct, 5.0, 1e-4);
  CHECK_NEAR(hi.reverb_mix, 1.0, 0.0);

  // ENV AMT: zero at the centre and a little either side of it.
  const float centres[] = {0.5f, 0.49f, 0.51f};
  for (float c : centres) {
    r.pot[kPotEnvAmt] = c;
    r.Run(400);
    CHECK_NEAR(r.synth.values().env_amount_oct, 0.0, 0.0);
  }
  r.pot[kPotEnvAmt] = 0.75f;
  r.Run(400);
  CHECK_NEAR(r.synth.values().env_amount_oct, 5.0 * (0.5 - kEnvAmtDeadZone) / (1.0 - kEnvAmtDeadZone),
             1e-3);
}

TEST(synth_knob_jump_is_smoothed) {
  Rig r;
  r.Run(50);
  r.pot[kPotCutoff] = 0.0f;  // from fully open to fully closed in one go
  r.pot[kPotWave] = 1.0f;
  r.Run(1);
  CHECK(r.synth.values().cutoff_hz > 10000.0f);  // one block later it has barely moved
  CHECK(r.synth.values().position < 0.1f);
  r.Run(20);
  CHECK(r.synth.values().cutoff_hz > 25.0f && r.synth.values().cutoff_hz < 10000.0f);
  r.Run(400);
  CHECK_NEAR(r.synth.values().cutoff_hz, 20.0, 0.01);
  CHECK_NEAR(r.synth.values().position, 1.0, 1e-5);
}

TEST(synth_reverb_knob_jump_does_not_click) {
  Rig r;
  r.NoteOn(69, 60);
  r.RunSeconds(0.4);
  const size_t jump = r.left.size();
  r.pot[kPotReverb] = 1.0f;  // dry to fully wet at once
  r.RunSeconds(0.3);
  r.pot[kPotReverb] = 0.0f;  // and back
  r.RunSeconds(0.3);
  double ratio = 0.0;
  CHECK(NoSteps(r.left, jump - 480, r.left.size(), 440.0, &ratio));
  CHECK(NoSteps(r.right, jump - 480, r.right.size(), 440.0, &ratio));
  testing::Note("REVERB 0 -> 1 -> 0 on a held 440 Hz sine: largest step %.0f%% of the limit",
                100.0 * ratio);
}

TEST(synth_wave_knob_jump_does_not_click) {
  Rig r;
  r.NoteOn(69, 60);
  r.RunSeconds(0.3);
  const size_t jump = r.left.size();
  r.pot[kPotWave] = 0.25f;  // sine to triangle at once
  r.RunSeconds(0.3);
  r.pot[kPotWave] = 0.0f;
  r.RunSeconds(0.3);
  double ratio = 0.0;
  CHECK(NoSteps(r.left, jump - 480, r.left.size(), 440.0, &ratio));
  testing::Note("WAVE sine -> triangle -> sine on a held note: largest step %.0f%% of the limit",
                100.0 * ratio);
}

TEST(synth_steals_the_quietest_released_voice) {
  Rig r;
  r.pot[kPotRelease] = 0.7f;  // about 1 s
  for (int i = 0; i < 8; ++i) r.NoteOn(60 + i);
  r.Run(50);
  // Three keys lifted at different times: the earliest has faded furthest.
  r.NoteOff(62);
  r.Run(150);
  r.NoteOff(65);
  r.Run(150);
  r.NoteOff(60);
  r.Run(50);
  CHECK_EQ(r.synth.ActiveVoices(), 8);
  const float level2 = r.synth.voice_level(2);
  const float level5 = r.synth.voice_level(5);
  const float level0 = r.synth.voice_level(0);
  CHECK(level2 > 0.0f && level2 < level5 && level5 < level0);
  CHECK(level0 < r.synth.voice_level(1));
  testing::Note("levels when the 9th note arrives: released %.3f, %.3f, %.3f; held %.3f",
                static_cast<double>(level2), static_cast<double>(level5),
                static_cast<double>(level0), static_cast<double>(r.synth.voice_level(1)));

  r.NoteOn(90);
  r.Run(1);
  CHECK_EQ(r.synth.allocator().note(2), 90);  // the quietest released voice
  CHECK_EQ(r.synth.allocator().note(5), 65);
  CHECK_EQ(r.synth.allocator().note(0), 60);
  r.NoteOn(91);
  r.Run(1);
  CHECK_EQ(r.synth.allocator().note(5), 91);  // the next quietest
  r.NoteOn(92);
  r.Run(1);
  CHECK_EQ(r.synth.allocator().note(0), 92);
  r.NoteOn(93);  // nothing released is left: the oldest held note goes
  r.Run(1);
  CHECK_EQ(r.synth.allocator().note(1), 93);
  CHECK_EQ(r.synth.ActiveVoices(), 8);
}

TEST(synth_steals_the_oldest_when_all_keys_are_down) {
  Rig r;
  for (int i = 0; i < 8; ++i) {
    r.NoteOn(60 + i);
    r.Run(10);
  }
  r.NoteOn(80);
  r.Run(1);
  CHECK_EQ(r.synth.allocator().note(0), 80);
  r.NoteOn(81);
  r.Run(1);
  CHECK_EQ(r.synth.allocator().note(1), 81);
  CHECK_EQ(r.synth.allocator().note(2), 62);
  CHECK_EQ(r.synth.ActiveVoices(), 8);
}

TEST(synth_stealing_does_not_click) {
  Rig r;
  for (int i = 0; i < 8; ++i) r.NoteOn(48 + i, 50);
  r.RunSeconds(0.4);
  const size_t n0 = r.left.size();
  const double steady = MaxStep(r.left, n0 - 9600, n0);
  r.NoteOn(72, 50);  // takes the oldest voice, two octaves up
  r.Run(30);
  const double during = MaxStep(r.left, n0 - 1, r.left.size());
  CHECK(during < 1.6 * steady + 0.002);
  CHECK_EQ(r.synth.allocator().note(0), 72);
  testing::Note("largest sample-to-sample step: %.4f before the steal, %.4f during it "
                "(restarting the voice from zero would step by up to %.3f)",
                steady, during, 0.3 * 0.155 * 0.73);
}

TEST(synth_takeover_at_another_velocity_keeps_the_level) {
  Rig r;
  r.NoteOn(69, 127);
  r.RunSeconds(0.3);
  const float before = r.synth.voice_level(0);
  CHECK_NEAR(before, 1.0, 1e-3);
  r.NoteOn(69, 64);  // same key again, softer: same voice
  r.Run(1);
  const float after = r.synth.voice_level(0);
  CHECK(after <= before && after > 0.9f * before);  // carries on from where it was
  r.RunSeconds(1.5);
  CHECK_NEAR(r.synth.voice_level(0), (64.0 / 127.0) * (64.0 / 127.0), 2e-3);
  CHECK_EQ(r.synth.ActiveVoices(), 1);
}

TEST(synth_sustain_pedal_holds_notes) {
  Rig r;
  r.Controller(64, 127);
  r.NoteOn(69);
  r.Run(50);
  r.NoteOff(69);
  r.RunSeconds(0.5);
  CHECK_EQ(r.synth.ActiveVoices(), 1);
  CHECK(Rms(r.left, r.left.size() - 4800, r.left.size()) > 0.05);
  r.Controller(64, 0);
  r.RunSeconds(0.5);
  CHECK_EQ(r.synth.ActiveVoices(), 0);
}

TEST(synth_all_voices_share_one_shape) {
  // WAVE half way between sine and triangle. Two different notes must show
  // the same harmonic make-up, and it must be the table's.
  const Wavetable& t = SharedBank().table(0);
  std::vector<std::complex<double>> cycle(kFrameSize);
  for (int i = 0; i < kFrameSize; ++i) {
    cycle[static_cast<size_t>(i)] = 0.5 * (static_cast<double>(t.Level(0, 0)[i]) + t.Level(1, 0)[i]);
  }
  Fft(&cycle);
  const double table3 = std::abs(cycle[3]) / std::abs(cycle[1]);
  const double table5 = std::abs(cycle[5]) / std::abs(cycle[1]);

  const int notes[] = {57, 69};
  for (int note : notes) {
    Rig r;
    r.pot[kPotWave] = 0.125f;
    r.NoteOn(note, 30);  // quiet, so the soft clipper adds nothing measurable
    r.RunSeconds(1.0);
    const double hz = NoteHz(note);
    const size_t a = 9600, b = r.left.size();
    const double h1 = SineAmplitude(r.left, a, b, hz);
    const double h3 = SineAmplitude(r.left, a, b, 3 * hz);
    const double h5 = SineAmplitude(r.left, a, b, 5 * hz);
    CHECK_NEAR(h3 / h1, table3, table3 * 0.01);
    CHECK_NEAR(h5 / h1, table5, table5 * 0.01);
    testing::Note("note %d: 3rd harmonic %.5f, 5th %.5f of the fundamental (table: %.5f, %.5f)",
                  note, h3 / h1, h5 / h1, table3, table5);
  }
}

TEST(synth_velocity_sets_the_level) {
  double rms[2];
  const int velocity[2] = {64, 32};
  for (int i = 0; i < 2; ++i) {
    Rig r;
    r.NoteOn(69, velocity[i]);
    r.RunSeconds(0.5);
    rms[i] = Rms(r.left, 9600, r.left.size());
  }
  CHECK_NEAR(rms[0] / rms[1], 4.0, 0.04);  // half the velocity: a quarter of the level
}

TEST(synth_envelope_amount_moves_the_cutoff) {
  // A saw through the low-pass with CUTOFF low. ENV AMT up opens the filter
  // while the note sounds, ENV AMT down closes it further.
  double rms[3];
  const float amounts[3] = {0.0f, 0.5f, 1.0f};
  for (int i = 0; i < 3; ++i) {
    Rig r;
    r.pot[kPotWave] = 0.5f;
    r.pot[kPotCutoff] = 0.3f;  // 159 Hz
    r.pot[kPotEnvAmt] = amounts[i];
    r.NoteOn(48, 127);  // 131 Hz
    r.RunSeconds(0.5);
    rms[i] = Rms(r.left, 9600, r.left.size());
  }
  CHECK(rms[2] > 1.5 * rms[1]);
  CHECK(rms[0] < 0.3 * rms[1]);
  testing::Note("level with ENV AMT fully down / centre / fully up: %.4f / %.4f / %.4f", rms[0],
                rms[1], rms[2]);
}

TEST(synth_key_tracking) {
  // Band-pass set to middle C's pitch. With full key tracking the filter
  // stays on each note's fundamental, so every note comes out equally loud.
  const float cutoff_pot = static_cast<float>(std::log(NoteHz(60) / 20.0) / std::log(1000.0));
  const int notes[] = {48, 60, 72, 84};
  double rms[2][4];
  for (int tracking = 0; tracking < 2; ++tracking) {
    for (int i = 0; i < 4; ++i) {
      Rig r;
      r.synth.settings().filter_mode = kFilterBandPass;
      r.synth.settings().key_tracking = static_cast<float>(tracking);
      r.pot[kPotCutoff] = cutoff_pot;
      r.pot[kPotReso] = 0.5f;  // Q 3.2
      r.NoteOn(notes[i], 60);
      r.RunSeconds(0.6);
      rms[tracking][i] = Rms(r.left, 14400, r.left.size());
    }
  }
  for (int i = 0; i < 4; ++i) CHECK_NEAR(rms[1][i] / rms[1][1], 1.0, 0.02);
  CHECK(rms[0][3] < 0.2 * rms[0][1]);  // without tracking, two octaves up is well off the band
  CHECK(rms[0][0] < 0.5 * rms[0][1]);
  testing::Note("band-pass at middle C, notes C3 C4 C5 C6: tracking on %.4f %.4f %.4f %.4f, "
                "off %.4f %.4f %.4f %.4f",
                rms[1][0], rms[1][1], rms[1][2], rms[1][3], rms[0][0], rms[0][1], rms[0][2],
                rms[0][3]);
}

TEST(synth_midi_channel_setting) {
  Rig r;
  r.synth.settings().midi_channel = 2;
  r.NoteOn(60, 100, 0);  // channel 1: ignored
  r.Run(2);
  CHECK_EQ(r.synth.ActiveVoices(), 0);
  r.NoteOn(60, 100, 1);  // channel 2
  r.Run(2);
  CHECK_EQ(r.synth.ActiveVoices(), 1);
  r.synth.settings().midi_channel = 0;  // every channel
  r.NoteOn(64, 100, 9);
  r.Run(2);
  CHECK_EQ(r.synth.ActiveVoices(), 2);
}

TEST(synth_mono_setting) {
  Rig r;
  r.NoteOn(69);
  r.Run(200);
  // The first voice sits slightly left of centre.
  const double l = Rms(r.left, 4800, r.left.size()), rr = Rms(r.right, 4800, r.right.size());
  CHECK(l > rr * 1.02 && l < rr * 1.2);
  r.synth.settings().mono = true;
  r.Clear();
  r.Run(200);
  bool same = true;
  for (size_t i = 0; i < r.left.size(); ++i) same = same && r.left[i] == r.right[i];
  CHECK(same);
  CHECK(Rms(r.left, 0, r.left.size()) > 0.05);
}

TEST(synth_voice_count_setting) {
  Rig r;
  r.synth.settings().num_voices = 4;
  for (int i = 0; i < 6; ++i) r.NoteOn(60 + i);
  r.Run(20);
  CHECK_EQ(r.synth.ActiveVoices(), 4);
  r.synth.settings().num_voices = 2;  // the extra voices are faded out in about 5 ms
  r.Run(20);
  CHECK_EQ(r.synth.ActiveVoices(), 2);
  r.synth.settings().num_voices = 16;
  for (int i = 0; i < 16; ++i) r.NoteOn(40 + i);
  r.Run(20);
  CHECK_EQ(r.synth.ActiveVoices(), 16);
}

TEST(synth_table_setting) {
  Rig r;
  DisplayState s;
  r.synth.settings().table = 2;
  r.Run(2);
  r.synth.GetDisplayState(&s);
  CHECK(std::string(s.table->name) == "SWEEP");
  r.synth.settings().table = 99;  // out of range: the last table
  r.Run(2);
  r.synth.GetDisplayState(&s);
  CHECK(std::string(s.table->name) == "VOWEL");
}

TEST(synth_all_sound_off) {
  Rig r;
  r.pot[kPotRelease] = 1.0f;  // 10 s
  r.Controller(64, 127);
  for (int i = 0; i < 3; ++i) r.NoteOn(60 + 4 * i);
  r.Run(50);
  r.Controller(120, 0);
  r.Run(10);
  CHECK_EQ(r.synth.ActiveVoices(), 0);
}

TEST(synth_output_never_exceeds_full_scale) {
  // Sixteen loud saws through a resonant low-pass, reverb half up.
  Rig r;
  r.synth.settings().num_voices = 16;
  r.pot[kPotWave] = 0.5f;
  r.pot[kPotCutoff] = 0.5f;
  r.pot[kPotReso] = 1.0f;
  r.pot[kPotReverb] = 0.5f;
  for (int i = 0; i < 16; ++i) r.NoteOn(36 + 3 * i, 127);
  r.RunSeconds(2.0);
  CHECK(MaxAbs(r.left, 0, r.left.size()) <= 1.0);
  CHECK(MaxAbs(r.right, 0, r.right.size()) <= 1.0);
  bool finite = true;
  for (float x : r.left) finite = finite && std::isfinite(x);
  CHECK(finite);
  testing::Note("16 voices, Q 20, reverb 50%%: peak %.3f, samples limited at full scale: %u",
                MaxAbs(r.left, 0, r.left.size()), r.synth.clipped_samples());
}

TEST(soft_clip_shape) {
  CHECK_NEAR(SoftClip(0.0f), 0.0, 0.0);
  CHECK_NEAR(SoftClip(0.05f), 0.05, 0.05 * 0.002);  // small signals pass unchanged
  CHECK_NEAR(SoftClip(3.0f), 1.0, 0.0);
  CHECK_NEAR(SoftClip(10.0f), 1.0, 0.0);
  float last = -2.0f;
  for (int i = -500; i <= 500; ++i) {
    const float x = static_cast<float>(i) * 0.01f;
    const float y = SoftClip(x);
    CHECK(y >= last - 2e-7f);  // rising, to within rounding where it flattens out
    CHECK(y <= 1.0f && y >= -1.0f);
    CHECK_NEAR(SoftClip(-x), -y, 1e-7);
    last = y;
  }
}
