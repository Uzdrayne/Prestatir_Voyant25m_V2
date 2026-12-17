#pragma once

#include "SeriesCoordinator.h"

namespace prestatir {

class VoyantController final : public SeriesCoordinator<VoyantGroupConfig> {
public:
    const SeriesSession& seriesSession() const { return seriesSession_; }
    void setBatteryStatus(const BatteryStatus& status, uint32_t nowMs);
    const BatteryStatus& batteryStatus() const { return battery_; }
    bool ledOverride(uint32_t nowMs, uint8_t& red, uint8_t& green) const;
    void ledBrightness(uint8_t& redPercent, uint8_t& greenPercent) const;
    bool greenOn() const { return output_ == Output::Green; }

private:
    void setOutput(Output output) override { output_ = output; identifying_ = false; }
    void identify(uint32_t nowMs) override { identifying_ = true; identifyStartedMs_ = nowMs; }
    void resetParticipant(uint32_t nowMs) override;
    void updateParticipant(uint32_t nowMs) override;
    SeriesSession* participant() override { return &seriesSession_; }
    SeriesReport localReport() const override;
    void fillProgress(network::GroupProgress& progress) override;
    SeriesSession seriesSession_;
    uint32_t reportRevision_ = 0;
    uint32_t appliedRequest_ = 0;
    SeriesReport published_;
    Result requireIdle(uint32_t nowMs, bool ownLeader);
    Result admitCore(network::GroupRequest request, uint32_t nowMs, bool ownLeader) override;
    Result applyCommand(const VoyantMessage& message, uint32_t nowMs, bool ownLeader) override;
    Result applyLocal(const VoyantMessage& message, uint32_t nowMs, bool ownLeader);
    uint32_t identifyStartedMs_ = 0;
    bool identifying_ = false;
    bool groupBrightnessKnown_ = false;
    uint8_t groupRedPercent_ = maxBrightnessPercent;
    uint8_t groupGreenPercent_ = maxBrightnessPercent;
    Output output_ = Output::Waiting;
};

} // namespace prestatir
