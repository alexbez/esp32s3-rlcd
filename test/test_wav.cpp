#include "Wav.h"
#include "BoardConfig.h"

#include <assert.h>
#include <stdio.h>
#include <vector>

struct MemoryReader {
    const std::vector<uint8_t> &bytes;
    bool readAt(uint32_t offset, void *out, size_t count) {
        assert(offset <= bytes.size());
        assert(count <= bytes.size() - offset);
        memcpy(out, bytes.data() + offset, count);
        return true;
    }
};

std::vector<uint8_t> wav(uint32_t rate = 16000, uint16_t channels = 2) {
    std::vector<uint8_t> bytes(44 + channels * 2 * 16, 0);
    assert(Wav::makeHeader(bytes.data(), bytes.size() - 44, rate, channels));
    return bytes;
}

bool parse(const std::vector<uint8_t> &bytes, Wav::Format *out = nullptr) {
    MemoryReader reader{bytes};
    Wav::Format format;
    const char *error = nullptr;
    const bool ok = Wav::parse(reader, bytes.size(), format, error);
    assert(ok ? error == nullptr : error != nullptr);
    if (ok && out) *out = format;
    return ok;
}

void riffSize(std::vector<uint8_t> &bytes) {
    Wav::put32(bytes.data() + 4, bytes.size() - 8);
}

void roundTrips() {
    for (uint32_t rate : {8000, 11025, 12000, 16000, 22050, 24000, 32000, 44100, 48000}) {
        for (uint16_t channels : {1, 2}) {
            const auto bytes = wav(rate, channels);
            Wav::Format format;
            assert(parse(bytes, &format));
            assert(format.rate == rate && format.channels == channels);
            assert(format.dataOffset == 44 && format.dataBytes == channels * 2U * 16);
        }
    }
    constexpr uint32_t recordBytes = Board::RecordRate * Board::RecordChannels * 2 * Board::RecordSeconds;
    static_assert(recordBytes == 640000, "Ten-second stereo PCM byte count changed");
    std::vector<uint8_t> recording(Wav::HeaderBytes + recordBytes, 0);
    assert(Wav::makeHeader(recording.data(), recordBytes, Board::RecordRate, Board::RecordChannels));
    Wav::Format format;
    assert(parse(recording, &format));
    assert(format.dataBytes / (format.rate * format.channels * 2) == 10);
    assert(recording.size() == 640044);
}

void chunks() {
    auto bytes = wav();
    // An unknown odd-sized chunk before fmt requires an extra padding byte.
    const uint8_t junk[] = {'J', 'U', 'N', 'K', 3, 0, 0, 0, 1, 2, 3, 0};
    bytes.insert(bytes.begin() + 12, junk, junk + sizeof(junk));
    riffSize(bytes);
    Wav::Format format;
    assert(parse(bytes, &format) && format.dataOffset == 56);

    // Unknown chunks after the PCM payload are legal too.
    bytes.insert(bytes.end(), junk, junk + sizeof(junk));
    riffSize(bytes);
    assert(parse(bytes));

    // Data can precede fmt; the parser must seek back to its recorded offset.
    const auto original = wav();
    std::vector<uint8_t> reordered(original.begin(), original.begin() + 12);
    reordered.insert(reordered.end(), original.begin() + 36, original.end());
    reordered.insert(reordered.end(), original.begin() + 12, original.begin() + 36);
    assert(parse(reordered, &format) && format.dataOffset == 20);

    // PCM fmt with additional extension bytes.
    bytes = wav();
    bytes.insert(bytes.begin() + 36, {0, 0});
    Wav::put32(bytes.data() + 16, 18);
    riffSize(bytes);
    assert(parse(bytes, &format) && format.dataOffset == 46);
}

