#include <initializer_list>
#include <unity.h>
#include "config.h"
#include "fingering_engine.h"

using namespace eclarinet;

static void setKeys(float norm[NUM_CHANNELS], std::initializer_list<ChannelId> keys, float val = 1.0f) {
  for (uint8_t i = 0; i < NUM_CHANNELS; ++i) norm[i] = 0.0f;
  norm[CH_BITE] = 0.50f;
  for (ChannelId k : keys) norm[k] = val;
}

static uint32_t makeMask(std::initializer_list<ChannelId> keys) {
  uint32_t m = 0;
  for (ChannelId k : keys) m |= keyBit(k);
  return m;
}

void test_break_crossing_debounce() {
  CalibConfig cfg = makeDefaultConfig();
  cfg.debounce_ms = 20;
  FingeringEngine eng;
  float norm[NUM_CHANNELS]{};

  // Start on Throat A4 (69)
  setKeys(norm, {CH_THROAT_A});
  eng.update(norm, cfg, 0);
  auto res = eng.update(norm, cfg, 25);
  TEST_ASSERT_EQUAL_UINT8(69, res.midi_note);

  // Mid-transition glitch across the break (Thumb + Register land 5 ms before fingers)
  setKeys(norm, {CH_HOLE_THUMB, CH_REGISTER});
  res = eng.update(norm, cfg, 30);
  TEST_ASSERT_EQUAL_UINT8(69, res.midi_note);  // Must NOT glitch yet

  // All Clarion B4 (71) fingers land at t = 35 ms
  setKeys(norm, {CH_HOLE_THUMB, CH_HOLE_L1, CH_HOLE_L2, CH_HOLE_L3,
                 CH_HOLE_R1, CH_HOLE_R2, CH_HOLE_R3, CH_REGISTER, CH_LP_E_B});
  res = eng.update(norm, cfg, 35);
  TEST_ASSERT_EQUAL_UINT8(69, res.midi_note);  // Still settling

  // After 20 ms stable window (t = 56 ms), B4 commits cleanly
  res = eng.update(norm, cfg, 56);
  TEST_ASSERT_EQUAL_UINT8(71, res.midi_note);
  TEST_ASSERT_TRUE(res.note_changed);
}

void test_half_hole_shading_bends_down() {
  CalibConfig cfg = makeDefaultConfig();
  FingeringEngine eng;
  float norm[NUM_CHANNELS]{};

  // Open G4 (67) with L1 half-shaded (0.50)
  setKeys(norm, {});
  norm[CH_HOLE_L1] = 0.50f;
  auto res = eng.update(norm, cfg, 30);
  TEST_ASSERT_EQUAL_UINT8(67, res.midi_note);
  TEST_ASSERT_LESS_THAN_UINT16(8192, res.pitch_bend);
}

void test_pinky_duplication_chalumeau_and_clarion() {
  auto all = [](ChannelId pinky, bool reg) {
    uint32_t m = makeMask({CH_HOLE_THUMB, CH_HOLE_L1, CH_HOLE_L2, CH_HOLE_L3,
                           CH_HOLE_R1, CH_HOLE_R2, CH_HOLE_R3, pinky});
    return reg ? (m | keyBit(CH_REGISTER)) : m;
  };

  // Chalumeau E3, F3, F#3 with both LH and RH pinkies
  TEST_ASSERT_EQUAL_UINT8(52, FingeringEngine::lookupBoehmNote(all(CH_LP_E_B, false)));
  TEST_ASSERT_EQUAL_UINT8(52, FingeringEngine::lookupBoehmNote(all(CH_RP_E_B, false)));
  TEST_ASSERT_EQUAL_UINT8(53, FingeringEngine::lookupBoehmNote(all(CH_LP_F_C, false)));
  TEST_ASSERT_EQUAL_UINT8(53, FingeringEngine::lookupBoehmNote(all(CH_RP_F_C, false)));
  TEST_ASSERT_EQUAL_UINT8(54, FingeringEngine::lookupBoehmNote(all(CH_LP_FS_CS, false)));
  TEST_ASSERT_EQUAL_UINT8(54, FingeringEngine::lookupBoehmNote(all(CH_RP_FS_CS, false)));

  // Clarion B4, C5, C#5 with both LH and RH pinkies
  TEST_ASSERT_EQUAL_UINT8(71, FingeringEngine::lookupBoehmNote(all(CH_LP_E_B, true)));
  TEST_ASSERT_EQUAL_UINT8(71, FingeringEngine::lookupBoehmNote(all(CH_RP_E_B, true)));
  TEST_ASSERT_EQUAL_UINT8(72, FingeringEngine::lookupBoehmNote(all(CH_LP_F_C, true)));
  TEST_ASSERT_EQUAL_UINT8(72, FingeringEngine::lookupBoehmNote(all(CH_RP_F_C, true)));
  TEST_ASSERT_EQUAL_UINT8(73, FingeringEngine::lookupBoehmNote(all(CH_LP_FS_CS, true)));
  TEST_ASSERT_EQUAL_UINT8(73, FingeringEngine::lookupBoehmNote(all(CH_RP_FS_CS, true)));
}

