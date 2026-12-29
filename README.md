# ESP32 Arcade

A handheld console I built, with six two-player games and wireless play.

[![ESP32 Arcade front page](docs/screens/cover.webp)](https://harris-py.github.io/projects/esp32-arcade.html)

![The finished console in my hand, showing the game menu](docs/screens/console.webp)

*The real console.*

<p align="center"><img src="docs/screens/gameplay.gif" width="480" alt="Short clips of all six games"></p>

*Gameplay, recorded from the console's own code running on a computer.*

**Games:** Pong Deluxe, Tank Duel, Light Cycles, Sumo Arena, Block Breaker and Gem Rush.

## How it works

1. **Hardware.** An ESP32, a 2.4" screen, two joysticks and a small speaker amplifier.
2. **Drawing.** The screen is drawn in six strips, which saves memory for the radio.
3. **Wireless.** Two consoles pair directly over ESP-NOW, with no router. One runs the game and the other shows it.
4. **Simulator.** The same code runs in a desktop window, so games can be tested without the board.

**Built with** C++, PlatformIO, ESP-NOW and SDL2.

## Run it

On a Mac, no hardware needed:

```bash
brew install sdl2
git clone https://github.com/Harris-py/esp32-arcade.git
cd esp32-arcade/sim
make run
```

Player 1 uses WASD and Left Shift. Player 2 uses the arrow keys and Right Shift.

On the board, wire it with [docs/WIRING.md](docs/WIRING.md), then run this from the main folder:

```bash
pio run -t upload
```

## Limits

- Wireless play needs two real consoles. The simulator is local only.
- High scores are not saved.
- The touch screen is not used.

## More

[Full details and code design](docs/DETAILS.md) · [Wiring](docs/WIRING.md) · [Breadboard guide](docs/BREADBOARD.md) · [Pin map](docs/PINOUT_ESP32.svg) · [Simulator](sim/README.md)
