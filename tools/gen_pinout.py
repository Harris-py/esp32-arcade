# -*- coding: utf-8 -*-
"""ESP32S NodeMCU pinout card, annotated for this project.
Cross-checked against Config.h and build_opt.h by check_card.py."""
import os

W, H = 1240, 1212
NET = {"5V":"#d0453f","3V3":"#e08a2e","GND":"#3d3d3d","SPI":"#2f6fc0",
       "ANA":"#2e9457","I2S":"#8250df","BTN":"#b8860b","FREE":"#9aa1ad",
       "DANGER":"#b3261e","SER":"#6a5acd"}

# ESP32S NodeMCU / DevKit V1, 38-pin (ESP-32S v1.1). Transcribed from the
# board silkscreen. 19 pins per side.
LEFT = [
 ("3V3",  None,"3V3 rail",                 "3V3", "sticks and LCD run from here"),
 ("EN",   None,"reset, active low",        "FREE","pull low to reboot"),
 ("SVP",  36,  "free",                     "FREE","ADC1 · input-only · VP/VN glitch erratum"),
 ("SVN",  39,  "free",                     "FREE","ADC1 · input-only"),
 ("P34",  34,  "P2 stick  VRx",            "ANA", "ADC1 · input-only, no pull-up"),
 ("P35",  35,  "P2 stick  VRy",            "ANA", "ADC1 · input-only, no pull-up"),
 ("P32",  32,  "P1 stick  VRx",            "ANA", "ADC1"),
 ("P33",  33,  "P1 stick  VRy",            "ANA", "ADC1"),
 ("P25",  25,  "amp  DIN",                 "I2S", "ADC2 — unusable as analog in"),
 ("P26",  26,  "amp  LRC",                 "I2S", "ADC2 — unusable as analog in"),
 ("P27",  27,  "amp  BCLK",                "I2S", "ADC2 — unusable as analog in"),
 ("P14",  14,  "P2 button  SW",            "BTN", "INPUT_PULLUP · pulses at boot"),
 ("P12",  12,  "LEAVE UNCONNECTED",        "DANGER","strapping: HIGH at boot picks 1.8 V flash — board will not start"),
 ("GND",  None,"ground rail",              "GND", ""),
 ("P13",  13,  "P1 button  SW",            "BTN", "INPUT_PULLUP"),
 ("SD2",  9,   "DO NOT USE",               "DANGER","wired to the internal SPI flash"),
 ("SD3",  10,  "DO NOT USE",               "DANGER","wired to the internal SPI flash"),
 ("CMD",  11,  "DO NOT USE",               "DANGER","wired to the internal SPI flash"),
 ("5V",   None,"5 V rail",                 "5V",  "amp Vin comes from here"),
]
RIGHT = [
 ("GND",  None,"ground rail",              "GND", ""),
 ("P23",  23,  "LCD SDI (MOSI) + T_DIN",   "SPI", ""),
 ("P22",  22,  "free",                     "FREE","natural I2C SDA"),
 ("TX0",  1,   "USB serial — keep clear",  "SER", "Serial Monitor"),
 ("RX0",  3,   "USB serial — keep clear",  "SER", "Serial Monitor"),
 ("P21",  21,  "LCD T_IRQ  (test only)",   "SPI", "natural I2C SCL · console does not use it"),
 ("GND",  None,"ground rail",              "GND", ""),
 ("P19",  19,  "LCD SDO (MISO) + T_DO",    "SPI", ""),
 ("P18",  18,  "LCD SCK + T_CLK",          "SPI", ""),
 ("P5",   5,   "LCD T_CS",                 "SPI", "strapping: must be HIGH at boot (it is)"),
 ("TX2",  17,  "free",                     "FREE","not free on WROVER (PSRAM)"),
 ("RX2",  16,  "free",                     "FREE","not free on WROVER (PSRAM)"),
 ("P4",   4,   "LCD RESET",                "SPI", "ADC2"),
 ("P0",   0,   "BOOT button — keep clear", "DANGER","strapping: LOW at boot enters flash mode"),
 ("P2",   2,   "LCD DC / RS",              "SPI", "strapping · ADC2 · onboard LED on some boards"),
 ("P15",  15,  "LCD CS",                   "SPI", "strapping · ADC2"),
 ("SD1",  8,   "DO NOT USE",               "DANGER","wired to the internal SPI flash"),
 ("SD0",  7,   "DO NOT USE",               "DANGER","wired to the internal SPI flash"),
 ("CLK",  6,   "DO NOT USE",               "DANGER","wired to the internal SPI flash"),
]