void test_altissimo_cs6_to_g6_and_alternates() {
  // C#6 (85): standard & dark alt
  TEST_ASSERT_EQUAL_UINT8(85, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_HOLE_L2, CH_HOLE_L3, CH_HOLE_R1, CH_HOLE_R2})));
  TEST_ASSERT_EQUAL_UINT8(85, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_HOLE_L2, CH_HOLE_L3, CH_HOLE_R1, CH_HOLE_R2, CH_HOLE_R3})));

  // D6 (86): standard with and without optional RH pinky G# resonance vent
  TEST_ASSERT_EQUAL_UINT8(86, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_HOLE_L2, CH_HOLE_L3, CH_HOLE_R1})));
  TEST_ASSERT_EQUAL_UINT8(86, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_HOLE_L2, CH_HOLE_L3, CH_HOLE_R1, CH_RP_GS_DS})));

  // Eb6 / D#6 (87): RH sliver, middle finger, ring finger
  TEST_ASSERT_EQUAL_UINT8(87, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_HOLE_L2, CH_HOLE_L3, CH_HOLE_R1, CH_SLIVER_R, CH_RP_GS_DS})));
  TEST_ASSERT_EQUAL_UINT8(87, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_HOLE_L2, CH_HOLE_L3, CH_HOLE_R2, CH_RP_GS_DS})));
  TEST_ASSERT_EQUAL_UINT8(87, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_HOLE_L2, CH_HOLE_L3, CH_HOLE_R3})));

  // E6 (88): standard with optional RH pinky G#
  TEST_ASSERT_EQUAL_UINT8(88, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_HOLE_L2, CH_HOLE_L3, CH_RP_GS_DS})));

  // F6 (89): LH pinky C# standard & bottom side-key 4 alternate
  TEST_ASSERT_EQUAL_UINT8(89, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_HOLE_L2, CH_HOLE_L3, CH_LP_GS_DS, CH_RP_GS_DS})));
  TEST_ASSERT_EQUAL_UINT8(89, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_HOLE_L2, CH_HOLE_L3, CH_TRILL_4})));

  // F#6 (90): standard & long resonant alternate
  TEST_ASSERT_EQUAL_UINT8(90, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_HOLE_L2, CH_RP_GS_DS})));
  TEST_ASSERT_EQUAL_UINT8(90, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_HOLE_L1, CH_HOLE_L2,
                CH_HOLE_R1, CH_HOLE_R2, CH_HOLE_R3, CH_RP_GS_DS})));

  // G6 (91): standard, slur, side-key, sliver, short alt
  TEST_ASSERT_EQUAL_UINT8(91, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_HOLE_L2, CH_HOLE_R1, CH_HOLE_R2, CH_RP_GS_DS})));
  TEST_ASSERT_EQUAL_UINT8(91, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_HOLE_L1, CH_HOLE_R1, CH_HOLE_R2, CH_RP_GS_DS})));
  TEST_ASSERT_EQUAL_UINT8(91, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_HOLE_L2, CH_TRILL_4})));
  TEST_ASSERT_EQUAL_UINT8(91, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_HOLE_L2, CH_SLIVER_L})));
  TEST_ASSERT_EQUAL_UINT8(91, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_HOLE_L2, CH_HOLE_R1})));
}

