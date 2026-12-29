# ESP32 Arcade: full details

The short version is in the [README](../README.md).

By Muhammad Haris.

![Tank Duel](screens/31_tanks_action.png) ![Pong Deluxe](screens/30_pong_action.png)

Six two-player games for the parts on your bench: ESP32 WROOM, 2.4" ILI9341,
MAX98357A, two KY-023 sticks. Plays two-on-one-screen out of the box, and
pairs with a second identical console over ESP-NOW with no router involved.

```
   PONG DELUXE     dash and deflect, power-ups
   TANK DUEL       mirrored maze, bullets that ricochet twice
   LIGHT CYCLES    Tron, with a 40-turn budget per round
   SUMO ARENA      momentum wrestling on shrinking ice
   BLOCK BREAKER   co-op: two paddles, one ball, three shared lives
   GEM RUSH        catch falling gems, dodge bombs, first to 30
```

**Play it on your Mac first.** `sim/` compiles this exact firmware into a
desktop window — same menu, same games, same sound synth:

```bash
brew install sdl2
cd sim && make run
```

---

## Get it running

**PlatformIO** (recommended)

```bash
pio run -t upload && pio device monitor
```

That's it — TFT_eSPI is configured entirely from `platformio.ini`, so there is
no library file to hand-edit and nothing to redo after an update.

**Arduino IDE** — see the note at the bottom of `platformio.ini`. You will have
to edit `TFT_eSPI/User_Setup.h` yourself to match the `-D` flags.

Wiring:

- **[docs/PINOUT_ESP32.svg](PINOUT_ESP32.svg)** — the DevKit board card:
  every pin, what it does here, and which ones to leave alone.
- **[docs/BREADBOARD.svg](BREADBOARD.svg)** — module-to-module wiring. Print it.
- **[docs/BREADBOARD.md](BREADBOARD.md)** — wire checklist, bring-up
  order, and the things that only misbehave on a breadboard.
- **[docs/WIRING.md](WIRING.md)** — the same map for the soldered build,
  plus power and battery notes.

Read the five notes at the top of WIRING.md before you solder — two of them
("power the sticks from 3V3" and "all four axes must be on ADC1") will
otherwise cost you an afternoon.

`python3 tools/check_pins.py` re-reads `Config.h` and `platformio.ini` and
fails if the diagram has drifted from the firmware. `tools/gen_diagram.py`
and `tools/gen_pinout.py` redraw the SVGs from the same tables — and
`gen_pinout.py` refuses to write a card that disagrees with the code.

**Arduino IDE?** Use the `ESP32_Arcade/` sketch folder instead — open the
`.ino`, press Upload, no library edits beyond the `User_Setup.h` the LCD test
already installs.

**Bring the display up first.** The `lcd-touch-test/` folder is a
twelve-screen test for the panel — colours, gradients, fonts, SPI integrity,
touch calibration and accuracy — using this exact pinout plus the touch pins.
If it passes, the console's display layer will work.

---

## Controls

| | |
|---|---|
| Stick | move / steer / thrust, depending on the game |
| Button | dash, fire, or boost |
| **Hold P1 button 1 s** | quit to menu (a red bar fills along the bottom) |
| **Hold P1 button at power-on** | open the stick calibration screen |

In the menu, P1's stick navigates and the button selects.

---

## Two consoles over ESP-NOW

Build a second unit, open **PAIR SECOND CONSOLE** on both, and they find each
other in about a second. Whichever has the lower MAC address becomes Player 1
and drives the menu; the other becomes Player 2.

The split is deliberately lopsided:

```
   client  --[ stick + button, 60 Hz ]-->  host
   host    --[ whole game state, 30 Hz ]->  client
```

The host runs the simulation, the client draws what it is told. No prediction,
no rollback, and therefore no desync bugs — the client cannot disagree with the
host because it never has an opinion. ESP-NOW round-trip on a bench is a few
milliseconds, so Player 2's input lands about one frame late, which you will not
feel in any of these games.

Either console can hold-to-quit; that sends both back to the menu together.
If a unit is switched off mid-game, the other shows `LINK LOST` and returns to
the menu after about a second.

