#include "RecordingPlayback.h"

#include <assert.h>
#include <stdio.h>
#include <vector>

std::vector<uint8_t> stereo(int16_t left, int16_t right, size_t frames = 16) {
    std::vector<uint8_t> pcm(frames * 4);
    for (size_t i = 0; i < frames; ++i) {
        Wav::put16(pcm.data() + i * 4, static_cast<uint16_t>(i % 2 ? -left : left));
        Wav::put16(pcm.data() + i * 4 + 2, static_cast<uint16_t>(i % 2 ? -right : right));
    }
    return pcm;
}

int main() {
    const auto empty = RecordingPlayback::analyze(nullptr, 0, 4);
    assert(empty.channel == 0 && empty.gainQ8 == 256);
    for (int16_t level : {int16_t(0), int16_t(1), int16_t(256)}) {
        const auto pcm = stereo(level, level);
        const auto result = RecordingPlayback::analyze(pcm.data(), pcm.size() / 4, 4);
        assert(result.gainQ8 == 256);  // Do not amplify silence/low-level noise.
    }
    {
        auto pcm = stereo(1000, -1000);
        const auto original = pcm;
        const auto result = RecordingPlayback::analyze(pcm.data(), pcm.size() / 4, 4);
        assert(result.energy[0] == result.energy[1] && result.mixedEnergy == 0);
        assert(result.channel == 0 && result.gainQ8 == 1024);
        int16_t out[32];
        RecordingPlayback::speakerFrames(pcm.data(), 16, result, out);
        for (unsigned i = 0; i < 32; i += 2) {
            assert(out[i] == (i / 2 % 2 ? -4000 : 4000));
            assert(out[i] == out[i + 1]);
        }
        assert(pcm == original);  // Saved WAV data must remain unmodified.
    }
    {
        const auto pcm = stereo(300, 3000);
        const auto result = RecordingPlayback::analyze(pcm.data(), 16, 4);
        assert(result.channel == 1 && result.gainQ8 > 256 && result.gainQ8 < 1024);
        int16_t out[32];
        RecordingPlayback::speakerFrames(pcm.data(), 16, result, out);
        assert(out[0] > 8100 && out[0] <= 8192);
        assert(out[2] == -out[0]);
        assert(RecordingPlayback::analyze(pcm.data(), 16, 1).gainQ8 == 256);
        assert(RecordingPlayback::analyze(pcm.data(), 16, 0).gainQ8 == 256);
    }
    {
        // Full-scale extremes must not overflow analysis or receive a boost.
        uint8_t pcm[4];
        Wav::put16(pcm, 0x8000);
        Wav::put16(pcm + 2, 0x7fff);
        auto result = RecordingPlayback::analyze(pcm, 1, 4);
        assert(result.peak[0] == 32768 && result.energy[0] == 1073741824ULL);
        assert(result.gainQ8 == 256 && result.channel == 0);
        int16_t out[2];
        RecordingPlayback::speakerFrames(pcm, 1, result, out);
        assert(out[0] == INT16_MIN && out[1] == INT16_MIN);
        result.gainQ8 = 1024;  // Boosted full-scale samples must use the soft knee.
        RecordingPlayback::speakerFrames(pcm, 1, result, out);
        assert(out[0] < -24576 && out[0] > INT16_MIN);
        result.channel = 1;
        RecordingPlayback::speakerFrames(pcm, 1, result, out);
        assert(out[0] > 24576 && out[0] < INT16_MAX);
    }
    {
        const auto pcm = stereo(30000, -30000, 160000);
        const auto result = RecordingPlayback::analyze(pcm.data(), 160000, 4);
        assert(result.energy[0] == 144000000000000ULL);
        assert(result.gainQ8 == 256 && result.mixedEnergy == 0);
    }
    {
        auto pcm = stereo(1000, 500, 160000);
        Wav::put16(pcm.data(), 0x8000);  // One transient must not suppress speech boost.
        const auto result = RecordingPlayback::analyze(pcm.data(), 160000, 4);
        assert(result.gainQ8 == 1024 && result.peak[0] == 32768);
        int16_t out[4];
        RecordingPlayback::speakerFrames(pcm.data(), 2, result, out);
        assert(out[0] > INT16_MIN && out[0] < -24576);
        assert(out[2] == -4000);
    }
    {
        int16_t previous = INT16_MIN;
        for (int32_t value = -131072; value <= 131072; ++value) {
            const int16_t limited = RecordingPlayback::softLimit(value);
            assert(limited >= previous);
            assert(limited == -RecordingPlayback::softLimit(-value));
            if (value >= -24576 && value <= 24576) assert(limited == value);
            previous = limited;
        }
        assert(RecordingPlayback::softLimit(INT32_MIN) >= -32767);
        assert(RecordingPlayback::softLimit(INT32_MAX) <= 32767);
    }
    puts("PASS: recording selection, bounded RMS gain, transient handling, and soft limiting");
}