void test_forked_and_sliver_alternates() {
  // Eb4 (63): side key 4, LH sliver, forked 1-and-1, forked 1-and-2
  TEST_ASSERT_EQUAL_UINT8(63, FingeringEngine::lookupBoehmNote(
      makeMask({CH_HOLE_THUMB, CH_HOLE_L1, CH_HOLE_L2, CH_TRILL_4})));
  TEST_ASSERT_EQUAL_UINT8(63, FingeringEngine::lookupBoehmNote(
      makeMask({CH_HOLE_THUMB, CH_HOLE_L1, CH_HOLE_L2, CH_SLIVER_L})));
  TEST_ASSERT_EQUAL_UINT8(63, FingeringEngine::lookupBoehmNote(
      makeMask({CH_HOLE_THUMB, CH_HOLE_L1, CH_HOLE_R1})));
  TEST_ASSERT_EQUAL_UINT8(63, FingeringEngine::lookupBoehmNote(
      makeMask({CH_HOLE_THUMB, CH_HOLE_L1, CH_HOLE_R2})));

  // Bb5 (82): same four alternates + register key
  TEST_ASSERT_EQUAL_UINT8(82, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_HOLE_L1, CH_HOLE_L2, CH_TRILL_4})));
  TEST_ASSERT_EQUAL_UINT8(82, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_HOLE_L1, CH_HOLE_L2, CH_SLIVER_L})));
  TEST_ASSERT_EQUAL_UINT8(82, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_HOLE_L1, CH_HOLE_R1})));
  TEST_ASSERT_EQUAL_UINT8(82, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_HOLE_L1, CH_HOLE_R2})));

  // B3 (59) & F#5 (78): RH sliver & ring-finger alternates vs Bb3 (58) / F5 (77)
  TEST_ASSERT_EQUAL_UINT8(58, FingeringEngine::lookupBoehmNote(
      makeMask({CH_HOLE_THUMB, CH_HOLE_L1, CH_HOLE_L2, CH_HOLE_L3, CH_HOLE_R1})));
  TEST_ASSERT_EQUAL_UINT8(59, FingeringEngine::lookupBoehmNote(
      makeMask({CH_HOLE_THUMB, CH_HOLE_L1, CH_HOLE_L2, CH_HOLE_L3, CH_HOLE_R1, CH_SLIVER_R})));
  TEST_ASSERT_EQUAL_UINT8(59, FingeringEngine::lookupBoehmNote(
      makeMask({CH_HOLE_THUMB, CH_HOLE_L1, CH_HOLE_L2, CH_HOLE_L3, CH_HOLE_R3})));
  TEST_ASSERT_EQUAL_UINT8(77, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_HOLE_L1, CH_HOLE_L2, CH_HOLE_L3, CH_HOLE_R1})));
  TEST_ASSERT_EQUAL_UINT8(78, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_HOLE_L1, CH_HOLE_L2, CH_HOLE_L3, CH_HOLE_R1, CH_SLIVER_R})));

  // Resonant Side Bb4 (70): Throat A + Top side trill key
  TEST_ASSERT_EQUAL_UINT8(70, FingeringEngine::lookupBoehmNote(
      makeMask({CH_THROAT_A, CH_TRILL_1})));
}

void test_side_key_trills() {
  // Chalumeau side trills
  TEST_ASSERT_EQUAL_UINT8(62, FingeringEngine::lookupBoehmNote(
      makeMask({CH_HOLE_THUMB, CH_HOLE_L1, CH_HOLE_L2, CH_HOLE_L3, CH_TRILL_4})));          // C4-D4
  TEST_ASSERT_EQUAL_UINT8(63, FingeringEngine::lookupBoehmNote(
      makeMask({CH_HOLE_THUMB, CH_HOLE_L1, CH_HOLE_L2, CH_HOLE_L3, CH_LP_GS_DS, CH_TRILL_4}))); // C#4-D#4
  TEST_ASSERT_EQUAL_UINT8(64, FingeringEngine::lookupBoehmNote(
      makeMask({CH_HOLE_THUMB, CH_HOLE_L1, CH_HOLE_L2, CH_TRILL_3, CH_TRILL_4})));          // D4-E4
  TEST_ASSERT_EQUAL_UINT8(65, FingeringEngine::lookupBoehmNote(
      makeMask({CH_HOLE_THUMB, CH_HOLE_L1, CH_TRILL_4})));                                  // E4-F4
  TEST_ASSERT_EQUAL_UINT8(66, FingeringEngine::lookupBoehmNote(
      makeMask({CH_HOLE_THUMB, CH_HOLE_L1, CH_TRILL_3, CH_TRILL_4})));                      // Side F#4
  TEST_ASSERT_EQUAL_UINT8(67, FingeringEngine::lookupBoehmNote(
      makeMask({CH_HOLE_THUMB, CH_TRILL_3, CH_TRILL_4})));                                  // F4-G4

  // Throat side trills
  TEST_ASSERT_EQUAL_UINT8(68, FingeringEngine::lookupBoehmNote(makeMask({CH_TRILL_2})));               // G4-G#4
  TEST_ASSERT_EQUAL_UINT8(69, FingeringEngine::lookupBoehmNote(makeMask({CH_TRILL_1})));               // G4-A4
  TEST_ASSERT_EQUAL_UINT8(69, FingeringEngine::lookupBoehmNote(makeMask({CH_THROAT_GS, CH_TRILL_2}))); // G#4-A4
  TEST_ASSERT_EQUAL_UINT8(70, FingeringEngine::lookupBoehmNote(makeMask({CH_THROAT_GS, CH_TRILL_1}))); // G#4-Bb4
  TEST_ASSERT_EQUAL_UINT8(71, FingeringEngine::lookupBoehmNote(makeMask({CH_THROAT_A, CH_TRILL_1, CH_TRILL_2}))); // A4-B4
  TEST_ASSERT_EQUAL_UINT8(71, FingeringEngine::lookupBoehmNote(makeMask({CH_REGISTER, CH_THROAT_A, CH_TRILL_2}))); // Bb4-B4
  TEST_ASSERT_EQUAL_UINT8(72, FingeringEngine::lookupBoehmNote(makeMask({CH_REGISTER, CH_THROAT_A, CH_TRILL_1, CH_TRILL_2}))); // Bb4-C5

  // Clarion & C6 side trills
  TEST_ASSERT_EQUAL_UINT8(81, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_HOLE_L1, CH_HOLE_L2, CH_HOLE_L3, CH_TRILL_4}))); // G5-A5
  TEST_ASSERT_EQUAL_UINT8(83, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_HOLE_L1, CH_HOLE_L2, CH_TRILL_3, CH_TRILL_4}))); // A5-B5
  TEST_ASSERT_EQUAL_UINT8(84, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_HOLE_L1, CH_TRILL_4})));                         // B5-C6
  TEST_ASSERT_EQUAL_UINT8(85, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_HOLE_L1, CH_TRILL_3, CH_TRILL_4})));             // B5-C#6
  TEST_ASSERT_EQUAL_UINT8(86, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_TRILL_2})));                                     // C6-D6
  TEST_ASSERT_EQUAL_UINT8(86, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_THROAT_GS})));                                   // C6-D6 throat-G#
}

