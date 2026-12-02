#include <Arduino.h>
#include <WiFi.h>
#include <esp_wifi.h>

#if PROBE_ESPNOW
#include <esp_now.h>
#include <atomic>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#endif

#include <string.h>

namespace {
constexpr uint32_t magic = 0x50524231;
constexpr uint32_t pingIntervalMs = 250;
constexpr uint32_t pingTimeoutMs = 1000;
constexpr uint32_t reportIntervalMs = 10000;
constexpr uint8_t maxPeers = 8;
constexpr uint16_t port = 31991;
constexpr uint8_t redLedPin = 5;
constexpr uint8_t greenLedPin = 6;
enum : uint8_t { hello = 1, ping = 2, pong = 3 };

struct Packet {
    uint32_t signature;
    uint32_t sequence;
    uint32_t sender;
    uint8_t type;
    uint8_t group;
    uint16_t reserved;
};
static_assert(sizeof(Packet) == 16, "Unexpected probe packet size");

struct Peer {
    bool active = false;
    bool ready = false;
    uint32_t id = 0;
    uint32_t sent = 0;
    uint32_t received = 0;
    uint32_t timedOut = 0;
    uint32_t late = 0;
    uint32_t sendErrors = 0;
    uint32_t lastRtt = 0;
    uint32_t maxRtt = 0;
    uint32_t lastSentAt = 0;
    uint32_t pendingAt = 0;
    uint32_t pendingSequence = 0;
    bool pending = false;
#if PROBE_ESPNOW
    uint8_t mac[6]{};
#else
    WiFiClient client;
    uint8_t buffer[sizeof(Packet)]{};
    size_t buffered = 0;
#endif
};

Peer peers[maxPeers];
uint32_t deviceId = 0;
uint32_t sequence = 0;
uint32_t lastReport = 0;
uint32_t lastHello = 0;
uint32_t foreignGroups = 0;
bool running = false;

Packet makePacket(uint8_t type, uint32_t number) {
    return {magic, number, deviceId, type, PROBE_GROUP, 0};
}

#if PROBE_ESPNOW
struct Event {
    uint8_t mac[6];
    Packet packet;
};

QueueHandle_t incoming = nullptr;
std::atomic<uint32_t> queueDrops{0};
std::atomic<uint32_t> packetsReceived{0};
std::atomic<uint32_t> invalidLength{0};
std::atomic<uint32_t> sendCallbacksOk{0};
std::atomic<uint32_t> sendCallbacksFailed{0};
const uint8_t broadcastMac[6] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff};

void onSent(const uint8_t*, esp_now_send_status_t status) {
    if (status == ESP_NOW_SEND_SUCCESS) {
        ++sendCallbacksOk;
    } else {
        ++sendCallbacksFailed;
    }
}

void onReceive(const uint8_t* mac, const uint8_t* data, int length) {
    ++packetsReceived;
    if (!mac || !data || length != sizeof(Packet)) {
        ++invalidLength;
        return;
    }
    Event event;
    memcpy(event.mac, mac, sizeof(event.mac));
    memcpy(&event.packet, data, sizeof(event.packet));
    if (xQueueSend(incoming, &event, 0) != pdTRUE) {
        ++queueDrops;
    }
}

bool addPeer(const uint8_t* mac) {
    if (esp_now_is_peer_exist(mac)) {
        return true;
    }
    esp_now_peer_info_t info{};
    memcpy(info.peer_addr, mac, sizeof(info.peer_addr));
    info.channel = 1;
    info.ifidx = WIFI_IF_STA;
    const esp_err_t error = esp_now_add_peer(&info);
    if (error != ESP_OK) {
        Serial.printf("ERROR add peer: %d\n", error);
        return false;
    }
    return true;
}

bool sendPacket(const uint8_t* mac, const Packet& packet) {
    if (!addPeer(mac)) {
        return false;
    }
    const esp_err_t error = esp_now_send(mac, reinterpret_cast<const uint8_t*>(&packet), sizeof(packet));
    if (error != ESP_OK) {
        Serial.printf("ERROR ESP-NOW send: %d\n", error);
        return false;
    }
    return true;
}

Peer* findOrAddPeer(const uint8_t* mac, uint32_t id) {
    for (auto& peer : peers) {
        if (peer.active && memcmp(peer.mac, mac, sizeof(peer.mac)) == 0) {
            if (peer.id != id) {
                Serial.println("ERROR peer identity changed");
                return nullptr;
            }
            return &peer;
        }
    }
    for (auto& peer : peers) {
        if (!peer.active) {
            if (!addPeer(mac)) {
                return nullptr;
            }
            peer.active = true;
            peer.ready = true;
            peer.id = id;
            memcpy(peer.mac, mac, sizeof(peer.mac));
            Serial.printf("Peer %08lX discovered\n", static_cast<unsigned long>(id));
            return &peer;
        }
    }
    Serial.println("ERROR peer limit reached");
    return nullptr;
}
#else
WiFiServer server(port, maxPeers);
WiFiClient upstream;
uint8_t upstreamBuffer[sizeof(Packet)]{};
size_t upstreamBuffered = 0;
uint32_t lastConnect = 0;

