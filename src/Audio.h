#pragma once
#include <Arduino.h>
#include "Config.h"

// ---------------------------------------------------------------------
//  Which I2S driver?  This is not a style choice, it is a hard runtime
//  constraint on esp32 core 3.x / ESP-IDF 5.
//
//  The LEGACY driver (driver/i2s.h) supported an "I2S reads the built-in
//  ADC" mode, so linking it also links the LEGACY ADC driver. Arduino's
//  analogRead() on core 3.x uses the NEW ADC driver. ESP-IDF refuses to
//  have both in one binary and aborts from a constructor, before setup()
//  ever runs:
//
//      E (311) ADC: CONFLICT! driver_ng is not allowed to be used
//                   with the legacy driver
//      abort() was called at PC 0x...
//
//  A joystick console reads the ADC constantly, so the legacy I2S driver
//  is simply not an option there. On IDF 5 we use the new i2s_std API;
//  on IDF 4 (core 2.0.x) that header does not exist and the legacy one
//  is correct and conflict-free.
// ---------------------------------------------------------------------
#if __has_include(<driver/i2s_std.h>)
  #include <driver/i2s_std.h>
  #define CONSOLE_I2S_NEW 1
#elif __has_include(<driver/i2s.h>)
  #include <driver/i2s.h>
  #define CONSOLE_I2S_LEGACY 1
#else
  #error "No I2S driver header found. Install esp32 core 2.0.x or 3.x."
#endif

// =====================================================================
//  Audio  --  3-voice chiptune synth over I2S -> MAX98357A
// =====================================================================
// No samples, no SD card, no PROGMEM WAVs. Everything is generated on the
// fly from square waves and an LFSR noise channel, which is why the whole
// sound engine costs ~2 kB of RAM and no flash.
//
// Rendering is pull-free: update() is called once per game frame and pushes
// exactly one frame's worth of samples into the I2S DMA ring with a zero
// timeout. If the ring is full it writes less and returns immediately --
// audio never blocks the game loop, worst case a few ms of hiss is dropped.

enum Wave : uint8_t { W_OFF = 0, W_SQUARE, W_NOISE, W_TRI };

enum Cue : uint8_t {
    CUE_NONE = 0, CUE_BLIP, CUE_SELECT, CUE_BACK, CUE_BOUNCE, CUE_WALL,
    CUE_SHOOT, CUE_HIT, CUE_SCORE, CUE_DEATH, CUE_WIN, CUE_POWERUP,
    CUE_THRUST, CUE_THUD, CUE_BIGTHUD,
    CUE_DASH_P1, CUE_DASH_P2, CUE_BOOST_P1, CUE_BOOST_P2,
    CUE_TURN_P1, CUE_TURN_P2
};

struct Note { uint16_t freq; uint16_t ms; };   // freq 0 = rest

// File scope, not class-static: arduino-esp32 2.x compiles as gnu++11, where
// a class-static constexpr array still needs an out-of-line definition the
// moment you take its address. Not worth the ceremony.
static const Note JINGLE_SCORE[4] = {{659,70},{784,70},{988,70},{1319,140}};
static const Note JINGLE_WIN[6]   = {{523,110},{659,110},{784,110},
                                     {1046,160},{784,80},{1046,260}};
static const Note JINGLE_MENU[8]  = {{523,150},{659,150},{784,150},{659,150},
                                     {698,150},{880,150},{784,300},{0,400}};

class Audio {
public:
    void begin() {
#if CONSOLE_I2S_NEW
        i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
        cc.dma_desc_num  = 6;
        cc.dma_frame_num = 256;          // 6*256 frames = ~70 ms of slack
        cc.auto_clear    = true;         // silence on underrun, not a buzz
        if (i2s_new_channel(&cc, &tx, NULL) != ESP_OK) { ok = false; return; }

        i2s_std_config_t sc = {
            .clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(AUDIO_RATE),
            .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
                            I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
            .gpio_cfg = {
                .mclk = I2S_GPIO_UNUSED,
                .bclk = (gpio_num_t)I2S_BCLK_PIN,
                .ws   = (gpio_num_t)I2S_LRC_PIN,
                .dout = (gpio_num_t)I2S_DIN_PIN,
                .din  = I2S_GPIO_UNUSED,
                .invert_flags = { false, false, false },
            },
        };
        if (i2s_channel_init_std_mode(tx, &sc) != ESP_OK) { ok = false; return; }
        if (i2s_channel_enable(tx) != ESP_OK) { ok = false; return; }
        ok = true;
#else
        i2s_config_t cfg = {};
        cfg.mode                 = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX);
        cfg.sample_rate          = AUDIO_RATE;
        cfg.bits_per_sample      = I2S_BITS_PER_SAMPLE_16BIT;
        cfg.channel_format       = I2S_CHANNEL_FMT_RIGHT_LEFT;
        cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
        cfg.intr_alloc_flags     = 0;
        cfg.dma_buf_count        = 6;
        cfg.dma_buf_len          = 256;      // 6*256 = ~70 ms of slack
        cfg.use_apll             = false;
        cfg.tx_desc_auto_clear   = true;     // silence on underrun, not a buzz
        cfg.fixed_mclk           = 0;

