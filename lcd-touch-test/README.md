# ILI9341 + touch bring-up test

Standalone sketch that exercises every pin on the display board — colours,
gradients, geometry, fonts, rotation, SPI integrity, and both halves of the
XPT2046 touch panel. Same display pinout as the console firmware.

Flash this first. If it passes, the console's display layer will work.

```bash
cd lcd-touch-test
pio run -t upload && pio device monitor
```

Arduino IDE: see the note at the bottom of `platformio.ini`.

---

## Wiring — five more wires than the console

The console never reads the touch panel, so `docs/BREADBOARD.md` tells you to
leave those pins off. **This test needs them.** Add:

| LCD pin | ESP32 | Note |
|---|---|---|
| `T_CLK` | GPIO 18 | same row as the display's `SCK` |
| `T_DIN` | GPIO 23 | same row as `SDI (MOSI)` |
| `T_DO`  | GPIO 19 | same row as `SDO (MISO)` |
| `T_CS`  | GPIO 5  | its own pin |
| `T_IRQ` | GPIO 21 | optional, this test only |

Three of those go to pins the display already uses — the touch controller
shares the SPI bus and is selected by its own chip select. On a breadboard
that means a second jumper into the same row, not a new ESP32 pin.

`T_IRQ` isn't used by TFT_eSPI at all. It's here because it's the one signal
that reports touch *without* going through SPI, which splits one vague fault
("touch doesn't work") into two specific ones. Skip it if you like; the
diagnostics screen just shows that row as unknown.

Everything else is unchanged from the console wiring.

---

## The twelve screens

Navigate by touching the bottom bar (left third back, right third forward), or
over serial — `n`, `p`, `1`–`9`, `0`, `a`, `b`.

**Serial navigation always works.** That's deliberate: on first power-up you
don't yet know whether touch is wired right, and a test you can only drive by
touch is useless when touch is the broken thing.

| # | Screen | Looking for |
|---|---|---|
| 1 | Diagnostics | display ID, touch pressure, T_IRQ state, calibration status |
| 2 | Colour fills | dead pixels, blotches, uneven backlight |
| 3 | Colour check | red/blue swap, per-channel ramps |
| 4 | Gradients | banding, posterisation, colour depth |
| 5 | Geometry | primitives and edge clipping |
| 6 | Text & fonts | every font compiled into the build |
| 7 | SPI stress | 1-pixel detail — shimmer means the clock is too fast |
| 8 | Rotation | all four orientations, then stops |
| 9 | Touch calibrate | four-corner routine, saved to NVS |
| 10 | Touch paint | draw with a finger, 8 colours, size, clear |
| 11 | Touch accuracy | five targets, reports mean and worst error in pixels |
| 12 | Benchmark | full-screen fps and MB/s at the current SPI clock |

Extra serial commands: `c` calibrate, `x` erase calibration, `i` invert
display, `t` five seconds of live touch readings, `r` redraw, `?` help.

Calibration is stored in NVS, so you do it once per panel and it survives
reflashing.

---

## Reading the results

### Screen 1 says the display ID read failed

Usually fine. Many of the red 2.4" boards never connect the display's `SDO`
pin to anything, so the ID register can't be read back even when the panel is
working perfectly. The picture on screen is the real proof the display works.

It matters only if touch is *also* dead — then MISO is genuinely suspect,
because the touch controller has to talk back over it.

### Touch does nothing at all

Work through it in this order:

1. **Screen 1, `T_IRQ` row.** Press the panel and reload the screen. If T_IRQ
   goes LOW, the panel itself and its wiring are fine and the problem is
   somewhere in the SPI path — check `T_CS` on GPIO 5 first, then `T_DO`.
   If T_IRQ never moves, the panel or its ribbon is the problem.
2. **Screen 1, pressure Z.** Should sit under ~300 untouched and jump to
   1000+ when pressed. Stuck at 0 → `T_DO` or `T_CS`. Stuck high while
   untouched → `T_CS` floating or shorted.
3. **`t` over serial** for live numbers while you press.

### Touch works but lands in the wrong place

Run screen 9, then check screen 11. Mean error under ~6 px is good, over
~14 px means recalibrate — usually caused by tapping with a fingertip instead
of a nail during calibration.

### Touch is erratic, and the display sometimes glitches too

Bus contention on MISO. Some ILI9341 boards don't tri-state their `SDO` pin
properly, so the display and the touch controller fight over GPIO 19.

**Fix: disconnect the display's `SDO` and leave only `T_DO` on GPIO 19.** You
lose the ability to read registers back from the display — which is only used
by the ID check on screen 1 — and touch becomes reliable. Neither the console
nor anything else here needs to read from the display.

### Screen 7 shimmers, or the picture has torn blocks

`SPI_FREQUENCY` is too high for your wiring. This project ships at 27 MHz for
breadboard use. Drop to 20 MHz if it still misbehaves; once soldered you can
usually run 40 MHz, sometimes 55 or 80.

Screen 12 tells you what you're actually getting. The console targets 30 fps
and pushes one full screen per frame, so full-screen fill fps on screen 12 is
directly the frame rate ceiling you'll see in game.

### Colours are wrong on screen 3

Red and blue swapped is the classic one. Uncomment this in `platformio.ini`
and reflash:

```ini
-DTFT_RGB_ORDER=TFT_BGR
```

If everything looks like a photo negative, press `i` over serial to toggle
inversion — if that fixes it, add `tft.invertDisplay(true)` after `tft.init()`
in your own code.

---

## Once it passes

Nothing here needs to be carried over — the console firmware configures
TFT_eSPI itself. You can leave the four touch wires in place (harmless,
`TOUCH_CS` is already reserved in the console build) or pull them out.

If you found that you needed `TFT_RGB_ORDER` or a different `SPI_FREQUENCY`,
copy that change into `esp32-console/platformio.ini` too — the two projects
have separate build flags and won't inherit from each other.
