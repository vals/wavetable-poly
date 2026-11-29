// The Wavetable Poly module on a Daisy Seed: the hardware layer around the
// engine in ../core, written against libDaisy. Pins are in pins.h.
//
// NEVER RUN ON HARDWARE (written 2026-11-10, no Seed available). It compiles
// and links; everything else is unproven.
//
// What runs where:
//   Audio interrupt, once per 48-sample block (1 ms): reads the encoder and
//     the BACK button, hands the eleven ADC readings to the engine, and lets
//     the engine fill the block.
//   UART interrupt: hands each MIDI byte to the engine, which queues it for
//     the next block.
//   Main loop: redraws the display about 30 times a second and acts on the
//     encoder.
//
// Built with WTP_NO_ANALOG_INPUTS (`make seed-breadboard`) the nine pots and
// two CV inputs are not read: the knobs stay at the bare-Seed demo's values
// and the CVs at 0 V. That is for a Seed on a breadboard with only the MIDI
// input and the display wired up, where those eleven pins would float.
#include <cstddef>
#include <cstdint>

#include "daisy_seed.h"
#include "dev/oled_sh1106.h"
#include "util/scopedirqblocker.h"

#include "../core/config.h"
#include "../core/display.h"
#include "../core/synth.h"

#include "demo_sequence.h"  // only for the fixed knob values
#include "engine.h"
#include "frame_copy.h"
#include "pins.h"

namespace {

// ---- choices made here, none tried on hardware ----

// libDaisy's default processor clock is 400 MHz; `true` selects its 480 MHz
// "boost" setting. DESIGN.md's block diagram says 480 MHz. Left at the
// library default until the processor load has been measured on a board.
constexpr bool kBoostClock = false;

constexpr uint32_t kFramePeriodMs = 33;  // display redraw, about 30 per second

// Set to true if the picture turns out upside down on the fitted display.
constexpr bool kRotateDisplay180 = false;

// The pots have 100 nF at the pin, so the library's short default sampling
// time is enough. The CV pins are driven straight by an op-amp (MCP6002),
// which needs longer to recover from the converter's sampling kick.
constexpr daisy::AdcChannelConfig::ConversionSpeed kPotSampling =
    daisy::AdcChannelConfig::SPEED_8CYCLES_5;
constexpr daisy::AdcChannelConfig::ConversionSpeed kCvSampling =
    daisy::AdcChannelConfig::SPEED_64CYCLES_5;

constexpr int kNumAdcChannels = wtp::kNumPots + wtp::kNumCvs;

#ifdef WTP_NO_ANALOG_INPUTS
constexpr bool kAnalogInputs = false;
#else
constexpr bool kAnalogInputs = true;
#endif

// ---- display ----

// libDaisy's SH1106 driver keeps a frame buffer in the same layout as
// wtp::Frame (frame_copy.h), but only offers pixel-by-pixel access to it.
// This adds a whole-frame copy.
class Oled : public daisy::SH11064WireSpi128x64Driver {
 public:
  void Show(const wtp::Frame& frame) {
    static_assert(sizeof(buffer_) == wtp_seed::kFrameBytes,
                  "frame and driver buffer differ in size");
    wtp_seed::CopyFrame(frame, kRotateDisplay180, buffer_);
    Update();  // blocking, about 3 ms at the SPI speed set below
  }
};

// ---- hardware and engine ----

daisy::DaisySeed hw;
Oled oled;
daisy::Encoder encoder;
daisy::Switch back_button;
daisy::UartHandler midi_uart;
uint8_t DMA_BUFFER_MEM_SECTION midi_rx_buffer[256];

wtp::Synth* synth = nullptr;
const wtp::WavetableBank* bank = nullptr;

// Written only by the audio interrupt, read by the main loop, which keeps its
// own "last seen" copy. They only ever count up or down, so no lock is needed.
volatile int32_t encoder_position = 0;
volatile uint32_t encoder_presses = 0;
volatile uint32_t back_presses = 0;

void AudioCallback(daisy::AudioHandle::InputBuffer /*in*/,
                   daisy::AudioHandle::OutputBuffer out,
                   size_t size) {
  if (size != static_cast<size_t>(wtp::kBlockSize)) {
    // The engine works in blocks of exactly kBlockSize. main() sets that
    // size, so this is not expected to happen; stay silent if it does.
    for (size_t i = 0; i < size; ++i) out[0][i] = out[1][i] = 0.0f;
    return;
  }

  // Encoder and button: libDaisy's debouncers want a call every millisecond.
  encoder.Debounce();
  back_button.Debounce();
  encoder_position = encoder_position + encoder.Increment();
  if (encoder.RisingEdge()) encoder_presses = encoder_presses + 1;
  if (back_button.RisingEdge()) back_presses = back_presses + 1;

  // Pots and CVs, raw: 0 = 0 V at the pin, 1 = 3.3 V. The engine knows that
  // the CV stage inverts (core/board.h); nothing is flipped here.
  if (kAnalogInputs) {
    for (int i = 0; i < wtp::kNumPots; ++i) {
      synth->SetPotAdc(i, hw.adc.GetFloat(static_cast<uint8_t>(i)));
    }
    for (int i = 0; i < wtp::kNumCvs; ++i) {
      synth->SetCvAdc(i, hw.adc.GetFloat(static_cast<uint8_t>(wtp::kNumPots + i)));
    }
  }

  // The engine's output is already what the codec should get: the sign flip
  // for the board's inverting output stage is inside it.
  synth->Process(out[0], out[1]);
}

// Called by libDaisy from the UART interrupt with the bytes that arrived.
void MidiReceived(uint8_t* data, size_t size, void* /*context*/,
                  daisy::UartHandler::Result result) {
  if (result != daisy::UartHandler::Result::OK) return;
  for (size_t i = 0; i < size; ++i) synth->MidiByte(data[i]);
}

void InitDisplay() {
  Oled::Config config;
  // libDaisy's defaults for this driver are SPI1, transmit only, 8 bits,
  // clock idle low, data taken on the first edge, 25 MHz / 8 = 3.1 MHz by
  // the library's clock settings, chip select driven by the SPI peripheral.
  // Only the pins are set here; all but reset are also the library's defaults.
  config.transport_config.spi_config.pin_config.sclk = wtp_seed::pins::kOledClock;
  config.transport_config.spi_config.pin_config.mosi = wtp_seed::pins::kOledData;
  config.transport_config.spi_config.pin_config.nss = wtp_seed::pins::kOledChipSelect;
  config.transport_config.pin_config.dc = wtp_seed::pins::kOledDataCommand;
  config.transport_config.pin_config.reset = wtp_seed::pins::kOledReset;
  oled.Init(config);
}

void InitAdc() {
  daisy::AdcChannelConfig config[kNumAdcChannels];
  for (int i = 0; i < wtp::kNumPots; ++i) {
    config[i].InitSingle(wtp_seed::pins::kPot[i], kPotSampling);
  }
  for (int i = 0; i < wtp::kNumCvs; ++i) {
    config[wtp::kNumPots + i].InitSingle(wtp_seed::pins::kCv[i], kCvSampling);
  }
  // The library's default: every reading is the average of 32 conversions.
  // With the sampling times above, and the ADC clock the library sets, all
  // eleven inputs should come round in the order of 1000 times a second
  // (calculated, not measured). The engine reads them 1000 times a second.
  hw.adc.Init(config, kNumAdcChannels);
  hw.adc.Start();
}

void InitMidi() {
  daisy::UartHandler::Config config;  // 31250 baud, 8 bits, no parity, 1 stop bit
  config.periph = daisy::UartHandler::Config::Peripheral::USART_1;
  config.mode = daisy::UartHandler::Config::Mode::TX_RX;
  config.pin_config.rx = wtp_seed::pins::kMidiIn;
  config.pin_config.tx = wtp_seed::pins::kMidiOut;
  midi_uart.Init(config);
  // The same background receive libDaisy's own MIDI class uses.
  midi_uart.DmaListenStart(midi_rx_buffer, sizeof(midi_rx_buffer), MidiReceived, nullptr);
}

}  // namespace

