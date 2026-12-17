#pragma once

#include "../Hardware/HardwareSettings.h"
#include "../Voyant/VoyantController.h"
#include <PrestatirNetwork.h>
#include "../Web/VoyantWeb.h"
#include "SettingsStore.h"

namespace prestatir {

class Application {
public:
    void begin();
    void update();

private:
    void updateLeds(uint32_t nowMs);
    void updateBattery(uint32_t nowMs);
    void publish();
    void applySettings(const VoyantWeb::SettingsRequest& request, uint32_t nowMs);

    BatteryMonitor battery_;
    LedDriver leds_;
    network::DeviceNetwork network_;
    network::GroupRadio<VoyantGroupConfig> discovery_;
    VoyantController group_;
    VoyantWeb web_;
    SettingsStore store_;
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
    bool ledsReady_ = false;
    bool webReady_ = false;
};

} // namespace prestatir
