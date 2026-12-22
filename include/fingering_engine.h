#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "config.h"

namespace eclarinet {

// Bit helper for the 24 key channels (ChannelId 2..25 -> Bit 0..23)
constexpr uint32_t keyBit(ChannelId ch) {
  return 1UL << (static_cast<uint8_t>(ch) - 2);
}

struct BoehmEntry {
  uint32_t mask;      // Required closed keys
  uint32_t care_mask; // Which keys matter for this fingering
  uint8_t midi_note;  // Written Bb clarinet MIDI note (E3 = 52 .. G6 = 91)
};

struct PitchResult {
  uint8_t midi_note;      // Stable base MIDI note
  uint16_t pitch_bend;    // 14-bit MIDI pitch bend (8192 = center, +/- 2 semitones)
  uint8_t timbre_cc74;    // Brightness offset during half-holing/shading
  bool note_changed;      // True on the frame a new base note commits
};

class FingeringEngine {
 public:
  static constexpr float CLOSED_THRESH = 0.65f;
  static constexpr float OPEN_THRESH   = 0.45f;
  static constexpr float SHADE_MIN     = 0.08f;
  static constexpr float BEND_RANGE_SEMITONES = 2.0f;

  PitchResult update(const float norm[NUM_CHANNELS], const CalibConfig& cfg, uint32_t now_ms) {
    if (cfg.phase1_only) {
      const float bite_semi = computeBiteSemitones(norm[CH_BITE], cfg);
      return {60, semitonesToBend14(bite_semi), 64, false};
    }

    // 1. Dual-threshold per-channel hysteresis -> 24-bit key state mask
    for (uint8_t i = 0; i < NUM_KEY_CHANNELS; ++i) {
      const uint8_t ch = i + 2;
      const float v = norm[ch];
      const uint32_t bit = (1UL << i);
      if (v > cfg.hyst_high[ch]) {
        current_mask_ |= bit;
      } else if (v < cfg.hyst_low[ch]) {
        current_mask_ &= ~bit;
      }
    }

    // 2. Gordophone settling window: wait debounce_ms after last finger change
    if (current_mask_ != candidate_mask_) {
      candidate_mask_ = current_mask_;
      last_change_ms_ = now_ms;
    }

    bool changed = false;
    if ((now_ms - last_change_ms_) >= cfg.debounce_ms && candidate_mask_ != stable_mask_) {
      stable_mask_ = candidate_mask_;
      const uint8_t next_note = lookupBoehmNote(stable_mask_);
      if (next_note != stable_note_) {
        stable_note_ = next_note;
        changed = true;
      }
    }

    // 3. Stage 4: Partial venting / half-hole shading + Bite offset
    const float shade_semi = computeShadingSemitones(norm, stable_mask_, cfg);
    const float bite_semi  = computeBiteSemitones(norm[CH_BITE], cfg);
    const float total_semi = shade_semi + bite_semi;

    const uint8_t cc74 = static_cast<uint8_t>(
        std::clamp(64.0f + std::fabs(shade_semi) * 48.0f, 0.0f, 127.0f));

    return {stable_note_, semitonesToBend14(total_semi), cc74, changed};
  }

  uint32_t stableMask() const { return stable_mask_; }