void test_partial_vent_handoff_no_double_bend() {
  CalibConfig cfg = makeDefaultConfig();
  cfg.debounce_ms = 15;
  FingeringEngine eng;
  float norm[NUM_CHANNELS]{};

  // Establish stable D4 (62)
  setKeys(norm, {CH_HOLE_THUMB, CH_HOLE_L1, CH_HOLE_L2});
  eng.update(norm, cfg, 0);
  auto res = eng.update(norm, cfg, 20);
  TEST_ASSERT_EQUAL_UINT8(62, res.midi_note);
  TEST_ASSERT_EQUAL_UINT16(8192, res.pitch_bend);

  // Partially depress TRILL_4 (0.40 < CLOSED_THRESH): should bend D4 upward
  norm[CH_TRILL_4] = 0.40f;
  res = eng.update(norm, cfg, 30);
  TEST_ASSERT_EQUAL_UINT8(62, res.midi_note);
  TEST_ASSERT_GREATER_THAN_UINT16(8192, res.pitch_bend);

  // Cross CLOSED_THRESH (0.75) and wait debounce window -> commits Eb4 (63)
  // Pitch bend must snap back to 8192 (center) instead of double-shifting!
  norm[CH_TRILL_4] = 0.75f;
  eng.update(norm, cfg, 40);
  res = eng.update(norm, cfg, 60);
  TEST_ASSERT_EQUAL_UINT8(63, res.midi_note);
  TEST_ASSERT_EQUAL_UINT16(8192, res.pitch_bend);
}

