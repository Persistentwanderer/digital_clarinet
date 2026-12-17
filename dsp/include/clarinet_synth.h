#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "clarinet_body_ir.h"
#include "clarinet_tables.h"

namespace clarinet_dsp {

constexpr float kPi = 3.14159265358979323846f;

// Unconditionally stable 2-pole TPT (Cytomic) State-Variable Filter
// (bandpass for breath air/chiff, lowpass for half-hole shading)
struct SvfFilter {
  float lp = 0.0f;
  float bp = 0.0f;
  float ic1eq = 0.0f;
  float ic2eq = 0.0f;

  void reset() { lp = bp = ic1eq = ic2eq = 0.0f; }

  // Returns bandpass; lp holds lowpass output
  float process(float in, float cutoff_hz, float q, float sr) {
    const float fc = std::clamp(cutoff_hz, 40.0f, 0.45f * sr);
    const float g = std::tan(kPi * fc / sr);
    const float k = 1.0f / std::max(0.5f, q);
    const float a1 = 1.0f / (1.0f + g * (g + k));
    const float a2 = g * a1;
    const float a3 = g * a2;

    const float v3 = in - ic2eq;
    const float v1 = a1 * ic1eq + a2 * v3;
    const float v2 = ic2eq + a2 * ic1eq + a3 * v3;
    ic1eq = 2.0f * v1 - ic1eq;
    ic2eq = 2.0f * v2 - ic2eq;

    bp = v1;
    lp = v2;
    return bp;
  }
};

// Lightweight stereo Schroeder room tank (fixed buffers, zero heap allocations)
class MiniRoomReverb {
 public:
  void init() {
    for (int i = 0; i < 4; ++i) {
      comb_idx_[i] = 0;
      comb_lp_[i] = 0.0f;
    }
    for (int i = 0; i < 2; ++i) ap_idx_[i] = 0;
    std::fill_n(c0_, kC0, 0.0f);
    std::fill_n(c1_, kC1, 0.0f);
    std::fill_n(c2_, kC2, 0.0f);
    std::fill_n(c3_, kC3, 0.0f);
    std::fill_n(a0_, kA0, 0.0f);
    std::fill_n(a1_, kA1, 0.0f);
  }

  void process(float in, float mix, float& out_l, float& out_r) {
    if (mix <= 0.0001f) {
      out_l = out_r = in;
      return;
    }
    const float y0 = runComb(c0_, kC0, comb_idx_[0], comb_lp_[0], in, 0.78f, 0.35f);
    const float y1 = runComb(c1_, kC1, comb_idx_[1], comb_lp_[1], in, 0.76f, 0.38f);
    const float y2 = runComb(c2_, kC2, comb_idx_[2], comb_lp_[2], in, 0.74f, 0.40f);
    const float y3 = runComb(c3_, kC3, comb_idx_[3], comb_lp_[3], in, 0.72f, 0.42f);

    float wet_l = runAllpass(a0_, kA0, ap_idx_[0], (y0 + y2) * 0.35f, 0.5f);
    float wet_r = runAllpass(a1_, kA1, ap_idx_[1], (y1 + y3) * 0.35f, 0.5f);

    out_l = in * (1.0f - mix * 0.35f) + wet_l * mix;
    out_r = in * (1.0f - mix * 0.35f) + wet_r * mix;
  }

 private:
  static constexpr int kC0 = 1559, kC1 = 1693, kC2 = 1831, kC3 = 1987;
  static constexpr int kA0 = 241,  kA1 = 313;

  static float runComb(float* buf, int len, int& idx, float& lp, float in, float fb, float damp) {
    const float out = buf[idx];
    lp = out * (1.0f - damp) + lp * damp;
    buf[idx] = in + lp * fb;
    if (++idx >= len) idx = 0;
    return out;
  }

  static float runAllpass(float* buf, int len, int& idx, float in, float g) {
    const float delayed = buf[idx];
    const float out = -in * g + delayed;
    buf[idx] = in + delayed * g;
    if (++idx >= len) idx = 0;
    return out;
  }

