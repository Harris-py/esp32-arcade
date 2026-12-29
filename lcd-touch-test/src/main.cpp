// =====================================================================
//  ILI9341 + XPT2046 bring-up test          ESP32 DevKit  ·  320x240
// =====================================================================
//  Twelve screens that exercise every display pin and both halves of
//  the touch panel. Flash this before the console firmware: if this
//  passes, the console will work, and if it doesn't, this tells you
//  which wire is wrong instead of leaving you guessing.
//
//  NAVIGATION
//    touch  - bottom bar: left third = back, right third = next
//    serial - 'n' next, 'p' previous, 'r' redraw, 0-9/a/b jump,
//             'c' calibrate touch, 'x' erase saved calibration,
//             'i' toggle display inversion, '?' help
//
//  Serial always works. That matters, because on a first power-up you
//  do not yet know whether touch is wired correctly, and a test you
//  can only drive by touch is useless when touch is the thing broken.
// =====================================================================

#include <Arduino.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <Preferences.h>

#ifndef TOUCH_CS
#error "TOUCH_CS is not defined. Add -DTOUCH_CS=5 to build_flags, or this test cannot see the touch controller."
#endif

// T_IRQ is the one display pin TFT_eSPI has no use for. We read it
// directly anyway: it lets the test tell the difference between "the
// panel never felt your finger" and "the panel felt it but the SPI read
// came back empty", which are two completely different wiring faults.
#define T_IRQ_PIN 21

TFT_eSPI    tft;
Preferences prefs;

static int   W = 320, H = 240;
static const int NAV_H = 26;
static inline int contentH() { return H - NAV_H; }

// Rough starting point. Overwritten by the calibration screen and then
// saved to NVS, so you only ever do this once per panel.
static uint16_t calData[5] = { 300, 3500, 300, 3500, 7 };
static bool     haveCal    = false;
static bool     inverted   = false;

// ---------------------------------------------------------------- screens
enum ScreenId {
    SC_DIAG = 0, SC_FILLS, SC_COLORCHECK, SC_GRADIENT, SC_GEOMETRY,
    SC_TEXT, SC_STRESS, SC_ROTATION, SC_TOUCHCAL, SC_PAINT,
    SC_ACCURACY, SC_BENCH, SC_COUNT
};
static const char* SCREEN_NAME[SC_COUNT] = {
    "DIAGNOSTICS", "COLOUR FILLS", "COLOUR CHECK", "GRADIENTS", "GEOMETRY",
    "TEXT & FONTS", "SPI STRESS", "ROTATION", "TOUCH CALIBRATE", "TOUCH PAINT",
    "TOUCH ACCURACY", "BENCHMARK"
};

static int  screen  = SC_DIAG;
static bool redraw  = true;
static uint32_t enteredAt = 0;

// ======================================================================
//  small helpers
// ======================================================================
static void banner(const char* title, const char* sub = nullptr) {
    tft.fillRect(0, 0, W, sub ? 34 : 22, TFT_NAVY);
    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(TFT_WHITE, TFT_NAVY);
    tft.drawString(title, 6, 3, 2);
    if (sub) {
        tft.setTextColor(TFT_CYAN, TFT_NAVY);
        tft.drawString(sub, 6, 19, 1);
    }
}

static void drawNav() {
    int y = H - NAV_H;
    tft.fillRect(0, y, W, NAV_H, TFT_DARKGREY);
    tft.drawFastHLine(0, y, W, TFT_WHITE);

    tft.drawFastVLine(W / 4, y, NAV_H, TFT_BLACK);
    tft.drawFastVLine(W - W / 4, y, NAV_H, TFT_BLACK);

    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(TFT_WHITE, TFT_DARKGREY);
    tft.drawString("< BACK", W / 8, y + NAV_H / 2, 2);
    tft.drawString("NEXT >", W - W / 8, y + NAV_H / 2, 2);

    char buf[40];
    snprintf(buf, sizeof(buf), "%d/%d  %s", screen + 1, SC_COUNT, SCREEN_NAME[screen]);
    tft.setTextColor(TFT_YELLOW, TFT_DARKGREY);
    tft.drawString(buf, W / 2, y + NAV_H / 2, 2);
}

static void gotoScreen(int s) {
    screen = (s + SC_COUNT) % SC_COUNT;
    redraw = true;
    Serial.printf("\n>>> screen %d/%d  %s\n", screen + 1, SC_COUNT, SCREEN_NAME[screen]);
}

static bool touchDown(uint16_t& x, uint16_t& y) {
    return tft.getTouch(&x, &y, 400);
}

// Blocks until the panel is released. Without this every tap registers
// as several taps and the menu runs away from you.
static void waitRelease() {
    uint16_t x, y;
    uint32_t t0 = millis();
    while (tft.getTouch(&x, &y, 300) && millis() - t0 < 3000) delay(10);
    delay(60);
}

