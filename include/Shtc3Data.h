#pragma once

#include <stddef.h>
#include <stdint.h>

namespace Shtc3Data {
// SHTC3 datasheet: CRC-8, polynomial 0x31, initial value 0xff, no final XOR.
inline uint8_t crc8(const uint8_t *bytes, size_t count) {
    uint8_t crc = 0xff;
    for (size_t i = 0; i < count; ++i) {
        crc ^= bytes[i];
        for (unsigned bit = 0; bit < 8; ++bit) {
            crc = (crc & 0x80) ? (crc << 1) ^ 0x31 : crc << 1;
        }
    }
    return crc;
}

inline bool validId(const uint8_t *bytes, size_t count) {
    if (!bytes || count != 3 || crc8(bytes, 2) != bytes[2]) return false;
    const uint16_t id = (static_cast<uint16_t>(bytes[0]) << 8) | bytes[1];
    return (id & 0x083f) == 0x0807;
}

inline bool decode(const uint8_t *bytes, size_t count, float &celsius, float &humidity) {
    if (!bytes || count != 6 || crc8(bytes, 2) != bytes[2] ||
        crc8(bytes + 3, 2) != bytes[5]) return false;
    const uint16_t rawTemperature = (static_cast<uint16_t>(bytes[0]) << 8) | bytes[1];
    const uint16_t rawHumidity = (static_cast<uint16_t>(bytes[3]) << 8) | bytes[4];
    celsius = -45.0f + 175.0f * rawTemperature / 65536.0f;
    humidity = 100.0f * rawHumidity / 65536.0f;
    return true;
}
}  // namespace Shtc3Data
