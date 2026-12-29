#pragma once
#include "../Game.h"
#include "../Audio.h"
#include "../Fx.h"

// =====================================================================
//  BLOCK BREAKER          -- the co-operative one
// =====================================================================
// One ball, one brick field, two paddles and three shared lives. Each
// player guards their own half of the floor, with a little overlap in
// the middle so the handover is a real moment rather than a hard line.
//
// Every other game on this console is competitive. This one is here so
// the menu has something you can play *with* somebody instead of
// against them, and it changes the whole feel of a session.
//
//   Stick X   slide your paddle
//   Button    nudge — a short burst of speed to reach a far ball
//   Three levels, shared lives, shared score.
//
// The brick field is a bit field, not an array of structs: 60 bricks in
// 8 bytes. That is what keeps the whole game state inside the 240-byte
// wireless packet with room to spare.

class BreakerGame : public Game {
public:
    const char* name()  const override { return "BLOCK BREAKER"; }
    const char* blurb() const override { return "Two paddles, one ball, three lives."; }
    const char* mode()  const override { return "CO-OP"; }
    uint16_t    accent() const override { return C_G_BREAK; }
    const char* controls() const override { return "Stick: slide   Button: nudge"; }

    void icon(Gfx& g, int x, int y, int w, int h, float t) const override {
        for (int r = 0; r < 2; r++)
            for (int c = 0; c < 4; c++)
                g.fillRect(x + 2 + c * (w - 4) / 4, y + 3 + r * 6,
                           (w - 4) / 4 - 2, 4,
                           Gfx::dim(C_G_BREAK, 120 + r * 70));
        int bx = x + (int)(w * (0.5f + 0.34f * sinf(t * 6.2831853f)));
        g.fillCircle(bx, y + h - 11, 2, C_WHITE);
        g.fillRect(bx - 6, y + h - 5, 12, 3, C_G_BREAK);
    }

    void reset(uint32_t seed) override {
        rng.seed(seed);
        memset(&s, 0, sizeof(s));
        s.lives = 3;
        s.level = 1;
        buildLevel();
        serve();
        s.phase = PH_SERVE; s.phaseT = 55;
    }

    void update(const Pad& p1, const Pad& p2, float dt) override {
        s.frame++;
        const Pad* pd[2] = {&p1, &p2};

        for (int i = 0; i < 2; i++) {
            if (pd[i]->aDown && s.nudgeCd[i] == 0) {
                s.nudgeT[i] = 7; s.nudgeCd[i] = 30;
                audio.play(i ? CUE_DASH_P2 : CUE_DASH_P1);
            }
            if (s.nudgeT[i])  s.nudgeT[i]--;
            if (s.nudgeCd[i]) s.nudgeCd[i]--;

            float sp = PADDLE_SPEED * (s.nudgeT[i] ? 2.3f : 1.0f);
            s.px[i] += pd[i]->fx() * sp * dt;
            // Each player owns a half, with OVERLAP px of shared ground
            // in the middle. Without the overlap the middle is a dead
            // seam neither player can reach.
            float lo = i ? SCREEN_W * 0.5f - OVERLAP : PADDLE_W * 0.5f;
            float hi = i ? SCREEN_W - PADDLE_W * 0.5f : SCREEN_W * 0.5f + OVERLAP;
            s.px[i] = clampf(s.px[i], lo, hi);
        }

        if (s.phase == PH_OVER || s.phase == PH_WON) return;
        if (s.phase == PH_SERVE) {
            s.bx = s.px[0]; s.by = PADDLE_Y - 8;
            if (s.phaseT) { s.phaseT--; return; }
            float a = -1.15f + rng.unit() * 0.5f;
            s.bvx = cosf(a) * speed(); s.bvy = sinf(a) * speed();
            s.phase = PH_PLAY;
            return;
        }
        if (s.phase == PH_CLEAR) {
            if (s.phaseT) { s.phaseT--; return; }
            if (s.level >= LEVELS) { s.phase = PH_WON; audio.sfxWin(); return; }
            s.level++; buildLevel(); serve();
            s.phase = PH_SERVE; s.phaseT = 50;
            return;
        }

        // ---- ball, stepped in two halves so it cannot tunnel a brick --
        for (int step = 0; step < 2; step++) {
            float h = dt * 0.5f;
            s.bx += s.bvx * h;
            s.by += s.bvy * h;

            if (s.bx < FIELD_X + BALL_R)              { s.bx = FIELD_X + BALL_R; s.bvx = -s.bvx; wall(); }
            if (s.bx > SCREEN_W - FIELD_X - BALL_R)   { s.bx = SCREEN_W - FIELD_X - BALL_R; s.bvx = -s.bvx; wall(); }
            if (s.by < FIELD_Y + BALL_R)              { s.by = FIELD_Y + BALL_R; s.bvy = -s.bvy; wall(); }

            hitBricks();
            hitPaddles();
        }

        // ---- dropped ----------------------------------------------------
        if (s.by > SCREEN_H + 10) {
            s.lives--;
            fx.shake(7.0f);
            fx.burst(clampf(s.bx, 8, SCREEN_W - 8), SCREEN_H - 6, 14, C_DANGER, 150);
            audio.sfxDeath();
            if (s.lives <= 0) { s.phase = PH_OVER; }
            else { serve(); s.phase = PH_SERVE; s.phaseT = 45; }
        }
    }