// ======================================================================
//  1  DIAGNOSTICS
// ======================================================================
static uint32_t readDisplayId() {
    // ILI9341 RDID4 (0xD3) returns 0x00 0x93 0x41 on a healthy read.
    uint8_t b1 = tft.readcommand8(0xD3, 1);
    uint8_t b2 = tft.readcommand8(0xD3, 2);
    uint8_t b3 = tft.readcommand8(0xD3, 3);
    return ((uint32_t)b1 << 16) | ((uint32_t)b2 << 8) | b3;
}

static int drawDiagRow(int y, const char* label, const char* value, int status) {
    // status: 0 = neutral, 1 = good, 2 = warn, 3 = bad
    uint16_t c = status == 1 ? TFT_GREEN : status == 2 ? TFT_ORANGE
               : status == 3 ? TFT_RED   : TFT_LIGHTGREY;
    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    tft.drawString(label, 6, y, 1);
    tft.setTextColor(c, TFT_BLACK);
    tft.drawString(value, 132, y, 1);
    return y + 12;
}

static void screenDiag() {
    tft.fillScreen(TFT_BLACK);
    banner("DIAGNOSTICS", "what the board is actually telling us");

    char v[48];
    int y = 42;

    uint32_t id = readDisplayId();
    bool idOk = ((id & 0xFFFF) == 0x9341);
    snprintf(v, sizeof(v), "0x%06lX %s", (unsigned long)id,
             idOk ? "(ILI9341)" : (id == 0 || id == 0xFFFFFF ? "(no reply)" : "(unknown)"));
    y = drawDiagRow(y, "display ID (0xD3)", v, idOk ? 1 : 2);

    snprintf(v, sizeof(v), "%d x %d  rot %d", W, H, 1);
    y = drawDiagRow(y, "resolution", v, 0);

    snprintf(v, sizeof(v), "%d MHz write / %d touch",
             SPI_FREQUENCY / 1000000, SPI_TOUCH_FREQUENCY / 1000000);
    y = drawDiagRow(y, "SPI clock", v, 0);

    // --- touch, split into its two independent failure modes ---
    int irq = digitalRead(T_IRQ_PIN);
    uint16_t z = tft.getTouchRawZ();
    uint16_t rx = 0, ry = 0;
    tft.getTouchRaw(&rx, &ry);

    snprintf(v, sizeof(v), "%s  (idle should be HIGH)", irq ? "HIGH" : "LOW");
    y = drawDiagRow(y, "T_IRQ  GPIO21", v, irq ? 1 : 2);

    snprintf(v, sizeof(v), "%u  (idle < 300)", z);
    y = drawDiagRow(y, "touch pressure Z", v, z < 300 ? 1 : 2);

    snprintf(v, sizeof(v), "%u , %u", rx, ry);
    y = drawDiagRow(y, "touch raw x,y", v, 0);

    y = drawDiagRow(y, "calibration", haveCal ? "loaded from NVS" : "NOT SET - run screen 9",
                    haveCal ? 1 : 2);

    snprintf(v, sizeof(v), "%u bytes", (unsigned)ESP.getFreeHeap());
    y = drawDiagRow(y, "free heap", v, 0);

    snprintf(v, sizeof(v), "%u MHz", (unsigned)getCpuFrequencyMhz());
    y = drawDiagRow(y, "CPU", v, 0);

    // --- verdict ---
    y += 6;
    tft.drawFastHLine(6, y, W - 12, TFT_DARKGREY);
    y += 6;
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.setTextDatum(TL_DATUM);

    if (!idOk) {
        tft.setTextColor(TFT_ORANGE, TFT_BLACK);
        tft.drawString("ID read failed. This is often FINE: many red", 6, y, 1); y += 11;
        tft.drawString("boards never connect the display's SDO pin,", 6, y, 1); y += 11;
        tft.drawString("only the touch T_DO. Touch can still work.", 6, y, 1); y += 11;
    } else {
        tft.setTextColor(TFT_GREEN, TFT_BLACK);
        tft.drawString("Display answers on MISO - bus is bidirectional.", 6, y, 1); y += 11;
    }
    if (z >= 300) {
        tft.setTextColor(TFT_ORANGE, TFT_BLACK);
        tft.drawString("Pressure high while untouched - check T_CS.", 6, y, 1); y += 11;
    }

    Serial.println(F("\n---- diagnostics ----"));
    Serial.printf("display ID 0xD3 : 0x%06lX %s\n", (unsigned long)id, idOk ? "(ILI9341)" : "(no/odd reply)");
    Serial.printf("T_IRQ GPIO21    : %s\n", irq ? "HIGH (idle)" : "LOW (pressed, or miswired)");
    Serial.printf("touch Z / raw   : %u  @ %u,%u\n", z, rx, ry);
    Serial.printf("calibration     : %s\n", haveCal ? "loaded" : "not set");
    Serial.printf("heap            : %u\n", (unsigned)ESP.getFreeHeap());
}

