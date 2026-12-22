#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include "config.h"

namespace eclarinet {

// Canonical Mode B wire format contract (118 B raw packed LE, 120 B max COBS + 0x00):
//   [0]      uint8_t  magic        = 0xB2
//   [1]      uint8_t  version      = 0x01
//   [2..3]   uint16_t seq
//   [4..7]   uint32_t timestamp_us
//   [8..111] float    ch[26]
//   [112]    uint8_t  midi_note    (0..127, or 0xFF when silent)
//   [113]    uint8_t  flags        (bit0=breath_on, bit1=reg, bit2=overblow, bit3=sleep)
//   [114..115] int16_t pitch_bend  (-8192..+8191)
//   [116..117] uint16_t crc16      (CRC-16/CCITT-FALSE over bytes [0..115])
typedef struct __attribute__((packed)) {
  uint8_t  magic;
  uint8_t  version;
  uint16_t seq;
  uint32_t timestamp_us;
  float    ch[NUM_CHANNELS];
  uint8_t  midi_note;
  uint8_t  flags;
  int16_t  pitch_bend;
  uint16_t crc16;
} mode_b_packet_t;

static_assert(sizeof(mode_b_packet_t) == 118, "mode_b_packet_t must be exactly 118 bytes");

namespace ModeBFlag {
constexpr uint8_t BREATH_ON       = 1u << 0;
constexpr uint8_t REGISTER_ACTIVE = 1u << 1;
constexpr uint8_t OVERBLOWN       = 1u << 2;
constexpr uint8_t SLEEPING        = 1u << 3;
}  // namespace ModeBFlag

struct TelemetryPacket {
  static constexpr uint8_t kMagic   = 0xB2;
  static constexpr uint8_t kVersion = 0x01;
  static constexpr uint8_t kNoNote  = 0xFF;
  static constexpr size_t kRawSize        = 118;
  static constexpr size_t kMaxEncodedSize = 120;  // 118 + 1 COBS overhead + 1 0x00 delimiter

