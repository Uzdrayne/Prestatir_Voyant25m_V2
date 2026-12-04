#include "SettingsStore.h"

#include <Preferences.h>
#include <string.h>

namespace prestatir {
namespace {
constexpr const char* storeNamespace = "prestatir";
}

DeviceSettings SettingsStore::load() {
    DeviceSettings settings;
    Preferences preferences;
    // Ouverture en écriture : crée l'espace de noms au premier démarrage au lieu d'échouer en lecture seule.
    if (!preferences.begin(storeNamespace, false)) {
        Serial.println("WARN: settings storage unavailable; using defaults");
        return settings;
    }
    const String name = preferences.isKey("name") ? preferences.getString("name", "") : String();
    if (name.length() > 0 && validDeviceName(name.c_str())) {
        strncpy(settings.name, name.c_str(), sizeof(settings.name) - 1);
    }
    const uint8_t red = preferences.isKey("red") ? preferences.getUChar("red", maxBrightnessPercent) : maxBrightnessPercent;
    const uint8_t green = preferences.isKey("green") ? preferences.getUChar("green", maxBrightnessPercent) : maxBrightnessPercent;
    if (validBrightnessPercent(red)) settings.redPercent = red;
    if (validBrightnessPercent(green)) settings.greenPercent = green;
    preferences.end();
    return settings;
}

bool SettingsStore::save(const DeviceSettings& settings) {
    Preferences preferences;
    if (!preferences.begin(storeNamespace, false)) return false;
    const bool ok = preferences.putString("name", settings.name) == strlen(settings.name)
        && preferences.putUChar("red", settings.redPercent) == 1
        && preferences.putUChar("green", settings.greenPercent) == 1;
    preferences.end();
    return ok;
}

} // namespace prestatir
