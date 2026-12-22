#include <Arduino.h>
#include "breath_engine.h"
#include "command_protocol.h"
#include "config.h"
#include "debug_tools.h"
#include "fingering_engine.h"
#include "midi_output.h"
#include "power_manager.h"
#include "sensor_bus.h"
#include "serial_command.h"
#include "storage_backend.h"

#ifdef ESP32
#include <esp_sleep.h>
#endif

using namespace eclarinet;

static CalibConfig cfg = makeDefaultConfig();
static SensorBus sensors;
static FingeringEngine fingering;
static BreathEngine breath;
static OutputRouter router;
static DebugTools dbg;
static CommandProcessor cmd_proc;
static InactivitySleepManager sleep_mgr;

class SensorNvsStorage : public StorageBackend {
 public:
  bool load(CalibConfig&) override {
    sensors.loadFromNVS();
    return true;
  }
  bool save(const CalibConfig&) override {
    return sensors.saveToNVS();
  }
};

struct Esp32SleepHooks : public SleepHooks {
  void gateIrMosfetLow() override { digitalWrite(PIN_IR_LED_GATE, LOW); }
  void flushNvs() override { sensors.saveToNVS(); }
  void enterDeepSleep() override {
#ifdef ESP32
    esp_deep_sleep_start();
#endif
  }
};

static SensorNvsStorage nvs_storage;
static Esp32SleepHooks sleep_hooks;
static bool config_dirty = false;

static uint32_t last_tick_us = 0;
static uint64_t monotonic_us = 0;
static bool stream_to_configurator = false;

void handleSerialCommands() {
  // A partial USB command must never stall the 1 kHz sensor loop.
  static SerialCommand receiver;
  auto result = SerialCommand::Result::pending;
  for (int budget = 132; budget && Serial.available(); --budget) {
    const int byte = Serial.read();
    if (byte < 0) return;
    result = receiver.push(static_cast<uint8_t>(byte));
    if (result != SerialCommand::Result::pending) break;
  }
  if (result == SerialCommand::Result::pending) return;
  if (result == SerialCommand::Result::invalid) {
    Serial.println("ERR:INVALID_LINE");
    return;
  }
  String cmd(receiver.text());
  cmd.trim();
  if (cmd.isEmpty()) return;

  uint16_t raw_mv[NUM_CHANNELS];
  for (uint8_t i = 0; i < NUM_CHANNELS; ++i) raw_mv[i] = sensors.rawMv(i);
  char resp[256];
  if (cmd_proc.process(cmd.c_str(), cfg, raw_mv, &nvs_storage, config_dirty, resp, sizeof(resp))) {
    if (config_dirty) sleep_mgr.markConfigDirty();
    else sleep_mgr.markConfigClean();
    Serial.println(resp);
    return;
  }

  if (cmd == "HELP") {
    dbg.printHelp();
  } else if (cmd == "STATS") {
    dbg.printTimingStats();
  } else if (cmd == "DUMP") {
    dbg.dumpChannels(sensors, cfg, fingering.stableMask());
  } else if (cmd == "NOISE") {
    dbg.startNoiseCapture();
  } else if (cmd == "TEST_IR") {
    dbg.testOpticalAmbient(sensors);
  } else if (cmd == "SELF_TEST") {
    dbg.runSelfTest(sensors, cfg);
  } else if (cmd.startsWith("LOG_MIDI:")) {
    dbg.log_midi = (cmd.substring(9).toInt() != 0);
    Serial.printf("OK:LOG_MIDI=%d\n", dbg.log_midi ? 1 : 0);
  } else if (cmd.startsWith("PHASE1:")) {
    config_dirty = true;
    sleep_mgr.markConfigDirty();
    cfg.phase1_only = (cmd.substring(7).toInt() != 0);
    Serial.printf("OK:PHASE1=%d\n", cfg.phase1_only ? 1 : 0);
  } else if (cmd.startsWith("SIM:")) {
    int note;
    float pressure;
    char extra;
    if (std::sscanf(cmd.c_str(), "SIM:%d,%f %c", &note, &pressure, &extra) != 2 ||
        note < 0 || note > 127 || !std::isfinite(pressure) || pressure < 0 || pressure > 1) {
      Serial.println("ERR:BAD_SIM");
    } else {
      dbg.sim_note = static_cast<uint8_t>(note);
      dbg.sim_breath = pressure;
      dbg.sim_enabled = true;
      Serial.printf("OK:SIM note=%u breath=%.2f\n", dbg.sim_note, dbg.sim_breath);
    }
  } else if (cmd == "SIM_OFF") {
    dbg.sim_enabled = false;
    Serial.println("OK:SIM_OFF");
  } else if (cmd.startsWith("CAL_OPEN:") || cmd.startsWith("CAL_CLOSED:")) {
    char* end;
    const char* arg = cmd.c_str() + cmd.indexOf(':') + 1;
    const long ch = std::strtol(arg, &end, 10);
    if (end == arg || *end || ch < 0 || ch >= NUM_CHANNELS) {
      Serial.println("ERR:BAD_CHANNEL");
      return;
    }
    sensors.captureEndpoint(ch, cmd.startsWith("CAL_CLOSED:"));
    config_dirty = true;
    sleep_mgr.markConfigDirty();
  } else if (cmd.startsWith("SET_GAMMA:")) {
    char* end;
    const char* arg = cmd.c_str() + 10;
    const float gamma = std::strtof(arg, &end);
    if (end == arg || *end || !std::isfinite(gamma)) {
      Serial.println("ERR:BAD_GAMMA");
      return;
    }
    cfg.breath_gamma = std::clamp(gamma, 0.3f, 4.0f);
    config_dirty = true;
    sleep_mgr.markConfigDirty();
  } else if (cmd.startsWith("SET_MODE:")) {
    if (cmd != "SET_MODE:0" && cmd != "SET_MODE:1") {
      Serial.println("ERR:BAD_MODE");
      return;
    }
    const auto mode = cmd == "SET_MODE:1" ? OutputMode::COBS_TELEMETRY : OutputMode::STANDARD_MIDI;
    if (mode != cfg.output_mode) {
      // Release a held note on the old transport before switching.
      PitchResult pitch{};
      pitch.pitch_bend = 8192;
      const auto release = breath.update(0, 0, false, cfg, millis());
      router.dispatch(release, pitch, sensors.normalized(), cfg, micros(), stream_to_configurator, false);
      cfg.output_mode = mode;
      config_dirty = true;
      sleep_mgr.markConfigDirty();
    }
    Serial.printf("OK:MODE=%u\n", static_cast<unsigned>(mode));
  } else if (cmd == "STREAM:1") {
    stream_to_configurator = true;
  } else if (cmd == "STREAM:0") {
    stream_to_configurator = false;
  } else if (cmd == "ZERO_BREATH") {
    const float zero = sensors.readAutoZeroBreathMv();
    Serial.printf("OK:ZERO_BREATH=%.1fmV\n", zero);
  } else {
    Serial.println("ERR:UNKNOWN_CMD (type HELP)");
  }
}

