#pragma once
#include "telemetry_cobs.h"

namespace eclarinet {

// Accept newline-terminated text or 0x00 + COBS(text + CRC16-LE) + 0x00.
// The returned command remains valid until the next byte is received.
class SerialCommand {
 public:
  enum class Result { pending, ready, invalid };

  Result push(uint8_t byte) {
    if (!binary_ && !used_ && byte == 0) {
      binary_ = true;
      return Result::pending;
    }
    if (byte != (binary_ ? 0 : '\n')) {
      if (used_ < sizeof(data_) - 1 && byte != 0) data_[used_++] = byte;
      else overflow_ = true;
      return Result::pending;
    }
    const bool encoded = binary_;
    binary_ = false;
    size_t n = used_;
    used_ = 0;
    if (overflow_) {
      overflow_ = false;
      return Result::invalid;
    }
    if (encoded) {
      // Decoding shrinks each COBS run in place.
      n = cobsDecode(data_, n, data_, sizeof(data_));
      if (n < 3 || readLE16(data_ + n - 2) != crc16Ccitt(data_, n - 2)) return Result::invalid;
      n -= 2;
      if (std::memchr(data_, 0, n)) return Result::invalid;
    }
    data_[n] = 0;
    return Result::ready;
  }

  const char* text() const { return reinterpret_cast<const char*>(data_); }

 private:
  uint8_t data_[132]{};
  size_t used_ = 0;
  bool binary_ = false;
  bool overflow_ = false;
};

}  // namespace eclarinet
