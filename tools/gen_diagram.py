# -*- coding: utf-8 -*-
"""Breadboard wiring diagram, generated from one pin table so the picture
and the docs cannot drift apart. Emits a print SVG and a chat SVG."""
import os

W, H = 1320, 1020

NET = {"5V":"#d0453f","3V3":"#e08a2e","GND":"#3d3d3d",
       "SPI":"#2f6fc0","ANA":"#2e9457","I2S":"#8250df","BTN":"#b8860b"}

# ESP32S NodeMCU, 38 pin, transcribed from the board silkscreen. The
# labels are unique keys; DISP maps them back to what is printed.
ESP_L = ["3V3","EN","36","39","34","35","32","33","25","26","27","14","12","GNDa","13","SD2","SD3","CMD","5V"]
ESP_R = ["GNDb","23","22","TX0","RX0","21","GNDc","19","18","5","17","16","4","0","2","15","SD1","SD0","CLK"]
DISP  = {"GNDa":"GND","GNDb":"GND","GNDc":"GND"}
EX0, EX1, EY0, EY1 = 510, 740, 148, 812
PIN0, PSTEP = 172, 34

def ey(n, s): return PIN0 + (ESP_L if s=="L" else ESP_R).index(n)*PSTEP

J1 = dict(t="JOYSTICK 1",  s="KY-023  ·  player 1", x0=60, x1=290, y0=148, step=26,
          pins=["GND","+5V","VRx","VRy","SW"], side="R")
J2 = dict(t="JOYSTICK 2",  s="KY-023  ·  player 2", x0=60, x1=290, y0=362, step=26,
          pins=["GND","+5V","VRx","VRy","SW"], side="R")
AMP= dict(t="AUDIO AMP",   s="MAX98357A  ·  I2S",   x0=60, x1=290, y0=576, step=26,
          pins=["LRC","BCLK","DIN","GAIN","SD","GND","Vin"], side="R")
LCD= dict(t="DISPLAY",     s="ILI9341  ·  320x240 SPI", x0=940, x1=1180, y0=148, step=42,
          pins=["VCC","GND","CS","RESET","DC/RS","SDI(MOSI)","SCK","LED",
                "SDO(MISO)","T_CLK","T_CS","T_DIN","T_DO","T_IRQ"], side="L")
MODS = (J1, J2, AMP, LCD)

def my(m,p): return m["y0"] + 54 + m["pins"].index(p)*m["step"]
def mh(m):   return 54 + len(m["pins"])*m["step"] + 12

WIRES = [
    (J1,"VRx","32","L","ANA","P1 X"),
    (J1,"VRy","33","L","ANA","P1 Y"),
    (J1,"SW", "13","L","BTN","P1 button"),
    (J2,"VRx","34","L","ANA","P2 X"),
    (J2,"VRy","35","L","ANA","P2 Y"),
    (J2,"SW", "14","L","BTN","P2 button"),
    (AMP,"BCLK","27","L","I2S","bit clock"),
    (AMP,"LRC", "26","L","I2S","word select"),
    (AMP,"DIN", "25","L","I2S","data"),
    (LCD,"CS",       "15","R","SPI","chip select"),
    (LCD,"RESET",    "4", "R","SPI","reset"),
    (LCD,"DC/RS",    "2", "R","SPI","data / command"),
    (LCD,"SDI(MOSI)","23","R","SPI","MOSI"),
    (LCD,"SCK",      "18","R","SPI","clock"),
    (LCD,"SDO(MISO)","19","R","SPI","MISO"),
]
POWER = [(J1,"+5V","3V3"),(J1,"GND","GND"),
         (J2,"+5V","3V3"),(J2,"GND","GND"),
         (AMP,"Vin","5V"),(AMP,"GND","GND"),
         (LCD,"VCC","3V3"),(LCD,"GND","GND"),(LCD,"LED","3V3")]
