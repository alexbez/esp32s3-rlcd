#pragma once

#include <stdint.h>

namespace CodecGain {
// ES7210 registers 0x43..0x46 encode PGA gain in bits 3:0.
// The upper bits, including microphone selection in bit 4, are not gain.
inline bool decode(uint8_t value, float &db) {
    const uint8_t code = value & 0x0f;
    if (code == 0x0f) return false;  // Reserved, not a valid gain.
    db = code <= 11 ? code * 3.0f : 34.5f + (code - 12) * 1.5f;
    return true;
}
}  // namespace CodecGain
