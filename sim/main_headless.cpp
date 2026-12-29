// =====================================================================
//  Headless renderer
// =====================================================================
// Runs the real console firmware with a virtual clock and a scripted
// gamepad, and writes frames out as images. No window, no SDL, no audio
// device -- so it runs anywhere, including in CI.
//
// Two jobs:
//   * proof that the firmware genuinely renders (a compile only proves
//     it builds), and
//   * screenshots of every game for documentation, without anyone having
//     to photograph a 2.4 inch panel under a desk lamp.
//
//   ./console_headless out/           captures the whole tour
//   ./console_headless out/ 4         captures one game by index
#include <Arduino.h>
#include <TFT_eSPI.h>
#include "Config.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <math.h>

extern void setup();
extern void loop();

static const int FRAME_MS = 33;          // the firmware paces itself at 30 fps
static char   outDir[256] = "shots";
static int    shotN = 0;

static void writePPM(const char* name) {
    static uint8_t rgb[SIM_W * SIM_H * 3];
    simReadRGB(rgb);
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.ppm", outDir, name);
    FILE* f = fopen(path, "wb");
    if (!f) { printf("cannot write %s\n", path); return; }
    fprintf(f, "P6\n%d %d\n255\n", SIM_W, SIM_H);
    fwrite(rgb, 1, sizeof(rgb), f);
    fclose(f);
    printf("  wrote %s\n", path);
    shotN++;
}

// One firmware frame. The clock is stepped by hand so a whole match can
// be simulated in milliseconds instead of minutes.
static void step(int frames = 1) {
    for (int i = 0; i < frames; i++) { simAdvance(FRAME_MS); loop(); }
}

static void centre() {
    SimPad& p = simPad();
    for (int i = 0; i < 4; i++) p.axis[i] = 2048;
    p.btn[0] = p.btn[1] = false;
}
// x, y are in SCREEN space: +y means "down the screen". The firmware
// applies P1_Y_INVERT / P2_Y_INVERT to the raw ADC reading, because a
// KY-023 mounted the usual way reads HIGHER when pushed up. So to make
// the console see "down" we have to drive the raw value the other way.
// Getting this backwards silently steered the whole capture script into
// the wrong menu cards.
static void stick(int player, float x, float y) {
    SimPad& p = simPad();
    const float xs = (player == 0 ? (P1_X_INVERT ? -1.f : 1.f) : (P2_X_INVERT ? -1.f : 1.f));
    const float ys = (player == 0 ? (P1_Y_INVERT ? -1.f : 1.f) : (P2_Y_INVERT ? -1.f : 1.f));
    p.axis[player * 2 + 0] = (uint16_t)(2048 + x * xs * 1400);
    p.axis[player * 2 + 1] = (uint16_t)(2048 + y * ys * 1400);
}
static void tap(int player) {                 // one clean press and release
    simPad().btn[player] = true;  step(2);
    simPad().btn[player] = false; step(3);
}
static void nudge(int player, float x, float y) {   // a menu direction press
    stick(player, x, y); step(2);
    stick(player, 0, 0); step(4);
}

// Synthetic play, so the captured frames show a game in motion rather
// than a start position. Two different phases keep the players apart.
static void playFor(int frames, bool fireButtons = true) {
    for (int f = 0; f < frames; f++) {
        float t = f * 0.045f;
        stick(0, sinf(t * 1.7f) * 0.9f,        cosf(t * 1.3f) * 0.9f);
        stick(1, sinf(t * 1.1f + 2.2f) * 0.9f, cosf(t * 1.9f + 1.1f) * 0.9f);
        if (fireButtons) {
            bool a = ((f / 11) % 4) == 0, b = ((f / 13) % 5) == 0;
            simPad().btn[0] = a; simPad().btn[1] = b;
        }
        step(1);
    }
    centre();
}

int main(int argc, char** argv) {
    if (argc > 1) snprintf(outDir, sizeof(outDir), "%s", argv[1]);
    mkdir(outDir, 0755);
    const int only = (argc > 2) ? atoi(argv[2]) : -1;

    printf("headless render -> %s/\n", outDir);
    centre();
    simSetMillis(0);
    setup();

    // ---- splash -------------------------------------------------------
    step(28);
    writePPM("00_splash");
    step(40);                       // let it fall through to the menu

    // ---- menu ---------------------------------------------------------
    step(4);
    writePPM("01_menu");

    // Walk the grid so the highlight and the info strip change.
    nudge(0, 1, 0); step(3); writePPM("02_menu_card2");
    nudge(0, 0, 1); step(3); writePPM("03_menu_row2");
    nudge(0, -1, 0);
    nudge(0, 0, -1);            // back to card 0

    // ---- every game ---------------------------------------------------
    static const char* names[6] = { "pong", "tanks", "cycles", "sumo", "breaker", "gems" };
    for (int gi = 0; gi < 6; gi++) {
        if (only >= 0 && gi != only) continue;

        // Move the cursor from card 0 to card gi, then select it.
        for (int i = 0; i < gi % 3; i++) nudge(0, 1, 0);
        if (gi >= 3) nudge(0, 0, 1);
        step(3);
        char mname[64]; snprintf(mname, sizeof(mname), "1%d_menu_%s", gi, names[gi]);
        writePPM(mname);

        tap(0);
        step(6);

        playFor(70);
        char n1[64]; snprintf(n1, sizeof(n1), "2%d_%s_early", gi, names[gi]);
        writePPM(n1);

        playFor(150);
        char n2[64]; snprintf(n2, sizeof(n2), "3%d_%s_action", gi, names[gi]);
        writePPM(n2);

        // Hold P1's button to quit back to the menu, then walk the cursor
        // back to card 0. Moving left three times does NOT reset a
        // three-wide wrapping row -- it lands you exactly where you
        // started, which is why every game used to capture as card 0.
        simPad().btn[0] = true;  step(45);
        simPad().btn[0] = false; step(10);
        for (int i = 0; i < gi % 3; i++) nudge(0, -1, 0);
        if (gi >= 3) nudge(0, 0, -1);
        step(3);
    }

    printf("done, %d frames\n", shotN);
    return 0;
}
