#pragma once

#include <stddef.h>
#include <stdint.h>
#include <Group/Roster.h>
#include <Reliability/ReceiptStore.h>
#include <Reliability/ConfirmationWindow.h>

#include "../Game/SeriesSession.h"
#include <Sync/ClockExchange.h>
#include "../Hardware/BatteryMonitor.h"
#include "../Hardware/HardwareSettings.h"

namespace prestatir {

constexpr uint32_t clockReadinessMaxAgeMs = 2000;
constexpr uint32_t clockReadinessMaxRoundTripMs = 20;
constexpr uint32_t clockReadinessMaxUncertaintyMs = 8;

enum class MessageType : uint8_t {
    Announcement, Pair, Release, Identify, GreenOn, GreenOff, Ack,
    SeriesPrepare, SeriesCancel, ClockSyncRequest, ClockSyncReply, SeriesStart,
    SeriesSkipReload, SeriesStop, SeriesAbort
};
enum class Action : uint8_t {
    Create, Pair, Unpair, Identify, GreenOn, GreenOff, Dissolve, SeriesPrepare, SeriesCancel,
    SeriesStart, SeriesSkipReload, SeriesStop, SeriesRecover
};
enum class Result : uint8_t { Ok, Busy, NotMember, Unavailable, Full, Stale, Invalid, Timeout };
enum class Confirmation : uint8_t { Pending, Confirmed, Rejected, Unconfirmed };

constexpr uint8_t groupProtocolVersion = 9;

struct GroupMessage {
    MessageType type = MessageType::Announcement;
    uint8_t protocolVersion = groupProtocolVersion;
    uint8_t value = 0;
    uint32_t boot = 0;
    uint32_t targetBoot = 0;
    uint32_t group = 0;
    uint32_t sequence = 0;
    MacAddress owner;
    uint32_t sessionId = 0;
    SeriesConfig seriesConfig{0, 0, 0, 0};
    uint32_t clockT1Ms = 0;
    uint32_t clockT2Ms = 0;
    uint32_t clockT3Ms = 0;
    uint32_t startAtMs = 0;
    BatteryStatus battery;
    uint8_t redPercent = maxBrightnessPercent;
    uint8_t greenPercent = maxBrightnessPercent;
};

constexpr size_t groupPacketSize = 50;
void encodeGroupMessage(const GroupMessage& message, uint8_t* data);
bool decodeGroupMessage(const uint8_t* data, size_t size, GroupMessage& message);

class GroupTransport {
public:
    virtual ~GroupTransport() = default;
    virtual bool send(const MacAddress& target, const GroupMessage& message) = 0;
};

struct GroupPeer {
    MacAddress mac;
    MacAddress owner;
    uint32_t boot = 0;
    uint32_t group = 0;
    uint32_t lastSeenMs = 0;
    uint8_t protocolVersion = 0;
    Role role = Role::Free;
    bool compatible = false;
    bool active = false;
    BatteryStatus battery;
};

struct GroupMember {
    MacAddress mac;
    uint32_t boot = 0;
    bool used = false;
    bool paired = false;
    ClockExchange clockSync;
};

struct CommandTarget {
    MacAddress mac;
    uint32_t boot = 0;
    uint32_t startAtMs = 0;
    Confirmation confirmation = Confirmation::Pending;
    Result result = Result::Ok;
    Confirmation rollbackConfirmation = Confirmation::Pending;
    Result rollbackResult = Result::Ok;
    bool rollbackRequired = false;
    bool recoveryPairRequired = false;
};

#ifdef PRESTATIR_TIMING_DIAGNOSTICS
struct ProbeCounters {
    uint32_t blocked = 0;
    uint32_t timeouts = 0;
    uint32_t sendFailures = 0;
};
#endif

struct GroupOperation {
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
    ProbeCounters probes;
    ClockDiagnostics clockDiagnostics;
    MacAddress refusedMember;
    const char* refusal = nullptr;
#endif
    uint32_t requestId = 0;
    uint32_t sequence = 0;
    uint32_t group = 0;
    uint32_t sessionId = 0;
    uint32_t startAtMs = 0;
    network::ConfirmationWindow confirmations;
    Action action = Action::Create;
    Result result = Result::Ok;
    SeriesConfig seriesConfig{0, 0, 0, 0};
    CommandTarget targets[5]{};
    size_t count = 0;
    bool rollbackAttempted = false;
    bool rollingBack = false;
    bool rollbackComplete = false;
    bool running = false;
    bool scheduled = false;
    bool recoveryPairing = false;
};

class GroupController {
public:
    static constexpr size_t maxPeers = 16;
    static constexpr size_t maxMembers = 5;
    static constexpr uint32_t peerExpiryMs = 10000;
    static constexpr uint32_t leaseMs = 120000;
    static constexpr uint32_t seriesPrepareTimeoutMs = 10000;
    static constexpr uint32_t seriesStartLeadMs = 500;
    static constexpr uint32_t seriesStartMinLeadMs = 50;
    static constexpr uint32_t seriesActionRetryMs = 100;
    static constexpr uint32_t seriesActionTimeoutMs = 250;

