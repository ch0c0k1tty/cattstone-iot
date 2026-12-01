#include "bud_link.h"

#include <Arduino.h>
#include <BLEDevice.h>
#include <BLESecurity.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <Preferences.h>
#include <mbedtls/md.h>
#include <string.h>

#if !defined(CONFIG_NIMBLE_ENABLED)
#error "BudLink needs the NimBLE Bluetooth stack (for example the XIAO ESP32C5)."
#endif

namespace {

constexpr size_t kInboxSize = 4;
constexpr uint32_t kCounterReserve = 32;  // counters handed out before flash is written again
constexpr uint32_t kResendMs = 1000;
constexpr uint8_t kMaxResends = 5;
constexpr uint32_t kHelloDelayMs = 300;  // lets the hub finish setting up after it subscribes

struct Frame {
    uint8_t data[MITTY_MAX_FRAME];
    uint8_t len;
};

struct Pending {  // an APPLIED waiting for its ACK
    bool used;
    uint32_t counter;
    uint8_t resends;
    uint32_t lastSentMs;
    uint8_t data[MITTY_MAX_FRAME];
    size_t len;
};

class LinkCallbacks;

struct State {
    BudLinkConfig config;
    uint8_t key[16];
    bool started = false;

    BLEServer *server = nullptr;
    BLECharacteristic *frame = nullptr;
    BLEAdvertising *advertising = nullptr;

    // Written by the Bluetooth task, read by loop().
    portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
    Frame inbox[kInboxSize];
    volatile size_t inboxHead = 0, inboxCount = 0;
    volatile bool connected = false, subscribed = false, encrypted = false, disconnected = false;
    volatile uint16_t connHandle = 0, mtu = 23;

    // loop() only.
    bool helloSent = false;
    uint32_t subscribedAtMs = 0;
    uint32_t counter = 0, reserve = 0;
    mitty_replay_t hubReplay;
    Pending pending;
    Preferences prefs;

