#pragma once

#include "../Hardware/DeviceSettings.h"

namespace prestatir {

// Réglages persistants du voyant (NVS). Une valeur absente ou invalide retombe sur la valeur par défaut.
class SettingsStore {
public:
    DeviceSettings load();
    bool save(const DeviceSettings& settings);
};

} // namespace prestatir