  static uint8_t lookupBoehmNote(uint32_t m) {
    // Individual key bit shorthands
    static constexpr uint32_t B_T     = keyBit(CH_HOLE_THUMB);
    static constexpr uint32_t B_L1    = keyBit(CH_HOLE_L1);
    static constexpr uint32_t B_L2    = keyBit(CH_HOLE_L2);
    static constexpr uint32_t B_L3    = keyBit(CH_HOLE_L3);
    static constexpr uint32_t B_R1    = keyBit(CH_HOLE_R1);
    static constexpr uint32_t B_R2    = keyBit(CH_HOLE_R2);
    static constexpr uint32_t B_R3    = keyBit(CH_HOLE_R3);

    static constexpr uint32_t B_REG   = keyBit(CH_REGISTER);
    static constexpr uint32_t B_A     = keyBit(CH_THROAT_A);
    static constexpr uint32_t B_GS    = keyBit(CH_THROAT_GS);

    static constexpr uint32_t B_T1    = keyBit(CH_TRILL_1);  // Top RH side key
    static constexpr uint32_t B_T2    = keyBit(CH_TRILL_2);  // 2nd RH side key
    static constexpr uint32_t B_T3    = keyBit(CH_TRILL_3);  // 3rd RH side key
    static constexpr uint32_t B_T4    = keyBit(CH_TRILL_4);  // Bottom RH side key (Eb/Bb)

    static constexpr uint32_t B_SL    = keyBit(CH_SLIVER_L); // Upper-joint LH sliver (Eb4/Bb5)
    static constexpr uint32_t B_SR    = keyBit(CH_SLIVER_R); // Lower-joint RH sliver (B3/F#5)

    static constexpr uint32_t B_LP_E  = keyBit(CH_LP_E_B);
    static constexpr uint32_t B_LP_FS = keyBit(CH_LP_FS_CS);
    static constexpr uint32_t B_LP_F  = keyBit(CH_LP_F_C);
    static constexpr uint32_t B_LP_CS = keyBit(CH_LP_GS_DS); // LH pinky C#4 / G#5
    static constexpr uint32_t B_RP_E  = keyBit(CH_RP_E_B);
    static constexpr uint32_t B_RP_FS = keyBit(CH_RP_FS_CS);
    static constexpr uint32_t B_RP_F  = keyBit(CH_RP_F_C);
    static constexpr uint32_t B_RP_GS = keyBit(CH_RP_GS_DS); // RH pinky G#3 / D#5 (Altissimo vent)

    static constexpr uint32_t LH_ALL     = B_T | B_L1 | B_L2 | B_L3;
    static constexpr uint32_t RH_ALL     = B_R1 | B_R2 | B_R3;
    static constexpr uint32_t ALL_HOLES  = LH_ALL | RH_ALL;
    static constexpr uint32_t CORE       = ALL_HOLES | B_REG;
    // Top-down acoustic care masks (ignore lower-joint/pinky keys below governing vent)
    static constexpr uint32_t UPPER_T_L1 = B_REG | B_T | B_L1;
    static constexpr uint32_t UPPER_LH2  = B_REG | B_T | B_L1 | B_L2;
    static constexpr uint32_t UPPER_LH   = B_REG | LH_ALL;

    // Ordered most-specific first; explicit care_masks prevent accidental shadowing
    static constexpr BoehmEntry kTable[] = {
        // =====================================================================
        // 1. ALTISSIMO REGISTER (C#6 = 85 .. G6 = 91)
        //    RH pinky G#/D# (B_RP_GS) is ignored in care_mask so optional
        //    resonance venting never breaks the note lookup.
        // =====================================================================

        // G6 (91)
        {B_REG | B_T | B_L2 | B_R1 | B_R2,       CORE,               91}, // Standard G6 (RT -2-|12-)
        {B_REG | B_T | B_L1 | B_R1 | B_R2,       CORE,               91}, // Slur G6 (RT 1--|12-)
        {B_REG | B_T | B_L2 | B_T4,              CORE | B_T4,        91}, // Side G6 / F#6-G6 trill
        {B_REG | B_T | B_L2 | B_SL,              CORE | B_SL,        91}, // Sliver G6 / F#6-G6 trill
        {B_REG | B_T | B_L2 | B_R1,              CORE,               91}, // Short G6 alt (RT -2-|1--)

        // F#6 (90)
        {B_REG | B_T | B_L1 | B_L2 | RH_ALL,     CORE,               90}, // Long resonant F#6 (RT 12-|123)
        {B_REG | B_T | B_L2,                     CORE | B_T4 | B_SL, 90}, // Standard F#6 (RT -2-|---)

        // F6 (89)
        {B_REG | B_T | B_L2 | B_L3 | B_LP_CS,    CORE | B_LP_CS,     89}, // Standard F6 (RT -23C#|---)
        {B_REG | B_T | B_L2 | B_L3 | B_T4,       CORE | B_T4,        89}, // Side F6 / E6-F6 trill (RT -23|4---)

        // E6 (88)
        {B_REG | B_T | B_L2 | B_L3,              CORE | B_LP_CS | B_T4, 88}, // Standard E6 (RT -23|---)

        // D#6 / Eb6 (87)
        {B_REG | B_T | B_L2 | B_L3 | B_R1 | B_SR, CORE | B_SR,       87}, // Standard sliver Eb6 (RT -23|1-B-)
        {B_REG | B_T | B_L2 | B_L3 | B_R2,       CORE,               87}, // Middle-finger Eb6 (RT -23|-2-)
        {B_REG | B_T | B_L2 | B_L3 | B_R3,       CORE,               87}, // Ring-finger Eb6 trill alt (RT -23|--3)

        // D6 (86)
        {B_REG | B_T | B_L2 | B_L3 | B_R1,       CORE | B_SR,        86}, // Standard D6 (RT -23|1--)
        {B_REG | B_T | B_T3 | B_T4,              CORE | B_T3 | B_T4, 86}, // C6-D6 side trill (RT ---|34---)
        {B_REG | B_T | B_T2,                     CORE | B_T2,        86}, // C6-D6 top trill (RT ---|2---)
        {B_REG | B_T | B_GS,                     CORE | B_GS,        86}, // C6-D6 throat-G# trill (RT G#---|---)

        // C#6 / Db6 (85)
        {B_REG | B_T | B_L2 | B_L3 | B_R1 | B_R2, CORE,              85}, // Standard C#6 (RT -23|12-)
        {B_REG | B_T | B_L2 | B_L3 | RH_ALL,     CORE,               85}, // Dark C#6 alt (RT -23|123)
        {B_REG | B_T | B_L1 | B_T3 | B_T4,       CORE | B_T3 | B_T4, 85}, // B5-C#6 side trill (RT 1--|34---)

        // =====================================================================
        // 2. CLARION REGISTER (B4 = 71 .. C6 = 84) + Trills & Alternates
        // =====================================================================

        // C6 (84) — upper column ignores L3, RH, and pinkies
        {B_REG | B_T | B_L1 | B_T4,              UPPER_LH2 | B_T3 | B_T4, 84}, // B5-C6 side trill (RT 1--|4---)
        {B_REG | B_T,                            UPPER_LH2 | B_T2 | B_T3 | B_T4 | B_GS, 84}, // Standard C6

        // B5 (83) — ignores L3, R3, and pinkies (keeps R1/R2 for forked Bb5 & slur G6)
        {B_REG | B_T | B_L1 | B_L2 | B_T3 | B_T4, UPPER_LH | B_T3 | B_T4, 83}, // A5-B5 / Bb5-C6 trill
        {B_REG | B_T | B_L1,                     UPPER_LH2 | B_R1 | B_R2 | B_T3 | B_T4, 83}, // Standard B5

        // Bb5 (82) — Side, Sliver, Forked 1-and-1, Forked 1-and-2, G#5-A#5 Trill
        {B_REG | B_T | B_L1 | B_L2 | B_T4,       UPPER_LH | B_T3 | B_T4, 82}, // Side Bb5 (RT 12-|4---)
        {B_REG | B_T | B_L1 | B_L2 | B_SL,       UPPER_LH | B_SL,        82}, // LH Sliver Bb5 (RT 12Eb-|---)
        {B_REG | B_T | B_L1 | B_R1,              UPPER_LH2 | B_R1 | B_R2, 82}, // Forked 1-and-1 Bb5 (RT 1--|1--)
        {B_REG | B_T | B_L1 | B_R2,              UPPER_LH2 | B_R1 | B_R2, 82}, // Forked 1-and-2 Bb5 (RT 1--|-2-)
        {B_REG | LH_ALL | B_LP_CS | B_T4,        CORE | B_LP_CS | B_T4, 82}, // G#5-A#5 trill

        // A5 (81) — ignores RH and pinkies
        {B_REG | LH_ALL | B_T4,                  CORE | B_LP_CS | B_T4, 81}, // G5-A5 side trill
        {B_REG | B_T | B_L1 | B_L2,              UPPER_LH | B_T3 | B_T4 | B_SL, 81}, // Standard A5

        // G#5 (80) & G5 (79)
        {B_REG | LH_ALL | B_LP_CS,               CORE | B_LP_CS | B_T4, 80}, // G#5
        {B_REG | LH_ALL,                         CORE | B_LP_CS | B_T4, 79}, // G5

        // F#5 (78) — Middle finger, RH Sliver, Ring finger alt
        {B_REG | LH_ALL | B_R1 | B_SR,           CORE | B_SR,        78}, // RH Sliver F#5 (RT 123|1-B-)
        {B_REG | LH_ALL | B_R2,                  CORE,               78}, // Standard F#5 (RT 123|-2-)
        {B_REG | LH_ALL | B_R3,                  CORE,               78}, // Ring trill F#5 (RT 123|--3)

        // F5 (77) & E5 (76)
        {B_REG | LH_ALL | B_R1,                  CORE | B_SR,        77}, // F5
        {B_REG | LH_ALL | B_R1 | B_R2,           CORE,               76}, // E5

        // Clarion Pinky Notes: B4 (71) .. D#5 (75) — Full LH & RH Duplication
        {B_REG | ALL_HOLES | B_LP_E,             CORE | B_LP_E,      71}, // B4 (LH pinky)
        {B_REG | ALL_HOLES | B_RP_E,             CORE | B_RP_E,      71}, // B4 (RH pinky)
        {B_REG | ALL_HOLES | B_LP_F,             CORE | B_LP_F,      72}, // C5 (LH pinky)
        {B_REG | ALL_HOLES | B_RP_F,             CORE | B_RP_F,      72}, // C5 (RH pinky)
        {B_REG | ALL_HOLES | B_LP_FS,            CORE | B_LP_FS,     73}, // C#5 (LH pinky)
        {B_REG | ALL_HOLES | B_RP_FS,            CORE | B_RP_FS,     73}, // C#5 (RH pinky)
        {B_REG | ALL_HOLES | B_RP_GS,            CORE | B_RP_GS,     75}, // D#5 (RH pinky)
        {B_REG | ALL_HOLES,                      CORE,               74}, // D5

        // =====================================================================
        // 3. THROAT REGISTER (G4 = 67 .. Bb4 = 70) + Throat Side-Key Trills
        //    Upper-joint acoustic column governs pitch: mask out L2, L3, R1-R3,
        //    and all pinky bits so grazing lower keys never glitches these notes.
        // =====================================================================
        {B_REG | B_A | B_T1 | B_T2,              UPPER_T_L1 | B_A | B_T1 | B_T2, 72}, // Bb4-C5 in-tune trill
        {B_REG | B_A | B_T1,                     UPPER_T_L1 | B_A | B_T1 | B_T2, 72}, // Bb4-C5 trill
        {B_REG | B_A | B_T2,                     UPPER_T_L1 | B_A | B_T1 | B_T2, 71}, // Bb4-B4 trill
        {B_REG | B_A,                            UPPER_T_L1 | B_A | B_T1 | B_T2, 70}, // Standard Throat Bb4

        {B_A | B_T1 | B_T2,                      UPPER_T_L1 | B_A | B_T1 | B_T2, 71}, // A4-B4 trill
        {B_A | B_T1,                             UPPER_T_L1 | B_A | B_T1 | B_T2, 70}, // Resonant Side Bb4 / A4-Bb4 trill
        {B_A | B_T2,                             UPPER_T_L1 | B_A | B_T1 | B_T2, 70}, // Alt A4-Bb4 trill
        {B_A,                                    UPPER_T_L1 | B_A | B_T1 | B_T2, 69}, // Standard Throat A4

        {B_GS | B_T1,                            UPPER_T_L1 | B_A | B_GS | B_T1 | B_T2, 70}, // G#4-Bb4 trill
        {B_GS | B_T2,                            UPPER_T_L1 | B_A | B_GS | B_T1 | B_T2, 69}, // G#4-A4 trill
        {B_GS,                                   UPPER_T_L1 | B_A | B_GS | B_T1 | B_T2, 68}, // Standard Throat G#4

        {B_T1,                                   UPPER_T_L1 | B_A | B_GS | B_T1 | B_T2, 69}, // G4-A4 side trill
        {B_T2,                                   UPPER_T_L1 | B_A | B_GS | B_T1 | B_T2, 68}, // G4-G#4 side trill
        {0,                                      UPPER_T_L1 | B_A | B_GS | B_T1 | B_T2, 67}, // Open G4

        // =====================================================================
        // 4. CHALUMEAU REGISTER (E3 = 52 .. F#4 = 66) + Trills & Alternates
        // =====================================================================

        // F#4 (66) & F4 (65) — ignore L2, L3, RH, and pinkies
        {B_T | B_T3 | B_T4,                      UPPER_T_L1 | B_T3 | B_T4, 67}, // F4-G4 side trill (T ---|34---)
        {B_T | B_L1 | B_T3 | B_T4,               UPPER_LH2 | B_T3 | B_T4,  66}, // Side F#4 / E4-F#4 trill (T 1--|34---)
        {B_L1,                                   UPPER_T_L1,               66}, // Standard F#4
        {B_T | B_L1 | B_T4,                      UPPER_LH2 | B_T3 | B_T4,  65}, // E4-F4 side trill (T 1--|4---)
        {B_T,                                    UPPER_T_L1 | B_T3 | B_T4, 65}, // Standard F4

        // E4 (64) — ignore L3, R3, and pinkies (keeps R1/R2 for forked Eb4)
        {B_T | B_L1 | B_L2 | B_T3 | B_T4,        UPPER_LH | B_T3 | B_T4,   64}, // D4-E4 side trill (T 12-|34---)
        {B_T | B_L1,                             UPPER_LH2 | B_R1 | B_R2 | B_T3 | B_T4, 64}, // Standard E4

        // Eb4 (63) — Side, LH Sliver, Forked 1-and-1, Forked 1-and-2, C#4-D#4 Trill
        {B_T | B_L1 | B_L2 | B_T4,               UPPER_LH | B_T3 | B_T4,   63}, // Side Eb4 (T 12-|4---)
        {B_T | B_L1 | B_L2 | B_SL,               UPPER_LH | B_SL,          63}, // LH Sliver Eb4 (T 12Eb-|---)
        {B_T | B_L1 | B_R1,                      UPPER_LH2 | B_R1 | B_R2,  63}, // Forked 1-and-1 Eb4 (T 1--|1--)
        {B_T | B_L1 | B_R2,                      UPPER_LH2 | B_R1 | B_R2,  63}, // Forked 1-and-2 Eb4 (T 1--|-2-)
        {LH_ALL | B_LP_CS | B_T4,                CORE | B_LP_CS | B_T4,    63}, // C#4-D#4 side trill

        // D4 (62) — ignore RH and pinkies
        {LH_ALL | B_T4,                          CORE | B_LP_CS | B_T4,    62}, // C4-D4 side trill
        {B_T | B_L1 | B_L2,                      UPPER_LH | B_T3 | B_T4 | B_SL, 62}, // Standard D4

        // C#4 (61) & C4 (60)
        {LH_ALL | B_LP_CS,                       CORE | B_LP_CS | B_T4, 61}, // C#4
        {LH_ALL,                                 CORE | B_LP_CS | B_T4, 60}, // C4

        // B3 (59) — Middle finger, RH Sliver, Ring finger alt
        {LH_ALL | B_R1 | B_SR,                   CORE | B_SR,        59}, // RH Sliver B3 (T 123|1-B-)
        {LH_ALL | B_R2,                          CORE,               59}, // Standard B3 (T 123|-2-)
        {LH_ALL | B_R3,                          CORE,               59}, // Ring trill B3 (T 123|--3)

        // Bb3 (58) & A3 (57)
        {LH_ALL | B_R1,                          CORE | B_SR,        58}, // Bb3
        {LH_ALL | B_R1 | B_R2,                   CORE,               57}, // A3

        // Low Pinky Notes: E3 (52) .. G#3 (56) — Full LH & RH Duplication
        {ALL_HOLES | B_LP_E,                     CORE | B_LP_E,      52}, // E3 (LH pinky)
        {ALL_HOLES | B_RP_E,                     CORE | B_RP_E,      52}, // E3 (RH pinky)
        {ALL_HOLES | B_LP_F,                     CORE | B_LP_F,      53}, // F3 (LH pinky)
        {ALL_HOLES | B_RP_F,                     CORE | B_RP_F,      53}, // F3 (RH pinky)
        {ALL_HOLES | B_LP_FS,                    CORE | B_LP_FS,     54}, // F#3 (LH pinky)
        {ALL_HOLES | B_RP_FS,                    CORE | B_RP_FS,     54}, // F#3 (RH pinky)
        {ALL_HOLES | B_RP_GS,                    CORE | B_RP_GS,     56}, // G#3 (RH pinky)
        {ALL_HOLES,                              CORE,               55}, // G3
    };

    static_assert([] {
      for (const auto& e : kTable)
        if ((e.mask & e.care_mask) != e.mask) return false;
      return true;
    }(), "Required keys must participate in the lookup");
    for (const auto& entry : kTable) {
      if ((m & entry.care_mask) == entry.mask) {
        return entry.midi_note;
      }
    }

    // Acoustic fallback: count contiguous closed tone holes from top down
    const ChannelId order[7] = {
        CH_HOLE_THUMB, CH_HOLE_L1, CH_HOLE_L2, CH_HOLE_L3,
        CH_HOLE_R1, CH_HOLE_R2, CH_HOLE_R3
    };
    const uint8_t notes[8] = {67, 65, 64, 62, 60, 58, 57, 55};
    uint8_t closed_count = 0;
    for (uint8_t i = 0; i < 7; ++i) {
      if (m & keyBit(order[i])) {
        ++closed_count;
      } else {
        break;
      }
    }
    const uint8_t reg_boost = (m & B_REG) ? 19 : 0;
    return notes[closed_count] + reg_boost;
  }

