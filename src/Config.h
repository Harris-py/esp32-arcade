#pragma once
#include <Arduino.h>

// =====================================================================
//  PIN MAP  -- see docs/WIRING.md for the reasoning behind every choice
// =====================================================================

// ---- Display (ILI9341) -----------------------------------------------
// Pins live in platformio.ini build_flags because TFT_eSPI reads them at
// library compile time. Listed here for reference only:
//   SCK 18   MOSI 23   MISO 19   CS 15   DC 2   RST 4   T_CS 5
// 1 = landscape with the USB port on the right, 3 = the same landscape
// turned 180 degrees. Flip between them if the board is mounted the
// other way round in the case -- nothing else in the code cares.
#define TFT_ROTATION 3
#define SCREEN_W     320
#define SCREEN_H     240

// Band renderer: we never allocate a full 320x240x16bpp framebuffer
// (153 kB -- would fight WiFi for RAM). Instead we render one horizontal
// strip at a time into a small sprite and push it. 240 / 40 = 6 bands.
#define BAND_H       40
#define BAND_COUNT   (SCREEN_H / BAND_H)

// ---- Joysticks (2x KY-023) -------------------------------------------
// CRITICAL: every analog axis must be on ADC1. ADC2 (GPIO 0,2,4,12-15,
// 25-27) is claimed by the WiFi radio, and ESP-NOW turns the radio on --
// analogRead() on ADC2 will silently return garbage or block forever.
// ADC1 pins are: 32, 33, 34, 35, 36, 39.
#define P1_X_PIN   32
#define P1_Y_PIN   33
#define P2_X_PIN   34
#define P2_Y_PIN   35

// Buttons need an internal pull-up. GPIO 34-39 are input-only with NO
// pull-up hardware, so the sticks' SW pins go on ordinary GPIOs.
// 13 and 14 are free on every ESP32 devkit and have no boot constraints
// that matter for an input (14 pulses at boot; nobody cares).
#define P1_SW_PIN  13
#define P2_SW_PIN  14

// Flip these if a stick moves the wrong way once assembled. Cheaper than
// resoldering. 1 = invert that axis.
#define P1_X_INVERT 0
#define P1_Y_INVERT 1
#define P2_X_INVERT 0
#define P2_Y_INVERT 1

// Swap X and Y if you mounted a stick rotated 90 degrees.
#define P1_SWAP_XY  0
#define P2_SWAP_XY  0

// Stick tuning
#define STICK_DEADZONE   420   // raw ADC counts around centre, of 0..4095
#define STICK_RANGE     1500   // raw counts from centre to full deflection
#define STICK_SAMPLES      3   // median-of-N per axis per frame (kills jitter)

// ---- Audio (MAX98357A over I2S) --------------------------------------
// 25/26/27 are ADC2 pins, which is fine -- we only use them as digital
// I2S outputs, never analogRead.
#define I2S_BCLK_PIN  27
#define I2S_LRC_PIN   26
#define I2S_DIN_PIN   25
#define AUDIO_RATE    22050
#define AUDIO_VOLUME  0.35f    // 0..1. MAX98357A is LOUD. Start low.

// ---- Wireless link ---------------------------------------------------
#define LINK_CHANNEL     1     // both consoles must agree
#define LINK_MAGIC    0xC7
#define LINK_TIMEOUT_MS 1200   // no packets for this long -> peer lost
#define NET_STATE_HZ    30     // host -> client full state
#define NET_PAD_HZ      60     // client -> host input

// Largest game state we will ship over ESP-NOW. ESP-NOW caps a payload
// at 250 bytes; we spend 6 on our header. Every game static_asserts
// against this.
#define MAX_STATE_BYTES 240

// ---- Gameplay --------------------------------------------------------
#define TARGET_FPS       30
#define EXIT_HOLD_MS   1000    // hold P1 button this long to quit to menu

// ---- Palette (RGB565) ------------------------------------------------
#define C_BLACK   0x0000
#define C_WHITE   0xFFFF
#define C_BG      0x0841   // near-black with a blue lean
#define C_GRID    0x18E3
#define C_P1      0x07FF   // cyan
#define C_P1_DIM  0x0410
#define C_P2      0xFD20   // orange
#define C_P2_DIM  0x4100
#define C_ACCENT  0xFFE0   // yellow
#define C_DANGER  0xF800
#define C_GREEN   0x07E0
#define C_GREY    0x8410
#define C_DARKGREY 0x4208
#define C_PANEL   0x10A2   // menu card fill
#define C_PANEL2  0x2124   // menu card fill, highlighted

// One accent colour per game, used by the menu cards and by each game's
// own chrome so the two visually agree.
#define C_G_PONG   0x07FF   // cyan
#define C_G_TANK   0xFD20   // orange
#define C_G_CYCLE  0xF81F   // magenta
#define C_G_SUMO   0x07E0   // green
#define C_G_BREAK  0xFFE0   // yellow
#define C_G_GEM    0x649F   // violet-blue