int main() {
  hw.Init(kBoostClock);
  hw.SetAudioSampleRate(daisy::SaiHandle::Config::SampleRate::SAI_48KHZ);
  hw.SetAudioBlockSize(wtp::kBlockSize);

  // Display first, so there is something to read while the tables are built
  // (how long that takes on the Seed has not been measured).
  wtp::Frame frame;
  InitDisplay();
  frame.DrawText(0, 0, "WAVETABLE POLY");
  frame.DrawText(0, 16, "BUILDING TABLES");
  oled.Show(frame);

  const wtp_seed::Engine engine = wtp_seed::StartEngine();
  synth = engine.synth;
  bank = engine.bank;

  encoder.Init(wtp_seed::pins::kEncoderA, wtp_seed::pins::kEncoderB,
               wtp_seed::pins::kEncoderSwitch);
  back_button.Init(wtp_seed::pins::kBack);
  if (kAnalogInputs) {
    InitAdc();
    // Let the converter go round a few times, so the first block sees where
    // the knobs really are.
    daisy::System::Delay(20);
  } else {
    for (int p = 0; p < wtp::kNumPots; ++p) {
      synth->SetPotAdc(p, wtp_seed::demo::kKnobs[p]);
    }
    for (int c = 0; c < wtp::kNumCvs; ++c) synth->SetCvAdc(c, 0.5f);  // 0 V
  }
  InitMidi();
  hw.StartAudio(AudioCallback);
  hw.SetLed(true);  // the Seed's own LED: running

  int32_t seen_position = 0;
  uint32_t last_frame_ms = daisy::System::GetNow();
  for (;;) {
    // INTERIM, until the menu screens exist: turning SELECT steps through the
    // wavetables. Its push switch and the BACK button are read and counted
    // (encoder_presses, back_presses) but nothing acts on them yet.
    const int32_t position = encoder_position;
    const int32_t steps = position - seen_position;
    seen_position = position;
    if (steps != 0) {
      const int tables = bank->num_tables();
      int table = (synth->settings().table + steps) % tables;
      if (table < 0) table += tables;
      synth->settings().table = table;  // picked up at the next block
    }

    const uint32_t now = daisy::System::GetNow();
    if (now - last_frame_ms >= kFramePeriodMs) {
      last_frame_ms = now;
      wtp::DisplayState state;
      {
        // The engine changes these values in the audio interrupt; hold it
        // off for the moment the copy takes.
        daisy::ScopedIrqBlocker hold;
        synth->GetDisplayState(&state);
      }
      wtp::DrawMainScreen(state, &frame);
      oled.Show(frame);
    }
  }
}