    void begin(const MacAddress& self, uint32_t boot, GroupTransport& transport);
    void update(uint32_t nowMs);
    void receive(const MacAddress& source, const GroupMessage& message, uint32_t nowMs) {
        receive(source, message, nowMs, nowMs);
    }
    void receive(const MacAddress& source, const GroupMessage& message, uint32_t nowMs,
                 uint32_t receivedMs);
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
    bool clockQuality(const MacAddress& member, uint32_t nowMs, uint32_t maxAgeMs,
                      uint32_t maxRoundTripMs, uint32_t maxUncertaintyMs,
                      ClockQuality& result) const;
    bool ledOverride(uint32_t nowMs, uint8_t& red, uint8_t& green) const;
    // Luminosité propre à ce voyant ; un suiveur applique celle du maître reçue à la préparation.
    void setBrightness(uint8_t redPercent, uint8_t greenPercent);
    void ledBrightness(uint8_t& redPercent, uint8_t& greenPercent) const;
    bool memberReachable(const GroupMember& member, uint32_t nowMs) const;
    bool canForgetPeer(const MacAddress& mac) const;

    Role role() const { return role_; }
    const MacAddress& self() const { return self_; }
    const MacAddress& owner() const { return owner_; }
    uint32_t group() const { return group_; }
    uint32_t boot() const { return boot_; }
    const GroupPeer* peers() const { return roster_.peers; }
    const GroupMember* members() const { return roster_.members; }
    const GroupOperation& operation() const { return operation_; }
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
    const GroupPeer* recoveryPeer(const GroupMember& member, uint32_t nowMs) const;
    GroupPeer* observe(const MacAddress& mac, uint32_t nowMs);
    bool transmit(const MacAddress& target, GroupMessage message);
    void startOperation(uint32_t nowMs);
    void sendOperation();
    void finishOperation(uint32_t nowMs);
    void finishSeriesRecovery(uint32_t nowMs);
    void startSeriesRollback(uint32_t nowMs);
    bool scheduleSeriesAction(uint32_t nowMs);
    bool qualifyMember(const GroupMember& member, uint32_t nowMs, ClockQuality& quality);
    bool abortSeries(uint32_t sessionId, uint32_t nowMs);
    void applyAck(size_t index, Result result);
    void retryPendingSeriesStops(uint32_t nowMs);
    void resolvePendingSeriesStop(const MacAddress& source, const GroupMessage& message,
                                  Result result);
    void clearPendingSeriesStops(uint32_t sessionId);
    Result applyRequest(const MacAddress& source, const GroupMessage& message, uint32_t nowMs);
    void resetMembership(uint32_t nowMs);
    uint32_t nextSequence();

    GroupTransport* transport_ = nullptr;
    MacAddress self_;
    MacAddress owner_;
    uint32_t boot_ = 0;
    uint32_t group_ = 0;
    uint32_t leaderBoot_ = 0;
    uint32_t sequence_ = 0;
    network::AnnouncementTimer groupAnnouncement_;
    uint32_t lastLeaderMs_ = 0;
    uint32_t lastClockSyncMs_ = 0;
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
    ProbeCounters probes_;
#endif
    uint32_t identifyStartedMs_ = 0;
    uint32_t uncertainSessionId_ = 0;
    SeriesSession seriesSession_;
    bool identifying_ = false;
    bool clockSyncStarted_ = false;
    bool seriesPreparedConfirmed_ = false;
    bool seriesUncertain_ = false;
    bool seriesStopUncertain_ = false;
    bool groupBrightnessKnown_ = false;
    uint8_t ownRedPercent_ = maxBrightnessPercent;
    uint8_t ownGreenPercent_ = maxBrightnessPercent;
    uint8_t groupRedPercent_ = maxBrightnessPercent;
    uint8_t groupGreenPercent_ = maxBrightnessPercent;
    Role role_ = Role::Free;
    Output output_ = Output::Waiting;
    network::Roster<GroupPeer, GroupMember, maxPeers, maxMembers - 1> roster_;
    network::ReceiptStore<Result, maxPeers> receipts_;
    PendingSeriesStop pendingSeriesStops_[maxMembers - 1]{};
    GroupOperation operation_;
    BatteryStatus battery_;
};

const char* roleName(Role role);
const char* resultName(Result result);
const char* actionName(Action action);
const char* confirmationName(Confirmation confirmation);

} // namespace prestatir