void setup() {
  Serial.begin(115200);
  sensors.begin(cfg);
  sensors.readAutoZeroBreathMv(64);
  router.begin();
  last_tick_us = micros();
  sleep_mgr.reset(0, 0);
}

void loop() {
  router.poll();
  handleSerialCommands();

  const uint32_t now_us = micros();
  const uint32_t dt_us = now_us - last_tick_us;
  if (dt_us < 1000) return;  // 1000 Hz deterministic loop
  last_tick_us = now_us;
  monotonic_us += dt_us;

  dbg.beginFrame();
  const uint32_t now_ms = millis();

  // Stages 1 & 2: Acquire & normalize all 26 channels
  sensors.update();

  // Stages 3 & 4: Boehm fingering lookup, debounce & shading/bite pitch bend
  PitchResult pitch = fingering.update(sensors.normalized(), cfg, now_ms);
  float breath_val  = sensors.value(CH_BREATH);

  // Optional synthetic override for MIDI/DAW testing without sensors wired
  static bool was_simulating = false;
  float simulated[NUM_CHANNELS];
  const float* channels = sensors.normalized();
  if (dbg.sim_enabled) {
    pitch.midi_note = dbg.sim_note;
    breath_val = dbg.sim_breath;
    std::memcpy(simulated, channels, sizeof(simulated));
    simulated[CH_BREATH] = breath_val;
    channels = simulated;
  }
  // BreathEngine checks whether the target differs from the active note.
  pitch.note_changed |= dbg.sim_enabled || was_simulating;
  was_simulating = dbg.sim_enabled;

  // Stage 5: Breath hysteresis, gamma shaping & rate-limited CC2
  const BreathEvent b_ev = breath.update(
      breath_val, pitch.midi_note, pitch.note_changed, cfg, now_ms);

  // Stage 6: Route to USB/BLE MIDI or UART1 2 Mbps COBS stream
  router.dispatch(b_ev, pitch, channels, cfg, now_us, stream_to_configurator, breath.isActive());
  dbg.logMidiEvents(b_ev, pitch, fingering.stableMask());

  // Optional 50 Hz bar-graph feed for the Chrome/Edge WebSerial configurator
  static uint8_t ui_div = 0;
  if (stream_to_configurator && cfg.output_mode == OutputMode::STANDARD_MIDI && (++ui_div >= 20)) {
    ui_div = 0;
    router.emitCobsTelemetry(channels, pitch, now_us, true, breath.isActive(), false);
  }

  // Stage 7: Inactivity auto-sleep check
  sleep_mgr.update(monotonic_us, breath_val, fingering.stableMask(), cfg, sleep_hooks);

  dbg.endFrame(sensors);
}
