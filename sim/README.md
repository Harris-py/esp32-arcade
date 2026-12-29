# Play it on your Mac

The whole console runs on the desktop, in a window, at the same 320×240
the panel has. Not a mock-up — this compiles `../src/main.cpp` **unmodified**
and runs the real menu, the real games and the real sound synth.

```bash
brew install sdl2      # once
cd sim
make run
```

```
  Player 1     W A S D      +  Left Shift  (or Space)
  Player 2     arrow keys   +  Right Shift (or Enter)

  F   flip the panel 180°, as if the board were mounted the other way up
  M   mute        1-4  window scale        ESC  quit
```

Edit a game, `make run` again, and you are looking at the change in a
couple of seconds instead of a forty-second flash cycle. When it feels
right on the desktop it will feel right on the board, because it is the
same code driving the same pixels.

---

## How it works

Three files stand in for the hardware. Nothing else changes.

| Shim | Stands in for | What it really does |
|---|---|---|
| `shim/TFT_eSPI.h` | the display library | software rasteriser into an RGB565 framebuffer |
| `shim/Arduino.h` | the Arduino/ESP32 runtime | host clock, and a virtual pair of KY-023 sticks |
| `shim/driver/i2s_std.h` | the I2S peripheral | ring buffer that SDL's audio callback drains |
| `shim/esp_now.h`, `WiFi.h` | the radio | no-ops, so the console stays in `LOCAL 2P` |

The firmware only ever talks to those four interfaces, which is why the
games needed no `#ifdef SIMULATOR` anywhere. `Gfx.h`'s band renderer even
runs for real: the sprite is allocated, drawn into six times, and pushed —
so a band-boundary bug would show up here exactly as it does on the panel.

**The sticks are real analog.** The keyboard drives a value that *ramps*
toward the rail rather than snapping, and it is converted back to raw
12-bit ADC counts honouring `P1_Y_INVERT` and friends. Games that care
about how hard you are pushing — Sumo especially — behave the way they do
on hardware.

---

## Screenshots without a window

```bash
make shots        # or: ./console_headless out/
```

Runs the firmware against a **virtual clock** and a scripted gamepad, and
writes every screen out as an image. No SDL, no display, no dependencies —
it works over SSH and in CI. A whole six-game tour takes a fraction of a
second because time is stepped by hand rather than waited on.

Output is PPM, which macOS Preview opens directly. To convert:

```bash
sips -s format png shots/*.ppm --out shots/
```

This is also how the firmware gets checked for real. A compile only proves
it builds; rendering every game proves the drawing code runs, and it
caught two genuine layout collisions that no compiler would have.

---

## Things it does not do

- **No wireless.** `PAIR CONSOLE` will sit on `SEARCHING` forever. Pairing
  needs two radios; test it on hardware.
- **No touch.** The console doesn't use it.
- **Timing is not the panel's timing.** The desktop draws far faster than
  27 MHz SPI, so the frame counter is meaningless here. Use the benchmark
  screen in `lcd-touch-test` for the real number.
- **The font is not TFT_eSPI's font.** It is a 6×8 bitmap scaled to match
  TFT_eSPI's metrics closely, so layouts line up, but glyph shapes differ
  slightly. If text *just* fits in the simulator, give it a little slack.

---

## Building by hand

If you would rather not use `make`:

```bash
g++ -std=gnu++17 -O2 -I shim -I ../src \
    -DUSER_SETUP_LOADED=1 -DILI9341_DRIVER=1 \
    -DTFT_MISO=19 -DTFT_MOSI=23 -DTFT_SCLK=18 \
    -DTFT_CS=15 -DTFT_DC=2 -DTFT_RST=4 -DTOUCH_CS=5 \
    -DSPI_FREQUENCY=27000000 -DSPI_TOUCH_FREQUENCY=2500000 \
    -x c++ ../src/main.cpp main_sdl.cpp \
    $(sdl2-config --cflags --libs) -o console
```

Those `-D` flags are the same ones `build_opt.h` feeds the Arduino build.
`Gfx.h` checks them and refuses to compile if they are missing or wrong,
here exactly as on the device.
