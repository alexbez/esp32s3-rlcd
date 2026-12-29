#include "AudioTest.h"
#include "BoardConfig.h"
#include "CodecGain.h"
#include "RecordingPlayback.h"
#include "Wav.h"

#include <Arduino.h>
#include <atomic>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <math.h>
#include <memory>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>
#include <driver/i2c.h>
#include <driver/i2s.h>
#include <driver/sdmmc_host.h>
#include <esp_codec_dev.h>
#include <esp_codec_dev_defaults.h>
#include <esp_heap_caps.h>
#include <esp_vfs_fat.h>
#include <sdmmc_cmd.h>

namespace AudioTest {
namespace {
constexpr i2s_port_t AudioPort = I2S_NUM_0;
constexpr i2c_port_t ControlPort = I2C_NUM_0;
constexpr uint32_t RecordBytes = Board::RecordRate * Board::RecordChannels * 2 * Board::RecordSeconds;
constexpr size_t FramesPerBlock = 256;
constexpr size_t CaptureBlock = 4096;
static_assert(RecordBytes == 640000, "Expected ten-second stereo recording");
portMUX_TYPE statusLock = portMUX_INITIALIZER_UNLOCKED;
Status status;
std::atomic<bool> cancelRequested{false};

void phase(Phase value, const char *message, uint32_t duration = 0) {
    portENTER_CRITICAL(&statusLock);
    status.phase = value;
    status.elapsedMs = 0;
    status.durationMs = duration;
    snprintf(status.message, sizeof(status.message), "%s", message);
    portEXIT_CRITICAL(&statusLock);
    Serial.printf("Audio: %s - %s\n", phaseName(value), message);
}

void note(const char *message) {
    portENTER_CRITICAL(&statusLock);
    snprintf(status.note, sizeof(status.note), "%s", message);
    portEXIT_CRITICAL(&statusLock);
    Serial.printf("Audio note: %s\n", message);
}

bool failure(const char *message, int code = 0) {
    Serial.printf("Audio error: %s (code %d)\n", message, code);
    phase(Phase::Error, message);
    return false;
}

void progress(uint32_t elapsed) {
    portENTER_CRITICAL(&statusLock);
    status.elapsedMs = elapsed;
    portEXIT_CRITICAL(&statusLock);
}

bool waitCancelable(uint32_t duration) {
    const uint32_t start = millis();
    while (millis() - start < duration) {
        if (cancelRequested.load()) return false;
        progress(millis() - start);
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    return true;
}

class Hardware {
    bool i2cInstalled = false;
    bool i2sInstalled = false;
    const audio_codec_ctrl_if_t *dacControl = nullptr;
    const audio_codec_ctrl_if_t *adcControl = nullptr;
    const audio_codec_gpio_if_t *gpio = nullptr;
    const audio_codec_data_if_t *data = nullptr;
    const audio_codec_if_t *dac = nullptr;
    const audio_codec_if_t *adc = nullptr;
    esp_codec_dev_handle_t speaker = nullptr;
    esp_codec_dev_handle_t microphones = nullptr;

public:
    ~Hardware() {
        stop();
        if (speaker) esp_codec_dev_delete(speaker);
        if (microphones) esp_codec_dev_delete(microphones);
        if (dac) audio_codec_delete_codec_if(dac);
        if (adc) audio_codec_delete_codec_if(adc);
        if (data) audio_codec_delete_data_if(data);
        if (dacControl) audio_codec_delete_ctrl_if(dacControl);
        if (adcControl) audio_codec_delete_ctrl_if(adcControl);
        if (gpio) audio_codec_delete_gpio_if(gpio);
        if (i2sInstalled) i2s_driver_uninstall(AudioPort);
        if (i2cInstalled) i2c_driver_delete(ControlPort);
        digitalWrite(Board::SpeakerEnable, LOW);
    }

    void stop() {
        digitalWrite(Board::SpeakerEnable, LOW);
        if (speaker) esp_codec_dev_close(speaker);
        if (microphones) esp_codec_dev_close(microphones);
        if (i2sInstalled) i2s_zero_dma_buffer(AudioPort);
    }

    bool begin() {
        pinMode(Board::SpeakerEnable, OUTPUT);
        digitalWrite(Board::SpeakerEnable, LOW);
        i2c_config_t bus{};
        bus.mode = I2C_MODE_MASTER;
        bus.sda_io_num = Board::I2cSda;
        bus.scl_io_num = Board::I2cScl;
        bus.sda_pullup_en = GPIO_PULLUP_ENABLE;
        bus.scl_pullup_en = GPIO_PULLUP_ENABLE;
        bus.master.clk_speed = 100000;
        esp_err_t err = i2c_param_config(ControlPort, &bus);
        if (err != ESP_OK) return failure("I2C configuration failed", err);
        err = i2c_driver_install(ControlPort, bus.mode, 0, 0, 0);
        if (err != ESP_OK) return failure("I2C driver install failed", err);
        i2cInstalled = true;
        // Fail before allocating codec objects if either device is absent.
        for (uint8_t address : {uint8_t(0x18), uint8_t(0x40)}) {
            const auto cmd = i2c_cmd_link_create();
            if (!cmd) return failure("I2C command allocation failed");
            i2c_master_start(cmd);
            i2c_master_write_byte(cmd, address << 1, true);
            i2c_master_stop(cmd);
            err = i2c_master_cmd_begin(ControlPort, cmd, pdMS_TO_TICKS(100));
            i2c_cmd_link_delete(cmd);
            if (err != ESP_OK) return failure(address == 0x18 ? "ES8311 not found" : "ES7210 not found", err);
        }
        i2s_config_t config{};
        config.mode = static_cast<i2s_mode_t>(I2S_MODE_MASTER | I2S_MODE_TX | I2S_MODE_RX);
        config.sample_rate = Board::RecordRate;
        config.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
        config.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
        config.communication_format = I2S_COMM_FORMAT_STAND_I2S;
        config.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
        config.dma_buf_count = 8;
        config.dma_buf_len = 256;
        config.use_apll = true;
        config.tx_desc_auto_clear = true;
        config.mclk_multiple = I2S_MCLK_MULTIPLE_256;
        err = i2s_driver_install(AudioPort, &config, 0, nullptr);
        if (err != ESP_OK) return failure("I2S driver install failed", err);
        i2sInstalled = true;
        i2s_pin_config_t pins{};
        pins.mck_io_num = Board::I2sMclk;
        pins.bck_io_num = Board::I2sBclk;
        pins.ws_io_num = Board::I2sWs;
        pins.data_out_num = Board::I2sDout;
        pins.data_in_num = Board::I2sDin;
        err = i2s_set_pin(AudioPort, &pins);
        if (err != ESP_OK) return failure("I2S pin configuration failed", err);

        audio_codec_i2c_cfg_t control{};
        control.port = ControlPort;
        control.addr = ES8311_CODEC_DEFAULT_ADDR;
        dacControl = audio_codec_new_i2c_ctrl(&control);
        control.addr = ES7210_CODEC_DEFAULT_ADDR;
        adcControl = audio_codec_new_i2c_ctrl(&control);
        gpio = audio_codec_new_gpio();
        audio_codec_i2s_cfg_t transport{};
        transport.port = AudioPort;
        data = audio_codec_new_i2s_data(&transport);
        if (!dacControl || !adcControl || !gpio || !data) return failure("Codec interface allocation failed");

        es8311_codec_cfg_t output{};
        output.ctrl_if = dacControl;
        output.gpio_if = gpio;
        output.codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC;
        output.pa_pin = Board::SpeakerEnable;
        output.use_mclk = true;
        output.hw_gain.pa_gain = 6;
        dac = es8311_codec_new(&output);
        es7210_codec_cfg_t input{};
        input.ctrl_if = adcControl;
        // Both onboard microphones feed SDOUT1 in standard stereo I2S mode.
        // MIC3 is the speaker echo-reference path, not the second microphone.
        input.mic_selected = ES7120_SEL_MIC1 | ES7120_SEL_MIC2;
        adc = es7210_codec_new(&input);
        if (!dac || !adc) return failure("Codec register initialization failed");
        esp_codec_dev_cfg_t device{};
        device.data_if = data;
        device.codec_if = dac;
        device.dev_type = ESP_CODEC_DEV_TYPE_OUT;
        speaker = esp_codec_dev_new(&device);
        device.codec_if = adc;
        device.dev_type = ESP_CODEC_DEV_TYPE_IN;
        microphones = esp_codec_dev_new(&device);
        return (speaker && microphones) || failure("Codec device allocation failed");
    }

    bool configure(bool record, uint32_t rate) {
        stop();
        esp_codec_dev_sample_info_t format{};
        format.sample_rate = rate;
        format.channel = 2;  // Always stereo on the shared I2S bus.
        format.bits_per_sample = 16;
        const auto device = record ? microphones : speaker;
        int err = esp_codec_dev_open(device, &format);
        if (err) return failure("Codec format/open failed", err);
        // The imported device abstraction ignores the data-interface return code:
        // explicitly check the legacy driver's clock configuration too.
        err = i2s_set_clk(AudioPort, rate, I2S_BITS_PER_SAMPLE_16BIT, I2S_CHANNEL_STEREO);
        if (err) return failure("I2S clock change failed", err);
        err = record ? esp_codec_dev_set_in_gain(device, Board::MicGainDb) :
                       esp_codec_dev_set_out_vol(device, Board::SpeakerVolume);
        if (err) return failure("Codec gain/volume failed", err);
        if (!record) {
            int volume = 0;
            err = esp_codec_dev_read_reg(device, 0x32, &volume);
            if (err) return failure("Speaker volume readback failed", err);
            Serial.printf("Audio speaker: volume=%d/100 ES8311 DAC reg=0x%02X\n",
                          Board::SpeakerVolume, volume);
        }
        digitalWrite(Board::SpeakerEnable, record ? LOW : HIGH);
        return true;
    }
};

class Card {
    sdmmc_card_t *card = nullptr;
public:
    ~Card() {
        if (card) esp_vfs_fat_sdcard_unmount("/sdcard", card);
    }
    bool mount() {
        esp_vfs_fat_sdmmc_mount_config_t config{};
        config.format_if_mount_failed = false;
        config.max_files = 4;
        config.allocation_unit_size = 16 * 1024;
        sdmmc_host_t host = SDMMC_HOST_DEFAULT();
        host.max_freq_khz = SDMMC_FREQ_DEFAULT;
        sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
        slot.width = 1;
        slot.clk = static_cast<gpio_num_t>(Board::SdClk);
        slot.cmd = static_cast<gpio_num_t>(Board::SdCmd);
        slot.d0 = static_cast<gpio_num_t>(Board::SdData);
        const esp_err_t err = esp_vfs_fat_sdmmc_mount("/sdcard", &host, &slot, &config, &card);
        if (err != ESP_OK) {
            card = nullptr;
            Serial.printf("Audio SD mount failed: %s\n", esp_err_to_name(err));
            note("No SD mounted: RAM only; use FAT32");
            return false;
        }
        portENTER_CRITICAL(&statusLock);
        status.sdMounted = true;
        portEXIT_CRITICAL(&statusLock);
        return true;
    }
};

struct File {
    FILE *handle = nullptr;
    ~File() { if (handle) fclose(handle); }
    bool readAt(uint32_t offset, void *dest, size_t count) {
        return offset <= LONG_MAX && fseek(handle, offset, SEEK_SET) == 0 &&
               fread(dest, 1, count, handle) == count;
    }
};

bool writeAudio(const void *data, size_t bytes) {
    const auto *source = static_cast<const uint8_t *>(data);
    const uint32_t start = millis();
    while (bytes) {
        if (cancelRequested.load()) return false;
        size_t sent = 0;
        const esp_err_t err = i2s_write(AudioPort, source, bytes, &sent, pdMS_TO_TICKS(100));
        if (err != ESP_OK || sent > bytes || sent % 4) return failure("I2S speaker write failed", err);
        if (sent == 0 && millis() - start > 1500) return failure("I2S speaker stalled");
        bytes -= sent;
        source += sent;
    }
    return true;
}

bool drainSpeaker() {
    // Queue one whole DMA ring of silence so all preceding real samples leave
    // the DAC before stop() mutes the amplifier. Ring: 8 x 256 stereo frames.
    const int16_t silence[FramesPerBlock * 2] = {};
    for (unsigned i = 0; i < 8; ++i) {
        if (!writeAudio(silence, sizeof(silence))) return false;
    }
    return true;
}

bool playFile(Hardware &hardware, const char *path, bool optional,
              const RecordingPlayback::Analysis *recording = nullptr) {
    File file;
    file.handle = fopen(path, "rb");
    if (!file.handle) {
        if (optional) { note("sound.wav absent/unreadable; skipped"); return true; }
        return failure("Cannot reopen saved recording");
    }
    struct stat info{};
    if (fstat(fileno(file.handle), &info) || info.st_size < 0 || info.st_size > LONG_MAX) {
        if (optional) { note("sound.wav size invalid; skipped"); return true; }
        return failure("Invalid recording size");
    }
    Wav::Format format;
    const char *error = nullptr;
    if (!Wav::parse(file, info.st_size, format, error)) {
        if (optional) {
            char message[64];
            snprintf(message, sizeof(message), "sound.wav: %s", error);
            note(message);
            return true;
        }
        return failure(error);
    }
    if (recording && (format.channels != 2 || format.rate != Board::RecordRate ||
                      format.dataBytes != RecordBytes)) {
        return failure("Saved recording format changed");
    }
    if (cancelRequested.load() || !hardware.configure(false, format.rate)) return false;
    const uint32_t bytesPerSecond = format.rate * format.channels * 2;
    phase(optional ? Phase::PlayingFile : Phase::PlayingRecording,
          optional ? "Playing /sound.wav" : "Playing saved stereo recording",
          static_cast<uint64_t>(format.dataBytes) * 1000 / bytesPerSecond);
    uint8_t source[FramesPerBlock * 4];
    int16_t output[FramesPerBlock * 2];
    uint32_t offset = 0;
    while (offset < format.dataBytes) {
        if (cancelRequested.load()) return false;
        const size_t remaining = format.dataBytes - offset;
        const size_t limit = FramesPerBlock * format.channels * 2;
        const size_t bytes = remaining < limit ? remaining : limit;
        if (!file.readAt(format.dataOffset + offset, source, bytes)) return failure("SD playback read failed");
        const size_t frames = bytes / (format.channels * 2);
        if (recording) RecordingPlayback::speakerFrames(source, frames, *recording, output);
        else Wav::speakerFrames(source, frames, format.channels, output);
        if (!writeAudio(output, frames * 4)) return false;
        offset += bytes;
        progress(static_cast<uint64_t>(offset) * 1000 / bytesPerSecond);
    }
    const bool ok = drainSpeaker();
    hardware.stop();
    return ok;
}

void levels(const uint8_t *pcm, size_t bytes) {
    uint16_t peak[2]{};
    for (size_t i = 0; i < bytes / 2; ++i) {
        const int32_t value = Wav::sample(pcm + i * 2);
        const uint16_t magnitude = value < 0 ? -value : value;
        if (magnitude > peak[i % 2]) peak[i % 2] = magnitude;
    }
    portENTER_CRITICAL(&statusLock);
    for (unsigned channel = 0; channel < 2; ++channel) {
        status.peak[channel] = peak[channel];
        if (peak[channel] > status.maxPeak[channel]) status.maxPeak[channel] = peak[channel];
    }
    portEXIT_CRITICAL(&statusLock);
}

bool record(Hardware &hardware, uint8_t *buffer) {
    phase(Phase::Countdown, "Speak after the countdown", 3000);
    if (!waitCancelable(3000) || !hardware.configure(true, Board::RecordRate)) return false;
    // Discard settling audio and any stale RX DMA data from prior playback.
    uint32_t start = millis();
    uint8_t discard[CaptureBlock];
    while (millis() - start < 200) {
        if (cancelRequested.load()) return false;
        size_t received = 0;
        const auto err = i2s_read(AudioPort, discard, sizeof(discard), &received, pdMS_TO_TICKS(100));
        if (err != ESP_OK) return failure("Microphone startup read failed", err);
    }
    phase(Phase::Recording, "Recording both microphones", Board::RecordSeconds * 1000);
    uint32_t offset = 0;
    start = millis();
    uint32_t lastData = start;
    while (offset < RecordBytes) {
        if (cancelRequested.load()) return false;
        size_t received = 0;
        const size_t remaining = RecordBytes - offset;
        const size_t request = remaining < CaptureBlock ? remaining : CaptureBlock;
        const auto err = i2s_read(AudioPort, buffer + offset, request, &received, pdMS_TO_TICKS(100));
        if (err != ESP_OK || received > request || received % 4) return failure("Microphone I2S read failed", err);
        if (received) {
            levels(buffer + offset, received);
            offset += received;
            lastData = millis();
            progress(static_cast<uint64_t>(offset) * 1000 / (Board::RecordRate * 4));
        }
        if (millis() - lastData > 1500 || millis() - start > Board::RecordSeconds * 1000 + 2000) {
            return failure("Microphone capture stalled");
        }
    }
    hardware.stop();  // Stop/mute before any SD writes.
    const auto captured = snapshot();
    Serial.printf("Audio capture: %lu bytes, wall=%lums, peaks=%u/%u\n",
                  static_cast<unsigned long>(offset), static_cast<unsigned long>(millis() - start),
                  captured.maxPeak[0], captured.maxPeak[1]);
    return true;
}

bool saveRecording(const uint8_t *pcm, char (&path)[64]) {
    phase(Phase::Saving, "Saving stereo WAV to SD", RecordBytes);
    int descriptor = -1;
    for (unsigned number = 1; number <= 9999; ++number) {
        if (cancelRequested.load()) return false;
        snprintf(path, sizeof(path), "/sdcard/recording_%04u.wav", number);
        descriptor = open(path, O_WRONLY | O_CREAT | O_EXCL, 0666);
        if (descriptor >= 0) break;
        if (errno != EEXIST) return failure("Cannot create WAV; check SD space");
    }
    if (descriptor < 0) return failure("All recording filenames are in use");
    FILE *file = fdopen(descriptor, "wb");
    if (!file) {
        close(descriptor);
        unlink(path);  // Only our newly created, empty file.
        return failure("SD file stream allocation failed");
    }
    uint8_t header[Wav::HeaderBytes];
    bool ok = Wav::makeHeader(header, RecordBytes, Board::RecordRate, Board::RecordChannels) &&
              fwrite(header, 1, sizeof(header), file) == sizeof(header);
    uint32_t offset = 0;
    while (ok && offset < RecordBytes && !cancelRequested.load()) {
        const size_t remaining = RecordBytes - offset;
        const size_t bytes = remaining < CaptureBlock ? remaining : CaptureBlock;
        ok = fwrite(pcm + offset, 1, bytes, file) == bytes;
        offset += bytes;
        progress(offset);
        vTaskDelay(1);
    }
    ok = ok && !cancelRequested.load() && offset == RecordBytes;
    if (fflush(file) != 0) ok = false;
    if (fsync(fileno(file)) != 0) ok = false;
    if (fclose(file) != 0) ok = false;
    if (!ok) {
        unlink(path);  // Never remove a pre-existing file or /sound.wav.
        if (!cancelRequested.load()) failure("SD WAV write failed; file removed");
        return false;
    }
    portENTER_CRITICAL(&statusLock);
    status.saved = true;
    snprintf(status.filename, sizeof(status.filename), "%s", path + strlen("/sdcard"));
    portEXIT_CRITICAL(&statusLock);
    Serial.printf("Audio saved: %s (%lu bytes)\n", path,
                  static_cast<unsigned long>(RecordBytes + Wav::HeaderBytes));
    return true;
}

bool playMemory(Hardware &hardware, const uint8_t *pcm,
                const RecordingPlayback::Analysis &recording) {
    if (!hardware.configure(false, Board::RecordRate)) return false;
    phase(Phase::PlayingRecording, "RAM playback; no SD file saved", Board::RecordSeconds * 1000);
    int16_t output[FramesPerBlock * 2];
    for (uint32_t offset = 0; offset < RecordBytes;) {
        const uint32_t remaining = RecordBytes - offset;
        const size_t bytes = remaining < sizeof(output) ? remaining : sizeof(output);
        RecordingPlayback::speakerFrames(pcm + offset, bytes / 4, recording, output);
        if (!writeAudio(output, bytes)) return false;
        offset += bytes;
        progress(static_cast<uint64_t>(offset) * 1000 / (Board::RecordRate * 4));
    }
    return drainSpeaker();
}

void sequence() {
    Hardware hardware;
    if (cancelRequested.load() || !hardware.begin()) return;
    Card card;
    const bool haveCard = card.mount();
    if (cancelRequested.load()) return;
    if (haveCard && !playFile(hardware, "/sdcard/sound.wav", true)) return;
    if (cancelRequested.load()) return;
    // Capture in PSRAM to avoid card-write latency dropping microphone samples.
    using Buffer = std::unique_ptr<uint8_t, decltype(&free)>;
    Buffer pcm(static_cast<uint8_t *>(heap_caps_malloc(RecordBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)), &free);
    if (!pcm) { failure("Cannot allocate 640 KB PSRAM buffer"); return; }
    if (!record(hardware, pcm.get())) return;
    if (cancelRequested.load()) return;
    const size_t frames = RecordBytes / 4;
    const auto playback = RecordingPlayback::analyze(pcm.get(), frames, Board::RecordingPlaybackMaxGain);
    Serial.printf("Audio playback analysis: RMS=%u/%u mixRMS=%u; input=%u gain=%.2fx peak=%u\n",
                  static_cast<unsigned>(sqrt(static_cast<double>(playback.energy[0]) / frames)),
                  static_cast<unsigned>(sqrt(static_cast<double>(playback.energy[1]) / frames)),
                  static_cast<unsigned>(sqrt(static_cast<double>(playback.mixedEnergy) / frames)),
                  playback.channel + 1, playback.gainQ8 / 256.0,
                  playback.peak[playback.channel]);
    char playbackNote[64];
    snprintf(playbackNote, sizeof(playbackNote), "Playback input %u, boost %.2fx; stereo kept",
             playback.channel + 1, playback.gainQ8 / 256.0);
    note(playbackNote);
    if (cancelRequested.load()) return;
    if (haveCard) {
        char path[64];
        if (!saveRecording(pcm.get(), path) || !playFile(hardware, path, false, &playback)) return;
    } else if (!playMemory(hardware, pcm.get(), playback)) {
        return;
    }
    if (!cancelRequested.load()) {
        const auto final = snapshot();
        if (!final.maxPeak[0] || !final.maxPeak[1]) note("Silent channel: inspect mic meters");
        phase(Phase::Done, haveCard ? "Saved and played recording" : "RAM test done; no SD file saved",
              Board::RecordSeconds * 1000);
        progress(Board::RecordSeconds * 1000);
    }
}

void worker(void *) {
    sequence();  // Local resource destructors run before deleting the task.
    if (cancelRequested.load()) phase(Phase::Cancelled, "Audio test cancelled");
    portENTER_CRITICAL(&statusLock);
    status.running = false;
    portEXIT_CRITICAL(&statusLock);
    vTaskDelete(nullptr);
}
}  // namespace

Status snapshot() {
    portENTER_CRITICAL(&statusLock);
    const Status copy = status;
    portEXIT_CRITICAL(&statusLock);
    return copy;
}

bool start() {
    portENTER_CRITICAL(&statusLock);
    if (status.running) {
        portEXIT_CRITICAL(&statusLock);
        return false;
    }
    cancelRequested.store(false);
    status = Status{};
    status.running = true;
    status.phase = Phase::Starting;
    snprintf(status.message, sizeof(status.message), "Initializing codecs and SD");
    portEXIT_CRITICAL(&statusLock);
    if (xTaskCreate(worker, "audio-test", 12288, nullptr, 2, nullptr) != pdPASS) {
        failure("Cannot create audio worker");
        portENTER_CRITICAL(&statusLock);
        status.running = false;
        portEXIT_CRITICAL(&statusLock);
        return false;
    }
    return true;
}

void cancel() {
    cancelRequested.store(true);
}

void reportGainRegisters() {
    // Like sensor measurements, this synchronous main-loop operation cannot
    // overlap a new audio start. running stays true through worker teardown.
    if (snapshot().running) {
        Serial.println("Codec gain: audio busy; retry g after completion/cancellation.");
        return;
    }
    i2c_config_t config{};
    config.mode = I2C_MODE_MASTER;
    config.sda_io_num = Board::I2cSda;
    config.scl_io_num = Board::I2cScl;
    config.sda_pullup_en = GPIO_PULLUP_ENABLE;
    config.scl_pullup_en = GPIO_PULLUP_ENABLE;
    config.master.clk_speed = 100000;
    esp_err_t err = i2c_param_config(ControlPort, &config);
    if (err == ESP_OK) err = i2c_driver_install(ControlPort, config.mode, 0, 0, 0);
    if (err != ESP_OK) {
        Serial.printf("Codec gain: I2C setup failed: %s\n", esp_err_to_name(err));
        return;
    }
    // Do not construct Hardware or codec objects: their initialization resets
    // registers and would hide the configuration we are trying to inspect.
    Serial.printf("Codec gain: ES7210 idle readback; configured request=%.1f dB\n",
                  Board::MicGainDb);
    for (uint8_t mic = 0; mic < 4; ++mic) {
        const uint8_t reg = 0x43 + mic;
        uint8_t raw = 0;
        // IDF expects a 7-bit address; the codec library constant is 8-bit.
        err = i2c_master_write_read_device(ControlPort, ES7210_CODEC_DEFAULT_ADDR >> 1,
                                           &reg, 1, &raw, 1, pdMS_TO_TICKS(100));
        if (err != ESP_OK) {
            Serial.printf("Codec gain: MIC%u reg=0x%02X read failed: %s\n",
                          mic + 1, reg, esp_err_to_name(err));
            continue;
        }
        const char *input = mic == 0 ? "recording input 1" :
                            mic == 1 ? "recording input 2" :
                            mic == 2 ? "echo reference; not captured" : "unused input";
        float db = 0;
        if (CodecGain::decode(raw, db)) {
            Serial.printf("Codec gain: MIC%u reg=0x%02X raw=0x%02X gain=%.1f dB (%s)\n",
                          mic + 1, reg, raw, db, input);
        } else {
            Serial.printf("Codec gain: MIC%u reg=0x%02X raw=0x%02X gain=reserved (%s)\n",
                          mic + 1, reg, raw, input);
        }
    }
    err = i2c_driver_delete(ControlPort);
    if (err != ESP_OK) {
        Serial.printf("Codec gain: I2C release failed: %s\n", esp_err_to_name(err));
    }
    Serial.println("Codec gain: readback finished; no gain registers changed.");
}

const char *phaseName(Phase phase) {
    switch (phase) {
        case Phase::Idle: return "Idle";
        case Phase::Starting: return "Starting";
        case Phase::PlayingFile: return "Playing sound.wav";
        case Phase::Countdown: return "Get ready";
        case Phase::Recording: return "Recording";
        case Phase::Saving: return "Saving WAV";
        case Phase::PlayingRecording: return "Playback";
        case Phase::Done: return "Complete";
        case Phase::Cancelled: return "Cancelled";
        case Phase::Error: return "Error";
    }
    return "Unknown";
}
}  // namespace AudioTest
