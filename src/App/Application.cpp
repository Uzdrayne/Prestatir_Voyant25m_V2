#include "Application.h"

namespace prestatir {
namespace {
constexpr uint8_t waitingLevel = 5;
constexpr uint8_t activeLevel = 255;
}

void Application::begin() {
    ledsReady_ = leds_.begin();
    if (!ledsReady_) {
        Serial.println("ERROR: LED PWM initialization failed.");
        return;
    }
    updateLeds();
    if (!accessPoint_.begin()) {
        return;
    }
    discoveryReady_ = discovery_.begin();
    if (!discoveryReady_) {
        Serial.println("ERROR: discovery unavailable");
    }
    web_.publish(discovery_);
    webReady_ = web_.begin(accessPoint_.address(), accessPoint_.ssid(), discoveryReady_);
    if (webReady_) {
        Serial.printf("TEST ONLY: open AP %s; page http://%s/\n",
                      accessPoint_.ssid(), accessPoint_.address().toString().c_str());
    }
}

void Application::update() {
    series_.update(millis());
    updateLeds();
    if (discoveryReady_) {
        discovery_.update(millis());
    }
    if (webReady_) {
        web_.publish(discovery_);
        web_.update();
    }
}

void Application::updateLeds() {
    if (!ledsReady_) {
        return;
    }
    const auto state = series_.state();
    if (state == displayedState_) {
        return;
    }
    displayedState_ = state;
    switch (state) {
        case SeriesState::Idle:
        case SeriesState::Scheduled:
            leds_.set(waitingLevel, waitingLevel);
            break;
        case SeriesState::Reloading:
            leds_.set(0, 0);
            break;
        case SeriesState::Red:
        case SeriesState::Finished:
            leds_.set(activeLevel, 0);
            break;
        case SeriesState::Green:
            leds_.set(0, activeLevel);
            break;
    }
}

} // namespace prestatir
