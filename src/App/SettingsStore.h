#pragma once

#include "../Hardware/HardwareSettings.h"

namespace prestatir {

struct SettingsState {
    DeviceSettings values;
    uint32_t revision = 0;
    bool saveFailed = false;
};

// Réglages persistants du voyant (NVS). Une valeur absente ou invalide retombe sur la valeur par défaut.
class SettingsStore {
public:
    void load();
    bool save(const DeviceSettings& settings);
    const SettingsState& state() const { return state_; }

private:
    SettingsState state_;
};

} // namespace prestatir
