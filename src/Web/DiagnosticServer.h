#pragma once

#include <ArduinoJson.h>
#include <ESPAsyncWebServer.h>
#include <PrestatirNetwork.h>

#include "../Voyant/VoyantController.h"
#include "../Hardware/HardwareSettings.h"
#include "WebCommand.h"
#include <Ota/OtaUpdate.h>

namespace prestatir {

class DiagnosticServer : private network::WebSocketV1<WebCommand, VoyantOperation> {
public:
    using Command = WebCommand;
    using WebSocketV1::takeCommand;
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
    void publish(const VoyantController& group, const network::Discovery& discovery, uint32_t nowMs);
    void setSettings(const DeviceSettings& settings, uint32_t revision, bool saveFailed);
    bool takeSettings(SettingsRequest& request);
    void sendSettingsResult(const SettingsRequest& request, const char* error);
    void update();
    bool enterLoop() { return ota_.enterLoop(); }
    void leaveLoop(bool available) {
        ota_.leaveLoop(available && !commandInFlight() && !settingsPending_);
    }

private:
    struct MemberSnapshot {
        MacAddress mac;
        uint32_t boot = 0;
        bool used = false;
        bool paired = false;
    };
    struct DeviceSnapshot : GroupPeer {
        char name[maxDeviceNameBytes + 1]{};
    };
    struct Snapshot {
        DeviceSnapshot devices[VoyantController::maxPeers]{};
        bool batteryFresh[VoyantController::maxPeers]{};
        MemberSnapshot members[VoyantController::maxMembers - 1]{};
        bool reachable[VoyantController::maxMembers - 1]{};
        bool clockReady[VoyantController::maxMembers - 1]{};
        uint32_t clockRttMs[VoyantController::maxMembers - 1]{};
        uint32_t clockUncertaintyMs[VoyantController::maxMembers - 1]{};
        VoyantOperation operation;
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
        network::RadioHealth health;
        bool green = false;
        bool busy = false;
    };

    void sendStatus(AsyncWebServerRequest* request);
    void sendDisciplines(AsyncWebServerRequest* request);
    void appendStatus(String& json, const Snapshot& snapshot, bool includeNeighbors = false);
    void appendOperation(String& json, const VoyantOperation& operation) override;
    void appendState(String& frame) override { appendStatus(frame, snapshot_); }
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
    void appendDiagnostics(String& frame, const VoyantOperation& operation) override;
#endif
    void appendBattery(String& json, const BatteryStatus& battery, uint32_t ageMs);
    bool changed(const Snapshot& left, const Snapshot& right) const;
    void handleProductMessage(Session& session, const char* type, JsonDocument& document) override;
    void handleSettings(Session& session, JsonDocument& document);
    network::WebPortal portal_;
    OtaUpdate ota_;
    AsyncWebServer server_{80};
    portMUX_TYPE snapshotLock_ = portMUX_INITIALIZER_UNLOCKED;
    Snapshot snapshot_;
    Snapshot lastPublished_;
    String ssid_;
    bool discoveryReady_ = false;
    DeviceSettings settings_;
    uint32_t settingsRevision_ = 0;
    bool settingsSaveFailed_ = false;
    SettingsRequest pendingSettings_;
    bool settingsPending_ = false;
    uint32_t lastPushMs_ = 0;
    uint32_t lastCheckMs_ = 0;
};

} // namespace prestatir
