#pragma once
#include <Arduino.h>
#include <algorithm>
#include <cstdint>
#include "breath_engine.h"
#include "config.h"
#include "fingering_engine.h"
#include "sensor_bus.h"

namespace eclarinet {

inline const char* channelName(uint8_t ch) {
  static constexpr const char* kNames[NUM_CHANNELS] = {
      "BREATH",   "BITE",     "H_THUMB",  "H_L1",     "H_L2",     "H_L3",
      "H_R1",     "H_R2",     "H_R3",     "TRILL_1",  "TRILL_2",  "TRILL_3",
      "TRILL_4",  "REGISTER", "THROAT_A", "THROAT_G#", "SLIVER_L", "SLIVER_R",
      "LP_E_B",   "LP_FS_CS", "LP_F_C",   "LP_GS_DS", "RP_E_B",   "RP_FS_CS",
      "RP_F_C",   "RP_GS_DS"};
  return (ch < NUM_CHANNELS) ? kNames[ch] : "UNKNOWN";
}

inline void formatMidiNote(uint8_t midi, char out[6]) {
  static constexpr const char* kPitch[12] = {
      "C", "C#", "D", "Eb", "E", "F", "F#", "G", "G#", "A", "Bb", "B"};
  const int octave = static_cast<int>(midi / 12) - 1;
  snprintf(out, 6, "%s%d", kPitch[midi % 12], octave);
}

class DebugTools {
 public:
  bool log_midi      = false;
  bool sim_enabled   = false;
  uint8_t sim_note   = 60;
  float sim_breath   = 0.0f;

  // Call at the start and end of each 1 kHz frame
  void beginFrame() { frame_start_us_ = micros(); }

  void endFrame(const SensorBus& sensors) {
    const uint32_t elapsed = micros() - frame_start_us_;
    if (elapsed < min_us_) min_us_ = elapsed;
    if (elapsed > max_us_) max_us_ = elapsed;
    sum_us_ += elapsed;
    ++frame_count_;
    if (elapsed > 1000) ++overruns_;

    // Track per-channel peak-to-peak millivolt noise if window is active
    if (noise_active_) {
      for (uint8_t i = 0; i < NUM_CHANNELS; ++i) {
        const uint16_t mv = sensors.rawMv(i);
        if (mv < noise_min_[i]) noise_min_[i] = mv;
        if (mv > noise_max_[i]) noise_max_[i] = mv;
      }
      if (++noise_frames_ >= 1000) {
        noise_active_ = false;
        printNoiseReport();
      }
    }
  }

  void logMidiEvents(const BreathEvent& ev, const PitchResult& pitch, uint32_t mask) {
    if (!log_midi) return;
    char note_str[6];
    if (ev.send_note_on) {
      formatMidiNote(ev.note, note_str);
      Serial.printf("[MIDI] NOTE_ON  %-4s (%u) vel=%u mask=0x%06lX bend=%u\n",
                    note_str, ev.note, ev.velocity,
                    static_cast<unsigned long>(mask), pitch.pitch_bend);
    }
    if (ev.send_note_off) {
      formatMidiNote(ev.prev_note, note_str);
      Serial.printf("[MIDI] NOTE_OFF %-4s (%u)\n", note_str, ev.prev_note);
    }
    if (ev.send_cc2) {
      Serial.printf("[MIDI] CC2=%u  CC74=%u  BEND=%u\n",
                    ev.cc2_value, pitch.timbre_cc74, pitch.pitch_bend);
    }
  }

  void printTimingStats() {
    const uint32_t avg = frame_count_ ? static_cast<uint32_t>(sum_us_ / frame_count_) : 0;
    Serial.printf("[LOOP] frames=%lu  min=%luus  avg=%luus  max=%luus  overruns(>1ms)=%lu\n",
                  static_cast<unsigned long>(frame_count_),
                  static_cast<unsigned long>(min_us_),
                  static_cast<unsigned long>(avg),
                  static_cast<unsigned long>(max_us_),
                  static_cast<unsigned long>(overruns_));
    resetTiming();
  }

  void dumpChannels(const SensorBus& sensors, const CalibConfig& cfg, uint32_t mask) {
    Serial.printf("[DUMP] mask=0x%06lX  phase1=%d  gamma=%.2f  debounce=%ums\n",
                  static_cast<unsigned long>(mask), cfg.phase1_only ? 1 : 0,
                  cfg.breath_gamma, cfg.debounce_ms);
    for (uint8_t i = 0; i < NUM_CHANNELS; ++i) {
      Serial.printf("  [%02u] %-9s raw=%4umV  norm=%.3f  cal=[%u..%u]\n",
                    i, channelName(i), sensors.rawMv(i), sensors.value(i),
                    cfg.open_mv[i], cfg.closed_mv[i]);
    }
  }

