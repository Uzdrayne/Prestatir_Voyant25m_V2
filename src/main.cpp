#include <Arduino.h>

#include "App/Application.h"

namespace {
prestatir::Application application;
}

void setup() {
    Serial.begin(115200);
    application.begin();
}

void loop() {
    application.update();
    delay(1);
}
