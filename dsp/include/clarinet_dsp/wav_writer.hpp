#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <string>

namespace clarinet_dsp {

/// Minimal 24-bit PCM WAV writer for offline DSP audition & regression tests.
inline bool write_wav_24bit(const std::string& path,
                            const float* samples,
                            std::size_t num_frames,
                            std::uint32_t sample_rate = 48000,
                            std::uint16_t num_channels = 1) {
    std::ofstream ofs(path, std::ios::binary);
    if (!ofs) return false;

    const std::uint16_t bits_per_sample = 24;
    const std::uint16_t block_align     = static_cast<std::uint16_t>(num_channels * (bits_per_sample / 8));
    const std::uint32_t byte_rate       = sample_rate * block_align;
    const std::uint32_t data_bytes      = static_cast<std::uint32_t>(num_frames * block_align);
    const std::uint32_t riff_size       = 36u + data_bytes;

    auto write_u16 = [&](std::uint16_t v) {
        const char b[2] = {
            static_cast<char>(v & 0xFFu),
            static_cast<char>((v >> 8) & 0xFFu)
        };
        ofs.write(b, 2);
    };
    auto write_u32 = [&](std::uint32_t v) {
        const char b[4] = {
            static_cast<char>(v & 0xFFu),
            static_cast<char>((v >> 8) & 0xFFu),
            static_cast<char>((v >> 16) & 0xFFu),
            static_cast<char>((v >> 24) & 0xFFu)
        };
        ofs.write(b, 4);
    };

    ofs.write("RIFF", 4);
    write_u32(riff_size);
    ofs.write("WAVE", 4);
    ofs.write("fmt ", 4);
    write_u32(16u);
    write_u16(1u); // PCM
    write_u16(num_channels);
    write_u32(sample_rate);
    write_u32(byte_rate);
    write_u16(block_align);
    write_u16(bits_per_sample);
    ofs.write("data", 4);
    write_u32(data_bytes);

    const std::size_t total = num_frames * num_channels;
    for (std::size_t i = 0; i < total; ++i) {
        float s = samples[i];
        if (!std::isfinite(s)) s = 0.0f;
        if (s > 1.0f) s = 1.0f;
        if (s < -1.0f) s = -1.0f;
        const std::int32_t q = static_cast<std::int32_t>(std::lrint(s * 8388607.0f));
        const char b[3] = {
            static_cast<char>(q & 0xFF),
            static_cast<char>((q >> 8) & 0xFF),
            static_cast<char>((q >> 16) & 0xFF)
        };
        ofs.write(b, 3);
    }
    return ofs.good();
}

} // namespace clarinet_dsp
