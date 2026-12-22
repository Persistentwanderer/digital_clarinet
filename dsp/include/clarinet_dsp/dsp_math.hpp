#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace clarinet_dsp {

inline constexpr float kPi    = 3.14159265358979323846f;
inline constexpr float kTwoPi = 6.28318530717958647692f;

inline float clampf(float x, float lo, float hi) noexcept {
    return (x < lo) ? lo : ((x > hi) ? hi : x);
}

inline float midi_to_hz(float midi_note) noexcept {
    return 440.0f * std::exp2((midi_note - 69.0f) / 12.0f);
}

/// Fast deterministic xorshift32 PRNG in [-1, 1] for breath turbulence (zero locks/allocs).
class FastNoise {
public:
    explicit FastNoise(std::uint32_t seed = 0x13579BDFu) noexcept : state_(seed ? seed : 1u) {}

    inline float next_bipolar() noexcept {
        std::uint32_t x = state_;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        state_ = x;
        // Map upper 24 bits to [-1.0, 1.0]
        const float u = static_cast<float>(x >> 8) * (1.0f / 8388608.0f);
        return u - 1.0f;
    }

private:
    std::uint32_t state_;
};

/// One-pole exponential parameter smoother (zipper-free real-time control).
class OnePoleSmoother {
public:
    void init(float sample_rate, float time_constant_ms, float initial_value = 0.0f) noexcept {
        set_time_constant(sample_rate, time_constant_ms);
        y_ = initial_value;
    }

    void set_time_constant(float sample_rate, float time_constant_ms) noexcept {
        const float tc_samples = std::max(1.0f, sample_rate * (time_constant_ms * 0.001f));
        alpha_ = 1.0f - std::exp(-1.0f / tc_samples);
    }

    inline float process(float target) noexcept {
        y_ += alpha_ * (target - y_);
        return y_;
    }

    void snap(float value) noexcept { y_ = value; }
    float value() const noexcept { return y_; }

private:
    float alpha_ = 0.01f;
    float y_     = 0.0f;
};

/// First-order DC blocker (removes waveguide/asymmetry DC drift).
class DcBlocker {
public:
    void reset() noexcept { x1_ = 0.0f; y1_ = 0.0f; }
    void set_pole(float r) noexcept { r_ = clampf(r, 0.90f, 0.9995f); }

    inline float process(float x) noexcept {
        const float y = x - x1_ + r_ * y1_;
        x1_ = x;
        y1_ = y;
        return y;
    }

private:
    float r_  = 0.995f;
    float x1_ = 0.0f;
    float y1_ = 0.0f;
};

/// Transposed Direct Form II Biquad filter (used for wooden clarinet body formants).
class Biquad {
public:
    void reset() noexcept { z1_ = 0.0f; z2_ = 0.0f; }

    void set_peaking(float fs, float fc, float q, float gain_db) noexcept {
        const float a  = std::pow(10.0f, gain_db / 40.0f);
        const float w0 = kTwoPi * clampf(fc, 20.0f, fs * 0.45f) / fs;
        const float cw = std::cos(w0);
        const float sw = std::sin(w0);
        const float alpha = sw / (2.0f * std::max(0.1f, q));

        const float b0 = 1.0f + alpha * a;
        const float b1 = -2.0f * cw;
        const float b2 = 1.0f - alpha * a;
        const float a0 = 1.0f + alpha / a;
        const float a1 = -2.0f * cw;
        const float a2 = 1.0f - alpha / a;
        normalize(b0, b1, b2, a0, a1, a2);
    }

    void set_highpass(float fs, float fc, float q = 0.7071f) noexcept {
        const float w0 = kTwoPi * clampf(fc, 20.0f, fs * 0.45f) / fs;
        const float cw = std::cos(w0);
        const float sw = std::sin(w0);
        const float alpha = sw / (2.0f * std::max(0.1f, q));

        const float b0 =  0.5f * (1.0f + cw);
        const float b1 = -(1.0f + cw);
        const float b2 =  0.5f * (1.0f + cw);
        const float a0 =  1.0f + alpha;
        const float a1 = -2.0f * cw;
        const float a2 =  1.0f - alpha;
        normalize(b0, b1, b2, a0, a1, a2);
    }