BX0, BX1, BY0, BY1 = 452, 700, 96, 1096
P0, PSTEP = 138, 52

def esc(t): return t.replace("&","&amp;").replace("<","&lt;").replace(">","&gt;")

def build():
    tp, ts, brd, box = "#16181d", "#606672", "#ccd1da", "#f6f7f9"
    o=[]; a=o.append
    a(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" role="img" '
      f'font-family="ui-sans-serif,system-ui,-apple-system,Segoe UI,Roboto,sans-serif">')
    a('<title>ESP32 DevKit pinout for the handheld arcade</title>')
    a('<desc>Every pin of a 30-pin ESP32 DevKit / NodeMCU-32 board labelled with its '
      'role in this project, plus ADC1, ADC2, input-only and strapping-pin flags.</desc>')
    a(f'<rect width="{W}" height="{H}" fill="#ffffff"/>')

    a(f'<text x="60" y="48" font-size="28" font-weight="700" fill="{tp}">ESP32S NodeMCU pinout</text>')
    a(f'<text x="60" y="74" font-size="14" fill="{ts}">as wired for the handheld arcade  ·  38-pin ESP-32S layout, read off the board silkscreen</text>')
    a(f'<rect x="740" y="24" width="440" height="56" rx="8" fill="#fff6e5" stroke="#e08a2e"/>')
    a(f'<text x="756" y="46" font-size="12.5" font-weight="700" fill="#8a5200">Physical pin ORDER varies by vendor.</text>')
    a(f'<text x="756" y="64" font-size="12" fill="#8a5200">Match the GPIO numbers to your silkscreen, not the positions.</text>')

    # board
    a(f'<rect x="{BX0}" y="{BY0}" width="{BX1-BX0}" height="{BY1-BY0}" rx="12" '
      f'fill="{box}" stroke="{brd}" stroke-width="1.6"/>')
    # No module outline: it collided with the GPIO numbers on the top rows.
    a(f'<text x="{(BX0+BX1)//2}" y="{BY0+24}" font-size="11.5" text-anchor="middle" '
      f'fill="{ts}">antenna end</text>')
    a(f'<text x="{(BX0+BX1)//2}" y="{BY1-8}" font-size="10.5" text-anchor="middle" fill="{ts}">USB end</text>')

    for side, rows in (("L", LEFT), ("R", RIGHT)):
        for i, (silk, gpio, role, net, cap) in enumerate(rows):
            y = P0 + i*PSTEP
            c = NET[net]
            used = net not in ("FREE", "SER", "DANGER")
            # pad + stub
            if side == "L":
                a(f'<rect x="{BX0-4}" y="{y-9}" width="12" height="18" rx="2" fill="{brd}"/>')
                a(f'<line x1="{BX0-20}" y1="{y}" x2="{BX0-4}" y2="{y}" stroke="{c}" stroke-width="3"/>')
                a(f'<circle cx="{BX0-20}" cy="{y}" r="4" fill="{c}"/>')
                a(f'<text x="{BX0+16}" y="{y+5}" font-size="14" font-weight="700" fill="{tp}">{silk}</text>')
                if gpio is not None:
                    a(f'<text x="{BX0+72}" y="{y+5}" font-size="11.5" fill="{ts}">GPIO {gpio}</text>')
                a(f'<text x="{BX0-32}" y="{y-1}" font-size="14" font-weight="600" text-anchor="end" '
                  f'fill="{c}">{esc(role)}</text>')
                if cap:
                    a(f'<text x="{BX0-32}" y="{y+15}" font-size="11" text-anchor="end" fill="{ts}">{esc(cap)}</text>')
            else:
                a(f'<rect x="{BX1-8}" y="{y-9}" width="12" height="18" rx="2" fill="{brd}"/>')
                a(f'<line x1="{BX1+4}" y1="{y}" x2="{BX1+20}" y2="{y}" stroke="{c}" stroke-width="3"/>')
                a(f'<circle cx="{BX1+20}" cy="{y}" r="4" fill="{c}"/>')
                a(f'<text x="{BX1-16}" y="{y+5}" font-size="14" font-weight="700" text-anchor="end" fill="{tp}">{silk}</text>')
                if gpio is not None:
                    a(f'<text x="{BX1-72}" y="{y+5}" font-size="11.5" text-anchor="end" fill="{ts}">GPIO {gpio}</text>')
                a(f'<text x="{BX1+32}" y="{y-1}" font-size="14" font-weight="600" fill="{c}">{esc(role)}</text>')
                if cap:
                    a(f'<text x="{BX1+32}" y="{y+15}" font-size="11" fill="{ts}">{esc(cap)}</text>')

    # legend
    ly = 1136
    a(f'<line x1="60" y1="{ly-22}" x2="{W-60}" y2="{ly-22}" stroke="{brd}"/>')
    x = 60
    for net, label in [("ANA","joystick axis"),("BTN","joystick button"),("I2S","audio amp"),
                       ("SPI","display + touch"),("3V3","3V3"),("5V","5V"),("GND","ground"),
                       ("FREE","free for you"),("SER","USB serial"),("DANGER","leave alone")]:
        a(f'<line x1="{x}" y1="{ly}" x2="{x+22}" y2="{ly}" stroke="{NET[net]}" stroke-width="4"/>')
        a(f'<text x="{x+29}" y="{ly+4}" font-size="11.5" fill="{ts}">{label}</text>')
        x += 40 + len(label)*6.4
    a(f'<text x="60" y="{ly+26}" font-size="11.5" fill="{ts}">'
      f'ADC2 pins cannot be read as analog inputs while WiFi/ESP-NOW is running — that is why all four joystick axes sit on ADC1 (GPIO 32-39).</text>')
    a('</svg>')
    return "\n".join(o)

