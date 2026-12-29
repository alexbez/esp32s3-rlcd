#pragma once

#include "Wav.h"

#include <math.h>

namespace RecordingPlayback {
struct Analysis {
    uint64_t energy[2] = {0, 0};
    uint64_t mixedEnergy = 0;
    uint16_t peak[2] = {0, 0};
    uint8_t channel = 0;
    uint16_t gainQ8 = 256;
};

// Analyze stereo PCM once. Pick one channel for the whole recording to avoid
// phase cancellation and switching artifacts; never modify the saved stereo PCM.
inline Analysis analyze(const uint8_t *pcm, size_t frames, uint8_t maxGain) {
    Analysis result;
    for (size_t i = 0; i < frames; ++i) {
        const int16_t left = Wav::sample(pcm + i * 4);
        const int16_t right = Wav::sample(pcm + i * 4 + 2);
        const int16_t samples[] = {left, right};
        for (unsigned channel = 0; channel < 2; ++channel) {
            const int32_t value = samples[channel];
            const uint32_t magnitude = value < 0 ? -value : value;
            if (magnitude > result.peak[channel]) result.peak[channel] = magnitude;
            result.energy[channel] += magnitude * magnitude;
        }
        const int32_t mixed = Wav::mix(left, right);
        result.mixedEnergy += static_cast<int64_t>(mixed) * mixed;
    }
    result.channel = result.energy[1] > result.energy[0] ? 1 : 0;
    const uint16_t peak = result.peak[result.channel];
    // A single clipped transient must not prevent boosting otherwise quiet
    // speech. Target RMS 8192, with a capped boost and a playback-only limiter.
    const double rms = frames ? sqrt(static_cast<double>(result.energy[result.channel]) / frames) : 0;
    if (peak > 256 && rms > 128 && rms < 8192 && maxGain > 1) {
        const uint32_t desired = static_cast<uint32_t>(8192.0 * 256 / rms);
        const uint32_t limit = static_cast<uint32_t>(maxGain) * 256;
        result.gainQ8 = desired < limit ? desired : limit;
    }
    return result;
}

inline int16_t softLimit(int32_t value) {
    const int64_t magnitude = value < 0 ? -static_cast<int64_t>(value) : value;
    if (magnitude <= 24576) return static_cast<int16_t>(value);
    // Continuous, monotonic soft knee; asymptotically approach +/-32767 rather
    // than hard-clipping boosted peaks. Wide arithmetic handles INT32_MIN.
    const int64_t excess = magnitude - 24576;
    const int32_t limited = 24576 + excess * 8191 / (excess + 8191);
    return static_cast<int16_t>(value < 0 ? -limited : limited);
}

inline void speakerFrames(const uint8_t *pcm, size_t frames, const Analysis &analysis,
                          int16_t *out) {
    for (size_t i = 0; i < frames; ++i) {
        int32_t value = static_cast<int32_t>(
            Wav::sample(pcm + i * 4 + analysis.channel * 2)) * analysis.gainQ8 / 256;
        const int16_t output = analysis.gainQ8 > 256 ? softLimit(value) :
                              static_cast<int16_t>(value);
        out[i * 2] = out[i * 2 + 1] = output;
    }
}
}  // namespace RecordingPlayback
