#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include <algorithm>
#include <cmath>
#include "config.h"

namespace eclarinet {

class SensorBus {
 public:
  void begin(CalibConfig& cfg) {
    cfg_ = &cfg;
    analogReadResolution(12);
    analogSetAttenuation(ADC_11db);

    pinMode(PIN_MUX_S0, OUTPUT);
    pinMode(PIN_MUX_S1, OUTPUT);
    pinMode(PIN_MUX_S2, OUTPUT);
    pinMode(PIN_MUX_S3, OUTPUT);
    pinMode(PIN_IR_LED_GATE, OUTPUT);
    digitalWrite(PIN_IR_LED_GATE, LOW);

    loadFromNVS();
    for (uint8_t i = 0; i < NUM_CHANNELS; ++i) {
      norm_[i] = 0.0f;
      raw_mv_[i] = 0;
    }
  }

  // Stage 1 + Stage 2: Runs once per 1 kHz frame
  void update() {
    // 1. Direct priority reads (Breath + Bite)
    raw_mv_[CH_BREATH] = analogReadMilliVolts(PIN_BREATH);
    raw_mv_[CH_BITE]   = analogReadMilliVolts(PIN_BITE);
    filterChannel(CH_BREATH);
    filterChannel(CH_BITE);

    if (cfg_->phase1_only) return;

    // 2. Lockstep scan of both CD74HC4067 multiplexers (16 addresses)
    for (uint8_t addr = 0; addr < 16; ++addr) {
      setMuxAddress(addr);
      delayMicroseconds(20);  // Mux + ADC sample-and-hold settling

      const uint8_t ch_a = CH_HOLE_THUMB + addr;
      if (addr < NUM_OPTICAL_HOLES) {
        // Ambient light rejection: measure OFF, pulse IR LEDs, measure ON
        digitalWrite(PIN_IR_LED_GATE, LOW);
        delayMicroseconds(15);
        const int off_mv = analogReadMilliVolts(PIN_MUX_A_SIG);

        digitalWrite(PIN_IR_LED_GATE, HIGH);
        delayMicroseconds(20);
        const int on_mv = analogReadMilliVolts(PIN_MUX_A_SIG);
        digitalWrite(PIN_IR_LED_GATE, LOW);

        raw_mv_[ch_a] = static_cast<uint16_t>(std::max(0, off_mv - on_mv));
      } else {
        raw_mv_[ch_a] = analogReadMilliVolts(PIN_MUX_A_SIG);
      }
      filterChannel(ch_a);

      // Mux B channels 0..7 map to Pinky keys (channels 18..25)
      if (addr < 8) {
        const uint8_t ch_b = CH_LP_E_B + addr;
        raw_mv_[ch_b] = analogReadMilliVolts(PIN_MUX_B_SIG);
        filterChannel(ch_b);
      }
    }
  }

  // Diagnostic read for a single QRE1113 tone hole (hole_idx: 0..6)
  void readOpticalPair(uint8_t hole_idx, int& off_mv, int& on_mv) {
    if (hole_idx >= NUM_OPTICAL_HOLES) return;
    setMuxAddress(hole_idx);
    delayMicroseconds(20);

    digitalWrite(PIN_IR_LED_GATE, LOW);
    delayMicroseconds(15);
    off_mv = analogReadMilliVolts(PIN_MUX_A_SIG);

    digitalWrite(PIN_IR_LED_GATE, HIGH);
    delayMicroseconds(20);
    on_mv = analogReadMilliVolts(PIN_MUX_A_SIG);
    digitalWrite(PIN_IR_LED_GATE, LOW);
  }

  float readAutoZeroBreathMv(uint16_t samples = 64) {
    uint32_t acc = 0;
    for (uint16_t i = 0; i < samples; ++i) {
      acc += analogReadMilliVolts(PIN_BREATH);
      delay(1);
    }
    cfg_->breath_zero_mv = static_cast<float>(acc) / samples;
    cfg_->open_mv[CH_BREATH] = static_cast<uint16_t>(cfg_->breath_zero_mv);
    return cfg_->breath_zero_mv;
  }

  void captureEndpoint(uint8_t ch, bool is_closed) {
    if (ch >= NUM_CHANNELS) return;
    if (is_closed) {
      cfg_->closed_mv[ch] = raw_mv_[ch];
    } else {
      cfg_->open_mv[ch] = raw_mv_[ch];
    }
  }

  bool saveToNVS() {
    if (!prefs_.begin("eclarinet", false)) return false;
    const bool saved = prefs_.putBytes("cfg", cfg_, sizeof(CalibConfig)) == sizeof(CalibConfig);
    prefs_.end();
    return saved;
  }

  void loadFromNVS() {
    prefs_.begin("eclarinet", true);
    if (prefs_.getBytesLength("cfg") == sizeof(CalibConfig)) {
      prefs_.getBytes("cfg", cfg_, sizeof(CalibConfig));
    }
    prefs_.end();
  }

  const float* normalized() const { return norm_; }
  float value(uint8_t ch) const { return norm_[ch]; }
  uint16_t rawMv(uint8_t ch) const { return raw_mv_[ch]; }

 private:
  void setMuxAddress(uint8_t addr) {
    digitalWrite(PIN_MUX_S0, (addr >> 0) & 0x01);
    digitalWrite(PIN_MUX_S1, (addr >> 1) & 0x01);
    digitalWrite(PIN_MUX_S2, (addr >> 2) & 0x01);
    digitalWrite(PIN_MUX_S3, (addr >> 3) & 0x01);
  }

  void filterChannel(uint8_t ch) {
    const float open_v   = static_cast<float>(cfg_->open_mv[ch]);
    const float closed_v = static_cast<float>(cfg_->closed_mv[ch]);
    const float span     = closed_v - open_v;
    float target = 0.0f;
    if (std::fabs(span) > 5.0f) {
      target = (static_cast<float>(raw_mv_[ch]) - open_v) / span;
      target = std::clamp(target, 0.0f, 1.0f);
    }
    norm_[ch] += cfg_->ema_alpha * (target - norm_[ch]);
  }

  CalibConfig* cfg_ = nullptr;
  Preferences prefs_;
  uint16_t raw_mv_[NUM_CHANNELS]{};
  float norm_[NUM_CHANNELS]{};
};

}  // namespace eclarinet
