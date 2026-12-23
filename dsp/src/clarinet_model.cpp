#include "clarinet_dsp/clarinet_model.hpp"

#include <algorithm>
#include <cmath>

namespace clarinet_dsp {

void ClarinetSynth::init(const ClarinetConfig& cfg) noexcept {
    cfg_ = cfg;
    tap_count_ = 0;
    if (cfg_.sample_rate < 16000.0f) {
        cfg_.sample_rate = 48000.0f;
    }

    // Fast yet zipper-free smoothing aligned to 500-1000 Hz ESP32-S3 telemetry
    breath_smooth_.init(cfg_.sample_rate, 4.5f, 0.0f);
    bite_smooth_.init(cfg_.sample_rate, 6.0f, 0.5f);
    freq_smooth_.init(cfg_.sample_rate, 2.5f, 261.6256f);
    shade_smooth_.init(cfg_.sample_rate, 5.0f, 0.0f);
    reg_smooth_.init(cfg_.sample_rate, 6.0f, 0.0f);

    // Wooden Bb clarinet body & bell radiation formant bank
    body_hp_.set_highpass(cfg_.sample_rate, 115.0f, 0.707f);
    body_warmth_.set_peaking(cfg_.sample_rate, 285.0f, 1.1f, +2.5f);
    body_formant1_.set_peaking(cfg_.sample_rate, 1480.0f, 2.2f, +4.2f);
    body_formant2_.set_peaking(cfg_.sample_rate, 3150.0f, 2.6f, +2.4f);
    body_tame_.set_lowpass(cfg_.sample_rate, 7600.0f, 0.65f);
    dc_blocker_.set_pole(0.995f);

    reset();
}

bool ClarinetSynth::set_body_ir(const float* taps, std::size_t count) noexcept {
    if (!taps || !count || count > kMaxBodyTaps) return false;
    float energy = 0;
    for (std::size_t i = 0; i < count; ++i) energy += taps[i] * taps[i];
    if (!(energy > 1e-12f && energy < 1e12f)) return false;
    const float gain = 1.0f / std::sqrt(energy);
    for (std::size_t i = 0; i < count; ++i) body_ir_[i] = taps[i] * gain;
    tap_count_ = count;
    history_.fill(0);
    return true;
}

void ClarinetSynth::reset() noexcept {
    history_.fill(0);
    history_pos_ = 0;
    bore_delay_.reset();
    stereo_er_delay_.reset();
    bell_lp_state_ = 0.0f;
    breath_hp_state_ = 0.0f;
    body_hp_.reset();
    body_warmth_.reset();
    body_formant1_.reset();
    body_formant2_.reset();
    body_tame_.reset();
    dc_blocker_.reset();
    breath_smooth_.snap(0.0f);
    bite_smooth_.snap(0.5f);
    shade_smooth_.snap(0.0f);
    reg_smooth_.snap(0.0f);
    held_hz_ = 0.0f;
    freq_smooth_.snap(261.6256f);
    noise_ = FastNoise{0x5A17C3E1u};
}

ControlState ClarinetSynth::control_from_mode_b(const ModeBFrame& frame) noexcept {
    ControlState ctrl{};
    ctrl.breath = clampf(frame.ch[CH_BREATH], 0.0f, 1.0f);
    ctrl.bite   = clampf(frame.ch[CH_BITE], 0.0f, 1.0f);

    // Concert pitch MIDI note from ESP32-S3 Boehm LUT + signed 14-bit pitch bend (-8192..+8191 -> +/-2 st)
    const bool valid_note = (frame.midi_note != kNoNote && frame.midi_note <= 127u);
    ctrl.target_midi     = valid_note ? static_cast<float>(frame.midi_note) : 60.0f;
    ctrl.firmware_pitch = true;
    const float scale = frame.pitch_bend < 0 ? 8192.0f : 8191.0f;
    ctrl.pitch_bend_semi = clampf(frame.pitch_bend / scale, -1.0f, 1.0f) * 2.0f;

    // Optical mid-travel shading derived directly from ch[CH_HOLE_THUMB..CH_HOLE_R3] (peak at 0.5)
    float opt_mid_shade = 0.0f;
    for (std::size_t idx = CH_HOLE_THUMB; idx <= CH_HOLE_R3; ++idx) {
        const float v = clampf(frame.ch[idx], 0.0f, 1.0f);
        const float tent = 1.0f - std::fabs(2.0f * v - 1.0f); // 0 at 0/1, 1 at 0.5
        if (tent > opt_mid_shade) opt_mid_shade = tent;
    }
    ctrl.half_hole_shade = clampf(opt_mid_shade, 0.0f, 1.0f);

    // Register key & side trill brightness
    const float reg_flag = (frame.flags & 0x02u) ? 1.0f : 0.0f;
    ctrl.register_key = clampf(std::max(frame.ch[CH_REGISTER], reg_flag), 0.0f, 1.0f);

    float trill_max = 0.0f;
    for (std::size_t idx = CH_TRILL_1; idx <= CH_TRILL_4; ++idx) {
        trill_max = std::max(trill_max, clampf(frame.ch[idx], 0.0f, 1.0f));
    }
    ctrl.trill_bright = trill_max;

    // Gate breath off on silent sentinel (0xFF), sleeping flag (bit3), or breath_on=0 with low pressure
    const bool sleeping = (frame.flags & 0x08u) != 0u;
    if (!valid_note || sleeping || ((frame.flags & 0x01u) == 0u && ctrl.breath < 0.05f)) {
        ctrl.breath = 0.0f;
    }
    return ctrl;
}

void ClarinetSynth::process_block_mono(const ControlState& ctrl,
                                       float* out_mono,
                                       std::size_t num_frames) noexcept {
    if (!out_mono || num_frames == 0) return;

    render_unlimited(ctrl, out_mono, num_frames);
    for (std::size_t i = 0; i < num_frames; ++i)
        out_mono[i] = soft_limit(out_mono[i]);
}

void ClarinetSynth::render_unlimited(const ControlState& ctrl, float* out_mono,
                                      std::size_t num_frames) noexcept {
    const float fs = cfg_.sample_rate;
    const float inv_fs = 1.0f / fs;

    // Apply breath deadzone cleanly before smoothing
    float breath_in = clampf(ctrl.breath, 0.0f, 1.0f);
    if (breath_in <= cfg_.breath_deadzone) {
        breath_in = 0.0f;
    } else {
        breath_in = (breath_in - cfg_.breath_deadzone) / (1.0f - cfg_.breath_deadzone);
    }

    const float bite_in  = clampf(ctrl.bite, 0.0f, 1.0f);
    const float shade_in = clampf(ctrl.half_hole_shade, 0.0f, 1.0f);
    const float reg_in   = clampf(ctrl.register_key, 0.0f, 1.0f);
    const float trill_in = clampf(ctrl.trill_bright, 0.0f, 1.0f);

    // Target frequency including reed-bite pitch bend (+/- bite_bend_cents) and external bend
    // Hold pitch through note-off, even when the packet carries a sentinel.
    // Start detached notes in tune and retain smoothing for legato changes.
    if (breath_in > 0.0f) {
        held_hz_ = midi_to_hz(ctrl.sounding_midi(cfg_.bite_bend_cents));
        if (breath_smooth_.value() <= 1e-4f) freq_smooth_.snap(held_hz_);
    }
    const float target_hz = held_hz_ > 0.0f ? held_hz_ : freq_smooth_.value();

    for (std::size_t n = 0; n < num_frames; ++n) {
        const float b     = breath_smooth_.process(breath_in);
        const float bite  = bite_smooth_.process(bite_in);
        const float f_eff = freq_smooth_.process(target_hz);
        const float shade = shade_smooth_.process(shade_in);
        const float reg   = reg_smooth_.process(reg_in);

        // Map normalized breath [0..1] onto the self-oscillating reed pressure sweet spot [0.56..0.90]
        // with a smooth ramp from 0 -> 0.56 over b in [0..0.05] so notes attack & decay cleanly.
        float p_mouth = 0.0f;
        if (b > 1e-4f) {
            if (b < 0.05f) {
                p_mouth = (b / 0.05f) * 0.56f;
            } else {
                const float t = (b - 0.05f) / 0.95f;
                p_mouth = 0.56f + 0.34f * t;
            }
        }

        // Frequency-adaptive 1-pole bell reflection filter: keeps identical harmonic rolloff
        // and guaranteed oscillation across all 3.25 octaves (D3..F6).
        const float fc_mult = clampf(
            4.6f + 1.4f * b + 1.2f * (bite - 0.5f) + 0.7f * reg + 0.3f * trill_in - 1.1f * shade,
            2.8f, 8.2f);
        const float fc = clampf(f_eff * fc_mult, 800.0f, 14000.0f);
        const float a  = std::exp(-kTwoPi * fc * inv_fs);
        const float refl_gain = 0.975f - 0.032f * shade;

        // Exact phase delay of H(z) = (1 - a) / (1 - a*z^-1) at omega = 2*pi*f_eff/fs
        const float omega = kTwoPi * f_eff * inv_fs;
        const float sin_w = std::sin(omega);
        const float cos_w = std::cos(omega);
        const float h_phase = -std::atan2(a * sin_w, 1.0f - a * cos_w);
        const float tau_lp  = -h_phase / std::max(omega, 1e-5f);

        // Half-period cylindrical pipe delay (inverting bell reflection -> odd harmonics!)
        const float delay_samples = (0.5f * fs / std::max(f_eff, 60.0f)) - tau_lp;
        const float d_out = bore_delay_.read_hermite(delay_samples);

        // Bell reflection LP + inverting open-end reflection
        bell_lp_state_ = (1.0f - a) * d_out + a * bell_lp_state_;
        float p_minus = -refl_gain * bell_lp_state_;

        // Slight register-vent asymmetry inside bore for clarion harmonic richness
        if (reg > 0.01f) {
            p_minus += (0.035f * reg) * (p_minus * p_minus);
        }

        // High-passed breath turbulence (audible air hiss on soft attacks & half-holing)
        const float raw_noise = noise_.next_bipolar();
        const float hp_noise  = raw_noise - 0.65f * breath_hp_state_;
        breath_hp_state_ = raw_noise;
        const float noise_gain = (0.015f + 0.025f * shade) * (0.25f + 0.75f * b);
        const float p_mouth_noisy = p_mouth + hp_noise * noise_gain;

        // Nonlinear single-reed reflection table (stiffness modulated by embouchure bite)
        const float reed_slope  = -0.32f - 0.06f * (bite - 0.5f);
        const float reed_offset =  0.70f + 0.03f * (bite - 0.5f);
        const float delta_p = p_minus - p_mouth_noisy;
        const float reed_r  = clampf(reed_offset + reed_slope * delta_p, -1.0f, 1.0f);
        float p_plus = p_mouth_noisy + delta_p * reed_r;

        // Protect waveguide against runaway energy during extreme jumps
        if (std::fabs(p_plus) > 1.2f) {
            p_plus = 1.2f * std::tanh(p_plus / 1.2f);
        }
        bore_delay_.push(p_plus);

        // Radiated acoustic signal: open bell/tone holes radiate high-passed derivative + bore body
        float rad = (0.58f + 0.12f * reg) * (d_out - bell_lp_state_) + (0.42f - 0.12f * reg) * d_out;

        // Add subtle clarion even-harmonic warmth outside the loop (stable across all registers)
        rad += (0.02f + 0.09f * reg) * (rad * rad);

        // Add slight direct air-jet chiff scaled by breath & half-hole venting
        rad += hp_noise * (0.012f + 0.020f * shade) * b;

        // Expressive dynamic curve: genuine pp softness up to rich ff projection
        const float dyn_gain = (b > 1e-4f) ? (0.12f + 0.98f * std::pow(b, 0.85f)) : 0.0f;
        const float dry = dc_blocker_.process(rad * dyn_gain);

        float body = 0;
        if (tap_count_) {
            history_[history_pos_] = dry;
            for (std::size_t i = 0; i < tap_count_; ++i) {
                body += body_ir_[i] * history_[(history_pos_ - i) % kMaxBodyTaps];
            }
            history_pos_ = (history_pos_ + 1) % kMaxBodyTaps;
        } else {
            body = body_hp_.process(dry);
            body = body_warmth_.process(body);
            body = body_formant1_.process(body);
            body = body_formant2_.process(body);
            body = body_tame_.process(body);
        }

        const float mixed = (dry * (1.0f - cfg_.body_mix) + body * cfg_.body_mix) * (1.65f * cfg_.master_gain);
        out_mono[n] = mixed;
    }
}

void ClarinetSynth::process_block_stereo_interleaved(const ControlState& ctrl,
                                                     float* out_lr,
                                                     std::size_t num_frames) noexcept {
    if (!out_lr || num_frames == 0) return;

    // Render in small fixed-size stack chunks to preserve strictly zero heap allocation
    constexpr std::size_t kChunk = 64;
    std::array<float, kChunk> mono_buf{};

    const float er_l_delay = cfg_.sample_rate * 0.0029f; // ~2.9 ms subtle body reflection
    const float er_r_delay = cfg_.sample_rate * 0.0047f; // ~4.7 ms subtle bell reflection
    const float width = clampf(cfg_.stereo_width, 0.0f, 0.6f);

    std::size_t offset = 0;
    while (offset < num_frames) {
        const std::size_t chunk = std::min(kChunk, num_frames - offset);
        render_unlimited(ctrl, mono_buf.data(), chunk);

        for (std::size_t i = 0; i < chunk; ++i) {
            const float m = mono_buf[i];
            const float er_l = stereo_er_delay_.read_hermite(er_l_delay);
            const float er_r = stereo_er_delay_.read_hermite(er_r_delay);

            stereo_er_delay_.push(m);

            const float l = soft_limit(m + width * 0.22f * er_l - width * 0.10f * er_r);
            const float r = soft_limit(m + width * 0.22f * er_r - width * 0.10f * er_l);

            out_lr[2u * (offset + i) + 0u] = l;
            out_lr[2u * (offset + i) + 1u] = r;
        }
        offset += chunk;
    }
}

} // namespace clarinet_dsp
