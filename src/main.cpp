#include <Arduino.h>
#include <ST7305_U8g2.h>
#include <math.h>

#include "BoardConfig.h"
#include "DemoMath.h"

namespace {
ST7305_U8g2 lcd(Board::Sck, Board::Mosi, Board::Dc, Board::Cs, Board::Reset);
U8G2 *gfx = nullptr;
const u8g2_cb_t *const rotations[] = {U8G2_R0, U8G2_R1, U8G2_R2, U8G2_R3};
const char *const titles[] = {
    "Pixel test", "Typography", "Graphics + bitmap", "Dithered shading",
    "Four rotations", "Display inversion", "Animation + timing", "Partial updates"
};
constexpr uint8_t PageCount = sizeof(titles) / sizeof(titles[0]);
uint8_t page = 0;
uint8_t preferredRotation = 0;
uint8_t activeRotation = 255;
bool autoPlay = true;
bool userInverted = false;
bool activeInverted = false;
bool dirty = true;
bool ready = false;
bool blanked = false;
uint32_t pageStarted = 0;
uint32_t lastFrame = 0;
uint32_t blankStarted = 0;
uint32_t lastLog = 0;
uint32_t transferUs = 0;
uint32_t renderUs = 0;
uint32_t frames = 0;
uint32_t reportFrames = 0;

struct Button {
    int pin;
    explicit Button(int gpio) : pin(gpio) {}
    bool raw = HIGH;
    bool stable = HIGH;
    uint32_t changed = 0;

