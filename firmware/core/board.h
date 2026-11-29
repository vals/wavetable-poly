// What the engine has to know about the analog circuits around the Daisy Seed
// (docs/hardware.md, "Circuits"). Pure arithmetic, no hardware library.
//
// The engine's interface is "raw ADC readings in, codec samples out", so the
// future hardware layer passes values straight through and every sign flip
// lives here, where the desktop tests can check it.
#ifndef WTP_BOARD_H_
#define WTP_BOARD_H_

namespace wtp {
namespace board {

// Pots: 10k linear, counter-clockwise end to ground, clockwise end to the
// analog 3.3 V (hw/netlist.py). ADC reading 0..1 rises clockwise: no flip.
inline float PotFromAdc(float adc) {
  return adc < 0.0f ? 0.0f : (adc > 1.0f ? 1.0f : adc);
}

// CV inputs: inverting stage, pin voltage = 1.65 V - 0.33 x input.
// As a fraction of the 3.3 V range: adc = 0.5 - input / 10.
// -5 V reads 1.0, +5 V reads 0.0, an unplugged jack reads 0.5.
constexpr float kCvVoltsPerAdcSpan = 10.0f;

inline float CvVoltsFromAdc(float adc) {
  if (adc < 0.0f) adc = 0.0f;
  if (adc > 1.0f) adc = 1.0f;
  return (0.5f - adc) * kCvVoltsPerAdcSpan;  // the sign flip
}

// The inverse, used by the desktop harness to stand in for the op-amp stage.
inline float CvAdcFromVolts(float volts) {
  float adc = 0.5f - volts / kCvVoltsPerAdcSpan;
  return adc < 0.0f ? 0.0f : (adc > 1.0f ? 1.0f : adc);
}

// Audio outputs: each channel goes through an inverting op-amp stage, so the
// engine multiplies what it sends to the codec by -1.
constexpr float kCodecPolarity = -1.0f;

// The desktop harness's stand-in for the output stage: jack = -codec.
// Gain is left out (the WAV file is normalised to the codec's full scale).
inline float JackFromCodec(float codec_sample) { return -codec_sample; }

}  // namespace board
}  // namespace wtp

#endif  // WTP_BOARD_H_