    BudCommandHandler commandHandler = nullptr;
    void *commandCtx = nullptr;
    BudDisconnectHandler disconnectHandler = nullptr;
    void *disconnectCtx = nullptr;
};

State g;

// Tag: HMAC-SHA256 with the bud's key, cut to 8 bytes.
bool hmacTag(void *, const uint8_t *data, size_t len, uint8_t tag[MITTY_TAG_SIZE]) {
    uint8_t full[32];
    const mbedtls_md_info_t *info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    if (!info || mbedtls_md_hmac(info, g.key, sizeof g.key, data, len, full) != 0) return false;
    memcpy(tag, full, MITTY_TAG_SIZE);
    return true;
}

void pushInbox(const uint8_t *data, size_t len) {
    if (len == 0 || len > MITTY_MAX_FRAME) return;
    portENTER_CRITICAL(&g.lock);
    if (g.inboxCount < kInboxSize) {
        Frame &f = g.inbox[(g.inboxHead + g.inboxCount) % kInboxSize];
        memcpy(f.data, data, len);
        f.len = (uint8_t)len;
        g.inboxCount = g.inboxCount + 1;
    }  // a full inbox drops the frame: the hub resends what it needs acknowledged
    portEXIT_CRITICAL(&g.lock);
}

bool popInbox(Frame *out) {
    bool got = false;
    portENTER_CRITICAL(&g.lock);
    if (g.inboxCount > 0) {
        *out = g.inbox[g.inboxHead];
        g.inboxHead = (g.inboxHead + 1) % kInboxSize;
        g.inboxCount = g.inboxCount - 1;
        got = true;
    }
    portEXIT_CRITICAL(&g.lock);
    return got;
}

void clearInbox() {
    portENTER_CRITICAL(&g.lock);
    g.inboxHead = 0;
    g.inboxCount = 0;
    portEXIT_CRITICAL(&g.lock);
}

class ServerCallbacks : public BLEServerCallbacks {
    void onConnect(BLEServer *, ble_gap_conn_desc *desc) override {
        g.connHandle = desc->conn_handle;
        g.encrypted = desc->sec_state.encrypted;
        g.connected = true;  // g.disconnected is cleared only by loop(), so a quick reconnect still gets cleaned up
        // Ask for encryption now so the hub does not have to wait for its first protected write.
        BLESecurity::startSecurity(desc->conn_handle);
    }
    void onDisconnect(BLEServer *, ble_gap_conn_desc *) override {
        g.connected = g.subscribed = g.encrypted = false;
        g.mtu = 23;
        clearInbox();  // frames from the lost link must not run after a reconnect
        g.disconnected = true;
    }
    void onMtuChanged(BLEServer *, ble_gap_conn_desc *, uint16_t mtu) override { g.mtu = mtu; }
};

class SecurityCallbacks : public BLESecurityCallbacks {
    void onAuthenticationComplete(ble_gap_conn_desc *desc) override { g.encrypted = desc->sec_state.encrypted; }
};

class FrameCallbacks : public BLECharacteristicCallbacks {
    void onWrite(BLECharacteristic *c, ble_gap_conn_desc *) override {
        String v = c->getValue();
        pushInbox(reinterpret_cast<const uint8_t *>(v.c_str()), v.length());
    }
    void onSubscribe(BLECharacteristic *, ble_gap_conn_desc *, uint16_t subValue) override {
        g.subscribed = (subValue & 1) != 0;  // bit 0 is notifications
        if (g.subscribed) g.subscribedAtMs = millis();
    }
};

uint32_t nextCounter() {
    if (g.counter >= g.reserve) {  // stay ahead of what is in flash so a restart never reuses one
        g.reserve += kCounterReserve;
        g.prefs.putUInt("reserve", g.reserve);
    }
    return g.counter++;
}

// Sends one frame as a notification. The caller has checked the link is up.
bool notifyFrame(const uint8_t *data, size_t len) {
    g.frame->setValue(data, len);
    g.frame->notify();
    return true;
}

bool linkUp() { return g.connected && g.subscribed && g.encrypted && g.mtu >= MITTY_BLE_MIN_MTU; }

mitty_message_t blank(uint8_t type, uint16_t component, uint8_t member) {
    mitty_message_t m;
    memset(&m, 0, sizeof m);
    m.version = MITTY_VERSION;
    m.type = type;
    m.counter = nextCounter();
    m.component = component;
    m.member = member;
    return m;
}

bool sendMessage(const mitty_message_t &m) {
    uint8_t buf[MITTY_MAX_FRAME];
    size_t len = 0;
    if (mitty_encode(&m, hmacTag, nullptr, buf, &len) != MITTY_OK) return false;
    return notifyFrame(buf, len);
}

void sendAck(uint32_t counter) {
    mitty_message_t m = blank(MITTY_ACK, 0, 0);
    m.length = 4;
    mitty_put_u32(m.payload, counter);
    sendMessage(m);
}

void sendRefuse(uint32_t counter, uint8_t reason) {
    mitty_message_t m = blank(MITTY_REFUSE, 0, 0);
    m.length = 5;
    mitty_put_u32(m.payload, counter);
    m.payload[4] = reason;
    sendMessage(m);
}

const BudComponent *findComponent(uint16_t component) {
    for (size_t i = 0; i < g.config.componentCount; i++)
        if (g.config.components[i].component == component) return &g.config.components[i];
    return nullptr;
}

void sendHello() {
    mitty_message_t m = blank(MITTY_HELLO, 0, 0);
    mitty_put_u16(m.payload, g.config.firmwareVersion);
    m.payload[2] = (uint8_t)g.config.componentCount;  // one socket per component in this demo
    m.length = 3;
    sendMessage(m);
    for (size_t i = 0; i < g.config.componentCount; i++) {
        const BudComponent &c = g.config.components[i];
        mitty_message_t d = blank(MITTY_DESCRIBE, c.component, 0);
        d.payload[0] = c.socket;
        mitty_put_u16(d.payload + 1, c.componentType);
        d.length = 3;
        sendMessage(d);
    }
    g.helloSent = true;
}

// COMMAND payload: bool value (u8), then optional u16 duration in seconds (demo extension).
void handleCommand(const mitty_message_t &m) {
    const bool wantAck = (m.flags & MITTY_FLAG_ACK_REQUIRED) != 0;
    const BudComponent *c = findComponent(m.component);
    uint8_t reason = 0;
    if (!c || m.component == 0) reason = MITTY_REFUSE_UNKNOWN_MEMBER;
    else if (m.value_type != MITTY_VALUE_BOOL || m.length < 1 || m.length == 2 || m.length > 3 || m.payload[0] > 1)
        reason = MITTY_REFUSE_BAD_VALUE;
    else if (!g.commandHandler) reason = MITTY_REFUSE_SILENT;
    else {
        const uint16_t seconds = m.length == 3 ? mitty_get_u16(m.payload + 1) : 0;
        reason = g.commandHandler(g.commandCtx, m.component, m.member, m.payload[0] == 1, seconds);
    }
    if (reason) sendRefuse(m.counter, reason);
    else if (wantAck) sendAck(m.counter);
}

void handleFrame(const Frame &f) {
    mitty_message_t m;
    const mitty_status_t status = mitty_decode(f.data, f.len, hmacTag, nullptr, &m);
    if (status == MITTY_ERR_TAG || status == MITTY_ERR_ARGS) return;  // no reply to unauthenticated frames
    // A frame that is the wrong size is dropped too: its counter cannot be trusted to refuse it.
    if (status == MITTY_ERR_SIZE) return;
    if (!(m.flags & MITTY_FLAG_FROM_HUB)) return;  // a reflected bud frame
    if (status == MITTY_ERR_VERSION) { sendRefuse(m.counter, MITTY_REFUSE_VERSION); return; }

    const mitty_replay_result_t seen = mitty_replay_check(&g.hubReplay, m.counter);
    if (seen == MITTY_REPLAY_OLD) { sendRefuse(m.counter, MITTY_REFUSE_REPLAY); return; }
    if (seen == MITTY_REPLAY_DUPLICATE) {
        if (m.flags & MITTY_FLAG_ACK_REQUIRED) sendAck(m.counter);  // acknowledged again, not acted on twice
        return;
    }

    switch (m.type) {
        case MITTY_COMMAND: handleCommand(m); break;
        case MITTY_SYNC:  // the demo bud has no rules or Settings to load
            if (m.flags & MITTY_FLAG_ACK_REQUIRED) sendAck(m.counter);
            break;
        case MITTY_ACK:
            if (m.length >= 4 && g.pending.used && mitty_get_u32(m.payload) == g.pending.counter) g.pending.used = false;
            break;
        case MITTY_REFUSE:
            if (m.length >= 4 && g.pending.used && mitty_get_u32(m.payload) == g.pending.counter) g.pending.used = false;
            break;
        default: sendRefuse(m.counter, MITTY_REFUSE_UNKNOWN_MEMBER); break;
    }
}

}  // namespace