    void set_lowpass(float fs, float fc, float q = 0.7071f) noexcept {
        const float w0 = kTwoPi * clampf(fc, 20.0f, fs * 0.45f) / fs;
        const float cw = std::cos(w0);
        const float sw = std::sin(w0);
        const float alpha = sw / (2.0f * std::max(0.1f, q));

        const float b0 = 0.5f * (1.0f - cw);
        const float b1 = 1.0f - cw;
        const float b2 = 0.5f * (1.0f - cw);
        const float a0 = 1.0f + alpha;
        const float a1 = -2.0f * cw;
        const float a2 = 1.0f - alpha;
        normalize(b0, b1, b2, a0, a1, a2);
    }

    inline float process(float x) noexcept {
        const float y = b0_ * x + z1_;
        z1_ = b1_ * x - a1_ * y + z2_;
        z2_ = b2_ * x - a2_ * y;
        return y;
    }

private:
    void normalize(float b0, float b1, float b2, float a0, float a1, float a2) noexcept {
        const float inv = 1.0f / a0;
        b0_ = b0 * inv; b1_ = b1 * inv; b2_ = b2 * inv;
        a1_ = a1 * inv; a2_ = a2 * inv;
    }

    float b0_ = 1.0f, b1_ = 0.0f, b2_ = 0.0f;
    float a1_ = 0.0f, a2_ = 0.0f;
    float z1_ = 0.0f, z2_ = 0.0f;
};

/// Power-of-2 fixed-capacity ring buffer with smooth 4-point Cubic Hermite fractional read.
/// Zero heap allocations; glitch-free under fast pitch bends and half-hole glissandi.
template <std::size_t CapacityPow2>
class FractionalDelayLine {
    static_assert((CapacityPow2 & (CapacityPow2 - 1)) == 0, "CapacityPow2 must be power of 2");

public:
    static constexpr std::size_t kMask = CapacityPow2 - 1;

    void reset() noexcept {
        buf_.fill(0.0f);
        write_idx_ = 0;
    }

    inline void push(float sample) noexcept {
        buf_[write_idx_] = sample;
        write_idx_ = (write_idx_ + 1u) & kMask;
    }

    /// Read `delay_samples` behind the current write position (>= 2.0f and <= CapacityPow2 - 4).
    inline float read_hermite(float delay_samples) const noexcept {
        const float d = clampf(delay_samples, 2.0f, static_cast<float>(CapacityPow2 - 4u));
        const int int_d = static_cast<int>(d);
        const float frac = d - static_cast<float>(int_d);

        // read_pos = write_idx - d = (write_idx - int_d) - frac
        // Sample around index i0 = write_idx - int_d going backward with +frac
        const std::size_t i0  = (write_idx_ - static_cast<std::size_t>(int_d)) & kMask;
        const std::size_t im1 = (i0 + 1u) & kMask; // 1 sample newer
        const std::size_t i1  = (i0 - 1u) & kMask; // 1 sample older
        const std::size_t i2  = (i0 - 2u) & kMask; // 2 samples older

        const float xm1 = buf_[im1];
        const float x0  = buf_[i0];
        const float x1  = buf_[i1];
        const float x2  = buf_[i2];

        const float c0 = x0;
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * frac + c2) * frac + c1) * frac + c0;
    }

private:
    std::array<float, CapacityPow2> buf_{};
    std::size_t write_idx_ = 0;
};

/// Smooth soft-knee safety limiter capped below -0.5 dBFS (~0.944 linear).
inline float soft_limit(float x) noexcept {
    constexpr float kCeiling = 0.94f; // -0.537 dBFS
    return kCeiling * std::tanh(x / kCeiling);
}

} // namespace clarinet_dsp
