#include <Arduino.h>

#include "App/Application.h"

namespace {
prestatir::Application application;
}

// Le serveur web copie plusieurs fois l'état de la radio (noms compris) sur la pile de la boucle :
// la pile par défaut de 8 Ko déborde, d'où cette taille explicite.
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
