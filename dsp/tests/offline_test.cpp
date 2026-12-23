#include "clarinet_dsp/clarinet_model.hpp"
#include "clarinet_dsp/telemetry.hpp"
#include "clarinet_dsp/wav_writer.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

using namespace clarinet_dsp;

struct SignalStats {
    bool  all_finite = true;
    float peak       = 0.0f;
    float rms        = 0.0f;
};

SignalStats analyze_buffer(const std::vector<float>& buf) {
    SignalStats s{};
    double sum_sq = 0.0;
    for (float x : buf) {
        if (!std::isfinite(x)) {
            s.all_finite = false;
            return s;
        }
        const float ax = std::fabs(x);
        if (ax > s.peak) s.peak = ax;
        sum_sq += static_cast<double>(x) * static_cast<double>(x);
    }
    s.rms = buf.empty() ? 0.0f : static_cast<float>(std::sqrt(sum_sq / static_cast<double>(buf.size())));
    return s;
}

#define CHECK(cond, msg)                                                   \
    do {                                                                   \
        if (!(cond)) {                                                     \
            std::fprintf(stderr, "[FAIL] %s (line %d)\n", (msg), __LINE__);\
            return 1;                                                      \
        }                                                                  \
    } while (0)

int test_tuning() {
    ClarinetSynth synth;
    std::vector<float> audio(24000);
    for (int midi = 50; midi <= 89; ++midi) {
        synth.init();
        ControlState note{};
        note.target_midi = static_cast<float>(midi);
        note.register_key = midi >= 69 ? 1.f : 0.f;
        note.breath = 0.72f;
        synth.process_block_mono(note, audio.data(), audio.size());

        // Measure fundamental phase drift between two 100 ms Hann windows.
        const double hz = 440 * std::exp2((midi - 69) / 12.0);
        const double tau = 2 * std::acos(-1.0);
        auto phase = [&](int start) {
            double re = 0, im = 0;
            for (int i = 0; i < 4800; ++i) {
                const double x = audio[start+i] * (1 - std::cos(tau*i/4800));
                const double angle = tau * hz * (start+i) / 48000;
                re += x * std::cos(angle);
                im -= x * std::sin(angle);
            }
            return std::hypot(re, im) > 10 ? std::atan2(im, re) : NAN;
        };
        const double drift = std::remainder(phase(19200) - phase(14400), tau);
        const double cents = 1200 * std::log2(1 + drift / (tau * 0.1 * hz));
        if (!(std::abs(cents) < 5)) {
            std::fprintf(stderr, "MIDI %d tuning error %.2f cents\n", midi, cents);
            return 1;
        }
    }
    return 0;
}

int test_articulation_and_stereo() {
    ClarinetConfig cfg{};
    cfg.stereo_width = 0;
    ClarinetSynth mono, stereo;
    mono.init(cfg);
    stereo.init(cfg);
    ModeBFrame frame{};
    frame.flags = 1;
    frame.midi_note = 82;
    frame.ch[CH_BREATH] = 0.8f;
    frame.ch[CH_REGISTER] = 1;
    frame.ch[CH_HOLE_R3] = 0.5f;
    const auto note = ClarinetSynth::control_from_mode_b(frame);
    std::vector<float> a(4807), lr(2 * a.size()), replay(a.size());
    mono.process_block_mono(note, a.data(), a.size());
    stereo.process_block_stereo_interleaved(note, lr.data(), a.size());
    CHECK(analyze_buffer(a).peak > 0.01f, "Silent attack");
    for (std::size_t i = 0; i < a.size(); ++i)
        CHECK(a[i] == lr[2*i] && a[i] == lr[2*i+1], "Zero width changed tone");

    auto release = note;
    release.breath = 0;
    frame.midi_note = kNoNote;
    mono.process_block_mono(release, replay.data(), replay.size());
    std::vector<float> tail(a.size());
    stereo.process_block_mono(ClarinetSynth::control_from_mode_b(frame), tail.data(), tail.size());
    CHECK(tail == replay, "No-note sentinel retuned release");

    mono.reset();
    mono.process_block_mono(note, replay.data(), replay.size());
    CHECK(a == replay, "Reset retained previous articulation");
    return 0;
}

