#!/usr/bin/env bash
# =====================================================================
#  Offline build check
# =====================================================================
# Compiles the firmware against stub headers for BOTH esp32 core
# generations, without an ESP32 attached and without the Arduino
# toolchain. Catches the class of bug that only shows up on one core --
# the ESP-NOW callback signature change and the I2S driver split both
# slipped through a single-target check.
#
#   ./tools/check_build.sh
#
# Needs only g++. Stubs are written to a temp dir and thrown away.
set -e
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
B="$(mktemp -d)"
trap 'rm -rf "$B"' EXIT
mkdir -p "$B/base/driver"

cat > "$B/base/Arduino.h" <<'EOF'
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdarg>
#include <cstdlib>
#include <cmath>
#include <chrono>
#include <algorithm>
#ifndef PI
#define PI 3.1415926535897932384626433832795f
#endif
#define INPUT_PULLUP 2
#define LOW 0
#define HIGH 1
#define ADC_11db 3
#define F(x) (x)
using std::min; using std::max;
template<class T> T constrain(T v,T lo,T hi){return v<lo?lo:(v>hi?hi:v);}
inline uint32_t millis(){static auto t0=std::chrono::steady_clock::now();
 return (uint32_t)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-t0).count();}
inline void delay(uint32_t){}
inline void pinMode(int,int){}
inline int  digitalRead(int){return HIGH;}
inline void analogSetPinAttenuation(int,int){}
inline void analogReadResolution(int){}
inline int  analogRead(int){return 2048;}
inline uint32_t esp_random(){return (uint32_t)rand();}
inline long random(long m){return m?rand()%m:0;}
inline long random(long a,long b){return b>a?a+rand()%(b-a):a;}
inline void randomSeed(uint32_t s){srand(s);}
inline uint32_t getCpuFrequencyMhz(){return 240;}
struct EspC { uint32_t getFreeHeap(){return 250000;} };
static EspC ESP;
struct SerC { void begin(long){} void println(const char*){} void println(){}
  void print(const char*){} int available(){return 0;} int read(){return -1;}
  template<class...A> void printf(const char*,A...){} };
static SerC Serial;
typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(x) ((void)0)
#define portEXIT_CRITICAL(x) ((void)0)
#define portENTER_CRITICAL_ISR(x) ((void)0)
#define portEXIT_CRITICAL_ISR(x) ((void)0)
extern "C" int link(const char*, const char*);   // the POSIX one, on purpose
EOF

# The display library: the simulator already has a full software
# implementation, so reuse it rather than keeping a second stub.
cp "$ROOT/sim/shim/TFT_eSPI.h" "$B/base/TFT_eSPI.h"
cp "$ROOT/sim/shim/font6x8.h"  "$B/base/font6x8.h"

cat > "$B/base/WiFi.h" <<'EOF'
#pragma once
#include <Arduino.h>
#define WIFI_STA 1
#define WIFI_OFF 0
struct WiFiS { void mode(int){} void disconnect(bool=false,bool=false){}
  void macAddress(uint8_t* m){for(int i=0;i<6;i++)m[i]=i;} };
static WiFiS WiFi;
EOF
cat > "$B/base/esp_wifi.h" <<'EOF'
#pragma once
#define WIFI_PS_NONE 0
#define WIFI_SECOND_CHAN_NONE 0
#define WIFI_IF_STA 0
inline int esp_wifi_set_ps(int){return 0;}
inline int esp_wifi_set_channel(int,int){return 0;}
EOF
cat > "$B/base/driver/i2s.h" <<'EOF'
#pragma once
#include <Arduino.h>
#define ESP_OK 0
#define I2S_NUM_0 0
#define I2S_PIN_NO_CHANGE -1
typedef int i2s_mode_t; typedef int esp_err_t;
#define I2S_MODE_MASTER 1
#define I2S_MODE_TX 2
#define I2S_BITS_PER_SAMPLE_16BIT 16
#define I2S_CHANNEL_FMT_RIGHT_LEFT 0
#define I2S_COMM_FORMAT_STAND_I2S 1
struct i2s_config_t { i2s_mode_t mode; int sample_rate,bits_per_sample,channel_format,
  communication_format,intr_alloc_flags,dma_buf_count,dma_buf_len; bool use_apll,tx_desc_auto_clear; int fixed_mclk; };
struct i2s_pin_config_t { int bck_io_num, ws_io_num, data_out_num, data_in_num; };
inline esp_err_t i2s_driver_install(int,const i2s_config_t*,int,void*){return ESP_OK;}
inline void i2s_set_pin(int,const i2s_pin_config_t*){}
inline void i2s_zero_dma_buffer(int){}
inline void i2s_write(int,const void*,size_t n,size_t* w,int){*w=n;}
EOF

