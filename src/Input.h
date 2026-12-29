#pragma once
#include <Arduino.h>
#include "Config.h"

// =====================================================================
//  Pad  -- one frame of input from one player
// =====================================================================
// x/y are -127..127. This is deliberately int8: it is what goes over the
// air to the other console, and it keeps the packet tiny.
struct Pad {
    int8_t  x = 0, y = 0;   // analog, centre = 0
    bool    a = false;      // button held
    bool    aDown = false;  // button went down this frame
    bool    aUp   = false;  // button released this frame

    // Digital taps, for menus. True on the frame the stick crosses in.
    bool    left = false, right = false, up = false, down = false;

    float   fx() const { return x / 127.0f; }
    float   fy() const { return y / 127.0f; }
    bool    idle() const { return x == 0 && y == 0 && !a; }
};

// How an axis looked during calibration. Reported on the stick screen
// and over serial, because "it moves on its own" has several very
// different causes and the spread tells them apart.
enum AxisStatus : uint8_t { AX_OK = 0, AX_NOISY, AX_IMPLAUSIBLE, AX_FLOATING };

// =====================================================================
//  Input
// =====================================================================
class Input {
public:
    void begin() {
        pinMode(P1_SW_PIN, INPUT_PULLUP);
        pinMode(P2_SW_PIN, INPUT_PULLUP);
        // 11 dB attenuation = full 0..3.3 V range on the ADC.
        analogSetPinAttenuation(P1_X_PIN, ADC_11db);
        analogSetPinAttenuation(P1_Y_PIN, ADC_11db);
        analogSetPinAttenuation(P2_X_PIN, ADC_11db);
        analogSetPinAttenuation(P2_Y_PIN, ADC_11db);
        analogReadResolution(12);
        calibrate();
    }

    // Sample the resting position and call that centre. Sticks are cheap
    // and their neutral point is nowhere near 2048; assuming it is gives
    // permanent drift, which feels exactly like a broken game.
    // Hands off the sticks while this runs (~250 ms at boot).
    void calibrate() {
        const uint8_t pin[4] = { P1_X_PIN, P1_Y_PIN, P2_X_PIN, P2_Y_PIN };

        // ADC warm-up. The first conversions after an attenuation change
        // come back wrong on the ESP32, and averaging those into the
        // centre bakes a permanent offset into every later reading --
        // which shows up as a stick that "moves by itself".
        for (int w = 0; w < 12; w++) {
            for (int i = 0; i < 4; i++) (void)analogRead(pin[i]);
            delay(2);
        }

        const int N = 25;
        uint16_t s[N];
        for (int i = 0; i < 4; i++) {
            for (int k = 0; k < N; k++) { s[k] = analogRead(pin[i]); delay(2); }
            for (int a = 1; a < N; a++) {            // insertion sort
                uint16_t v = s[a]; int b = a - 1;
                while (b >= 0 && s[b] > v) { s[b + 1] = s[b]; b--; }
                s[b + 1] = v;
            }
            // Median, not mean: one bad sample shifts a mean but cannot
            // move a median.
            uint16_t med = s[N / 2];
            spreadRaw[i] = s[N - 1] - s[0];

            // Classify the axis. The SPREAD is the useful signal here, not
            // the absolute value: a connected potentiometer sitting still
            // is quiet (a handful of counts), while an unconnected ADC1
            // pin -- and GPIO 34/35 are input-only with no pull-up, so
            // they float freely -- wanders over hundreds of counts. That
            // wandering is what "the joystick moves by itself" actually
            // looks like from in here.
            if      (spreadRaw[i] > 600)                status[i] = AX_FLOATING;
            else if (med < 1000 || med > 3100)          status[i] = AX_IMPLAUSIBLE;
            else if (spreadRaw[i] > 120)                status[i] = AX_NOISY;
            else                                        status[i] = AX_OK;

            // Only refuse the measurement when it is unusable. A merely
            // noisy axis still has a valid centre.
            center[i] = (status[i] >= AX_IMPLAUSIBLE) ? 2048 : med;
        }
    }

    void update() {
        readPad(0, P1_X_PIN, P1_Y_PIN, P1_SW_PIN,
                P1_X_INVERT, P1_Y_INVERT, P1_SWAP_XY);
        readPad(1, P2_X_PIN, P2_Y_PIN, P2_SW_PIN,
                P2_X_INVERT, P2_Y_INVERT, P2_SWAP_XY);
    }

    const Pad& pad(int i) const { return pads[i]; }

    // Raw values, for the calibration screen.
    uint16_t raw(int i)      const { return lastRaw[i]; }
    uint16_t centreOf(int i) const { return center[i]; }
    uint16_t spreadOf(int i) const { return spreadRaw[i]; }   // noise at rest
    uint8_t  statusOf(int i) const { return status[i]; }
    bool     suspectAxis(int i) const { return status[i] >= AX_IMPLAUSIBLE; }
    static const char* statusName(uint8_t s) {
        return s == AX_OK ? "ok" : s == AX_NOISY ? "noisy"
             : s == AX_IMPLAUSIBLE ? "centre implausible" : "NOT CONNECTED?";
    }

