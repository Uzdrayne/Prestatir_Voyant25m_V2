#pragma once

#include "../Game/SeriesEngine.h"
#include "../Hardware/LedOutput.h"
#include "../Radio/Discovery.h"
#include "../Radio/WifiAccessPoint.h"
#include "../Web/DiagnosticServer.h"

namespace prestatir {

class Application {
public:
    void begin();
    void update();

private:
    void updateLeds();

    SeriesEngine series_;
    LedOutput leds_;
    WifiAccessPoint accessPoint_;
    Discovery discovery_;
    GroupController group_;
    DiagnosticServer web_;
    uint16_t displayedRed_ = 256;
    uint16_t displayedGreen_ = 256;
    uint32_t lastClockSyncPollMs_ = 0;
    bool ledsReady_ = false;
    bool discoveryReady_ = false;
    bool webReady_ = false;
    bool clockSyncPolling_ = false;
};

} // namespace prestatir
