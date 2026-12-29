#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include "Config.h"
#include "Input.h"

// =====================================================================
//  Link  --  two consoles over ESP-NOW
// =====================================================================
// Topology: host simulates, client renders.
//
//   client --[PAD  @60Hz]--> host      (2 axes + button, 4 bytes)
//   host   --[STATE@30Hz]--> client    (the whole game struct)
//
// This is the boring, robust choice. No rollback, no prediction, no
// desync class of bug. ESP-NOW round trip is ~2-4 ms on a bench, so the
// client's input latency is roughly one frame -- unnoticeable for these
// games. If you later build something twitchier, that's when prediction
// starts to earn its complexity.
//
// Pairing is automatic: both units broadcast HELLO, and whichever has the
// numerically lower MAC becomes host. Deterministic, so both sides reach
// the same conclusion without negotiating.

enum LinkMode : uint8_t {
    LINK_OFF = 0,       // radio down, local play
    LINK_SEARCHING,     // radio up, looking for a peer
    LINK_HOST,          // paired, we simulate
    LINK_CLIENT         // paired, we render what we're told
};

enum PktType : uint8_t { PT_HELLO = 0, PT_PAD, PT_STATE, PT_START, PT_BYE };

#pragma pack(push, 1)
struct LinkPkt {
    uint8_t  magic;     // LINK_MAGIC, so stray traffic can't confuse us
    uint8_t  type;
    uint8_t  gameId;
    uint8_t  seq;
    uint8_t  cue;       // sound effect the host fired this frame
    uint8_t  rsv;
    uint16_t len;
    uint8_t  data[MAX_STATE_BYTES];
};
#pragma pack(pop)
static const uint8_t PKT_HDR = 8;
static_assert(sizeof(LinkPkt) <= 250, "ESP-NOW payload limit is 250 bytes");

class Link {
public:
    // ---- lifecycle ---------------------------------------------------
    bool begin() {
        if (started) return true;
        WiFi.mode(WIFI_STA);
        WiFi.disconnect(false, false);
        esp_wifi_set_ps(WIFI_PS_NONE);          // latency over battery life
        esp_wifi_set_channel(LINK_CHANNEL, WIFI_SECOND_CHAN_NONE);

        if (esp_now_init() != ESP_OK) return false;
        self = this;
        esp_now_register_recv_cb(onRecvStatic);
        // No send callback. It was empty, and its signature changed in
        // esp32 core 3.3 (const uint8_t* -> const wifi_tx_info_t*), so
        // registering one buys nothing and costs portability.

        // Broadcast peer, used only until we find a real one.
        esp_now_peer_info_t p = {};
        memset(p.peer_addr, 0xFF, 6);
        p.channel = LINK_CHANNEL;
        p.ifidx   = WIFI_IF_STA;
        p.encrypt = false;
        esp_now_add_peer(&p);

        WiFi.macAddress(myMac);
        started = true;
        mode = LINK_SEARCHING;
        return true;
    }

    void end() {
        if (!started) return;
        if (mode == LINK_HOST || mode == LINK_CLIENT) sendSimple(PT_BYE);
        esp_now_deinit();
        WiFi.mode(WIFI_OFF);
        started = false;
        mode = LINK_OFF;
        paired = false;
    }

    // ---- state -------------------------------------------------------
    LinkMode  state()    const { return mode; }
    bool      isPaired() const { return paired; }
    bool      isHost()   const { return mode == LINK_HOST; }
    bool      isClient() const { return mode == LINK_CLIENT; }
    uint16_t  pingMs()   const { return rtt; }
    const uint8_t* peerMac() const { return peer; }

    // Human-readable local identity, for the pairing screen.
    void myName(char* out, size_t n) const {
        snprintf(out, n, "%02X%02X", myMac[4], myMac[5]);
    }
    void peerName(char* out, size_t n) const {
        snprintf(out, n, "%02X%02X", peer[4], peer[5]);
    }

    // ---- pumped every frame -------------------------------------------
    void update() {
        if (!started) return;
        uint32_t now = millis();

        if (!paired) {
            if (now - lastHello > 200) { lastHello = now; broadcastHello(); }
            return;
        }

        // peer went quiet -> drop back to searching
        if (now - lastRxMs > LINK_TIMEOUT_MS) {
            paired = false;
            mode   = LINK_SEARCHING;
            lost   = true;
            return;
        }

        // heartbeat so an idle menu doesn't look like a dropout
        if (now - lastTxMs > 300) sendSimple(PT_HELLO);
    }

