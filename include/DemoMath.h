#pragma once

#include <stdint.h>

namespace DemoMath {
constexpr uint16_t NativeWidth = 300;
constexpr uint16_t NativeHeight = 400;
constexpr uint16_t TileColumns = (NativeWidth + 7) / 8;
constexpr uint16_t TileRows = NativeHeight / 8;
constexpr uint32_t BufferBytes = TileColumns * TileRows * 8;

// All 17 coverage levels are simulated with spatial dithering, not real gray.
inline bool ditherPixel(unsigned x, unsigned y, unsigned level) {
    static constexpr uint8_t bayer[4][4] = {
        {0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}
    };
    return bayer[y & 3][x & 3] < level;
}

inline int bounce(uint32_t tick, int travel) {
    if (travel <= 0) return 0;
    const uint32_t phase = tick % (2U * static_cast<uint32_t>(travel));
    return phase <= static_cast<uint32_t>(travel) ? phase : 2 * travel - phase;
}

struct TileArea {
    uint8_t x;
    uint8_t y;
    uint8_t width;
    uint8_t height;
};

// A tile-aligned native-orientation rectangle, safely inside 300 x 400.
constexpr TileArea PartialArea{3, 12, 30, 20};
static_assert(BufferBytes == 15200, "U8g2 rows include four padding columns");
static_assert((PartialArea.x + PartialArea.width) * 8 <= NativeWidth,
              "Partial update exceeds visible width");
static_assert((PartialArea.y + PartialArea.height) * 8 <= NativeHeight,
              "Partial update exceeds visible height");
}  // namespace DemoMath
