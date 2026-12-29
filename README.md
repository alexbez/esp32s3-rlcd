# ESP32-S3 4.2-inch RLCD showcase

PlatformIO + Arduino demonstration for the **Waveshare ESP32-S3-RLCD-4.2 /
4.2B monochrome, non-touch board**: ST7305, 300×400 pixels, ESP32-S3-WROOM-1-N16R8
(16 MB flash, 8 MB octal PSRAM).

Not for ST7306 black/white/red panels or other boards with different wiring.
No Wi-Fi credentials, external images, or battery are required.
The display demos work without an SD card; the KEY-activated microphone/speaker
test uses SD when present and offers RAM-only capture/playback otherwise.
The onboard SHTC3 provides a live temperature/humidity page. RTC and wireless
peripherals are not exercised.

## Hardware documentation

See the official [Waveshare ESP32-S3-RLCD-4.2 hardware documentation](https://docs.waveshare.com/ESP32-S3-RLCD-4.2)
for the board pinout, schematics, specifications, and vendor examples.

The ESP32-S3 and display are integrated on the same board, so no display wiring
is required. Power and program it through USB-C, and use good ambient light:
the reflective screen has no backlight.

## Setup

### Prerequisites

- Waveshare ESP32-S3-RLCD-4.2 / 4.2B monochrome, non-touch board.
- USB-C cable that supports data, not just charging.
- [Visual Studio Code](https://code.visualstudio.com/) with the
  [PlatformIO IDE extension](https://platformio.org/install/ide?install=vscode),
  or [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html)
  for command-line use.
- Git to clone the project, or download and extract its ZIP from GitHub.
- Internet access on the first build to download the pinned toolchain and libraries.

### Get the project

```sh
git clone https://github.com/alexbez/esp32s3-rlcd.git
cd esp32s3-rlcd
```

In VS Code, open this folder in PlatformIO and select the `waveshare_rlcd`
environment. Connect the board, then use **Build**, **Upload**, and
**Serial Monitor** from the PlatformIO toolbar. For command-line use, follow the
commands below from the project folder. PlatformIO installs dependencies
automatically; no separate Arduino IDE or manual library installation is needed.

## Build and run

Open this folder in the PlatformIO IDE, or install PlatformIO Core and run:

```sh
pio run
pio run --target upload
pio device monitor
```

Connect the board's USB-C port with a data-capable cable. Uploading replaces its
current application; download the vendor factory firmware first if you want to
restore it later. The project does not upload automatically.

If automatic port detection fails:

```sh
pio device list
pio run --target upload --upload-port /dev/cu.usbmodemYOUR_DEVICE
pio device monitor --port /dev/cu.usbmodemYOUR_DEVICE --baud 115200
```

If upload cannot connect, hold BOOT while resetting/power-cycling, then release
BOOT and retry. Reset/power-cycle normally after flashing if necessary. Native
USB may reconnect under a different port name. Do not hold BOOT during normal
startup, because GPIO0 controls the ROM download mode.

The firmware starts without waiting for a serial monitor. The pinned official
PlatformIO Espressif32 platform uses Arduino-ESP32 2.x; the local display adapter
uses compatible SPI/U8g2 APIs rather than requiring the vendor's full Arduino
3.x example bundle.

## Demonstrations

The nine pages cycle every ten seconds:

1. **Pixel test:** outermost pixel border, one-pixel checkerboard, horizontal and
   vertical stripes, and a solid black field.
2. **Typography:** multiple font sizes, Latin UTF-8 accents/degree symbol, large
   digits, and white-on-black text.
3. **Graphics:** lines, rectangles, rounded frames, circles, discs, triangle,
   embedded XBM smiley, and an animated XOR overlay.
4. **Shading:** seventeen coverage levels using a 4×4 Bayer matrix. These are
   spatial patterns, **not native grayscale**; the display is one-bit.
5. **Rotation:** 0°, 90°, 180°, and 270°, with orientation markers. Logical size
   changes between 300×400 and 400×300.
6. **Inversion:** controller polarity switches every two seconds: NORMAL is
   black on white; INVERTED is white on black. Startup uses normal polarity.
7. **Animation:** bouncing ball and scrolling sine wave with previous-frame draw
   and SPI transfer times.
8. **Partial updates:** after the first full frame, only a 240×160 rectangle is
   transferred. Native orientation is enforced. The selected area is aligned to
   both U8g2's 8-pixel tiles and the controller's 12-pixel column groups.
9. **Temperature + humidity:** live onboard SHTC3 readings in °C and % RH,
   refreshed every two seconds, with sample age and sensor-error reporting.

The panel is reflective and **has no backlight**. Use ambient light. It is an LCD,
not an e-paper panel; no e-paper cleaning waveform is required.

The default target is 20 software transfers/second, subject to rendering and SPI
overhead. Serial `transfer-FPS` measures host updates, **not** measured panel scan
rate or optical response time. The vendor's SPI bus setting is 24 MHz.

## Temperature and humidity

The ninth page uses the board's **SHTC3 ambient temperature/humidity sensor** at
I2C address **0x70** on SDA/SCL **GPIO13/14**. It requires no external wiring.
Wait for it in the automatic cycle, navigate with serial `n` / `p`, or send
**`t`** to open it directly. Press **BOOT** to pause page cycling and keep the
readings visible; measurements continue every two seconds while this page is open.

The screen shows Celsius, relative humidity, and the age of the last successful
sample. Failed measurements display placeholders and an error instead of
presenting stale readings as current. Sensor identity and both measurement
checksums are validated; failed reads are retried at the normal refresh interval.
The sensor is put to sleep after each reading. Values are unadjusted ambient
sensor readings, not the ESP32's internal die temperature; board heating and
enclosure airflow can influence the measured temperature.

This sensor and the audio codecs share I2C. Sensor polling waits until the audio
worker has fully released the bus, and each sensor measurement releases its
temporary I2C driver before any new audio test can start. The environmental page
stays in portrait orientation. Serial **`9` remains the audio shortcut**.

## Microphone and speaker test

Connect the supplied **8 Ω / 2 W speaker** to the board's speaker connector.
The onboard ES7210 captures both microphones; the ES8311 drives the speaker.

### Final audio configuration

The defaults in `include/BoardConfig.h` are:

- `SpeakerVolume = 100`: maximum exposed codec volume (range 0–100).
- `MicGainDb = 37.5f`: maximum ES7210 input gain, applied to both microphones.
- `RecordingPlaybackMaxGain = 4`: maximum recorded-audio playback multiplier,
  approximately +12 dB before peak limiting; actual gain depends on the capture.
- `RecordRate = 16000`, `RecordSeconds = 10`, `RecordChannels = 2`:
  ten seconds of stereo, 16-bit PCM.

`src/AudioTest.cpp` explicitly selects **MIC1 | MIC2**, the two physical
microphones on SDOUT1. MIC3 is the speaker echo-reference path and is excluded;
MIC4 is unused. The ES8311's `hw_gain.pa_gain = 6` is amplifier calibration
metadata for the volume mapping, not an extra user-adjustable playback boost.

Lower `SpeakerVolume` for quieter output. Reduce `MicGainDb` if the live meters
show `CLIP`; playback processing cannot undo capture distortion.
Set `RecordingPlaybackMaxGain = 1` to disable the extra playback boost while
keeping stronger-channel selection. Changes require rebuilding and flashing
with `pio run --target upload`; no `platformio.ini` changes are required.

Recorded-audio playback uses the higher-energy input for the whole recording
instead of averaging microphones, avoiding phase cancellation. Quiet recordings
receive up to **4×** playback gain (`RecordingPlaybackMaxGain`), targeting an RMS
level of 8,192/32,768. A soft limiter above ±24,576 compresses boosted peaks
instead of hard-clipping them. Brief full-scale transients do not suppress
boosting of otherwise quiet speech. Already-loud recordings are not boosted;
silence/very-low-level noise (peak ≤256 or RMS ≤128) is left alone.
This does not repair existing capture clipping. The saved stereo WAV is untouched.
Serial logs show both input RMS levels, the old average's RMS, selected input,
playback gain, and the ES8311 DAC volume-register readback.
The RMS target, noise thresholds, and limiter knee are defined in
`include/RecordingPlayback.h`; they affect replay only, not recording data.

### Gain register verification

To verify the hardware gain, send serial **`g`** while the audio worker is idle.
It reads ES7210 registers **0x43–0x46** and prints each raw byte and decoded PGA
gain in dB. MIC1 and MIC2 are marked as recording inputs 1 and 2; MIC3 is the
speaker echo-reference input (not captured), and MIC4 is unused.
Gain code **0x0E** (the low nibble) means **37.5 dB**; code 0x0F is
reserved. Upper control bits are excluded from gain decoding.
The command reports I2C failures rather than inventing register values.

This is a read-only snapshot: it does not initialize/reset the codecs, apply
`MicGainDb`, start recording, or change the current page. Before the first audio
test after power-up, register values may still be defaults. Run an audio test,
wait for completion, then send `g` to inspect the retained gain settings.
Requests during an active test or cleanup are rejected; retry after it finishes.
The command temporarily owns I2C, then releases it before sensor polling resumes.
Readback verifies register settings, not microphone sensitivity or audio quality.

### Running the audio test

1. Insert a **FAT32-formatted microSD card** with at least 1 MB free.
   The firmware never formats the card. Insert it before starting a test, and
   leave it inserted until the test finishes or cancellation completes.
2. Optionally copy a file named **`sound.wav`** to the card's root directory.
3. Click **KEY** to open the audio page and start one test:
   - Mount SD and play `/sound.wav` once if it exists and is supported.
   - Show a three-second preparation countdown.
   - Mute the speaker and record **both microphones for ten seconds**.
   - Save `/recording_0001.wav`, or the next unused number through `9999`.
   - Reopen that saved WAV and play it through the speaker.
4. Watch each microphone's live peak meter while speaking or gently tapping
   near each microphone. `CLIP` indicates a near-full-scale signal. The final
   screen retains each channel's maximum level and the saved filename.
5. Click **KEY** again to cancel/exit to the previous display page.
   After completion, serial **`a` / `9`** starts another test without leaving
   the audio page. Alternatively, exit and press KEY again.

Automatic display cycling is suspended on the audio page; it never starts a
recording. Audio is only captured after KEY or the explicit serial audio command.
KEY cancellation is cooperative between I/O operations; a card operation may
need time to return. The audio page shows "Cancelling..." until cleanup finishes,
then returns to the display demo. Wait for that return before removing the card.
Cancelled/failed partial output files are removed when possible; completed
recordings remain on SD even if subsequent playback is cancelled.

If no card mounts, the screen reports **RAM only**: the same ten-second
microphone recording is played from PSRAM, but **no file is saved**. Exit, insert
a card, and start a new test to retry mounting. A missing or unsupported
`sound.wav` is reported and skipped; microphone capture still proceeds.
Card read/write failures stop the test and display an error.

### WAV format and recording details

`sound.wav` must be ordinary little-endian RIFF/WAVE **uncompressed 16-bit PCM**,
mono or stereo, at **8000, 11025, 12000, 16000, 22050, 24000, 32000, 44100, or
48000 Hz**. MP3, floating-point WAV, 8/24/32-bit WAV, and WAVE_FORMAT_EXTENSIBLE
are not supported. Optional metadata chunks and odd-sized padded chunks are
handled; malformed/truncated files are rejected. Individual WAV files must be
smaller than 2 GB.

Recordings are **16 kHz, 16-bit, two-channel PCM**, 160,000 stereo frames:
640,000 audio bytes plus a 44-byte WAV header (**640,044 bytes** total).
Capture uses a 640 KB PSRAM buffer before writing to SD, avoiding card-write
latency during capture. No recording or existing `/sound.wav` is overwritten.
Both recorded channels are preserved in the WAV. Recorded-audio playback selects
the higher-energy input and applies the bounded playback gain described above,
then duplicates mono into both I2S slots for the single speaker. External
`sound.wav` files still use an ordinary stereo-to-mono average with no extra gain.
The two physical microphones connect to ES7210 MIC1/MIC2 and are captured from
SDOUT1 in standard stereo I2S mode. Both inputs are explicitly enabled.
MIC3 is wired to the speaker echo-reference circuit, not a microphone; it is
not selected for this recording test. Selecting MIC1/MIC3 would leave the
second physical microphone disabled.

Audio runs in a separate worker task, with I2S timeouts and synchronized UI
snapshots. Codec/I2S resources and the SD mount are released after every test.
Recordings remain local: there is no upload, networking, or background recording.
On sudden power loss, an incomplete WAV may remain; remove it manually.

## Controls

- **KEY (GPIO18):** enter/start audio test; press again to cancel/exit.
- **BOOT (GPIO0):** toggle automatic display cycling (ignored on audio page).
- Serial **`n` / `p`:** next / previous page.
- Serial **`1`–`8`:** select a page.
- Serial **`t`:** select the ninth page (temperature/humidity).
- Serial **`a` / `9`:** enter/start audio test, or retry after completion.
- Serial **`g`:** read/decode ES7210 gain registers (audio worker must be idle).
- Serial **space:** toggle automatic cycling.
- Serial **`r`:** rotate the normal pages by 90°. On the dedicated rotation,
  partial-update, or environmental page, this switches to typography first.
- Serial **`i`:** toggle base display polarity.
- Serial **`b`:** blank the display for three seconds, then restore it.
- Serial **`h` / `?`:** print help.

Selecting a display page with `n`, `p`, `t`, or `1`–`8` cancels any active audio
test. Rotation and display blanking commands are ignored on the audio page.
Disabling automatic cycling keeps animations running and restarts the selected
page's animation timeline. Newline/carriage-return characters are ignored.
Blanking uses display off/on, **not controller sleep or ESP32 deep sleep**; no
power-saving measurements are claimed.

## Files and configuration

- `platformio.ini`: pinned platform/library, N16R8 memory settings, native USB.
- `include/BoardConfig.h`: GPIO assignments, audio volume/gain and recording
  settings, sensor address/interval, page/frame/debounce/blank timing.
- `include/DemoMath.h`: framebuffer geometry, dithering, animation bounds.
- `src/main.cpp`: display/audio pages, debounced inputs, serial controls, timing.
- `src/AudioTest.cpp`: codec setup, SD mount, background recording/playback.
- `include/Wav.h`: portable RIFF validation, WAV headers, speaker downmix.
- `include/AudioTest.h`: audio worker controls and synchronized status.
- `include/CodecGain.h`: portable ES7210 gain-register decoding.
- `include/RecordingPlayback.h`: recorded-audio channel selection and bounded playback gain.
- `src/EnvironmentSensor.cpp`: checked SHTC3 measurements and temporary I2C ownership.
- `include/Shtc3Data.h`: portable sensor identity, checksum, and conversion helpers.
- `lib/ST7305/`: local vendor adapter, license, and source/modification notice.
- `lib/CodecDev/`: required vendor/Espressif audio drivers, license, and notice.
- `test/`: portable assertions for display helpers, WAV handling, sensor data,
  codec gain decoding, and recorded-audio playback processing.

Display wiring: SCK **11**, MOSI **12**, DC **5**, CS **40**, RESET **41**.
No MISO or backlight pin is used. The framebuffer occupies 15,200 bytes because
U8g2 pads each native row to 304 pixels; only 300 columns are visible.

Audio I2C SDA/SCL: **13/14**. I2S MCLK/BCLK/WS/DIN/DOUT: **16/9/45/10/8**.
Amplifier enable: **46**. One-bit SDMMC CLK/CMD/D0: **38/21/39**.

## Validation

Build firmware with `pio run`. Run all portable tests on macOS/Linux with Python 3
and a C++11 compiler:

```sh
python3 test/run_host_tests.py
python3 test/run_host_tests.py --sanitize
```

Passing tests check all seventeen dither coverages and their periodicity,
bouncing-coordinate bounds, framebuffer dimensions, and partial-window
alignment, plus WAV format validation, RIFF bounds, unknown/padded chunks,
malformed files, stereo downmixing, and the ten-second recording size.
SHTC3 tests cover the published CRC vector, sensor identity, conversion endpoints,
and rejection of corrupted or truncated measurements.
Codec gain tests cover every raw register byte, control-bit masking, and the
reserved gain code.
Recording playback tests cover opposite-phase inputs, stronger-channel selection,
silence/noise handling, gain limits, transient peaks, soft limiting, unchanged PCM,
and ten-second energy-accumulator bounds.
They do not validate SPI/I2S signals, optical output, or audible quality.

On the physical board, check all four borders, font polarity, all four rotations,
the unchanged area outside page eight's counter, KEY/BOOT operation, and recovery
after serial `b`. Hardware behavior and visual quality require on-device testing.
For audio, test with/without SD, with/without `sound.wav`, an unsupported WAV,
cancellation in each phase, both microphone meters, saved WAV duration/size,
and listening to initial-file and recorded playback. Check serial logs for
capture byte count and elapsed time. Hardware audio operation is not established
by compilation or host tests alone.
For gain diagnostics, send `g` before and after a completed audio test: expect
MIC1/MIC2 registers 0x43/0x44 to read 0x1E (enabled, 37.5 dB) after the test.
Check busy rejection during recording/playback, I2C error reporting with an
unavailable codec, and continued sensor measurements when `g` is used on the
environmental page.
For the environmental page, check plausible °C/% RH readings, two-second updates,
continued updates with automatic cycling paused, and sensor recovery after
entering/exiting the audio test. Hardware readings require on-device verification.

### Latest on-board audio verification

On the connected board on **2026-12-29**, the final firmware completed a
**640,000-byte capture in 10,002 ms** and RAM playback:

- MIC1/MIC2 registers **0x43/0x44 = 0x1E**: both enabled at **37.5 dB**.
- MIC3/MIC4 registers **0x45/0x46 = 0x00**: not selected.
- Speaker volume **100/100**, with ES8311 DAC register **0x32 = 0xBA** under the
  current hardware-gain calibration.
- Input peaks **24,985 / 32,768**, input RMS **2,282 / 2,109**.
  Playback selected input 1 and applied **3.59×** gain before soft limiting;
  these are measured input levels and the applied multiplier, not an acoustic
  loudness measurement. Input 2 reached full scale, so capture clipping remains
  possible at the maximum microphone gain.
- Busy-command rejection and SHTC3 measurements after audio cleanup passed.
- All five host-test suites passed normally and with ASan/UBSan.

**Remaining limitation:** SD initialization returned `ESP_ERR_TIMEOUT` on this
board, so no WAV was saved in that test. The SD save/reopen playback path has
not been verified on-device with the final processing configuration. Listening
checks are still required for perceived loudness, distortion, and speaker quality.

## Sources and licenses

This project is licensed under the [Apache License 2.0](LICENSE).

- [Waveshare board documentation](https://docs.waveshare.com/ESP32-S3-RLCD-4.2)
- [Waveshare board schematic](https://files.waveshare.com/wiki/ESP32-S3-RLCD-4.2/ESP32-S3-RLCD-4.2-schematic.pdf)
- [Pinned vendor adapter source](https://github.com/waveshareteam/ESP32-S3-RLCD-4.2/tree/f7ba4c49773d4a285491916a797783b82cb8ef6f/examples/arduino/examples/10_U8G2_Test)
- [U8g2](https://github.com/olikraus/u8g2)
- [Pinned vendor audio example](https://github.com/waveshareteam/ESP32-S3-RLCD-4.2/tree/f7ba4c49773d4a285491916a797783b82cb8ef6f/examples/arduino/examples/07_Audio_Test)

The vendor adapter retains its Apache-2.0 license in `lib/ST7305/LICENSE`;
local changes are described in `lib/ST7305/NOTICE`. U8g2 is BSD-2-Clause;
its package includes its own license.
The bundled Espressif audio driver subset is Apache-2.0; see
`lib/CodecDev/LICENSE` and `lib/CodecDev/NOTICE` for attribution and compatibility changes.
