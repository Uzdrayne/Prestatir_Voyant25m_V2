#include "Discovery.h"

#include <WiFi.h>
#include <esp_system.h>
#include <string.h>

namespace prestatir {
namespace {
const uint8_t legacyAnnouncement[] = {'P', 'V', '2', 'D', 1};

#ifdef PRESTATIR_TIMING_DIAGNOSTICS
void tracePacket(const char* direction, const MacAddress& peer, const GroupMessage& message,
                 uint32_t timestampMs, uint32_t handledMs, int sendError) {
    if (message.type == MessageType::Announcement) return;
    static uint32_t dropped = 0;
    char line[256];
    const int length = snprintf(line, sizeof(line),
        "TIMING,%lu,%s,%02X%02X%02X%02X%02X%02X,%u,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%u,%d,%lu,%lu,%lu,%lu\n",
        static_cast<unsigned long>(dropped), direction,
        peer.bytes[0], peer.bytes[1], peer.bytes[2], peer.bytes[3], peer.bytes[4], peer.bytes[5],
        static_cast<unsigned>(message.type), static_cast<unsigned long>(message.sequence),
        static_cast<unsigned long>(message.boot), static_cast<unsigned long>(message.targetBoot),
        static_cast<unsigned long>(message.group), static_cast<unsigned long>(message.sessionId),
        static_cast<unsigned long>(timestampMs), static_cast<unsigned long>(handledMs),
        static_cast<unsigned>(message.value), sendError,
        static_cast<unsigned long>(message.clockT1Ms), static_cast<unsigned long>(message.clockT2Ms),
        static_cast<unsigned long>(message.clockT3Ms), static_cast<unsigned long>(message.startAtMs));
    // Drop diagnostics rather than wait for a disconnected or slow serial reader.
    if (length <= 0 || static_cast<size_t>(length) >= sizeof(line)
        || !Serial || Serial.availableForWrite() < length) {
        ++dropped;
        return;
    }
    if (Serial.write(reinterpret_cast<const uint8_t*>(line), length) != static_cast<size_t>(length)) {
        ++dropped;
    }
}
#endif
}

Discovery* Discovery::instance_ = nullptr;

bool Discovery::begin(GroupController& controller) {
    incoming_ = xQueueCreate(32, sizeof(Event));
    if (!incoming_) {
        Serial.println("ERROR: radio queue allocation failed");
        return false;
    }
    esp_err_t error = esp_now_init();
    if (error != ESP_OK) {
        Serial.printf("ERROR: ESP-NOW init failed: %d\n", error);
        vQueueDelete(incoming_);
        incoming_ = nullptr;
        return false;
    }
    instance_ = this;
    error = esp_now_register_recv_cb(receive);
    if (error != ESP_OK) {
        Serial.printf("ERROR: ESP-NOW receive callback failed: %d\n", error);
        instance_ = nullptr;
        esp_now_deinit();
        vQueueDelete(incoming_);
        incoming_ = nullptr;
        return false;
    }
    MacAddress self;
    WiFi.macAddress(self.bytes);
    uint32_t boot;
    do {
        boot = esp_random();
    } while (boot == 0);
    controller_ = &controller;
    controller.begin(self, boot, *this);
    return true;
}

void Discovery::receive(const uint8_t* mac, const uint8_t* data, int length) {
    if (!instance_ || !mac || !data
        || (length != groupPacketSize && length != sizeof(legacyAnnouncement))) {
        return;
    }
    Event event{};
    memcpy(event.mac.bytes, mac, 6);
    memcpy(event.data, data, length);
    event.size = static_cast<uint8_t>(length);
    event.receivedMs = millis();
    if (xQueueSend(instance_->incoming_, &event, 0) != pdTRUE) {
        ++instance_->droppedEvents_;
    }
}

void Discovery::update() {
    Event event{};
    // Bound the work per loop even if announcements arrive continuously.
    for (size_t count = 0; count < 32 && xQueueReceive(incoming_, &event, 0) == pdTRUE; ++count) {
        const uint32_t currentMs = millis();
        if (currentMs - event.receivedMs > 1000) {
            Serial.println("ERROR: stale radio event discarded");
            continue;
        }
        GroupMessage message;
        if (decodeGroupMessage(event.data, event.size, message)) {
            controller_->receive(event.mac, message, currentMs, event.receivedMs);
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
            tracePacket("rx", event.mac, message, event.receivedMs, currentMs, 0);
#endif
        } else if (event.size == sizeof(legacyAnnouncement)
            && memcmp(event.data, legacyAnnouncement, event.size) == 0) {
            controller_->observeLegacy(event.mac, currentMs);
        }
    }
    controller_->update(millis());
}

bool Discovery::send(const MacAddress& target, const GroupMessage& message) {
    if (!esp_now_is_peer_exist(target.bytes)) {
        esp_now_peer_info_t peer{};
        memcpy(peer.peer_addr, target.bytes, 6);
        peer.channel = 1;
        peer.ifidx = WIFI_IF_STA;
        esp_err_t error = esp_now_add_peer(&peer);
        if (error == ESP_ERR_ESPNOW_FULL) {
            esp_now_peer_info_t candidate{};
            bool first = true;
            while (esp_now_fetch_peer(first, &candidate) == ESP_OK) {
                first = false;
                MacAddress mac;
                memcpy(mac.bytes, candidate.peer_addr, sizeof(mac.bytes));
                if (!controller_->canForgetPeer(mac)) continue;
                error = esp_now_del_peer(mac.bytes);
                if (error != ESP_OK) {
                    Serial.printf("ERROR: ESP-NOW remove inactive peer failed: %d\n", error);
                    return false;
                }
                error = esp_now_add_peer(&peer);
                break;
            }
        }
        if (error != ESP_OK) {
            Serial.printf("ERROR: ESP-NOW add peer failed: %d\n", error);
            return false;
        }
    }
    uint8_t data[groupPacketSize];
    encodeGroupMessage(message, data);
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
    const uint32_t sentMs = millis();
#endif
    const esp_err_t error = esp_now_send(target.bytes, data, sizeof(data));
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
    tracePacket("tx", target, message, sentMs, millis(), static_cast<int>(error));
#endif
    if (error != ESP_OK) {
        Serial.printf("ERROR: ESP-NOW send failed: %d\n", error);
        return false;
    }
    return true;
}

} // namespace prestatir