  void testOpticalAmbient(SensorBus& sensors) {
    Serial.println("[IR] Hole Ambient Light Rejection Test:");
    for (uint8_t h = 0; h < NUM_OPTICAL_HOLES; ++h) {
      int off_mv = 0, on_mv = 0;
      sensors.readOpticalPair(h, off_mv, on_mv);
      Serial.printf("  %-8s OFF=%4dmV  ON=%4dmV  DIFF=%4dmV\n",
                    channelName(CH_HOLE_THUMB + h), off_mv, on_mv, off_mv - on_mv);
    }
  }

  void runSelfTest(const SensorBus& sensors, const CalibConfig& cfg) {
    Serial.println("[SELF_TEST] Scanning 26 channels for wiring/calibration faults...");
    uint8_t faults = 0;
    const uint8_t limit = cfg.phase1_only ? 2 : NUM_CHANNELS;
    for (uint8_t i = 0; i < limit; ++i) {
      const uint16_t mv = sensors.rawMv(i);
      const bool is_optical = (i >= CH_HOLE_THUMB && i <= CH_HOLE_R3);
      if (!is_optical && (mv < 30 || mv > 3250)) {
        Serial.printf("  FAULT [%02u] %-9s raw=%umV (shorted/disconnected?)\n",
                      i, channelName(i), mv);
        ++faults;
      }
      if (std::abs(static_cast<int>(cfg.closed_mv[i]) - static_cast<int>(cfg.open_mv[i])) < 10) {
        Serial.printf("  WARN  [%02u] %-9s uncalibrated span [%u..%u]\n",
                      i, channelName(i), cfg.open_mv[i], cfg.closed_mv[i]);
        ++faults;
      }
    }
    if (faults == 0) Serial.println("  ALL CHECKS PASSED");
  }

  void startNoiseCapture() {
    for (uint8_t i = 0; i < NUM_CHANNELS; ++i) {
      noise_min_[i] = 65535;
      noise_max_[i] = 0;
    }
    noise_frames_ = 0;
    noise_active_ = true;
    Serial.println("[NOISE] Capturing 1000 frames (~1s)... hold hands still.");
  }

  void printHelp() {
    Serial.println(
        "Commands:\n"
        "  HELP                  Show commands\n"
        "  STATS                 Print loop timing (min/avg/max us & overruns)\n"
        "  DUMP                  Print all 26 raw mV, normalized values, & endpoints\n"
        "  NOISE                 Capture 1-second peak-to-peak mV jitter per channel\n"
        "  TEST_IR               Measure QRE1113 OFF / ON / DIFF millivolts\n"
        "  SELF_TEST             Check for shorted, open, or uncalibrated channels\n"
        "  LOG_MIDI:1 / :0       Toggle live serial MIDI event trace\n"
        "  PHASE1:1 / :0         Toggle Phase 1 bench mode (breath + bite only)\n"
        "  SIM:note,breath       Inject test note & breath (e.g. SIM:69,0.60)\n"
        "  SIM_OFF               Return to live hardware sensors\n"
        "  CAL_OPEN:ch           Capture open endpoint for channel 0..25\n"
        "  CAL_CLOSED:ch         Capture closed endpoint for channel 0..25\n"
        "  SET_GAMMA:val         Set breath exponent (e.g. SET_GAMMA:1.6)\n"
        "  SET_DEBOUNCE:ms       Set Gordophone window ms (e.g. SET_DEBOUNCE:18)\n"
        "  SET_IDLE <seconds>    0 disables auto-sleep, maximum 86400\n"
        "  SET_MODE:0 / :1       0=Standard MIDI, 1=COBS Faust telemetry\n"
        "  ZERO_BREATH           Re-zero ambient pressure (64 samples)\n"
        "  SAVE_NVS              Persist calibration to flash");
  }

 private:
  void printNoiseReport() {
    Serial.println("[NOISE] 1000-frame peak-to-peak jitter:");
    for (uint8_t i = 0; i < NUM_CHANNELS; ++i) {
      const uint16_t pp = (noise_max_[i] >= noise_min_[i]) ? (noise_max_[i] - noise_min_[i]) : 0;
      Serial.printf("  [%02u] %-9s min=%4umV  max=%4umV  p2p=%3umV%s\n",
                    i, channelName(i), noise_min_[i], noise_max_[i], pp,
                    (pp > 25) ? "  <-- HIGH NOISE" : "");
    }
  }

  void resetTiming() {
    min_us_ = 0xFFFFFFFF;
    max_us_ = 0;
    sum_us_ = 0;
    frame_count_ = 0;
    overruns_ = 0;
  }

  uint32_t frame_start_us_ = 0;
  uint32_t min_us_ = 0xFFFFFFFF;
  uint32_t max_us_ = 0;
  uint64_t sum_us_ = 0;
  uint32_t frame_count_ = 0;
  uint32_t overruns_ = 0;

  bool noise_active_ = false;
  uint16_t noise_frames_ = 0;
  uint16_t noise_min_[NUM_CHANNELS]{};
  uint16_t noise_max_[NUM_CHANNELS]{};
};

}  // namespace eclarinet
