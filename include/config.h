#pragma once
#include <cstdint>

namespace eclarinet {

// --- ESP32-S3 ADC1 & Control Pins (ADC2 untouched for BLE/Wi-Fi) ---
constexpr uint8_t PIN_BREATH      = 1;   // ADC1_CH0: XGZP6847A direct
constexpr uint8_t PIN_BITE        = 2;   // ADC1_CH1: SS49E reed sensor direct
constexpr uint8_t PIN_MUX_A_SIG   = 3;   // ADC1_CH2: CD74HC4067 A (16 ch)
constexpr uint8_t PIN_MUX_B_SIG   = 4;   // ADC1_CH3: CD74HC4067 B (16 ch)
constexpr uint8_t PIN_MUX_S0      = 5;   // Shared Mux Address S0
constexpr uint8_t PIN_MUX_S1      = 6;   // Shared Mux Address S1
constexpr uint8_t PIN_MUX_S2      = 7;   // Shared Mux Address S2
constexpr uint8_t PIN_MUX_S3      = 8;   // Shared Mux Address S3
constexpr uint8_t PIN_IR_LED_GATE = 9;   // MOSFET gate for 7x QRE1113 IR LEDs
constexpr uint8_t PIN_I2C_SDA     = 10;  // Reserved for future IMU / OLED
constexpr uint8_t PIN_I2C_SCL     = 11;
constexpr uint8_t PIN_UART1_TX    = 17;  // UART1 TX -> T113-S3 UART3_RX (PB7) 2 Mbps COBS
constexpr uint8_t PIN_UART1_RX    = 18;  // UART1 RX <- T113-S3 UART3_TX (PB6)
constexpr uint8_t PIN_USB_DM      = 19;  // Native USB OTG D-
constexpr uint8_t PIN_USB_DP      = 20;  // Native USB OTG D+

constexpr uint8_t NUM_CHANNELS     = 26;
constexpr uint8_t NUM_KEY_CHANNELS = 24;
constexpr uint8_t NUM_OPTICAL_HOLES = 7;

// 26 Continuous Analog Channels (0..1 direct, 2..17 Mux A, 18..25 Mux B)
enum ChannelId : uint8_t {
  CH_BREATH = 0,
  CH_BITE   = 1,

  // Mux A (0..15) -> Key Bitmask Bits 0..15
  CH_HOLE_THUMB = 2,   // Mux A0: Left Thumb hole (QRE1113)
  CH_HOLE_L1    = 3,   // Mux A1: LH Index (QRE1113)
  CH_HOLE_L2    = 4,   // Mux A2: LH Middle (QRE1113)
  CH_HOLE_L3    = 5,   // Mux A3: LH Ring (QRE1113)
  CH_HOLE_R1    = 6,   // Mux A4: RH Index (QRE1113)
  CH_HOLE_R2    = 7,   // Mux A5: RH Middle (QRE1113)
  CH_HOLE_R3    = 8,   // Mux A6: RH Ring (QRE1113)
  CH_TRILL_1    = 9,   // Mux A7: RH Side Trill 1 (top)
  CH_TRILL_2    = 10,  // Mux A8: RH Side Trill 2
  CH_TRILL_3    = 11,  // Mux A9: RH Side Trill 3
  CH_TRILL_4    = 12,  // Mux A10: RH Side Trill 4 (bottom)
  CH_REGISTER   = 13,  // Mux A11: Thumb Register / Speaker key
  CH_THROAT_A   = 14,  // Mux A12: Front Throat A key
  CH_THROAT_GS  = 15,  // Mux A13: Side Throat G# key
  CH_SLIVER_L   = 16,  // Mux A14: LH Ring/Middle C#/G# sliver
  CH_SLIVER_R   = 17,  // Mux A15: RH Index/Middle Eb/Bb sliver

