#pragma once
// I2S stand-in. Samples handed to i2s_channel_write() are copied into a
// ring buffer; the SDL build drains it in its audio callback, and the
// headless build simply lets it overwrite. Either way Audio.h compiles
// and runs unchanged, so the synth is exercised for real.
#include <Arduino.h>
#define ESP_OK 0
#define I2S_NUM_0 0
typedef int gpio_num_t;
#define I2S_GPIO_UNUSED ((gpio_num_t)-1)
typedef enum { I2S_ROLE_MASTER, I2S_ROLE_SLAVE } i2s_role_t;
typedef enum { I2S_DATA_BIT_WIDTH_16BIT = 16 } i2s_data_bit_width_t;
typedef enum { I2S_SLOT_MODE_MONO = 1, I2S_SLOT_MODE_STEREO = 2 } i2s_slot_mode_t;
typedef enum { I2S_CLK_SRC_DEFAULT = 0 } i2s_clock_src_t;
typedef enum { I2S_MCLK_MULTIPLE_256 = 256 } i2s_mclk_multiple_t;
typedef enum { I2S_SLOT_BIT_WIDTH_AUTO = 0 } i2s_slot_bit_width_t;
typedef enum { I2S_STD_SLOT_BOTH = 3 } i2s_std_slot_mask_t;
typedef void* i2s_chan_handle_t;
typedef struct { int id; i2s_role_t role; uint32_t dma_desc_num, dma_frame_num; bool auto_clear; } i2s_chan_config_t;
#define I2S_CHANNEL_DEFAULT_CONFIG(p,r) { (p), (r), 6, 240, false }
typedef struct { uint32_t sample_rate_hz; i2s_clock_src_t clk_src; i2s_mclk_multiple_t mclk_multiple; } i2s_std_clk_config_t;
#define I2S_STD_CLK_DEFAULT_CONFIG(rate) { (uint32_t)(rate), I2S_CLK_SRC_DEFAULT, I2S_MCLK_MULTIPLE_256 }
typedef struct { i2s_data_bit_width_t data_bit_width; i2s_slot_bit_width_t slot_bit_width;
                 i2s_slot_mode_t slot_mode; i2s_std_slot_mask_t slot_mask;
                 uint32_t ws_width; bool ws_pol, bit_shift, msb_right; } i2s_std_slot_config_t;
#define I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(b,m) { (b), I2S_SLOT_BIT_WIDTH_AUTO, (m), I2S_STD_SLOT_BOTH, (uint32_t)(b), false, true, false }
typedef struct { gpio_num_t mclk, bclk, ws, dout, din; struct { bool mclk_inv, bclk_inv, ws_inv; } invert_flags; } i2s_std_gpio_config_t;
typedef struct { i2s_std_clk_config_t clk_cfg; i2s_std_slot_config_t slot_cfg; i2s_std_gpio_config_t gpio_cfg; } i2s_std_config_t;

#define SIM_AUDIO_RING 16384
struct SimAudioRing { int16_t buf[SIM_AUDIO_RING]; volatile int wr = 0, rd = 0; };
inline SimAudioRing& simAudio() { static SimAudioRing r; return r; }

inline int i2s_new_channel(const i2s_chan_config_t*, i2s_chan_handle_t* t, i2s_chan_handle_t* r) {
    if (t) *t = (void*)1;
    if (r) *r = 0;
    return ESP_OK;
}
inline int i2s_channel_init_std_mode(i2s_chan_handle_t, const i2s_std_config_t*) { return ESP_OK; }
inline int i2s_channel_enable(i2s_chan_handle_t) { return ESP_OK; }
inline int i2s_channel_write(i2s_chan_handle_t, const void* src, size_t bytes,
                             size_t* wrote, uint32_t) {
    SimAudioRing& a = simAudio();
    const int16_t* s = (const int16_t*)src;
    size_t n = bytes / 2;
    for (size_t i = 0; i < n; i++) {
        a.buf[a.wr] = s[i];
        a.wr = (a.wr + 1) % SIM_AUDIO_RING;
    }
    if (wrote) *wrote = bytes;
    return ESP_OK;
}