  float c0_[kC0]{}, c1_[kC1]{}, c2_[kC2]{}, c3_[kC3]{};
  float a0_[kA0]{}, a1_[kA1]{};
  int comb_idx_[4]{}, ap_idx_[2]{};
  float comb_lp_[4]{};
};

class ClarinetSynth {
 public:
  void init(float sample_rate = static_cast<float>(clarinet_assets::kSampleRate)) {
    sr_ = sample_rate;
    clarinet_assets::unpackTablesToSdram();
    breath_filter_.reset();
    chiff_filter_.reset();
    shade_filter_.reset();
    reverb_.init();
    std::fill_n(ir_ring_, clarinet_assets::kBodyIrLength, 0.0f);
    ir_write_ = 0;
    phase_ = 0.0f;
    target_note_ = 60.0f;
    smooth_note_ = 60.0f;
    target_breath_ = 0.0f;
    smooth_breath_ = 0.0f;
    chiff_env_ = 0.0f;
  }

  void setBodyIrMix(float mix) { body_ir_mix_ = std::clamp(mix, 0.0f, 1.0f); }
  void setReverbMix(float mix) { reverb_mix_ = std::clamp(mix, 0.0f, 1.0f); }
  void setBreathNoiseLevel(float lvl) { noise_level_ = std::clamp(lvl, 0.0f, 0.5f); }

  void noteOn(uint8_t midi_note, float velocity = 0.8f) {
    const bool was_silent = (smooth_breath_ < 0.02f);
    target_note_ = static_cast<float>(midi_note);
    if (was_silent) {
      smooth_note_ = target_note_;  // Snap pitch cleanly on fresh attack
      chiff_env_ = std::clamp(velocity, 0.25f, 1.0f);
    } else {
      // Soft legato transition transient
      chiff_env_ = std::max(chiff_env_, 0.20f * velocity);
    }
    note_active_ = true;
  }

  void noteOff(uint8_t midi_note) {
    if (static_cast<int>(std::lround(target_note_)) == static_cast<int>(midi_note)) {
      note_active_ = false;
    }
  }

  void setBreath(float norm_0_to_1) {
    target_breath_ = std::clamp(norm_0_to_1, 0.0f, 1.0f);
  }

  void setPitchBendSemitones(float semitones) {
    pitch_bend_semi_ = std::clamp(semitones, -12.0f, 12.0f);
  }

  // 0.0 = fully open bright tone, 1.0 = heavily shaded / damped half-hole
  void setShading(float norm_0_to_1) {
    shading_ = std::clamp(norm_0_to_1, 0.0f, 1.0f);
  }

  void processSample(float& out_l, float& out_r) {
    // 1. Expressive breath smoothing (fast tongue attack ~7 ms, natural release ~32 ms)
    const float desired_breath = note_active_ ? target_breath_ : 0.0f;
    const float coeff = (desired_breath > smooth_breath_) ? 0.0030f : 0.00065f;
    smooth_breath_ += coeff * (desired_breath - smooth_breath_);

    // Smooth portamento across register/finger changes (~6 ms)
    smooth_note_ += 0.0035f * (target_note_ - smooth_note_);
    const float effective_midi = smooth_note_ + pitch_bend_semi_;
    const float freq_hz = 440.0f * std::pow(2.0f, (effective_midi - 69.0f) / 12.0f);

    // 2. Phase-aligned 2D wavetable lookup: [continuous note] x [pp -> mf -> ff]
    const float tone_raw = sample2DTable(effective_midi, smooth_breath_);

    // Advance oscillator phase
    phase_ += freq_hz / sr_;
    if (phase_ >= 1.0f) phase_ -= std::floor(phase_);

    // 3. Nonlinear reed bloom on loud fortissimo dynamics
    const float drive = 1.0f + 0.85f * smooth_breath_ * smooth_breath_;
    const float tone_driven = std::tanh(tone_raw * drive) / std::tanh(drive);

    // 4. Filtered breath noise (airy on pp, tighter core on ff) + attack chiff burst
    const float white = nextNoise();
    const float air_bp = breath_filter_.process(
        white, std::clamp(freq_hz * 2.2f + 1200.0f, 1400.0f, 4800.0f), 1.6f, sr_);
    const float chiff_bp = chiff_filter_.process(white, 2600.0f, 2.2f, sr_);
    chiff_env_ *= 0.9982f;  // ~12 ms reed-onset transient decay

    const float breath_amp = std::pow(smooth_breath_, 1.35f);
    const float air_gain = noise_level_ * std::sqrt(smooth_breath_) * (1.15f - 0.55f * smooth_breath_);
    float sig = tone_driven * breath_amp + air_bp * air_gain + chiff_bp * chiff_env_ * 0.10f * breath_amp;

    // 5. Shading / partial-venting warmth filter (subtly rolls off highs on half-holes)
    const float shade_cut = 9500.0f - shading_ * 5500.0f;
    shade_filter_.process(sig, shade_cut, 0.72f, sr_);
    sig = shade_filter_.lp;

    // 6. Optional wooden body IR convolution (enable if extracted with --deembed-body)
    // NOTE: On Daisy Seed, replace this direct FIR with arm_rfft_fast_f32 partitioned conv.
    if (body_ir_mix_ > 0.001f) {
      const float conv = runBodyFir(sig);
      sig = sig * (1.0f - body_ir_mix_) + conv * body_ir_mix_;
    }

    // 7. Gentle master trim + stereo room ambience
    sig *= 0.55f;
    reverb_.process(sig, reverb_mix_, out_l, out_r);
  }

