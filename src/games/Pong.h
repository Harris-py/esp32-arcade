#pragma once
#include "../Game.h"
#include "../Audio.h"
#include "../Fx.h"

// =====================================================================
//  PONG DELUXE
// =====================================================================
// Pong is the right first game for a two-stick console: it needs exactly
// one analog axis per player, it is legible at 320x240, and everyone
// already knows the rules. The deluxe part is a dash on the button and
// three power-ups, which is enough to stop it going stale by round three.
//
//   Stick Y  move paddle
//   Button   dash (2.4x speed, 0.25 s, 1.2 s cooldown)
//   First to 7.

class PongGame : public Game {
public:
    const char* name()  const override { return "PONG DELUXE"; }
    const char* blurb() const override { return "Dash. Deflect. Do it again."; }
    const char* controls() const override { return "Stick: move   Button: dash"; }
    uint16_t    accent() const override { return C_G_PONG; }

    void icon(Gfx& g, int x, int y, int w, int h, float t) const override {
        int by = y + h / 2 + (int)((h / 2 - 6) * sinf(t * 6.2831853f));
        g.fillRoundRect(x + 3, y + h / 2 - 7, 3, 14, 1, C_P1);
        g.fillRoundRect(x + w - 6, y + h / 2 - 7, 3, 14, 1, C_P2);
        g.fillCircle(x + w / 2, by, 2, C_WHITE);
    }

    void reset(uint32_t seed) override {
        rng.seed(seed);
        memset(&s, 0, sizeof(s));
        for (int i = 0; i < 2; i++) {
            s.py[i] = COURT_Y + COURT_H * 0.5f;
            s.ph[i] = PADDLE_H * 0.5f;
        }
        s.phase = PH_SERVE;
        s.phaseT = 60;
        s.serveDir = (rng.next() & 1) ? 1 : -1;
        s.speed = BALL_SPEED0;
        centreBall();
        s.puNext = 260;
    }

    void update(const Pad& p1, const Pad& p2, float dt) override {
        s.frame++;
        const Pad* pd[2] = {&p1, &p2};

        // ---- paddles ------------------------------------------------
        for (int i = 0; i < 2; i++) {
            if (pd[i]->aDown && s.dashCd[i] == 0) {
                s.dashT[i]  = 8;
                s.dashCd[i] = 36;
                audio.play(i ? CUE_DASH_P2 : CUE_DASH_P1);
            }
            if (s.dashT[i])  s.dashT[i]--;
            if (s.dashCd[i]) s.dashCd[i]--;

            float spd = PADDLE_SPEED * (s.dashT[i] ? 2.4f : 1.0f);
            s.py[i] += pd[i]->fy() * spd * dt;
            s.py[i] = clampf(s.py[i], COURT_Y + s.ph[i],
                                      COURT_Y + COURT_H - s.ph[i]);

            // power-up paddle sizes decay back to normal
            if (s.phT[i]) { s.phT[i]--; if (!s.phT[i]) s.ph[i] = PADDLE_H * 0.5f; }
        }

        // ---- phases -------------------------------------------------
        if (s.phase != PH_PLAY) {
            if (s.phaseT) s.phaseT--;
            if (s.phase == PH_SERVE && s.phaseT == 0) {
                s.phase = PH_PLAY;
                float a = s.serveDir * 0.35f + rng.sym() * 0.30f;
                s.bvx = s.serveDir * cosf(a) * s.speed;
                s.bvy = sinf(a) * s.speed;
            }
            if (s.phase == PH_POINT && s.phaseT == 0) {
                if (s.score[0] >= WIN_SCORE || s.score[1] >= WIN_SCORE) {
                    s.phase  = PH_OVER;
                    s.winner = (s.score[0] > s.score[1]) ? 1 : 2;
                    s.phaseT = 0;
                    audio.sfxWin();
                } else {
                    s.phase = PH_SERVE; s.phaseT = 50;
                    s.speed = BALL_SPEED0;
                    centreBall();
                }
            }
            return;
        }

        // ---- ball ---------------------------------------------------
        s.bx += s.bvx * dt;
        s.by += s.bvy * dt;

        if (s.by < COURT_Y + BALL_R)            { s.by = COURT_Y + BALL_R;            s.bvy = -s.bvy; audio.sfxWall(); }
        if (s.by > COURT_Y + COURT_H - BALL_R)  { s.by = COURT_Y + COURT_H - BALL_R;  s.bvy = -s.bvy; audio.sfxWall(); }

        // Paddle collisions. Only tested when the ball is travelling
        // toward that paddle, so a ball that clips the back edge doesn't
        // get trapped inside it.
        // Both x values are the LEFT edge of the drawn paddle rect --
        // hitPaddle() derives the correct facing surface from dir. Passing
        // the right paddle's right edge here put its hit surface 6 px
        // behind the sprite and quietly gave P2 extra reach.
        if (s.bvx < 0) hitPaddle(0, PADDLE_X, +1);
        if (s.bvx > 0) hitPaddle(1, SCREEN_W - PADDLE_X - PADDLE_W, -1);

        // ---- power-ups ----------------------------------------------
        if (!s.puActive) {
            if (s.puNext) s.puNext--;
            else {
                s.puActive = 1;
                s.puType = rng.range(0, 3);
                s.puX = rng.range(SCREEN_W / 3, 2 * SCREEN_W / 3);
                s.puY = rng.range(COURT_Y + 20, COURT_Y + COURT_H - 20);
            }
        } else {
            float dx = s.bx - s.puX, dy = s.by - s.puY;
            if (dx * dx + dy * dy < (BALL_R + 9) * (BALL_R + 9)) {
                applyPowerup(s.lastHitter);
                s.puActive = 0;
                s.puNext = 240 + rng.range(0, 200);
                audio.sfxPowerup();
            }
        }

        // ---- goals ---------------------------------------------------
        if (s.bx < -12)            score(1);
        if (s.bx > SCREEN_W + 12)  score(0);
    }

