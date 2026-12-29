#pragma once
// =====================================================================
//  Arduino  --  desktop stand-in
// =====================================================================
// Just enough of the Arduino and ESP32 runtime for the console firmware
// to build and run on a Mac or Linux box.
//
// Two things here are not merely stubs:
//   * millis() reads a clock the host controls, so a headless run can
//     step time deterministically instead of waiting in real time.
//   * analogRead()/digitalRead() read a virtual gamepad the host fills
//     in from the keyboard, which is what makes the sticks playable.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <stdlib.h>
#include <math.h>
#include <algorithm>

#ifndef PI
#define PI 3.1415926535897932384626433832795f
#endif
#define INPUT_PULLUP 2
#define INPUT        0
#define OUTPUT       1
#define LOW  0
#define HIGH 1
#define ADC_11db 3
#define F(x) (x)

using std::min;
using std::max;
template<class T> T constrain(T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }

// ---- clock the host drives -------------------------------------------
inline uint32_t& simClock() { static uint32_t t = 0; return t; }
inline void      simSetMillis(uint32_t t) { simClock() = t; }
inline void      simAdvance(uint32_t ms)  { simClock() += ms; }
inline uint32_t  millis() { return simClock(); }
inline uint32_t  micros() { return simClock() * 1000u; }
inline void      delay(uint32_t) {}          // never really sleep in the sim

// ---- virtual gamepad --------------------------------------------------
// Index 0..3 = P1 X, P1 Y, P2 X, P2 Y as raw 12-bit ADC counts.
// Index 0..1 of simBtn = P1, P2 buttons, true when pressed.
struct SimPad { uint16_t axis[4]; bool btn[2]; };
inline SimPad& simPad() {
    static SimPad p = { {2048, 2048, 2048, 2048}, {false, false} };
    return p;
}

inline void pinMode(int, int) {}
inline void analogSetPinAttenuation(int, int) {}
inline void analogReadResolution(int) {}

inline int analogRead(int pin) {
    SimPad& p = simPad();
    switch (pin) {
        case 32: return p.axis[0];
        case 33: return p.axis[1];
        case 34: return p.axis[2];
        case 35: return p.axis[3];
        default: return 2048;
    }
}
inline int digitalRead(int pin) {
    SimPad& p = simPad();
    if (pin == 13) return p.btn[0] ? LOW : HIGH;   // INPUT_PULLUP: low = pressed
    if (pin == 14) return p.btn[1] ? LOW : HIGH;
    return HIGH;
}

// ---- misc runtime ------------------------------------------------------
inline uint32_t esp_random() { return (uint32_t)rand() ^ ((uint32_t)rand() << 16); }
inline long random(long m) { return m ? rand() % m : 0; }
inline long random(long a, long b) { return b > a ? a + rand() % (b - a) : a; }
inline void randomSeed(uint32_t s) { srand(s); }
inline uint32_t getCpuFrequencyMhz() { return 240; }

struct SimEsp { uint32_t getFreeHeap() { return 250000; } };
static SimEsp ESP;

struct SimSerial {
    void begin(long) {}
    int  available() { return 0; }
    int  read() { return -1; }
    void println() { putchar('\n'); }
    void println(const char* s) { printf("%s\n", s); }
    void print(const char* s) { printf("%s", s); }
    void printf(const char* fmt, ...) {
        va_list ap; va_start(ap, fmt); vprintf(fmt, ap); va_end(ap);
    }
};
static SimSerial Serial;

typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(x)     ((void)0)
#define portEXIT_CRITICAL(x)      ((void)0)
#define portENTER_CRITICAL_ISR(x) ((void)0)
#define portEXIT_CRITICAL_ISR(x)  ((void)0)
#define ESP_IDF_VERSION_MAJOR 5
