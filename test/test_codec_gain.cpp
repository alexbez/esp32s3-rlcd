#include "CodecGain.h"

#include <assert.h>
#include <stdio.h>

int main() {
    const float expected[] = {
        0, 3, 6, 9, 12, 15, 18, 21, 24, 27, 30, 33, 34.5f, 36, 37.5f
    };
    // Check every raw byte: upper control bits must never affect gain.
    for (unsigned raw = 0; raw <= 255; ++raw) {
        float db = -999;
        const unsigned code = raw & 0x0f;
        const bool valid = CodecGain::decode(static_cast<uint8_t>(raw), db);
        if (code == 15) {
            assert(!valid);
            assert(db == -999);
        } else {
            assert(valid);
            assert(db == expected[code]);
        }
    }
    puts("PASS: ES7210 gain decoding, control-bit masking, and reserved codes");
}
