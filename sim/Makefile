# =====================================================================
#  Desktop build of the ESP32 arcade console
# =====================================================================
#  make            -> both binaries (needs SDL2 for the playable one)
#  make headless   -> screenshot renderer only, no dependencies at all
#  make run        -> build and play
#
#  macOS:  brew install sdl2
#  Linux:  sudo apt install libsdl2-dev
#
#  The firmware source is compiled UNMODIFIED. Everything platform
#  specific lives in shim/, which stands in for Arduino.h, TFT_eSPI and
#  the ESP-IDF headers.
# =====================================================================

SRC      := ../src/main.cpp
SHIM     := -I shim -I ../src
STD      := -std=gnu++17
WARN     := -Wall -Wextra -Wno-unused-parameter -Wno-unused-variable
OPT      := -O2

# Same display configuration the firmware ships with, so Gfx.h's pin
# guard is satisfied here exactly as it is on the device.
PINS := -DUSER_SETUP_LOADED=1 -DILI9341_DRIVER=1 \
        -DTFT_MISO=19 -DTFT_MOSI=23 -DTFT_SCLK=18 \
        -DTFT_CS=15 -DTFT_DC=2 -DTFT_RST=4 -DTOUCH_CS=5 \
        -DSPI_FREQUENCY=27000000 -DSPI_TOUCH_FREQUENCY=2500000

SDL_CFLAGS := $(shell sdl2-config --cflags 2>/dev/null)
SDL_LIBS   := $(shell sdl2-config --libs   2>/dev/null)

all: console headless

console: $(SRC) main_sdl.cpp shim/*.h
	@if [ -z "$(SDL_LIBS)" ]; then \
	  echo "SDL2 not found. On macOS run:  brew install sdl2"; \
	  echo "(or use 'make headless' which needs nothing)"; exit 1; fi
	$(CXX) $(STD) $(OPT) $(WARN) $(SHIM) $(PINS) $(SDL_CFLAGS) \
	    -x c++ $(SRC) main_sdl.cpp -o console $(SDL_LIBS) -lm
	@echo "built ./console   --  run it with 'make run'"

headless: $(SRC) main_headless.cpp shim/*.h
	$(CXX) $(STD) $(OPT) $(WARN) $(SHIM) $(PINS) \
	    -x c++ $(SRC) main_headless.cpp -o console_headless -lm
	@echo "built ./console_headless"

run: console
	./console

shots: headless
	./console_headless shots
	@echo "frames in shots/ (.ppm -- open with Preview, or convert with sips)"

clean:
	rm -f console console_headless
	rm -rf shots

.PHONY: all run shots clean headless
