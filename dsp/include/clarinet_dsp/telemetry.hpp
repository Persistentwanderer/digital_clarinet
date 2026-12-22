#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace clarinet_dsp {

/// Matches ESP32-S3 26-channel all-analog sensor front-end (include/config.h).
inline constexpr std::size_t kNumChannels = 26;

enum ChannelIndex : std::size_t {
    CH_BREATH     = 0,  // GPIO1: XGZP6847A 0-10 kPa breath pressure
    CH_BITE       = 1,  // GPIO2: SS49E reed bite Hall sensor (0.5 = neutral)
    // Mux A (C0-C6): 7x QRE1113GR optical tone holes (0.0 = open, 1.0 = sealed)
    CH_HOLE_THUMB = 2,
    CH_HOLE_L1    = 3,
    CH_HOLE_L2    = 4,
    CH_HOLE_L3    = 5,
    CH_HOLE_R1    = 6,
    CH_HOLE_R2    = 7,
    CH_HOLE_R3    = 8,
    // Mux A (C7-C10): 4x RH side trill SS49E Hall keys
    CH_TRILL_1    = 9,
    CH_TRILL_2    = 10,
    CH_TRILL_3    = 11,
    CH_TRILL_4    = 12,
    // Mux A (C11-C15): Register, throat, and sliver SS49E Hall keys
    CH_REGISTER   = 13,
    CH_THROAT_A   = 14,
    CH_THROAT_GS  = 15,
    CH_SLIVER_L   = 16,
    CH_SLIVER_R   = 17,
    // Mux B (C0-C3): LH pinky cluster
    CH_LP_E_B     = 18,
    CH_LP_FS_CS   = 19,
    CH_LP_F_C     = 20,
    CH_LP_GS_DS   = 21,
    // Mux B (C4-C7): RH pinky cluster
    CH_RP_E_B     = 22,
    CH_RP_FS_CS   = 23,
    CH_RP_F_C     = 24,
    CH_RP_GS_DS   = 25
};

inline constexpr std::uint8_t kPacketMagic   = 0xB2;
inline constexpr std::uint8_t kPacketVersion = 0x01;
inline constexpr std::uint8_t kNoNote        = 0xFF;

/// Canonical packed little-endian Mode B telemetry frame (118 bytes raw -> <= 120 bytes COBS + 0x00).
/// At 2 Mbps UART (10 bits/byte), worst-case frame time is 600.0 us (60% of a 1 kHz slot).
struct ModeBFrame {
    std::uint8_t  magic        = kPacketMagic;
    std::uint8_t  version      = kPacketVersion;
    std::uint16_t seq          = 0;
    std::uint32_t timestamp_us = 0;
    std::array<float, kNumChannels> ch{};
    std::uint8_t  midi_note    = 60;     // 0..127, or 0xFF when silent
    std::uint8_t  flags        = 0;      // bit0=breath_on, bit1=reg, bit2=overblow, bit3=sleep
    std::int16_t  pitch_bend   = 0;      // Signed 14-bit offset (-8192..+8191)
    std::uint16_t crc16        = 0;      // CRC-16/CCITT-FALSE over bytes [0..115]
};

inline constexpr std::size_t kRawFrameBytes =
    1 + 1 + 2 + 4 + (kNumChannels * 4) + 1 + 1 + 2 + 2; // 118 bytes
inline constexpr std::size_t kMaxCobsBytes =
    kRawFrameBytes + (kRawFrameBytes / 254) + 2;        // 120 bytes (119 COBS + 0x00 delim)

/// CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF). Allocation-free, deterministic.
inline std::uint16_t crc16_ccitt(const std::uint8_t* data, std::size_t len) noexcept {
    std::uint16_t crc = 0xFFFFu;
    for (std::size_t i = 0; i < len; ++i) {
        crc ^= static_cast<std::uint16_t>(data[i]) << 8;
        for (int bit = 0; bit < 8; ++bit) {
            if (crc & 0x8000u) {
                crc = static_cast<std::uint16_t>((crc << 1) ^ 0x1021u);
            } else {
                crc = static_cast<std::uint16_t>(crc << 1);
            }
        }
    }
    return crc;
}

