#pragma once

#include "clarinet_dsp/dsp_math.hpp"
#include "clarinet_dsp/telemetry.hpp"

#include <atomic>
#include <cstddef>

namespace clarinet_dsp {

/// High-level musical control state consumed by the DSP engine each block.
/// Designed to be populated either from ModeBFrame (26-ch ESP32-S3 telemetry)
/// or directly from MIDI / offline unit tests.
struct ControlState {
    float breath          = 0.0f;   // 0.0 .. 1.0 (normalized XGZP6847A pressure)
    float bite            = 0.5f;   // 0.0 (loose/flat) .. 0.5 (neutral) .. 1.0 (tight/sharp)
    float target_midi     = 60.0f;  // Concert pitch MIDI note (e.g., 50 = concert D3 / written E3)
    float pitch_bend_semi = 0.0f;   // Additional microtonal / glissando bend in semitones
    float half_hole_shade = 0.0f;   // 0.0 (sealed/open) .. 1.0 (heavy optical half-hole shading)
    float register_key    = 0.0f;   // 0.0 (chalumeau) .. 1.0 (clarion/altissimo register vent)
    float trill_bright    = 0.0f;   // 0.0 .. 1.0 subtle venting brightness from side trills
    bool firmware_pitch   = false;  // Already includes register, shading and bite

    float sounding_midi(float bite_bend_cents) const noexcept {
        float midi = target_midi + pitch_bend_semi;
        if (!firmware_pitch) {
            // Direct controls specify the fundamental of the unvented bore.
            if (register_key >= 0.5f && target_midi < 69.0f) midi += 19.0f;
            midi += (clampf(bite, 0.0f, 1.0f) - 0.5f) * (bite_bend_cents / 50.0f);
        }
        return clampf(midi, 45.0f, 96.0f);
    }
};

/// Tuning & voice parameters (safe to configure at startup or between phrases).
struct ClarinetConfig {
    float sample_rate      = 48000.0f;
    float breath_deadzone  = 0.03f;
    float bite_bend_cents  = 50.0f;   // +/- 50 cents across bite [0.0 .. 1.0]
    float master_gain      = 0.95f;
    float body_mix         = 0.85f;   // Blend of wooden grenadilla formant bank
    float stereo_width     = 0.25f;   // Subtle acoustic bell/body stereo image
};

/// Wait-free single-producer / single-consumer triple-buffer style state bridge
/// so a UART/WebSerial thread can update ControlState without locks in processBlock().
class AtomicControlBridge {
public:
    AtomicControlBridge() noexcept {
        slots_[0] = ControlState{};
        slots_[1] = ControlState{};
        slots_[2] = ControlState{};
    }

    void publish(const ControlState& state) noexcept {
        const int w = write_idx_;
        slots_[w] = state;
        const int prev = ready_idx_.exchange(w | kPending, std::memory_order_acq_rel);
        write_idx_ = prev & ~kPending;
    }

    const ControlState& consume() noexcept {
        // Only the consumer clears kPending. A newer publish between the
        // load and exchange is fine, since we always want the latest state.
        if (ready_idx_.load(std::memory_order_acquire) & kPending) {
            read_idx_ = ready_idx_.exchange(read_idx_, std::memory_order_acq_rel) & ~kPending;
        }
        return slots_[read_idx_];
    }

private:
    static constexpr int kPending = 4;  // Above the two slot-index bits
    ControlState slots_[3];
    int write_idx_ = 0;
    int read_idx_  = 1;
    std::atomic<int> ready_idx_{2};
};

/// Allocation-free C++20 hybrid clarinet physical-modeling synthesizer.
/// - Single-reed nonlinear waveguide with frequency-adaptive bell reflection filter
/// - Exact reflection phase-delay compensation (< 5 cents across D3..F6)
/// - Chalumeau odd-harmonic dominance + clarion register-vent asymmetry
/// - Continuous optical half-hole shading & SS49E reed-bite modulation
/// - 3-band wooden grenadilla body formant resonator + short subtle room reflections
class ClarinetSynth {
public:
    ClarinetSynth() noexcept = default;

    /// Initialize internal filters & smoothers for the given sample rate.
    void init(const ClarinetConfig& cfg = ClarinetConfig{}) noexcept;

    /// Replace the formant bank with a mono impulse response at the synth sample rate.
    static constexpr std::size_t kMaxBodyTaps = 4096;
    bool set_body_ir(const float* taps, std::size_t count) noexcept;

    /// Clear delay lines and filter states (silence immediately).
    void reset() noexcept;

    /// Convert a raw 26-channel ESP32-S3 ModeBFrame into ControlState.
    static ControlState control_from_mode_b(const ModeBFrame& frame) noexcept;

    /// Render `num_frames` of mono audio into `out_mono` (strictly allocation-free, noexcept).
    void process_block_mono(const ControlState& ctrl, float* out_mono, std::size_t num_frames) noexcept;

    /// Render `num_frames` of interleaved stereo audio (2 * num_frames floats).
    void process_block_stereo_interleaved(const ControlState& ctrl, float* out_lr, std::size_t num_frames) noexcept;

private:
    void render_unlimited(const ControlState& ctrl, float* out, std::size_t frames) noexcept;
    ClarinetConfig cfg_{};
    float held_hz_ = 0.0f;

    // Cylindrical bore half-wave delay line (1024 samples -> down to ~24 Hz at 48 kHz)
    FractionalDelayLine<1024> bore_delay_{};

    // Subtle short early-reflection delay for acoustic stereo bloom (~2.9 ms & ~4.7 ms)
    FractionalDelayLine<512> stereo_er_delay_{};

    // Control smoothers (prevent zipper noise at 500-1000 Hz telemetry update rates)
    OnePoleSmoother breath_smooth_{};
    OnePoleSmoother bite_smooth_{};
    OnePoleSmoother freq_smooth_{};
    OnePoleSmoother shade_smooth_{};
    OnePoleSmoother reg_smooth_{};

    // Waveguide reflection state & breath turbulence
    float bell_lp_state_ = 0.0f;
    float breath_hp_state_ = 0.0f;
    FastNoise noise_{0x5A17C3E1u};

    // Wooden grenadilla body formant & bell radiation stage
    std::array<float, kMaxBodyTaps> body_ir_{};
    std::array<float, kMaxBodyTaps> history_{};
    std::size_t tap_count_ = 0;
    std::size_t history_pos_ = 0;
    Biquad body_hp_{};
    Biquad body_warmth_{};   // ~285 Hz chalumeau body resonance
    Biquad body_formant1_{}; // ~1480 Hz characteristic clarinet vocal/wood formant
    Biquad body_formant2_{}; // ~3150 Hz bell & reed brilliance
    Biquad body_tame_{};     // Gentle top-end air rolloff (~7.5 kHz)
    DcBlocker dc_blocker_{};
};

} // namespace clarinet_dsp
