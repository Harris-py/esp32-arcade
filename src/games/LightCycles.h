#pragma once
#include "../Game.h"
#include "../Audio.h"
#include "../Fx.h"

// =====================================================================
//  LIGHT CYCLES
// =====================================================================
// Tron. Two bikes leave solid walls behind them; last one alive scores.
//
//   Stick    turn (no reversing into your own wall)
//   Button   boost, once per round
//   First to 5 rounds.
//
// You get 40 turns per round and a meter showing how many are left. That
// limit started as a memory constraint -- the whole trail has to fit in
// one 250-byte radio packet -- and turned out to be the best rule in the
// game. It stops the "scribble in a corner and wait" opening, and the
// last ten seconds of a round are genuinely tense when you have two turns
// left and a wall coming.
//
// The trail is stored as a polyline of corner points, not a bitmap. That
// is 4 bytes per turn instead of 2688 bytes for the grid, it retransmits
// the entire trail in every packet (so a dropped packet heals itself
// instantly), and it draws faster as lines than as pixels.

class CycleGame : public Game {
public:
    const char* name()  const override { return "LIGHT CYCLES"; }
    const char* blurb() const override { return "40 turns. Spend them well."; }
    const char* controls() const override { return "Stick: turn   Button: boost"; }
    uint16_t    accent() const override { return C_G_CYCLE; }

    void icon(Gfx& g, int x, int y, int w, int h, float t) const override {
        int n = 4 + (int)(t * (w - 10));
        g.line(x + 4, y + 5, x + 4 + n / 2, y + 5, C_P1);
        g.line(x + 4 + n / 2, y + 5, x + 4 + n / 2, y + h - 6, C_P1);
        g.fillCircle(x + 4 + n / 2, y + h - 6, 2, C_WHITE);
        g.line(x + w - 5, y + h - 5, x + w - 5 - n / 3, y + h - 5, C_P2);
        g.fillCircle(x + w - 5 - n / 3, y + h - 5, 2, C_WHITE);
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

        // ---- steering (read every frame, applied on the next tick) ----
        for (int i = 0; i < 2; i++) {
            if (!s.alive[i]) continue;
            int8_t wx = 0, wy = 0;
            if (pd[i]->x >  60) wx =  1;
            if (pd[i]->x < -60) wx = -1;
            if (pd[i]->y >  60) wy =  1;
            if (pd[i]->y < -60) wy = -1;
            // diagonal input: keep whichever axis is a legal turn
            if (wx && wy) { if (abs(pd[i]->x) >= abs(pd[i]->y)) wy = 0; else wx = 0; }

            if ((wx || wy) && s.nt[i] < MAXT) {
                bool reverse = (wx == -s.dx[i] && wy == -s.dy[i]);
                bool same    = (wx ==  s.dx[i] && wy ==  s.dy[i]);
                if (!reverse && !same) { s.wx[i] = wx; s.wy[i] = wy; }
            }

            if (pd[i]->aDown && !s.boostUsed[i]) {
                s.boostUsed[i] = 1;
                s.boostT[i] = 30;
                audio.play(i ? CUE_BOOST_P2 : CUE_BOOST_P1);
            }
            if (s.boostT[i]) s.boostT[i]--;
        }

        // ---- tick ------------------------------------------------------
        s.tickAcc++;
        uint8_t period = tickPeriod();
        bool anyBoost = s.boostT[0] || s.boostT[1];
        if (anyBoost) period = (period > 1) ? period - 1 : 1;
        if (s.tickAcc < period) return;
        s.tickAcc = 0;

        for (int i = 0; i < 2; i++) {
            if (!s.alive[i]) continue;

            // commit a queued turn: record the corner, change direction
            if ((s.wx[i] || s.wy[i]) &&
                (s.wx[i] != s.dx[i] || s.wy[i] != s.dy[i])) {
                if (s.nt[i] < MAXT) {
                    s.tx[i][s.nt[i]] = s.hx[i];
                    s.ty[i][s.nt[i]] = s.hy[i];
                    s.nt[i]++;
                    s.dx[i] = s.wx[i]; s.dy[i] = s.wy[i];
                    audio.play(i ? CUE_TURN_P2 : CUE_TURN_P1);
                    fx.spark(cx(s.hx[i]), cy(s.hy[i]), 0, 0,
                             i ? C_P2 : C_P1, 10, 2);
                }
                s.wx[i] = s.wy[i] = 0;
            }

            int nx = s.hx[i] + s.dx[i];
            int ny = s.hy[i] + s.dy[i];

            if (nx < 0 || nx >= GW || ny < 0 || ny >= GH || grid[ny * GW + nx]) {
                s.alive[i] = 0;
                audio.sfxDeath();
                fx.burst(cx(s.hx[i]), cy(s.hy[i]), 16, i ? C_P2 : C_P1, 165, 28, 3);
                fx.burst(cx(s.hx[i]), cy(s.hy[i]), 8, C_ACCENT, 110, 22, 2);
                fx.shake(10.0f);
                continue;
            }
            s.hx[i] = nx; s.hy[i] = ny;
        }

        // Head-on: both moved into the same cell this tick. Mutual kill.
        if (s.alive[0] && s.alive[1] && s.hx[0] == s.hx[1] && s.hy[0] == s.hy[1]) {
            s.alive[0] = s.alive[1] = 0;
        }
        // mark occupancy only after both have moved, so neither gets an
        // unfair "I got there first" advantage on a tie
        for (int i = 0; i < 2; i++)
            if (s.alive[i]) grid[s.hy[i] * GW + s.hx[i]] = i + 1;

        if (!s.alive[0] || !s.alive[1]) {
            s.roundWinner = (s.alive[0] && !s.alive[1]) ? 1 :
                            (s.alive[1] && !s.alive[0]) ? 2 : 0;
            if (s.roundWinner) s.score[s.roundWinner - 1]++;
            s.phase = PH_ROUND;
            s.phaseT = 70;
        }
    }