// ======================================================================
//  2  COLOUR FILLS   (auto-cycling)
// ======================================================================
static const uint16_t FILL_COLS[] = {
    TFT_RED, TFT_GREEN, TFT_BLUE, TFT_CYAN, TFT_MAGENTA, TFT_YELLOW,
    TFT_WHITE, TFT_BLACK, TFT_ORANGE, TFT_PINK, TFT_PURPLE, TFT_OLIVE
};
static const char* FILL_NAME[] = {
    "RED", "GREEN", "BLUE", "CYAN", "MAGENTA", "YELLOW",
    "WHITE", "BLACK", "ORANGE", "PINK", "PURPLE", "OLIVE"
};
static const int FILL_N = sizeof(FILL_COLS) / sizeof(FILL_COLS[0]);
static int fillIdx = 0;

static void drawFill() {
    tft.fillRect(0, 0, W, contentH(), FILL_COLS[fillIdx]);
    uint16_t txt = (FILL_COLS[fillIdx] == TFT_WHITE || FILL_COLS[fillIdx] == TFT_YELLOW)
                   ? TFT_BLACK : TFT_WHITE;
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(txt);
    tft.drawString(FILL_NAME[fillIdx], W / 2, contentH() / 2 - 14, 4);
    tft.setTextColor(txt);
    tft.drawString("look for blotches, dead pixels, uneven backlight",
                   W / 2, contentH() / 2 + 16, 1);
    drawNav();
}

// ======================================================================
//  3  COLOUR CHECK   (is red actually red?)
// ======================================================================
static void screenColourCheck() {
    tft.fillScreen(TFT_BLACK);
    banner("COLOUR CHECK", "if a label disagrees with the swatch, see below");

    struct { uint16_t c; const char* n; } sw[] = {
        { tft.color565(255, 0, 0),   "RED"   },
        { tft.color565(0, 255, 0),   "GREEN" },
        { tft.color565(0, 0, 255),   "BLUE"  },
        { tft.color565(255, 255, 0), "YELLOW"},
        { tft.color565(0, 255, 255), "CYAN"  },
        { tft.color565(255, 0, 255), "MAGENTA"},
    };
    int bw = (W - 14) / 6;
    for (int i = 0; i < 6; i++) {
        int x = 7 + i * bw;
        tft.fillRect(x, 44, bw - 4, 78, sw[i].c);
        tft.setTextDatum(TC_DATUM);
        tft.setTextColor(TFT_WHITE, TFT_BLACK);
        tft.drawString(sw[i].n, x + (bw - 4) / 2, 126, 1);
    }

    // pure-channel ramps: each should fade smoothly in ONE colour only
    const char* rn[3] = { "R", "G", "B" };
    for (int ch = 0; ch < 3; ch++) {
        int y = 148 + ch * 16;
        tft.setTextDatum(TL_DATUM);
        tft.setTextColor(TFT_WHITE, TFT_BLACK);
        tft.drawString(rn[ch], 6, y + 2, 1);
        for (int x = 0; x < W - 30; x++) {
            int v = (x * 255) / (W - 31);
            uint16_t c = ch == 0 ? tft.color565(v, 0, 0)
                       : ch == 1 ? tft.color565(0, v, 0)
                                 : tft.color565(0, 0, v);
            tft.drawFastVLine(20 + x, y, 12, c);
        }
    }

    tft.setTextColor(TFT_ORANGE, TFT_BLACK);
    tft.drawString("Red and blue swapped?  Uncomment", 6, 200, 1);
    tft.drawString("-DTFT_RGB_ORDER=TFT_BGR in platformio.ini", 6, 201 + 11, 1);
}

// ======================================================================
//  4  GRADIENTS
// ======================================================================
static void screenGradient() {
    tft.fillScreen(TFT_BLACK);
    banner("GRADIENTS", "banding here is normal - RGB565 has only 5/6/5 bits");

    int top = 40, band = (contentH() - top - 26) / 3;

    for (int x = 0; x < W; x++) {                       // hue sweep
        float h = (float)x / W * 6.0f;
        int   s = (int)h;
        float f = h - s;
        int   q = (int)(255 * (1 - f)), t = (int)(255 * f);
        int r, g, b;
        switch (s % 6) {
            case 0: r = 255; g = t;   b = 0;   break;
            case 1: r = q;   g = 255; b = 0;   break;
            case 2: r = 0;   g = 255; b = t;   break;
            case 3: r = 0;   g = q;   b = 255; break;
            case 4: r = t;   g = 0;   b = 255; break;
            default:r = 255; g = 0;   b = q;   break;
        }
        tft.drawFastVLine(x, top, band, tft.color565(r, g, b));
    }
    for (int x = 0; x < W; x++) {                       // greyscale
        int v = (x * 255) / (W - 1);
        tft.drawFastVLine(x, top + band, band, tft.color565(v, v, v));
    }
    for (int x = 0; x < W; x++) {                       // 32-step posterised
        int v = ((x * 32) / W) * 8;
        tft.drawFastVLine(x, top + band * 2, band, tft.color565(v, v, v));
    }
    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.drawString("hue sweep", 6, top + 3, 1);
    tft.drawString("256-step grey  (expect ~64 visible steps)", 6, top + band + 3, 1);
    tft.drawString("32-step grey   (steps should be crisp)", 6, top + band * 2 + 3, 1);
}