bool BudLink::begin(const BudLinkConfig &config) {
    if (g.started || !config.name || !config.components) return false;
    g.config = config;
    memcpy(g.key, config.key, sizeof g.key);
    mitty_replay_init(&g.hubReplay);

    g.prefs.begin("mittybud", false);
    g.reserve = g.prefs.getUInt("reserve", 0);
    g.counter = g.reserve;  // resume past everything that might have been used before the restart

    BLEDevice::init(config.name);
    BLEDevice::setMTU(MITTY_BLE_MIN_MTU + 20);

    BLESecurity *security = new BLESecurity();
    security->setAuthenticationMode(true, false, true);  // bonding, secure connections, Just Works for now
    security->setCapability(ESP_IO_CAP_NONE);
    BLEDevice::setSecurityCallbacks(new SecurityCallbacks());

    g.server = BLEDevice::createServer();
    g.server->setCallbacks(new ServerCallbacks());
    g.server->advertiseOnDisconnect(true);

    BLEService *service = g.server->createService(MITTY_BLE_SERVICE_UUID);
    g.frame = service->createCharacteristic(
        MITTY_BLE_FRAME_UUID,
        BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_ENC | BLECharacteristic::PROPERTY_NOTIFY);
    g.frame->setCallbacks(new FrameCallbacks());
    service->start();

    g.advertising = BLEDevice::getAdvertising();
    g.advertising->addServiceUUID(MITTY_BLE_SERVICE_UUID);
    g.advertising->setScanResponse(true);
    BLEDevice::startAdvertising();

    g.started = true;
    return true;
}