int test_body_ir() {
    ClarinetConfig cfg{};
    cfg.body_mix = 1.0f;
    ClarinetSynth direct, delayed;
    direct.init(cfg);
    delayed.init(cfg);
    const float impulse[] = {0, 1};
    CHECK(!direct.set_body_ir(impulse, 1), "Accepted silent impulse");
    CHECK(direct.set_body_ir(impulse + 1, 1), "Unit impulse rejected");
    CHECK(delayed.set_body_ir(impulse, 2), "Delay impulse rejected");
    ControlState ctrl{};
    ctrl.breath = 0.7f;
    std::vector<float> a(5000), b(5000);
    direct.process_block_mono(ctrl, a.data(), a.size());
    delayed.process_block_mono(ctrl, b.data(), b.size());
    CHECK(analyze_buffer(a).peak > 0.01f, "IR output is silent");
    for (std::size_t i = 1; i < a.size(); ++i)
        CHECK(a[i - 1] == b[i], "IR delay mismatch");
    return 0;
}

int test_control_bridge() {
    AtomicControlBridge bridge;
    ControlState ctrl{};
    ctrl.breath = 0.75f;
    bridge.publish(ctrl);
    CHECK(bridge.consume().breath == 0.75f, "First control update lost");
    CHECK(bridge.consume().breath == 0.75f, "Control reverted between updates");
    ctrl.breath = 0.5f;
    bridge.publish(ctrl);
    ctrl.breath = 0.0f;
    bridge.publish(ctrl);
    CHECK(bridge.consume().breath == 0.0f, "Release lost during burst");
    CHECK(bridge.consume().breath == 0.0f, "Stale breath after release");
    return 0;
}

int test_cobs_and_crc() {
    CHECK(kRawFrameBytes == 118u, "Canonical Mode B raw size must be 118 bytes");
    CHECK(kMaxCobsBytes == 120u, "Canonical Mode B max COBS size must be 120 bytes");
    CHECK(kPacketMagic == 0xB2u, "Canonical Mode B magic must be 0xB2");
    const std::uint8_t check_vec[] = "123456789";
    CHECK(crc16_ccitt(check_vec, 9u) == 0x29B1u, "CRC-16/CCITT-FALSE check vector mismatch");

    ModeBFrame tx{};
    tx.seq = 42;
    tx.timestamp_us = 1234567u;
    tx.midi_note = 62;
    tx.flags = 0x03u;
    tx.pitch_bend = -1234; // Signed 14-bit offset (-8192..+8191)
    for (std::size_t i = 0; i < kNumChannels; ++i) {
        // Include exact 0.0f bytes to stress COBS zero-stuffing
        tx.ch[i] = (i % 3 == 0) ? 0.0f : (static_cast<float>(i) / 25.0f);
    }
    tx.ch[CH_BREATH] = 0.72f;
    tx.ch[CH_BITE]   = 0.55f;

    std::array<std::uint8_t, kMaxCobsBytes> wire{};
    const std::size_t wire_len = encode_mode_b_packet(tx, wire);
    CHECK(wire_len > kRawFrameBytes && wire_len <= kMaxCobsBytes, "COBS length bounds");
    CHECK(wire[wire_len - 1] == 0x00u, "COBS trailing 0x00 delimiter");
    for (std::size_t i = 0; i + 1 < wire_len; ++i) {
        CHECK(wire[i] != 0x00u, "COBS payload contains no 0x00");
    }

    // Streaming decode round-trip
    CobsFrameReceiver rx;
    ModeBFrame out{};
    bool got = false;
    for (std::size_t i = 0; i < wire_len; ++i) {
        const bool r = rx.push_byte(wire[i], out);
        if (i + 1 < wire_len) CHECK(!r, "Premature frame decode");
        else got = r;
    }
    CHECK(got, "COBS streaming decode succeeded");
    CHECK(out.seq == tx.seq && out.midi_note == tx.midi_note, "Header round-trip");
    CHECK(out.flags == tx.flags, "Flags round-trip");
    CHECK(out.pitch_bend == tx.pitch_bend, "Pitch bend round-trip");
    CHECK(std::fabs(out.ch[CH_BREATH] - tx.ch[CH_BREATH]) < 1e-6f, "Float channel round-trip");

    ControlState direct{};
    direct.target_midi = 50;
    direct.register_key = 1;
    CHECK(direct.sounding_midi(50) == 69, "Register must overblow a twelfth");
    ModeBFrame resolved{};
    resolved.midi_note = 69;
    resolved.ch[CH_BITE] = 1;
    resolved.flags = 3;
    resolved.pitch_bend = 4096;
    auto control = ClarinetSynth::control_from_mode_b(resolved);
    CHECK(std::fabs(control.sounding_midi(50) - 70) < 0.001f, "Firmware bend counted twice");
    std::array<std::uint8_t, kRawFrameBytes> invalid{};
    resolved.ch[CH_BREATH] = NAN;
    serialize_frame(resolved, invalid);
    CHECK(!deserialize_frame(invalid.data(), invalid.size(), resolved), "Nonfinite control accepted");

    // Single-bit corruption MUST be rejected by CRC-16
    wire[12] ^= 0x01u;
    if (wire[12] == 0x00u) wire[12] = 0x02u;
    rx.reset();
    bool bad_accepted = false;
    for (std::size_t i = 0; i < wire_len; ++i) {
        if (rx.push_byte(wire[i], out)) bad_accepted = true;
    }
    CHECK(!bad_accepted, "Corrupted COBS packet rejected by CRC-16");

    std::printf("[PASS] COBS + CRC-16 round-trip & corruption test (wire=%zu bytes, %.2f ms @ 2Mbps)\n",
                wire_len, (static_cast<double>(wire_len) * 10.0) / 2000.0);
    return 0;
}