    bool pressed(uint32_t now) {
        const bool sample = digitalRead(pin);
        if (sample != raw) {
            raw = sample;
            changed = now;
        }
        if (raw != stable && now - changed >= Board::DebounceMs) {
            stable = raw;
            return stable == LOW;
        }
        return false;
    }
};
Button key{Board::Key};
Button boot{Board::Boot};

int width() { return gfx->getDisplayWidth(); }
int height() { return gfx->getDisplayHeight(); }

void text(int x, int y, const char *value) {
    gfx->setFont(u8g2_font_6x10_tf);
    gfx->drawUTF8(x, y, value);
}

void centered(int y, const char *value) {
    const int x = (width() - static_cast<int>(gfx->getUTF8Width(value))) / 2;
    gfx->drawUTF8(x < 0 ? 0 : x, y, value);
}

void chrome() {
    gfx->setDrawColor(1);
    gfx->setFont(u8g2_font_6x10_tf);
    char line[64];
    snprintf(line, sizeof(line), "%u/%u  %s", page + 1, PageCount, titles[page]);
    gfx->drawStr(8, 15, line);
    gfx->drawHLine(8, 22, width() - 16);
    gfx->drawHLine(8, height() - 29, width() - 16);
    snprintf(line, sizeof(line), "KEY next | BOOT auto:%s", autoPlay ? "ON" : "OFF");
    gfx->drawStr(8, height() - 14, line);
}

void selectPage(int target) {
    page = (target + PageCount) % PageCount;
    pageStarted = millis();
    dirty = true;
    Serial.printf("Page %u/%u: %s\n", page + 1, PageCount, titles[page]);
}

void patterns(uint32_t age) {
    const unsigned mode = (age / 2500) % 4;
    const int bottom = height() - 43;
    const char *labels[] = {"1-pixel checkerboard", "1-pixel vertical lines",
                            "1-pixel horizontal lines", "Solid black field"};
    text(12, 43, labels[mode]);
    for (int y = 56; y < bottom; ++y) {
        for (int x = 12; x < width() - 12; ++x) {
            if ((mode == 0 && ((x + y) & 1)) ||
                (mode == 1 && (x & 1)) || (mode == 2 && (y & 1)) || mode == 3) {
                gfx->drawPixel(x, y);
            }
        }
    }
    gfx->drawFrame(0, 0, width(), height());
}

void typography() {
    text(12, 43, "Small text: 0123456789 !?@#");
    gfx->setFont(u8g2_font_6x13_tf);
    gfx->drawUTF8(12, 69, "UTF-8: café 23°C");
    gfx->setFont(u8g2_font_ncenB14_tr);
    gfx->drawStr(12, 104, "Reflective LCD");
    gfx->setFont(u8g2_font_logisoso32_tn);
    centered(158, "12:34");
    gfx->drawBox(12, 178, width() - 24, 30);
    gfx->setDrawColor(0);
    text(22, 198, "White text on black");
    gfx->setDrawColor(1);
    text(12, 236, "Sharp 1-bit text, no backlight");
    text(12, 253, "Fonts are rendered by U8g2");
}

void graphics(uint32_t age) {
    gfx->drawFrame(14, 40, 74, 48);
    gfx->drawRFrame(100, 40, 74, 48, 10);
    gfx->drawBox(188, 40, 74, 48);
    gfx->drawCircle(49, 128, 26);
    gfx->drawDisc(135, 128, 26);
    gfx->drawTriangle(190, 151, 222, 101, 256, 151);
    gfx->drawLine(14, 175, width() - 15, 218);
    gfx->drawLine(14, 218, width() - 15, 175);
    // 16 x 16 XBM, least-significant bit first; generated smiley.
    static const uint8_t smile[] = {
        0xE0, 0x07, 0x18, 0x18, 0x04, 0x20, 0x02, 0x40,
        0x21, 0x84, 0x21, 0x84, 0x01, 0x80, 0x01, 0x80,
        0x11, 0x88, 0x21, 0x84, 0xC2, 0x43, 0x04, 0x20,
        0x18, 0x18, 0xE0, 0x07, 0x00, 0x00, 0x00, 0x00
    };
    gfx->drawXBMP(18, 233, 16, 16, smile);
    text(43, 246, "XBM bitmap + vector shapes");
    // XOR drawing over existing pixels, then restore normal drawing.
    gfx->setDrawColor(2);
    gfx->drawBox(188 + (age / 100) % 30, 48, 22, 32);
    gfx->setDrawColor(1);
}

void shading() {
    text(12, 44, "17 simulated coverage levels");
    const int bandWidth = (width() - 28) / 17;
    for (unsigned level = 0; level <= 16; ++level) {
        const int left = 14 + level * bandWidth;
        for (int y = 58; y < 176; ++y) {
            for (int x = left; x < left + bandWidth; ++x) {
                if (DemoMath::ditherPixel(x, y, level)) gfx->drawPixel(x, y);
            }
        }
    }
    text(14, 194, "White                   Black");
    text(12, 225, "4x4 ordered Bayer dithering");
    text(12, 244, "Panel has BLACK / WHITE only");
}

void rotationPage() {
    char line[48];
    snprintf(line, sizeof(line), "%u degrees: %d x %d",
             activeRotation * 90, width(), height());
    text(12, 46, line);
    gfx->drawFrame(2, 26, width() - 4, height() - 59);
    text(10, 67, "TOP LEFT");
    text(width() - 66, height() - 41, "BOTTOM RT");
    const int cx = width() / 2;
    const int cy = height() / 2;
    gfx->drawLine(cx, cy + 45, cx, cy - 45);
    gfx->drawTriangle(cx, cy - 60, cx - 15, cy - 35, cx + 15, cy - 35);
    gfx->setFont(u8g2_font_ncenB14_tr);
    centered(cy + 80, "UP");
}

void inversionPage() {
    gfx->setFont(u8g2_font_ncenB14_tr);
    centered(87, activeInverted ? "INVERTED" : "NORMAL");
    gfx->drawBox(20, 111, width() / 2 - 20, 82);
    gfx->drawFrame(width() / 2, 111, width() / 2 - 20, 82);
    text(12, 222, "Controller polarity, every 2s");
    text(12, 244, "Serial i toggles base polarity");
}

void animation(uint32_t age) {
    const int top = 65;
    const int bottom = height() - 92;
    gfx->drawFrame(12, top, width() - 24, bottom - top);
    const int x = 23 + DemoMath::bounce(age / 9, width() - 47);
    const int y = top + 11 + DemoMath::bounce(age / 13, bottom - top - 23);
    gfx->drawDisc(x, y, 9);
    for (int px = 0; px < width() - 32; ++px) {
        const float phase = px * 0.045f + age * 0.004f;
        gfx->drawPixel(16 + px, height() - 65 + static_cast<int>(12 * sinf(phase)));
    }
    char line[64];
    snprintf(line, sizeof(line), "Draw %lu us / SPI %lu us",
             static_cast<unsigned long>(renderUs), static_cast<unsigned long>(transferUs));
    text(12, 44, line);
}

void partial(uint32_t age, bool full) {
    const auto area = DemoMath::PartialArea;
    if (full) {
        text(12, 46, "Only outlined area is sent");
        text(12, 65, "Native orientation required");
        gfx->drawFrame(area.x * 8 - 2, area.y * 8 - 2,
                       area.width * 8 + 4, area.height * 8 + 4);
        text(12, 286, "Outside pixels stay unchanged");
        text(12, 305, "Tile-aligned SPI window, not");
        text(12, 322, "an e-paper partial waveform");
    }
    gfx->setDrawColor(0);
    gfx->drawBox(area.x * 8, area.y * 8, area.width * 8, area.height * 8);
    gfx->setDrawColor(1);
    gfx->setFont(u8g2_font_logisoso32_tn);
    char counter[24];
    snprintf(counter, sizeof(counter), "%lu", static_cast<unsigned long>(age / 50));
    centered(167, counter);
    text(45, 195, "Partial-update counter");
    const int bar = 1 + (age / 20) % (area.width * 8 - 20);
    gfx->drawBox(area.x * 8 + 8, 220, bar, 16);
}

void render(uint32_t now) {
    const uint32_t start = micros();
    const uint32_t age = now - pageStarted;
    const uint8_t rotation = page == 7 ? 0 : page == 4 ? (age / 2500) % 4 : preferredRotation;
    if (rotation != activeRotation) {
        activeRotation = rotation;
        gfx->setDisplayRotation(rotations[rotation]);
        dirty = true;
    }
    const bool inverted = userInverted ^ (page == 5 && ((age / 2000) & 1));
    if (inverted != activeInverted) {
        lcd.setInverted(inverted);
        activeInverted = inverted;
    }
    const bool full = page != 7 || dirty;
    if (full) {
        gfx->clearBuffer();
        chrome();
    }
    switch (page) {
        case 0: patterns(age); break;
        case 1: typography(); break;
        case 2: graphics(age); break;
        case 3: shading(); break;
        case 4: rotationPage(); break;
        case 5: inversionPage(); break;
        case 6: animation(age); break;
        case 7: partial(age, full); break;
    }
    const uint32_t transferStart = micros();
    renderUs = transferStart - start;
    if (full) {
        gfx->sendBuffer();
    } else {
        const auto a = DemoMath::PartialArea;
        gfx->updateDisplayArea(a.x, a.y, a.width, a.height);
    }
    transferUs = micros() - transferStart;
    dirty = false;
    ++frames;
}

void help() {
    Serial.println("\nWaveshare 4.2-inch ST7305 RLCD demo");
    Serial.println("n/p next/previous | space auto on/off | 1-8 page");
    Serial.println("r rotate | i invert | b blank 3s | h/? help");
    Serial.println("KEY next | BOOT auto on/off (do not hold BOOT during reset)");
    Serial.println("Auto off pauses page cycling; animations keep running.");
}

void toggleAuto() {
    autoPlay = !autoPlay;
    pageStarted = millis();
    dirty = true;
    Serial.printf("Automatic page cycling: %s\n", autoPlay ? "on" : "off");
}

void command(char c) {
    switch (c) {
        case 'n': selectPage(page + 1); break;
        case 'p': selectPage(page - 1); break;
        case ' ': toggleAuto(); break;
        case 'r':
            preferredRotation = (preferredRotation + 1) % 4;
            if (page == 4 || page == 7) selectPage(1);
            dirty = true;
            break;
        case 'i': userInverted = !userInverted; dirty = true; break;
        case 'b':
            blankStarted = millis();
            blanked = true;
            lcd.setDisplayEnabled(false);
            Serial.println("Display off for 3s; MCU remains awake (not a sleep test).");
            break;
        case 'h': case '?': help(); break;
        default:
            if (c >= '1' && c <= '8') selectPage(c - '1');
            break;
    }
}
}  // namespace

