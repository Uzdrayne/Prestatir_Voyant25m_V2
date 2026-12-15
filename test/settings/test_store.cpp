#include "../../src/App/SettingsStore.h"
#include <Preferences.h>
#include <cassert>

TestSerial Serial;
std::vector<uint8_t> Preferences::record;
bool Preferences::failWrite = false;

int main() {
    prestatir::SettingsStore store;
    auto settings = store.load();
    assert(std::strcmp(settings.name, "Ancien") == 0);
    assert(settings.redPercent == 40 && settings.greenPercent == 60);
    assert(Preferences::record.empty());

    settings.name[0] = '\0';
    settings.redPercent = 90;
    assert(store.save(settings));
    Preferences::failWrite = true;
    settings.name[0] = 'A';
    settings.greenPercent = 10;
    assert(!store.save(settings));
    const auto restored = store.load();
    assert(restored.name[0] == '\0' && restored.redPercent == 90 && restored.greenPercent == 60);

    Preferences::record.pop_back();
    const auto invalid = store.load();
    assert(invalid.name[0] == '\0' && invalid.redPercent == 100 && invalid.greenPercent == 100);
    std::puts("Settings store tests passed");
}
