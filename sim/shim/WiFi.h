#pragma once
#include <Arduino.h>
#define WIFI_STA 1
#define WIFI_OFF 0
struct SimWiFi {
    void mode(int) {}
    void disconnect(bool = false, bool = false) {}
    void macAddress(uint8_t* m) { for (int i = 0; i < 6; i++) m[i] = 0xA0 + i; }
};
static SimWiFi WiFi;
