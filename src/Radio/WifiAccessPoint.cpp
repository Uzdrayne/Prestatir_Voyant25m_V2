#include "WifiAccessPoint.h"

namespace prestatir {

bool WifiAccessPoint::begin() {
    WiFi.persistent(false);
    if (!WiFi.mode(WIFI_AP_STA)) {
        Serial.println("ERROR: Wi-Fi initialization failed");
        return false;
    }
    if (WiFi.getSleep() != WIFI_PS_NONE && !WiFi.setSleep(false)) {
        Serial.println("ERROR: Wi-Fi power saving could not be disabled");
        return false;
    }
    const uint64_t mac = ESP.getEfuseMac();
    snprintf(ssid_, sizeof(ssid_), "Prestatir-test-%02X%02X%02X",
             static_cast<unsigned>((mac >> 24) & 0xff),
             static_cast<unsigned>((mac >> 32) & 0xff),
             static_cast<unsigned>((mac >> 40) & 0xff));
    if (!WiFi.softAP(ssid_, nullptr, 1, 0, 5)) {
        Serial.println("ERROR: Wi-Fi access point failed");
        return false;
    }
    return true;
}

} // namespace prestatir