    // True if anything about the sticks looks wrong enough that the menu
    // would be unusable -- an implausible centre, or an axis that already
    // reads off-centre with nobody touching it.
    bool looksWrong() const {
        for (int i = 0; i < 4; i++) if (status[i] >= AX_IMPLAUSIBLE) return true;
        return pads[0].x || pads[0].y || pads[1].x || pads[1].y;
    }

    // One line per axis, for the serial log.
    void report() const {
        static const char* nm[4] = { "P1 X", "P1 Y", "P2 X", "P2 Y" };
        const Pad* p[4] = { &pads[0], &pads[0], &pads[1], &pads[1] };
        Serial.println("[sticks] axis   raw  centre  spread  decoded");
        for (int i = 0; i < 4; i++) {
            int dec = (i & 1) ? p[i]->y : p[i]->x;
            Serial.printf("         %-5s %4u    %4u    %4u   %6d   %s\n",
                          nm[i], lastRaw[i], center[i], spreadRaw[i], dec,
                          statusName(status[i]));
        }
    }

    // How long P1's button has been held, in ms. 0 if not held.
    uint32_t holdMs(int i) const {
        return pads[i].a ? (millis() - downAt[i]) : 0;
    }

private:
    Pad      pads[2];
    uint16_t center[4]    = {2048, 2048, 2048, 2048};
    uint16_t lastRaw[4]   = {0, 0, 0, 0};
    uint16_t spreadRaw[4] = {0, 0, 0, 0};
    uint8_t  status[4]    = {0, 0, 0, 0};
    bool     prevBtn[2] = {false, false};
    uint32_t downAt[2]  = {0, 0};
    int8_t   prevDir[2][2] = {{0, 0}, {0, 0}};   // [pad][axis] for taps
    uint32_t repeatAt[2][2] = {{0, 0}, {0, 0}};

    // Median of N reads. One outlier sample from a noisy rail turns into a
    // visible twitch otherwise, and averaging doesn't remove it -- median does.
    static uint16_t readMedian(uint8_t pin) {
#if STICK_SAMPLES <= 1
        return analogRead(pin);
#else
        uint16_t s[STICK_SAMPLES];
        for (int i = 0; i < STICK_SAMPLES; i++) s[i] = analogRead(pin);
        for (int i = 1; i < STICK_SAMPLES; i++) {      // insertion sort
            uint16_t v = s[i]; int j = i - 1;
            while (j >= 0 && s[j] > v) { s[j + 1] = s[j]; j--; }
            s[j + 1] = v;
        }
        return s[STICK_SAMPLES / 2];
#endif
    }

    static int8_t axis(int raw, int centre, bool invert) {
        int d = raw - centre;
        if (d > -STICK_DEADZONE && d < STICK_DEADZONE) return 0;
        d -= (d > 0) ? STICK_DEADZONE : -STICK_DEADZONE;   // no jump at the edge
        int v = (d * 127) / (STICK_RANGE - STICK_DEADZONE);
        v = constrain(v, -127, 127);
        return invert ? -v : v;
    }

    void readPad(int i, uint8_t px, uint8_t py, uint8_t pb,
                 bool ix, bool iy, bool swap) {
        Pad& p = pads[i];
        uint16_t rx = readMedian(px);
        uint16_t ry = readMedian(py);
        lastRaw[i * 2 + 0] = rx;
        lastRaw[i * 2 + 1] = ry;

        int8_t ax = axis(rx, center[i * 2 + 0], ix);
        int8_t ay = axis(ry, center[i * 2 + 1], iy);

        // An unwired axis is not "some value" -- GPIO 34/35 are input-only
        // with no pull-up, so the pin floats and wanders across the whole
        // range. Passing that through as stick movement is worse than
        // passing nothing, so an axis that failed the connection check
        // reads a hard zero. The stick screen still reports it as
        // NOT CONNECTED, but the games see a dead stick instead of a
        // possessed one. Clamp before the swap, since status is indexed
        // by the physical pin.
        if (status[i * 2 + 0] == AX_FLOATING) ax = 0;
        if (status[i * 2 + 1] == AX_FLOATING) ay = 0;

        if (swap) { int8_t t = ax; ax = ay; ay = t; }
        p.x = ax; p.y = ay;

        // ---- button, with edge detection ----
        bool now = (digitalRead(pb) == LOW);
        p.aDown = now && !prevBtn[i];
        p.aUp   = !now && prevBtn[i];
        p.a     = now;
        if (p.aDown) downAt[i] = millis();
        prevBtn[i] = now;

        // ---- digital taps with key-repeat, for menu navigation ----
        p.left = p.right = p.up = p.down = false;
        tap(i, 0, ax, p.left, p.right);
        tap(i, 1, ay, p.up,   p.down);
    }

    void tap(int i, int ax, int8_t v, bool& neg, bool& pos) {
        const int8_t TH = 70;              // must push most of the way
        int8_t dir = (v < -TH) ? -1 : (v > TH ? 1 : 0);
        uint32_t now = millis();
        if (dir != prevDir[i][ax]) {
            if (dir < 0) neg = true;
            if (dir > 0) pos = true;
            repeatAt[i][ax] = now + 380;   // initial delay before repeat
        } else if (dir != 0 && now >= repeatAt[i][ax]) {
            if (dir < 0) neg = true; else pos = true;
            repeatAt[i][ax] = now + 110;   // repeat rate
        }
        prevDir[i][ax] = dir;
    }
};

extern Input input;
