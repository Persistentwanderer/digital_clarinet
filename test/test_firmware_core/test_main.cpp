#include <cstring>
#include <unity.h>
#include "breath_engine.h"
#include "command_protocol.h"
#include "config.h"
#include "fingering_engine.h"
#include "power_manager.h"
#include "storage_backend.h"
#include "serial_command.h"
#include "telemetry_cobs.h"

using namespace eclarinet;

struct MockSleepHooks : public SleepHooks {
  int ir_low_calls = 0;
  int flush_calls = 0;
  int sleep_calls = 0;

  void gateIrMosfetLow() override { ++ir_low_calls; }
  void flushNvs() override { ++flush_calls; }
  void enterDeepSleep() override { ++sleep_calls; }
};

void test_serial_command_framing() {
  SerialCommand parser;
  using Result = SerialCommand::Result;
  uint8_t raw[32] = "SET_DEBOUNCE 13";
  const auto n = std::strlen(reinterpret_cast<char*>(raw));
  writeLE16(raw + n, crc16Ccitt(raw, n));
  for (int corrupt = 0; corrupt <= 1; ++corrupt) {
    raw[n] ^= corrupt;
    uint8_t frame[40];
    const auto len = cobsEncode(raw, n + 2, frame);
    TEST_ASSERT_TRUE(parser.push(0) == Result::pending);
    for (size_t i = 0; i < len; ++i) TEST_ASSERT_TRUE(parser.push(frame[i]) == Result::pending);
    TEST_ASSERT_TRUE(parser.push(0) == (corrupt ? Result::invalid : Result::ready));
    if (!corrupt) TEST_ASSERT_EQUAL_STRING("SET_DEBOUNCE 13", parser.text());
  }
  for (int i = 0; i < 200; ++i) parser.push('x');
  TEST_ASSERT_TRUE(parser.push('\n') == Result::invalid);
  for (char c : "DUMP_CONFIG") if (c) parser.push(c);
  TEST_ASSERT_TRUE(parser.push('\n') == Result::ready);
  TEST_ASSERT_EQUAL_STRING("DUMP_CONFIG", parser.text());
}

