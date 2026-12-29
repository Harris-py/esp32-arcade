#pragma once
#include "../Game.h"
#include "../Audio.h"
#include "../Fx.h"

// =====================================================================
//  GEM RUSH             -- the fast one
// =====================================================================
// Gems fall, you catch them, bombs cost you. First to the target wins.
//
// The other five games are all about controlling space. This one is
// pure reaction, and it is the only one where both players can be doing
// well at the same time — which makes it the best opener when somebody
// has never held the console before. Rules explain themselves in about
// two seconds.
//
//   Stick X   run
//   Button    dash — a short burst, on a cooldown
//   First to 30 points.
//
// Bombs are worth -4 and stun you briefly, so the interesting decision
// is whether a gem sitting just past a bomb is worth the risk.

class GemGame : public Game {
public:
    const char* name()  const override { return "GEM RUSH"; }
    const char* blurb() const override { return "Catch gems. Avoid bombs."; }
    uint16_t    accent() const override { return C_G_GEM; }
    const char* controls() const override { return "Stick: run   Button: dash"; }

    void icon(Gfx& g, int x, int y, int w, int h, float t) const override {
        for (int i = 0; i < 3; i++) {
            float ph = fmodf(t + i * 0.33f, 1.0f);
            int gx = x + 5 + i * (w - 12) / 2;
            int gy = y + 3 + (int)(ph * (h - 12));
            uint16_t c = (i == 1) ? C_ACCENT : C_G_GEM;
            g.fillTriangle(gx, gy - 3, gx - 3, gy + 1, gx + 3, gy + 1, c);
            g.fillTriangle(gx, gy + 4, gx - 3, gy + 1, gx + 3, gy + 1, Gfx::dim(c, 170));
        }
        g.fillRoundRect(x + w / 2 - 7, y + h - 6, 14, 4, 2, C_P1);
    }

    void reset(uint32_t seed) override {
        rng.seed(seed);
        memset(&s, 0, sizeof(s));
        s.x[0] = SCREEN_W * 0.33f;
        s.x[1] = SCREEN_W * 0.67f;
        s.phase = PH_COUNT; s.phaseT = 60;
        s.spawnIn = 10;
    }

    void update(const Pad& p1, const Pad& p2, float dt) override {
        s.frame++;
        const Pad* pd[2] = {&p1, &p2};

        if (s.phase == PH_OVER) return;
        if (s.phase == PH_COUNT) { if (s.phaseT) { s.phaseT--; return; } s.phase = PH_PLAY; return; }

        // ---- players -----------------------------------------------------
        for (int i = 0; i < 2; i++) {
            if (s.stun[i]) { s.stun[i]--; continue; }
            if (pd[i]->aDown && s.dashCd[i] == 0) {
                s.dashT[i] = 8; s.dashCd[i] = 40;
                audio.play(i ? CUE_DASH_P2 : CUE_DASH_P1);
                fx.spray(s.x[i], FLOOR + 6, -pd[i]->fx(), 0, 5, i ? C_P2 : C_P1, 70);
            }
            if (s.dashT[i])  s.dashT[i]--;
            if (s.dashCd[i]) s.dashCd[i]--;

            float sp = RUN * (s.dashT[i] ? 2.5f : 1.0f);
            s.x[i] += pd[i]->fx() * sp * dt;
            s.x[i] = clampf(s.x[i], CATCH_W * 0.5f, SCREEN_W - CATCH_W * 0.5f);
        }

        // ---- spawn -------------------------------------------------------
        if (s.spawnIn) s.spawnIn--;
        else {
            spawn();
            // Ramp up: the gap between drops shrinks as the round goes on.
            int base = 15 - (int)(s.frame / 300);
            if (base < 6) base = 6;
            s.spawnIn = base + (rng.next() % 6);
        }

        // ---- items -------------------------------------------------------
        for (int i = 0; i < NITEM; i++) {
            Item& it = s.item[i];
            if (!it.live) continue;
            it.y += it.vy * dt;

            if (it.y > FLOOR - 6) {
                for (int pl = 0; pl < 2; pl++) {
                    if (fabsf(it.x - s.x[pl]) > CATCH_W * 0.5f) continue;
                    collect(pl, it);
                    it.live = 0;
                    break;
                }
            }
            if (it.live && it.y > SCREEN_H + 8) it.live = 0;
        }

        if (s.score[0] >= TARGET || s.score[1] >= TARGET) {
            s.phase  = PH_OVER;
            s.winner = (s.score[0] > s.score[1]) ? 1 : 2;
            audio.sfxWin();
            fx.confetti(SCREEN_W / 2, 40, 24, C_G_GEM, C_ACCENT);
        }
    }