# ---------------------------------------------------------------------
#  The card must agree with the firmware. This caught GPIO 14 being
#  labelled "free" when it is actually player 2's button.
# ---------------------------------------------------------------------
def verify(root):
    import re, sys
    cfg = {k: int(v) for k, v in re.findall(r"#define\s+(\w+_PIN)\s+(\d+)",
           open(os.path.join(root, "src/Config.h")).read())}
    tft = {k: int(v) for k, v in re.findall(r"-D(TFT_MISO|TFT_MOSI|TFT_SCLK|TFT_CS|TFT_DC|TFT_RST|TOUCH_CS)=(\d+)",
           open(os.path.join(root, "platformio.ini")).read())}
    want = {
        cfg["P1_X_PIN"]: "P1 stick  VRx", cfg["P1_Y_PIN"]: "P1 stick  VRy",
        cfg["P2_X_PIN"]: "P2 stick  VRx", cfg["P2_Y_PIN"]: "P2 stick  VRy",
        cfg["P1_SW_PIN"]: "P1 button  SW", cfg["P2_SW_PIN"]: "P2 button  SW",
        cfg["I2S_DIN_PIN"]: "amp  DIN", cfg["I2S_LRC_PIN"]: "amp  LRC",
        cfg["I2S_BCLK_PIN"]: "amp  BCLK",
        tft["TFT_MOSI"]: "LCD SDI (MOSI) + T_DIN", tft["TFT_MISO"]: "LCD SDO (MISO) + T_DO",
        tft["TFT_SCLK"]: "LCD SCK + T_CLK", tft["TFT_CS"]: "LCD CS",
        tft["TFT_DC"]: "LCD DC / RS", tft["TFT_RST"]: "LCD RESET",
        tft["TOUCH_CS"]: "LCD T_CS",
    }
    card = {g: r for (_, g, r, _, _) in LEFT + RIGHT if g is not None}
    bad = []
    for g, role in sorted(want.items()):
        if card.get(g) != role:
            bad.append("GPIO %-2d firmware says %-24s card says %s" % (g, role, card.get(g)))
    # nothing the firmware uses may be shown as free
    for g, role in card.items():
        if role == "free" and g in want: bad.append("GPIO %d shown free but is used" % g)
    print("%-14s %d pins cross-checked" % ("[pinout]", len(want)))
    for b in bad: print("  MISMATCH:", b)
    if bad: sys.exit(1)
    print("[pinout]       card agrees with Config.h and platformio.ini")

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if not os.path.isdir(os.path.join(root, "src")):
    root = "/sessions/friendly-admiring-goodall/mnt/outputs/esp32-console"
verify(root)
open(os.path.join(root, "docs", "PINOUT_ESP32.svg"), "w").write(build())
print("[pinout]       wrote docs/PINOUT_ESP32.svg")