    // ---- host side ------------------------------------------------------
    // The remote player's stick, as if it were a locally attached pad.
    // Call ONCE per frame: it consumes the button-press latch, so calling
    // it twice would swallow a press.
    const Pad& remotePad() {
        netPad.aDown = padDownLatch;
        netPad.aUp   = padUpLatch;
        padDownLatch = false;      // separate statements: C++20 deprecates
        padUpLatch   = false;      // reading back a volatile assignment
        return netPad;
    }
    // A sound effect the host fired; returns 0 if none pending.
    uint8_t takeCue() { uint8_t c = rxCue; rxCue = 0; return c; }

    // cue is the sound effect the host triggered this frame -- one byte
    // that keeps the client's speaker in sync with the host's simulation.
    void sendState(const void* blob, uint16_t len, uint8_t gameId, uint8_t cue) {
        if (mode != LINK_HOST || len > MAX_STATE_BYTES) return;
        if (cue) pendingCue = cue;              // don't lose a cue between sends
        uint32_t now = millis();
        if (now - lastStateMs < (1000 / NET_STATE_HZ)) return;
        lastStateMs = now;

        LinkPkt p;
        p.magic = LINK_MAGIC; p.type = PT_STATE;
        p.gameId = gameId;    p.seq = ++txSeq;
        p.cue = pendingCue;   p.rsv = 0;
        p.len = len;
        pendingCue = 0;
        memcpy(p.data, blob, len);
        send(&p, PKT_HDR + len);
    }

    // Tell the peer which game to open and with what seed.
    // gameId 0xFF means "go back to the menu" -- and unlike game starts,
    // EITHER side may send that, so the client isn't held hostage in a
    // game by a host who wandered off.
    void sendStart(uint8_t gameId, uint32_t seed) {
        if (!paired) return;
        if (gameId != 0xFF && mode != LINK_HOST) return;
        LinkPkt p;
        p.magic = LINK_MAGIC; p.type = PT_START;
        p.gameId = gameId;    p.seq = ++txSeq;
        p.cue = 0;            p.rsv = 0;
        p.len = 4;
        memcpy(p.data, &seed, 4);
        // ESP-NOW is unreliable by design, and this is the one message we
        // cannot afford to drop, so say it three times.
        for (int i = 0; i < 3; i++) { send(&p, PKT_HDR + 4); delay(4); }
    }

    // ---- client side ----------------------------------------------------
    void sendPad(const Pad& pd) {
        if (mode != LINK_CLIENT) return;
        uint32_t now = millis();
        if (now - lastPadMs < (1000 / NET_PAD_HZ)) return;
        lastPadMs = now;

        LinkPkt p;
        p.magic = LINK_MAGIC; p.type = PT_PAD;
        p.gameId = 0;         p.seq = ++txSeq;
        p.cue = 0;            p.rsv = 0;
        p.len = 4;
        p.data[0] = (uint8_t)pd.x;
        p.data[1] = (uint8_t)pd.y;
        p.data[2] = pd.a ? 1 : 0;
        // aDown is an edge, and edges do not survive a lossy transport.
        // So we send a press COUNTER instead: the host fires one aDown
        // per increment it observes. A dropped packet costs nothing (the
        // next one still carries the new count) and a duplicated packet
        // cannot double-fire (the count didn't change).
        if (pd.aDown) padPress++;
        p.data[3] = padPress;
        send(&p, PKT_HDR + 4);
    }

    // True once, when a fresh STATE arrived. Copies it into dst.
    bool takeState(void* dst, uint16_t maxLen) {
        if (!stateFresh) return false;
        portENTER_CRITICAL(&mux);
        // plain ternary, not min(): stateLen is volatile, and Arduino's
        // min is a macro on some cores and std::min on others -- one of
        // those two will refuse to deduce a type here.
        uint16_t sl = stateLen;
        uint16_t n = (sl < maxLen) ? sl : maxLen;
        memcpy(dst, stateBuf, n);
        stateFresh = false;
        portEXIT_CRITICAL(&mux);
        return true;
    }

    // True once, when the host told us to start a game.
    bool takeStart(uint8_t& gameId, uint32_t& seed) {
        if (!startFresh) return false;
        portENTER_CRITICAL(&mux);
        gameId = startGame; seed = startSeed; startFresh = false;
        portEXIT_CRITICAL(&mux);
        return true;
    }

    // One-shot "we just lost the peer" flag, for showing a banner.
    bool takeLost() { bool l = lost; lost = false; return l; }

private:
    static Link* self;
    portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

    bool     started = false, paired = false, lost = false;
    LinkMode mode    = LINK_OFF;
    uint8_t  myMac[6] = {0}, peer[6] = {0};

    uint32_t lastHello = 0, lastRxMs = 0, lastTxMs = 0;
    uint32_t lastStateMs = 0, lastPadMs = 0;
    uint8_t  txSeq = 0;
    uint16_t rtt = 0;
    uint8_t  pendingCue = 0;     // host: cue waiting for the next state packet
    volatile uint8_t rxCue = 0;  // client: cue received, waiting to be played
    uint8_t  padPress = 0;       // client: monotonic press counter
    uint8_t  lastPadPress = 0;   // host:   last counter observed
    volatile bool padDownLatch = false, padUpLatch = false;

