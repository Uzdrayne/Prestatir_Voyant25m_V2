#pragma once

#include <stddef.h>
#include <stdint.h>
#include <Group/GroupEndpoint.h>
#include <Group/ProgressTracker.h>
#include <Group/LateResponses.h>

#include "../App/ProductConfig.h"
#include "../Game/SeriesSession.h"
#include "VoyantRequest.h"

namespace prestatir {

using GroupPeer = network::GroupStatusPeer;
using GroupMember = network::SynchronizedMember;

enum class ReportQuality : uint8_t { Unknown, Current, Divergent };

struct SeriesReport {
    ReportQuality quality = ReportQuality::Unknown;
    uint32_t sessionId = 0;
    SeriesSessionState state = SeriesSessionState::Idle;
    SeriesState phase = SeriesState::Idle;
};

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

template<class Config>
class SeriesCoordinator : public network::GroupEndpoint<Config> {
    using Endpoint = network::GroupEndpoint<Config>;
public:
    using Timing = typename Config::Timing;
    static_assert(Config::maxDevices == VoyantGroupConfig::maxDevices, "Operation capacity mismatch");
    static constexpr uint32_t seriesPrepareTimeoutMs = Timing::prepareTimeoutMs;
    static constexpr uint32_t seriesStartLeadMs = Timing::leadMs;
    static constexpr uint32_t seriesStartMinLeadMs = Timing::minLeadMs;

    void update(uint32_t nowMs);
    Result execute(const VoyantRequest& request, uint32_t nowMs);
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
    void setBrightness(uint8_t redPercent, uint8_t greenPercent);
    bool canForgetPeer(const MacAddress& mac) const override;

    const VoyantOperation& operation() const { return operation_; }
    SeriesReport participantReport(const MacAddress& mac, uint32_t nowMs) const;
    SeriesReport groupReport(uint32_t nowMs) const;
    bool seriesPreparedConfirmed() const { return seriesPreparedConfirmed_; }
    bool seriesUncertain() const { return seriesUncertain_; }

protected:
    SeriesCoordinator() = default;
    enum class Output : uint8_t { Waiting, Off, Green };
    virtual void setOutput(Output) {}
    virtual void identify(uint32_t) {}
    virtual void resetParticipant(uint32_t) {}
    virtual void updateParticipant(uint32_t) {}
    virtual SeriesSession* participant() { return nullptr; }
    virtual SeriesReport localReport() const { return {}; }
    bool abortSeries(uint32_t sessionId, uint32_t nowMs);
    bool seriesPreparedConfirmed_ = false;
    uint8_t ownRedPercent_ = maxBrightnessPercent;
    uint8_t ownGreenPercent_ = maxBrightnessPercent;
    VoyantOperation operation_;
    BatteryStatus battery_;

private:
    network::ProgressTracker<Config> reports_;
    uint32_t activeSessionId_ = 0;
    uint32_t currentSessionId() const;
    bool canReplaceSession(uint32_t nowMs) const;
    void onProgress(const MacAddress& source, const VoyantMessage& message, uint32_t receivedMs) override;

    bool memberPowerReady(const GroupMember& member) const;
    void initOperation(Action action, uint32_t requestId);
    void selectGroupTargets(Confirmation localConfirmation);
    void startOperation(uint32_t nowMs);
    void sendRound(uint32_t nowMs);
    void sendOperation();
    void finishOperation(uint32_t nowMs);
    void finishStop(uint32_t nowMs, bool rollback);
    void clearUncertainty();
    void finishSeriesRecovery(uint32_t nowMs);
    void startSeriesRollback(uint32_t nowMs);
    bool scheduleSeriesAction(uint32_t nowMs);
    bool qualifyMember(const GroupMember& member, uint32_t nowMs, ClockQuality& quality);
    void applyMembershipAck(const CommandTarget& target);
    void retryPendingSeriesStops(uint32_t nowMs);
    void resolvePendingSeriesStop(const MacAddress& source, const VoyantMessage& message,
                                  Result result);
    void onAcknowledgement(const MacAddress& source, const VoyantMessage& message, uint32_t nowMs) override;
    void onGroupLeft(uint32_t nowMs) override;

    uint32_t lastSessionId_ = 0;
    uint32_t uncertainSessionId_ = 0;
    bool seriesUncertain_ = false;
    bool seriesStopUncertain_ = false;
    network::LateResponses<Config> pendingSeriesStops_;
};

class ExternalCoordinator final : public SeriesCoordinator<ExternalGroupConfig> {
    Result applyCommand(const VoyantMessage&, uint32_t, bool) override { return Result::Unavailable; }
};

} // namespace prestatir