    void draw(Gfx& g) override {
        // ---- bricks ----------------------------------------------------
        for (int r = 0; r < ROWS; r++) {
            int by = BRICK_Y + r * (BRICK_H + 2);
            if (!g.visible(by, by + BRICK_H)) continue;
            for (int c = 0; c < COLS; c++) {
                if (!brick(r, c)) continue;
                int bx = FIELD_X + 2 + c * BRICK_W;
                uint16_t col = ROWCOL[r];
                g.fillRect(bx, by, BRICK_W - 3, BRICK_H, col);
                g.fillRect(bx, by, BRICK_W - 3, 2, Gfx::lighten(col, 90));
            }
        }

        // ---- side walls ------------------------------------------------
        g.fillRect(0, FIELD_Y, FIELD_X, SCREEN_H - FIELD_Y, C_PANEL);
        g.fillRect(SCREEN_W - FIELD_X, FIELD_Y, FIELD_X, SCREEN_H - FIELD_Y, C_PANEL);
        g.fillRect(0, FIELD_Y, SCREEN_W, 2, C_PANEL);

        // ---- paddles ---------------------------------------------------
        for (int i = 0; i < 2; i++) {
            uint16_t c = i ? C_P2 : C_P1;
            if (s.nudgeT[i]) c = C_WHITE;
            int x = (int)s.px[i] - PADDLE_W / 2;
            g.fillRoundRect(x, PADDLE_Y, PADDLE_W, PADDLE_H, 3, c);
            g.fillRect(x + 4, PADDLE_Y + 1, PADDLE_W - 8, 1, Gfx::lighten(c, 120));
        }

        // ---- ball ------------------------------------------------------
        if (s.phase != PH_OVER && s.phase != PH_WON) {
            for (int t = 1; t <= 3; t++)
                g.fillCircle((int)(s.bx - s.bvx * 0.010f * t),
                             (int)(s.by - s.bvy * 0.010f * t),
                             BALL_R - t + 1, Gfx::dim(C_G_BREAK, 130 - t * 35));
            g.fillCircle((int)s.bx, (int)s.by, BALL_R, C_WHITE);
        }

        // ---- HUD -------------------------------------------------------
        if (g.visible(0, FIELD_Y)) {
            g.fillRect(0, 0, SCREEN_W, FIELD_Y, C_BLACK);
            g.textf(8, 4, C_GREY, 2, TL_DATUM, "LEVEL %d", s.level);
            g.textf(SCREEN_W / 2, 2, C_G_BREAK, 4, TC_DATUM, "%d", s.score);
            for (int i = 0; i < 3; i++)
                g.fillCircle(SCREEN_W - 14 - i * 14, 12, 5,
                             i < s.lives ? C_DANGER : C_DARKGREY);
        }

        // ---- overlays ----------------------------------------------------
        if (s.phase == PH_SERVE && s.phaseT > 4) {
            g.textOutlined("GET READY", SCREEN_W / 2, 150, C_WHITE, 4, TC_DATUM);
        } else if (s.phase == PH_CLEAR) {
            g.textOutlined("LEVEL CLEAR", SCREEN_W / 2, 120, C_G_BREAK, 4, TC_DATUM);
        } else if (s.phase == PH_OVER || s.phase == PH_WON) {
            bool won = (s.phase == PH_WON);
            g.fillRoundRect(52, 86, SCREEN_W - 104, 74, 6, C_BLACK);
            g.drawRoundRect(52, 86, SCREEN_W - 104, 74, 6, won ? C_G_BREAK : C_DANGER);
            g.text(won ? "ALL LEVELS CLEAR" : "OUT OF LIVES",
                   SCREEN_W / 2, 98, won ? C_G_BREAK : C_DANGER, 4, TC_DATUM);
            g.textf(SCREEN_W / 2, 124, C_WHITE, 2, TC_DATUM, "score %d", s.score);
            g.text("press button", SCREEN_W / 2, 142, C_GREY, 2, TC_DATUM);
        }
    }

    void* stateBlob(uint16_t& len) override { len = sizeof(s); return &s; }
    bool  finished() const override { return s.phase == PH_OVER || s.phase == PH_WON; }
    uint8_t winner() const override { return 0; }        // co-op: nobody loses

private:
    enum { PH_SERVE = 0, PH_PLAY, PH_CLEAR, PH_OVER, PH_WON };