    void draw(Gfx& g) override {
        // court frame + centre line
        g.drawRect(0, COURT_Y, SCREEN_W, COURT_H, C_DARKGREY);
        drawDashedVLine(g, SCREEN_W / 2 - 1, 9, C_GRID);

        drawScoreHeader(g, s.score[0], s.score[1]);

        // dash-charge pips under each score
        for (int i = 0; i < 2; i++) {
            int x = i ? SCREEN_W - 46 : 30;
            uint16_t c = s.dashCd[i] ? C_DARKGREY : (i ? C_P2 : C_P1);
            g.fillRect(x, 20, 16, 3, c);
        }

        // power-up
        if (s.puActive) {
            uint16_t c = puColour(s.puType);
            int r = 7 + ((s.frame >> 3) & 1);
            g.drawCircle((int)s.puX, (int)s.puY, r, c);
            g.fillCircle((int)s.puX, (int)s.puY, 3, c);
        }

        // paddles
        for (int i = 0; i < 2; i++) {
            int x = i ? SCREEN_W - PADDLE_X - PADDLE_W : PADDLE_X;
            uint16_t c = i ? C_P2 : C_P1;
            if (s.dashT[i]) c = C_WHITE;
            g.fillRoundRect(x, (int)(s.py[i] - s.ph[i]), PADDLE_W,
                            (int)(s.ph[i] * 2), 3, c);
        }

        // ball, with a velocity streak instead of a stored trail
        // (stored trails cost state bytes we would rather spend on gameplay)
        if (s.phase == PH_PLAY || s.phase == PH_POINT) {
            for (int t = 1; t <= 3; t++) {
                int tx = (int)(s.bx - s.bvx * 0.012f * t);
                int ty = (int)(s.by - s.bvy * 0.012f * t);
                g.fillCircle(tx, ty, BALL_R - t, Gfx::dim(C_WHITE, 150 - t * 40));
            }
            g.fillCircle((int)s.bx, (int)s.by, BALL_R, C_WHITE);
        }

        // overlays
        if (s.phase == PH_SERVE) {
            int n = s.phaseT / 17 + 1;
            g.textf(SCREEN_W / 2, SCREEN_H / 2 - 20, C_ACCENT, 7, TC_DATUM, "%d", n);
        } else if (s.phase == PH_OVER) {
            g.fillRect(40, 90, SCREEN_W - 80, 62, C_BLACK);
            g.drawRect(40, 90, SCREEN_W - 80, 62, s.winner == 1 ? C_P1 : C_P2);
            g.textf(SCREEN_W / 2, 100, s.winner == 1 ? C_P1 : C_P2, 4, TC_DATUM,
                    "PLAYER %d WINS", s.winner);
            g.text("press button", SCREEN_W / 2, 128, C_GREY, 2, TC_DATUM);
        }
    }