void BudLink::onCommand(BudCommandHandler handler, void *ctx) {
    g.commandHandler = handler;
    g.commandCtx = ctx;
}

void BudLink::onDisconnect(BudDisconnectHandler handler, void *ctx) {
    g.disconnectHandler = handler;
    g.disconnectCtx = ctx;
}

bool BudLink::ready() const { return g.started && g.helloSent && linkUp(); }

void BudLink::loop() {
    if (!g.started) return;

    if (g.disconnected) {
        g.disconnected = false;
        g.helloSent = false;
        g.pending.used = false;
        mitty_replay_init(&g.hubReplay);  // the hub's counter state is rebuilt by the next SYNC
        if (g.disconnectHandler) g.disconnectHandler(g.disconnectCtx);
    }

    if (!linkUp()) return;

    if (!g.helloSent && millis() - g.subscribedAtMs >= kHelloDelayMs) sendHello();
    if (!g.helloSent) return;

    Frame f;
    while (popInbox(&f)) handleFrame(f);

    if (g.pending.used && millis() - g.pending.lastSentMs >= kResendMs) {
        if (g.pending.resends >= kMaxResends) {
            g.pending.used = false;  // the hub will notice the missing confirmation and record a fault
        } else {
            g.pending.data[2] |= MITTY_FLAG_RETRANSMIT;  // the tag no longer matches, so re-tag it
            const size_t body = g.pending.len - MITTY_TAG_SIZE;
            if (hmacTag(nullptr, g.pending.data, body, g.pending.data + body)) notifyFrame(g.pending.data, g.pending.len);
            g.pending.resends++;
            g.pending.lastSentMs = millis();
        }
    }
}

bool BudLink::sendReading(uint16_t component, uint8_t member, bool known, int32_t scaled, uint32_t ageMs) {
    if (!ready()) return false;
    mitty_message_t m = blank(MITTY_READING, component, member);
    mitty_put_u32(m.payload, ageMs);
    if (known) {
        m.value_type = MITTY_VALUE_SCALED;
        mitty_put_u32(m.payload + 4, (uint32_t)scaled);
        m.length = 8;
    } else {
        m.value_type = MITTY_VALUE_UNKNOWN;  // unknown is a value, never zero
        m.length = 4;
    }
    return sendMessage(m);
}

bool BudLink::sendApplied(uint16_t component, uint8_t member, bool on) {
    if (!ready()) return false;
    mitty_message_t m = blank(MITTY_APPLIED, component, member);
    m.flags = MITTY_FLAG_ACK_REQUIRED;
    m.value_type = MITTY_VALUE_BOOL;
    m.payload[0] = on ? 1 : 0;
    m.length = 1;

    // Only one APPLIED is tracked at a time. A newer state replaces an older unacknowledged one.
    size_t len = 0;
    if (mitty_encode(&m, hmacTag, nullptr, g.pending.data, &len) != MITTY_OK) return false;
    g.pending.len = len;
    g.pending.counter = m.counter;
    g.pending.resends = 0;
    g.pending.lastSentMs = millis();
    g.pending.used = true;
    return notifyFrame(g.pending.data, len);
}
