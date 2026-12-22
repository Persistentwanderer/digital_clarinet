// Feed simulator frames on stdin. The production firmware must accept and
// re-encode every field, including the CRC, byte for byte.
#include "telemetry_cobs.h"
#include <cstdio>

int main() {
  using namespace eclarinet;
  uint8_t input[TelemetryPacket::kMaxEncodedSize], encoded[sizeof input];
  unsigned count = 0;
  while (const size_t n = std::fread(input, 1, sizeof input, stdin)) {
    TelemetryPacket pkt{};
    if (n != sizeof input || !decodeTelemetryFrame(input, n, pkt) ||
        encodeTelemetryFrame(pkt, encoded) != n || std::memcmp(input, encoded, n)) return 1;
    for (float value : pkt.channels) if (!(value >= 0 && value <= 1)) return 1;
    ++count;
  }
  std::printf("Firmware round-trip: %u frames\n", count);
  return count && !std::ferror(stdin) ? 0 : 1;
}
