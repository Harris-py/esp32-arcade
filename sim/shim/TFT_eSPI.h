#pragma once
// =====================================================================
//  TFT_eSPI  --  desktop stand-in
// =====================================================================
// Implements the slice of TFT_eSPI that Gfx.h actually uses, drawing
// into a plain RGB565 framebuffer instead of pushing SPI. That is the
// whole trick behind the simulator: the games, the menu and the engine
// compile completely unmodified, because the only thing they ever talk
// to is this class.
//
// Deliberately no SDL in here. The window layer sits on top and just
// reads the finished framebuffer, so this file can also be driven by a
// headless renderer that writes image files.
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include "font6x8.h"

#define SIM_W 320
#define SIM_H 240

#define TL_DATUM 0
#define TC_DATUM 1
#define TR_DATUM 2
#define ML_DATUM 3
#define MC_DATUM 4
#define MR_DATUM 5
#define BL_DATUM 6
#define BC_DATUM 7
#define BR_DATUM 8

#define TFT_BLACK     0x0000
#define TFT_WHITE     0xFFFF
#define TFT_RED       0xF800
#define TFT_GREEN     0x07E0
#define TFT_BLUE      0x001F
#define TFT_CYAN      0x07FF
#define TFT_MAGENTA   0xF81F
#define TFT_YELLOW    0xFFE0
#define TFT_ORANGE    0xFDA0
#define TFT_NAVY      0x000F
#define TFT_DARKGREY  0x7BEF
#define TFT_LIGHTGREY 0xD69A

// The panel itself. Function-local static so the header stays standalone.
inline uint16_t* simPanel() { static uint16_t b[SIM_W * SIM_H]; return b; }
inline int&      simRotation() { static int r = 1; return r; }

// On the real panel, TFT_ROTATION only decides which physical corner the
// logical origin lands in -- the picture is the same either way, it is the
// board that is mounted upside down. On a desktop there is no board, so the
// preview shows the picture upright by default. Toggle this to see what the
// panel looks like when the console is mounted the other way round.
inline bool& simFlip() { static bool f = false; return f; }

// ---------------------------------------------------------------------
//  Shared software rasteriser. Both the panel and every sprite are just
//  a pointer plus a size, so one set of routines serves both.
// ---------------------------------------------------------------------
struct SimCanvas {
    uint16_t* buf = nullptr;
    int w = 0, h = 0;

    inline void put(int x, int y, uint16_t c) {
        if (x < 0 || y < 0 || x >= w || y >= h) return;
        buf[y * w + x] = c;
    }
    void hline(int x, int y, int n, uint16_t c) {
        if (y < 0 || y >= h) return;
        if (x < 0) { n += x; x = 0; }
        if (x + n > w) n = w - x;
        for (int i = 0; i < n; i++) buf[y * w + x + i] = c;
    }
    void vline(int x, int y, int n, uint16_t c) {
        for (int i = 0; i < n; i++) put(x, y + i, c);
    }
    void fill(uint16_t c) { for (int i = 0; i < w * h; i++) buf[i] = c; }