// ======================================================================
//  5  GEOMETRY
// ======================================================================
static void screenGeometry() {
    tft.fillScreen(TFT_BLACK);
    banner("GEOMETRY", "primitives, edges and clipping");

    for (int i = 0; i < 16; i++)
        tft.drawLine(4, 40, 4 + i * 8, contentH() - 6, tft.color565(255 - i * 15, i * 15, 128));

    tft.drawRect(140, 44, 60, 40, TFT_WHITE);
    tft.fillRect(146, 50, 48, 28, TFT_RED);
    tft.drawRoundRect(210, 44, 60, 40, 8, TFT_CYAN);
    tft.fillRoundRect(216, 50, 48, 28, 6, TFT_BLUE);

    tft.drawCircle(165, 130, 26, TFT_GREEN);
    tft.fillCircle(165, 130, 18, TFT_DARKGREEN);
    tft.drawTriangle(220, 156, 250, 104, 280, 156, TFT_YELLOW);
    tft.fillTriangle(228, 150, 250, 116, 272, 150, TFT_OLIVE);

    // deliberately drawn partly off-screen: nothing should wrap around
    tft.drawRect(-14, contentH() - 30, 60, 40, TFT_MAGENTA);
    tft.fillCircle(W + 6, 60, 22, TFT_PURPLE);

    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    tft.drawString("shapes at the edges are clipped on purpose -", 6, contentH() - 24, 1);
    tft.drawString("if anything wraps to the far side, that is a bug", 6, contentH() - 13, 1);
}

// ======================================================================
//  6  TEXT & FONTS
// ======================================================================
static void screenText() {
    tft.fillScreen(TFT_BLACK);
    banner("TEXT & FONTS", "every font compiled into this build");

    int y = 40;
    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.drawString("Font 1  the quick brown fox 0123456789", 6, y, 1); y += 14;
    tft.setTextColor(TFT_CYAN, TFT_BLACK);
    tft.drawString("Font 2  quick brown fox 0123", 6, y, 2);          y += 20;
    tft.setTextColor(TFT_GREEN, TFT_BLACK);
    tft.drawString("Font 4  Quick 0123", 6, y, 4);                    y += 30;
    tft.setTextColor(TFT_YELLOW, TFT_BLACK);
    tft.drawString("0123456789", 6, y, 6);                            y += 30;
    tft.setTextColor(TFT_ORANGE, TFT_BLACK);
    tft.drawString("88:88", 6, y, 7);                                 y += 34;

    tft.setTextColor(TFT_MAGENTA, TFT_BLACK);
    tft.setTextDatum(TC_DATUM);
    tft.drawString("centred datum", W / 2, y, 2);
    tft.setTextDatum(TR_DATUM);
    tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    tft.drawString("right datum", W - 6, y + 18, 2);
}

// ======================================================================
//  7  SPI STRESS
// ======================================================================
// One-pixel features are where a marginal SPI clock shows itself. If the
// stripes shimmer, tear, or shift in blocks, drop SPI_FREQUENCY.
static void screenStress() {
    tft.fillScreen(TFT_BLACK);
    banner("SPI STRESS", "1px detail - shimmer here means SPI is too fast");

    int top = 38, h = 52;
    for (int x = 0; x < W; x++)
        tft.drawFastVLine(x, top, h, (x & 1) ? TFT_WHITE : TFT_BLACK);

    for (int y = 0; y < h; y++)
        tft.drawFastHLine(0, top + h + 4 + y, W, (y & 1) ? TFT_WHITE : TFT_BLACK);

    int cy = top + 2 * h + 10;
    for (int y = 0; y < 44; y++)
        for (int x = 0; x < W; x++)
            tft.drawPixel(x, cy + y, ((x ^ y) & 1) ? TFT_WHITE : TFT_BLACK);

    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(TFT_YELLOW, TFT_BLACK);
    char b[48];
    snprintf(b, sizeof(b), "currently %d MHz", SPI_FREQUENCY / 1000000);
    tft.drawString(b, 6, contentH() - 14, 1);
}

