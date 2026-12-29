#pragma once

#include <stdint.h>

namespace AudioTest {
enum class Phase : uint8_t {
    Idle, Starting, PlayingFile, Countdown, Recording, Saving, PlayingRecording,
    Done, Cancelled, Error
};

struct Status {
    Phase phase = Phase::Idle;
    bool running = false;
    bool sdMounted = false;
    bool saved = false;
    uint32_t elapsedMs = 0;
    uint32_t durationMs = 0;
    uint16_t peak[2] = {0, 0};
    uint16_t maxPeak[2] = {0, 0};
    char message[64] = "";
    char note[64] = "";
    char filename[40] = "";
};

bool start();
void cancel();
// Main-loop only: read hardware without initializing codecs; refuses while busy.
void reportGainRegisters();
Status snapshot();
const char *phaseName(Phase phase);
}  // namespace AudioTest