void test_command_protocol_parsing_and_clamping() {
  CalibConfig cfg = makeDefaultConfig();
  InMemoryStorageBackend storage;
  CommandProcessor proc;
  uint16_t raw_mv[NUM_CHANNELS]{};
  for (uint8_t i = 0; i < NUM_CHANNELS; ++i) raw_mv[i] = static_cast<uint16_t>(500 + i * 20);
  bool dirty = false;
  char resp[256];

  for (const char* command : {"SET_DEBOUNCE 12ms", "SET_HYST 2 nan 0.7",
                              "SET_HYST 2 0.1 inf", "SET_BREATH_CURVE 0 1 2junk"}) {
    TEST_ASSERT_TRUE(proc.process(command, cfg, raw_mv, &storage, dirty, resp, sizeof(resp)));
    TEST_ASSERT_EQUAL_INT(0, std::strncmp(resp, "ERR:", 4));
    TEST_ASSERT_FALSE(dirty);
  }

  // SET_DEBOUNCE clamping
  TEST_ASSERT_TRUE(proc.process("SET_DEBOUNCE 12", cfg, raw_mv, &storage, dirty, resp, sizeof(resp)));
  TEST_ASSERT_EQUAL_UINT16(12, cfg.debounce_ms);
  TEST_ASSERT_TRUE(dirty);

  TEST_ASSERT_TRUE(proc.process("SET_DEBOUNCE 0", cfg, raw_mv, &storage, dirty, resp, sizeof(resp)));
  TEST_ASSERT_EQUAL_UINT16(CommandProcessor::kMinDebounceMs, cfg.debounce_ms);

  TEST_ASSERT_TRUE(proc.process("SET_DEBOUNCE 500", cfg, raw_mv, &storage, dirty, resp, sizeof(resp)));
  TEST_ASSERT_EQUAL_UINT16(CommandProcessor::kMaxDebounceMs, cfg.debounce_ms);

  // SET_HYST clamping and gap enforcement
  TEST_ASSERT_TRUE(proc.process("SET_HYST 3 0.70 0.60", cfg, raw_mv, &storage, dirty, resp, sizeof(resp)));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.70f, cfg.hyst_low[3]);
  TEST_ASSERT_TRUE(cfg.hyst_high[3] >= cfg.hyst_low[3] + CommandProcessor::kMinHystGap - 0.001f);

  TEST_ASSERT_TRUE(proc.process("SET_HYST 99 0.2 0.8", cfg, raw_mv, &storage, dirty, resp, sizeof(resp)));
  TEST_ASSERT_EQUAL_STRING("ERR:BAD_HYST", resp);

  // SET_BREATH_CURVE
  TEST_ASSERT_TRUE(proc.process("SET_BREATH_CURVE 0.05 1.4 1.8", cfg, raw_mv, &storage, dirty, resp, sizeof(resp)));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.05f, cfg.breath_deadzone);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.4f, cfg.breath_gain);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.8f, cfg.breath_gamma);

  // CAL_CAPTURE_REST / CAL_CAPTURE_PRESSED
  TEST_ASSERT_TRUE(proc.process("CAL_CAPTURE_REST", cfg, raw_mv, &storage, dirty, resp, sizeof(resp)));
  TEST_ASSERT_EQUAL_UINT16(500, cfg.open_mv[0]);
  raw_mv[0] = 2600;
  raw_mv[25] = 2800;
  TEST_ASSERT_TRUE(proc.process("CAL_CAPTURE_PRESSED", cfg, raw_mv, &storage, dirty, resp, sizeof(resp)));
  TEST_ASSERT_EQUAL_UINT16(2600, cfg.closed_mv[0]);
  TEST_ASSERT_EQUAL_UINT16(2800, cfg.closed_mv[25]);

  // DUMP_CONFIG
  TEST_ASSERT_TRUE(proc.process("DUMP_CONFIG", cfg, raw_mv, &storage, dirty, resp, sizeof(resp)));
  TEST_ASSERT_TRUE(std::strncmp(resp, "CFG ", 4) == 0);

  // SAVE_NVS round-trip via InMemoryStorageBackend
  TEST_ASSERT_TRUE(proc.process("SAVE_NVS", cfg, raw_mv, &storage, dirty, resp, sizeof(resp)));
  TEST_ASSERT_FALSE(dirty);
  TEST_ASSERT_EQUAL_UINT32(1, storage.saveCount());

  CalibConfig loaded = makeDefaultConfig();
  TEST_ASSERT_TRUE(storage.load(loaded));
  TEST_ASSERT_EQUAL_UINT16(cfg.debounce_ms, loaded.debounce_ms);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, cfg.breath_gain, loaded.breath_gain);
  TEST_ASSERT_EQUAL_UINT16(2800, loaded.closed_mv[25]);
}

void test_per_channel_hysteresis_and_debounce() {
  CalibConfig cfg = makeDefaultConfig();
  cfg.debounce_ms = 10;
  cfg.hyst_low[CH_HOLE_L1] = 0.25f;
  cfg.hyst_high[CH_HOLE_L1] = 0.80f;

  FingeringEngine eng;
  float norm[NUM_CHANNELS]{};
  norm[CH_BITE] = 0.5f;

  // 0.70 must NOT trigger L1 when hyst_high is 0.80
  norm[CH_HOLE_L1] = 0.70f;
  eng.update(norm, cfg, 0);
  auto res = eng.update(norm, cfg, 20);
  TEST_ASSERT_EQUAL_UINT8(67, res.midi_note);

  // 0.85 triggers L1 -> F#4 (66) after 10 ms debounce
  norm[CH_HOLE_L1] = 0.85f;
  eng.update(norm, cfg, 25);
  res = eng.update(norm, cfg, 30);
  TEST_ASSERT_EQUAL_UINT8(67, res.midi_note);  // Only 5 ms elapsed
  res = eng.update(norm, cfg, 36);
  TEST_ASSERT_EQUAL_UINT8(66, res.midi_note);  // Committed at >= 10 ms

  // 0.30 must NOT release L1 when hyst_low is 0.25
  norm[CH_HOLE_L1] = 0.30f;
  eng.update(norm, cfg, 40);
  res = eng.update(norm, cfg, 60);
  TEST_ASSERT_EQUAL_UINT8(66, res.midi_note);

  // 0.20 releases L1 -> Open G4 (67) after 10 ms
  norm[CH_HOLE_L1] = 0.20f;
  eng.update(norm, cfg, 65);
  res = eng.update(norm, cfg, 76);
  TEST_ASSERT_EQUAL_UINT8(67, res.midi_note);
}

