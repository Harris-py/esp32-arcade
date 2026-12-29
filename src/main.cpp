// =====================================================================
//  ESP32 HANDHELD CONSOLE
//  ILI9341 240x320 SPI  +  2x KY-023  +  MAX98357A  +  ESP-NOW link
// =====================================================================
//  Wiring: docs/WIRING.md.  Read the first five notes before soldering.
//
//  Two ways to play:
//    LOCAL  - both sticks on one board, two people, one screen
//    LINK   - two identical consoles over ESP-NOW; one hosts, one renders
//
//  Hold the P1 button for one second during any game to quit to the menu.
//  Hold it while powering on to open the stick calibration screen.
// =====================================================================

#include <Arduino.h>
#include "Config.h"
#include "Gfx.h"
#include "Input.h"
#include "Audio.h"
#include "Link.h"
#include "Game.h"
#include "Fx.h"
#include "games/Pong.h"
#include "games/Tanks.h"
#include "games/LightCycles.h"
#include "games/Sumo.h"
#include "games/Breaker.h"
#include "games/GemRush.h"

// ---- globals ---------------------------------------------------------
Gfx   gfx;
Input input;
Audio audio;
Link  netLink;
Fx    fx;
Link* Link::self = nullptr;

PongGame    gamePong;
TankGame    gameTanks;
CycleGame   gameCycles;
SumoGame    gameSumo;
BreakerGame gameBreaker;
GemGame     gameGems;

Game* const GAMES[] = { &gamePong, &gameTanks, &gameCycles,
                        &gameSumo, &gameBreaker, &gameGems };
static const int NGAMES = sizeof(GAMES) / sizeof(GAMES[0]);

// The menu is a 3x2 grid of game cards plus a two-button utility row.
// Selection index 0..5 is the grid, 6 = pair, 7 = calibrate.
static const int SEL_PAIR  = 6;
static const int SEL_CALIB = 7;
static const int GRID_COLS = 3;
static const int CARD_W = 98, CARD_H = 64, CARD_GAP = 8;
static const int GRID_X = 5,  GRID_Y = 34;
static float menuPhase = 0;   // 0..1, advanced once per frame so that the
                              // animated card icons are identical across
                              // all six bands of a single frame

enum AppState : uint8_t { ST_SPLASH, ST_MENU, ST_PAIR, ST_CALIB, ST_PLAY };

static AppState app       = ST_SPLASH;
static int      menuSel   = 0;
static int      curIdx    = 0;
static Game*    cur       = nullptr;
static uint32_t stateEnter= 0;
static uint32_t frameNo   = 0;
static float    fps       = 0;
static bool     showLost  = false;
static bool     calibForced = false;
static uint32_t lostAt    = 0;

// =====================================================================
//  helpers
// =====================================================================
// Serial fallback for navigation. Needed because leaving the stick screen
// normally requires holding P1's button -- and if the sticks are not wired
// yet, the button probably is not either. Without this you can be locked
// on the diagnostics screen with no way back to the menu.
//   w / s  move        enter or space  select        q  back
static int serialKey() { return Serial.available() ? Serial.read() : 0; }

static void enter(AppState s) {
    app = s;
    stateEnter = millis();
    gfx.tft.fillScreen(C_BLACK);
}

static void toMenu(bool tellPeer) {
    if (tellPeer && netLink.isPaired()) netLink.sendStart(0xFF, 0);
    cur = nullptr;
    audio.silence();
    enter(ST_MENU);
}

static void startGame(int idx, uint32_t seed) {
    if (idx < 0 || idx >= NGAMES) return;
    curIdx = idx;
    cur = GAMES[idx];
    cur->reset(seed);
    fx.reset();
    Serial.printf("[game] %d %s\n", idx, GAMES[idx]->name());
    audio.silence();
    enter(ST_PLAY);
}

