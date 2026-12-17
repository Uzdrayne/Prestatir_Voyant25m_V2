#pragma once

#include <stddef.h>
#include <stdint.h>
#include <Group/GroupEndpoint.h>

#include "../App/ProductConfig.h"
#include "../Game/SeriesSession.h"
#include "VoyantProtocol.h"

namespace prestatir {

using GroupPeer = network::GroupStatusPeer;
using GroupMember = network::SynchronizedMember;

struct CommandTarget : network::Delivery<Result> {
    uint32_t startAtMs = 0;
    bool recoveryPairRequired = false;
};

struct VoyantOperation : network::GroupRound<VoyantGroupConfig, CommandTarget> {
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
    network::ProbeCounters probes;
    ClockDiagnostics clockDiagnostics;
    MacAddress refusedMember;
    const char* refusal = nullptr;
#endif
    uint32_t requestId = 0;
    uint32_t sessionId = 0;
    uint32_t startAtMs = 0;
    Action action = Action::Create;
    Result result = Result::Ok;
    SeriesConfig seriesConfig{0, 0, 0, 0};
    bool rollbackAttempted = false;
    bool rollbackComplete = false;
    bool scheduled = false;
    bool recoveryPairing = false;
};

class VoyantController final : public network::GroupEndpoint<VoyantGroupConfig> {
public:
    static_assert(VoyantGroupConfig::localParticipant, "The voyant participates in its own series");
    static constexpr uint32_t seriesPrepareTimeoutMs = Timing::prepareTimeoutMs;
    static constexpr uint32_t seriesStartLeadMs = Timing::leadMs;
    static constexpr uint32_t seriesStartMinLeadMs = Timing::minLeadMs;
    static constexpr uint32_t seriesActionRetryMs = Timing::scheduledRetryMs;
    static constexpr uint32_t seriesActionTimeoutMs = Timing::scheduledTimeoutMs;

    void update(uint32_t nowMs);
    void setBatteryStatus(const BatteryStatus& status, uint32_t nowMs);
    const BatteryStatus& batteryStatus() const { return battery_; }
    void execute(Action action, const MacAddress& target, uint32_t requestId, uint32_t nowMs);
    void prepareSeries(uint32_t sessionId, const SeriesConfig& config,
                       uint32_t requestId, uint32_t nowMs);
    void startSeries(uint32_t requestId, uint32_t nowMs);
    void cancelSeries(uint32_t sessionId, uint32_t requestId, uint32_t nowMs);
    void skipSeriesReload(uint32_t requestId, uint32_t nowMs);
    void stopSeries(uint32_t requestId, uint32_t nowMs);
    void recoverSeries(uint32_t requestId, uint32_t nowMs);
    bool seriesRecoveryAvailable(uint32_t nowMs) const;
    bool synchronizeClocks(uint32_t nowMs, ClockPoll poll = ClockPoll::Immediate);
    bool ledOverride(uint32_t nowMs, uint8_t& red, uint8_t& green) const;
    // Luminosité propre à ce voyant ; un suiveur applique celle du maître reçue à la préparation.
    void setBrightness(uint8_t redPercent, uint8_t greenPercent);
    void ledBrightness(uint8_t& redPercent, uint8_t& greenPercent) const;
    bool canForgetPeer(const MacAddress& mac) const override;

    const VoyantOperation& operation() const { return operation_; }
    const SeriesSession& seriesSession() const { return seriesSession_; }
    bool seriesPreparedConfirmed() const { return seriesPreparedConfirmed_; }
    bool seriesUncertain() const { return seriesUncertain_; }
    bool greenOn() const { return output_ == Output::Green; }

private:
    enum class Output : uint8_t { Waiting, Off, Green };
    struct PendingSeriesStop {
        MacAddress mac;
        uint32_t boot = 0;
        uint32_t group = 0;
        uint32_t sessionId = 0;
        uint32_t sequence = 0;
        uint32_t lastSendMs = 0;
        bool used = false;
        bool rollback = false;
    };

    bool memberPowerReady(const GroupMember& member) const;
    void initOperation(Action action, uint32_t requestId);
    void selectGroupTargets(Confirmation localConfirmation);
    void startOperation(uint32_t nowMs);
    void sendRound(uint32_t nowMs);
    void sendOperation();
    void finishOperation(uint32_t nowMs);
    void finishSeriesRecovery(uint32_t nowMs);
    void startSeriesRollback(uint32_t nowMs);
    bool scheduleSeriesAction(uint32_t nowMs);
    bool qualifyMember(const GroupMember& member, uint32_t nowMs, ClockQuality& quality);
    bool abortSeries(uint32_t sessionId, uint32_t nowMs);
    void applyMembershipAck(const CommandTarget& target);
    void retryPendingSeriesStops(uint32_t nowMs);
    void resolvePendingSeriesStop(const MacAddress& source, const VoyantMessage& message,
                                  Result result);
    void clearPendingSeriesStops(uint32_t sessionId);
    network::GroupRequest commandPolicy(const VoyantMessage& message) const override;
    Result applyRequest(const VoyantMessage& message, uint32_t nowMs, bool ownLeader) override;
    void onAcknowledgement(const MacAddress& source, const VoyantMessage& message, uint32_t nowMs) override;
    void onGroupLeft(uint32_t nowMs) override;

    uint32_t identifyStartedMs_ = 0;
    uint32_t uncertainSessionId_ = 0;
    SeriesSession seriesSession_;
    bool identifying_ = false;
    bool seriesPreparedConfirmed_ = false;
    bool seriesUncertain_ = false;
    bool seriesStopUncertain_ = false;
    bool groupBrightnessKnown_ = false;
    uint8_t ownRedPercent_ = maxBrightnessPercent;
    uint8_t ownGreenPercent_ = maxBrightnessPercent;
    uint8_t groupRedPercent_ = maxBrightnessPercent;
    uint8_t groupGreenPercent_ = maxBrightnessPercent;
    Output output_ = Output::Waiting;
    PendingSeriesStop pendingSeriesStops_[maxMembers - 1]{};
    VoyantOperation operation_;
    BatteryStatus battery_;
};

} // namespace prestatir