  uint16_t seq          = 0;
  uint32_t timestamp_us = 0;
  float channels[NUM_CHANNELS]{};
  uint8_t midi_note     = 67;     // 0..127 or 0xFF when silent
  uint8_t flags         = 0;      // ModeBFlag bitmask
  int16_t pitch_bend    = 0;      // Signed 14-bit offset (-8192..+8191)
};

// CRC-16/CCITT-FALSE (poly=0x1021, init=0xFFFF, xorout=0x0000; "123456789" -> 0x29B1)
inline uint16_t crc16Ccitt(const uint8_t* data, size_t len) {
  uint16_t crc = 0xFFFF;
  for (size_t i = 0; i < len; ++i) {
    crc ^= static_cast<uint16_t>(data[i]) << 8;
    for (int b = 0; b < 8; ++b) {
      if (crc & 0x8000) {
        crc = static_cast<uint16_t>((crc << 1) ^ 0x1021);
      } else {
        crc = static_cast<uint16_t>(crc << 1);
      }
    }
  }
  return crc;
}

inline void writeLE16(uint8_t* dst, uint16_t v) {
  dst[0] = static_cast<uint8_t>(v & 0xFF);
  dst[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
}

inline void writeLE32(uint8_t* dst, uint32_t v) {
  dst[0] = static_cast<uint8_t>(v & 0xFF);
  dst[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
  dst[2] = static_cast<uint8_t>((v >> 16) & 0xFF);
  dst[3] = static_cast<uint8_t>((v >> 24) & 0xFF);
}

inline uint16_t readLE16(const uint8_t* src) {
  return static_cast<uint16_t>(src[0]) | (static_cast<uint16_t>(src[1]) << 8);
}

inline uint32_t readLE32(const uint8_t* src) {
  return static_cast<uint32_t>(src[0]) |
         (static_cast<uint32_t>(src[1]) << 8) |
         (static_cast<uint32_t>(src[2]) << 16) |
         (static_cast<uint32_t>(src[3]) << 24);
}

inline size_t cobsEncode(const uint8_t* input, size_t length, uint8_t* output) {
  size_t read_index = 0;
  size_t write_index = 1;
  size_t code_index = 0;
  uint8_t code = 1;

  while (read_index < length) {
    if (input[read_index] == 0) {
      output[code_index] = code;
      code = 1;
      code_index = write_index++;
      ++read_index;
    } else {
      output[write_index++] = input[read_index++];
      if (++code == 0xFF) {
        output[code_index] = code;
        code = 1;
        code_index = write_index++;
      }
    }
  }
  output[code_index] = code;
  return write_index;
}

// Returns decoded length, or 0 on malformed COBS input.
inline size_t cobsDecode(const uint8_t* input, size_t length, uint8_t* output, size_t out_cap) {
  if (length == 0) return 0;
  size_t read_index = 0;
  size_t write_index = 0;

  while (read_index < length) {
    const uint8_t code = input[read_index];
    if (code == 0 || (read_index + code) > length) {
      return 0;
    }
    ++read_index;
    for (uint8_t i = 1; i < code; ++i) {
      if (write_index >= out_cap) return 0;
      if (input[read_index] == 0) return 0;
      output[write_index++] = input[read_index++];
    }
    if (code < 0xFF && read_index < length) {
      if (write_index >= out_cap) return 0;
      output[write_index++] = 0;
    }
  }
  return write_index;
}

inline size_t serializeTelemetryRaw(const TelemetryPacket& pkt, uint8_t out[TelemetryPacket::kRawSize]) {
  size_t idx = 0;
  out[idx++] = TelemetryPacket::kMagic;
  out[idx++] = TelemetryPacket::kVersion;
  writeLE16(&out[idx], pkt.seq);
  idx += 2;
  writeLE32(&out[idx], pkt.timestamp_us);
  idx += 4;
  for (uint8_t i = 0; i < NUM_CHANNELS; ++i) {
    uint32_t bits = 0;
    std::memcpy(&bits, &pkt.channels[i], sizeof(bits));
    writeLE32(&out[idx], bits);
    idx += 4;
  }
  out[idx++] = pkt.midi_note;
  out[idx++] = pkt.flags;
  writeLE16(&out[idx], static_cast<uint16_t>(pkt.pitch_bend));
  idx += 2;

  const uint16_t crc = crc16Ccitt(out, idx);
  writeLE16(&out[idx], crc);
  idx += 2;
  return idx;
}

inline bool deserializeTelemetryRaw(const uint8_t* raw, size_t len, TelemetryPacket& out) {
  if (len != TelemetryPacket::kRawSize) return false;
  if (raw[0] != TelemetryPacket::kMagic || raw[1] != TelemetryPacket::kVersion) return false;

  const size_t crc_offset = TelemetryPacket::kRawSize - 2;
  const uint16_t expected = crc16Ccitt(raw, crc_offset);
  const uint16_t actual = readLE16(&raw[crc_offset]);
  if (expected != actual) return false;

  size_t idx = 2;
  out.seq = readLE16(&raw[idx]);
  idx += 2;
  out.timestamp_us = readLE32(&raw[idx]);
  idx += 4;
  for (uint8_t i = 0; i < NUM_CHANNELS; ++i) {
    const uint32_t bits = readLE32(&raw[idx]);
    std::memcpy(&out.channels[i], &bits, sizeof(bits));
    idx += 4;
  }
  out.midi_note = raw[idx++];
  out.flags = raw[idx++];
  out.pitch_bend = static_cast<int16_t>(readLE16(&raw[idx]));
  return true;
}

// Encodes packet + trailing 0x00 frame delimiter into out_frame.
// Returns total wire byte count (including 0x00 delimiter).
inline size_t encodeTelemetryFrame(const TelemetryPacket& pkt,
                                   uint8_t out_frame[TelemetryPacket::kMaxEncodedSize]) {
  uint8_t raw[TelemetryPacket::kRawSize];
  const size_t raw_len = serializeTelemetryRaw(pkt, raw);
  const size_t enc_len = cobsEncode(raw, raw_len, out_frame);
  out_frame[enc_len] = 0x00;
  return enc_len + 1;
}

// Decodes a COBS frame (with or without trailing 0x00 delimiter).
inline bool decodeTelemetryFrame(const uint8_t* frame, size_t len, TelemetryPacket& out) {
  if (len > 0 && frame[len - 1] == 0x00) {
    --len;
  }
  uint8_t raw[TelemetryPacket::kRawSize];
  const size_t raw_len = cobsDecode(frame, len, raw, sizeof(raw));
  return deserializeTelemetryRaw(raw, raw_len, out);
}

}  // namespace eclarinet