// =====================================================================
//  SPLASH
// =====================================================================
static void drawSplash(Gfx& g) {
    uint32_t t = millis() - stateEnter;

    // Six accent bars sweep in from the left, one per game, then the
    // title lands on top. Cheap to draw and it gives the boot a beat.
    for (int i = 0; i < NGAMES; i++) {
        int delay = i * 70;
        if ((int)t < delay) continue;
        float p = clampf((t - delay) / 340.0f, 0, 1);
        p = 1.0f - (1.0f - p) * (1.0f - p);          // ease out
        int w = (int)(p * (52 + i * 10));
        g.fillRect(0, 34 + i * 6, w, 4, Gfx::dim(GAMES[i]->accent(), 200));
        g.fillRect(SCREEN_W - w, 202 - i * 6, w, 4, Gfx::dim(GAMES[i]->accent(), 200));
    }

    g.textOutlined("ESP32",  SCREEN_W / 2, 58,  C_P1, 6, TC_DATUM);
    g.textOutlined("ARCADE", SCREEN_W / 2, 104, C_P2, 6, TC_DATUM);

    if (t > 700) {
        int w = (int)((t - 700) / 3); if (w > 210) w = 210;
        g.fillRect(SCREEN_W / 2 - w / 2, 160, w, 2, C_ACCENT);
    }
    if (t > 1000)
        g.text("6 games  -  2 players  -  2 consoles",
               SCREEN_W / 2, 172, C_GREY, 2, TC_DATUM);
}

// =====================================================================
//  MENU
// =====================================================================
static void cardBox(int i, int& x, int& y) {
    x = GRID_X + (i % GRID_COLS) * (CARD_W + CARD_GAP);
    y = GRID_Y + (i / GRID_COLS) * (CARD_H + CARD_GAP);
}

static void drawMenu(Gfx& g) {
    // ---- header -------------------------------------------------------
    if (g.visible(0, 30)) {
        g.text("ESP32", 8, 4, C_WHITE, 4, TL_DATUM);
        g.text("ARCADE", 92, 4, C_P1, 4, TL_DATUM);

        const char* badge; uint16_t bc;
        switch (netLink.state()) {
            case LINK_HOST:      badge = "LINK P1";   bc = C_GREEN;  break;
            case LINK_CLIENT:    badge = "LINK P2";   bc = C_GREEN;  break;
            case LINK_SEARCHING: badge = "SEARCHING"; bc = C_ACCENT; break;
            default:             badge = "LOCAL 2P";  bc = C_GREY;   break;
        }
        g.drawRoundRect(SCREEN_W - 84, 6, 78, 16, 8, Gfx::dim(bc, 110));
        g.text(badge, SCREEN_W - 45, 8, bc, 1, TC_DATUM);
    }

    const bool locked = netLink.isClient();

    // ---- game cards -----------------------------------------------------
    for (int i = 0; i < NGAMES; i++) {
        int x, y; cardBox(i, x, y);
        if (!g.visible(y - 3, y + CARD_H + 3)) continue;

        const bool sel = (i == menuSel) && !locked;
        const uint16_t acc = GAMES[i]->accent();

        if (sel) {
            // A soft halo instead of a hard border: two rounded rects at
            // decreasing brightness read as a glow on a 65k panel.
            g.drawRoundRect(x - 3, y - 3, CARD_W + 6, CARD_H + 6, 8, Gfx::dim(acc, 45));
            g.fillRoundRect(x, y, CARD_W, CARD_H, 6, C_PANEL2);
            g.drawRoundRect(x, y, CARD_W, CARD_H, 6, acc);
        } else {
            g.fillRoundRect(x, y, CARD_W, CARD_H, 6, C_PANEL);
            g.drawRoundRect(x, y, CARD_W, CARD_H, 6, Gfx::dim(acc, 60));
        }

        // icon panel: animates only for the highlighted card, so the eye
        // is pulled to one place instead of six
        GAMES[i]->icon(g, x + 8, y + 7, CARD_W - 16, 28, sel ? menuPhase : 0.25f);

        g.text(GAMES[i]->name(), x + CARD_W / 2, y + 40,
               sel ? C_WHITE : Gfx::dim(C_WHITE, 150), 1, TC_DATUM);

        // mode badge -- the co-op game has to announce itself
        const char* md = GAMES[i]->mode();
        uint16_t mc = (md[0] == 'C') ? C_GREEN : Gfx::dim(acc, 170);
        g.text(md, x + CARD_W / 2, y + 51, mc, 1, TC_DATUM);
    }

    // ---- info strip for the highlighted game -----------------------------
    if (g.visible(172, 208)) {
        if (menuSel < NGAMES) {
            const uint16_t acc = GAMES[menuSel]->accent();
            g.fillRoundRect(5, 174, SCREEN_W - 10, 32, 5, C_PANEL);
            g.fillRect(5, 174, 3, 32, acc);
            g.text(GAMES[menuSel]->blurb(), 16, 178, C_WHITE, 2, TL_DATUM);
            g.text(GAMES[menuSel]->controls(), 16, 194, C_GREY, 1, TL_DATUM);
        } else {
            g.fillRoundRect(5, 174, SCREEN_W - 10, 32, 5, C_PANEL);
            g.text(menuSel == SEL_PAIR ? "Pair a second console over ESP-NOW"
                                       : "Check stick centres, range and wiring",
                   16, 182, C_WHITE, 2, TL_DATUM);
        }
    }

    // ---- utility row -------------------------------------------------------
    if (g.visible(208, SCREEN_H)) {
        const char* ul[2] = { netLink.state() == LINK_OFF ? "PAIR CONSOLE" : "LINK STATUS",
                              "CALIBRATE" };
        for (int i = 0; i < 2; i++) {
            int x = 5 + i * 156, w = 150;
            bool sel = (menuSel == SEL_PAIR + i) && !locked;
            g.fillRoundRect(x, 212, w, 22, 5, sel ? C_PANEL2 : C_PANEL);
            if (sel) g.drawRoundRect(x, 212, w, 22, 5, C_ACCENT);
            g.text(ul[i], x + w / 2, 217, sel ? C_WHITE : C_GREY, 1, TC_DATUM);
        }
        g.textf(SCREEN_W - 6, 236, C_DARKGREY, 1, BR_DATUM, "%d fps", (int)(fps + 0.5f));
    }

    if (locked && g.visible(100, 140))
        g.textOutlined("host is choosing...", SCREEN_W / 2, 118, C_P2, 4, TC_DATUM);

    if (showLost && g.visible(100, 140))
        g.textOutlined("LINK LOST", SCREEN_W / 2, 118, C_DANGER, 4, TC_DATUM);
}