// ======================================================================
//  8  ROTATION
// ======================================================================
static int rotPhase = 0;
static void drawRotation() {
    tft.setRotation(rotPhase);
    int w = tft.width(), h = tft.height();
    tft.fillScreen(TFT_BLACK);

    tft.fillRect(0, 0, w, 4, TFT_RED);                 // marks the top edge
    tft.fillRect(0, 0, 4, h, TFT_GREEN);               // marks the left edge
    tft.fillCircle(14, 14, 7, TFT_YELLOW);             // origin

    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    char b[40];
    snprintf(b, sizeof(b), "rotation %d", rotPhase);
    tft.drawString(b, w / 2, h / 2 - 20, 4);
    snprintf(b, sizeof(b), "%d x %d", w, h);
    tft.drawString(b, w / 2, h / 2 + 10, 2);
    tft.setTextColor(TFT_CYAN, TFT_BLACK);
    tft.drawString("red = top   green = left   dot = 0,0", w / 2, h / 2 + 34, 1);
    tft.setTextColor(TFT_ORANGE, TFT_BLACK);
    tft.drawString("the console uses rotation 1", w / 2, h - 16, 1);
}

// ======================================================================
//  9  TOUCH CALIBRATE
// ======================================================================
static void saveCal() {
    prefs.begin("lcdtest", false);
    prefs.putBytes("cal", calData, sizeof(calData));
    prefs.end();
    haveCal = true;
}
static void loadCal() {
    prefs.begin("lcdtest", true);
    size_t n = prefs.getBytesLength("cal");
    if (n == sizeof(calData)) { prefs.getBytes("cal", calData, sizeof(calData)); haveCal = true; }
    prefs.end();
}
static void eraseCal() {
    prefs.begin("lcdtest", false);
    prefs.clear();
    prefs.end();
    haveCal = false;
    Serial.println(F("calibration erased"));
}

static void runCalibration() {
    tft.setRotation(1);
    tft.fillScreen(TFT_BLACK);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.drawString("Touch each arrow tip", W / 2, H / 2 - 20, 2);
    tft.drawString("as accurately as you can", W / 2, H / 2, 2);
    tft.setTextColor(TFT_CYAN, TFT_BLACK);
    tft.drawString("use a stylus or a fingernail", W / 2, H / 2 + 24, 1);
    delay(1600);

    tft.fillScreen(TFT_BLACK);
    tft.calibrateTouch(calData, TFT_MAGENTA, TFT_BLACK, 15);
    saveCal();
    tft.setTouch(calData);

    tft.fillScreen(TFT_BLACK);
    banner("TOUCH CALIBRATE", "saved to NVS - survives reboot");
    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(TFT_GREEN, TFT_BLACK);
    tft.drawString("Calibration stored.", 6, 46, 2);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.drawString("Paste into your own sketch:", 6, 72, 1);
    char b[64];
    snprintf(b, sizeof(b), "{ %u, %u, %u, %u, %u }",
             calData[0], calData[1], calData[2], calData[3], calData[4]);
    tft.setTextColor(TFT_YELLOW, TFT_BLACK);
    tft.drawString(b, 6, 88, 2);
    tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    tft.drawString("Now check screen 11 for accuracy.", 6, 116, 1);

    Serial.println(F("\n---- touch calibration ----"));
    Serial.printf("uint16_t calData[5] = { %u, %u, %u, %u, %u };\n",
                  calData[0], calData[1], calData[2], calData[3], calData[4]);
    Serial.println(F("tft.setTouch(calData);"));
}

// ======================================================================
//  10  TOUCH PAINT
// ======================================================================
static const uint16_t PAL[] = {
    TFT_WHITE, TFT_RED, TFT_ORANGE, TFT_YELLOW, TFT_GREEN,
    TFT_CYAN, TFT_BLUE, TFT_MAGENTA
};
static const int PAL_N = sizeof(PAL) / sizeof(PAL[0]);
static int  penCol = 0, penSize = 4;
static int  lastPx = -1, lastPy = -1;
static const int PAL_H = 26;

static void drawPaintChrome() {
    int sw = W / (PAL_N + 2);
    for (int i = 0; i < PAL_N; i++)
        tft.fillRect(i * sw, 0, sw - 2, PAL_H, PAL[i]);
    tft.drawRect(penCol * sw, 0, sw - 2, PAL_H, TFT_WHITE);

    tft.fillRect(PAL_N * sw, 0, sw - 2, PAL_H, TFT_DARKGREY);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(TFT_WHITE, TFT_DARKGREY);
    tft.drawString("SZ", PAL_N * sw + sw / 2 - 1, PAL_H / 2, 1);

    tft.fillRect((PAL_N + 1) * sw, 0, W - (PAL_N + 1) * sw, PAL_H, TFT_MAROON);
    tft.setTextColor(TFT_WHITE, TFT_MAROON);
    tft.drawString("CLR", (PAL_N + 1) * sw + (W - (PAL_N + 1) * sw) / 2, PAL_H / 2, 1);
}
static void screenPaintEnter() {
    tft.fillScreen(TFT_BLACK);
    drawPaintChrome();
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
    tft.drawString("draw here", W / 2, contentH() / 2, 4);
    lastPx = lastPy = -1;
}

