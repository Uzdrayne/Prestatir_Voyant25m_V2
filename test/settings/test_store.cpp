#include "../../src/App/SettingsStore.h"
#include <Preferences.h>
#include <cassert>

TestSerial Serial;
std::vector<uint8_t> Preferences::record;
bool Preferences::failWrite = false;

int main() {
    prestatir::SettingsStore store;
    store.load();
    auto settings = store.state().values;
    assert(settings.name[0] == '\0');
    assert(settings.redPercent == 100 && settings.greenPercent == 100);
    assert(Preferences::record.empty());

    settings.name[0] = 'B';
    settings.greenPercent = 60;
    settings.redPercent = 90;
    assert(store.save(settings));
    assert(store.state().revision == 1 && !store.state().saveFailed);
    Preferences::failWrite = true;
    settings.name[0] = 'A';
    settings.greenPercent = 10;
    assert(!store.save(settings));
    assert(store.state().revision == 2 && store.state().saveFailed);
    assert(store.state().values.greenPercent == 60);
    store.load();
    const auto restored = store.state().values;
    assert(std::strcmp(restored.name, "B") == 0 && restored.redPercent == 90 && restored.greenPercent == 60);

    Preferences::record.pop_back();
    store.load();
    const auto invalid = store.state().values;
    assert(invalid.name[0] == '\0' && invalid.redPercent == 100 && invalid.greenPercent == 100);
    std::puts("Settings store tests passed");
}