// Grid movement. Left/right walks a row, up/down steps between the two
// card rows and the utility row, wrapping at both ends.
static void menuMove(int dx, int dy) {
    if (menuSel < NGAMES) {
        int r = menuSel / GRID_COLS, c = menuSel % GRID_COLS;
        if (dx) { c = (c + dx + GRID_COLS) % GRID_COLS; menuSel = r * GRID_COLS + c; }
        if (dy) {
            r += dy;
            if (r < 0 || r > 1) menuSel = SEL_PAIR + (c >= 2 ? 1 : 0);
            else                menuSel = r * GRID_COLS + c;
        }
    } else {
        int c = menuSel - SEL_PAIR;
        if (dx) menuSel = SEL_PAIR + ((c + dx + 2) % 2);
        if (dy) menuSel = (dy > 0) ? c : GRID_COLS + c;   // wrap into the grid
    }
    if (menuSel < 0) menuSel = 0;
    if (menuSel > SEL_CALIB) menuSel = SEL_CALIB;
}

static void updateMenu() {
    const Pad& p = input.pad(0);
    menuPhase = fmodf(menuPhase + 0.016f, 1.0f);

    // In link mode the client is a passenger: the host picks the game and
    // pushes it over. Letting both sides navigate independently would just
    // produce two consoles disagreeing about what they're playing.
    if (netLink.isClient()) {
        uint8_t gid; uint32_t seed;
        if (netLink.takeStart(gid, seed) && gid != 0xFF) startGame(gid, seed);
        return;
    }

    int k = serialKey();
    if (p.left  || k == 'a') { menuMove(-1, 0); audio.sfxBlip(); }
    if (p.right || k == 'd') { menuMove(+1, 0); audio.sfxBlip(); }
    if (p.up    || k == 'w') { menuMove(0, -1); audio.sfxBlip(); }
    if (p.down  || k == 's') { menuMove(0, +1); audio.sfxBlip(); }

    if (p.aDown || k == '\r' || k == '\n' || k == ' ') {
        audio.sfxSelect();
        if (menuSel < NGAMES) {
            uint32_t seed = esp_random();
            if (netLink.isHost()) netLink.sendStart(menuSel, seed);
            startGame(menuSel, seed);
        } else if (menuSel == SEL_PAIR) {
            enter(ST_PAIR);
        } else {
            enter(ST_CALIB);
        }
    }
}

