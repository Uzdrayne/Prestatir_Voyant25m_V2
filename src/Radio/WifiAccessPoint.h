#pragma once

#include <WiFi.h>

namespace prestatir {

class WifiAccessPoint {
public:
    bool begin();
    const char* ssid() const { return ssid_; }
    IPAddress address() const { return WiFi.softAPIP(); }

private:
    char ssid_[32]{};
};

} // namespace prestatir
