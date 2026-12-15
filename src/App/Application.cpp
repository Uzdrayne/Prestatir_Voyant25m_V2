#include "Application.h"

#include <WiFi.h>
#include <esp_sleep.h>

#ifndef PRESTATIR_BATTERY_ENABLED
#error "Select PRESTATIR_BATTERY_ENABLED explicitly (0 for USB, 1 for the battery PCB)"
#endif

namespace prestatir {
namespace {
constexpr uint8_t batteryPin = 3;
constexpr uint8_t waitingLevel = 5;
constexpr uint8_t activeLevel = 255;
#ifdef PRESTATIR_CLOCK_TRIAL
constexpr uint32_t clockSyncPollIntervalMs = 25;
#else
constexpr uint32_t clockSyncPollIntervalMs = 500;
#endif
constexpr uint32_t previewHoldMs = 3000;
}

void Application::begin() {
    settings_ = store_.load();
    group_.setBrightness(settings_.redPercent, settings_.greenPercent);
    group_.setName(settings_.name);
    battery_.begin(PRESTATIR_BATTERY_ENABLED != 0);
    if (PRESTATIR_BATTERY_ENABLED) {
        pinMode(batteryPin, INPUT);
        analogReadResolution(12);
        analogSetPinAttenuation(batteryPin, ADC_11db);
        Serial.println("BATTERY: enabled, GPIO3, divider x2; awaiting 25 samples");
    } else {
        Serial.println("BATTERY: disabled (USB profile); no measurement or automatic shutdown");
    }
    ledsReady_ = leds_.begin();
    if (!ledsReady_) {
        Serial.println("ERROR: LED PWM initialization failed.");
        return;
    }
    updateLeds(millis());
    if (!accessPoint_.begin()) {
        return;
    }
    discoveryReady_ = discovery_.begin(group_);
    group_.setBatteryStatus(battery_.status(), millis());
    if (!discoveryReady_) {
        Serial.println("ERROR: discovery unavailable");
    }
    web_.setSettings(settings_, settingsRevision_, settingsSaveFailed_);
    web_.publish(group_, discovery_.droppedEvents(), millis());
    webReady_ = web_.begin(accessPoint_.address(), accessPoint_.ssid(), discoveryReady_);
    if (webReady_) {
        Serial.printf("TEST ONLY: open AP %s; page http://%s/\n",
                      accessPoint_.ssid(), accessPoint_.address().toString().c_str());
    }
}

void Application::update() {
    updateBattery(millis());
    const bool maintenance = webReady_ && !web_.enterLoop();
    if (maintenance && discoveryReady_) discovery_.discardPending();
    if (!maintenance && discoveryReady_) {
        discovery_.update();
        const uint32_t nowMs = millis();
        if (group_.role() == Role::Leader) {
            if (!clockSyncPolling_
                || nowMs - lastClockSyncPollMs_ >= clockSyncPollIntervalMs) {
                clockSyncPolling_ = true;
                lastClockSyncPollMs_ = nowMs;
#ifdef PRESTATIR_CLOCK_TRIAL
                group_.synchronizeClocks(nowMs, ClockPoll::Acquisition);
#else
                group_.synchronizeClocks(nowMs);
#endif
            }
        } else {
            clockSyncPolling_ = false;
        }
    }
    if (webReady_ && !maintenance) {
        DiagnosticServer::Command command;
        if (web_.takeCommand(command)) {
            const uint32_t nowMs = millis();
            if (command.action == Action::SeriesPrepare) {
                group_.prepareSeries(command.requestId, command.seriesConfig, command.requestId, nowMs);
            } else if (command.action == Action::SeriesCancel) {
                // Depuis le web, annuler la série de la session courante ramène une série terminée à l'attente.
                group_.cancelSeries(group_.seriesSession().sessionId(), command.requestId, nowMs);
            } else if (command.action == Action::SeriesStart) {
                group_.startSeries(command.requestId, nowMs);
            } else if (command.action == Action::SeriesSkipReload) {
                group_.skipSeriesReload(command.requestId, nowMs);
            } else if (command.action == Action::SeriesStop) {
                group_.stopSeries(command.requestId, nowMs);
            } else if (command.action == Action::SeriesRecover) {
                group_.recoverSeries(command.requestId, nowMs);
            } else {
                group_.execute(command.action, command.target, command.requestId, nowMs);
            }
        }
        DiagnosticServer::SettingsRequest settingsRequest;
        if (web_.takeSettings(settingsRequest)) {
            applySettings(settingsRequest, millis());
        }
    }
    updateLeds(millis());
    if (webReady_) {
        web_.publish(group_, discovery_.droppedEvents(), millis());
        web_.update();
        if (!maintenance) {
            web_.leaveLoop(group_.role() == Role::Free && group_.seriesSession().state() == SeriesSessionState::Idle
                && !group_.seriesUncertain() && !group_.operation().running && !previewActive_
                && batteryReady(group_.batteryStatus()));
        }
    }
    if (battery_.sleepDue(millis())) {
        Serial.println("BATTERY: entering deep sleep; external battery protection still required");
        if (ledsReady_) leds_.set(0, 0);
        if (!WiFi.mode(WIFI_OFF)) Serial.println("ERROR: Wi-Fi shutdown failed before deep sleep");
        const esp_err_t error = esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
        if (error != ESP_OK) Serial.printf("ERROR: disabling sleep wakeup sources: %d\n", error);
        esp_deep_sleep_start();
    }
}

void Application::updateBattery(uint32_t nowMs) {
    if (!PRESTATIR_BATTERY_ENABLED || nowMs - lastBatterySampleMs_ < BatteryMonitor::sampleIntervalMs) return;
    lastBatterySampleMs_ = nowMs;
    const BatteryState previous = battery_.status().state;
    battery_.sample(analogReadMilliVolts(batteryPin), nowMs);
    if (battery_.status().state != group_.batteryStatus().state
        || nowMs - lastBatteryPublishMs_ >= 1000) {
        group_.setBatteryStatus(battery_.status(), nowMs);
        lastBatteryPublishMs_ = nowMs;
    }
    if (previous != battery_.status().state) {
        Serial.printf("BATTERY: %s, %u mV, estimated %u%%\n",
            batteryStateName(battery_.status().state), battery_.status().millivolts,
            battery_.status().percent);
        if (battery_.status().state == BatteryState::Fault) {
            Serial.println("ERROR: battery ADC outside 1S range; check GPIO3 and divider");
        } else if (battery_.status().state == BatteryState::Shutdown) {
            Serial.println("WARN: low battery confirmed; local series stopped, other indicators continue");
        }
    }
}

void Application::applySettings(const DiagnosticServer::SettingsRequest& request, uint32_t nowMs) {
    const SeriesSessionState session = group_.seriesSession().state();
    const bool idle = session == SeriesSessionState::Idle || session == SeriesSessionState::Finished;
    using Mode = DiagnosticServer::SettingsRequest::Mode;
    if (request.mode == Mode::PreviewEnd) {
        previewActive_ = false;
        return;
    }
    if (!idle || group_.role() == Role::Follower) {
        if (request.mode == Mode::Save) {
            web_.sendSettingsResult(request, !idle ? "series-active" : "follower");
        }
        return;
    }
    if (request.mode == Mode::Preview) {
        previewActive_ = request.previewRed || request.previewGreen;
        previewRed_ = request.previewRed;
        previewGreen_ = request.previewGreen;
        previewRedPercent_ = request.settings.redPercent;
        previewGreenPercent_ = request.settings.greenPercent;
        previewUntilMs_ = nowMs + previewHoldMs;
        return;
    }
    previewActive_ = false;
    ++settingsRevision_;
    if (store_.save(request.settings)) {
        settings_ = request.settings;
        settingsSaveFailed_ = false;
        group_.setBrightness(settings_.redPercent, settings_.greenPercent);
        group_.setName(settings_.name);
    } else {
        settingsSaveFailed_ = true;
        Serial.println("ERROR: settings could not be saved");
    }
    web_.setSettings(settings_, settingsRevision_, settingsSaveFailed_);
    web_.sendSettingsResult(request, settingsSaveFailed_ ? "storage" : "none");
}

void Application::updateLeds(uint32_t nowMs) {
    if (!ledsReady_) {
        return;
    }
    uint8_t red = 0;
    uint8_t green = 0;
    const SeriesState phase = group_.seriesSession().engine().state();
    switch (phase) {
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
    if (previewActive_ && (nowMs - previewUntilMs_) < 0x80000000UL) {
        previewActive_ = false;
    }
    if (previewActive_ && phase == SeriesState::Idle && group_.role() != Role::Follower) {
        red = previewRed_ ? scaleLevel(activeLevel, previewRedPercent_) : 0;
        green = previewGreen_ ? scaleLevel(activeLevel, previewGreenPercent_) : 0;
    } else {
        uint8_t redPercent = maxBrightnessPercent;
        uint8_t greenPercent = maxBrightnessPercent;
        group_.ledBrightness(redPercent, greenPercent);
        if (redPercent != loggedRedPercent_ || greenPercent != loggedGreenPercent_) {
            loggedRedPercent_ = redPercent;
            loggedGreenPercent_ = greenPercent;
            Serial.printf("LED brightness: red %u%%, green %u%% (%s)\n", redPercent, greenPercent,
                          group_.role() == Role::Follower ? "master value, RAM only" : "own settings");
        }
        red = scaleLevel(red, redPercent);
        green = scaleLevel(green, greenPercent);
    }
    group_.ledOverride(nowMs, red, green);
    if (battery_.status().state == BatteryState::Shutdown) {
        red = battery_.warningRed(nowMs);
        green = 0;
    }
    if (displayedRed_ != red || displayedGreen_ != green) {
        leds_.set(red, green);
        displayedRed_ = red;
        displayedGreen_ = green;
    }
}

} // namespace prestatir