// =====================================================================
//  PAIRING
// =====================================================================
static void drawPair(Gfx& g) {
    char me[8], them[8];
    netLink.myName(me, sizeof(me));
    netLink.peerName(them, sizeof(them));

    g.text("CONSOLE LINK", SCREEN_W / 2, 14, C_WHITE, 4, TC_DATUM);
    g.fillRect(40, 44, SCREEN_W - 80, 1, C_DARKGREY);

    g.textf(SCREEN_W / 2, 58, C_GREY, 2, TC_DATUM, "this console:  %s", me);

    if (!netLink.isPaired()) {
        int dots = ((millis() / 350) % 4);
        char buf[24] = "searching";
        for (int i = 0; i < dots; i++) strcat(buf, ".");
        g.text(buf, SCREEN_W / 2, 100, C_ACCENT, 4, TC_DATUM);
        g.text("power on the other console", SCREEN_W / 2, 140, C_GREY, 2, TC_DATUM);
        g.text("and open this same screen",  SCREEN_W / 2, 158, C_GREY, 2, TC_DATUM);

        // radar sweep, purely because a static "searching" screen feels broken
        float a = (millis() % 1600) / 1600.0f * 2 * PI;
        int cx = SCREEN_W / 2, cy = 196;
        g.drawCircle(cx, cy, 18, C_DARKGREY);
        g.line(cx, cy, cx + (int)(cosf(a) * 18), cy + (int)(sinf(a) * 18), C_GREEN);
    } else {
        g.text("PAIRED", SCREEN_W / 2, 90, C_GREEN, 4, TC_DATUM);
        g.textf(SCREEN_W / 2, 122, C_WHITE, 2, TC_DATUM, "peer  %s", them);
        g.textf(SCREEN_W / 2, 144, netLink.isHost() ? C_P1 : C_P2, 4, TC_DATUM,
                "YOU ARE PLAYER %d", netLink.isHost() ? 1 : 2);
        g.text(netLink.isHost() ? "you pick the game"
                             : "the other console picks",
               SCREEN_W / 2, 178, C_GREY, 2, TC_DATUM);
    }

    g.text("button: back to menu", SCREEN_W / 2, 222, C_GREY, 2, TC_DATUM);
}

static void updatePair() {
    if (netLink.state() == LINK_OFF) {
        if (!netLink.begin()) { /* radio refused to start; stay put */ }
    }
    if (input.pad(0).aDown) { audio.sfxBack(); enter(ST_MENU); }
}

// =====================================================================
//  CALIBRATION
// =====================================================================
// Not decoration -- if a stick reads 1900 at rest instead of 2048, every
// game drifts, and without this screen you would be guessing why.
static void drawCalib(Gfx& g) {
    g.text("STICK CHECK", 8, 4, C_WHITE, 4, TL_DATUM);
    if (calibForced)
        g.text("opened automatically: a stick is not centred",
               SCREEN_W - 8, 12, C_DANGER, 1, TR_DATUM);

    g.text("raw",   250, 34, C_GREY, 1, TR_DATUM);
    g.text("noise", 312, 34, C_GREY, 1, TR_DATUM);

    static const char* lbl[4] = {"P1 X", "P1 Y", "P2 X", "P2 Y"};
    for (int i = 0; i < 4; i++) {
        int y = 46 + i * 30;
        uint16_t c = (i < 2) ? C_P1 : C_P2;
        if (input.suspectAxis(i)) c = C_DANGER;
        g.text(lbl[i], 6, y + 2, c, 2, TL_DATUM);

        int bx = 50, bw = 150;
        g.drawRect(bx, y, bw, 14, C_DARKGREY);
        int cpos = bx + (input.centreOf(i) * bw) / 4095;
        g.fillRect(cpos, y - 3, 1, 20, C_GREY);              // centre mark
        int vpos = bx + (input.raw(i) * bw) / 4095;
        g.fillRect(vpos - 2, y + 1, 5, 12, c);               // live value

        g.textf(250, y + 3, C_GREY, 1, TR_DATUM, "%4u", input.raw(i));
        // Noise at rest separates the two faults: a big offset with low
        // noise is mechanical or miswired, low offset with big noise is
        // electrical -- supply droop or a wire running next to SCK.
        uint16_t sp = input.spreadOf(i);
        uint8_t  st = input.statusOf(i);
        g.textf(312, y + 3, st ? C_DANGER : C_GREY, 1, TR_DATUM, "%4u", sp);
        if (st) g.text(Input::statusName(st), 312, y + 15, C_DANGER, 1, TR_DATUM);
    }

    // decoded, post-deadzone values -- what the games actually receive
    const Pad& a = input.pad(0);
    const Pad& b = input.pad(1);
    g.textf(SCREEN_W / 2, 172, C_P1, 2, TC_DATUM, "P1  x %4d  y %4d  btn %s",
            a.x, a.y, a.a ? "DOWN" : "up");
    g.textf(SCREEN_W / 2, 190, C_P2, 2, TC_DATUM, "P2  x %4d  y %4d  btn %s",
            b.x, b.y, b.a ? "DOWN" : "up");

    g.text("both idle values should read 0", SCREEN_W / 2, 210, C_ACCENT, 2, TC_DATUM);
    g.text("P2 btn: re-zero   hold P1: exit   serial: q", SCREEN_W / 2, 226, C_GREY, 2, TC_DATUM);
}

