#pragma once

#include <DNSServer.h>
#include <ArduinoJson.h>
#include <ESPAsyncWebServer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include "../Group/GroupController.h"
#include "../Hardware/DeviceSettings.h"
#include "CommandJournal.h"
#include "OtaUpdate.h"

namespace prestatir {

class DiagnosticServer {
public:
    struct Command {
        Action action = Action::Create;
        MacAddress target;
        SeriesConfig seriesConfig{0, 0, 0, 0};
        uint32_t requestId = 0;
    };
    // Demande de réglages locaux : l'aperçu est temporaire, seul « Save » est persistant.
    struct SettingsRequest {
        enum class Mode : uint8_t { Preview, PreviewEnd, Save };
        Mode mode = Mode::Preview;
        uint32_t client = 0;
        uint32_t sequence = 0;
        bool previewRed = false;    // couleurs allumées par l'aperçu
        bool previewGreen = false;
        DeviceSettings settings;
    };

    bool begin(const IPAddress& address, const char* ssid, bool discoveryReady);
    void publish(const GroupController& group, uint32_t droppedEvents, uint32_t nowMs);
    void setSettings(const DeviceSettings& settings, uint32_t revision, bool saveFailed);
    bool takeCommand(Command& command) { return xQueueReceive(commands_, &command, 0) == pdTRUE; }
    bool takeSettings(SettingsRequest& request);
    void sendSettingsResult(const SettingsRequest& request, const char* error);
    void update();
    bool enterLoop() { return ota_.enterLoop(); }
    void leaveLoop(bool available) {
        ota_.leaveLoop(available && !commandInFlight_ && !settingsPending_);
    }

private:
    struct MemberSnapshot {
        MacAddress mac;
        uint32_t boot = 0;
        bool used = false;
        bool paired = false;
    };
    struct Snapshot {
        GroupPeer devices[GroupController::maxPeers]{};
        bool batteryFresh[GroupController::maxPeers]{};
        MemberSnapshot members[GroupController::maxMembers - 1]{};
        bool reachable[GroupController::maxMembers - 1]{};
        bool clockReady[GroupController::maxMembers - 1]{};
        GroupOperation operation;
        BatteryStatus battery;
        DeviceSettings settings;
        uint32_t settingsRevision = 0;
        bool settingsSaveFailed = false;
        SeriesConfig seriesConfig{defaultReloadMs, 7000, 10000, 1};
        uint32_t seriesSessionId = 0;
        uint32_t seriesStartAtMs = 0;
        uint32_t seriesRemainingMs = 0;
        SeriesSessionState seriesState = SeriesSessionState::Idle;
        SeriesState seriesPhase = SeriesState::Idle;
        uint8_t seriesRepetition = 0;
        bool seriesPreparedConfirmed = false;
        bool seriesUncertain = false;
        bool seriesRecoveryAvailable = false;
        MacAddress self;
        MacAddress owner;
        Role role = Role::Free;
        uint32_t group = 0;
        uint32_t boot = 0;
        uint32_t droppedEvents = 0;
        bool green = false;
        bool busy = false;
    };

    static constexpr size_t maxClients = 4;
    static constexpr size_t maxQueuedFrames = 8;
    enum class EventType : uint8_t { Connect, Disconnect, Data };
    struct SocketEvent {
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
        uint32_t receivedMs = 0;
#endif
        EventType type = EventType::Connect;
        uint32_t client = 0;
        uint32_t frame = 0;
        uint32_t index = 0;
        uint32_t frameLength = 0;
        uint16_t length = 0;
        bool final = false;
        uint8_t data[TextFrame::maxBytes]{};
    };
    struct Session {
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
        uint32_t receivedMs = 0;
        uint32_t maxLoopGapMs = 0;
#endif
        uint32_t client = 0;
        uint32_t lastHeardMs = 0;
        uint32_t awaitingRevision = 0;
        bool stateAck = false;
        bool statePending = false;
        int journal = -1;
        TextFrame frame;
        bool active = false;
    };

    void sendStatus(AsyncWebServerRequest* request);
    void sendDisciplines(AsyncWebServerRequest* request);
    void handleOtherRequest(AsyncWebServerRequest* request);
    void appendStatus(String& json, const Snapshot& snapshot);
    void appendOperation(String& json, const GroupOperation& operation);
    void appendBattery(String& json, const BatteryStatus& battery, uint32_t ageMs);
    bool changed(const Snapshot& left, const Snapshot& right) const;
    void socketEvent(AsyncWebSocketClient* client, AwsEventType type, void* arg, uint8_t* data, size_t length);
    void handleMessage(Session& session);
    void handleSettings(Session& session, JsonDocument& document);
    void detach(Session& session);
    void sendFrame(uint32_t client, const String& frame);
    void flushStates();
    void sendReceipt(uint32_t client, const WebReceipt& receipt, const Session* source = nullptr);
    void sendError(uint32_t client, const char* error, uint32_t sequence = 0);

    DNSServer dns_;
    OtaUpdate ota_;
    AsyncWebServer server_{80};
    AsyncWebSocket socket_{"/ws"};
    portMUX_TYPE snapshotLock_ = portMUX_INITIALIZER_UNLOCKED;
    Snapshot snapshot_;
    Snapshot lastPublished_;
    CommandJournal journal_;
    Session sessions_[maxClients]{};
    String ssid_;
    String portalUrl_;
    bool discoveryReady_ = false;
    QueueHandle_t commands_ = nullptr;
    QueueHandle_t events_ = nullptr;
    uint32_t nextRequestId_ = 0;
    uint32_t pendingRequestId_ = 0;
    bool commandInFlight_ = false;
    DeviceSettings settings_;
    uint32_t settingsRevision_ = 0;
    bool settingsSaveFailed_ = false;
    SettingsRequest pendingSettings_;
    bool settingsPending_ = false;
    uint32_t lastPushMs_ = 0;
    uint32_t lastCheckMs_ = 0;
    uint32_t lastCleanupMs_ = 0;
    uint32_t revision_ = 0;
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
    uint32_t lastUpdateMs_ = 0;
    uint32_t updateCount_ = 0;
    uint32_t updateUs_ = 0;
    uint32_t cleanupUs_ = 0;
    uint32_t publishUs_ = 0;
    uint32_t serializeUs_ = 0;
    uint32_t stateCount_ = 0;
#endif
};

} // namespace prestatir