void test_cobs_telemetry_roundtrip_and_fuzz() {
  // Verify canonical 118-byte Mode B contract & CRC-16/CCITT-FALSE check vector
  TEST_ASSERT_EQUAL_UINT32(118, TelemetryPacket::kRawSize);
  TEST_ASSERT_EQUAL_UINT32(120, TelemetryPacket::kMaxEncodedSize);
  TEST_ASSERT_EQUAL_UINT8(0xB2, TelemetryPacket::kMagic);
  const uint8_t check_vec[] = "123456789";
  TEST_ASSERT_EQUAL_HEX16(0x29B1, crc16Ccitt(check_vec, 9));

  TelemetryPacket pkt{};
  pkt.seq = 0x1234;
  pkt.timestamp_us = 0x00102000;  // Contains multiple 0x00 bytes
  for (uint8_t i = 0; i < NUM_CHANNELS; ++i) {
    pkt.channels[i] = (i % 3 == 0) ? 0.0f : static_cast<float>(i) / 25.0f;
  }
  pkt.midi_note = 72;
  pkt.flags = ModeBFlag::BREATH_ON | ModeBFlag::REGISTER_ACTIVE;
  pkt.pitch_bend = -1234;  // Signed 14-bit offset (-8192..+8191)

  uint8_t frame[TelemetryPacket::kMaxEncodedSize]{};
  const size_t len = encodeTelemetryFrame(pkt, frame);
  TEST_ASSERT_LESS_OR_EQUAL_UINT32(TelemetryPacket::kMaxEncodedSize, len);
  TEST_ASSERT_EQUAL_UINT8(0x00, frame[len - 1]);

  // Verify no interior 0x00 bytes exist
  for (size_t i = 0; i + 1 < len; ++i) {
    TEST_ASSERT_NOT_EQUAL_UINT8(0x00, frame[i]);
  }

  // Worst-case 2 Mbps UART (10 bits/byte = 5 us/byte) = 600 us < 1000 us
  const uint32_t wire_us = static_cast<uint32_t>(TelemetryPacket::kMaxEncodedSize * 5);
  TEST_ASSERT_EQUAL_UINT32(600, wire_us);
  TEST_ASSERT_LESS_THAN_UINT32(1000, wire_us);

  // Clean decode
  TelemetryPacket decoded{};
  TEST_ASSERT_TRUE(decodeTelemetryFrame(frame, len, decoded));
  TEST_ASSERT_EQUAL_UINT16(pkt.seq, decoded.seq);
  TEST_ASSERT_EQUAL_UINT32(pkt.timestamp_us, decoded.timestamp_us);
  TEST_ASSERT_EQUAL_UINT8(pkt.midi_note, decoded.midi_note);
  TEST_ASSERT_EQUAL_UINT8(pkt.flags, decoded.flags);
  TEST_ASSERT_EQUAL_INT16(pkt.pitch_bend, decoded.pitch_bend);
  for (uint8_t i = 0; i < NUM_CHANNELS; ++i) {
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, pkt.channels[i], decoded.channels[i]);
  }

  // Fuzz: truncated packets must fail
  for (size_t t = 0; t < len - 1; ++t) {
    TEST_ASSERT_FALSE(decodeTelemetryFrame(frame, t, decoded));
  }

  // Fuzz: single-bit flips across every encoded byte must fail CRC/COBS
  for (size_t i = 0; i < len - 1; ++i) {
    uint8_t bad[TelemetryPacket::kMaxEncodedSize];
    std::memcpy(bad, frame, len);
    for (unsigned bit = 0; bit < 8; ++bit) {
      bad[i] = frame[i] ^ (1u << bit);
      TEST_ASSERT_FALSE(decodeTelemetryFrame(bad, len, decoded));
    }
  }

  // Fuzz: all-zeros raw payload stress (zero channels, zero seq, zero ts, 0xFF silent note)
  TelemetryPacket zeros{};
  zeros.midi_note = TelemetryPacket::kNoNote;
  zeros.flags = 0;
  zeros.pitch_bend = 0;
  const size_t zlen = encodeTelemetryFrame(zeros, frame);
  TEST_ASSERT_TRUE(decodeTelemetryFrame(frame, zlen, decoded));
  TEST_ASSERT_EQUAL_UINT16(0, decoded.seq);
  TEST_ASSERT_EQUAL_UINT8(TelemetryPacket::kNoNote, decoded.midi_note);
  TEST_ASSERT_EQUAL_UINT8(0, decoded.flags);
}