 private:
  // Partial travel (0.08..CLOSED_THRESH) bends pitch continuously right up to
  // the discrete note handoff, then resets to 0 once logically closed in stable_mask.
  static float computeShadingSemitones(const float norm[NUM_CHANNELS], uint32_t stable_mask, const CalibConfig& cfg) {
    float bend = 0.0f;
    // A lower-joint graze must not bend an upper-column note during debounce.
    constexpr auto upper = keyBit(CH_HOLE_THUMB) | keyBit(CH_HOLE_L1) |
                           keyBit(CH_HOLE_L2) | keyBit(CH_HOLE_L3);
    const bool lower_active = (stable_mask & upper) == upper || (stable_mask & keyBit(CH_REGISTER));

    // Open tone holes: shading an open hole flattens pitch up to -0.85 semitone
    for (uint8_t ch = CH_HOLE_THUMB; ch <= (lower_active ? CH_HOLE_R3 : CH_HOLE_L3); ++ch) {
      const bool logically_closed = (stable_mask & (1UL << (ch - 2))) != 0;
      const float v = norm[ch];
      const float span = cfg.hyst_high[ch] - SHADE_MIN;
      if (!logically_closed && v > SHADE_MIN && v < cfg.hyst_high[ch]) {
        bend -= ((v - SHADE_MIN) / span) * 0.85f;
      }
    }

    // RH trill keys & throat keys: partial depression vents pitch upward up to +0.90 semitone
    const uint8_t vent_keys[] = {
        CH_TRILL_1, CH_TRILL_2, CH_TRILL_3, CH_TRILL_4, CH_THROAT_A, CH_THROAT_GS
    };
    for (uint8_t ch : vent_keys) {
      const bool logically_closed = (stable_mask & (1UL << (ch - 2))) != 0;
      const float v = norm[ch];
      const float span = cfg.hyst_high[ch] - SHADE_MIN;
      if (!logically_closed && v > SHADE_MIN && v < cfg.hyst_high[ch]) {
        bend += ((v - SHADE_MIN) / span) * 0.90f;
      }
    }
    return std::clamp(bend, -BEND_RANGE_SEMITONES, BEND_RANGE_SEMITONES);
  }

  static float computeBiteSemitones(float bite_norm, const CalibConfig& cfg) {
    const float delta = bite_norm - cfg.bite_center;
    if (std::fabs(delta) <= cfg.bite_deadzone) return 0.0f;
    const float sign = (delta > 0.0f) ? 1.0f : -1.0f;
    const float mag  = (std::fabs(delta) - cfg.bite_deadzone) / (0.5f - cfg.bite_deadzone);
    return std::clamp(sign * mag, -1.0f, 1.0f) * (cfg.bite_bend_cents / 100.0f);
  }

  static uint16_t semitonesToBend14(float semitones) {
    const float ratio = std::clamp(semitones / BEND_RANGE_SEMITONES, -1.0f, 1.0f);
    return static_cast<uint16_t>(std::lround(8192.0f + ratio * 8191.0f));
  }

  uint32_t current_mask_   = 0;
  uint32_t candidate_mask_ = 0;
  uint32_t stable_mask_    = 0;
  uint32_t last_change_ms_ = 0;
  uint8_t  stable_note_    = 67;  // Open G4
};

}  // namespace eclarinet
