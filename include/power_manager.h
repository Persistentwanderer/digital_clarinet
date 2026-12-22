#pragma once
#include <cstdint>
#include "config.h"

namespace eclarinet {

struct SleepHooks {
  virtual ~SleepHooks() = default;
  virtual void gateIrMosfetLow() = 0;
  virtual void flushNvs() = 0;
  virtual void enterDeepSleep() = 0;
};

class InactivitySleepManager {
 public:
  void reset(uint64_t now_us, uint32_t key_mask = 0) {
    last_activity_us_ = now_us;
    last_key_mask_ = key_mask;
    slept_ = false;
  }

  void markConfigDirty() { dirty_nvs_ = true; }
  void markConfigClean() { dirty_nvs_ = false; }

  // Returns true on the call that enters deep sleep.
  bool update(uint64_t now_us,
              float breath_norm,
              uint32_t key_mask,
              const CalibConfig& cfg,
              SleepHooks& hooks) {
    if (slept_) return false;

    const bool breath_active = (breath_norm >= cfg.breath_on_thresh);
    const bool key_changed = (key_mask != last_key_mask_);
    if (breath_active || key_changed) {
      last_activity_us_ = now_us;
      last_key_mask_ = key_mask;
      return false;
    }

    if (cfg.idle_sleep_sec == 0) return false;
    const uint64_t timeout_us = static_cast<uint64_t>(cfg.idle_sleep_sec) * 1000000ULL;
    if ((now_us - last_activity_us_) >= timeout_us) {
      slept_ = true;
      hooks.gateIrMosfetLow();
      if (dirty_nvs_) {
        hooks.flushNvs();
        dirty_nvs_ = false;
      }
      hooks.enterDeepSleep();
      return true;
    }
    return false;
  }

  bool hasSlept() const { return slept_; }
  uint64_t lastActivityUs() const { return last_activity_us_; }

 private:
  uint64_t last_activity_us_ = 0;
  uint32_t last_key_mask_ = 0;
  bool dirty_nvs_ = false;
  bool slept_ = false;
};

}  // namespace eclarinet