bool sendPacket(WiFiClient& client, const Packet& packet) {
    const size_t sent = client.write(reinterpret_cast<const uint8_t*>(&packet), sizeof(packet));
    if (sent != sizeof(packet)) {
        Serial.printf("ERROR TCP write: %u/%u bytes\n",
                      static_cast<unsigned>(sent), static_cast<unsigned>(sizeof(packet)));
        client.stop();
        return false;
    }
    return true;
}

bool readPacket(WiFiClient& client, uint8_t* buffer, size_t& buffered, Packet& packet) {
    while (client.available() && buffered < sizeof(Packet)) {
        const int byte = client.read();
        if (byte < 0) {
            Serial.println("ERROR TCP read");
            client.stop();
            return false;
        }
        buffer[buffered++] = static_cast<uint8_t>(byte);
    }
    if (buffered != sizeof(Packet)) {
        return false;
    }
    memcpy(&packet, buffer, sizeof(packet));
    buffered = 0;
    return true;
}
#endif

void handlePong(Peer& peer, const Packet& packet, uint32_t now) {
    if (peer.pending && now - peer.pendingAt >= pingTimeoutMs) {
        peer.pending = false;
        ++peer.timedOut;
    }
    if (!peer.pending || packet.sequence != peer.pendingSequence) {
        ++peer.late;
        return;
    }
    const uint32_t rtt = now - peer.pendingAt;
    peer.pending = false;
    ++peer.received;
    peer.lastRtt = rtt;
    if (rtt > peer.maxRtt) {
        peer.maxRtt = rtt;
    }
}

void reportPeer(const Peer& peer) {
    Serial.printf("Peer %08lX sent=%lu ack=%lu timeout=%lu late=%lu send_errors=%lu rtt_last=%lums rtt_max=%lums pending=%u\n",
                  static_cast<unsigned long>(peer.id),
                  static_cast<unsigned long>(peer.sent),
                  static_cast<unsigned long>(peer.received),
                  static_cast<unsigned long>(peer.timedOut),
                  static_cast<unsigned long>(peer.late),
                  static_cast<unsigned long>(peer.sendErrors),
                  static_cast<unsigned long>(peer.lastRtt),
                  static_cast<unsigned long>(peer.maxRtt),
                  peer.pending ? 1u : 0u);
}

bool valid(const Packet& packet) {
    return packet.signature == magic && packet.group == PROBE_GROUP && packet.reserved == 0;
}

void report(uint32_t now) {
    if (now - lastReport < reportIntervalMs) {
        return;
    }
    lastReport = now;
    Serial.printf("LED GPIO readback: red GPIO5=%d green GPIO6=%d\n",
                  digitalRead(redLedPin), digitalRead(greenLedPin));
    Serial.printf("Other-group packets ignored: %lu\n", static_cast<unsigned long>(foreignGroups));
    Serial.printf("Wi-Fi station status=%d\n", WiFi.status());
#if PROBE_MASTER
    Serial.printf("AP clients: %u\n", WiFi.softAPgetStationNum());
#endif
    int8_t power = 0;
    const esp_err_t powerError = esp_wifi_get_max_tx_power(&power);
    if (powerError == ESP_OK) {
        Serial.printf("Wi-Fi TX power: %d quarter-dBm\n", power);
    } else {
        Serial.printf("ERROR reading Wi-Fi TX power: %d\n", powerError);
    }
#if PROBE_ESPNOW
    uint8_t channel = 0;
    wifi_second_chan_t secondaryChannel;
    const esp_err_t channelError = esp_wifi_get_channel(&channel, &secondaryChannel);
    if (channelError == ESP_OK) {
        Serial.printf("Wi-Fi channel=%u\n", channel);
    } else {
        Serial.printf("ERROR reading Wi-Fi channel: %d\n", channelError);
    }
    Serial.printf("Queue drops: %lu\n", static_cast<unsigned long>(queueDrops.load()));
    Serial.printf("ESP-NOW callbacks: received=%lu invalid=%lu sent_ok=%lu sent_failed=%lu\n",
                  static_cast<unsigned long>(packetsReceived.load()),
                  static_cast<unsigned long>(invalidLength.load()),
                  static_cast<unsigned long>(sendCallbacksOk.load()),
                  static_cast<unsigned long>(sendCallbacksFailed.load()));
#endif
#if PROBE_MASTER
    bool found = false;
    for (const auto& peer : peers) {
        if (!peer.active || !peer.ready) {
            continue;
        }
        found = true;
        reportPeer(peer);
    }
    if (!found) {
        Serial.println("No peer discovered");
    }
#else
    Serial.println("Node running");
#endif
}

