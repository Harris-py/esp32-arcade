#pragma once
#include "../Game.h"
#include "../Audio.h"
#include "../Fx.h"

// =====================================================================
//  TANK DUEL
// =====================================================================
// Push the stick where you want to go and the tank turns to face it --
// no separate rotate/thrust controls, because a single stick doing both
// is how every good twin-stick-minus-one-stick game handles it.
//
// Bullets ricochet twice, which turns the maze into the actual weapon:
// most kills come from a bank shot, not a straight line.
//
//   Stick    drive (direction = heading, deflection = throttle)
//   Button   fire
//   3 hits per tank, first to 5 rounds.
//
// Maze note: the arena is generated from the shared seed and mirrored
// left-to-right, so neither side gets the better cover, and both consoles
// build a byte-identical map without sending a single wall over the air.

class TankGame : public Game {
public:
    const char* name()  const override { return "TANK DUEL"; }
    const char* blurb() const override { return "Bank shots win rounds."; }
    const char* controls() const override { return "Stick: drive   Button: fire"; }
    uint16_t    accent() const override { return C_G_TANK; }

    void icon(Gfx& g, int x, int y, int w, int h, float t) const override {
        int cx = x + w / 3, cy = y + h / 2;
        g.fillCircle(cx, cy, 6, C_P1);
        g.fillRect(cx, cy - 1, 9, 3, C_P1);
        int sx = x + w / 3 + 10 + (int)((w * 0.45f) * fmodf(t * 1.6f, 1.0f));
        if (sx < x + w - 3) g.fillCircle(sx, cy, 2, C_ACCENT);
        g.fillRect(x + w - 8, cy - 7, 5, 14, Gfx::dim(C_P2, 150));
    }

    void reset(uint32_t seed) override {
        rng.seed(seed);
        memset(&s, 0, sizeof(s));
        buildMaze();
        newRound(true);
    }

    void update(const Pad& p1, const Pad& p2, float dt) override {
        s.frame++;
        const Pad* pd[2] = {&p1, &p2};

        if (s.phase == PH_OVER) return;
        if (s.phase == PH_ROUND) {
            if (s.phaseT) { s.phaseT--; return; }
            if (s.score[0] >= WIN_ROUNDS || s.score[1] >= WIN_ROUNDS) {
                s.phase = PH_OVER;
                s.winner = s.score[0] > s.score[1] ? 1 : 2;
                audio.sfxWin();
            } else {
                newRound(false);
            }
            return;
        }

        // ---- tanks ---------------------------------------------------
        for (int i = 0; i < 2; i++) {
            if (s.hp[i] <= 0) continue;
            float sx = pd[i]->fx(), sy = pd[i]->fy();
            float mag = sqrtf(sx * sx + sy * sy);

            if (mag > 0.22f) {
                float want = atan2f(sy, sx);
                // shortest-way turn toward the stick direction
                float d = wrapPi(want - s.ang[i]);
                float step = TURN_RATE * dt;
                s.ang[i] += clampf(d, -step, step);
                s.ang[i] = wrapPi(s.ang[i]);

                // Throttle scales with how far you push AND how well the
                // tank is already pointing the right way -- you cannot
                // slingshot sideways, you have to commit to a direction.
                float aim = cosf(d);
                if (aim > 0) {
                    float v = TANK_SPEED * fminf(mag, 1.0f) * aim;
                    moveTank(i, cosf(s.ang[i]) * v * dt, sinf(s.ang[i]) * v * dt);
                    if ((s.frame & 7) == 0) audio.sfxThrust();
                }
            }

            if (s.cd[i]) s.cd[i]--;
            if (pd[i]->aDown && s.cd[i] == 0) { fire(i); s.cd[i] = FIRE_CD; }
            if (s.hitT[i]) s.hitT[i]--;
        }

        // ---- bullets -------------------------------------------------
        for (int b = 0; b < NBULLET; b++) {
            Bullet& bu = s.b[b];
            if (!bu.life) continue;
            bu.life--;

            // step axes independently so we know which one to reflect
            float nx = bu.x + bu.vx * dt;
            if (solidAt(nx, bu.y)) { bu.vx = -bu.vx; bounce(bu); }
            else bu.x = nx;

            float ny = bu.y + bu.vy * dt;
            if (solidAt(bu.x, ny)) { bu.vy = -bu.vy; bounce(bu); }
            else bu.y = ny;

            if (bu.x < 1 || bu.x > SCREEN_W - 1) { bu.vx = -bu.vx; bounce(bu); }
            if (bu.y < FIELD_Y + 1 || bu.y > FIELD_Y + FIELD_H - 1) { bu.vy = -bu.vy; bounce(bu); }

            for (int i = 0; i < 2; i++) {
                if (s.hp[i] <= 0) continue;
                // Your own bullet is harmless for its first 12 frames,
                // otherwise firing into a nearby wall kills you instantly.
                if (bu.owner == i && bu.life > BULLET_LIFE - 12) continue;
                float dx = bu.x - s.x[i], dy = bu.y - s.y[i];
                if (dx * dx + dy * dy < (TANK_R + 2) * (TANK_R + 2)) {
                    bu.life = 0;
                    damage(i);
                    break;
                }
            }
        }

        // Round resolution happens AFTER every bullet has been processed,
        // never inside the loop. Two bullets landing on the same frame is
        // rare but real, and resolving mid-loop scored the round twice --
        // once for each player -- which then made a 5-5 finish possible
        // and threw the match to whoever the tie-break happened to favour.
        if (s.phase == PH_PLAY && (s.hp[0] <= 0 || s.hp[1] <= 0)) {
            bool d0 = s.hp[0] <= 0, d1 = s.hp[1] <= 0;
            s.roundWinner = (d0 && d1) ? 0 : (d0 ? 2 : 1);
            if (s.roundWinner) s.score[s.roundWinner - 1]++;
            s.phase  = PH_ROUND;
            s.phaseT = 70;
            audio.sfxDeath();
        }
    }

