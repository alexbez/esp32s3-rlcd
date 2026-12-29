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
constexpr int I2cSda = 13;
constexpr int I2cScl = 14;
constexpr int I2sMclk = 16;
constexpr int I2sBclk = 9;
constexpr int I2sWs = 45;
constexpr int I2sDin = 10;
constexpr int I2sDout = 8;
constexpr int SpeakerEnable = 46;
constexpr int SdClk = 38;
constexpr int SdCmd = 21;
constexpr int SdData = 39;
constexpr uint32_t RecordRate = 16000;
constexpr uint32_t RecordSeconds = 10;
constexpr uint16_t RecordChannels = 2;
constexpr int SpeakerVolume = 95;  // Codec volume 0..100; lower for quieter playback.
constexpr float MicGainDb = 40.0f;  // Requested dB; ES7210 driver caps at 37.5 dB.
constexpr uint8_t EnvironmentAddress = 0x70;
constexpr uint32_t EnvironmentIntervalMs = 2000;
constexpr uint32_t PageMs = 10000;
constexpr uint32_t FrameMs = 50;
constexpr uint32_t DebounceMs = 30;
constexpr uint32_t BlankMs = 3000;
}  // namespace Board
