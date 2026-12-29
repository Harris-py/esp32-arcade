#pragma once
#include "../Game.h"
#include "../Audio.h"
#include "../Fx.h"

// =====================================================================
//  SUMO ARENA
// =====================================================================
// Momentum game. You are a heavy puck on a shrinking disc of ice; knock
// the other puck off. Nothing to aim, nothing to shoot -- it's all about
// reading where the opponent is committed and hitting them there.
//
//   Stick    thrust (analog -- feathering matters)
//   Button   charge (0.3 s of triple thrust and double knockback, 1.5 s cooldown)
//   First to 5.
//
// This is the game that most rewards a real analog stick, which is why
// it's here: on a d-pad it would be unplayable, and it makes the two
// KY-023s feel like a deliberate choice rather than a cheap one.

class SumoGame : public Game {
public:
    const char* name()  const override { return "SUMO ARENA"; }
    const char* blurb() const override { return "Shrinking ice. Heavy pucks."; }
    const char* controls() const override { return "Stick: thrust   Button: charge"; }
    uint16_t    accent() const override { return C_G_SUMO; }

    void icon(Gfx& g, int x, int y, int w, int h, float t) const override {
        g.drawCircle(x + w / 2, y + h / 2, h / 2 - 2, Gfx::dim(C_GREY, 120));
        int d = (int)(6 * sinf(t * 6.2831853f));
        g.fillCircle(x + w / 2 - 7 - d, y + h / 2, 5, C_P1);
        g.fillCircle(x + w / 2 + 7 + d, y + h / 2, 5, C_P2);
    }

    void reset(uint32_t seed) override {
        rng.seed(seed);
        memset(&s, 0, sizeof(s));
        newRound(true);
    }

    void update(const Pad& p1, const Pad& p2, float dt) override {
        s.frame++;
        const Pad* pd[2] = {&p1, &p2};

        if (s.phase == PH_OVER) return;
        if (s.phase == PH_ROUND) {
            if (s.phaseT) { s.phaseT--; return; }
            if (s.score[0] >= WIN_ROUNDS || s.score[1] >= WIN_ROUNDS) {
                s.phase  = PH_OVER;
                s.winner = s.score[0] > s.score[1] ? 1 : 2;
                audio.sfxWin();
            } else newRound(false);
            return;
        }
        if (s.phase == PH_COUNT) {
            if (s.phaseT) { s.phaseT--; return; }
            s.phase = PH_PLAY;
            return;
        }

        // ---- arena shrinks -------------------------------------------
        s.roundT++;
        if (s.roundT > 90) {   // 3 s grace, then close in
            s.radius -= SHRINK_RATE * dt;
            if (s.radius < R_MIN) s.radius = R_MIN;
        }

        // ---- input & motion -------------------------------------------
        for (int i = 0; i < 2; i++) {
            if (s.out[i]) continue;

            if (pd[i]->aDown && s.dashCd[i] == 0) {
                s.dashT[i]  = 9;
                s.dashCd[i] = 45;
                audio.play(i ? CUE_DASH_P2 : CUE_DASH_P1);
            }
            if (s.dashT[i])  s.dashT[i]--;
            if (s.dashCd[i]) s.dashCd[i]--;

            float boost = s.dashT[i] ? 3.0f : 1.0f;
            s.vx[i] += pd[i]->fx() * ACCEL * boost * dt;
            s.vy[i] += pd[i]->fy() * ACCEL * boost * dt;

            // Friction is per-frame-rate-independent-ish; at 30 fps this
            // is a slow, weighty glide, which is the feel we want.
            float f = powf(FRICTION, dt * 60.0f);
            s.vx[i] *= f; s.vy[i] *= f;

            float sp = sqrtf(s.vx[i] * s.vx[i] + s.vy[i] * s.vy[i]);
            if (sp > MAX_SPEED) { s.vx[i] *= MAX_SPEED / sp; s.vy[i] *= MAX_SPEED / sp; }

            s.x[i] += s.vx[i] * dt;
            s.y[i] += s.vy[i] * dt;
        }

        collide();

        // ---- falling off ----------------------------------------------
        // Both pucks can leave the ice on the same frame -- a head-on
        // charge does it regularly. Mark first, judge second: resolving
        // inside the loop awarded the round to BOTH players, which let
        // the match end 5-5 and handed the win to whichever side the
        // tie-break happened to prefer.
        bool wentOut[2] = {false, false};
        int outs = 0;
        for (int i = 0; i < 2; i++) {
            if (s.out[i]) continue;
            float dx = s.x[i] - CX, dy = s.y[i] - CY;
            if (sqrtf(dx * dx + dy * dy) > s.radius + PUCK_R * 0.6f) {
                s.out[i] = 1;
                wentOut[i] = true;
                outs++;
                fx.burst(s.x[i], s.y[i], 16, i ? C_P2 : C_P1, 175, 30, 3);
                fx.shake(9.0f);
            }
        }
        if (outs) {
            s.roundWinner = (outs == 2) ? 0 : (wentOut[0] ? 2 : 1);
            if (s.roundWinner) { s.score[s.roundWinner - 1]++; audio.sfxScore(); }
            else               audio.sfxDeath();
            s.phase  = PH_ROUND;
            s.phaseT = 70;
        }
    }

