#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "config.h"

namespace eclarinet {

struct BreathEvent {
  bool send_note_on  = false;
  bool send_note_off = false;
  bool send_cc2      = false;
  uint8_t note       = 67;
  uint8_t prev_note  = 67;
  uint8_t velocity   = 96;
  uint8_t cc2_value  = 0;
};

class BreathEngine {
 public:
  static constexpr uint32_t CC2_MIN_INTERVAL_MS = 2;  // 500 Hz max CC2 rate

  BreathEvent update(float breath_norm, uint8_t target_note, bool note_changed,
                     const CalibConfig& cfg, uint32_t now_ms) {
    BreathEvent ev{};
    const float clamped = std::clamp(breath_norm, 0.0f, 1.0f);
    float scaled = 0.0f;
    if (clamped > cfg.breath_deadzone) {
      const float denom = std::max(0.05f, 1.0f - cfg.breath_deadzone);
      scaled = std::clamp(((clamped - cfg.breath_deadzone) / denom) * cfg.breath_gain, 0.0f, 1.0f);
    }
    const float shaped = std::pow(scaled, cfg.breath_gamma);
    const uint8_t cc2  = static_cast<uint8_t>(std::lround(shaped * 127.0f));

    if (!active_) {
      if (breath_norm >= cfg.breath_on_thresh) {
        active_      = true;
        active_note_ = target_note;
        ev.send_note_on = true;
        ev.note         = active_note_;
        ev.velocity     = std::clamp<uint8_t>(cc2, 32, 127);
        ev.send_cc2     = true;
        ev.cc2_value    = cc2;
        last_cc2_       = cc2;
        last_cc2_ms_    = now_ms;
      }
      return ev;
    }

    // Active blowing state
    if (breath_norm <= cfg.breath_off_thresh) {
      active_          = false;
      ev.send_note_off = true;
      ev.prev_note     = active_note_;
      ev.send_cc2      = true;
      ev.cc2_value     = 0;
      last_cc2_        = 0;
      last_cc2_ms_     = now_ms;
      return ev;
    }

    // Legato note transition while breath remains active
    if (note_changed && target_note != active_note_) {
      ev.send_note_on  = true;
      ev.send_note_off = true;
      ev.note          = target_note;
      ev.prev_note     = active_note_;
      ev.velocity      = std::clamp<uint8_t>(cc2, 32, 127);
      active_note_     = target_note;
    }

    // Rate-limited, on-change-only CC2 breath updates
    if (cc2 != last_cc2_ && (now_ms - last_cc2_ms_) >= CC2_MIN_INTERVAL_MS) {
      ev.send_cc2  = true;
      ev.cc2_value = cc2;
      last_cc2_    = cc2;
      last_cc2_ms_ = now_ms;
    }

    return ev;
  }

  bool isActive() const { return active_; }

 private:
  bool     active_      = false;
  uint8_t  active_note_ = 67;
  uint8_t  last_cc2_    = 255;
  uint32_t last_cc2_ms_ = 0;
};

}  // namespace eclarinet
