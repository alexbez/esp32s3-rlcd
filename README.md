# ESP32-S3 4.2-inch RLCD showcase

PlatformIO + Arduino demonstration for the **Waveshare ESP32-S3-RLCD-4.2 /
4.2B monochrome, non-touch board**: ST7305, 300×400 pixels, ESP32-S3-WROOM-1-N16R8
(16 MB flash, 8 MB octal PSRAM).

Not for ST7306 black/white/red panels or other boards with different wiring.
No Wi-Fi credentials, external images, battery, or SD card are required.
The board's sensor, RTC, wireless, SD, and audio peripherals are not exercised:
this project focuses on display capabilities.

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

The eight pages cycle every ten seconds:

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
6. **Inversion:** controller polarity switches every two seconds.
7. **Animation:** bouncing ball and scrolling sine wave with previous-frame draw
   and SPI transfer times.
8. **Partial updates:** after the first full frame, only a 240×160 rectangle is
   transferred. Native orientation is enforced. The selected area is aligned to
   both U8g2's 8-pixel tiles and the controller's 12-pixel column groups.

The panel is reflective and **has no backlight**. Use ambient light. It is an LCD,
not an e-paper panel; no e-paper cleaning waveform is required.

The default target is 20 software transfers/second, subject to rendering and SPI
overhead. Serial `transfer-FPS` measures host updates, **not** measured panel scan
rate or optical response time. The vendor's SPI bus setting is 24 MHz.

## Controls

- **KEY (GPIO18):** next page.
- **BOOT (GPIO0):** toggle automatic page cycling.
- Serial **`n` / `p`:** next / previous page.
- Serial **`1`–`8`:** select a page.
- Serial **space:** toggle automatic cycling.
- Serial **`r`:** rotate the normal pages by 90°. On the dedicated rotation or
  partial-update page, this switches to the typography page first.
- Serial **`i`:** toggle base display polarity.
- Serial **`b`:** blank the display for three seconds, then restore it.
- Serial **`h` / `?`:** print help.

Disabling automatic cycling keeps animations running and restarts the selected
page's animation timeline. Newline/carriage-return characters are ignored.
Blanking uses display off/on, **not controller sleep or ESP32 deep sleep**; no
power-saving measurements are claimed.

## Files and configuration

- `platformio.ini`: pinned platform/library, N16R8 memory settings, native USB.
- `include/BoardConfig.h`: GPIO assignments, page/frame/debounce/blank timing.
- `include/DemoMath.h`: framebuffer geometry, dithering, animation bounds.
- `src/main.cpp`: pages, debounced inputs, serial controls, timing.
- `lib/ST7305/`: local vendor adapter, license, and source/modification notice.
- `test/test_demo_math.cpp`: portable assertions for geometry and graphic helpers.

Display wiring: SCK **11**, MOSI **12**, DC **5**, CS **40**, RESET **41**.
No MISO or backlight pin is used. The framebuffer occupies 15,200 bytes because
U8g2 pads each native row to 304 pixels; only 300 columns are visible.

## Validation

Build firmware with `pio run`. Run the portable helper tests on macOS/Linux:

```sh
c++ -std=c++11 -Wall -Wextra -Werror -Iinclude test/test_demo_math.cpp -o /tmp/rlcd-demo-tests
/tmp/rlcd-demo-tests
```

Passing tests check all seventeen dither coverages and their periodicity,
bouncing-coordinate bounds, framebuffer dimensions, and partial-window
alignment. They do not validate the SPI signals or optical output.

On the physical board, check all four borders, font polarity, all four rotations,
the unchanged area outside page eight's counter, KEY/BOOT operation, and recovery
after serial `b`. Hardware behavior and visual quality require on-device testing.

## Sources and licenses

This project is licensed under the [Apache License 2.0](LICENSE).

- [Waveshare board documentation](https://docs.waveshare.com/ESP32-S3-RLCD-4.2)
- [Pinned vendor adapter source](https://github.com/waveshareteam/ESP32-S3-RLCD-4.2/tree/f7ba4c49773d4a285491916a797783b82cb8ef6f/examples/arduino/examples/10_U8G2_Test)
- [U8g2](https://github.com/olikraus/u8g2)

The vendor adapter retains its Apache-2.0 license in `lib/ST7305/LICENSE`;
local changes are described in `lib/ST7305/NOTICE`. U8g2 is BSD-2-Clause;
its package includes its own license.