        i2s_pin_config_t pins = {};
        pins.bck_io_num   = I2S_BCLK_PIN;
        pins.ws_io_num    = I2S_LRC_PIN;
        pins.data_out_num = I2S_DIN_PIN;
        pins.data_in_num  = I2S_PIN_NO_CHANGE;

        if (i2s_driver_install(I2S_NUM_0, &cfg, 0, NULL) != ESP_OK) { ok = false; return; }
        i2s_set_pin(I2S_NUM_0, &pins);
        i2s_zero_dma_buffer(I2S_NUM_0);
        ok = true;
#endif
    }

    void setVolume(float v) { master = constrain(v, 0.0f, 1.0f); }
    float volume() const { return master; }

    // ---- one-shot voices -------------------------------------------
    // ch 0,1 = melodic, ch 2 = percussion/noise (by convention only).
    void tone(uint8_t ch, uint16_t freq, uint16_t ms,
              uint8_t amp = 200, Wave w = W_SQUARE, uint16_t freqTo = 0) {
        if (!ok || ch >= 3) return;
        Voice& v = voice[ch];
        v.type   = w;
        v.step   = stepFor(freq);
        v.stepTo = stepFor(freqTo ? freqTo : freq);
        v.total  = v.remain = (uint32_t)ms * AUDIO_RATE / 1000;
        if (v.total == 0) v.total = 1;
        v.amp    = amp;
        v.duty   = 128;
        v.decay  = true;
    }

    void noise(uint16_t ms, uint8_t amp = 180) {
        tone(2, 1, ms, amp, W_NOISE);
    }

    // ---- cues --------------------------------------------------------
    // Everything in the games triggers sound through play(cue) rather than
    // tone() directly. The reason is the wireless mode: the client never
    // runs the simulation, so it would otherwise be completely silent.
    // Instead the host stuffs the frame's cue id into a spare byte of the
    // state packet and the client plays it locally. One byte buys you a
    // second console that sounds identical to the first.
    void play(uint8_t c) {
        if (c) pending = c;
        switch (c) {
            case CUE_BLIP:     tone(0,  880,  40, 150); break;
            case CUE_SELECT:   tone(0,  660,  60, 180); tone(1, 990, 60, 110); break;
            case CUE_BACK:     tone(0,  440,  70, 160, W_SQUARE, 220); break;
            case CUE_BOUNCE:   tone(0, 1200,  35, 170); break;
            case CUE_WALL:     tone(0,  700,  30, 130); break;
            case CUE_SHOOT:    tone(1, 1500,  55, 150, W_SQUARE, 400); break;
            case CUE_HIT:      noise(120, 220); tone(0, 200, 120, 180, W_SQUARE, 90); break;
            case CUE_SCORE:    jingle(JINGLE_SCORE, 4); break;
            case CUE_DEATH:    noise(300, 230); tone(0, 400, 320, 200, W_SQUARE, 60); break;
            case CUE_WIN:      jingle(JINGLE_WIN, 6); break;
            case CUE_POWERUP:  tone(0,  523,  60, 170, W_SQUARE, 1046); break;
            case CUE_THRUST:   if (!voice[2].remain) noise(60, 60); break;
            case CUE_THUD:     tone(0,  140,  70, 200, W_SQUARE, 70); break;
            case CUE_BIGTHUD:  tone(0,  110,  90, 220, W_SQUARE, 55); noise(90, 160); break;
            case CUE_DASH_P1:  tone(1,  300,  45, 110, W_SQUARE, 700); break;
            case CUE_DASH_P2:  tone(1,  500,  45, 110, W_SQUARE, 900); break;
            case CUE_BOOST_P1: tone(1,  400, 200, 130, W_SQUARE, 1200); break;
            case CUE_BOOST_P2: tone(1,  600, 200, 130, W_SQUARE, 1400); break;
            case CUE_TURN_P1:  tone(2,  900,  22,  70); break;
            case CUE_TURN_P2:  tone(2, 1150,  22,  70); break;
            default: break;
        }
    }

    // Host calls this once per network packet; clears as it reads.
    uint8_t takeCue() { uint8_t c = pending; pending = CUE_NONE; return c; }

    // convenience wrappers, so game code reads nicely
    void sfxBlip()    { play(CUE_BLIP); }
    void sfxSelect()  { play(CUE_SELECT); }
    void sfxBack()    { play(CUE_BACK); }
    void sfxBounce()  { play(CUE_BOUNCE); }
    void sfxWall()    { play(CUE_WALL); }
    void sfxShoot()   { play(CUE_SHOOT); }
    void sfxHit()     { play(CUE_HIT); }
    void sfxScore()   { play(CUE_SCORE); }
    void sfxDeath()   { play(CUE_DEATH); }
    void sfxWin()     { play(CUE_WIN); }
    void sfxPowerup() { play(CUE_POWERUP); }
    void sfxThrust()  { play(CUE_THRUST); }

    // ---- tiny sequencer (voice 0), for menu/win music --------------
    void jingle(const Note* n, uint8_t len, bool loop = false) {
        seq = n; seqLen = len; seqIdx = 0; seqNextMs = 0; seqLoop = loop;
    }
    void stopJingle() { seq = nullptr; }

    // ---- called once per frame --------------------------------------
    void update() {
        if (!ok) return;
        pumpSequencer();

        const size_t FRAMES = AUDIO_RATE / TARGET_FPS + 8;
        static int16_t buf[(AUDIO_RATE / TARGET_FPS + 8) * 2];

        for (size_t i = 0; i < FRAMES; i++) {
            int32_t mix = 0;
            for (int c = 0; c < 3; c++) mix += renderVoice(voice[c]);
            // 3 voices * amp 255 = 765 max. Scale into int16 headroom.
            int32_t s = (int32_t)(mix * 38 * master);
            if (s >  32000) s =  32000;
            if (s < -32000) s = -32000;
            buf[i * 2 + 0] = (int16_t)s;   // MAX98357A averages L+R
            buf[i * 2 + 1] = (int16_t)s;
        }

        size_t wrote = 0;
        const size_t bytes = FRAMES * 2 * sizeof(int16_t);
#if CONSOLE_I2S_NEW
        i2s_channel_write(tx, buf, bytes, &wrote, 0);   // 0 ms = never block
#else
        i2s_write(I2S_NUM_0, buf, bytes, &wrote, 0);
#endif
    }

    void silence() {
        for (int c = 0; c < 3; c++) voice[c].remain = 0;
        seq = nullptr;
#if CONSOLE_I2S_NEW
        // auto_clear already zeroes the DMA descriptors on underrun.
#else
        if (ok) i2s_zero_dma_buffer(I2S_NUM_0);
#endif
    }

    bool available() const { return ok; }

