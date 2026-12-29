#pragma once
#include <stdarg.h>
#include <TFT_eSPI.h>
#include "Config.h"

// TFT_eSPI takes its pin map at library-compile time, from whatever the
// build system defined. Check here that what arrived is what this project
// expects -- otherwise a stale User_Setup.h in the library folder quietly
// wins and you get a blank screen at runtime instead of an error now.
#if !defined(TFT_CS) || !defined(TFT_DC) || !defined(TFT_MOSI) || !defined(TFT_SCLK)
  #error "TFT_eSPI is not configured. Arduino IDE: build_opt.h must sit beside the .ino. PlatformIO: check build_flags."
#elif (TFT_CS != 15) || (TFT_DC != 2) || (TFT_MOSI != 23) || (TFT_SCLK != 18)
  #error "TFT_eSPI pin map is wrong for this project (expected CS 15, DC 2, MOSI 23, SCLK 18). A stale User_Setup.h in the TFT_eSPI folder is probably overriding build_opt.h."
#endif

// =====================================================================
//  Band renderer
// =====================================================================
// A full 320x240 16-bit framebuffer is 153,600 bytes. The ESP32 has about
// 300 kB of usable DRAM, and the WiFi stack wants ~50 kB of that the moment
// ESP-NOW starts. Allocating a full framebuffer works right up until you
// enable the radio, and then it doesn't, which is a miserable bug to find.
//
// So instead: one 320x40 sprite (25.6 kB), reused six times per frame.
// Each game's draw() is called once per band and simply draws the whole
// scene in screen coordinates; everything outside the current strip is
// clipped away by TFT_eSPI for free.
//
// Cost: draw() runs 6x per frame, so it must be pure -- no state mutation,
// no random(), no time reads. Benefit: 6x less RAM, zero tearing, and the
// SPI push overlaps naturally with the next band's drawing work.
//
// Everything also passes through a global (ox, oy) offset. That is what
// screen shake is: the whole scene is drawn a few pixels off, so no game
// has to know it is being shaken.

class Gfx {
public:
    TFT_eSPI  tft;
    TFT_eSprite band = TFT_eSprite(&tft);
    int16_t   bandTop = 0;
    int16_t   ox = 0, oy = 0;      // screen-shake offset, set once per frame

    void begin() {
        tft.init();
        tft.setRotation(TFT_ROTATION);
        tft.fillScreen(C_BLACK);
        band.setColorDepth(16);
        band.createSprite(SCREEN_W, BAND_H);
        band.setTextWrap(false);
    }

    // ---- frame structure -------------------------------------------
    inline void beginBand(int16_t top, uint16_t bg) {
        bandTop = top;
        band.fillSprite(bg);
    }
    inline void endBand() { band.pushSprite(0, bandTop); }
    inline void setShake(int16_t dx, int16_t dy) { ox = dx; oy = dy; }

    // True if a shape spanning [y0,y1) touches the strip being drawn.
    // Games use this to skip work; it is a pure optimisation.
    inline bool visible(int y0, int y1) const {
        return y1 >= bandTop && y0 < bandTop + BAND_H;
    }

    // ---- primitives, all in SCREEN space ---------------------------
    inline void px(int x, int y, uint16_t c) {
        band.drawPixel(x + ox, y + oy - bandTop, c);
    }
    inline void fillRect(int x, int y, int w, int h, uint16_t c) {
        x += ox; y += oy;
        if (!visible(y, y + h)) return;
        band.fillRect(x, y - bandTop, w, h, c);
    }
    inline void drawRect(int x, int y, int w, int h, uint16_t c) {
        x += ox; y += oy;
        if (!visible(y, y + h)) return;
        band.drawRect(x, y - bandTop, w, h, c);
    }
    inline void fillRoundRect(int x, int y, int w, int h, int r, uint16_t c) {
        x += ox; y += oy;
        if (!visible(y, y + h)) return;
        band.fillRoundRect(x, y - bandTop, w, h, r, c);
    }
    inline void drawRoundRect(int x, int y, int w, int h, int r, uint16_t c) {
        x += ox; y += oy;
        if (!visible(y, y + h)) return;
        band.drawRoundRect(x, y - bandTop, w, h, r, c);
    }
    inline void fillCircle(int x, int y, int r, uint16_t c) {
        x += ox; y += oy;
        if (!visible(y - r, y + r)) return;
        band.fillCircle(x, y - bandTop, r, c);
    }
    inline void drawCircle(int x, int y, int r, uint16_t c) {
        x += ox; y += oy;
        if (!visible(y - r, y + r)) return;
        band.drawCircle(x, y - bandTop, r, c);
    }
    inline void line(int x0, int y0, int x1, int y1, uint16_t c) {
        x0 += ox; y0 += oy; x1 += ox; y1 += oy;
        int lo = min(y0, y1), hi = max(y0, y1);
        if (!visible(lo, hi)) return;
        band.drawLine(x0, y0 - bandTop, x1, y1 - bandTop, c);
    }
    inline void fillTriangle(int x0,int y0,int x1,int y1,int x2,int y2,uint16_t c){
        x0 += ox; y0 += oy; x1 += ox; y1 += oy; x2 += ox; y2 += oy;
        int lo = min(y0, min(y1, y2)), hi = max(y0, max(y1, y2));
        if (!visible(lo, hi)) return;
        band.fillTriangle(x0, y0-bandTop, x1, y1-bandTop, x2, y2-bandTop, c);
    }