    void draw(Gfx& g) override {
        int r = (int)s.radius;

        // arena: outer danger ring, then the ice
        g.fillCircle(CX, CY, r + 3, C_DANGER);
        g.fillCircle(CX, CY, r, C_BG);
        g.drawCircle(CX, CY, r, C_GREY);
        g.drawCircle(CX, CY, r - 1, C_DARKGREY);
        // centre mark
        g.drawCircle(CX, CY, 14, C_GRID);
        g.line(CX - 4, CY, CX + 4, CY, C_GRID);
        g.line(CX, CY - 4, CX, CY + 4, C_GRID);

        // pucks
        for (int i = 0; i < 2; i++) {
            if (s.out[i]) continue;
            uint16_t c = i ? C_P2 : C_P1;
            int px = (int)s.x[i], py = (int)s.y[i];

            if (s.dashT[i]) g.drawCircle(px, py, PUCK_R + 3, C_WHITE);
            g.fillCircle(px, py, PUCK_R, c);
            g.fillCircle(px, py, PUCK_R - 4, Gfx::dim(c, 110));

            // velocity whisker -- reads as weight and helps you lead a hit
            g.line(px, py, px + (int)(s.vx[i] * 0.06f),
                           py + (int)(s.vy[i] * 0.06f), C_WHITE);
        }

        // ---- HUD --------------------------------------------------------
        if (g.visible(0, 22)) {
            g.textf(SCREEN_W / 2, 1, C_WHITE, 4, TC_DATUM, "%d - %d", s.score[0], s.score[1]);
            for (int i = 0; i < 2; i++) {
                uint16_t c = i ? C_P2 : C_P1;
                int x = i ? SCREEN_W - 62 : 8;
                int w = 54 - (s.dashCd[i] * 54) / 46;
                g.drawRect(x, 8, 54, 6, Gfx::dim(c, 90));
                g.fillRect(x, 8, w, 6, s.dashCd[i] ? Gfx::dim(c, 140) : c);
            }
        }

        // ---- overlays ----------------------------------------------------
        if (s.phase == PH_COUNT) {
            g.textf(SCREEN_W / 2, CY - 24, C_ACCENT, 7, TC_DATUM, "%d", s.phaseT / 20 + 1);
        } else if (s.phase == PH_ROUND && s.phaseT > 6) {
            g.fillRect(80, 100, SCREEN_W - 160, 40, C_BLACK);
            g.drawRect(80, 100, SCREEN_W - 160, 40, C_GREY);
            if (s.roundWinner)
                g.textf(SCREEN_W / 2, 110, s.roundWinner == 1 ? C_P1 : C_P2, 4,
                        TC_DATUM, "P%d SCORES", s.roundWinner);
            else
                g.text("BOTH OUT", SCREEN_W / 2, 110, C_GREY, 4, TC_DATUM);
        } else if (s.phase == PH_OVER) {
            g.fillRect(50, 90, SCREEN_W - 100, 62, C_BLACK);
            g.drawRect(50, 90, SCREEN_W - 100, 62, s.winner == 1 ? C_P1 : C_P2);
            g.textf(SCREEN_W / 2, 100, s.winner == 1 ? C_P1 : C_P2, 4, TC_DATUM,
                    "PLAYER %d WINS", s.winner);
            g.text("press button", SCREEN_W / 2, 128, C_GREY, 2, TC_DATUM);
        }
    }