# ---- core 2.0.x : IDF 4, legacy I2S, old ESP-NOW callback -------------
cp -r "$B/base" "$B/idf4"
cat > "$B/idf4/esp_now.h" <<'EOF'
#pragma once
#include <Arduino.h>
#define ESP_OK 0
typedef int esp_now_send_status_t;
struct esp_now_peer_info_t { uint8_t peer_addr[6]; uint8_t channel; int ifidx; bool encrypt; };
inline int esp_now_init(){return ESP_OK;}
inline void esp_now_deinit(){}
inline int esp_now_add_peer(const esp_now_peer_info_t*){return ESP_OK;}
inline bool esp_now_is_peer_exist(const uint8_t*){return false;}
inline int esp_now_send(const uint8_t*,const uint8_t*,size_t){return ESP_OK;}
inline int esp_now_register_recv_cb(void(*)(const uint8_t*,const uint8_t*,int)){return ESP_OK;}
EOF
echo '#define ESP_IDF_VERSION_MAJOR 4' >> "$B/idf4/Arduino.h"

# ---- core 3.3.x : IDF 5, i2s_std, recv_info + wifi_tx_info -----------
cp -r "$B/base" "$B/idf5"
rm "$B/idf5/driver/i2s.h"
cp "$ROOT/sim/shim/driver/i2s_std.h" "$B/idf5/driver/i2s_std.h"
cat > "$B/idf5/esp_now.h" <<'EOF'
#pragma once
#include <Arduino.h>
#define ESP_OK 0
typedef int esp_now_send_status_t;
struct esp_now_peer_info_t { uint8_t peer_addr[6]; uint8_t channel; int ifidx; bool encrypt; };
struct esp_now_recv_info_t { uint8_t *src_addr,*des_addr; void* rx_ctrl; };
struct wifi_tx_info_t { int dummy; };
typedef void (*esp_now_recv_cb_t)(const esp_now_recv_info_t*,const uint8_t*,int);
typedef void (*esp_now_send_cb_t)(const wifi_tx_info_t*,esp_now_send_status_t);
inline int esp_now_init(){return ESP_OK;}
inline void esp_now_deinit(){}
inline int esp_now_add_peer(const esp_now_peer_info_t*){return ESP_OK;}
inline bool esp_now_is_peer_exist(const uint8_t*){return false;}
inline int esp_now_send(const uint8_t*,const uint8_t*,size_t){return ESP_OK;}
inline int esp_now_register_recv_cb(esp_now_recv_cb_t){return ESP_OK;}
EOF
echo '#define ESP_IDF_VERSION_MAJOR 5' >> "$B/idf5/Arduino.h"

PINS="-DUSER_SETUP_LOADED=1 -DILI9341_DRIVER=1 -DTFT_MISO=19 -DTFT_MOSI=23 \
      -DTFT_SCLK=18 -DTFT_CS=15 -DTFT_DC=2 -DTFT_RST=4 -DTOUCH_CS=5 \
      -DSPI_FREQUENCY=27000000 -DSPI_TOUCH_FREQUENCY=2500000"
WARN="-Wall -Wextra -Wno-unused-parameter -Wno-unused-variable"
fail=0

check () {   # name, stubdir, std, source
  if out=$(g++ -std="$3" $WARN $PINS -I "$2" -I "$ROOT/src" -x c++ -fsyntax-only "$4" 2>&1); then
    echo "  PASS  $1"
  else
    echo "  FAIL  $1"
    echo "$out" | grep -v '^In file\|^ \+\||' | head -8
    fail=1
  fi
}

echo "PlatformIO source (src/main.cpp)"
check "esp32 core 2.0.x  IDF4  legacy i2s" "$B/idf4" gnu++11 "$ROOT/src/main.cpp"
check "esp32 core 3.3.x  IDF5  i2s_std"    "$B/idf5" gnu++17 "$ROOT/src/main.cpp"

SKETCH="$ROOT/../ESP32_Arcade/ESP32_Arcade.ino"
if [ -f "$SKETCH" ]; then
  echo "Arduino sketch (ESP32_Arcade.ino)"
  check "esp32 core 2.0.x  IDF4" "$B/idf4" gnu++11 "$SKETCH"
  check "esp32 core 3.3.x  IDF5" "$B/idf5" gnu++17 "$SKETCH"
fi

echo
[ $fail -eq 0 ] && echo "all builds clean" || echo "BUILD CHECK FAILED"
exit $fail