// ======================================================================
//  11  TOUCH ACCURACY
// ======================================================================
static const int ACC_N = 5;
static int accIdx = 0, accErr[ACC_N];
static bool accDone = false;
static void accTarget(int i, int& x, int& y) {
    const int m = 30;
    switch (i) {
        case 0: x = m;         y = 40;              break;
        case 1: x = W - m;     y = 40;              break;
        case 2: x = W / 2;     y = contentH() / 2;  break;
        case 3: x = m;         y = contentH() - 14; break;
        default:x = W - m;     y = contentH() - 14; break;
    }
}
static void drawAccuracy() {
    tft.fillScreen(TFT_BLACK);
    banner("TOUCH ACCURACY", "tap the centre of each crosshair");
    if (accDone) {
        int sum = 0, worst = 0;
        for (int i = 0; i < ACC_N; i++) { sum += accErr[i]; if (accErr[i] > worst) worst = accErr[i]; }
        int mean = sum / ACC_N;
        tft.setTextDatum(TL_DATUM);
        char b[48];
        tft.setTextColor(TFT_WHITE, TFT_BLACK);
        snprintf(b, sizeof(b), "mean error  %d px", mean);
        tft.drawString(b, 20, 70, 4);
        snprintf(b, sizeof(b), "worst error %d px", worst);
        tft.drawString(b, 20, 104, 4);
        uint16_t c = mean <= 6 ? TFT_GREEN : mean <= 14 ? TFT_ORANGE : TFT_RED;
        tft.setTextColor(c, TFT_BLACK);
        tft.drawString(mean <= 6 ? "calibration is good"
                     : mean <= 14 ? "usable, recalibrating would help"
                                  : "recalibrate - screen 9", 20, 144, 2);
        tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
        tft.drawString("touch anywhere to run again", 20, 172, 1);
        Serial.printf("touch accuracy: mean %d px, worst %d px\n", mean, worst);
        return;
    }
    int x, y; accTarget(accIdx, x, y);
    tft.drawLine(x - 12, y, x + 12, y, TFT_GREEN);
    tft.drawLine(x, y - 12, x, y + 12, TFT_GREEN);
    tft.drawCircle(x, y, 10, TFT_GREEN);
    tft.fillCircle(x, y, 2, TFT_RED);
    char b[24];
    snprintf(b, sizeof(b), "%d of %d", accIdx + 1, ACC_N);
    tft.setTextDatum(TC_DATUM);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.drawString(b, W / 2, contentH() - 30, 2);
}

// ======================================================================
//  12  BENCHMARK
// ======================================================================
static void screenBench() {
    tft.fillScreen(TFT_BLACK);
    banner("BENCHMARK", "running...");

    const int NF = 16;
    uint32_t t0 = millis();
    for (int i = 0; i < NF; i++) tft.fillScreen(i & 1 ? TFT_NAVY : TFT_BLACK);
    uint32_t fillMs = millis() - t0;

    t0 = millis();
    for (int i = 0; i < 1500; i++)
        tft.drawLine(random(W), random(H), random(W), random(H), random(0xFFFF));
    uint32_t lineMs = millis() - t0;

    t0 = millis();
    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    for (int i = 0; i < 200; i++) tft.drawString("benchmark", random(W - 80), random(H - 20), 2);
    uint32_t textMs = millis() - t0;

    float fps      = 1000.0f * NF / fillMs;
    float bytes    = (float)NF * W * H * 2;
    float mbps     = bytes / (fillMs / 1000.0f) / 1e6f;

    tft.fillScreen(TFT_BLACK);
    banner("BENCHMARK", "full-screen throughput at this SPI clock");

    char b[56];
    int y = 44;
    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    snprintf(b, sizeof(b), "full screen fill  %.1f fps", fps);          tft.drawString(b, 8, y, 4); y += 30;
    snprintf(b, sizeof(b), "throughput        %.1f MB/s", mbps);        tft.drawString(b, 8, y, 4); y += 30;
    tft.setTextColor(TFT_CYAN, TFT_BLACK);
    snprintf(b, sizeof(b), "1500 random lines   %lu ms", (unsigned long)lineMs);
    tft.drawString(b, 8, y, 2); y += 20;
    snprintf(b, sizeof(b), "200 text draws      %lu ms", (unsigned long)textMs);
    tft.drawString(b, 8, y, 2); y += 26;

    uint16_t c = fps >= 28 ? TFT_GREEN : fps >= 20 ? TFT_ORANGE : TFT_RED;
    tft.setTextColor(c, TFT_BLACK);
    tft.drawString(fps >= 28 ? "plenty for the console's 30 fps target"
                 : fps >= 20 ? "playable; raising SPI_FREQUENCY would help"
                                 : "too slow - raise SPI_FREQUENCY or shorten wires",
                   8, y, 2); y += 22;
    tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    snprintf(b, sizeof(b), "SPI_FREQUENCY is %d MHz", SPI_FREQUENCY / 1000000);
    tft.drawString(b, 8, y, 1);

    Serial.printf("bench: %.1f fps full-screen, %.1f MB/s, lines %lums, text %lums\n",
                  fps, mbps, (unsigned long)lineMs, (unsigned long)textMs);
}

