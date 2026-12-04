#include "BatteryMonitor.h"

namespace prestatir {

void BatteryMonitor::begin(bool enabled) {
    *this = BatteryMonitor{};
    status_.state = enabled ? BatteryState::Measuring : BatteryState::Disabled;
}

uint8_t BatteryMonitor::estimatePercent(uint16_t millivolts) {
    // Indicative 1S LiPo curve, not a calibrated capacity or runtime measurement.
    const uint16_t voltage[] = {3300, 3500, 3600, 3700, 3750, 3800, 3850, 3900, 4000, 4100, 4200};
    const uint8_t charge[] = {0, 5, 10, 20, 35, 50, 60, 70, 80, 90, 100};
    if (millivolts <= voltage[0]) return 0;
    for (size_t i = 1; i < sizeof(voltage) / sizeof(voltage[0]); ++i) {
        if (millivolts <= voltage[i]) {
            const uint32_t span = voltage[i] - voltage[i - 1];
            return static_cast<uint8_t>(charge[i - 1]
                + ((millivolts - voltage[i - 1]) * (charge[i] - charge[i - 1]) + span / 2) / span);
        }
    }
    return 100;
}

void BatteryMonitor::sample(uint32_t adcMillivolts, uint32_t nowMs) {
    if (status_.state == BatteryState::Disabled || status_.state == BatteryState::Shutdown) return;
    if (adcMillivolts > 2200) {
        begin(true);
        status_.state = BatteryState::Fault;
        return;
    }
    if (count_ == sampleCount) sum_ -= samples_[next_];
    else ++count_;
    samples_[next_] = static_cast<uint16_t>(adcMillivolts * 2);
    sum_ += samples_[next_];
    next_ = (next_ + 1) % sampleCount;
    status_ = BatteryStatus{};
    status_.state = BatteryState::Measuring;
    if (count_ < sampleCount) return;
    status_.millivolts = static_cast<uint16_t>(sum_ / sampleCount);
    status_.percent = estimatePercent(status_.millivolts);
    status_.state = BatteryState::Normal;
    if (status_.millivolts < shutdownMillivolts) {
        status_.state = BatteryState::Low;
        if (!lowPending_) {
            lowPending_ = true;
            lowSinceMs_ = nowMs;
        } else if (nowMs - lowSinceMs_ >= lowConfirmationMs) {
            status_.state = BatteryState::Shutdown;
            shutdownSinceMs_ = nowMs;
        }
    } else {
        lowPending_ = false;
    }
}

bool BatteryMonitor::sleepDue(uint32_t nowMs) const {
    return status_.state == BatteryState::Shutdown
        && nowMs - shutdownSinceMs_ >= warningDurationMs;
}

uint8_t BatteryMonitor::warningRed(uint32_t nowMs) const {
    const uint32_t elapsed = nowMs - shutdownSinceMs_;
    return status_.state == BatteryState::Shutdown && elapsed < 1800
        && (elapsed / 300) % 2 == 0 ? 50 : 0;
}

} // namespace prestatir