    void* stateBlob(uint16_t& len) override { len = sizeof(s); return &s; }
    bool  finished() const override { return s.phase == PH_OVER; }
    uint8_t winner() const override { return s.winner; }

private:
    enum { PH_COUNT = 0, PH_PLAY, PH_ROUND, PH_OVER };

    static constexpr int   CX = SCREEN_W / 2;
    static constexpr int   CY = 24 + (SCREEN_H - 24) / 2;
    static constexpr float R_MAX = 100.0f;
    static constexpr float R_MIN = 42.0f;
    static constexpr float SHRINK_RATE = 5.0f;    // px/s
    static constexpr int   PUCK_R = 13;
    static constexpr float ACCEL     = 340.0f;
    static constexpr float FRICTION  = 0.965f;
    static constexpr float MAX_SPEED = 260.0f;
    static constexpr int   WIN_ROUNDS = 5;

    struct S {
        float    x[2], y[2], vx[2], vy[2];
        float    radius;
        uint8_t  score[2], dashT[2], dashCd[2], out[2];
        uint16_t roundT;
        uint8_t  phase, winner, roundWinner, pad;
        uint16_t phaseT;
        uint32_t frame;
    } s;
    static_assert(sizeof(S) <= MAX_STATE_BYTES, "Sumo state too big for ESP-NOW");

    Rng rng;

    // Equal-mass elastic collision along the contact normal, plus a bonus
    // impulse for whoever is charging. Charging into a stationary opponent
    // is the kill move; charging into a charge is a coin flip.
    void collide() {
        float dx = s.x[1] - s.x[0], dy = s.y[1] - s.y[0];
        float d2 = dx * dx + dy * dy;
        float minD = PUCK_R * 2.0f;
        if (d2 >= minD * minD || d2 < 0.001f) return;

        float d = sqrtf(d2);
        float nx = dx / d, ny = dy / d;

        // de-overlap, half each
        float pen = (minD - d) * 0.5f;
        s.x[0] -= nx * pen; s.y[0] -= ny * pen;
        s.x[1] += nx * pen; s.y[1] += ny * pen;

        // relative velocity along the normal
        float rvx = s.vx[1] - s.vx[0], rvy = s.vy[1] - s.vy[0];
        float vn  = rvx * nx + rvy * ny;
        if (vn > 0) return;                 // already separating

        float e = 1.35f;                    // >1: collisions add energy, on purpose
        float j = -(1.0f + e) * vn * 0.5f;

        if (s.dashT[0]) j *= 1.9f;
        if (s.dashT[1]) j *= 1.9f;

        s.vx[0] -= j * nx; s.vy[0] -= j * ny;
        s.vx[1] += j * nx; s.vy[1] += j * ny;

        audio.play(fabsf(j) > 90.0f ? CUE_BIGTHUD : CUE_THUD);
        // Impact scales with the collision impulse, so a gentle nudge
        // barely registers and a full charge is unmistakable.
        float mag = fminf(fabsf(j) / 60.0f, 4.0f);
        float mx = (s.x[0] + s.x[1]) * 0.5f, my = (s.y[0] + s.y[1]) * 0.5f;
        fx.burst(mx, my, (int)(4 + mag * 3), C_WHITE, 70 + mag * 45,
                 (uint8_t)(14 + mag * 4), 2);
        fx.shake(1.5f + mag * 2.6f);
    }

    void newRound(bool first) {
        s.radius = R_MAX;
        s.roundT = 0;
        for (int i = 0; i < 2; i++) {
            s.x[i] = CX + (i ? 52 : -52);
            s.y[i] = CY;
            s.vx[i] = s.vy[i] = 0;
            s.out[i] = 0;
            s.dashT[i] = 0; s.dashCd[i] = 0;
        }
        s.phase  = PH_COUNT;
        s.phaseT = 60;
        s.roundWinner = 0;
        if (first) { s.score[0] = s.score[1] = 0; s.winner = 0; }
    }
};
