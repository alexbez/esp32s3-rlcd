#include <assert.h>
#include <stdint.h>
#include "DemoMath.h"

int main() {
    using namespace DemoMath;
    assert(TileColumns == 38 && TileRows == 50 && BufferBytes == 15200);
    for (unsigned level = 0; level <= 16; ++level) {
        unsigned count = 0;
        for (unsigned y = 0; y < 4; ++y) {
            for (unsigned x = 0; x < 4; ++x) {
                count += ditherPixel(x, y, level);
                assert(ditherPixel(x, y, level) == ditherPixel(x + 4, y + 4, level));
            }
        }
        assert(count == level);
    }
    for (int travel = 0; travel < 400; ++travel) {
        for (uint32_t tick = 0; tick < 2000; ++tick) {
            assert(bounce(tick, travel) >= 0);
            assert(bounce(tick, travel) <= travel);
        }
        assert(bounce(0, travel) == 0);
        assert(bounce(travel, travel) == travel);
    }
    assert(bounce(UINT32_MAX, 277) >= 0 && bounce(UINT32_MAX, 277) <= 277);
    // A 240 x 160 partial rectangle sends 4,800 bytes vs 15,000 visible
    // bytes for a full screen. Its x bounds align to controller 12-pixel groups.
    assert(PartialArea.x * 8 % 12 == 0);
    assert(PartialArea.width * 8 % 12 == 0);
    assert(PartialArea.width * PartialArea.height * 8 == 4800);
    return 0;
}
