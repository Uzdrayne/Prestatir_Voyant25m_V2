#pragma once

#include <Arduino.h>
#include <atomic>
#include <esp_now.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include "../Group/GroupController.h"

namespace prestatir {

class Discovery : public GroupTransport {
public:
    bool begin(GroupController& controller);
    void update();
    void discardPending() {
        if (uxQueueMessagesWaiting(incoming_)) xQueueReset(incoming_);
    }
    bool send(const MacAddress& target, const GroupMessage& message) override;
    uint32_t droppedEvents() const { return droppedEvents_.load(); }

private:
    struct Event {
        MacAddress mac;
        uint8_t data[groupPacketSize];
        uint8_t size;
        uint32_t receivedMs;
    };

    static void receive(const uint8_t* mac, const uint8_t* data, int length);

    static Discovery* instance_;
    GroupController* controller_ = nullptr;
    QueueHandle_t incoming_ = nullptr;
    std::atomic<uint32_t> droppedEvents_{0};
};

} // namespace prestatir
