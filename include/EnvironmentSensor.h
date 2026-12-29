#pragma once

#include <stdint.h>

namespace EnvironmentSensor {
struct Reading {
    bool valid = false;
    bool paused = false;
    float celsius = 0;
    float humidity = 0;
    uint32_t sampledAt = 0;
    char error[64] = "";
};

// All functions run on the main loop task. Audio may only be started there too.
// Poll only when audio's running flag is false, which means codec cleanup ended.
void update(uint32_t now, bool audioRunning);
void requestRead();
const Reading &reading();
}  // namespace EnvironmentSensor
