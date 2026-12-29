#include "EnvironmentSensor.h"
#include "BoardConfig.h"
#include "Shtc3Data.h"

#include <Arduino.h>
#include <driver/i2c.h>

namespace EnvironmentSensor {
namespace {
constexpr i2c_port_t Port = I2C_NUM_0;
constexpr uint16_t Wake = 0x3517;
constexpr uint16_t ReadId = 0xefc8;
constexpr uint16_t Measure = 0x7866;  // Normal mode, temperature first, no stretch.
constexpr uint16_t Sleep = 0xb098;
Reading latest;
uint32_t lastAttempt = 0;
bool requested = true;

class MeasurementBus {
    bool installed = false;
public:
    ~MeasurementBus() {
        if (installed) i2c_driver_delete(Port);
    }
    esp_err_t begin() {
        i2c_config_t config{};
        config.mode = I2C_MODE_MASTER;
        config.sda_io_num = Board::I2cSda;
        config.scl_io_num = Board::I2cScl;
        config.sda_pullup_en = GPIO_PULLUP_ENABLE;
        config.scl_pullup_en = GPIO_PULLUP_ENABLE;
        config.master.clk_speed = 100000;
        esp_err_t err = i2c_param_config(Port, &config);
        if (err != ESP_OK) return err;
        err = i2c_driver_install(Port, config.mode, 0, 0, 0);
        installed = err == ESP_OK;
        return err;
    }
    esp_err_t command(uint16_t value) {
        const uint8_t bytes[] = {static_cast<uint8_t>(value >> 8), static_cast<uint8_t>(value)};
        return i2c_master_write_to_device(Port, Board::EnvironmentAddress, bytes,
                                          sizeof(bytes), pdMS_TO_TICKS(100));
    }
    esp_err_t read(uint8_t *bytes, size_t count) {
        return i2c_master_read_from_device(Port, Board::EnvironmentAddress,
                                           bytes, count, pdMS_TO_TICKS(100));
    }
};

bool fail(const char *message, int code = 0) {
    latest.valid = false;
    snprintf(latest.error, sizeof(latest.error), "%s", message);
    Serial.printf("SHTC3: %s (code %d)\n", message, code);
    return false;
}

bool measure() {
    MeasurementBus bus;
    esp_err_t err = bus.begin();
    if (err != ESP_OK) return fail("Cannot initialize sensor I2C", err);
    err = bus.command(Wake);
    if (err != ESP_OK) return fail("SHTC3 unavailable at I2C 0x70", err);
    delay(1);  // Wake-up needs at least 240 us.
    uint8_t id[3];
    err = bus.command(ReadId);
    if (err == ESP_OK) err = bus.read(id, sizeof(id));
    if (err != ESP_OK || !Shtc3Data::validId(id, sizeof(id))) {
        bus.command(Sleep);
        return fail("SHTC3 ID/read checksum error", err);
    }
    uint8_t bytes[6];
    err = bus.command(Measure);
    if (err == ESP_OK) {
        delay(20);  // Bounded normal-mode conversion wait; no polling loop.
        err = bus.read(bytes, sizeof(bytes));
    }
    const esp_err_t sleepError = bus.command(Sleep);
    if (err != ESP_OK) return fail("SHTC3 measurement read failed", err);
    if (!Shtc3Data::decode(bytes, sizeof(bytes), latest.celsius, latest.humidity)) {
        return fail("SHTC3 measurement checksum error");
    }
    if (sleepError != ESP_OK) return fail("SHTC3 sleep command failed", sleepError);
    latest.valid = true;
    latest.sampledAt = millis();
    latest.error[0] = '\0';
    Serial.printf("SHTC3: temperature=%.2f C humidity=%.2f %%RH\n",
                  latest.celsius, latest.humidity);
    return true;
}
}  // namespace

void update(uint32_t now, bool audioRunning) {
    // The main loop cannot start audio halfway through this synchronous read.
    // Audio marks itself idle only after uninstalling its own I2C driver.
    latest.paused = audioRunning;
    if (audioRunning) return;
    if (!requested && now - lastAttempt < Board::EnvironmentIntervalMs) return;
    lastAttempt = now;
    requested = false;
    measure();  // RAII releases I2C before another main-loop audio command.
}

void requestRead() {
    requested = true;
}

const Reading &reading() {
    return latest;
}
}  // namespace EnvironmentSensor
