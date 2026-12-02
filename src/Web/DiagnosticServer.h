#pragma once

#include <DNSServer.h>
#include <ESPAsyncWebServer.h>
#include <freertos/FreeRTOS.h>

#include "../Radio/Discovery.h"

namespace prestatir {

class DiagnosticServer {
public:
    bool begin(const IPAddress& address, const char* ssid, bool discoveryReady);
    void publish(const Discovery& discovery);
    void update() { dns_.processNextRequest(); }

private:
    struct Snapshot {
        DiscoveredDevice devices[Discovery::maxDevices]{};
        uint32_t droppedEvents = 0;
    };

    void sendStatus(AsyncWebServerRequest* request);
    void handleOtherRequest(AsyncWebServerRequest* request);

    DNSServer dns_;
    AsyncWebServer server_{80};
    portMUX_TYPE snapshotLock_ = portMUX_INITIALIZER_UNLOCKED;
    Snapshot snapshot_;
    String ssid_;
    String portalUrl_;
    bool discoveryReady_ = false;
};

} // namespace prestatir