namespace detail {
inline void write_u16_le(std::uint8_t* p, std::uint16_t v) noexcept {
    p[0] = static_cast<std::uint8_t>(v & 0xFFu);
    p[1] = static_cast<std::uint8_t>((v >> 8) & 0xFFu);
}
inline void write_u32_le(std::uint8_t* p, std::uint32_t v) noexcept {
    p[0] = static_cast<std::uint8_t>(v & 0xFFu);
    p[1] = static_cast<std::uint8_t>((v >> 8) & 0xFFu);
    p[2] = static_cast<std::uint8_t>((v >> 16) & 0xFFu);
    p[3] = static_cast<std::uint8_t>((v >> 24) & 0xFFu);
}
inline void write_f32_le(std::uint8_t* p, float v) noexcept {
    std::uint32_t u = 0;
    std::memcpy(&u, &v, sizeof(u));
    write_u32_le(p, u);
}
inline std::uint16_t read_u16_le(const std::uint8_t* p) noexcept {
    return static_cast<std::uint16_t>(p[0]) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(p[1]) << 8);
}
inline std::uint32_t read_u32_le(const std::uint8_t* p) noexcept {
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) |
           (static_cast<std::uint32_t>(p[3]) << 24);
}
inline float read_f32_le(const std::uint8_t* p) noexcept {
    const std::uint32_t u = read_u32_le(p);
    float v = 0.0f;
    std::memcpy(&v, &u, sizeof(v));
    return v;
}
} // namespace detail

/// Serialize ModeBFrame into exact little-endian wire layout (118 bytes) and compute CRC-16.
inline void serialize_frame(const ModeBFrame& f, std::array<std::uint8_t, kRawFrameBytes>& out) noexcept {
    std::size_t off = 0;
    out[off++] = f.magic;
    out[off++] = f.version;
    detail::write_u16_le(&out[off], f.seq);          off += 2;
    detail::write_u32_le(&out[off], f.timestamp_us); off += 4;
    for (std::size_t i = 0; i < kNumChannels; ++i) {
        detail::write_f32_le(&out[off], f.ch[i]);
        off += 4;
    }
    out[off++] = f.midi_note;
    out[off++] = f.flags;
    detail::write_u16_le(&out[off], static_cast<std::uint16_t>(f.pitch_bend)); off += 2;
    const std::uint16_t crc = crc16_ccitt(out.data(), off);
    detail::write_u16_le(&out[off], crc);
}

/// Deserialize and verify magic, version, and CRC-16. Returns false on any corruption.
inline bool deserialize_frame(const std::uint8_t* in, std::size_t len, ModeBFrame& out) noexcept {
    if (len != kRawFrameBytes) return false;
    if (in[0] != kPacketMagic || in[1] != kPacketVersion) return false;
    const std::uint16_t expected_crc = crc16_ccitt(in, kRawFrameBytes - 2);
    const std::uint16_t actual_crc   = detail::read_u16_le(in + kRawFrameBytes - 2);
    if (expected_crc != actual_crc) return false;

    std::size_t off = 0;
    out.magic        = in[off++];
    out.version      = in[off++];
    out.seq          = detail::read_u16_le(&in[off]); off += 2;
    out.timestamp_us = detail::read_u32_le(&in[off]); off += 4;
    for (std::size_t i = 0; i < kNumChannels; ++i) {
        // Validate IEEE-754 bits before any fast-math operations on ARM.
        const auto bits = detail::read_u32_le(&in[off]);
        if (bits > 0x3f800000u && bits != 0x80000000u) return false;
        out.ch[i] = detail::read_f32_le(&in[off]);
        off += 4;
    }
    out.midi_note  = in[off++];
    out.flags      = in[off++];
    out.pitch_bend = static_cast<std::int16_t>(detail::read_u16_le(&in[off])); off += 2;
    out.crc16      = actual_crc;
    return true;
}