    void draw(Gfx& g) override {
        // ---- floor -------------------------------------------------------
        g.fillRect(0, FLOOR + 12, SCREEN_W, SCREEN_H - FLOOR - 12, C_PANEL);
        g.fillRect(0, FLOOR + 12, SCREEN_W, 2, C_DARKGREY);

        // ---- falling items -----------------------------------------------
        for (int i = 0; i < NITEM; i++) {
            const Item& it = s.item[i];
            if (!it.live) continue;
            int x = (int)it.x, y = (int)it.y;
            if (it.kind == BOMB) {
                g.fillCircle(x, y, 5, C_DANGER);
                g.fillCircle(x - 1, y - 1, 2, Gfx::lighten(C_DANGER, 130));
                g.line(x, y - 5, x + 3, y - 9, C_ACCENT);
            } else {
                uint16_t c = (it.kind == BIG) ? C_ACCENT : C_G_GEM;
                int r = (it.kind == BIG) ? 6 : 4;
                g.fillTriangle(x, y - r, x - r, y + r / 2, x + r, y + r / 2, c);
                g.fillTriangle(x, y + r, x - r, y + r / 2, x + r, y + r / 2, Gfx::dim(c, 165));
                g.line(x - r + 1, y + r / 2, x, y - r + 1, Gfx::lighten(c, 110));
            }
        }

        // ---- catchers ------------------------------------------------------
        for (int i = 0; i < 2; i++) {
            uint16_t c = i ? C_P2 : C_P1;
            if (s.stun[i] && ((s.stun[i] >> 2) & 1)) c = C_DANGER;
            if (s.dashT[i]) c = C_WHITE;
            int x = (int)s.x[i];
            g.fillRoundRect(x - CATCH_W / 2, FLOOR, CATCH_W, 9, 3, c);
            g.fillRect(x - CATCH_W / 2 + 3, FLOOR + 1, CATCH_W - 6, 1, Gfx::lighten(c, 130));
            // little body under the basket, so it reads as a character
            g.fillRect(x - 3, FLOOR + 9, 6, 7, Gfx::dim(c, 150));
        }

        // ---- HUD -------------------------------------------------------------
        if (g.visible(0, 24)) {
            g.fillRect(0, 0, SCREEN_W, 22, C_BLACK);
            for (int i = 0; i < 2; i++) {
                uint16_t c = i ? C_P2 : C_P1;
                int x = i ? SCREEN_W - 96 : 8;
                int w = (int)(88.0f * clampf((float)s.score[i] / TARGET, 0, 1));
                g.drawRect(x, 6, 88, 10, Gfx::dim(c, 90));
                g.fillRect(i ? x + 88 - w : x, 6, w, 10, c);
                g.textf(i ? x - 6 : x + 94, 4, c, 2, i ? TR_DATUM : TL_DATUM, "%d", s.score[i]);
            }
            g.textf(SCREEN_W / 2, 8, C_GREY, 1, TC_DATUM, "FIRST TO %d", TARGET);
        }

        // ---- overlays -----------------------------------------------------------
        if (s.phase == PH_COUNT) {
            g.textOutlined("GEM RUSH", SCREEN_W / 2, 100, C_G_GEM, 4, TC_DATUM);
            g.textf(SCREEN_W / 2, 128, C_WHITE, 4, TC_DATUM, "%d", s.phaseT / 20 + 1);
        } else if (s.phase == PH_OVER) {
            uint16_t c = s.winner == 1 ? C_P1 : C_P2;
            g.fillRoundRect(52, 90, SCREEN_W - 104, 62, 6, C_BLACK);
            g.drawRoundRect(52, 90, SCREEN_W - 104, 62, 6, c);
            g.textf(SCREEN_W / 2, 100, c, 4, TC_DATUM, "PLAYER %d WINS", s.winner);
            g.text("press button", SCREEN_W / 2, 128, C_GREY, 2, TC_DATUM);
        }
    }

    void* stateBlob(uint16_t& len) override { len = sizeof(s); return &s; }
    bool  finished() const override { return s.phase == PH_OVER; }
    uint8_t winner() const override { return s.winner; }

private:
    enum { PH_COUNT = 0, PH_PLAY, PH_OVER };
    enum { SMALL = 0, BIG, BOMB };

    static constexpr int   NITEM   = 10;
    static constexpr int   FLOOR   = 200;
    static constexpr int   CATCH_W = 34;
    static constexpr float RUN     = 205.0f;
    static constexpr int   TARGET  = 30;

    struct Item { float x, y, vy; uint8_t kind, live, pad0, pad1; };

    struct S {
        Item     item[NITEM];
        float    x[2];
        uint8_t  score[2], dashT[2], dashCd[2], stun[2];
        uint16_t spawnIn;
        uint8_t  phase, winner;
        uint16_t phaseT;
        uint32_t frame;
    } s;
    static_assert(sizeof(S) <= MAX_STATE_BYTES, "GemRush state too big for ESP-NOW");

    Rng rng;

    void spawn() {
        for (int i = 0; i < NITEM; i++) {
            if (s.item[i].live) continue;
            Item& it = s.item[i];
            it.x = 14 + rng.unit() * (SCREEN_W - 28);
            it.y = 26;
            int roll = rng.range(0, 100);
            it.kind = (roll < 18) ? BOMB : (roll < 38) ? BIG : SMALL;
            it.vy = 74 + rng.unit() * 46 + s.frame * 0.004f;
            it.live = 1;
            return;
        }
    }

    void collect(int pl, Item& it) {
        uint16_t c = pl ? C_P2 : C_P1;
        if (it.kind == BOMB) {
            s.score[pl] = (s.score[pl] > 4) ? s.score[pl] - 4 : 0;
            s.stun[pl] = 26;
            audio.sfxHit();
            fx.burst(it.x, it.y, 12, C_DANGER, 150, 24, 3);
            fx.shake(6.0f);
        } else {
            int pts = (it.kind == BIG) ? 3 : 1;
            s.score[pl] += pts;
            audio.play(it.kind == BIG ? CUE_POWERUP : CUE_BLIP);
            fx.burst(it.x, it.y, it.kind == BIG ? 9 : 5,
                     it.kind == BIG ? C_ACCENT : C_G_GEM, 95, 18, 2);
            if (it.kind == BIG) fx.shake(1.6f);
            fx.spark(it.x, it.y, 0, -40, c, 16, 2);
        }
    }
};
