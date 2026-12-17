#include "SettingsStore.h"

#include <Preferences.h>

namespace prestatir {
namespace {
constexpr const char* storeNamespace = "prestatir";
constexpr const char* settingsKey = "settings-v1";
static_assert(sizeof(DeviceSettings) == 63, "Change the storage version when the record layout changes");
}

void SettingsStore::load() {
    state_ = SettingsState{};
    DeviceSettings settings;
    Preferences preferences;
    // Ouverture en écriture : crée l'espace de noms au premier démarrage au lieu d'échouer en lecture seule.
    if (!preferences.begin(storeNamespace, false)) {
        Serial.println("WARN: settings storage unavailable; using defaults");
        return;
    }
    if (preferences.isKey(settingsKey)) {
        const size_t size = preferences.getBytes(settingsKey, &settings, sizeof(settings));
        preferences.end();
        if (size != sizeof(settings) || settings.name[maxDeviceNameBytes] != '\0'
            || (settings.name[0] && !validDeviceName(settings.name))
            || !validBrightnessPercent(settings.redPercent) || !validBrightnessPercent(settings.greenPercent)) {
            Serial.println("ERROR: invalid settings record; using defaults");
            return;
        }
        state_.values = settings;
        return;
    }
    preferences.end();
}

bool SettingsStore::save(const DeviceSettings& settings) {
    ++state_.revision;
    state_.saveFailed = true;
    Preferences preferences;
    if (!preferences.begin(storeNamespace, false)) return false;
    const bool ok = preferences.putBytes(settingsKey, &settings, sizeof(settings)) == sizeof(settings);
    preferences.end();
    if (ok) {
        state_.values = settings;
        state_.saveFailed = false;
    }
    return ok;
}

} // namespace prestatir
