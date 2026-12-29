// =====================================================================
//  SDL2 window  --  the playable desktop build
// =====================================================================
// Everything interesting happens elsewhere. This file only:
//   * opens a window and scales the 320x240 panel up to it,
//   * turns the keyboard into two virtual KY-023 joysticks,
//   * drains the synthesised audio into the sound card.
//
// The console firmware itself is compiled unmodified from ../src.
//
//   Player 1   W A S D   +  Left Shift
//   Player 2   arrows    +  Right Shift  (or Enter)
//   F          flip the panel 180 degrees, as if the board were
//              mounted the other way round
//   1..4       window scale
//   M          mute            ESC  quit
#include <SDL2/SDL.h>
#include <Arduino.h>
#include <TFT_eSPI.h>
#include "Config.h"
#include <driver/i2s_std.h>
#include <stdio.h>

extern void setup();
extern void loop();

static int   scaleFactor = 3;
static bool  muted = false;

// The firmware reads raw 12-bit ADC counts, so the keyboard has to
// produce them. Ramping rather than snapping to the rail makes the
// keyboard feel a little closer to a real analog stick.
static float axf[4] = {0, 0, 0, 0};

static void feedAxis(int i, float target, float dt) {
    float d = target - axf[i];
    float step = dt * 9.0f;
    if (d >  step) d =  step;
    if (d < -step) d = -step;
    axf[i] += d;
}

static void audioCB(void*, Uint8* stream, int len) {
    SimAudioRing& a = simAudio();
    int16_t* out = (int16_t*)stream;
    int n = len / 2;
    for (int i = 0; i < n; i++) {
        if (a.rd == a.wr) { out[i] = 0; continue; }       // starved: silence
        out[i] = muted ? 0 : a.buf[a.rd];
        a.rd = (a.rd + 1) % SIM_AUDIO_RING;
    }
}

int main(int, char**) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) {
        printf("SDL_Init: %s\n", SDL_GetError());
        return 1;
    }

    SDL_Window* win = SDL_CreateWindow(
        "ESP32 Arcade  -  simulator",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        SIM_W * scaleFactor, SIM_H * scaleFactor, SDL_WINDOW_RESIZABLE);
    SDL_Renderer* ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    SDL_Texture*  tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB24,
                                          SDL_TEXTUREACCESS_STREAMING, SIM_W, SIM_H);
    // Crisp pixels, not a blurry upscale -- this is a 320x240 panel and it
    // should look like one.
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");

    SDL_AudioSpec want, have;
    SDL_zero(want);
    want.freq = AUDIO_RATE;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 512;
    want.callback = audioCB;
    SDL_AudioDeviceID dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (dev) SDL_PauseAudioDevice(dev, 0);
    else printf("no audio device, running silent\n");

    printf("ESP32 Arcade simulator\n"
           "  P1: W A S D + Left Shift    P2: arrows + Right Shift\n"
           "  F flip   M mute   1-4 scale   ESC quit\n");

    simSetMillis(SDL_GetTicks());
    setup();

    bool running = true;
    Uint32 prev = SDL_GetTicks();
    static uint8_t rgb[SIM_W * SIM_H * 3];

    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = false;
            if (e.type == SDL_KEYDOWN) {
                SDL_Keycode k = e.key.keysym.sym;
                if (k == SDLK_ESCAPE) running = false;
                if (k == SDLK_f) simFlip() = !simFlip();
                if (k == SDLK_m) muted = !muted;
                if (k >= SDLK_1 && k <= SDLK_4) {
                    scaleFactor = k - SDLK_0;
                    SDL_SetWindowSize(win, SIM_W * scaleFactor, SIM_H * scaleFactor);
                }
            }
        }

        Uint32 now = SDL_GetTicks();
        float dt = (now - prev) / 1000.0f;
        if (dt > 0.1f) dt = 0.1f;
        prev = now;

        const Uint8* k = SDL_GetKeyboardState(NULL);
        feedAxis(0, (k[SDL_SCANCODE_D] ? 1.f : 0.f) - (k[SDL_SCANCODE_A] ? 1.f : 0.f), dt);
        feedAxis(1, (k[SDL_SCANCODE_S] ? 1.f : 0.f) - (k[SDL_SCANCODE_W] ? 1.f : 0.f), dt);
        feedAxis(2, (k[SDL_SCANCODE_RIGHT] ? 1.f : 0.f) - (k[SDL_SCANCODE_LEFT] ? 1.f : 0.f), dt);
        feedAxis(3, (k[SDL_SCANCODE_DOWN] ? 1.f : 0.f) - (k[SDL_SCANCODE_UP] ? 1.f : 0.f), dt);

        // Screen space -> raw ADC, honouring the same invert flags the
        // real sticks need. Without this, "down" on the keyboard would
        // move things up, exactly as a miswired stick would.
        SimPad& p = simPad();
        const float sx[4] = { P1_X_INVERT ? -1.f : 1.f, P1_Y_INVERT ? -1.f : 1.f,
                              P2_X_INVERT ? -1.f : 1.f, P2_Y_INVERT ? -1.f : 1.f };
        for (int i = 0; i < 4; i++) {
            float v = axf[i] * sx[i] * 1400.0f + 2048.0f;
            if (v < 0) v = 0;
            if (v > 4095) v = 4095;
            p.axis[i] = (uint16_t)v;
        }
        p.btn[0] = k[SDL_SCANCODE_LSHIFT] || k[SDL_SCANCODE_SPACE];
        p.btn[1] = k[SDL_SCANCODE_RSHIFT] || k[SDL_SCANCODE_RETURN];

        simSetMillis(now);
        loop();

        simReadRGB(rgb);
        SDL_UpdateTexture(tex, NULL, rgb, SIM_W * 3);
        SDL_RenderClear(ren);
        SDL_RenderCopy(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);
    }

    if (dev) SDL_CloseAudioDevice(dev);
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