static void updateCalib() {
    int k = serialKey();
    if (input.holdMs(0) > EXIT_HOLD_MS || k == 'q' || k == '\r' || k == '\n') {
        audio.sfxBack(); calibForced = false; enter(ST_MENU); return;
    }
    // tap P2's button to re-zero both sticks from the current rest position
    if (input.pad(1).aDown || k == 'c') {
        audio.sfxSelect();
        input.calibrate();
        input.update();
        input.report();
        calibForced = input.looksWrong();
    }
    // Mirror the screen to serial once a second, so the numbers can be
    // copied somewhere useful without photographing the panel.
    static uint32_t nextLog = 0;
    if (millis() > nextLog) {
        nextLog = millis() + 1000;
        const Pad& a = input.pad(0);
        const Pad& b = input.pad(1);
        Serial.printf("[sticks] raw %4u %4u %4u %4u | centre %4u %4u %4u %4u"
                      " | decoded P1 %4d,%4d %s  P2 %4d,%4d %s\n",
                      input.raw(0), input.raw(1), input.raw(2), input.raw(3),
                      input.centreOf(0), input.centreOf(1),
                      input.centreOf(2), input.centreOf(3),
                      a.x, a.y, a.a ? "BTN" : "---",
                      b.x, b.y, b.a ? "BTN" : "---");
    }
}

// =====================================================================
//  PLAY
// =====================================================================
static void updatePlay(float dt) {
    if (!cur) { toMenu(false); return; }

    // ---- quit to menu -------------------------------------------------
    if (input.holdMs(0) > EXIT_HOLD_MS) { audio.sfxBack(); toMenu(true); return; }

    // ---- either side asked to bail, or the host started something else --
    uint8_t gid; uint32_t seed;
    if (netLink.takeStart(gid, seed)) {
        if (gid == 0xFF) { toMenu(false); return; }
        startGame(gid, seed);
        return;
    }
    if (netLink.takeLost()) { showLost = true; lostAt = millis(); toMenu(false); return; }

    if (netLink.isClient()) {
        // ---- passenger: send input, render whatever the host says -----
        netLink.sendPad(input.pad(0));
        uint16_t len = 0;
        void* blob = cur->stateBlob(len);
        netLink.takeState(blob, len);
        uint8_t c = netLink.takeCue();
        if (c) audio.play(c);

        if (cur->finished() && input.pad(0).aDown) { netLink.sendStart(0xFF, 0); toMenu(false); }
        return;
    }

    // ---- host, or plain local play -------------------------------------
    const Pad& p1 = input.pad(0);
    const Pad& p2 = netLink.isHost() ? netLink.remotePad() : input.pad(1);

    if (cur->finished()) {
        if (p1.aDown || p2.aDown) { toMenu(true); return; }
    } else {
        cur->update(p1, p2, dt);
    }

    if (netLink.isHost()) {
        uint16_t len = 0;
        void* blob = cur->stateBlob(len);
        netLink.sendState(blob, len, curIdx, audio.takeCue());
    }
}

