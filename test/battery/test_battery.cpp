#include <Battery/BatteryMonitor.h>
#include <Arduino.h>

#include <assert.h>
#include <stdio.h>

using namespace prestatir;

void testFilteringAndCurve() {
    BatteryMonitor battery;
    battery.disable();
    battery.sample(0, 100000);
    assert(battery.status().state == BatteryState::Disabled && !battery.sleepDue(200000));
    battery.beginSamples();
    for (uint32_t t = 0; t < 4800; t += 200) battery.sample(1900, t);
    assert(battery.status().state == BatteryState::Measuring);
    battery.sample(1900, 4800);
    assert(battery.status().millivolts == 3800 && battery.status().percent == 50);
    battery.sample(1700, 5000);
    assert(battery.status().millivolts == 3784);
    assert(battery.status().state == BatteryState::Normal && !battery.sleepDue(100000));
    assert(BatteryMonitor::estimatePercent(3775) == 43);
    assert(BatteryMonitor::estimatePercent(3200) == 0);
    assert(BatteryMonitor::estimatePercent(4300) == 100);
    for (uint16_t mv = 3301; mv <= 4400; ++mv) {
        assert(BatteryMonitor::estimatePercent(mv) >= BatteryMonitor::estimatePercent(mv - 1));
    }
}

void testShutdownAndWrap() {
    const uint32_t bases[] = {0U, 0xfffff000U, UINT32_MAX - 7000, UINT32_MAX - 10000};
    for (const uint32_t base : bases) {
        BatteryMonitor battery;
        battery.beginSamples();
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
            assert(base + 9800 + elapsed - battery.shutdownSinceMs() == elapsed);
        }
        assert(battery.sleepDue(base + 12100));
        battery.sample(2100, base + 12200);
        assert(battery.status().state == BatteryState::Shutdown);
    }
}

void testRecoveryAndInvalidMeasurement() {
    BatteryMonitor battery;
    battery.beginSamples();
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

static uint32_t adcValue = 1520;
FakeSerial Serial;
static unsigned reads = 0;

uint32_t analogReadMilliVolts(uint8_t pin) {
    assert(pin == 4);
    ++reads;
    return adcValue;
}

void testPeriodicAdcAndDivider() {
    BatteryMonitor battery;
    assert(!battery.beginAdc(255));
    assert(!battery.beginAdc(4, 0.0f));
    assert(battery.status().state == BatteryState::Fault && !battery.update(1000));
    assert(battery.beginAdc(4, 2.5f));
    const uint32_t base = UINT32_MAX - 100;
    for (unsigned i = 0; i < 25; ++i) {
        const bool publish = battery.update(base + i * 200);
        assert(publish == (i % 5 == 0 || i == 24));
        assert(!battery.update(base + i * 200 + 199));
    }
    assert(reads == 25 && battery.status().millivolts == 3800);
    assert(Serial.messages == 1);
    adcValue = 0;
    assert(battery.update(base + 5000));
    assert(battery.status().state == BatteryState::Fault && !batteryMeasured(battery.status()));
    adcValue = 1320;
    for (unsigned i = 1; i <= 25; ++i) {
        const bool publish = battery.update(base + 5000 + i * 200);
        assert(publish == (i % 5 == 1 || i == 25));
        assert(batteryMeasured(battery.status()) == (i == 25));
    }
    assert(battery.status().millivolts == 3300 && battery.status().percent == 0);
    adcValue = 1761;
    assert(battery.update(base + 10200) && battery.status().state == BatteryState::Fault);
    assert(Serial.messages == 5);
    battery.disable();
    assert(!battery.update(base + 10400) && reads == 52);
}

void testShutdownPublication() {
    BatteryMonitor battery;
    assert(battery.beginAdc(4));
    adcValue = 1700;
    for (uint32_t t = 200; t < 10000; t += 200) battery.update(t);
    assert(battery.update(10000) && battery.status().state == BatteryState::Shutdown);
    assert(!battery.update(11000));
    assert(battery.sleepDue(12300));
}

int main() {
    testFilteringAndCurve();
    testShutdownAndWrap();
    testRecoveryAndInvalidMeasurement();
    testPeriodicAdcAndDivider();
    testShutdownPublication();
    puts("Battery tests passed");
}
