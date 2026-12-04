#pragma once

#include <stddef.h>
#include <stdint.h>

namespace prestatir {

enum class BatteryState : uint8_t { Disabled, Measuring, Normal, Low, Shutdown, Fault };

struct BatteryStatus {
    BatteryState state = BatteryState::Disabled;
    uint16_t millivolts = 0;
    uint8_t percent = 0;
    bool operator==(const BatteryStatus& other) const {
        return state == other.state && millivolts == other.millivolts && percent == other.percent;
    }
    bool operator!=(const BatteryStatus& other) const { return !(*this == other); }
};

inline bool batteryMeasured(const BatteryStatus& status) {
    return status.state == BatteryState::Normal || status.state == BatteryState::Low
        || status.state == BatteryState::Shutdown;
}

inline bool batteryReady(const BatteryStatus& status) {
    return status.state == BatteryState::Disabled || status.state == BatteryState::Normal;
}

inline bool validBatteryStatus(const BatteryStatus& status) {
    return static_cast<uint8_t>(status.state) <= static_cast<uint8_t>(BatteryState::Fault)
        && (batteryMeasured(status) ? status.millivolts <= 4400 && status.percent <= 100
                                   : status.millivolts == 0 && status.percent == 0);
}

inline const char* batteryStateName(BatteryState state) {
    switch (state) {
        case BatteryState::Disabled: return "disabled";
        case BatteryState::Measuring: return "measuring";
        case BatteryState::Normal: return "normal";
        case BatteryState::Low: return "low";
        case BatteryState::Shutdown: return "shutdown";
        case BatteryState::Fault: return "fault";
    }
    return "invalid";
}

class BatteryMonitor {
public:
    static constexpr uint32_t sampleIntervalMs = 200;
    static constexpr uint32_t lowConfirmationMs = 5000;
    static constexpr uint32_t warningDurationMs = 2300;
    static constexpr uint16_t shutdownMillivolts = 3500;

    void begin(bool enabled);
    void sample(uint32_t adcMillivolts, uint32_t nowMs);
    const BatteryStatus& status() const { return status_; }
    bool sleepDue(uint32_t nowMs) const;
    uint8_t warningRed(uint32_t nowMs) const;
    static uint8_t estimatePercent(uint16_t millivolts);

private:
    static constexpr size_t sampleCount = 25;
    BatteryStatus status_;
    uint16_t samples_[sampleCount]{};
    uint32_t sum_ = 0;
    uint32_t lowSinceMs_ = 0;
    uint32_t shutdownSinceMs_ = 0;
    size_t count_ = 0;
    size_t next_ = 0;
    bool lowPending_ = false;
};

} // namespace prestatir
