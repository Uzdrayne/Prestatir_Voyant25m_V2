#pragma once

#include <ArduinoJson.h>
#include <ESPAsyncWebServer.h>
#include <PrestatirNetwork.h>

#include "../Voyant/VoyantController.h"
#include "../App/SettingsStore.h"
#include "../Voyant/VoyantRequest.h"
#include <Ota/OtaUpdate.h>

namespace prestatir {

struct VoyantSnapshot : network::GroupSnapshot<VoyantGroupConfig> {
    VoyantOperation operation;
    BatteryStatus battery;
    SettingsState settings;
    SeriesStatus series;
    bool seriesPreparedConfirmed = false;
    bool seriesUncertain = false;
    bool seriesRecoveryAvailable = false;
    bool green = false;
    bool busy = false;
};

struct VoyantWebProfile : network::WebProfile<VoyantRequest, VoyantOperation, VoyantSnapshot> {
    using Group = VoyantGroupConfig;
    static constexpr bool allowOfflineStatus = true;
    static constexpr bool statusDiagnostics = true;
    static constexpr size_t statusCapacity = 1824;
};

class VoyantWeb final : public network::WebServer<VoyantWebProfile> {
public:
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

    void publish(const VoyantController& group, const network::Discovery& discovery,
                 const SettingsState& settings, uint32_t nowMs);
    bool takeSettings(SettingsRequest& request);
    void sendSettingsResult(const SettingsRequest& request, const char* error);
    bool enterLoop() { return ota_.enterLoop(); }
    void leaveLoop(bool available) {
        ota_.leaveLoop(available && !commandInFlight() && !settingsPending_);
    }

private:
    network::DeviceInfo identity(const Snapshot& state) const override;
    void registerRoutes(AsyncWebServer& server, const network::DeviceInfo& device) override;
    void sendDisciplines(AsyncWebServerRequest* request);
    void appendFields(String& json, const Snapshot& snapshot) override;
    void appendOperation(String& json, const VoyantOperation& operation) override;
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
    void appendDiagnostics(String& frame, const VoyantOperation& operation) override;
#endif
    bool changed(const Snapshot& left, const Snapshot& right) const override;
    bool handleExtension(Session& session, const char* type, JsonDocument& document) override;
    const char* readCommand(const JsonDocument& document, Command& command) override;
    void handleSettings(Session& session, JsonDocument& document);
    OtaUpdate ota_;
    SettingsRequest pendingSettings_;
    bool settingsPending_ = false;
};

} // namespace prestatir