    void draw(Gfx& g) override {
        g.drawRect(0, FIELD_Y - 1, SCREEN_W, FIELD_H + 2, C_GRID);

        for (int i = 0; i < 2; i++) {
            uint16_t c    = i ? C_P2 : C_P1;
            uint16_t cDim = i ? C_P2_DIM : C_P1_DIM;

            // trail: start -> each corner -> head
            int px = cx(s.sx[i]), py = cy(s.sy[i]);
            for (int k = 0; k < s.nt[i]; k++) {
                int qx = cx(s.tx[i][k]), qy = cy(s.ty[i][k]);
                g.thickLine(px, py, qx, qy, 3, cDim);
                g.line(px, py, qx, qy, c);
                px = qx; py = qy;
            }
            int hx = cx(s.hx[i]), hy = cy(s.hy[i]);
            g.thickLine(px, py, hx, hy, 3, cDim);
            g.line(px, py, hx, hy, c);

            if (s.alive[i]) {
                uint16_t hc = s.boostT[i] ? C_WHITE : c;
                g.fillCircle(hx, hy, 3, hc);
                if (s.boostT[i]) g.drawCircle(hx, hy, 5, C_ACCENT);
            } else {
                // little debris cross where they died
                g.line(hx - 4, hy - 4, hx + 4, hy + 4, C_DANGER);
                g.line(hx - 4, hy + 4, hx + 4, hy - 4, C_DANGER);
            }
        }

        // ---- HUD: score + remaining turns -----------------------------
        if (g.visible(0, FIELD_Y)) {
            g.textf(SCREEN_W / 2, 2, C_WHITE, 4, TC_DATUM, "%d - %d", s.score[0], s.score[1]);
            for (int i = 0; i < 2; i++) {
                uint16_t c = i ? C_P2 : C_P1;
                int left = MAXT - s.nt[i];
                int w = (left * 90) / MAXT;
                int x = i ? SCREEN_W - 6 - 90 : 6;
                g.drawRect(x, 8, 90, 7, Gfx::dim(c, 90));
                g.fillRect(i ? x + 90 - w : x, 8, w, 7, left < 8 ? C_DANGER : c);
                if (!s.boostUsed[i])
                    g.fillCircle(i ? SCREEN_W - 102 : 102, 11, 3, C_ACCENT);
            }
        }

        // ---- overlays ---------------------------------------------------
        if (s.phase == PH_COUNT) {
            g.textf(SCREEN_W / 2, SCREEN_H / 2 - 24, C_ACCENT, 7, TC_DATUM,
                    "%d", s.phaseT / 20 + 1);
        } else if (s.phase == PH_ROUND && s.phaseT > 6) {
            g.fillRect(80, 100, SCREEN_W - 160, 40, C_BLACK);
            g.drawRect(80, 100, SCREEN_W - 160, 40, C_GREY);
            if (s.roundWinner)
                g.textf(SCREEN_W / 2, 110, s.roundWinner == 1 ? C_P1 : C_P2, 4,
                        TC_DATUM, "P%d SCORES", s.roundWinner);
            else
                g.text("DOUBLE KO", SCREEN_W / 2, 110, C_GREY, 4, TC_DATUM);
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

    // The client renders from the polyline, but it also needs the local
    // occupancy grid rebuilt if it ever takes over simulation. Cheap
    // enough to just do it whenever fresh state lands.
    void rebuildGrid() {
        memset(grid, 0, sizeof(grid));
        for (int i = 0; i < 2; i++) {
            int px = s.sx[i], py = s.sy[i];
            for (int k = 0; k <= s.nt[i]; k++) {
                int qx = (k < s.nt[i]) ? s.tx[i][k] : s.hx[i];
                int qy = (k < s.nt[i]) ? s.ty[i][k] : s.hy[i];
                int sx = (qx > px) - (qx < px), sy = (qy > py) - (qy < py);
                while (px != qx || py != qy) {
                    if (px >= 0 && px < GW && py >= 0 && py < GH)
                        grid[py * GW + px] = i + 1;
                    px += sx; py += sy;
                }
                if (px >= 0 && px < GW && py >= 0 && py < GH)
                    grid[py * GW + px] = i + 1;
            }
        }
    }

private:
    enum { PH_COUNT = 0, PH_PLAY, PH_ROUND, PH_OVER };

    static constexpr int CELL    = 5;
    static constexpr int GW      = SCREEN_W / CELL;              // 64
    static constexpr int FIELD_Y = 28;
    static constexpr int GH      = (SCREEN_H - FIELD_Y) / CELL;  // 42
    static constexpr int FIELD_H = GH * CELL;                    // 210
    static constexpr int MAXT    = 40;
    static constexpr int WIN_ROUNDS = 5;

    struct S {
        uint8_t tx[2][MAXT], ty[2][MAXT];   // corner points  -> 160 bytes
        uint8_t nt[2];
        uint8_t sx[2], sy[2];               // spawn point (trail origin)
        uint8_t hx[2], hy[2];               // head
        int8_t  dx[2], dy[2];               // direction
        int8_t  wx[2], wy[2];               // queued turn
        uint8_t alive[2], score[2];
        uint8_t boostUsed[2], boostT[2];
        uint8_t tickAcc;
        uint8_t phase, winner, roundWinner;
        uint16_t phaseT;
        uint32_t frame;
    } s;
    static_assert(sizeof(S) <= MAX_STATE_BYTES, "Cycles state too big for ESP-NOW");

    uint8_t grid[GW * GH];    // 2688 B, host-only, never transmitted
    Rng     rng;

    static int cx(int gx) { return gx * CELL + CELL / 2; }
    static int cy(int gy) { return FIELD_Y + gy * CELL + CELL / 2; }

    // Speeds up as the round goes on: 4 frames/cell down to 2.
    uint8_t tickPeriod() const {
        uint32_t t = s.frame / 240;             // every ~8 s
        int p = 4 - (int)t;
        return (uint8_t)(p < 2 ? 2 : p);
    }

    void newRound(bool first) {
        memset(grid, 0, sizeof(grid));
        for (int i = 0; i < 2; i++) {
            s.sx[i] = s.hx[i] = i ? GW - 8 : 7;
            s.sy[i] = s.hy[i] = GH / 2;
            s.dx[i] = i ? -1 : 1;
            s.dy[i] = 0;
            s.wx[i] = s.wy[i] = 0;
            s.nt[i] = 0;
            s.alive[i] = 1;
            s.boostUsed[i] = 0;
            s.boostT[i] = 0;
            grid[s.hy[i] * GW + s.hx[i]] = i + 1;
        }
        s.tickAcc = 0;
        s.frame   = 0;
        s.phase   = PH_COUNT;
        s.phaseT  = 60;
        s.roundWinner = 0;
        if (first) { s.score[0] = s.score[1] = 0; s.winner = 0; }
    }
};
