#include "../../src/Hardware/HardwareSettings.h"

#include <assert.h>
#include <stdio.h>

using namespace prestatir;

void testNameValidation() {
    assert(validDeviceName("Poste 1 gauche"));
    assert(validDeviceName("A"));
    assert(validDeviceName("T\xc3\xaate de s\xc3\xa9rie"));
    assert(validDeviceName("12345678901234567890"));
    assert(!validDeviceName("123456789012345678901"));
    // 20 caractères accentués (40 octets) sont acceptés, 21 sont refusés.
    assert(validDeviceName("\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9"
                           "\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9"));
    assert(!validDeviceName("\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9"
                            "\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9"));
    assert(!validDeviceName(""));
    assert(!validDeviceName(nullptr));
    assert(!validDeviceName("ligne\nsuivante"));
    assert(!validDeviceName("tab\t"));
    assert(!validDeviceName("\xc3"));
    assert(!validDeviceName("\xff"));
    assert(!validDeviceName("\xc3\x28"));
}

void testBrightnessRange() {
    assert(!validBrightnessPercent(0));
    assert(!validBrightnessPercent(minBrightnessPercent - 1));
    assert(validBrightnessPercent(minBrightnessPercent));
    assert(validBrightnessPercent(80));
    assert(validBrightnessPercent(maxBrightnessPercent));
    assert(!validBrightnessPercent(101));
}

void testScaling() {
    assert(LedDriver::scaleLevel(255, 100) == 255);
    assert(LedDriver::scaleLevel(255, 80) == 204);
    assert(LedDriver::scaleLevel(255, 60) == 153);
    assert(LedDriver::scaleLevel(0, 60) == 0);
    // Un niveau non nul ne devient jamais éteint, même à la luminosité minimale.
    assert(LedDriver::scaleLevel(1, minBrightnessPercent) == 1);
    assert(LedDriver::scaleLevel(5, minBrightnessPercent) == 1);
    assert(LedDriver::scaleLevel(5, 100) == 5);
}

int main() {
    testNameValidation();
    testBrightnessRange();
    testScaling();
    puts("settings tests passed");
    return 0;
}
