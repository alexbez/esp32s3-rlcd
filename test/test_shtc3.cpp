#include "Shtc3Data.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

void frame(uint8_t (&bytes)[6], uint16_t temperature, uint16_t humidity) {
    bytes[0] = temperature >> 8;
    bytes[1] = temperature;
    bytes[2] = Shtc3Data::crc8(bytes, 2);
    bytes[3] = humidity >> 8;
    bytes[4] = humidity;
    bytes[5] = Shtc3Data::crc8(bytes + 3, 2);
}

int main() {
    // Published Sensirion CRC test vector, independent of generated frames.
    const uint8_t example[] = {0xbe, 0xef};
    assert(Shtc3Data::crc8(example, sizeof(example)) == 0x92);
    assert(Shtc3Data::crc8(nullptr, 0) == 0xff);

    uint8_t id[] = {0x08, 0x07, 0};
    id[2] = Shtc3Data::crc8(id, 2);
    assert(Shtc3Data::validId(id, sizeof(id)));
    id[1] |= 0x40;  // Bits outside the identifying mask must not matter.
    id[2] = Shtc3Data::crc8(id, 2);
    assert(Shtc3Data::validId(id, sizeof(id)));
    id[0] = 0;
    id[2] = Shtc3Data::crc8(id, 2);
    assert(!Shtc3Data::validId(id, sizeof(id)));
    assert(!Shtc3Data::validId(nullptr, 3));
    assert(!Shtc3Data::validId(id, 2));

    uint8_t bytes[6];
    float temperature = -999;
    float humidity = -999;
    frame(bytes, 0, 0);
    assert(Shtc3Data::decode(bytes, sizeof(bytes), temperature, humidity));
    assert(temperature == -45 && humidity == 0);
    frame(bytes, 32768, 32768);
    assert(Shtc3Data::decode(bytes, sizeof(bytes), temperature, humidity));
    assert(temperature == 42.5f && humidity == 50.0f);
    frame(bytes, 65535, 65535);
    assert(Shtc3Data::decode(bytes, sizeof(bytes), temperature, humidity));
    assert(fabsf(temperature - 129.99733f) < 0.0001f);
    assert(fabsf(humidity - 99.99847f) < 0.0001f);
    frame(bytes, 0x6666, 0x8000);
    assert(Shtc3Data::decode(bytes, sizeof(bytes), temperature, humidity));
    assert(fabsf(temperature - 25.0f) < 0.002f && humidity == 50.0f);

    // Neither truncated frames nor corruption may publish partial readings.
    for (size_t length = 0; length < 6; ++length) {
        temperature = humidity = -999;
        assert(!Shtc3Data::decode(bytes, length, temperature, humidity));
        assert(temperature == -999 && humidity == -999);
    }
    assert(!Shtc3Data::decode(nullptr, 6, temperature, humidity));
    for (unsigned bit = 0; bit < 48; ++bit) {
        uint8_t corrupt[6];
        memcpy(corrupt, bytes, sizeof(bytes));
        corrupt[bit / 8] ^= 1U << (bit % 8);
        temperature = humidity = -999;
        assert(!Shtc3Data::decode(corrupt, sizeof(corrupt), temperature, humidity));
        assert(temperature == -999 && humidity == -999);
    }
    puts("PASS: SHTC3 CRC, identity, conversions, bounds, and corrupt frames");
}