static void drawPlay(Gfx& g) {
    if (cur) cur->draw(g);
    fx.draw(g);

    // control hint for the first three seconds of a session
    uint32_t t = millis() - stateEnter;
    if (t < 3000 && cur) {
        uint8_t fade = (t > 2400) ? (uint8_t)(255 - (t - 2400) * 255 / 600) : 255;
        g.text(cur->controls(), SCREEN_W / 2, SCREEN_H - 18,
               Gfx::dim(C_WHITE, fade), 2, TC_DATUM);
    }

    // held-to-quit progress, so a long dash doesn't surprise you
    uint32_t h = input.holdMs(0);
    if (h > 300) {
        int w = (int)((h - 300) * SCREEN_W / (EXIT_HOLD_MS - 300));
        if (w > SCREEN_W) w = SCREEN_W;
        g.fillRect(0, SCREEN_H - 3, w, 3, C_DANGER);
    }
}

// =====================================================================
//  render dispatch  (called once per band -- keep it pure)
// =====================================================================
static void drawScene(Gfx& g) {
    switch (app) {
        case ST_SPLASH: drawSplash(g); break;
        case ST_MENU:   drawMenu(g);   break;
        case ST_PAIR:   drawPair(g);   break;
        case ST_CALIB:  drawCalib(g);  break;
        case ST_PLAY:   drawPlay(g);   break;
    }
}

// =====================================================================
//  setup / loop
// =====================================================================
void setup() {
    Serial.begin(115200);
    delay(50);

    gfx.begin();
    gfx.tft.fillScreen(C_BLACK);
    gfx.tft.setTextDatum(TC_DATUM);
    gfx.tft.setTextColor(C_GREY);
    gfx.tft.drawString("booting", SCREEN_W / 2, SCREEN_H / 2 - 8, 2);

    input.begin();          // includes the resting-position calibration
    audio.begin();
    if (!audio.available())
        Serial.println("[audio] I2S init failed - check pins 25/26/27");

    input.update();
    input.update();          // second pass so the tap edge state settles

    Serial.printf("[boot] %d games, free heap %u\n", NGAMES, (unsigned)ESP.getFreeHeap());
    input.report();

    // Open the stick screen if P1's button is held OR if the sticks
    // already look wrong. Without the second condition a drifting stick
    // scrolls the menu by itself and you cannot select the one screen
    // that would let you diagnose it.
    calibForced = input.looksWrong();
    if (calibForced) Serial.println("[sticks] not centred at boot - opening stick check");
    if (input.pad(0).a || calibForced) enter(ST_CALIB);
    else                               enter(ST_SPLASH);
}

void loop() {
    static uint32_t last = 0;
    const uint32_t FRAME_MS = 1000 / TARGET_FPS;

    uint32_t now = millis();
    uint32_t elapsed = now - last;
    if (elapsed < FRAME_MS) { delay(1); return; }   // delay(1) feeds the WDT
    last = now;
    frameNo++;

    float dt = elapsed / 1000.0f;
    dt = clampf(dt, 1.0f / 120.0f, 1.0f / 15.0f);   // survive a long stall
    fps = fps * 0.9f + (1.0f / dt) * 0.1f;

    input.update();
    netLink.update();

    // Effects advance once per frame and then hold still while all six
    // bands are drawn -- otherwise a particle would be in a different
    // place in each strip and the screen would tear itself apart.
    fx.update(dt);
    gfx.setShake(app == ST_PLAY ? fx.ox : 0, app == ST_PLAY ? fx.oy : 0);

    if (showLost && millis() - lostAt > 2500) showLost = false;

    switch (app) {
        case ST_SPLASH: if (now - stateEnter > 1800 || input.pad(0).aDown)
                            enter(ST_MENU);
                        break;
        case ST_MENU:   updateMenu();    break;
        case ST_PAIR:   updatePair();    break;
        case ST_CALIB:  updateCalib();   break;
        case ST_PLAY:   updatePlay(dt);  break;
    }

    audio.update();

    for (int b = 0; b < BAND_COUNT; b++) {
        gfx.beginBand(b * BAND_H, C_BG);
        drawScene(gfx);
        gfx.endBand();
    }
}