    void draw(Gfx& g) override {
        // ---- maze ---------------------------------------------------
        for (int cy = 0; cy < GH; cy++) {
            int py = FIELD_Y + cy * CELL;
            if (!g.visible(py, py + CELL)) continue;
            for (int cx = 0; cx < GW; cx++) {
                if (!wall[cy * GW + cx]) continue;
                g.fillRect(cx * CELL, py, CELL, CELL, C_DARKGREY);
                g.drawRect(cx * CELL, py, CELL, CELL, C_GRID);
            }
        }
        g.drawRect(0, FIELD_Y, SCREEN_W, FIELD_H, C_GRID);

        // ---- bullets -------------------------------------------------
        for (int b = 0; b < NBULLET; b++) {
            const Bullet& bu = s.b[b];
            if (!bu.life) continue;
            uint16_t c = bu.owner ? C_P2 : C_P1;
            g.fillCircle((int)bu.x, (int)bu.y, 2, c);
            g.px((int)(bu.x - bu.vx * 0.02f), (int)(bu.y - bu.vy * 0.02f), Gfx::dim(c, 120));
        }

        // ---- tanks ---------------------------------------------------
        for (int i = 0; i < 2; i++) {
            if (s.hp[i] <= 0) continue;
            uint16_t c = i ? C_P2 : C_P1;
            if (s.hitT[i] && (s.hitT[i] >> 1) & 1) c = C_WHITE;

            float a = s.ang[i], ca = cosf(a), sa = sinf(a);
            int cx = (int)s.x[i], cy = (int)s.y[i];

            g.fillCircle(cx, cy, TANK_R, c);
            g.fillCircle(cx, cy, TANK_R - 3, Gfx::dim(c, 90));
            // barrel
            g.thickLine(cx, cy, cx + (int)(ca * (TANK_R + 6)),
                                cy + (int)(sa * (TANK_R + 6)), 3, c);
            // treads, perpendicular to heading
            g.line(cx - (int)(sa * TANK_R), cy + (int)(ca * TANK_R),
                   cx + (int)(sa * TANK_R), cy - (int)(ca * TANK_R), Gfx::dim(c, 60));
        }

        // ---- HUD ------------------------------------------------------
        if (g.visible(0, 24)) {
            for (int i = 0; i < 2; i++) {
                uint16_t c = i ? C_P2 : C_P1;
                for (int h = 0; h < TANK_HP; h++) {
                    int x = i ? SCREEN_W - 16 - h * 12 : 6 + h * 12;
                    if (h < s.hp[i]) g.fillRect(x, 8, 9, 8, c);
                    else             g.drawRect(x, 8, 9, 8, Gfx::dim(c, 70));
                }
            }
            g.textf(SCREEN_W / 2, 3, C_WHITE, 4, TC_DATUM, "%d - %d", s.score[0], s.score[1]);
        }

        // ---- overlays --------------------------------------------------
        if (s.phase == PH_ROUND && s.phaseT > 6) {
            const char* t = s.roundWinner ? "" : "DRAW";
            g.fillRect(70, 96, SCREEN_W - 140, 48, C_BLACK);
            g.drawRect(70, 96, SCREEN_W - 140, 48, C_GREY);
            if (s.roundWinner)
                g.textf(SCREEN_W / 2, 108, s.roundWinner == 1 ? C_P1 : C_P2, 4,
                        TC_DATUM, "P%d SCORES", s.roundWinner);
            else
                g.text(t, SCREEN_W / 2, 108, C_GREY, 4, TC_DATUM);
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
    enum { PH_PLAY = 0, PH_ROUND, PH_OVER };

    static constexpr int   CELL     = 16;
    static constexpr int   GW       = SCREEN_W / CELL;      // 20
    static constexpr int   GH       = 13;
    static constexpr int   FIELD_Y  = 26;
    static constexpr int   FIELD_H  = GH * CELL;            // 208
    static constexpr int   TANK_R   = 7;
    static constexpr float TANK_SPEED = 92.0f;
    static constexpr float TURN_RATE  = 7.0f;               // rad/s
    static constexpr int   NBULLET  = 8;
    static constexpr int   BULLET_LIFE = 150;
    static constexpr float BULLET_SPEED = 210.0f;
    static constexpr int   FIRE_CD  = 22;
    static constexpr int   TANK_HP  = 3;
    static constexpr int   WIN_ROUNDS = 5;

    struct Bullet {
        float   x, y, vx, vy;
        uint8_t life, owner, bounces, pad;
    };

    struct S {
        float    x[2], y[2], ang[2];
        int8_t   hp[2];
        uint8_t  score[2];
        uint8_t  cd[2], hitT[2];
        Bullet   b[NBULLET];
        uint8_t  phase, winner, roundWinner, pad;
        uint16_t phaseT;
        uint32_t frame;
    } s;
    static_assert(sizeof(S) <= MAX_STATE_BYTES, "Tank state too big for ESP-NOW");

    // Not part of the synced state: both consoles rebuild this identically
    // from the same seed, so shipping it would be 260 wasted bytes a frame.
    uint8_t wall[GW * GH];
    Rng     rng;

    static float wrapPi(float a) {
        while (a >  PI) a -= 2 * PI;
        while (a < -PI) a += 2 * PI;
        return a;
    }

    void buildMaze() {
        memset(wall, 0, sizeof(wall));
        // scatter blocks in the left half, then mirror
        int blocks = 26;
        for (int n = 0; n < blocks; n++) {
            int cx = rng.range(2, GW / 2);
            int cy = rng.range(1, GH - 1);
            int len = rng.range(1, 4);
            bool vert = rng.next() & 1;
            for (int k = 0; k < len; k++) {
                int x = cx + (vert ? 0 : k);
                int y = cy + (vert ? k : 0);
                if (x < 1 || x >= GW / 2 || y < 1 || y >= GH - 1) continue;
                wall[y * GW + x] = 1;
                wall[y * GW + (GW - 1 - x)] = 1;      // mirror
            }
        }
        // keep the spawn pockets and the centre lane clear
        clearBox(0, GH / 2 - 1, 3, 3);
        clearBox(GW - 3, GH / 2 - 1, 3, 3);
        clearBox(GW / 2 - 1, 0, 2, GH);
    }

    void clearBox(int x0, int y0, int w, int h) {
        for (int y = y0; y < y0 + h; y++)
            for (int x = x0; x < x0 + w; x++)
                if (x >= 0 && x < GW && y >= 0 && y < GH) wall[y * GW + x] = 0;
    }

    bool solidAt(float px, float py) const {
        // Bounds-check in FLOAT space, before the divide. Casting a float
        // to int truncates toward zero, so px = -4 became cell 0 instead
        // of cell -1: the left and top walls leaked by up to one cell
        // while the right and bottom blocked correctly. Result was a tank
        // that could drive a few pixels off the left edge of the screen,
        // and a measurable side advantage for player 1.
        float ly = py - FIELD_Y;
        if (px < 0.0f || px >= (float)SCREEN_W) return true;
        if (ly < 0.0f || ly >= (float)FIELD_H)  return true;
        return wall[(int)(ly / CELL) * GW + (int)(px / CELL)] != 0;
    }

    // Slide along walls instead of sticking to them: try the full move,
    // then each axis alone. Without this the tank glues itself to corners
    // and the game feels broken even though the collision is "correct".
    void moveTank(int i, float dx, float dy) {
        float nx = s.x[i] + dx, ny = s.y[i] + dy;
        if (!tankBlocked(nx, ny))      { s.x[i] = nx; s.y[i] = ny; return; }
        if (!tankBlocked(nx, s.y[i]))  { s.x[i] = nx; return; }
        if (!tankBlocked(s.x[i], ny))  { s.y[i] = ny; return; }
    }

    bool tankBlocked(float px, float py) const {
        const float r = TANK_R - 1;
        return solidAt(px - r, py - r) || solidAt(px + r, py - r) ||
               solidAt(px - r, py + r) || solidAt(px + r, py + r);
    }

    void fire(int i) {
        for (int b = 0; b < NBULLET; b++) {
            if (s.b[b].life) continue;
            Bullet& bu = s.b[b];
            bu.x = s.x[i] + cosf(s.ang[i]) * (TANK_R + 5);
            bu.y = s.y[i] + sinf(s.ang[i]) * (TANK_R + 5);
            bu.vx = cosf(s.ang[i]) * BULLET_SPEED;
            bu.vy = sinf(s.ang[i]) * BULLET_SPEED;
            bu.life = BULLET_LIFE;
            bu.owner = i;
            bu.bounces = 0;
            audio.sfxShoot();
            fx.spray(bu.x, bu.y, cosf(s.ang[i]), sinf(s.ang[i]), 5,
                     C_ACCENT, 130, 12);
            fx.shake(1.2f);
            return;
        }
    }

    static void bounce(Bullet& bu) {
        if (++bu.bounces > 2) bu.life = 0;
    }

    // Damage only touches hit points. Whether that ends the round is
    // decided once, after the whole bullet loop, in update().
    void damage(int i) {
        s.hp[i]--;
        s.hitT[i] = 20;
        audio.sfxHit();
        fx.burst(s.x[i], s.y[i], 10, i ? C_P2 : C_P1, 130, 20, 2);
        fx.shake(4.5f);
        if (s.hp[i] <= 0) {
            fx.burst(s.x[i], s.y[i], 18, C_ACCENT, 190, 30, 3);
            fx.burst(s.x[i], s.y[i], 10, C_DANGER, 110, 26, 3);
            fx.shake(11.0f);
        }
    }

    void newRound(bool first) {
        for (int b = 0; b < NBULLET; b++) s.b[b].life = 0;
        for (int i = 0; i < 2; i++) {
            s.hp[i] = TANK_HP;
            s.cd[i] = 0; s.hitT[i] = 0;
            s.y[i]  = FIELD_Y + FIELD_H * 0.5f;
        }
        s.x[0] = CELL * 1.5f;
        s.x[1] = SCREEN_W - CELL * 1.5f;
        s.ang[0] = 0; s.ang[1] = PI;
        s.phase = PH_PLAY;
        s.phaseT = 0;
        s.roundWinner = 0;
        if (first) { s.score[0] = s.score[1] = 0; s.winner = 0; }
    }
};
