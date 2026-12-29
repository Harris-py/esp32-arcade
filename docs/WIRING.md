# Wiring

Everything below assumes the ESP32 DevKit (WROOM-32) in your photo, the red
2.4" ILI9341 SPI board, an Adafruit-style MAX98357A, and two KY-023 sticks.

---

## Read this before you solder anything

**1. Power the joysticks from 3V3, not 5V.**
The KY-023 silkscreen says `+5V`. Ignore it. The stick is just a pair of
potentiometers wired across your supply rail, so its output swings all the way
up to whatever you feed it. An ESP32 ADC pin is 3.3 V max and is *not* 5 V
tolerant. Feed it 5 V and you will slowly cook the input. 3V3 works perfectly
and gives you the full ADC range.

**2. All four analog axes are on ADC1. This is not negotiable.**
The ESP32 has two ADCs. ADC2 shares silicon with the WiFi radio, and the radio
wins. The moment ESP-NOW comes up, `analogRead()` on any ADC2 pin returns
garbage or hangs. Since you want the two-console link, every axis lives on
ADC1: **GPIO 32, 33, 34, 35, 36, 39**. Nothing else.

I used 32/33/34/35 and left 36/39 free — those two (labelled VP/VN) have a
documented erratum where a reading can glitch if the ADC amplifier was
recently powered down. Avoidable, so I avoided it.

**3. Check your LCD board's voltage before wiring VCC.**
Look at the pin header edge of the red board. If there's a small 5-pin regulator
(AMS1117) and/or a 20-pin logic chip (74HC245), the board is 5 V tolerant —
VCC to 5V is fine and you get a brighter backlight. If the back is bare, it is
**3.3 V only** — VCC to 3V3. When in doubt, use 3V3; worst case it's a bit dim,
versus worst case of the other choice, which is a dead panel.

**4. One ground. All of it.**
ESP32 GND, LCD GND, amp GND, both sticks' GND, speaker negative — all common.
Star them back to the ESP32 GND pin rather than daisy-chaining, or the amp's
current draw will show up as noise on your ADC readings.

**5. The amp needs a speaker you don't have yet.**
MAX98357A is a 3 W Class-D into 4–8 Ω. Any small 4 Ω or 8 Ω speaker works. Do
**not** connect headphones — it's a bridged output, neither terminal is ground,
and you'll short it. Feed the amp's Vin from **5V** (USB rail) for real volume;
3V3 works but is noticeably quieter.

---

## Pin map

### Display — ILI9341 (SPI, VSPI bus)

| LCD pin | ESP32 | Note |
|---|---|---|
| VCC   | 3V3 (or 5V — see note 3) | |
| GND   | GND | |
| CS    | GPIO 15 | |
| RESET | GPIO 4  | |
| DC/RS | GPIO 2  | GPIO2 is a strapping pin but only matters at boot |
| SDI (MOSI) | GPIO 23 | |
| SCK   | GPIO 18 | |
| LED   | 3V3 | see below if you want dimming |
| SDO (MISO) | GPIO 19 | only needed for touch; leave off if unused |
| T_CLK | GPIO 18 | shares SPI clock |
| T_CS  | GPIO 5  | |
| T_DIN | GPIO 23 | shares MOSI |
| T_DO  | GPIO 19 | shares MISO |
| T_IRQ | — | not used |

Touch is wired but unused by the games — the joysticks are the interface.
It's there so you can add a touch menu later without rewiring.

**Backlight dimming (optional):** move `LED` to GPIO 21 through a 100 Ω resistor,
set `-DTFT_BL=21 -DTFT_BACKLIGHT_ON=HIGH` in `platformio.ini`, and you can PWM
it. Some LCD boards draw more than a GPIO can source, in which case drive a
2N3904 / BC547 from the GPIO instead of the LED pin directly.

### Audio — MAX98357A (I2S)

| Amp pin | ESP32 | Note |
|---|---|---|
| Vin  | 5V | 3V3 works, quieter |
| GND  | GND | |
| BCLK | GPIO 27 | your board silkscreens this `BCLK` |
| LRC  | GPIO 26 | a.k.a. LRCLK / WS |
| DIN  | GPIO 25 | |
| GAIN | leave floating | = 9 dB. To GND = 12 dB, to Vin = 15 dB |
| SD   | leave floating | pulled high internally = always on |

`SD` doubles as a channel selector: floating/high is (L+R)/2, which is what you
want for one speaker. Tie it to GND to hard-mute.

Speaker goes to the green screw terminal: `+` and `−`. Polarity doesn't matter
with a single speaker.

### Joysticks — 2× KY-023

| Stick pin | Player 1 | Player 2 |
|---|---|---|
| GND  | GND | GND |
| +5V  | **3V3** | **3V3** |
| VRx  | GPIO 32 | GPIO 34 |
| VRy  | GPIO 33 | GPIO 35 |
| SW   | GPIO 13 | GPIO 14 |

`SW` is a momentary switch to GND. The firmware enables `INPUT_PULLUP`, so no
external resistor needed. GPIO 34/35 are input-only which is fine — they're
only ever read.

If a stick moves the wrong direction after assembly, don't resolder. Flip
`P1_Y_INVERT` etc. in `src/Config.h`. If you mounted one rotated 90°, set
`P1_SWAP_XY`.

---

## Pins still free

`GPIO 0, 12, 16, 17, 21, 22, 36, 39` plus `TX0/RX0 (1/3)` if you give up serial.

- **21 / 22** — the natural I²C pair, if you want a battery gauge or an IMU later.
- **16 / 17** — free on WROOM. **Not** free on WROVER (PSRAM uses them). Your
  module is a plain ESP-32 WROOM so you're fine.
- **12** — avoid. It's a strapping pin that must read LOW at boot; a pull-up
  here bricks boot until you unplug it.
- **0** — avoid for anything with a pull-down; it's the bootloader button pin.

---

## Power

USB alone is enough for bring-up. For a real handheld:

- 1× 18650 or a 1000 mAh+ LiPo → TP4056 charger module → boost to 5 V → ESP32 `5V` pin
- Do **not** feed a raw LiPo (4.2 V) into the `5V` pin and expect the amp to
  behave; it browns out on bass hits. A cheap MT3608 boost to 5 V fixes it.
- Add a 470 µF electrolytic across the amp's Vin/GND. Class-D amps pull current
  in spikes and will reset your ESP32 without it. This is the single most
  common "my console randomly reboots" cause.

Rough draw: ESP32 ~80 mA (160 mA with the radio transmitting), LCD + backlight
~70 mA, amp idle ~3 mA and up to ~500 mA peak on loud effects.

---

## Bring-up order

Solder and test in this order — it makes faults obvious:

1. **ESP32 alone.** Flash a blink. Confirms board + USB + drivers.
2. **+ LCD.** Flash the console. You should get the menu. If it's white,
   suspect CS/DC/RST. If it's mirrored or rotated, change `TFT_ROTATION`.
3. **+ Joystick 1.** Menu navigation should work. Open the calibration screen
   (hold P1 button while powering on) to see live raw ADC values.
4. **+ Joystick 2.** Start any game locally.
5. **+ Amp and speaker.** Sound should appear. Hiss with nothing playing means
   a ground loop — re-star your grounds.
6. **+ Second console.** Only after one unit fully works.
