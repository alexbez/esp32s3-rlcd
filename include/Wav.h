#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace Wav {
constexpr size_t HeaderBytes = 44;

inline uint16_t u16(const uint8_t *p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

inline uint32_t u32(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

inline void put16(uint8_t *p, uint16_t value) {
    p[0] = value;
    p[1] = value >> 8;
}

inline void put32(uint8_t *p, uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) p[i] = value >> (8 * i);
}

inline bool supportedRate(uint32_t rate) {
    switch (rate) {
        case 8000: case 11025: case 12000: case 16000: case 22050:
        case 24000: case 32000: case 44100: case 48000: return true;
        default: return false;
    }
}

struct Format {
    uint32_t rate = 0;
    uint16_t channels = 0;
    uint32_t dataOffset = 0;
    uint32_t dataBytes = 0;
};

// Reader must provide bool readAt(uint32_t offset, void *dst, size_t count).
// Only bounded, validated offsets are passed to the reader.
template <typename Reader>
bool parse(Reader &reader, uint32_t fileBytes, Format &format, const char *&error) {
    format = Format{};
    error = "Malformed WAV";
    uint8_t header[16];
    if (fileBytes < 12 || !reader.readAt(0, header, 12) ||
        memcmp(header, "RIFF", 4) || memcmp(header + 8, "WAVE", 4)) {
        error = "Not a RIFF/WAVE file";
        return false;
    }
    const uint64_t end = static_cast<uint64_t>(u32(header + 4)) + 8;
    if (end < 12 || end > fileBytes) {
        error = "Truncated RIFF";
        return false;
    }
    bool haveFormat = false;
    bool haveData = false;
    uint32_t offset = 12;
    for (unsigned chunks = 0; offset < end && chunks < 1024; ++chunks) {
        if (end - offset < 8 || !reader.readAt(offset, header, 8)) return false;
        const uint32_t size = u32(header + 4);
        const uint64_t payload = static_cast<uint64_t>(offset) + 8;
        const uint64_t next = payload + size + (size & 1U);
        if (next > end) {
            error = "Truncated WAV chunk";
            return false;
        }
        if (!memcmp(header, "fmt ", 4)) {
            if (haveFormat || size < 16 || !reader.readAt(payload, header, 16)) return false;
            if (u16(header) != 1 || u16(header + 14) != 16) {
                error = "Need PCM 16-bit WAV";
                return false;
            }
            format.channels = u16(header + 2);
            format.rate = u32(header + 4);
            if ((format.channels != 1 && format.channels != 2) || !supportedRate(format.rate)) {
                error = "Unsupported WAV rate/channels";
                return false;
            }
            const uint16_t align = format.channels * 2;
            if (u16(header + 12) != align || u32(header + 8) != format.rate * align) {
                error = "Invalid PCM alignment";
                return false;
            }
            haveFormat = true;
        } else if (!memcmp(header, "data", 4)) {
            if (haveData) return false;
            format.dataOffset = payload;
            format.dataBytes = size;
            haveData = true;
        }
        offset = next;
    }
    if (offset != end || !haveFormat || !haveData || !format.dataBytes) {
        error = "Missing/empty WAV chunks";
        return false;
    }
    if (format.dataBytes % (format.channels * 2)) {
        error = "Incomplete PCM frame";
        return false;
    }
    error = nullptr;
    return true;
}

inline bool makeHeader(uint8_t *out, uint32_t dataBytes, uint32_t rate, uint16_t channels) {
    if (!out || !supportedRate(rate) || (channels != 1 && channels != 2) ||
        dataBytes > UINT32_MAX - 36 || dataBytes % (channels * 2)) return false;
    memcpy(out, "RIFF", 4);
    put32(out + 4, dataBytes + 36);
    memcpy(out + 8, "WAVEfmt ", 8);
    put32(out + 16, 16);
    put16(out + 20, 1);
    put16(out + 22, channels);
    put32(out + 24, rate);
    put32(out + 28, rate * channels * 2);
    put16(out + 32, channels * 2);
    put16(out + 34, 16);
    memcpy(out + 36, "data", 4);
    put32(out + 40, dataBytes);
    return true;
}

inline int16_t sample(const uint8_t *p) {
    const uint16_t value = u16(p);
    return value <= INT16_MAX ? static_cast<int16_t>(value) :
                               static_cast<int16_t>(static_cast<int32_t>(value) - 65536);
}

inline int16_t mix(int16_t left, int16_t right) {
    return (static_cast<int32_t>(left) + right) / 2;
}

// ES8311 drives one speaker: duplicate a mono downmix into both I2S slots.
inline void speakerFrames(const uint8_t *pcm, size_t frames, uint16_t channels, int16_t *out) {
    for (size_t i = 0; i < frames; ++i) {
        const int16_t left = sample(pcm + i * channels * 2);
        const int16_t mono = channels == 1 ? left : mix(left, sample(pcm + i * 4 + 2));
        out[i * 2] = out[i * 2 + 1] = mono;
    }
}
}  // namespace Wav
