#include <Arduino.h>

#include "App/Application.h"

namespace {
prestatir::Application application;
}

// La publication construit un instantané local ; conserver la marge au-delà des 8 Ko par défaut.
size_t getArduinoLoopTaskStackSize(void) {
    return 16 * 1024;
}

void setup() {
    Serial.begin(115200);
    application.begin();
}

void loop() {
    application.update();
    delay(1);
}