private:
    struct Voice {
        uint32_t phase = 0, step = 0, stepTo = 0;
        uint32_t total = 0, remain = 0;
        uint8_t  amp = 0, duty = 128, type = W_OFF;
        bool     decay = true;
    };

#if CONSOLE_I2S_NEW
    i2s_chan_handle_t tx = NULL;
#endif
    Voice   voice[3];
    bool    ok      = false;
    float   master  = AUDIO_VOLUME;
    uint32_t lfsr   = 0xACE1u;
    uint8_t pending = CUE_NONE;

    const Note* seq = nullptr;
    uint8_t  seqLen = 0, seqIdx = 0;
    bool     seqLoop = false;
    uint32_t seqNextMs = 0;

    static inline uint32_t stepFor(uint16_t freq) {
        // phase is 32-bit; step = freq / rate * 2^32
        return (uint32_t)(((uint64_t)freq << 32) / AUDIO_RATE);
    }

    inline int32_t renderVoice(Voice& v) {
        if (v.remain == 0 || v.type == W_OFF) return 0;

        // linear envelope, plus a pitch glide from step -> stepTo
        uint32_t pos = v.total - v.remain;
        int32_t env = v.decay ? (int32_t)v.amp * v.remain / v.total : v.amp;

        int32_t out = 0;
        switch (v.type) {
            case W_SQUARE:
                out = ((v.phase >> 24) < v.duty) ? env : -env;
                break;
            case W_TRI: {
                int32_t t = (int32_t)(v.phase >> 23) - 256;   // -256..255
                out = (t < 0 ? -t - 128 : 128 - t) * env / 128;
                break;
            }
            case W_NOISE: {
                lfsr ^= lfsr << 13; lfsr ^= lfsr >> 17; lfsr ^= lfsr << 5;
                out = (lfsr & 1) ? env : -env;
                break;
            }
        }

        uint32_t cur = v.step;
        if (v.stepTo != v.step && v.total > 1) {
            int64_t d = (int64_t)v.stepTo - (int64_t)v.step;
            cur = (uint32_t)((int64_t)v.step + d * pos / v.total);
        }
        v.phase += cur;
        v.remain--;
        return out;
    }

    void pumpSequencer() {
        if (!seq) return;
        uint32_t now = millis();
        if (now < seqNextMs) return;
        if (seqIdx >= seqLen) {
            if (!seqLoop) { seq = nullptr; return; }
            seqIdx = 0;
        }
        const Note& n = seq[seqIdx++];
        if (n.freq) tone(0, n.freq, n.ms, 190);
        seqNextMs = now + n.ms + 12;
    }
};

extern Audio audio;