int render_and_check_phrase(const std::string& name,
                            const std::string& out_dir,
                            const std::vector<ControlState>& timeline_per_block,
                            std::size_t block_size) {
    ClarinetSynth synth;
    ClarinetConfig cfg{};
    cfg.sample_rate = 48000.0f;
    synth.init(cfg);

    const std::size_t total_frames = timeline_per_block.size() * block_size;
    std::vector<float> stereo(total_frames * 2u, 0.0f);

    for (std::size_t b = 0; b < timeline_per_block.size(); ++b) {
        synth.process_block_stereo_interleaved(
            timeline_per_block[b],
            stereo.data() + (b * block_size * 2u),
            block_size);
    }

    const SignalStats st = analyze_buffer(stereo);
    CHECK(st.all_finite, ("Non-finite sample (NaN/Inf) in " + name).c_str());
    CHECK(st.peak <= std::pow(10.0f, -0.5f / 20.0f), ("Peak exceeded -0.5 dBFS ceiling in " + name).c_str());
    CHECK(st.rms > 0.02f, ("Unexpectedly silent render in " + name).c_str());

    const std::string wav_path = out_dir + "/" + name + ".wav";
    CHECK(write_wav_24bit(wav_path, stereo.data(), total_frames, 48000u, 2u),
          ("Failed to write " + wav_path).c_str());

    const float peak_db = 20.0f * std::log10(std::max(st.peak, 1e-9f));
    std::printf("[PASS] %-24s | peak=%6.2f dBFS | rms=%.3f | wrote %s\n",
                name.c_str(), peak_db, st.rms, wav_path.c_str());
    return 0;
}