    // A thick line, for tank barrels and light-cycle trails.
    inline void thickLine(int x0,int y0,int x1,int y1,int w,uint16_t c){
        int lo = min(y0,y1)-w+oy, hi = max(y0,y1)+w+oy;
        if (!visible(lo, hi)) return;
        for (int i = -w/2; i <= w/2; i++) {
            band.drawLine(x0+i+ox, y0+oy-bandTop, x1+i+ox, y1+oy-bandTop, c);
            band.drawLine(x0+ox, y0+oy-bandTop+i, x1+ox, y1+oy-bandTop+i, c);
        }
    }

    // Vertical gradient block. Cheap: one horizontal line per row, and
    // rows outside the current band cost nothing.
    inline void gradV(int x, int y, int w, int h, uint16_t top, uint16_t bot) {
        for (int i = 0; i < h; i++) {
            int yy = y + i;
            if (yy + oy < bandTop || yy + oy >= bandTop + BAND_H) continue;
            fillRect(x, yy, w, 1, mix(top, bot, (uint8_t)(255 * i / (h ? h : 1))));
        }
    }

    // ---- text -------------------------------------------------------
    // datum: TL_DATUM, TC_DATUM, TR_DATUM, MC_DATUM ... (TFT_eSPI constants)
    inline void text(const char* s, int x, int y, uint16_t c,
                     uint8_t font = 2, uint8_t datum = TL_DATUM) {
        band.setTextDatum(datum);
        band.setTextColor(c);
        band.drawString(s, x + ox, y + oy - bandTop, font);
    }
    inline void textf(int x, int y, uint16_t c, uint8_t font, uint8_t datum,
                      const char* fmt, ...) {
        char buf[64];
        va_list ap; va_start(ap, fmt);
        vsnprintf(buf, sizeof(buf), fmt, ap);
        va_end(ap);
        text(buf, x, y, c, font, datum);
    }
    inline void number(int32_t v, int x, int y, uint16_t c,
                       uint8_t font = 4, uint8_t datum = TC_DATUM) {
        char buf[16]; snprintf(buf, sizeof(buf), "%ld", (long)v);
        text(buf, x, y, c, font, datum);
    }
    // Text with a 1px dark outline, so it stays readable over anything.
    inline void textOutlined(const char* s, int x, int y, uint16_t c,
                             uint8_t font = 2, uint8_t datum = TL_DATUM,
                             uint16_t edge = C_BLACK) {
        for (int dx = -1; dx <= 1; dx++)
            for (int dy = -1; dy <= 1; dy++)
                if (dx || dy) text(s, x + dx, y + dy, edge, font, datum);
        text(s, x, y, c, font, datum);
    }

    // ---- helpers ----------------------------------------------------
    // Linear blend of two RGB565 colours. t = 0..255.
    static uint16_t mix(uint16_t a, uint16_t b, uint8_t t) {
        uint8_t ar = (a >> 11) & 0x1F, ag = (a >> 5) & 0x3F, ab = a & 0x1F;
        uint8_t br = (b >> 11) & 0x1F, bg = (b >> 5) & 0x3F, bb = b & 0x1F;
        uint8_t r = ar + (((int)br - ar) * t) / 255;
        uint8_t g = ag + (((int)bg - ag) * t) / 255;
        uint8_t bl= ab + (((int)bb - ab) * t) / 255;
        return (r << 11) | (g << 5) | bl;
    }
    static uint16_t dim(uint16_t c, uint8_t t) { return mix(C_BLACK, c, t); }
    static uint16_t lighten(uint16_t c, uint8_t t) { return mix(c, C_WHITE, t); }

    // Full-screen flash used for goals / hits. Bypasses the band system.
    void flash(uint16_t c, uint16_t ms) {
        tft.fillScreen(c);
        delay(ms);
    }
};

extern Gfx gfx;