# Touch is on the same SPI bus and TOUCH_CS is reserved in platformio.ini,
# but no screen in the firmware uses it. Five wires you don't need yet.
SKIP  = {"T_CLK","T_CS","T_DIN","T_DO","T_IRQ"}
DEAD  = {"GAIN","SD"} | SKIP

def esc(s): return s.replace("&","&amp;").replace("<","&lt;").replace(">","&gt;")

def build(printable):
    tp  = "#16181d" if printable else "var(--text-primary)"
    ts  = "#606672" if printable else "var(--text-secondary)"
    box = "#f6f7f9" if printable else "rgba(127,127,127,.07)"
    halo = "#ffffff"
    brd = "#ccd1da" if printable else "rgba(127,127,127,.35)"
    o=[];a=o.append
    a(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" role="img" '
      f'font-family="ui-sans-serif,system-ui,-apple-system,Segoe UI,Roboto,sans-serif">')
    a('<title>ESP32 handheld console breadboard wiring</title>')
    a('<desc>Two KY-023 joysticks and a MAX98357A I2S amplifier connect to the left '
      'header of an ESP32 DevKit; an ILI9341 SPI display connects to the right header. '
      'All four joystick axes sit on ADC1 pins so they keep working when the ESP-NOW '
      'radio is active.</desc>')
    if printable: a(f'<rect width="{W}" height="{H}" fill="#ffffff"/>')

    a(f'<text x="60" y="46" font-size="27" font-weight="700" fill="{tp}">Breadboard wiring</text>')
    a(f'<text x="60" y="72" font-size="14.5" fill="{ts}">ESP32S NodeMCU  ·  ILI9341  ·  '
      f'MAX98357A  ·  2x KY-023  &#8212;  generated from src/Config.h</text>')
    a(f'<text x="{W-60}" y="44" font-size="12.5" text-anchor="end" fill="{ts}">'
      f'sticks + audio use the LEFT header</text>')
    a(f'<text x="{W-60}" y="64" font-size="12.5" text-anchor="end" fill="{ts}">'
      f'display uses the RIGHT header</text>')
    a(f'<text x="{W-60}" y="84" font-size="12.5" text-anchor="end" fill="{ts}">'
      f'38-pin ESP32S NodeMCU</text>')

    # ---------------- ESP32
    a(f'<rect x="{EX0}" y="{EY0}" width="{EX1-EX0}" height="{EY1-EY0}" rx="10" '
      f'fill="{box}" stroke="{brd}" stroke-width="1.5"/>')
    a(f'<text x="{(EX0+EX1)//2}" y="{EY0-8}" font-size="10.5" text-anchor="middle" '
      f'fill="{ts}">antenna end</text>')

    used = {w[2] for w in WIRES} | {"3V3","GNDa","GNDb","GNDc","5V"}
    for s,lst in (("L",ESP_L),("R",ESP_R)):
        for n in lst:
            y=ey(n,s); on = n in used; op = 1 if on else .38
            lbl = DISP.get(n, n)          # GNDa/b/c are unique keys, not labels
            if s=="L":
                a(f'<line x1="{EX0-14}" y1="{y}" x2="{EX0}" y2="{y}" stroke="{brd}" stroke-width="2"/>')
                a(f'<text x="{EX0+10}" y="{y+4}" font-size="12.5" fill="{tp}" '
                  f'font-weight="{700 if on else 400}" opacity="{op}">{lbl}</text>')
            else:
                a(f'<line x1="{EX1}" y1="{y}" x2="{EX1+14}" y2="{y}" stroke="{brd}" stroke-width="2"/>')
                a(f'<text x="{EX1-10}" y="{y+4}" font-size="12.5" text-anchor="end" fill="{tp}" '
                  f'font-weight="{700 if on else 400}" opacity="{op}">{lbl}</text>')

    # ---------------- modules
    for m in MODS:
        a(f'<rect x="{m["x0"]}" y="{m["y0"]}" width="{m["x1"]-m["x0"]}" height="{mh(m)}" '
          f'rx="10" fill="{box}" stroke="{brd}" stroke-width="1.5"/>')
        a(f'<text x="{m["x0"]+16}" y="{m["y0"]+26}" font-size="14.5" font-weight="700" '
          f'fill="{tp}">{m["t"]}</text>')
        a(f'<text x="{m["x0"]+16}" y="{m["y0"]+44}" font-size="11" fill="{ts}">{esc(m["s"])}</text>')
        for p in m["pins"]:
            y=my(m,p); op = .35 if p in DEAD else 1
            if m["side"]=="R":
                a(f'<line x1="{m["x1"]}" y1="{y}" x2="{m["x1"]+13}" y2="{y}" '
                  f'stroke="{brd}" stroke-width="2"/>')
                a(f'<text x="{m["x1"]-12}" y="{y+4}" font-size="12" text-anchor="end" '
                  f'fill="{tp}" opacity="{op}">{esc(p)}</text>')
            else:
                a(f'<line x1="{m["x0"]-13}" y1="{y}" x2="{m["x0"]}" y2="{y}" '
                  f'stroke="{brd}" stroke-width="2"/>')
                a(f'<text x="{m["x0"]+12}" y="{y+4}" font-size="12" '
                  f'fill="{tp}" opacity="{op}">{esc(p)}</text>')

    # ---------------- signal wires
    for i,(m,mp,ep,side,net,note) in enumerate([w for w in WIRES if w[3]=="L"]):
        y1,y2 = my(m,mp), ey(ep,"L"); cx = 352+i*16; c = NET[net]
        a(f'<path d="M {m["x1"]+13} {y1} H {cx} V {y2} H {EX0-14}" fill="none" '
          f'stroke="{c}" stroke-width="2.3" stroke-linejoin="round"/>')
        a(f'<circle cx="{m["x1"]+13}" cy="{y1}" r="3.4" fill="{c}"/>')
        a(f'<circle cx="{EX0-14}" cy="{y2}" r="3.4" fill="{c}"/>')
        for fl,st,sw in ((halo,halo,4.0),(c,"none",0)):
            a(f'<text x="{EX0-20}" y="{y2-7}" font-size="10.5" font-weight="600" '
              f'text-anchor="end" fill="{fl}" stroke="{st}" stroke-width="{sw}" '
              f'stroke-linejoin="round">{note}</text>')
    for i,(m,mp,ep,side,net,note) in enumerate([w for w in WIRES if w[3]=="R"]):
        y1,y2 = my(m,mp), ey(ep,"R"); cx = 906-i*20; c = NET[net]
        a(f'<path d="M {m["x0"]-13} {y1} H {cx} V {y2} H {EX1+14}" fill="none" '
          f'stroke="{c}" stroke-width="2.3" stroke-linejoin="round"/>')
        a(f'<circle cx="{m["x0"]-13}" cy="{y1}" r="3.4" fill="{c}"/>')
        a(f'<circle cx="{EX1+14}" cy="{y2}" r="3.4" fill="{c}"/>')
        for fl,st,sw in ((halo,halo,4.0),(c,"none",0)):
            a(f'<text x="{EX1+20}" y="{y2-7}" font-size="10.5" font-weight="600" '
              f'fill="{fl}" stroke="{st}" stroke-width="{sw}" '
              f'stroke-linejoin="round">{note}</text>')

    # ---------------- power pills, drawn inside each box so they never
    # collide with the wire channels
    def pill(x,y,net):
        c=NET[net]
        a(f'<rect x="{x}" y="{y-9}" width="36" height="18" rx="9" fill="{c}"/>')
        a(f'<text x="{x+18}" y="{y+4}" font-size="10.5" font-weight="700" '
          f'text-anchor="middle" fill="#ffffff">{net}</text>')
    for m,mp,net in POWER:
        pill(m["x1"]-96 if m["side"]=="R" else m["x0"]+150, my(m,mp), net)
    pill(EX0+52, ey("5V","L"), "5V")
    a(f'<text x="{(EX0+EX1)//2}" y="{EY1+26}" font-size="11" text-anchor="middle" '
      f'fill="{ts}">the board&#8217;s own 3V3, GND and 5V pins feed the breadboard rails</text>')

    # ---------------- skip-touch callout
    ty = my(LCD,"T_CLK")-6
    a(f'<path d="M {LCD["x1"]} {ty} h 14" stroke="{brd}" stroke-width="1.5" fill="none"/>')
    a(f'<rect x="{LCD["x1"]+14}" y="{ty-8}" width="118" height="86" rx="7" '
      f'fill="{box}" stroke="{brd}" stroke-dasharray="4 3"/>')
    for k,line in enumerate(["Leave these five","unconnected.","The firmware never",
                             "uses touch, and it","is 5 fewer wires."]):
        a(f'<text x="{LCD["x1"]+26}" y="{ty+10+k*15}" font-size="10.5" fill="{ts}">{line}</text>')

    # ---------------- legend
    ly = 880
    a(f'<line x1="60" y1="{ly-24}" x2="{W-60}" y2="{ly-24}" stroke="{brd}"/>')
    x=60
    for net,label,kind in [("5V","to 5V rail","pill"),("3V3","to 3V3 rail","pill"),
                           ("GND","to ground","pill"),
                           ("ANA","analog stick — ADC1 only","line"),
                           ("BTN","button, INPUT_PULLUP","line"),
                           ("I2S","I2S audio","line"),("SPI","SPI display","line")]:
        if kind=="pill":
            a(f'<rect x="{x}" y="{ly-8}" width="24" height="16" rx="8" fill="{NET[net]}"/>')
        else:
            a(f'<line x1="{x}" y1="{ly}" x2="{x+24}" y2="{ly}" stroke="{NET[net]}" stroke-width="3.2"/>')
        a(f'<text x="{x+32}" y="{ly+4}" font-size="11.5" fill="{ts}">{esc(label)}</text>')
        x += 48 + len(label)*6.5
    a(f'<text x="60" y="{ly+24}" font-size="11.5" fill="{ts}" opacity=".8">'
      f'Faded pins are unconnected. Pin ORDER varies between DevKit vendors '
      f'&#8212; go by the GPIO number printed on the board, not by position.</text>')

    ny = ly+44
    for i,(c,t,s) in enumerate([
        ("#d0453f","Sticks run on 3V3, never 5V",
                   "KY-023 output swings to its own supply; ESP32 ADC pins are 3.3 V max."),
        ("#e08a2e","Set SPI to 27 MHz while breadboarding",
                   "Jumper wires add capacitance. Put it back to 40 MHz once soldered."),
        ("#2f6fc0","470 uF across the amp's Vin and GND",
                   "Class-D current spikes brown out the ESP32 through rail resistance.")]):
        bw=(W-120-24)/3; bx=60+i*(bw+12)
        a(f'<rect x="{bx}" y="{ny}" width="{bw}" height="50" rx="7" fill="{box}" stroke="{brd}"/>')
        a(f'<rect x="{bx}" y="{ny}" width="4" height="50" rx="2" fill="{c}"/>')
        a(f'<text x="{bx+16}" y="{ny+20}" font-size="12" font-weight="700" fill="{tp}">{esc(t)}</text>')
        a(f'<text x="{bx+16}" y="{ny+38}" font-size="10.5" fill="{ts}">{esc(s)}</text>')
    a('</svg>')
    return "\n".join(o)

out=os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),"docs")
os.makedirs(out,exist_ok=True)
open(out+"/BREADBOARD.svg","w").write(build(True))

rows=[(m["t"],mp,net+" rail",net) for m,mp,net in POWER]
rows+=[(m["t"],mp,"GPIO "+ep,net) for m,mp,ep,s,net,n in WIRES]
open(os.path.join(out,"_wires.md"),"w").write("\n".join(f"| {a} | `{b}` | `{c}` |" for a,b,c,d in rows))
print("signal",len(WIRES),"power",len(POWER))