    static constexpr int COLS = 12, ROWS = 5;
    static constexpr int FIELD_X = 6, FIELD_Y = 24;
    static constexpr int BRICK_W = (SCREEN_W - FIELD_X * 2 - 4) / COLS;
    static constexpr int BRICK_H = 11;
    static constexpr int BRICK_Y = 40;
    static constexpr int PADDLE_W = 46, PADDLE_H = 7, PADDLE_Y = 214;
    static constexpr float PADDLE_SPEED = 235.0f;
    static constexpr int BALL_R = 3;
    static constexpr float OVERLAP = 26.0f;
    static constexpr int LEVELS = 3;

    struct S {
        uint8_t  bits[8];          // 60 bricks, one bit each
        float    px[2];
        float    bx, by, bvx, bvy;
        uint16_t score;
        uint8_t  nudgeT[2], nudgeCd[2];
        uint8_t  lives, level, phase, pad;
        uint16_t phaseT;
        uint32_t frame;
    } s;
    static_assert(sizeof(S) <= MAX_STATE_BYTES, "Breaker state too big for ESP-NOW");

    Rng rng;
    static const uint16_t ROWCOL[ROWS];

    float speed() const { return 158.0f + 26.0f * (s.level - 1); }

    bool brick(int r, int c) const {
        int i = r * COLS + c;
        return (s.bits[i >> 3] >> (i & 7)) & 1;
    }
    void clearBrick(int r, int c) {
        int i = r * COLS + c;
        s.bits[i >> 3] &= ~(1 << (i & 7));
    }

    void buildLevel() {
        memset(s.bits, 0, sizeof(s.bits));
        for (int r = 0; r < ROWS; r++)
            for (int c = 0; c < COLS; c++) {
                // Level 1 is solid; later levels punch gaps so the ball
                // can escape upward and rattle, which is the good bit.
                bool on = true;
                if (s.level == 2) on = !((r + c) % 5 == 0);
                if (s.level >= 3) on = !((r * 3 + c) % 4 == 0);
                if (on) { int i = r * COLS + c; s.bits[i >> 3] |= (1 << (i & 7)); }
            }
    }
    int bricksLeft() const {
        int n = 0;
        for (int i = 0; i < ROWS * COLS; i++)
            if ((s.bits[i >> 3] >> (i & 7)) & 1) n++;
        return n;
    }

    void serve() {
        s.px[0] = SCREEN_W * 0.27f;
        s.px[1] = SCREEN_W * 0.73f;
        s.bx = s.px[0]; s.by = PADDLE_Y - 8;
        s.bvx = s.bvy = 0;
        s.nudgeT[0] = s.nudgeT[1] = 0;
    }

    void wall() { audio.sfxWall(); fx.spark(s.bx, s.by, 0, 0, C_GREY, 8, 2); }

    void hitBricks() {
        int c = (int)((s.bx - FIELD_X - 2) / BRICK_W);
        int r = (int)((s.by - BRICK_Y) / (BRICK_H + 2));
        if (r < 0 || r >= ROWS || c < 0 || c >= COLS) return;
        if (!brick(r, c)) return;

        clearBrick(r, c);
        s.score += (ROWS - r) * 10;
        audio.sfxBounce();

        int bx = FIELD_X + 2 + c * BRICK_W + BRICK_W / 2;
        int by = BRICK_Y + r * (BRICK_H + 2) + BRICK_H / 2;
        fx.burst(bx, by, 7, ROWCOL[r], 110, 20, 2);
        fx.shake(2.2f);

        // Reflect on the shallower axis of penetration -- the cheap
        // approximation that feels right in every brick game.
        float cx = bx, cy = by;
        if (fabsf(s.bx - cx) / (BRICK_W * 0.5f) > fabsf(s.by - cy) / (BRICK_H * 0.5f))
            s.bvx = -s.bvx;
        else
            s.bvy = -s.bvy;

        if (bricksLeft() == 0) {
            s.phase = PH_CLEAR; s.phaseT = 70;
            s.score += 250;
            audio.sfxScore();
            fx.confetti(SCREEN_W / 2, 60, 20, C_G_BREAK, C_WHITE);
        }
    }

    void hitPaddles() {
        if (s.bvy < 0) return;
        if (s.by + BALL_R < PADDLE_Y || s.by - BALL_R > PADDLE_Y + PADDLE_H) return;
        for (int i = 0; i < 2; i++) {
            float dx = s.bx - s.px[i];
            if (fabsf(dx) > PADDLE_W * 0.5f + BALL_R) continue;
            float off = clampf(dx / (PADDLE_W * 0.5f), -1.0f, 1.0f);
            float sp  = fminf(sqrtf(s.bvx * s.bvx + s.bvy * s.bvy) * 1.02f, 430.0f);
            float ang = -1.5708f + off * 1.05f;
            s.bvx = cosf(ang) * sp;
            s.bvy = sinf(ang) * sp;
            s.by  = PADDLE_Y - BALL_R - 1;
            audio.sfxBounce();
            fx.spray(s.bx, PADDLE_Y, off, -1, 5, i ? C_P2 : C_P1, 90);
            return;
        }
    }
};

const uint16_t BreakerGame::ROWCOL[BreakerGame::ROWS] = {
    C_DANGER, 0xFD20, C_ACCENT, C_GREEN, C_P1
};