#if PROBE_ESPNOW
void processEvents(uint32_t now) {
    Event event;
    while (xQueueReceive(incoming, &event, 0) == pdTRUE) {
        const Packet& packet = event.packet;
        if (!valid(packet)) {
            if (packet.signature == magic && packet.group != PROBE_GROUP) {
                ++foreignGroups;
            }
            continue;
        }
#if PROBE_MASTER
        if (packet.type == hello) {
            findOrAddPeer(event.mac, packet.sender);
        } else if (packet.type == pong) {
            for (auto& peer : peers) {
                if (peer.active && peer.id == packet.sender
                    && memcmp(peer.mac, event.mac, sizeof(peer.mac)) == 0) {
                    handlePong(peer, packet, now);
                    break;
                }
            }
        }
#else
        if (packet.type == ping && !sendPacket(event.mac, makePacket(pong, packet.sequence))) {
            Serial.println("ERROR pong not queued");
        }
#endif
    }
}
#else
void processTcp(uint32_t now) {
#if PROBE_MASTER
    WiFiClient newClient = server.available();
    if (newClient) {
        bool accepted = false;
        for (auto& peer : peers) {
            if (!peer.active) {
                peer = Peer{};
                peer.active = true;
                peer.client = newClient;
                peer.client.setNoDelay(true);
                accepted = true;
                break;
            }
        }
        if (!accepted) {
            Serial.println("ERROR TCP peer limit reached");
            newClient.stop();
        }
    }
    for (auto& peer : peers) {
        if (!peer.active) {
            continue;
        }
        if (!peer.client.connected()) {
            if (peer.pending) {
                peer.pending = false;
                ++peer.timedOut;
            }
            Serial.println("TCP peer disconnected; final connection counters:");
            if (peer.ready) {
                reportPeer(peer);
            }
            peer.client.stop();
            peer.active = false;
            continue;
        }
        Packet packet;
        while (readPacket(peer.client, peer.buffer, peer.buffered, packet)) {
            if (!valid(packet)) {
                Serial.println("ERROR invalid TCP packet");
                peer.client.stop();
                break;
            }
            if (packet.type == hello && !peer.ready) {
                peer.id = packet.sender;
                peer.ready = true;
                Serial.printf("Peer %08lX connected\n", static_cast<unsigned long>(peer.id));
            } else if (packet.type == pong && peer.ready && packet.sender == peer.id) {
                handlePong(peer, packet, now);
            }
        }
    }
#else
    if (WiFi.status() == WL_CONNECTED && !upstream.connected() && now - lastConnect >= 3000) {
        lastConnect = now;
        upstream.stop();
        upstreamBuffered = 0;
        if (upstream.connect(IPAddress(192, 168, 4, 1), port, 500)) {
            upstream.setNoDelay(true);
            if (sendPacket(upstream, makePacket(hello, 0))) {
                Serial.println("Connected to master");
            }
        } else {
            Serial.println("TCP master unavailable; retrying");
        }
    }
    Packet packet;
    while (upstream.connected() && readPacket(upstream, upstreamBuffer, upstreamBuffered, packet)) {
        if (!valid(packet)) {
            Serial.println("ERROR invalid TCP packet");
            upstream.stop();
            break;
        }
        if (packet.type == ping && !sendPacket(upstream, makePacket(pong, packet.sequence))) {
            Serial.println("ERROR pong not sent");
        }
    }
#endif
}
#endif

#if PROBE_MASTER
void sendPings(uint32_t now) {
    for (auto& peer : peers) {
        if (!peer.active || !peer.ready) {
            continue;
        }
        if (peer.pending && now - peer.pendingAt >= pingTimeoutMs) {
            peer.pending = false;
            ++peer.timedOut;
        }
        if (peer.pending || now - peer.lastSentAt < pingIntervalMs) {
            continue;
        }
        peer.lastSentAt = now;
        const uint32_t number = ++sequence;
        const Packet packet = makePacket(ping, number);
#if PROBE_ESPNOW
        const bool sent = sendPacket(peer.mac, packet);
#else
        const bool sent = sendPacket(peer.client, packet);
#endif
        if (!sent) {
            ++peer.sendErrors;
            continue;
        }
        ++peer.sent;
        peer.pending = true;
        peer.pendingAt = now;
        peer.pendingSequence = number;
    }
}
#endif