void setup() {
    Serial.begin(115200);
    pinMode(Board::Key, INPUT_PULLUP);
    pinMode(Board::Boot, INPUT_PULLUP);
    delay(200);
    ready = lcd.begin(0, U8G2_R0);
    if (!ready) {
        Serial.println("Display framebuffer allocation failed. Reset to retry.");
        return;
    }
    gfx = lcd.getU8g2();
    gfx->setFontMode(1);
    help();
    Serial.printf("Flash: %u bytes | PSRAM: %u bytes | framebuffer: %lu bytes\n",
                  ESP.getFlashChipSize(), ESP.getPsramSize(),
                  static_cast<unsigned long>(DemoMath::BufferBytes));
    pageStarted = lastLog = millis();
}

void loop() {
    if (!ready) { delay(100); return; }
    // Bound serial work so a continuous input stream cannot starve rendering.
    for (unsigned count = 0; count < 32 && Serial.available(); ++count) {
        command(static_cast<char>(Serial.read()));
    }
    uint32_t now = millis();
    if (key.pressed(now)) selectPage(page + 1);
    if (boot.pressed(now)) toggleAuto();
    now = millis();
    if (blanked) {
        if (now - blankStarted < Board::BlankMs) { delay(1); return; }
        lcd.setDisplayEnabled(true);
        blanked = false;
        pageStarted = now;
        dirty = true;
    }
    if (autoPlay && now - pageStarted >= Board::PageMs) selectPage(page + 1);
    now = millis();
    if (dirty || now - lastFrame >= Board::FrameMs) {
        lastFrame = now;
        render(now);
    }
    if (now - lastLog >= 1000) {
        Serial.printf("page=%u transfer-FPS=%.1f draw=%luus SPI=%luus [%s]\n",
                      page + 1, (frames - reportFrames) * 1000.0f / (now - lastLog),
                      static_cast<unsigned long>(renderUs),
                      static_cast<unsigned long>(transferUs),
                      page == 7 ? "partial" : "full");
        reportFrames = frames;
        lastLog = now;
    }
    delay(1);
}
