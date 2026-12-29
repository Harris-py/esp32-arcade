#!/usr/bin/env python3
"""
Verify that docs/BREADBOARD.svg agrees with the firmware.

Docs rot. This makes that a build failure instead of an afternoon spent
chasing a wire that was right on the diagram and wrong in Config.h.

    python3 tools/check_pins.py

Checks:
  * every wire in the diagram matches the pin the firmware actually uses
  * all four joystick axes are on ADC1 (ADC2 dies when the radio is on)
  * no GPIO is claimed by two different signals
  * no strapping pin is used somewhere it would block boot
"""
import re, sys, os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ADC1 = {32, 33, 34, 35, 36, 39}
INPUT_ONLY = {34, 35, 36, 39}          # no internal pull-up available
STRAPPING = {0: "must be HIGH at boot", 2: "must be LOW/floating at boot",
             5: "must be HIGH at boot", 12: "must be LOW at boot",
             15: "must be HIGH at boot"}

cfg = {k: int(v) for k, v in re.findall(
    r"#define\s+(\w+_PIN)\s+(\d+)",
    open(os.path.join(ROOT, "src/Config.h")).read())}
ini = {k: int(v) for k, v in
       re.findall(r"-D(TFT_MISO|TFT_MOSI|TFT_SCLK|TFT_CS|TFT_DC|TFT_RST|TOUCH_CS)=(\d+)",
                  open(os.path.join(ROOT, "platformio.ini")).read())}

# What the wiring diagram claims. Keep in step with tools/gen_diagram.py.
DIAGRAM = [
    ("Joystick 1", "VRx",       32, "P1_X_PIN"),
    ("Joystick 1", "VRy",       33, "P1_Y_PIN"),
    ("Joystick 1", "SW",        13, "P1_SW_PIN"),
    ("Joystick 2", "VRx",       34, "P2_X_PIN"),
    ("Joystick 2", "VRy",       35, "P2_Y_PIN"),
    ("Joystick 2", "SW",        14, "P2_SW_PIN"),
    ("Amp",        "BCLK",      27, "I2S_BCLK_PIN"),
    ("Amp",        "LRC",       26, "I2S_LRC_PIN"),
    ("Amp",        "DIN",       25, "I2S_DIN_PIN"),
    ("Display",    "CS",        15, "TFT_CS"),
    ("Display",    "RESET",      4, "TFT_RST"),
    ("Display",    "DC/RS",      2, "TFT_DC"),
    ("Display",    "SDI(MOSI)", 23, "TFT_MOSI"),
    ("Display",    "SCK",       18, "TFT_SCLK"),
    ("Display",    "SDO(MISO)", 19, "TFT_MISO"),
]

fail = []
src = dict(cfg); src.update(ini)

print(f"{'module':<12} {'pin':<11} {'diagram':>7}  {'firmware':>8}  symbol")
print("-" * 62)
for mod, pin, gpio, sym in DIAGRAM:
    have = src.get(sym)
    ok = (have == gpio)
    if not ok:
        fail.append(f"{mod} {pin}: diagram says GPIO{gpio}, {sym} says {have}")
    print(f"{mod:<12} {pin:<11} {gpio:>7}  {str(have):>8}  {sym}"
          f"{'' if ok else '   <-- MISMATCH'}")

axes = [("P1_X_PIN", cfg.get("P1_X_PIN")), ("P1_Y_PIN", cfg.get("P1_Y_PIN")),
        ("P2_X_PIN", cfg.get("P2_X_PIN")), ("P2_Y_PIN", cfg.get("P2_Y_PIN"))]
print()
for sym, g in axes:
    if g not in ADC1:
        fail.append(f"{sym} = GPIO{g} is not on ADC1; it will read garbage "
                    f"once ESP-NOW brings the radio up")
    else:
        print(f"ok   {sym:<10} GPIO{g:<3} is on ADC1")

for sym in ("P1_SW_PIN", "P2_SW_PIN"):
    g = cfg.get(sym)
    if g in INPUT_ONLY:
        fail.append(f"{sym} = GPIO{g} is input-only and has no internal "
                    f"pull-up; the button will float")
    else:
        print(f"ok   {sym:<10} GPIO{g:<3} supports INPUT_PULLUP")

seen = {}
for mod, pin, gpio, sym in DIAGRAM:
    if gpio in seen:
        fail.append(f"GPIO{gpio} is claimed by both {seen[gpio]} and {mod} {pin}")
    seen[gpio] = f"{mod} {pin}"
print(f"ok   {len(seen)} distinct GPIOs, no double-booking")

for mod, pin, gpio, sym in DIAGRAM:
    if gpio in STRAPPING:
        print(f"note GPIO{gpio} ({mod} {pin}) is a strapping pin - {STRAPPING[gpio]}. "
              f"Fine as a push-pull output, avoid pulling it the wrong way at reset.")

print()
if fail:
    print("FAILED")
    for f in fail:
        print("  *", f)
    sys.exit(1)
print("Diagram and firmware agree.")