    void fillRect(int x, int y, int rw, int rh, uint16_t c) {
        if (rw < 0) { x += rw; rw = -rw; }
        if (rh < 0) { y += rh; rh = -rh; }
        for (int j = 0; j < rh; j++) hline(x, y + j, rw, c);
    }
    void drawRect(int x, int y, int rw, int rh, uint16_t c) {
        hline(x, y, rw, c); hline(x, y + rh - 1, rw, c);
        vline(x, y, rh, c); vline(x + rw - 1, y, rh, c);
    }
    void line(int x0, int y0, int x1, int y1, uint16_t c) {
        int dx = x1 - x0, dy = y1 - y0;
        int sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -1 : 1;
        dx = dx < 0 ? -dx : dx; dy = dy < 0 ? -dy : dy;
        int err = dx - dy;
        for (;;) {
            put(x0, y0, c);
            if (x0 == x1 && y0 == y1) break;
            int e2 = err * 2;
            if (e2 > -dy) { err -= dy; x0 += sx; }
            if (e2 <  dx) { err += dx; y0 += sy; }
        }
    }
    void fillCircle(int cx, int cy, int r, uint16_t c) {
        if (r < 0) return;
        for (int y = -r; y <= r; y++) {
            int span = (int)(sqrtf((float)(r * r - y * y)) + 0.5f);
            hline(cx - span, cy + y, span * 2 + 1, c);
        }
    }
    void drawCircle(int cx, int cy, int r, uint16_t c) {
        int x = r, y = 0, err = 1 - r;
        while (x >= y) {
            put(cx + x, cy + y, c); put(cx + y, cy + x, c);
            put(cx - y, cy + x, c); put(cx - x, cy + y, c);
            put(cx - x, cy - y, c); put(cx - y, cy - x, c);
            put(cx + y, cy - x, c); put(cx + x, cy - y, c);
            y++;
            if (err < 0) err += 2 * y + 1;
            else { x--; err += 2 * (y - x) + 1; }
        }
    }
    void roundRect(int x, int y, int rw, int rh, int r, uint16_t c, bool filled) {
        if (r * 2 > rw) r = rw / 2;
        if (r * 2 > rh) r = rh / 2;
        if (r < 1) { filled ? fillRect(x, y, rw, rh, c) : drawRect(x, y, rw, rh, c); return; }
        if (filled) {
            fillRect(x + r, y, rw - 2 * r, rh, c);
            fillRect(x, y + r, r, rh - 2 * r, c);
            fillRect(x + rw - r, y + r, r, rh - 2 * r, c);
            fillCircle(x + r, y + r, r, c);
            fillCircle(x + rw - r - 1, y + r, r, c);
            fillCircle(x + r, y + rh - r - 1, r, c);
            fillCircle(x + rw - r - 1, y + rh - r - 1, r, c);
        } else {
            hline(x + r, y, rw - 2 * r, c);
            hline(x + r, y + rh - 1, rw - 2 * r, c);
            vline(x, y + r, rh - 2 * r, c);
            vline(x + rw - 1, y + r, rh - 2 * r, c);
            drawCircle(x + r, y + r, r, c);
            drawCircle(x + rw - r - 1, y + r, r, c);
            drawCircle(x + r, y + rh - r - 1, r, c);
            drawCircle(x + rw - r - 1, y + rh - r - 1, r, c);
        }
    }
    void fillTriangle(int x0,int y0,int x1,int y1,int x2,int y2,uint16_t c) {
        int miny = y0 < y1 ? (y0 < y2 ? y0 : y2) : (y1 < y2 ? y1 : y2);
        int maxy = y0 > y1 ? (y0 > y2 ? y0 : y2) : (y1 > y2 ? y1 : y2);
        if (miny < 0) miny = 0;
        if (maxy >= h) maxy = h - 1;
        for (int y = miny; y <= maxy; y++) {
            // scanline: intersect the three edges, fill between extremes
            int xs[3], n = 0;
            int px[3] = {x0, x1, x2}, py[3] = {y0, y1, y2};
            for (int e = 0; e < 3; e++) {
                int ax = px[e], ay = py[e], bx = px[(e+1)%3], by = py[(e+1)%3];
                if (ay == by) continue;
                if ((y >= ay && y < by) || (y >= by && y < ay))
                    xs[n++] = ax + (bx - ax) * (y - ay) / (by - ay);
            }
            if (n < 2) continue;
            int lo = xs[0], hi = xs[0];
            for (int i = 1; i < n; i++) { if (xs[i] < lo) lo = xs[i]; if (xs[i] > hi) hi = xs[i]; }
            hline(lo, y, hi - lo + 1, c);
        }
    }

    // ---- text -------------------------------------------------------
    // Metrics chosen to sit close to TFT_eSPI's own fonts so that layouts
    // built against the real library still line up here.
    static void fontMetrics(uint8_t f, int& scale, int& adv, int& ht) {
        switch (f) {
            case 1:  scale = 1; adv = 6;  ht = 8;  break;
            case 2:  scale = 2; adv = 11; ht = 16; break;
            case 4:  scale = 3; adv = 16; ht = 26; break;
            case 6:  scale = 5; adv = 26; ht = 48; break;
            case 7:  scale = 5; adv = 26; ht = 48; break;
            case 8:  scale = 8; adv = 42; ht = 75; break;
            default: scale = 1; adv = 6;  ht = 8;  break;
        }
    }
    void glyph(int x, int y, char ch, int scale, uint16_t fg, uint16_t bg, bool opaque) {
        if (ch < 32 || ch > 126) ch = '?';
        const uint8_t* col = FONT6x8[(int)ch - 32];
        for (int cx = 0; cx < 6; cx++)
            for (int cy = 0; cy < 8; cy++) {
                bool on = (col[cx] >> cy) & 1;
                if (!on && !opaque) continue;
                uint16_t c = on ? fg : bg;
                if (scale == 1) put(x + cx, y + cy, c);
                else fillRect(x + cx * scale, y + cy * scale, scale, scale, c);
            }
    }
    int drawString(const char* s, int x, int y, uint8_t font,
                   uint8_t datum, uint16_t fg, uint16_t bg, bool opaque) {
        int scale, adv, ht; fontMetrics(font, scale, adv, ht);
        int n = (int)strlen(s);
        int tw = n * adv;
        switch (datum) {
            case TC_DATUM: x -= tw / 2; break;
            case TR_DATUM: x -= tw;     break;
            case ML_DATUM: y -= ht / 2; break;
            case MC_DATUM: x -= tw / 2; y -= ht / 2; break;
            case MR_DATUM: x -= tw;     y -= ht / 2; break;
            case BL_DATUM: y -= ht;     break;
            case BC_DATUM: x -= tw / 2; y -= ht;     break;
            case BR_DATUM: x -= tw;     y -= ht;     break;
            default: break;
        }
        for (int i = 0; i < n; i++)
            glyph(x + i * adv, y, s[i], scale, fg, bg, opaque);
        return tw;
    }
};