void rejectedInputs() {
    const auto original = wav();
    // Every possible truncation of a valid file must be rejected.
    for (size_t size = 0; size < original.size(); ++size) {
        const std::vector<uint8_t> shortFile(original.begin(), original.begin() + size);
        assert(!parse(shortFile));
    }
    auto bytes = original;
    bytes[0] = 'X';
    assert(!parse(bytes));
    bytes = original;
    bytes[8] = 'X';
    assert(!parse(bytes));
    bytes = original;
    Wav::put32(bytes.data() + 4, UINT32_MAX);
    assert(!parse(bytes));
    bytes = original;
    Wav::put32(bytes.data() + 16, UINT32_MAX);
    assert(!parse(bytes));
    bytes = original;
    Wav::put32(bytes.data() + 40, UINT32_MAX);
    assert(!parse(bytes));
    bytes = original;
    Wav::put32(bytes.data() + 16, 15);
    assert(!parse(bytes));
    bytes = original;
    Wav::put16(bytes.data() + 20, 3);  // Floating-point, not PCM.
    assert(!parse(bytes));
    bytes = original;
    Wav::put16(bytes.data() + 20, 0xfffe);  // WAVE_FORMAT_EXTENSIBLE.
    assert(!parse(bytes));
    bytes = original;
    Wav::put16(bytes.data() + 34, 24);
    assert(!parse(bytes));
    for (uint16_t channels : {0, 3, 65535}) {
        bytes = original;
        Wav::put16(bytes.data() + 22, channels);
        assert(!parse(bytes));
    }
    bytes = original;
    Wav::put32(bytes.data() + 24, 12345);
    assert(!parse(bytes));
    bytes = original;
    Wav::put32(bytes.data() + 28, 1);  // Incorrect byte rate.
    assert(!parse(bytes));
    bytes = original;
    Wav::put16(bytes.data() + 32, 2);  // Incorrect block alignment.
    assert(!parse(bytes));
    bytes = original;
    Wav::put32(bytes.data() + 40, 62);  // Stereo frame truncated.
    bytes.resize(44 + 62);
    riffSize(bytes);
    assert(!parse(bytes));
    bytes = original;
    Wav::put32(bytes.data() + 40, 0);
    bytes.resize(44);
    riffSize(bytes);
    assert(!parse(bytes));
    bytes = original;
    memcpy(bytes.data() + 36, "JUNK", 4);  // No data chunk.
    assert(!parse(bytes));
    bytes = original;
    memcpy(bytes.data() + 12, "JUNK", 4);  // No fmt chunk.
    assert(!parse(bytes));
    bytes = original;
    const uint8_t unpadded[] = {'J', 'U', 'N', 'K', 3, 0, 0, 0, 1, 2, 3};
    bytes.insert(bytes.end(), unpadded, unpadded + sizeof(unpadded));
    riffSize(bytes);
    assert(!parse(bytes));

    bytes = original;
    bytes.insert(bytes.end(), original.begin() + 12, original.begin() + 36);
    riffSize(bytes);  // Duplicate fmt is ambiguous.
    assert(!parse(bytes));
    bytes = original;
    bytes.insert(bytes.end(), original.begin() + 36, original.end());
    riffSize(bytes);  // Duplicate data is ambiguous.
    assert(!parse(bytes));

    uint8_t header[44];
    assert(!Wav::makeHeader(nullptr, 4, 16000, 2));
    assert(!Wav::makeHeader(header, UINT32_MAX, 16000, 2));
    assert(!Wav::makeHeader(header, 3, 16000, 2));
    assert(!Wav::makeHeader(header, 4, 12345, 2));
    assert(!Wav::makeHeader(header, 4, 16000, 0));
}

void samples() {
    assert(Wav::mix(INT16_MAX, INT16_MAX) == INT16_MAX);
    assert(Wav::mix(INT16_MIN, INT16_MIN) == INT16_MIN);
    assert(Wav::mix(20000, -10000) == 5000);
    assert(Wav::mix(INT16_MIN, INT16_MAX) == 0);
    const uint8_t minimum[] = {0x00, 0x80};
    assert(Wav::sample(minimum) == INT16_MIN);
    const uint8_t mono[] = {0xff, 0x7f, 0x00, 0x80};
    int16_t output[4]{};
    Wav::speakerFrames(mono, 2, 1, output);
    assert(output[0] == INT16_MAX && output[1] == INT16_MAX);
    assert(output[2] == INT16_MIN && output[3] == INT16_MIN);
    const uint8_t stereo[] = {0x10, 0x27, 0x30, 0x75, 0xf0, 0xd8, 0x30, 0x75};
    Wav::speakerFrames(stereo, 2, 2, output);
    assert(output[0] == 20000 && output[1] == 20000);
    assert(output[2] == 10000 && output[3] == 10000);
}

void mutations() {
    // Deterministic malformed-input regression pass; the reader asserts that
    // even rejected files never trigger an out-of-bounds read.
    const auto original = wav();
    uint32_t seed = 42;
    for (unsigned trial = 0; trial < 5000; ++trial) {
        auto bytes = original;
        for (unsigned edit = 0; edit < 4; ++edit) {
            seed = seed * 1664525U + 1013904223U;
            const unsigned at = seed % bytes.size();
            seed = seed * 1664525U + 1013904223U;
            bytes[at] = seed >> 24;
        }
        parse(bytes);
    }
}

int main() {
    roundTrips();
    chunks();
    rejectedInputs();
    samples();
    mutations();
    puts("PASS: WAV headers, chunk bounds, formats, downmix, and 10-second size");
}
