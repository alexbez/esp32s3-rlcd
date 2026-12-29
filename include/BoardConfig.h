#pragma once

#include <stdint.h>

namespace Board {
constexpr int Sck = 11;
constexpr int Mosi = 12;
constexpr int Dc = 5;
constexpr int Cs = 40;
constexpr int Reset = 41;
constexpr int Key = 18;
constexpr int Boot = 0;
constexpr uint32_t PageMs = 10000;
constexpr uint32_t FrameMs = 50;
constexpr uint32_t DebounceMs = 30;
constexpr uint32_t BlankMs = 3000;
}  // namespace Board