// ---------------------------------------------------------------------
class TFT_eSprite;

class TFT_eSPI {
public:
    SimCanvas cv;
    uint8_t   datum = TL_DATUM;
    uint16_t  fg = 0xFFFF, bg = 0x0000;
    bool      opaque = false;

    TFT_eSPI() { cv.buf = simPanel(); cv.w = SIM_W; cv.h = SIM_H; }

    void init()  { cv.fill(0); }
    void begin() { init(); }
    void setRotation(uint8_t r) { simRotation() = r; }
    int32_t width()  const { return SIM_W; }
    int32_t height() const { return SIM_H; }
    void fillScreen(uint32_t c) { cv.fill((uint16_t)c); }
    void invertDisplay(bool) {}

    void setTextDatum(uint8_t d) { datum = d; }
    void setTextColor(uint16_t f) { fg = f; opaque = false; }
    void setTextColor(uint16_t f, uint16_t b) { fg = f; bg = b; opaque = true; }
    int16_t drawString(const char* s, int32_t x, int32_t y, uint8_t font) {
        return cv.drawString(s, x, y, font, datum, fg, bg, opaque);
    }

    void drawPixel(int32_t x, int32_t y, uint32_t c) { cv.put(x, y, (uint16_t)c); }
    void fillRect(int32_t x,int32_t y,int32_t w,int32_t h,uint32_t c){ cv.fillRect(x,y,w,h,(uint16_t)c); }
    void drawRect(int32_t x,int32_t y,int32_t w,int32_t h,uint32_t c){ cv.drawRect(x,y,w,h,(uint16_t)c); }
    void drawFastHLine(int32_t x,int32_t y,int32_t n,uint32_t c){ cv.hline(x,y,n,(uint16_t)c); }
    void drawFastVLine(int32_t x,int32_t y,int32_t n,uint32_t c){ cv.vline(x,y,n,(uint16_t)c); }
    void drawLine(int32_t a,int32_t b,int32_t c2,int32_t d,uint32_t c){ cv.line(a,b,c2,d,(uint16_t)c); }
    void fillCircle(int32_t x,int32_t y,int32_t r,uint32_t c){ cv.fillCircle(x,y,r,(uint16_t)c); }
    void drawCircle(int32_t x,int32_t y,int32_t r,uint32_t c){ cv.drawCircle(x,y,r,(uint16_t)c); }
    void fillRoundRect(int32_t x,int32_t y,int32_t w,int32_t h,int32_t r,uint32_t c){ cv.roundRect(x,y,w,h,r,(uint16_t)c,true); }
    void drawRoundRect(int32_t x,int32_t y,int32_t w,int32_t h,int32_t r,uint32_t c){ cv.roundRect(x,y,w,h,r,(uint16_t)c,false); }
    void drawTriangle(int32_t x0,int32_t y0,int32_t x1,int32_t y1,int32_t x2,int32_t y2,uint32_t c){
        cv.line(x0,y0,x1,y1,(uint16_t)c); cv.line(x1,y1,x2,y2,(uint16_t)c); cv.line(x2,y2,x0,y0,(uint16_t)c); }
    void fillTriangle(int32_t x0,int32_t y0,int32_t x1,int32_t y1,int32_t x2,int32_t y2,uint32_t c){
        cv.fillTriangle(x0,y0,x1,y1,x2,y2,(uint16_t)c); }
    uint16_t color565(uint8_t r,uint8_t g,uint8_t b){ return ((r&0xF8)<<8)|((g&0xFC)<<3)|(b>>3); }
    uint8_t  readcommand8(uint8_t, uint8_t i) { return i == 2 ? 0x93 : i == 3 ? 0x41 : 0x00; }
};

