#include "Discovery.h"

#include <string.h>

namespace prestatir {
namespace {
constexpr uint32_t announcementIntervalMs = 1000;
constexpr uint32_t expiryMs = 10000;
constexpr uint8_t announcement[] = {'P', 'V', '2', 'D', 1};
const uint8_t broadcastMac[6] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
}

Discovery* Discovery::instance_ = nullptr;

bool Discovery::begin() {
    incoming_ = xQueueCreate(32, sizeof(Event));
    if (!incoming_) {
        Serial.println("ERROR: discovery queue allocation failed");
        return false;
    }
    esp_err_t error = esp_now_init();
    if (error != ESP_OK) {
        Serial.printf("ERROR: ESP-NOW init failed: %d\n", error);
        vQueueDelete(incoming_);
        incoming_ = nullptr;
        return false;
    }
    esp_now_peer_info_t peer{};
    memcpy(peer.peer_addr, broadcastMac, sizeof(peer.peer_addr));
    peer.channel = 1;
    peer.ifidx = WIFI_IF_STA;
    error = esp_now_add_peer(&peer);
    if (error != ESP_OK) {
        Serial.printf("ERROR: ESP-NOW broadcast peer failed: %d\n", error);
        esp_now_deinit();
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
    return true;
}

void Discovery::receive(const uint8_t* mac, const uint8_t* data, int length) {
    if (!instance_ || !mac || !data || length != sizeof(announcement)
        || memcmp(data, announcement, sizeof(announcement)) != 0) {
        return;
    }
    Event event{};
    memcpy(event.mac, mac, sizeof(event.mac));
    event.receivedMs = millis();
    if (xQueueSend(instance_->incoming_, &event, 0) != pdTRUE) {
        ++instance_->droppedEvents_;
    }
}

void Discovery::update(uint32_t nowMs) {
    if (nowMs - lastAnnouncementMs_ >= announcementIntervalMs) {
        lastAnnouncementMs_ = nowMs;
        const esp_err_t error = esp_now_send(broadcastMac, announcement, sizeof(announcement));
        if (error != ESP_OK) {
            Serial.printf("ERROR: ESP-NOW announcement failed: %d\n", error);
        }
    }
    for (auto& device : devices_) {
        if (device.active && nowMs - device.lastSeenMs >= expiryMs) {
            device.active = false;
        }
    }
    Event event{};
    while (xQueueReceive(incoming_, &event, 0) == pdTRUE) {
        if (millis() - event.receivedMs >= expiryMs) {
            continue;
        }
        DiscoveredDevice* target = nullptr;
        for (auto& device : devices_) {
            if (device.active && memcmp(device.mac, event.mac, sizeof(device.mac)) == 0) {
                target = &device;
                break;
            }
        }
        if (!target) {
            for (auto& device : devices_) {
                if (!device.active) {
                    target = &device;
                    break;
                }
            }
        }
        if (!target) {
            Serial.println("ERROR: discovery device limit reached");
            continue;
        }
        memcpy(target->mac, event.mac, sizeof(target->mac));
        target->lastSeenMs = event.receivedMs;
        target->active = true;
    }
    const uint32_t currentMs = millis();
    for (auto& device : devices_) {
        if (device.active && currentMs - device.lastSeenMs >= expiryMs) {
            device.active = false;
        }
    }
}

} // namespace prestatir