// ======================================================================
//  serial console
// ======================================================================
static void help() {
    Serial.println(F(
        "\ncommands:\n"
        "  n / p     next / previous screen\n"
        "  r         redraw current screen\n"
        "  0-9 a b   jump to screen 1-12\n"
        "  c         run touch calibration\n"
        "  x         erase saved calibration\n"
        "  i         toggle display inversion\n"
        "  t         print live touch readings for 5 s\n"
        "  ?         this help"));
}

static void liveTouch() {
    Serial.println(F("live touch, 5 s..."));
    uint32_t t0 = millis();
    while (millis() - t0 < 5000) {
        uint16_t rx, ry, x, y;
        tft.getTouchRaw(&rx, &ry);
        uint16_t z = tft.getTouchRawZ();
        bool got = tft.getTouch(&x, &y, 400);
        char m[24];
        if (got) snprintf(m, sizeof(m), "mapped %u,%u", x, y);
        else     snprintf(m, sizeof(m), "-");
        Serial.printf("IRQ %s  Z %4u  raw %4u,%4u  %s\n",
                      digitalRead(T_IRQ_PIN) ? "hi" : "LO", z, rx, ry, m);
        delay(150);
    }
}

static void handleSerial() {
    if (!Serial.available()) return;
    char ch = Serial.read();
    switch (ch) {
        case 'n': gotoScreen(screen + 1); break;
        case 'p': gotoScreen(screen - 1); break;
        case 'r': redraw = true; break;
        case 'c': runCalibration(); screen = SC_TOUCHCAL; redraw = false; drawNav(); break;
        case 'x': eraseCal(); break;
        case 'i': inverted = !inverted; tft.invertDisplay(inverted);
                  Serial.printf("invert %s\n", inverted ? "ON" : "OFF"); break;
        case 't': liveTouch(); break;
        case '?': help(); break;
        default:
            if (ch >= '1' && ch <= '9') gotoScreen(ch - '1');
            else if (ch == '0')  gotoScreen(9);
            else if (ch == 'a')  gotoScreen(10);
            else if (ch == 'b')  gotoScreen(11);
            break;
    }
}

// ======================================================================
//  setup / loop
// ======================================================================
void setup() {
    Serial.begin(115200);
    delay(300);
    Serial.println(F("\n\nILI9341 + XPT2046 bring-up test"));

    pinMode(T_IRQ_PIN, INPUT_PULLUP);

    tft.init();
    tft.setRotation(1);
    W = tft.width();
    H = tft.height();
    tft.fillScreen(TFT_BLACK);

    loadCal();
    tft.setTouch(calData);

    Serial.printf("panel %dx%d, SPI %d MHz, touch %d MHz\n",
                  W, H, SPI_FREQUENCY / 1000000, SPI_TOUCH_FREQUENCY / 1000000);
    Serial.printf("calibration %s\n", haveCal ? "loaded from NVS" : "NOT SET (run 'c')");
    help();

    randomSeed(esp_random());
    redraw = true;
}

