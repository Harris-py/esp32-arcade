#pragma once
#include "Gfx.h"
#include "Input.h"

// =====================================================================
//  Deterministic RNG
// =====================================================================
// Both consoles must generate the identical arena from the identical seed,
// so we cannot use random() (its state differs per boot). xorshift32 is
// four instructions and perfectly good for scattering rocks.
struct Rng {
    uint32_t s = 0x9E3779B9u;
    void     seed(uint32_t v) { s = v ? v : 0x9E3779B9u; }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    int      range(int a, int b) { return a + (int)(next() % (uint32_t)(b - a)); }
    float    unit() { return (next() >> 8) * (1.0f / 16777216.0f); }   // 0..1
    float    sym()  { return unit() * 2.0f - 1.0f; }                   // -1..1
};

// =====================================================================
//  Game interface
// =====================================================================
// The one rule that makes wireless play free: every game keeps ALL of its
// mutable state inside a single plain-old-data struct, and hands a pointer
// to it back through stateBlob(). The host memcpy's that struct into an
// ESP-NOW packet, the client memcpy's it back out. No per-game
// serialisation code, no field-by-field packing, nothing to forget when
// you add a variable.
//
// The price: no pointers, no floats-that-must-match-exactly across builds,
// and sizeof(state) <= MAX_STATE_BYTES. Each game static_asserts this.
class Game {
public:
    virtual ~Game() {}

    virtual const char* name()  const = 0;
    virtual const char* blurb() const = 0;

    // Menu presentation. accent() is the game's signature colour; the
    // card, the icon and the game's own chrome all use it so the menu
    // and the game look like the same product.
    virtual uint16_t    accent() const = 0;
    virtual const char* mode()   const { return "2P VERSUS"; }

    // Drawn small, inside the menu card. Gets a box to fill and a phase
    // in 0..1 so it can animate. Pure, like every other draw.
    virtual void icon(Gfx& g, int x, int y, int w, int h, float t) const = 0;

    // seed is broadcast by the host so both sides build the same arena.
    virtual void reset(uint32_t seed) = 0;

    // Simulation. Only ever called on the host (or in local play).
    virtual void update(const Pad& p1, const Pad& p2, float dt) = 0;

    // Called BAND_COUNT times per frame, once per horizontal strip.
    // MUST be pure: no state changes, no millis(), no rng.
    virtual void draw(Gfx& g) = 0;

    // The POD state block, for wireless sync.
    virtual void* stateBlob(uint16_t& len) = 0;

    virtual bool    finished() const = 0;
    virtual uint8_t winner()   const { return 0; }   // 0 none, 1 P1, 2 P2

    // Optional: drawn under the game as a hint on the first few seconds.
    virtual const char* controls() const { return "Stick to move  -  Button to act"; }
};

// Shared helpers ------------------------------------------------------

// Centre-line / arena chrome that several games reuse.
inline void drawDashedVLine(Gfx& g, int x, int step, uint16_t c) {
    for (int y = 0; y < SCREEN_H; y += step * 2)
        g.fillRect(x, y, 2, step, c);
}

inline void drawScoreHeader(Gfx& g, int s1, int s2, const char* mid = nullptr) {
    if (!g.visible(0, 26)) return;
    g.number(s1, 60,  2, C_P1, 4, TC_DATUM);
    g.number(s2, 260, 2, C_P2, 4, TC_DATUM);
    if (mid) g.text(mid, SCREEN_W / 2, 6, C_GREY, 2, TC_DATUM);
}

inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}