/// Zero-allocation COBS encoder. Appends trailing 0x00 frame delimiter. Returns total bytes written.
inline std::size_t cobs_encode(const std::uint8_t* src, std::size_t len,
                               std::uint8_t* dst, std::size_t dst_cap) noexcept {
    if (dst_cap < len + (len / 254) + 2) return 0;
    std::size_t code_idx = 0;
    std::size_t write_idx = 1;
    std::uint8_t code = 1;

    for (std::size_t i = 0; i < len; ++i) {
        if (src[i] == 0x00u) {
            dst[code_idx] = code;
            code_idx = write_idx++;
            code = 1;
        } else {
            dst[write_idx++] = src[i];
            if (++code == 0xFFu) {
                dst[code_idx] = code;
                code_idx = write_idx++;
                code = 1;
            }
        }
    }
    dst[code_idx] = code;
    dst[write_idx++] = 0x00u; // Frame delimiter
    return write_idx;
}

/// Zero-allocation COBS decoder (expects payload WITHOUT trailing 0x00). Returns decoded len or 0 on error.
inline std::size_t cobs_decode(const std::uint8_t* src, std::size_t len,
                               std::uint8_t* dst, std::size_t dst_cap) noexcept {
    if (len == 0) return 0;
    std::size_t read_idx = 0;
    std::size_t write_idx = 0;

    while (read_idx < len) {
        const std::uint8_t code = src[read_idx++];
        if (code == 0x00u) return 0; // Unexpected delimiter inside payload
        const std::size_t copy_len = static_cast<std::size_t>(code - 1);
        if (read_idx + copy_len > len) return 0;
        if (write_idx + copy_len > dst_cap) return 0;
        for (std::size_t i = 0; i < copy_len; ++i) {
            if (src[read_idx] == 0x00u) return 0;
            dst[write_idx++] = src[read_idx++];
        }
        if (code < 0xFFu && read_idx < len) {
            if (write_idx >= dst_cap) return 0;
            dst[write_idx++] = 0x00u;
        }
    }
    return write_idx;
}

/// Stateful streaming COBS receiver for UART1 / USB serial byte streams (zero heap allocation).
class CobsFrameReceiver {
public:
    void reset() noexcept { pos_ = 0; overflow_ = false; }

    /// Push one incoming byte. Returns true when a valid CRC-checked ModeBFrame is ready in `out`.
    bool push_byte(std::uint8_t byte, ModeBFrame& out) noexcept {
        if (byte == 0x00u) {
            bool ok = false;
            if (!overflow_ && pos_ > 0) {
                std::array<std::uint8_t, kRawFrameBytes> raw{};
                const std::size_t dec_len = cobs_decode(buf_.data(), pos_, raw.data(), raw.size());
                if (dec_len == kRawFrameBytes) {
                    ok = deserialize_frame(raw.data(), dec_len, out);
                }
            }
            pos_ = 0;
            overflow_ = false;
            return ok;
        }
        if (pos_ < buf_.size()) {
            buf_[pos_++] = byte;
        } else {
            overflow_ = true;
        }
        return false;
    }

private:
    std::array<std::uint8_t, kMaxCobsBytes> buf_{};
    std::size_t pos_ = 0;
    bool overflow_ = false;
};

/// Encode a ModeBFrame directly into a COBS+0x00 wire buffer.
inline std::size_t encode_mode_b_packet(const ModeBFrame& f,
                                        std::array<std::uint8_t, kMaxCobsBytes>& wire) noexcept {
    std::array<std::uint8_t, kRawFrameBytes> raw{};
    serialize_frame(f, raw);
    return cobs_encode(raw.data(), raw.size(), wire.data(), wire.size());
}

} // namespace clarinet_dsp
