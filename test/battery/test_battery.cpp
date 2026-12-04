#include "../../src/Hardware/BatteryMonitor.h"

#include <assert.h>
#include <stdio.h>

using namespace prestatir;

void testFilteringAndCurve() {
    BatteryMonitor battery;
    battery.begin(false);
    battery.sample(0, 100000);
    assert(battery.status().state == BatteryState::Disabled && !battery.sleepDue(200000));
    battery.begin(true);
    for (uint32_t t = 0; t < 4800; t += 200) battery.sample(1900, t);
    assert(battery.status().state == BatteryState::Measuring);
    battery.sample(1900, 4800);
    assert(battery.status().millivolts == 3800 && battery.status().percent == 50);
    battery.sample(0, 5000);
    assert(battery.status().state == BatteryState::Normal && !battery.sleepDue(100000));
    assert(BatteryMonitor::estimatePercent(3775) == 43);
    assert(BatteryMonitor::estimatePercent(3200) == 0);
    assert(BatteryMonitor::estimatePercent(4300) == 100);
    for (uint16_t mv = 3301; mv <= 4400; ++mv) {
        assert(BatteryMonitor::estimatePercent(mv) >= BatteryMonitor::estimatePercent(mv - 1));
    }
}

void testShutdownAndWrap() {
    const uint32_t bases[] = {0U, 0xfffff000U};
    for (const uint32_t base : bases) {
        BatteryMonitor battery;
        battery.begin(true);
        for (uint32_t elapsed = 0; elapsed < 9800; elapsed += 200) {
            battery.sample(1700, base + elapsed);
            assert(battery.status().state != BatteryState::Shutdown);
        }
        battery.sample(1700, base + 9799);
        assert(battery.status().state == BatteryState::Low);
        battery.sample(1700, base + 9800);
        assert(battery.status().state == BatteryState::Shutdown);
        for (uint32_t elapsed = 0; elapsed < 2300; ++elapsed) {
            assert(!battery.sleepDue(base + 9800 + elapsed));
            const uint8_t expected = elapsed < 1800 && (elapsed / 300) % 2 == 0 ? 50 : 0;
            assert(battery.warningRed(base + 9800 + elapsed) == expected);
        }
        assert(battery.sleepDue(base + 12100));
        battery.sample(2100, base + 12200);
        assert(battery.status().state == BatteryState::Shutdown);
    }
}

void testRecoveryAndInvalidMeasurement() {
    BatteryMonitor battery;
    battery.begin(true);
    for (uint32_t t = 0; t <= 4800; t += 200) battery.sample(1700, t);
    assert(battery.status().state == BatteryState::Low);
    for (uint32_t t = 5000; t <= 9600; t += 200) battery.sample(2100, t);
    assert(battery.status().state == BatteryState::Normal);
    for (uint32_t t = 9800; t <= 14400; t += 200) battery.sample(1700, t);
    assert(battery.status().state == BatteryState::Low);
    battery.sample(2201, 14600);
    assert(battery.status().state == BatteryState::Fault && !batteryMeasured(battery.status()));
    for (uint32_t t = 14800; t <= 19600; t += 200) battery.sample(1750, t);
    assert(battery.status().state == BatteryState::Normal && battery.status().millivolts == 3500);
    assert(!battery.sleepDue(30000));
}

int main() {
    testFilteringAndCurve();
    testShutdownAndWrap();
    testRecoveryAndInvalidMeasurement();
    puts("Battery tests passed");
}
