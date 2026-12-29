#pragma once
#include "Gfx.h"
#include "Game.h"

// =====================================================================
//  Fx  --  particles and screen shake
// =====================================================================
// Deliberately NOT part of any game's state struct.
//
// Every game keeps its whole simulation in one POD blob that has to fit
// in a 240-byte ESP-NOW packet. Forty particles would be 600 bytes on
// their own and would blow that budget instantly. But particles are
// cosmetic: if the two consoles show slightly different sparks nobody
// can tell, and nothing about the game diverges. So the effects live
// out here in the engine, are never transmitted, and are free.
//
// The same reasoning applies to screen shake, which is applied by the
// renderer as a drawing offset rather than by moving anything real.

struct Fx {
    static const int MAXP = 48;

    struct P {
        float    x, y, vx, vy;
        uint16_t col;
        uint8_t  life, life0, size;
        bool     fade;      // shrink as well as dim
    };

    P     p[MAXP];
    int   next = 0;
    float shakeAmt = 0;
    int   ox = 0, oy = 0;
    Rng   rng;

    void reset() {
        for (int i = 0; i < MAXP; i++) p[i].life = 0;
        shakeAmt = 0; ox = oy = 0;
    }

    // ---- emitters ----------------------------------------------------
    void spark(float x, float y, float vx, float vy, uint16_t col,
               uint8_t life, uint8_t size = 2, bool fade = true) {
        P& q = p[next];
        next = (next + 1) % MAXP;          // oldest particle is recycled
        q.x = x; q.y = y; q.vx = vx; q.vy = vy;
        q.col = col; q.life = q.life0 = life; q.size = size; q.fade = fade;
    }

    // A burst in every direction -- impacts, explosions, pickups.
    void burst(float x, float y, int n, uint16_t col, float speed,
               uint8_t life = 22, uint8_t size = 2) {
        for (int i = 0; i < n; i++) {
            float a = rng.unit() * 6.2831853f;
            float s = speed * (0.45f + rng.unit() * 0.55f);
            spark(x, y, cosf(a) * s, sinf(a) * s, col,
                  (uint8_t)(life * (0.6f + rng.unit() * 0.6f)), size);
        }
    }

    // A cone, for directional hits -- bounces, ricochets, thrust.
    void spray(float x, float y, float dirX, float dirY, int n,
               uint16_t col, float speed, uint8_t life = 16) {
        float base = atan2f(dirY, dirX);
        for (int i = 0; i < n; i++) {
            float a = base + (rng.unit() - 0.5f) * 1.4f;
            float s = speed * (0.4f + rng.unit() * 0.7f);
            spark(x, y, cosf(a) * s, sinf(a) * s, col,
                  (uint8_t)(life * (0.6f + rng.unit() * 0.7f)), 2);
        }
    }

    // Confetti that falls -- used on a scored point.
    void confetti(float x, float y, int n, uint16_t a, uint16_t b) {
        for (int i = 0; i < n; i++) {
            float ang = -1.57f + (rng.unit() - 0.5f) * 2.2f;
            float s = 60 + rng.unit() * 90;
            P& q = p[next]; next = (next + 1) % MAXP;
            q.x = x; q.y = y;
            q.vx = cosf(ang) * s; q.vy = sinf(ang) * s;
            q.col = (rng.next() & 1) ? a : b;
            q.life = q.life0 = 40 + (rng.next() % 20);
            q.size = 2; q.fade = false;      // confetti keeps its size
        }
    }

    void shake(float amount) { if (amount > shakeAmt) shakeAmt = amount; }

    // ---- per-frame ---------------------------------------------------
    void update(float dt) {
        for (int i = 0; i < MAXP; i++) {
            P& q = p[i];
            if (!q.life) continue;
            q.life--;
            q.x += q.vx * dt;
            q.y += q.vy * dt;
            q.vy += 180.0f * dt;                 // gravity
            q.vx *= 0.985f; q.vy *= 0.985f;
        }
        if (shakeAmt > 0.05f) {
            // Random offset each frame, decaying. Two frames never match,
            // which is what sells it as an impact rather than a slide.
            ox = (int)((rng.unit() - 0.5f) * 2.0f * shakeAmt);
            oy = (int)((rng.unit() - 0.5f) * 2.0f * shakeAmt);
            shakeAmt *= 0.82f;
        } else {
            shakeAmt = 0; ox = oy = 0;
        }
    }

    // Pure: reads particle state, draws, changes nothing. Safe to call
    // once per band like every other draw().
    void draw(Gfx& g) const {
        for (int i = 0; i < MAXP; i++) {
            const P& q = p[i];
            if (!q.life) continue;
            uint8_t t = (uint8_t)(255u * q.life / (q.life0 ? q.life0 : 1));
            uint16_t c = Gfx::dim(q.col, t < 40 ? 40 : t);
            int s = q.size;
            if (q.fade && t < 110) s = 1;
            if (s <= 1) g.px((int)q.x, (int)q.y, c);
            else        g.fillRect((int)q.x - s / 2, (int)q.y - s / 2, s, s, c);
        }
    }

    int live() const {
        int n = 0;
        for (int i = 0; i < MAXP; i++) if (p[i].life) n++;
        return n;
    }
};

extern Fx fx;
