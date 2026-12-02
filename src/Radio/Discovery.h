#pragma once

#include <Arduino.h>
#include <atomic>
#include <esp_now.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

namespace prestatir {

struct DiscoveredDevice {
    uint8_t mac[6]{};
    uint32_t lastSeenMs = 0;
    bool active = false;
};

class Discovery {
public:
    static constexpr size_t maxDevices = 16;

    bool begin();
    void update(uint32_t nowMs);
    const DiscoveredDevice* devices() const { return devices_; }
    uint32_t droppedEvents() const { return droppedEvents_.load(); }

private:
    struct Event {
        uint8_t mac[6];
        uint32_t receivedMs;
    };

    static void receive(const uint8_t* mac, const uint8_t* data, int length);

    static Discovery* instance_;
    QueueHandle_t incoming_ = nullptr;
    std::atomic<uint32_t> droppedEvents_{0};
    DiscoveredDevice devices_[maxDevices]{};
    uint32_t lastAnnouncementMs_ = 0;
};

} // namespace prestatir
