#include <Arduino.h>
#include "breath_engine.h"
#include "config.h"
#include "debug_tools.h"
#include "fingering_engine.h"
#include "midi_output.h"
#include "sensor_bus.h"

using namespace eclarinet;

static CalibConfig cfg = makeDefaultConfig();
static SensorBus sensors;
static FingeringEngine fingering;
static BreathEngine breath;
static OutputRouter router;
static DebugTools dbg;

static uint32_t last_tick_us = 0;
static bool stream_to_configurator = false;

void handleSerialCommands() {
  if (!Serial.available()) return;
  String cmd = Serial.readStringUntil('\n');
  cmd.trim();
  if (cmd.isEmpty()) return;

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
    cfg.phase1_only = (cmd.substring(7).toInt() != 0);
    Serial.printf("OK:PHASE1=%d\n", cfg.phase1_only ? 1 : 0);
  } else if (cmd.startsWith("SIM:")) {
    const int comma = cmd.indexOf(',');
    if (comma > 4) {
      dbg.sim_note   = static_cast<uint8_t>(cmd.substring(4, comma).toInt());
      dbg.sim_breath = cmd.substring(comma + 1).toFloat();
      dbg.sim_enabled = true;
      Serial.printf("OK:SIM note=%u breath=%.2f\n", dbg.sim_note, dbg.sim_breath);
    }
  } else if (cmd == "SIM_OFF") {
    dbg.sim_enabled = false;
    Serial.println("OK:SIM_OFF");
  } else if (cmd.startsWith("CAL_OPEN:")) {
    sensors.captureEndpoint(cmd.substring(9).toInt(), false);
  } else if (cmd.startsWith("CAL_CLOSED:")) {
    sensors.captureEndpoint(cmd.substring(11).toInt(), true);
  } else if (cmd.startsWith("SET_GAMMA:")) {
    cfg.breath_gamma = cmd.substring(10).toFloat();
  } else if (cmd.startsWith("SET_DEBOUNCE:")) {
    cfg.debounce_ms = static_cast<uint16_t>(cmd.substring(13).toInt());
  } else if (cmd.startsWith("SET_MODE:")) {
    cfg.output_mode = static_cast<OutputMode>(cmd.substring(9).toInt());
  } else if (cmd == "STREAM:1") {
    stream_to_configurator = true;
  } else if (cmd == "STREAM:0") {
    stream_to_configurator = false;
  } else if (cmd == "ZERO_BREATH") {
    const float zero = sensors.readAutoZeroBreathMv();
    Serial.printf("OK:ZERO_BREATH=%.1fmV\n", zero);
  } else if (cmd == "SAVE_NVS") {
    sensors.saveToNVS();
    Serial.println("OK:SAVED");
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
}

void loop() {
  router.poll();
  handleSerialCommands();

  const uint32_t now_us = micros();
  if ((now_us - last_tick_us) < 1000) return;  // 1000 Hz deterministic loop
  last_tick_us = now_us;

  dbg.beginFrame();
  const uint32_t now_ms = millis();

  // Stages 1 & 2: Acquire & normalize all 26 channels
  sensors.update();

  // Stages 3 & 4: Boehm fingering lookup, debounce & shading/bite pitch bend
  PitchResult pitch = fingering.update(sensors.normalized(), cfg, now_ms);
  float breath_val  = sensors.value(CH_BREATH);

  // Optional synthetic override for MIDI/DAW testing without sensors wired
  static uint8_t last_sim_note = 60;
  if (dbg.sim_enabled) {
    pitch.note_changed = (dbg.sim_note != last_sim_note);
    pitch.midi_note    = dbg.sim_note;
    last_sim_note      = dbg.sim_note;
    breath_val         = dbg.sim_breath;
  }

  // Stage 5: Breath hysteresis, gamma shaping & rate-limited CC2
  const BreathEvent b_ev = breath.update(
      breath_val, pitch.midi_note, pitch.note_changed, cfg, now_ms);

  // Stage 6: Route to USB/BLE MIDI or Faust/Max COBS stream
  router.dispatch(b_ev, pitch, sensors.normalized(), cfg);
  dbg.logMidiEvents(b_ev, pitch, fingering.stableMask());

  // Optional 50 Hz bar-graph feed for the Chrome/Edge WebSerial configurator
  static uint8_t ui_div = 0;
  if (stream_to_configurator && (++ui_div >= 20)) {
    ui_div = 0;
    router.emitCobsTelemetry(sensors.normalized(), pitch);
  }

  dbg.endFrame(sensors);
}