void test_top_down_acoustic_care_mask() {
  // Grazing lower-joint (R1-R3) or pinky keys must NOT drop upper-column notes.
  const uint32_t graze_rh_pinky = makeMask({
      CH_HOLE_R1, CH_HOLE_R2, CH_HOLE_R3,
      CH_LP_E_B, CH_LP_F_C, CH_LP_FS_CS, CH_LP_GS_DS,
      CH_RP_E_B, CH_RP_F_C, CH_RP_FS_CS, CH_RP_GS_DS});
  const uint32_t graze_l2_l3_rh_pinky = graze_rh_pinky | makeMask({CH_HOLE_L2, CH_HOLE_L3});

  // Throat register: Open G4 (67), Throat G#4 (68), Throat A4 (69), Throat Bb4 (70)
  TEST_ASSERT_EQUAL_UINT8(67, FingeringEngine::lookupBoehmNote(graze_l2_l3_rh_pinky));
  TEST_ASSERT_EQUAL_UINT8(68, FingeringEngine::lookupBoehmNote(keyBit(CH_THROAT_GS) | graze_l2_l3_rh_pinky));
  TEST_ASSERT_EQUAL_UINT8(69, FingeringEngine::lookupBoehmNote(keyBit(CH_THROAT_A) | graze_l2_l3_rh_pinky));
  TEST_ASSERT_EQUAL_UINT8(70, FingeringEngine::lookupBoehmNote(keyBit(CH_REGISTER) | keyBit(CH_THROAT_A) | graze_l2_l3_rh_pinky));

  // Upper chalumeau: F#4 (66), F4 (65), D4 (62)
  TEST_ASSERT_EQUAL_UINT8(66, FingeringEngine::lookupBoehmNote(keyBit(CH_HOLE_L1) | graze_l2_l3_rh_pinky));
  TEST_ASSERT_EQUAL_UINT8(65, FingeringEngine::lookupBoehmNote(keyBit(CH_HOLE_THUMB) | graze_l2_l3_rh_pinky));
  TEST_ASSERT_EQUAL_UINT8(62, FingeringEngine::lookupBoehmNote(
      makeMask({CH_HOLE_THUMB, CH_HOLE_L1, CH_HOLE_L2}) | graze_rh_pinky));

  // Upper clarion: C6 (84), A5 (81)
  // Note: full RH_ALL on RT 12- intentionally resolves to long resonant altissimo F#6 (90).
  const uint32_t graze_a5 = makeMask({
      CH_HOLE_R1, CH_HOLE_R2,
      CH_LP_E_B, CH_LP_F_C, CH_LP_FS_CS, CH_LP_GS_DS,
      CH_RP_E_B, CH_RP_F_C, CH_RP_FS_CS, CH_RP_GS_DS});
  TEST_ASSERT_EQUAL_UINT8(84, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB}) | keyBit(CH_HOLE_L3) | graze_rh_pinky));
  TEST_ASSERT_EQUAL_UINT8(81, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_HOLE_L1, CH_HOLE_L2}) | graze_a5));
  TEST_ASSERT_EQUAL_UINT8(90, FingeringEngine::lookupBoehmNote(
      makeMask({CH_REGISTER, CH_HOLE_THUMB, CH_HOLE_L1, CH_HOLE_L2}) | graze_rh_pinky));

  // E4 (64) ignores L3, R3, and pinkies (while preserving forked Eb4 on R1/R2)
  TEST_ASSERT_EQUAL_UINT8(64, FingeringEngine::lookupBoehmNote(
      makeMask({CH_HOLE_THUMB, CH_HOLE_L1, CH_HOLE_L3, CH_HOLE_R3, CH_LP_E_B, CH_RP_GS_DS})));
  TEST_ASSERT_EQUAL_UINT8(63, FingeringEngine::lookupBoehmNote(
      makeMask({CH_HOLE_THUMB, CH_HOLE_L1, CH_HOLE_R1})));
}

void test_grazing_lower_keys_during_settling() {
  const auto cfg = makeDefaultConfig();
  for (bool throat : {false, true}) {
    FingeringEngine engine;
    float norm[NUM_CHANNELS]{};
    norm[CH_BITE] = cfg.bite_center;
    norm[CH_THROAT_A] = throat;
    engine.update(norm, cfg, 0);
    engine.update(norm, cfg, 100);
    for (unsigned i = 0; i < 2048; ++i) {
      // Three RH holes and all eight pinkies, independently.
      const auto keys = ((i & 7) << (CH_HOLE_R1 - 2)) | ((i >> 3) << (CH_LP_E_B - 2));
      const auto note = FingeringEngine::lookupBoehmNote(keys | (throat ? keyBit(CH_THROAT_A) : 0));
      TEST_ASSERT_EQUAL_UINT8(throat ? 69 : 67, note);
    }
    for (unsigned i = 0; i < 100; ++i) {
      norm[CH_HOLE_R1] = norm[CH_HOLE_R2] = norm[CH_HOLE_R3] = i / 99.0f;
      const auto pitch = engine.update(norm, cfg, 101 + i);
      TEST_ASSERT_FALSE(pitch.note_changed);
      TEST_ASSERT_EQUAL_UINT16(8192, pitch.pitch_bend);
    }
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_grazing_lower_keys_during_settling);
  RUN_TEST(test_break_crossing_debounce);
  RUN_TEST(test_half_hole_shading_bends_down);
  RUN_TEST(test_pinky_duplication_chalumeau_and_clarion);
  RUN_TEST(test_altissimo_cs6_to_g6_and_alternates);
  RUN_TEST(test_forked_and_sliver_alternates);
  RUN_TEST(test_side_key_trills);
  RUN_TEST(test_partial_vent_handoff_no_double_bend);
  RUN_TEST(test_top_down_acoustic_care_mask);
  return UNITY_END();
}