void test_idle_configuration() {
  auto cfg = makeDefaultConfig();
  CommandProcessor proc;
  bool dirty = false;
  char reply[64];
  InactivitySleepManager manager;
  MockSleepHooks hooks;
  TEST_ASSERT_TRUE(proc.process("SET_IDLE -1", cfg, nullptr, nullptr, dirty, reply, sizeof(reply)));
  TEST_ASSERT_EQUAL_STRING("ERR:BAD_IDLE", reply);
  TEST_ASSERT_FALSE(dirty);
  proc.process("SET_IDLE 0", cfg, nullptr, nullptr, dirty, reply, sizeof(reply));
  TEST_ASSERT_TRUE(dirty);
  TEST_ASSERT_FALSE(manager.update(4000000000ULL, 0, 0, cfg, hooks));
  proc.process("SET_IDLE 3", cfg, nullptr, nullptr, dirty, reply, sizeof(reply));
  manager.reset(4000000000ULL);
  TEST_ASSERT_FALSE(manager.update(4002999999ULL, 0, 0, cfg, hooks));
  TEST_ASSERT_TRUE(manager.update(4003000000ULL, 0, 0, cfg, hooks));
  TEST_ASSERT_EQUAL_INT(0, hooks.flush_calls);
}

void test_inactivity_auto_sleep() {
  CalibConfig cfg = makeDefaultConfig();
  TEST_ASSERT_EQUAL_UINT32(900, cfg.idle_sleep_sec);
  InactivitySleepManager mgr;
  MockSleepHooks hooks;

  mgr.reset(0, 0);
  mgr.markConfigDirty();

  // Advance 14 minutes with no activity -> must NOT sleep
  TEST_ASSERT_FALSE(mgr.update(840ULL * 1000000ULL, 0.0f, 0, cfg, hooks));
  TEST_ASSERT_EQUAL_INT(0, hooks.sleep_calls);

  // Breath activity resets timer
  TEST_ASSERT_FALSE(mgr.update(850ULL * 1000000ULL, 0.25f, 0, cfg, hooks));
  TEST_ASSERT_FALSE(mgr.update(1700ULL * 1000000ULL, 0.0f, 0, cfg, hooks));
  TEST_ASSERT_EQUAL_INT(0, hooks.sleep_calls);

  // Key activity resets timer
  TEST_ASSERT_FALSE(mgr.update(1740ULL * 1000000ULL, 0.0f, 0x04, cfg, hooks));
  TEST_ASSERT_FALSE(mgr.update(2639ULL * 1000000ULL, 0.0f, 0x04, cfg, hooks));
  TEST_ASSERT_EQUAL_INT(0, hooks.sleep_calls);

  // Reaching 900 s after last key activity triggers IR gate LOW, NVS flush, and sleep
  TEST_ASSERT_TRUE(mgr.update(2640ULL * 1000000ULL, 0.0f, 0x04, cfg, hooks));
  TEST_ASSERT_EQUAL_INT(1, hooks.ir_low_calls);
  TEST_ASSERT_EQUAL_INT(1, hooks.flush_calls);
  TEST_ASSERT_EQUAL_INT(1, hooks.sleep_calls);
  TEST_ASSERT_TRUE(mgr.hasSlept());

  // Subsequent calls do not re-trigger sleep
  TEST_ASSERT_FALSE(mgr.update(3000ULL * 1000000ULL, 0.0f, 0x04, cfg, hooks));
  TEST_ASSERT_EQUAL_INT(1, hooks.sleep_calls);
}

void test_breath_curve_deadzone_and_gain() {
  CalibConfig cfg = makeDefaultConfig();
  cfg.breath_deadzone = 0.10f;
  cfg.breath_on_thresh = 0.05f;
  cfg.breath_gain = 1.5f;
  cfg.breath_gamma = 1.0f;

  BreathEngine b;
  auto ev = b.update(0.08f, 67, false, cfg, 0);
  TEST_ASSERT_TRUE(ev.send_note_on);
  TEST_ASSERT_EQUAL_UINT8(0, ev.cc2_value);  // Inside deadzone

  ev = b.update(0.60f, 67, false, cfg, 10);
  TEST_ASSERT_TRUE(ev.send_cc2);
  TEST_ASSERT_GREATER_THAN_UINT8(80, ev.cc2_value);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_serial_command_framing);
  RUN_TEST(test_command_protocol_parsing_and_clamping);
  RUN_TEST(test_per_channel_hysteresis_and_debounce);
  RUN_TEST(test_cobs_telemetry_roundtrip_and_fuzz);
  RUN_TEST(test_idle_configuration);
  RUN_TEST(test_inactivity_auto_sleep);
  RUN_TEST(test_breath_curve_deadzone_and_gain);
  return UNITY_END();
}