  // Mux B (0..7) -> Key Bitmask Bits 16..23 (Mux B 8..15 spare)
  CH_LP_E_B     = 18,  // Mux B0: LH Pinky E3 / B4
  CH_LP_FS_CS   = 19,  // Mux B1: LH Pinky F#3 / C#5
  CH_LP_F_C     = 20,  // Mux B2: LH Pinky F3 / C5
  CH_LP_GS_DS   = 21,  // Mux B3: LH Pinky G#3 / D#5
  CH_RP_E_B     = 22,  // Mux B4: RH Pinky E3 / B4
  CH_RP_FS_CS   = 23,  // Mux B5: RH Pinky F#3 / C#5
  CH_RP_F_C     = 24,  // Mux B6: RH Pinky F3 / C5
  CH_RP_GS_DS   = 25   // Mux B7: RH Pinky G#3 / D#5
};

// Optional Mux B spare channel hooks (C8..C15) for future concentric rings + LH Eb
constexpr uint8_t MUX_B_SPARE_COUNT = 8;
constexpr uint8_t CH_RING_L1        = 26;  // Mux B8  (future extension)
constexpr uint8_t CH_RING_L2        = 27;  // Mux B9  (future extension)
constexpr uint8_t CH_RING_L3        = 28;  // Mux B10 (future extension)
constexpr uint8_t CH_RING_R1        = 29;  // Mux B11 (future extension)
constexpr uint8_t CH_RING_R2        = 30;  // Mux B12 (future extension)
constexpr uint8_t CH_RING_R3        = 31;  // Mux B13 (future extension)
constexpr uint8_t CH_LH_EB          = 32;  // Mux B14 (future extension)
constexpr uint8_t CH_SPARE_B15      = 33;  // Mux B15 (future extension)

enum class OutputMode : uint8_t {
  STANDARD_MIDI  = 0,  // Mode A: USB/BLE MIDI (SWAM, Surge XT, Vital)
  COBS_TELEMETRY = 1   // Mode B: Raw 26-ch float stream (Faust / Max / PD)
};

struct CalibConfig {
  uint16_t open_mv[NUM_CHANNELS];
  uint16_t closed_mv[NUM_CHANNELS];
  float hyst_low[NUM_CHANNELS];
  float hyst_high[NUM_CHANNELS];

  float breath_zero_mv    = 250.0f;
  float breath_deadzone   = 0.02f;
  float breath_gain       = 1.0f;
  float breath_on_thresh  = 0.04f;
  float breath_off_thresh = 0.025f;
  float breath_gamma      = 1.6f;

  float bite_center       = 0.50f;
  float bite_deadzone     = 0.04f;
  float bite_bend_cents   = 100.0f;  // +/- 1 semitone max bite bend

  uint16_t debounce_ms    = 18;      // Gordophone break settling window
  uint32_t idle_sleep_sec = 900;     // 15-minute inactivity auto-sleep timeout
  float ema_alpha         = 0.25f;   // ~3-4 ms time constant @ 1 kHz
  bool phase1_only        = false;   // true = Breath + Bite bench mode
  OutputMode output_mode  = OutputMode::STANDARD_MIDI;
};

inline CalibConfig makeDefaultConfig() {
  CalibConfig cfg{};
  for (uint8_t i = 0; i < NUM_CHANNELS; ++i) {
    cfg.open_mv[i]   = 1650;
    cfg.closed_mv[i] = 2400;
    cfg.hyst_low[i]  = 0.45f;
    cfg.hyst_high[i] = 0.65f;
  }
  // Breath sensor XGZP6847A (0.2 V - 2.7 V)
  cfg.open_mv[CH_BREATH]   = 250;
  cfg.closed_mv[CH_BREATH] = 2600;
  // Optical tone holes (ON - OFF differential mV: higher when finger covers hole)
  for (uint8_t ch = CH_HOLE_THUMB; ch <= CH_HOLE_R3; ++ch) {
    cfg.open_mv[ch]   = 40;
    cfg.closed_mv[ch] = 950;
  }
  return cfg;
}

}  // namespace eclarinet