    void* stateBlob(uint16_t& len) override { len = sizeof(s); return &s; }
    bool  finished() const override { return s.phase == PH_OVER; }
    uint8_t winner() const override { return s.winner; }

private:
    enum { PH_SERVE = 0, PH_PLAY, PH_POINT, PH_OVER };

    static constexpr int   COURT_Y      = 26;
    static constexpr int   COURT_H      = SCREEN_H - 26;
    static constexpr int   PADDLE_X     = 10;
    static constexpr int   PADDLE_W     = 6;
    static constexpr int   PADDLE_H     = 44;
    static constexpr float PADDLE_SPEED = 210.0f;
    static constexpr int   BALL_R       = 4;
    static constexpr float BALL_SPEED0  = 165.0f;
    static constexpr float BALL_SPEEDMAX= 420.0f;
    static constexpr int   WIN_SCORE    = 7;

    struct S {
        float    py[2], ph[2];
        uint16_t phT[2];
        uint8_t  dashT[2], dashCd[2];
        float    bx, by, bvx, bvy, speed;
        uint8_t  score[2];
        float    puX, puY;
        uint16_t puNext;
        uint8_t  puType, puActive, lastHitter;
        int8_t   serveDir;
        uint8_t  phase, winner;
        uint16_t phaseT;
        uint32_t frame;
    } s;
    static_assert(sizeof(S) <= MAX_STATE_BYTES, "Pong state too big for ESP-NOW");

    Rng rng;   // host-only; never synced, never used in draw()

    void centreBall() {
        s.bx = SCREEN_W * 0.5f; s.by = COURT_Y + COURT_H * 0.5f;
        s.bvx = s.bvy = 0;
    }

    void score(int who) {
        s.score[who]++;
        s.serveDir = who ? -1 : 1;       // serve toward whoever conceded
        s.phase = PH_POINT; s.phaseT = 34;
        s.puActive = 0;
        for (int i = 0; i < 2; i++) { s.ph[i] = PADDLE_H * 0.5f; s.phT[i] = 0; }
        audio.sfxScore();
        fx.shake(9.0f);
        fx.confetti(who ? SCREEN_W * 0.75f : SCREEN_W * 0.25f, 60, 16,
                    who ? C_P2 : C_P1, C_WHITE);
    }

    void hitPaddle(int i, int px, int dir) {
        int face = (dir > 0) ? (px + PADDLE_W) : px;
        bool crossed = (dir > 0) ? (s.bx - BALL_R <= face && s.bx > face - 14)
                                 : (s.bx + BALL_R >= face && s.bx < face + 14);
        if (!crossed) return;
        if (fabsf(s.by - s.py[i]) > s.ph[i] + BALL_R) return;

        // Where you hit the paddle sets the bounce angle: dead centre goes
        // flat, the tips throw a steep ball. This is the whole game.
        float off = (s.by - s.py[i]) / (s.ph[i] + BALL_R);
        off = clampf(off, -1.0f, 1.0f);
        float ang = off * 1.02f;                       // up to ~58 degrees

        s.speed = fminf(s.speed * 1.055f, BALL_SPEEDMAX);
        if (s.dashT[i]) s.speed = fminf(s.speed * 1.10f, BALL_SPEEDMAX);

        s.bvx = dir * cosf(ang) * s.speed;
        s.bvy = sinf(ang) * s.speed;
        s.bx  = face + dir * (BALL_R + 1);
        s.lastHitter = i;
        audio.sfxBounce();
        fx.spray(s.bx, s.by, (float)dir, off, 6, i ? C_P2 : C_P1, 110);
        fx.shake(1.4f + s.speed * 0.006f);
    }

    void applyPowerup(uint8_t toucher) {
        int other = toucher ^ 1;
        switch (s.puType) {
            case 0:  s.ph[toucher] = PADDLE_H * 0.85f; s.phT[toucher] = 300; break;
            case 1:  s.ph[other]   = PADDLE_H * 0.30f; s.phT[other]   = 300; break;
            default: s.speed = fminf(s.speed * 1.45f, BALL_SPEEDMAX);        break;
        }
    }

    static uint16_t puColour(uint8_t t) {
        return t == 0 ? C_GREEN : (t == 1 ? C_DANGER : C_ACCENT);
    }
};
