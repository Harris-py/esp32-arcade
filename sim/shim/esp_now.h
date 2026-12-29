#pragma once
// The simulator never pairs, so the radio is a no-op. Link.h still
// compiles unchanged, and the console simply stays in LOCAL 2P mode.
#include <Arduino.h>
#define ESP_OK 0
typedef int esp_now_send_status_t;
struct esp_now_peer_info_t { uint8_t peer_addr[6]; uint8_t channel; int ifidx; bool encrypt; };
struct esp_now_recv_info_t { uint8_t *src_addr, *des_addr; void* rx_ctrl; };
typedef void (*esp_now_recv_cb_t)(const esp_now_recv_info_t*, const uint8_t*, int);
inline int  esp_now_init() { return ESP_OK; }
inline void esp_now_deinit() {}
inline int  esp_now_add_peer(const esp_now_peer_info_t*) { return ESP_OK; }
inline bool esp_now_is_peer_exist(const uint8_t*) { return false; }
inline int  esp_now_send(const uint8_t*, const uint8_t*, size_t) { return ESP_OK; }
inline int  esp_now_register_recv_cb(esp_now_recv_cb_t) { return ESP_OK; }