    volatile bool     stateFresh = false;
    volatile uint16_t stateLen   = 0;
    uint8_t  stateBuf[MAX_STATE_BYTES];

    volatile bool     startFresh = false;
    uint8_t  startGame = 0;
    uint32_t startSeed = 0;

    Pad netPad;

    // ---- tx ---------------------------------------------------------
    void send(const LinkPkt* p, size_t n) {
        lastTxMs = millis();
        esp_now_send(paired ? peer : bcast(), (const uint8_t*)p, n);
    }
    void sendSimple(uint8_t type) {
        LinkPkt p; p.magic = LINK_MAGIC; p.type = type;
        p.gameId = 0; p.seq = ++txSeq; p.cue = 0; p.rsv = 0; p.len = 0;
        send(&p, PKT_HDR);
    }
    void broadcastHello() {
        LinkPkt p; p.magic = LINK_MAGIC; p.type = PT_HELLO;
        p.gameId = 0; p.seq = ++txSeq; p.cue = 0; p.rsv = 0; p.len = 0;
        lastTxMs = millis();
        esp_now_send(bcast(), (const uint8_t*)&p, PKT_HDR);
    }
    static const uint8_t* bcast() {
        static const uint8_t b[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
        return b;
    }

    // ---- rx ---------------------------------------------------------
    void pair(const uint8_t* mac) {
        memcpy(peer, mac, 6);
        esp_now_peer_info_t p = {};
        memcpy(p.peer_addr, mac, 6);
        p.channel = LINK_CHANNEL;
        p.ifidx   = WIFI_IF_STA;
        p.encrypt = false;
        if (!esp_now_is_peer_exist(mac)) esp_now_add_peer(&p);

        // Lower MAC hosts. Both sides run this comparison and agree.
        mode   = (memcmp(myMac, peer, 6) < 0) ? LINK_HOST : LINK_CLIENT;
        paired = true;
        lastRxMs = millis();
    }

    void onRecv(const uint8_t* mac, const uint8_t* data, int len) {
        if (len < PKT_HDR) return;
        const LinkPkt* p = (const LinkPkt*)data;
        if (p->magic != LINK_MAGIC) return;

        if (!paired && p->type == PT_HELLO) { pair(mac); return; }
        if (!paired) return;
        if (memcmp(mac, peer, 6) != 0) return;      // ignore third parties

        lastRxMs = millis();

        switch (p->type) {
            case PT_PAD:
                if (p->len >= 4) {
                    bool held = (p->data[2] != 0);
                    if (p->data[3] != lastPadPress) {
                        lastPadPress = p->data[3];
                        padDownLatch = true;      // latched; cleared by remotePad()
                    }
                    if (netPad.a && !held) padUpLatch = true;
                    netPad.x = (int8_t)p->data[0];
                    netPad.y = (int8_t)p->data[1];
                    netPad.a = held;
                }
                break;

            case PT_STATE:
                if (p->len <= MAX_STATE_BYTES && (int)p->len + PKT_HDR <= len) {
                    portENTER_CRITICAL_ISR(&mux);
                    memcpy(stateBuf, p->data, p->len);
                    stateLen   = p->len;
                    stateFresh = true;
                    if (p->cue) rxCue = p->cue;
                    portEXIT_CRITICAL_ISR(&mux);
                }
                break;

            case PT_START:
                if (p->len >= 4) {
                    portENTER_CRITICAL_ISR(&mux);
                    startGame = p->gameId;
                    memcpy((void*)&startSeed, p->data, 4);
                    startFresh = true;
                    portEXIT_CRITICAL_ISR(&mux);
                }
                break;

            case PT_BYE:
                paired = false; mode = LINK_SEARCHING; lost = true;
                break;
        }
    }

    // ESP-NOW changed this callback signature in IDF 5 / arduino-esp32 3.x.
#if defined(ESP_IDF_VERSION_MAJOR) && ESP_IDF_VERSION_MAJOR >= 5
    static void onRecvStatic(const esp_now_recv_info_t* info,
                             const uint8_t* data, int len) {
        if (self) self->onRecv(info->src_addr, data, len);
    }
#else
    static void onRecvStatic(const uint8_t* mac, const uint8_t* data, int len) {
        if (self) self->onRecv(mac, data, len);
    }
#endif
};

// NOT `link`: unistd.h declares int link(const char*, const char*)
// and Arduino.h pulls that in through IPAddress.h -> lwip. A global
// named `link` collides with it at file scope.
extern Link netLink;
