#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "config.h"
#include "storage_backend.h"

namespace eclarinet {

class CommandProcessor {
 public:
  static constexpr uint16_t kMinDebounceMs = 1;
  static constexpr uint16_t kMaxDebounceMs = 100;
  static constexpr float kMinHyst = 0.05f;
  static constexpr float kMaxHyst = 0.95f;
  static constexpr float kMinHystGap = 0.02f;

  // Returns true if the command was handled by the protocol processor.
  // Writes a concise single- or multi-line response into out_buf.
  bool process(const char* raw_cmd,
               CalibConfig& cfg,
               const uint16_t current_raw_mv[NUM_CHANNELS],
               StorageBackend* storage,
               bool& config_dirty,
               char* out_buf,
               size_t out_size) const {
    if (!raw_cmd || !out_buf || out_size == 0) return false;
    out_buf[0] = '\0';

    // Trim leading whitespace
    while (*raw_cmd == ' ' || *raw_cmd == '\t' || *raw_cmd == '\r' || *raw_cmd == '\n') {
      ++raw_cmd;
    }
    if (*raw_cmd == '\0') return false;

    // 1. SET_DEBOUNCE <ms> or SET_DEBOUNCE:<ms>
    if (startsWith(raw_cmd, "SET_DEBOUNCE ") || startsWith(raw_cmd, "SET_DEBOUNCE:")) {
      const char* arg = raw_cmd + 13;
      char* end = nullptr;
      const long val = std::strtol(arg, &end, 10);
      if (end == arg || !equalsTrimmed(end, "")) {
        std::snprintf(out_buf, out_size, "ERR:BAD_DEBOUNCE");
        return true;
      }
      const uint16_t clamped = static_cast<uint16_t>(
          std::clamp<long>(val, kMinDebounceMs, kMaxDebounceMs));
      cfg.debounce_ms = clamped;
      config_dirty = true;
      std::snprintf(out_buf, out_size, "OK:DEBOUNCE=%u", clamped);
      return true;
    }

    // 2. SET_HYST <ch> <low> <high>
    if (startsWith(raw_cmd, "SET_HYST ")) {
      int ch = -1;
      char extra;
      float low = 0.0f;
      float high = 0.0f;
      if (std::sscanf(raw_cmd + 9, "%d %f %f %c", &ch, &low, &high, &extra) != 3 ||
          !std::isfinite(low) || !std::isfinite(high) ||
          ch < 0 || ch >= static_cast<int>(NUM_CHANNELS)) {
        std::snprintf(out_buf, out_size, "ERR:BAD_HYST");
        return true;
      }
      low = std::clamp(low, kMinHyst, kMaxHyst - kMinHystGap);
      high = std::clamp(high, low + kMinHystGap, kMaxHyst);
      cfg.hyst_low[ch] = low;
      cfg.hyst_high[ch] = high;
      config_dirty = true;
      std::snprintf(out_buf, out_size, "OK:HYST ch=%d low=%.3f high=%.3f", ch, low, high);
      return true;
    }

    // 3. SET_BREATH_CURVE <deadzone> <gain> <gamma>
    if (startsWith(raw_cmd, "SET_BREATH_CURVE ")) {
      char extra;
      float deadzone = 0.0f;
      float gain = 1.0f;
      float gamma = 1.0f;
      if (std::sscanf(raw_cmd + 17, "%f %f %f %c", &deadzone, &gain, &gamma, &extra) != 3 ||
          !std::isfinite(deadzone) || !std::isfinite(gain) || !std::isfinite(gamma)) {
        std::snprintf(out_buf, out_size, "ERR:BAD_BREATH_CURVE");
        return true;
      }
      cfg.breath_deadzone = std::clamp(deadzone, 0.0f, 0.25f);
      cfg.breath_gain = std::clamp(gain, 0.1f, 4.0f);
      cfg.breath_gamma = std::clamp(gamma, 0.3f, 4.0f);
      config_dirty = true;
      std::snprintf(out_buf, out_size, "OK:BREATH_CURVE dz=%.3f gain=%.3f gamma=%.3f",
                    cfg.breath_deadzone, cfg.breath_gain, cfg.breath_gamma);
      return true;
    }

    // 4. CAL_CAPTURE_REST
    if (equalsTrimmed(raw_cmd, "CAL_CAPTURE_REST")) {
      if (current_raw_mv) {
        for (uint8_t i = 0; i < NUM_CHANNELS; ++i) {
          cfg.open_mv[i] = current_raw_mv[i];
        }
        cfg.breath_zero_mv = static_cast<float>(current_raw_mv[CH_BREATH]);
      }
      config_dirty = true;
      std::snprintf(out_buf, out_size, "OK:CAL_REST");
      return true;
    }

    // 5. CAL_CAPTURE_PRESSED
    if (equalsTrimmed(raw_cmd, "CAL_CAPTURE_PRESSED")) {
      if (current_raw_mv) {
        for (uint8_t i = 0; i < NUM_CHANNELS; ++i) {
          cfg.closed_mv[i] = current_raw_mv[i];
        }
      }
      config_dirty = true;
      std::snprintf(out_buf, out_size, "OK:CAL_PRESSED");
      return true;
    }

    // Zero disables automatic sleep. Units are seconds.
    if (startsWith(raw_cmd, "SET_IDLE ")) {
      const char* arg = raw_cmd + 9;
      char* end = nullptr;
      const long seconds = std::strtol(arg, &end, 10);
      if (end == arg || !equalsTrimmed(end, "") || seconds < 0 || seconds > 86400) {
        std::snprintf(out_buf, out_size, "ERR:BAD_IDLE");
        return true;
      }
      cfg.idle_sleep_sec = static_cast<uint32_t>(seconds);
      config_dirty = true;
      std::snprintf(out_buf, out_size, "OK:IDLE=%ld", seconds);
      return true;
    }

    // 6. DUMP_CONFIG
    if (equalsTrimmed(raw_cmd, "DUMP_CONFIG")) {
      std::snprintf(
          out_buf, out_size,
          "CFG debounce=%u dz=%.3f gain=%.3f gamma=%.3f idle_s=%lu mode=%u "
          "hyst0=%.3f/%.3f hyst2=%.3f/%.3f open0=%u closed0=%u",
          cfg.debounce_ms,
          cfg.breath_deadzone,
          cfg.breath_gain,
          cfg.breath_gamma,
          static_cast<unsigned long>(cfg.idle_sleep_sec),
          static_cast<unsigned>(cfg.output_mode),
          cfg.hyst_low[0], cfg.hyst_high[0],
          cfg.hyst_low[2], cfg.hyst_high[2],
          cfg.open_mv[0], cfg.closed_mv[0]);
      return true;
    }

    // 7. SAVE_NVS
    if (equalsTrimmed(raw_cmd, "SAVE_NVS")) {
      if (!storage) {
        std::snprintf(out_buf, out_size, "ERR:NO_STORAGE");
        return true;
      }
      const bool ok = storage->save(cfg);
      if (ok) {
        config_dirty = false;
        std::snprintf(out_buf, out_size, "OK:SAVED");
      } else {
        std::snprintf(out_buf, out_size, "ERR:SAVE_FAILED");
      }
      return true;
    }

    return false;
  }

 private:
  static bool startsWith(const char* s, const char* prefix) {
    return std::strncmp(s, prefix, std::strlen(prefix)) == 0;
  }

  static bool equalsTrimmed(const char* s, const char* target) {
    const size_t n = std::strlen(target);
    if (std::strncmp(s, target, n) != 0) return false;
    const char* p = s + n;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') ++p;
    return *p == '\0';
  }
};

}  // namespace eclarinet