// ---------------------------------------------------------------------
class TFT_eSprite {
public:
    SimCanvas cv;
    uint16_t* mem = nullptr;
    uint8_t   datum = TL_DATUM;
    uint16_t  fg = 0xFFFF, bg = 0x0000;
    bool      opaque = false;

    TFT_eSprite(TFT_eSPI*) {}
    ~TFT_eSprite() { delete[] mem; }

    void  setColorDepth(int) {}
    void  setTextWrap(bool) {}
    void* createSprite(int w, int h) {
        delete[] mem;
        mem = new uint16_t[(size_t)w * h];
        cv.buf = mem; cv.w = w; cv.h = h;
        return mem;
    }
    void fillSprite(uint16_t c) { cv.fill(c); }

    // Blit into the panel. This is the moment a band becomes visible,
    // exactly as pushing it over SPI would be on the real device.
    void pushSprite(int32_t x, int32_t y) {
        uint16_t* p = simPanel();
        for (int j = 0; j < cv.h; j++) {
            int py = y + j;
            if (py < 0 || py >= SIM_H) continue;
            for (int i = 0; i < cv.w; i++) {
                int px = x + i;
                if (px < 0 || px >= SIM_W) continue;
                p[py * SIM_W + px] = cv.buf[j * cv.w + i];
            }
        }
    }

    void setTextDatum(uint8_t d) { datum = d; }
    void setTextColor(uint16_t f) { fg = f; opaque = false; }
    void setTextColor(uint16_t f, uint16_t b) { fg = f; bg = b; opaque = true; }
    int16_t drawString(const char* s, int32_t x, int32_t y, uint8_t font) {
        return cv.drawString(s, x, y, font, datum, fg, bg, opaque);
    }

    void drawPixel(int32_t x,int32_t y,uint32_t c){ cv.put(x,y,(uint16_t)c); }
    void fillRect(int32_t x,int32_t y,int32_t w,int32_t h,uint32_t c){ cv.fillRect(x,y,w,h,(uint16_t)c); }
    void drawRect(int32_t x,int32_t y,int32_t w,int32_t h,uint32_t c){ cv.drawRect(x,y,w,h,(uint16_t)c); }
    void drawFastHLine(int32_t x,int32_t y,int32_t n,uint32_t c){ cv.hline(x,y,n,(uint16_t)c); }
    void drawFastVLine(int32_t x,int32_t y,int32_t n,uint32_t c){ cv.vline(x,y,n,(uint16_t)c); }
    void drawLine(int32_t a,int32_t b,int32_t c2,int32_t d,uint32_t c){ cv.line(a,b,c2,d,(uint16_t)c); }
    void fillCircle(int32_t x,int32_t y,int32_t r,uint32_t c){ cv.fillCircle(x,y,r,(uint16_t)c); }
    void drawCircle(int32_t x,int32_t y,int32_t r,uint32_t c){ cv.drawCircle(x,y,r,(uint16_t)c); }
    void fillRoundRect(int32_t x,int32_t y,int32_t w,int32_t h,int32_t r,uint32_t c){ cv.roundRect(x,y,w,h,r,(uint16_t)c,true); }
    void drawRoundRect(int32_t x,int32_t y,int32_t w,int32_t h,int32_t r,uint32_t c){ cv.roundRect(x,y,w,h,r,(uint16_t)c,false); }
    void fillTriangle(int32_t x0,int32_t y0,int32_t x1,int32_t y1,int32_t x2,int32_t y2,uint32_t c){
        cv.fillTriangle(x0,y0,x1,y1,x2,y2,(uint16_t)c); }
};

// Copy the panel out as 24-bit RGB, applying the rotation the firmware
// asked for -- so if TFT_ROTATION is 3 the preview really is upside down,
// which is the point of being able to see it.
inline void simReadRGB(uint8_t* rgb) {
    const uint16_t* p = simPanel();
    const bool flip = simFlip();
    for (int y = 0; y < SIM_H; y++)
        for (int x = 0; x < SIM_W; x++) {
            int sx = flip ? (SIM_W - 1 - x) : x;
            int sy = flip ? (SIM_H - 1 - y) : y;
            uint16_t c = p[sy * SIM_W + sx];
            uint8_t* o = rgb + (y * SIM_W + x) * 3;
            o[0] = (uint8_t)(((c >> 11) & 0x1F) * 255 / 31);
            o[1] = (uint8_t)(((c >> 5)  & 0x3F) * 255 / 63);
            o[2] = (uint8_t)(( c        & 0x1F) * 255 / 31);
        }
}