 private:
  float sample2DTable(float midi_f, float breath) const {
    using namespace clarinet_assets;
    const float clamped_note = std::clamp(
        midi_f - static_cast<float>(kMinMidiNote), 0.0f, static_cast<float>(kNumNotes - 1));
    const int n0 = static_cast<int>(clamped_note);
    const int n1 = std::min(n0 + 1, kNumNotes - 1);
    const float n_frac = clamped_note - static_cast<float>(n0);

    const float dyn_f = std::clamp(breath, 0.0f, 1.0f) * static_cast<float>(kNumDynamics - 1);
    const int d0 = static_cast<int>(dyn_f);
    const int d1 = std::min(d0 + 1, kNumDynamics - 1);
    const float d_frac = dyn_f - static_cast<float>(d0);

    const float idx_f = phase_ * static_cast<float>(kTableSize);
    const int i0 = static_cast<int>(idx_f) & (kTableSize - 1);
    const int i1 = (i0 + 1) & (kTableSize - 1);
    const float p_frac = idx_f - std::floor(idx_f);

    auto readWave = [&](int n, int d) {
      const float s0 = gWaveFloat[n][d][i0];
      const float s1 = gWaveFloat[n][d][i1];
      return s0 + p_frac * (s1 - s0);
    };

    const float w00 = readWave(n0, d0);
    const float w01 = readWave(n0, d1);
    const float w10 = readWave(n1, d0);
    const float w11 = readWave(n1, d1);

    const float w0 = w00 + d_frac * (w01 - w00);
    const float w1 = w10 + d_frac * (w11 - w10);
    return w0 + n_frac * (w1 - w0);
  }

  float runBodyFir(float in) {
    using namespace clarinet_assets;
    ir_ring_[ir_write_] = in;
    float acc = 0.0f;
    int idx = ir_write_;
    for (int k = 0; k < kBodyIrLength; ++k) {
      acc += ir_ring_[idx] * kBodyIr[k];
      if (--idx < 0) idx = kBodyIrLength - 1;
    }
    if (++ir_write_ >= kBodyIrLength) ir_write_ = 0;
    return acc;
  }

  float nextNoise() {
    rng_ ^= rng_ << 13;
    rng_ ^= rng_ >> 17;
    rng_ ^= rng_ << 5;
    return static_cast<float>(static_cast<int32_t>(rng_)) * 4.65661287e-10f;
  }

  float sr_ = 48000.0f;
  float phase_ = 0.0f;
  bool note_active_ = false;
  float target_note_ = 60.0f;
  float smooth_note_ = 60.0f;
  float target_breath_ = 0.0f;
  float smooth_breath_ = 0.0f;
  float pitch_bend_semi_ = 0.0f;
  float shading_ = 0.0f;
  float chiff_env_ = 0.0f;

  float body_ir_mix_ = 0.0f;   // 0.0 for default wavetables; 1.0 if extracted with --deembed-body
  float reverb_mix_ = 0.18f;
  float noise_level_ = 0.07f;

  uint32_t rng_ = 0x12345678u;
  SvfFilter breath_filter_;
  SvfFilter chiff_filter_;
  SvfFilter shade_filter_;
  MiniRoomReverb reverb_;

  float ir_ring_[clarinet_assets::kBodyIrLength]{};
  int ir_write_ = 0;
};

}  // namespace clarinet_dsp