void loop() {
    handleSerial();

    // ---- screen entry -------------------------------------------------
    if (redraw) {
        redraw = false;
        enteredAt = millis();
        if (screen != SC_ROTATION) tft.setRotation(1);
        switch (screen) {
            case SC_DIAG:       screenDiag();        break;
            case SC_FILLS:      fillIdx = 0; drawFill(); break;
            case SC_COLORCHECK: screenColourCheck(); break;
            case SC_GRADIENT:   screenGradient();    break;
            case SC_GEOMETRY:   screenGeometry();    break;
            case SC_TEXT:       screenText();        break;
            case SC_STRESS:     screenStress();      break;
            case SC_ROTATION:   rotPhase = 0; drawRotation(); break;
            case SC_TOUCHCAL:
                tft.fillScreen(TFT_BLACK);
                banner("TOUCH CALIBRATE", haveCal ? "already calibrated" : "not calibrated yet");
                tft.setTextDatum(TL_DATUM);
                tft.setTextColor(TFT_WHITE, TFT_BLACK);
                tft.drawString("Touch anywhere above the nav bar,", 6, 50, 2);
                tft.drawString("or send 'c' over serial, to start.", 6, 72, 2);
                if (haveCal) {
                    char b[64];
                    snprintf(b, sizeof(b), "current: %u %u %u %u %u",
                             calData[0], calData[1], calData[2], calData[3], calData[4]);
                    tft.setTextColor(TFT_YELLOW, TFT_BLACK);
                    tft.drawString(b, 6, 104, 1);
                }
                tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
                tft.drawString("'x' over serial erases the saved values.", 6, 124, 1);
                break;
            case SC_PAINT:      screenPaintEnter();  break;
            case SC_ACCURACY:   accIdx = 0; accDone = false; drawAccuracy(); break;
            case SC_BENCH:      screenBench();       break;
        }
        if (screen != SC_ROTATION && screen != SC_FILLS) drawNav();
        return;
    }

    // ---- per-screen behaviour ----------------------------------------
    uint16_t tx, ty;
    bool down = touchDown(tx, ty);

    if (screen == SC_FILLS) {
        if (millis() - enteredAt > 900) {
            enteredAt = millis();
            fillIdx = (fillIdx + 1) % FILL_N;
            drawFill();
        }
    } else if (screen == SC_ROTATION && rotPhase < 4) {
        // Cycle 0..3 once and then STOP. An endless carousel with no nav
        // bar traps anyone driving the test by touch.
        if (millis() - enteredAt > 1500) {
            enteredAt = millis();
            rotPhase++;
            if (rotPhase < 4) { drawRotation(); }
            else {
                tft.setRotation(1);
                W = tft.width(); H = tft.height();
                tft.fillScreen(TFT_BLACK);
                banner("ROTATION", "all four orientations shown");
                tft.setTextDatum(TL_DATUM);
                tft.setTextColor(TFT_WHITE, TFT_BLACK);
                tft.drawString("0  portrait   240 x 320", 10, 52, 2);
                tft.drawString("1  landscape  320 x 240   <- the console", 10, 76, 2);
                tft.drawString("2  portrait   240 x 320   (180 deg)", 10, 100, 2);
                tft.drawString("3  landscape  320 x 240   (180 deg)", 10, 124, 2);
                tft.setTextColor(TFT_CYAN, TFT_BLACK);
                tft.drawString("If 1 looked upside down for how you have", 10, 156, 1);
                tft.drawString("mounted the panel, use 3 instead: change", 10, 168, 1);
                tft.drawString("TFT_ROTATION in the console's Config.h.", 10, 180, 1);
                drawNav();
            }
        }
        return;
    } else if (screen == SC_PAINT && down && ty > PAL_H && ty < contentH()) {
        if (lastPx >= 0) tft.drawLine(lastPx, lastPy, tx, ty, PAL[penCol]);
        tft.fillCircle(tx, ty, penSize, PAL[penCol]);
        lastPx = tx; lastPy = ty;
        return;
    } else if (screen == SC_PAINT && !down) {
        lastPx = lastPy = -1;
    }

    if (!down) return;

    // ---- palette / clear bar on the paint screen ---------------------
    if (screen == SC_PAINT && ty <= PAL_H) {
        int sw = W / (PAL_N + 2);
        int i = tx / sw;
        if (i < PAL_N)            penCol = i;
        else if (i == PAL_N)      penSize = (penSize >= 10) ? 2 : penSize + 2;
        else { tft.fillRect(0, PAL_H + 1, W, contentH() - PAL_H - 1, TFT_BLACK); }
        drawPaintChrome();
        waitRelease();
        return;
    }

    // ---- accuracy targets --------------------------------------------
    if (screen == SC_ACCURACY && ty < contentH()) {
        if (accDone) { accIdx = 0; accDone = false; drawAccuracy(); waitRelease(); return; }
        int gx, gy; accTarget(accIdx, gx, gy);
        int dx = (int)tx - gx, dy = (int)ty - gy;
        accErr[accIdx] = (int)(sqrtf((float)(dx * dx + dy * dy)) + 0.5f);
        Serial.printf("target %d: tapped %u,%u  wanted %d,%d  error %d px\n",
                      accIdx + 1, tx, ty, gx, gy, accErr[accIdx]);
        accIdx++;
        if (accIdx >= ACC_N) accDone = true;
        drawAccuracy();
        drawNav();
        waitRelease();
        return;
    }

    // ---- calibration launcher ----------------------------------------
    if (screen == SC_TOUCHCAL && ty < contentH()) {
        waitRelease();
        runCalibration();
        drawNav();
        return;
    }

    // ---- nav bar ------------------------------------------------------
    if (ty >= H - NAV_H) {
        if (tx < W / 4)            gotoScreen(screen - 1);
        else if (tx > W - W / 4)   gotoScreen(screen + 1);
        else                       redraw = true;
        waitRelease();
    }
}
