#include "Application.h"

namespace prestatir {
namespace {
constexpr uint8_t waitingLevel = 5;
constexpr uint8_t activeLevel = 255;
constexpr uint32_t clockSyncPollIntervalMs = 500;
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
    discoveryReady_ = discovery_.begin(group_);
    if (!discoveryReady_) {
        Serial.println("ERROR: discovery unavailable");
    }
    web_.publish(group_, discovery_.droppedEvents(), millis());
    webReady_ = web_.begin(accessPoint_.address(), accessPoint_.ssid(), discoveryReady_);
    if (webReady_) {
        Serial.printf("TEST ONLY: open AP %s; page http://%s/\n",
                      accessPoint_.ssid(), accessPoint_.address().toString().c_str());
    }
}

void Application::update() {
    const uint32_t nowMs = millis();
    if (discoveryReady_) {
        discovery_.update();
        if (group_.role() == Role::Leader) {
            if (!clockSyncPolling_
                || nowMs - lastClockSyncPollMs_ >= clockSyncPollIntervalMs) {
                clockSyncPolling_ = true;
                lastClockSyncPollMs_ = nowMs;
                group_.synchronizeClocks(nowMs);
            }
        } else {
            clockSyncPolling_ = false;
        }
    }
    if (webReady_) {
        DiagnosticServer::Command command;
        if (web_.takeCommand(command)) {
            if (command.action == Action::SeriesPrepare) {
                group_.prepareSeries(command.requestId, command.seriesConfig, command.requestId, nowMs);
            } else if (command.action == Action::SeriesStart) {
                group_.startSeries(command.requestId, nowMs);
            } else if (command.action == Action::SeriesSkipReload) {
                group_.skipSeriesReload(command.requestId, nowMs);
            } else if (command.action == Action::SeriesStop) {
                group_.stopSeries(command.requestId, nowMs);
            } else {
                group_.execute(command.action, command.target, command.requestId, nowMs);
            }
        }
    }
    updateLeds();
    if (webReady_) {
        web_.publish(group_, discovery_.droppedEvents(), nowMs);
        web_.update();
    }
}

void Application::updateLeds() {
    if (!ledsReady_) {
        return;
    }
    uint8_t red = 0;
    uint8_t green = 0;
    switch (group_.seriesSession().engine().state()) {
        case SeriesState::Idle:
        case SeriesState::Scheduled:
            red = green = waitingLevel;
            break;
        case SeriesState::Reloading:
            break;
        case SeriesState::Red:
        case SeriesState::Finished:
            red = activeLevel;
            break;
        case SeriesState::Green:
            green = activeLevel;
            break;
    }
    group_.ledOverride(millis(), red, green);
    if (displayedRed_ != red || displayedGreen_ != green) {
        leds_.set(red, green);
        displayedRed_ = red;
        displayedGreen_ = green;
    }
}

} // namespace prestatir
