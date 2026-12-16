#pragma once

#include "../Hardware/HardwareSettings.h"
#include "../Radio/GroupRadio.h"
#include <PrestatirNetwork.h>
#include "../Web/DiagnosticServer.h"
#include "SettingsStore.h"

namespace prestatir {

class Application {
public:
    void begin();
    void update();

private:
    void updateLeds(uint32_t nowMs);
    void updateBattery(uint32_t nowMs);
    void applySettings(const DiagnosticServer::SettingsRequest& request, uint32_t nowMs);

    BatteryMonitor battery_;
    LedDriver leds_;
    WifiAccessPoint accessPoint_;
    GroupRadio discovery_;
    GroupController group_;
    DiagnosticServer web_;
    SettingsStore store_;
    DeviceSettings settings_;
    uint32_t settingsRevision_ = 0;
    bool settingsSaveFailed_ = false;
    bool previewActive_ = false;
    bool previewRed_ = false;
    bool previewGreen_ = false;
    uint8_t previewRedPercent_ = maxBrightnessPercent;
    uint8_t previewGreenPercent_ = maxBrightnessPercent;
    uint32_t previewUntilMs_ = 0;
    uint8_t loggedRedPercent_ = 0;
    uint8_t loggedGreenPercent_ = 0;
    uint16_t displayedRed_ = 256;
    uint16_t displayedGreen_ = 256;
    uint32_t lastClockSyncPollMs_ = 0;
    bool ledsReady_ = false;
    bool discoveryReady_ = false;
    bool webReady_ = false;
    bool clockSyncPolling_ = false;
    uint32_t lastBatterySampleMs_ = 0;
    uint32_t lastBatteryPublishMs_ = 0;
};

} // namespace prestatir
