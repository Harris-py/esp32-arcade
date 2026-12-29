# Breadboard prototype

Open **[BREADBOARD.svg](BREADBOARD.svg)** alongside this — it's the picture,
this is the checklist. Both are generated from the same pin table as
`src/Config.h`, and `tools/check_pins.py` fails loudly if they ever disagree.

27 connections: 15 signal, 9 module power pins, and 3 rail feeds from the
DevKit itself. Touch is deliberately not wired.

---

## Before you plug anything in

### The DevKit probably won't leave you rows on both sides

This is the thing that derails ESP32 breadboard builds, and it bites here
harder than usual because **you need free holes on both sides** — the sticks
and the amp are on the left header, the display is on the right.

A standard breadboard row spans 1.1" from hole `a` to hole `j` (0.4" bank,
0.3" channel, 0.4" bank). Most 30-pin DevKits are 1.0" pin-to-pin, so they
land on `a` and `i`: four free holes on one side, one on the other. Wider
boards leave you nothing.

Measure yours across the pin rows, then pick:

- **Two half-size breadboards butted together**, centre channels aligned, the
  DevKit straddling the seam. Five clean holes per side. This is the fix.
- **Female-to-male jumpers straight onto the DevKit pins**, no breadboard for
  the ESP32 at all. Ugly, works, zero contact-resistance surprises.
- Live with the lopsided layout and put the display on the wide side.

### The joysticks don't want to live on a breadboard either

KY-023 modules are physically large and their 5-pin header sits on one edge
with the body overhanging. Don't fight it — run female-to-male jumpers out to
them and let them sit loose on the bench. You want to hold them like sticks
while testing anyway.

### Drop the SPI clock while you're on wires

In `platformio.ini`:

```ini
-DSPI_FREQUENCY=27000000     ; breadboard
; -DSPI_FREQUENCY=40000000   ; put this back once soldered
```

Jumper wires and breadboard rows add capacitance and inductance that a
soldered perfboard doesn't. 40 MHz is usually fine soldered and marginal on
wires — and "marginal" shows up as intermittent sparkle or a display that
works until it doesn't, which is a miserable thing to debug while you're also
bringing up four other modules. The menu shows a live frame counter, so you
can put the speed back up later and see immediately whether it helped.

---

## Wire list

Do power first, check it with a meter, *then* signals.

### Power — 12 wires

| Module | Pin | Goes to |
|---|---|---|
| ESP32 | `3V3` | 3V3 rail |
| ESP32 | `GND` | GND rail |
| ESP32 | `VIN` | 5V rail |
| Joystick 1 | `+5V` | **3V3 rail** (yes, despite the silkscreen) |
| Joystick 1 | `GND` | GND rail |
| Joystick 2 | `+5V` | **3V3 rail** |
| Joystick 2 | `GND` | GND rail |
| Audio amp | `Vin` | 5V rail |
| Audio amp | `GND` | GND rail |
| Display | `VCC` | 3V3 rail |
| Display | `GND` | GND rail |
| Display | `LED` | 3V3 rail |

### Signal — 15 wires

| Module | Pin | ESP32 | Net |
|---|---|---|---|
| Joystick 1 | `VRx` | `GPIO 32` | analog |
| Joystick 1 | `VRy` | `GPIO 33` | analog |
| Joystick 1 | `SW` | `GPIO 13` | button |
| Joystick 2 | `VRx` | `GPIO 34` | analog |
| Joystick 2 | `VRy` | `GPIO 35` | analog |
| Joystick 2 | `SW` | `GPIO 14` | button |
| Audio amp | `BCLK` | `GPIO 27` | I2S |
| Audio amp | `LRC` | `GPIO 26` | I2S |
| Audio amp | `DIN` | `GPIO 25` | I2S |
| Display | `CS` | `GPIO 15` | SPI |
| Display | `RESET` | `GPIO 4` | SPI |
| Display | `DC/RS` | `GPIO 2` | SPI |
| Display | `SDI (MOSI)` | `GPIO 23` | SPI |
| Display | `SCK` | `GPIO 18` | SPI |
| Display | `SDO (MISO)` | `GPIO 19` | SPI |

### Leave unconnected

`T_CLK` `T_CS` `T_DIN` `T_DO` `T_IRQ` on the display, `GAIN` and `SD` on the
amp.

