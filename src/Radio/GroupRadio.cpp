#include "GroupRadio.h"

namespace prestatir {

#ifdef PRESTATIR_TIMING_DIAGNOSTICS
namespace {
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
}
#endif

bool GroupRadio::begin(GroupController& controller) {
    if (!network::Discovery::begin(network::Product::Light,
            network::GroupControl | network::ClockSync | network::Maintenance, groupPacketSize)) return false;
    controller_ = &controller;
    controller.begin(local().mac, local().boot, *this);
    return true;
}

bool GroupRadio::acceptsProduct(size_t size) const {
    return size == groupPacketSize;
}

void GroupRadio::receiveProduct(const Event& event, uint32_t nowMs) {
    GroupMessage message;
    if (decodeGroupMessage(event.data, event.size, message)) {
        controller_->receive(event.mac, message, nowMs, event.receivedMs);
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
        tracePacket("rx", event.mac, message, event.receivedMs, nowMs, 0);
#endif
    } else {
        noteInvalid();
    }
}

void GroupRadio::update() {
    network::Discovery::update();
    controller_->update(millis());
}

bool GroupRadio::send(const MacAddress& target, const GroupMessage& message) {
    uint8_t data[groupPacketSize];
    encodeGroupMessage(message, data);
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
    uint32_t sentMs = millis();
    const esp_err_t error = transmit(target, data, sizeof(data), &sentMs);
    tracePacket("tx", target, message, sentMs, millis(), static_cast<int>(error));
#else
    const esp_err_t error = transmit(target, data, sizeof(data));
#endif
    if (error != ESP_OK) {
        Serial.printf("ERROR: ESP-NOW send failed: %d\n", error);
        return false;
    }
    return true;
}

} // namespace prestatir