int benchmark_cpu(std::size_t block_size) {
    ClarinetSynth synth;
    ClarinetConfig cfg{};
    cfg.sample_rate = 48000.0f;
    synth.init(cfg);

    ControlState ctrl{};
    ctrl.breath = 0.72f;
    ctrl.bite = 0.55f;
    ctrl.target_midi = 62.0f;
    ctrl.half_hole_shade = 0.25f;
    ctrl.register_key = 1.0f;

    std::vector<float> out(block_size * 2u, 0.0f);
    // Warm up
    for (int i = 0; i < 64; ++i) {
        synth.process_block_stereo_interleaved(ctrl, out.data(), block_size);
    }

    constexpr int kIters = 10000;
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < kIters; ++i) {
        ctrl.pitch_bend_semi = 0.05f * std::sin(static_cast<float>(i) * 0.01f);
        synth.process_block_stereo_interleaved(ctrl, out.data(), block_size);
    }
    const auto t1 = std::chrono::steady_clock::now();

    const double total_us = std::chrono::duration<double, std::micro>(t1 - t0).count();
    const double us_per_block = total_us / static_cast<double>(kIters);
    const double budget_us = (static_cast<double>(block_size) / 48000.0) * 1e6;
    const double cpu_pct = (us_per_block / budget_us) * 100.0;

    std::printf("[PERF] block=%2zu frames (budget %6.1f us) -> %5.2f us/block (%.2f%% CPU on host)\n",
                block_size, budget_us, us_per_block, cpu_pct);
    CHECK(cpu_pct < 50.0, "Host CPU usage unexpectedly high");
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    const std::string out_dir = (argc > 1) ? argv[1] : ".";

    if (test_tuning() != 0) return 1;
    if (test_articulation_and_stereo() != 0) return 1;
    if (test_body_ir() != 0) return 1;
    if (test_control_bridge() != 0) return 1;
    if (test_cobs_and_crc() != 0) return 1;

    constexpr std::size_t kBlock = 64; // 1.333 ms/block at 48 kHz

    // 1. Chromatic scale across chalumeau -> clarion -> altissimo (D3 .. C6)
    {
        std::vector<ControlState> tl;
        for (int midi = 50; midi <= 84; ++midi) {
            for (int b = 0; b < 150; ++b) { // 200 ms/note
                ControlState c{};
                c.target_midi  = static_cast<float>(midi);
                c.breath       = (b < 135) ? 0.72f : 0.0f;
                c.bite         = 0.50f;
                c.register_key = (midi >= 69) ? 1.0f : 0.0f;
                tl.push_back(c);
            }
        }
        if (render_and_check_phrase("01_chromatic_registers", out_dir, tl, kBlock) != 0) return 1;
    }

    // 2. Continuous optical half-hole glissando (C4 -> D4 with shading sweep)
    {
        std::vector<ControlState> tl;
        constexpr int kBlocks = 900; // 1.2 s
        for (int b = 0; b < kBlocks; ++b) {
            const float u = static_cast<float>(b) / static_cast<float>(kBlocks);
            ControlState c{};
            c.target_midi     = 60.0f;
            c.pitch_bend_semi = 2.0f * u; // Smooth 2-semitone optical slide
            c.half_hole_shade = std::sin(kPi * u);
            c.breath          = (u < 0.92f) ? 0.68f : 0.0f;
            c.bite            = 0.50f;
            tl.push_back(c);
        }
        if (render_and_check_phrase("02_halfhole_glissando", out_dir, tl, kBlock) != 0) return 1;
    }

    // 3. SS49E reed-bite pitch bend & embouchure vibrato (A4 clarion)
    {
        std::vector<ControlState> tl;
        constexpr int kBlocks = 900; // 1.2 s
        for (int b = 0; b < kBlocks; ++b) {
            const float u = static_cast<float>(b) / static_cast<float>(kBlocks);
            ControlState c{};
            c.target_midi  = 69.0f;
            c.register_key = 1.0f;
            c.breath       = (u < 0.92f) ? (0.35f + 0.50f * std::sin(kPi * u)) : 0.0f;
            c.bite         = 0.50f + 0.40f * std::sin(5.5f * kTwoPi * u);
            tl.push_back(c);
        }
        if (render_and_check_phrase("03_reed_bite_vibrato", out_dir, tl, kBlock) != 0) return 1;
    }

    // 4. Rapid RH side-trill toggle (Bb4 <-> C5 at 12 Hz)
    {
        std::vector<ControlState> tl;
        constexpr int kBlocks = 750; // 1.0 s
        for (int b = 0; b < kBlocks; ++b) {
            const bool tr = ((b / 31) % 2) == 1; // ~41 ms per toggle (~12 Hz trill)
            ControlState c{};
            c.target_midi  = tr ? 72.0f : 70.0f;
            c.register_key = 1.0f;
            c.trill_bright = tr ? 1.0f : 0.0f;
            c.breath       = (b < 700) ? 0.74f : 0.0f;
            c.bite         = 0.52f;
            tl.push_back(c);
        }
        if (render_and_check_phrase("04_rapid_side_trill", out_dir, tl, kBlock) != 0) return 1;
    }

    if (benchmark_cpu(32) != 0) return 1;
    if (benchmark_cpu(64) != 0) return 1;

    std::printf("ALL DSP OFFLINE TESTS PASSED.\n");
    return 0;
}