> **Testing touch?** The separate `lcd-touch-test/` project does use those
> pins — `T_CLK`→18, `T_DIN`→23, `T_DO`→19 (all shared with the display's own
> SPI wires), `T_CS`→5, and `T_IRQ`→21. Flash that first to prove the panel
> before you wire the rest of the console. See its README.

`TOUCH_CS=5` is still defined in `platformio.ini` so GPIO 5 stays reserved —
TFT_eSPI will drive it as an output with nothing on the other end, which is
harmless. Nothing in the firmware reads the touch panel, so wiring it now is
five wires of clutter for no gain.

`GAIN` floating gives 9 dB. `SD` floating means "on, mono (L+R)/2", which is
what you want for one speaker.

---

## Four things that behave differently on a breadboard

**1. Backlight current will make your sticks drift.**

The KY-023 is a potentiometer across its own supply, so its output is
*ratiometric* — it's a fraction of whatever voltage you feed it. The ESP32's
ADC, meanwhile, is referenced to an internal bandgap, not to that supply. So
any sag in the joystick's 3V3 shows up directly as a shift in the reading.

The display backlight pulls ~70 mA. Push that through the same breadboard
rail and the same contact, and you get a supply droop that reads as stick
drift — and it changes with what's on screen, which makes it look like a
firmware bug. Feed the sticks from a rail hole well away from the LCD's, or
run them their own wire back to the DevKit's 3V3 pin.

If you see drift, open the calibration screen (hold P1's button at power-on)
and watch the raw numbers while the display is dark versus bright. If they
move, it's this.

**2. Don't run the stick wires alongside SCK.**

SCK and MOSI switch at tens of MHz. An analog wire running parallel to them
for a few inches picks up enough crosstalk to jitter the readings in time with
screen refresh. The pin map already helps — sticks and audio on the left
header, display on the right — so keep the physical layout the same way and
don't route stick wires across the board.

**3. The amp will brown out the ESP32 through the rails.**

Class-D amplifiers draw current in spikes, up to ~500 mA on loud effects.
Breadboard contacts have real resistance, so those spikes become voltage dips
at the DevKit, and the DevKit resets. Put a **470 µF electrolytic across the
amp's Vin and GND, physically at the amp**, not at the far end of the rail.

Symptom without it: console reboots the first time something explodes.

**4. Use both ground rails and tie them at the DevKit.**

Star the grounds rather than daisy-chaining module to module. The amp's return
current sharing a path with the joystick ground is the other half of the drift
problem above.

---

## Bring-up order

Don't wire it all and then flash. Each step here makes a specific class of
fault obvious:

1. **ESP32 alone.** Flash a blink. Proves board, USB, driver, cable.
2. **+ display.** Flash the console; you should get the splash and menu.
   White screen → suspect `CS` / `DC` / `RESET`. Mirrored or rotated →
   `TFT_ROTATION` in `Config.h`. Sparkle → lower `SPI_FREQUENCY`.
3. **+ joystick 1.** Menu navigation works. Hold the button at power-on for
   the calibration screen and confirm the raw values sit near mid-scale and
   sweep the full range.
4. **+ joystick 2.** Start any game locally.
5. **+ amp and speaker.** Sound appears. Constant hiss → ground loop, re-star
   your grounds. Reboots on loud effects → the 470 µF.
6. **+ second console.** Only once one unit is fully working.

Run `python3 tools/check_pins.py` any time you change a pin — it re-reads
`Config.h` and `platformio.ini` and tells you if the diagram still matches.

---

## If something is wrong

| Symptom | Most likely |
|---|---|
| White or blank screen | `CS`/`DC`/`RESET` swapped, or LCD `VCC` on the wrong rail |
| Screen sparkles intermittently | `SPI_FREQUENCY` too high for wires |
| Sticks drift, worse on bright screens | backlight droop — see note 1 |
| Sticks jitter in time with the display | stick wires running next to `SCK` |
| One axis inverted | flip `P1_Y_INVERT` etc. in `Config.h` |
| Axes swapped | set `P1_SWAP_XY` |
| Analog reads garbage once linked | an axis landed on ADC2; only 32–39 are safe |
| Button always reads pressed | `SW` on an input-only pin (34–39) with no pull-up |
| No sound at all | check `BCLK`/`LRC`/`DIN` order — swapping two gives silence |
| Reboots when audio plays | missing bulk cap at the amp |
| Two consoles never pair | different `LINK_CHANNEL`, or one radio never started |