**Sound on the client.** The client never runs game logic, so it would be
silent. Instead each state packet carries a one-byte sound cue that the client
plays locally — one byte buys you a second console that sounds like the first.

---

## How the code is put together

```
src/
  Config.h        pin map, tuning constants, palette
  Gfx.h           band renderer over TFT_eSPI
  Input.h         stick calibration, deadzone, edge detection
  Audio.h         3-voice square/noise synth over I2S
  Link.h          ESP-NOW pairing and state sync
  Game.h          the interface every game implements
  main.cpp        menu, splash, calibration screen, main loop
  Fx.h            particles and screen shake, outside the synced state
  games/          Pong.h Tanks.h LightCycles.h Sumo.h Breaker.h GemRush.h
sim/              desktop build -- runs src/ unmodified in an SDL window
tools/            check_build.sh, check_pins.py, diagram generators
```

Three decisions shape everything else:

**No framebuffer.** A full 320×240×16bpp buffer is 153 kB, which fits — right up
until you enable the radio, and then it doesn't. Instead there is one 320×40
sprite reused six times per frame (25.6 kB). Each game's `draw()` runs once per
strip and draws the whole scene in screen coordinates; TFT_eSPI clips the rest
away. The cost is that `draw()` must be **pure** — no state changes, no
`millis()`, no RNG, or the six strips won't agree with each other.

**All game state in one POD struct.** Every game keeps its entire mutable state
in a single `struct S` and hands back a pointer from `stateBlob()`. The host
`memcpy`s that into a packet, the client `memcpy`s it out. Wireless play needs
zero per-game serialisation code, and there is nothing to forget when you add a
field. The price is a 240-byte ceiling, which every game asserts at compile
time — currently 48 to 204 bytes used across six games.

**Anything derivable from a seed is not transmitted.** The tank maze and the
light-cycle spawn points are generated by a deterministic xorshift from a seed
the host sends once. Both consoles build byte-identical arenas without a single
wall crossing the air.

### Adding a game

Copy `games/Sumo.h` — it's the shortest. Implement `name`, `blurb`, `reset`,
`update`, `draw`, `stateBlob`, `finished`. Then add it to the `GAMES[]` array in
`main.cpp`. It gets the menu, the pause/quit handling, and wireless multiplayer
for free.

Two rules: keep `sizeof(S)` under 240 bytes (add the `static_assert`), and keep
`draw()` pure.

---

## Tuning

| Symptom | Fix |
|---|---|
| Runs slower than ~28 fps | raise `SPI_FREQUENCY` in `platformio.ini` to 55 or 80 MHz |
| Sparkle or noise on screen | lower `SPI_FREQUENCY` back to 40 MHz; check ground |
| A stick moves the wrong way | flip `P1_Y_INVERT` etc. in `Config.h` |
| Stick drifts when idle | open the calibration screen; raise `STICK_DEADZONE` |
| Can't reach full deflection | lower `STICK_RANGE` |
| Too loud / too quiet | `AUDIO_VOLUME` in `Config.h`, or the amp's GAIN pin |
| Random reboots on loud sounds | 470 µF across the amp's Vin/GND — see WIRING.md |
| `analogRead` returns garbage | you put an axis on an ADC2 pin; the radio owns those |

The menu shows a live frame counter in the bottom right, which is the quickest
way to tell whether an SPI change actually helped.

RAM at rest: ~25.6 kB band sprite, ~3 kB audio buffer, ~2.7 kB light-cycle
collision grid. Roughly 32 kB total, against ~250 kB free with WiFi up.

---

## Not done yet

- Only P1's stick works in the menu; P2 can't navigate.
- Particles and screen shake are local-only: in wireless play the client
  sees the game but not the sparks, because effects are deliberately kept
  out of the synced state.
- No high-score persistence (NVS would be maybe 30 lines).
- Touch is wired to the SPI bus and initialised, but no screen uses it.
- Under perfectly mirrored input, Light Cycles ends every round in a double KO
  and the match never finishes. Two humans will never manage this; it shows up
  only in the symmetry tests.