bool startRadio() {
    const char group = PROBE_GROUP == 1 ? 'A' : 'B';
    const uint64_t mac = ESP.getEfuseMac();
    deviceId = 2166136261u;
    for (uint8_t i = 0; i < 6; ++i) {
        deviceId = (deviceId ^ static_cast<uint8_t>(mac >> (8 * i))) * 16777619u;
    }
    char name[32];
#if !PROBE_ESPNOW && PROBE_MASTER
    snprintf(name, sizeof(name), "Probe-TCP-%c", group);
#else
    snprintf(name, sizeof(name), "Probe-%c-%08lX", group, static_cast<unsigned long>(deviceId));
#endif
    WiFi.persistent(false);
#if PROBE_ESPNOW || !PROBE_MASTER
    const wifi_mode_t wifiMode = WIFI_AP_STA;
#else
    const wifi_mode_t wifiMode = WIFI_AP;
#endif
    if (!WiFi.mode(wifiMode)) {
        Serial.println("ERROR enabling Wi-Fi");
        return false;
    }
    if (WiFi.getSleep() != WIFI_PS_NONE && !WiFi.setSleep(false)) {
        Serial.println("ERROR disabling Wi-Fi power saving");
        return false;
    }
#if !PROBE_ESPNOW && !PROBE_MASTER
    const IPAddress local(10, 77, static_cast<uint8_t>((deviceId % 253) + 1), 1);
    if (!WiFi.softAPConfig(local, local, IPAddress(255, 255, 255, 0))) {
        Serial.println("ERROR configuring node access point");
        return false;
    }
#endif
    if (!WiFi.softAP(name, nullptr, 1, 0, maxPeers + 1)) {
        Serial.println("ERROR starting access point");
        return false;
    }
    Serial.printf("Open test AP: %s\n", name);
#if PROBE_ESPNOW
    incoming = xQueueCreate(32, sizeof(Event));
    if (!incoming) {
        Serial.println("ERROR creating receive queue");
        return false;
    }
    const esp_err_t initError = esp_now_init();
    if (initError != ESP_OK) {
        Serial.printf("ERROR ESP-NOW init: %d\n", initError);
        return false;
    }
    const esp_err_t callbackError = esp_now_register_recv_cb(onReceive);
    if (callbackError != ESP_OK) {
        Serial.printf("ERROR ESP-NOW callback: %d\n", callbackError);
        return false;
    }
    const esp_err_t sendCallbackError = esp_now_register_send_cb(onSent);
    if (sendCallbackError != ESP_OK) {
        Serial.printf("ERROR ESP-NOW send callback: %d\n", sendCallbackError);
        return false;
    }
    if (!addPeer(broadcastMac)) {
        return false;
    }
#elif PROBE_MASTER
    server.begin();
    if (!server) {
        Serial.println("ERROR starting TCP server");
        return false;
    }
#else
    char masterSsid[32];
    snprintf(masterSsid, sizeof(masterSsid), "Probe-TCP-%c", group);
    if (!WiFi.setAutoReconnect(true)) {
        Serial.println("ERROR enabling Wi-Fi reconnect");
        return false;
    }
    if (WiFi.begin(masterSsid) == WL_CONNECT_FAILED) {
        Serial.println("ERROR starting Wi-Fi connection");
        return false;
    }
#endif
    return true;
}
}

void setup() {
    pinMode(redLedPin, OUTPUT);
    digitalWrite(redLedPin, LOW);
    pinMode(greenLedPin, OUTPUT);
    digitalWrite(greenLedPin, LOW);
    Serial.begin(115200);
    delay(1000);
    Serial.printf("\nTRANSPORT PROBE ONLY: %s %s group %c. NOT FOR SHOOTING.\n",
                  PROBE_ESPNOW ? "ESP-NOW" : "TCP",
                  PROBE_MASTER ? "master" : "node",
                  PROBE_GROUP == 1 ? 'A' : 'B');
    running = startRadio();
    if (!running) {
        Serial.println("ERROR probe not started");
    }
}

void loop() {
    if (!running) {
        delay(1000);
        return;
    }
    const uint32_t now = millis();
#if PROBE_ESPNOW
    processEvents(now);
#if !PROBE_MASTER
    if (now - lastHello >= 1000) {
        lastHello = now;
        if (!sendPacket(broadcastMac, makePacket(hello, 0))) {
            Serial.println("ERROR hello not queued");
        }
    }
#endif
#else
    processTcp(now);
#endif
#if PROBE_MASTER
    sendPings(now);
#endif
    report(now);
    delay(1);
}
