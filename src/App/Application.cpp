#include "Application.h"

#include <WiFi.h>
#include <esp_sleep.h>

#ifndef PRESTATIR_BATTERY_ENABLED
#error "Select PRESTATIR_BATTERY_ENABLED explicitly (0 for USB, 1 for the battery PCB)"
#endif

namespace prestatir {
namespace {
constexpr uint8_t waitingLevel = 5;
constexpr uint8_t activeLevel = 255;
constexpr uint32_t previewHoldMs = 3000;
}

void Application::begin() {

    store_.load();
    const auto& settings = store_.state().values;
    group_.setBrightness(settings.redPercent, settings.greenPercent);

    if (PRESTATIR_BATTERY_ENABLED) {
        if (battery_.beginAdc(batteryPin, batteryDivider)) {
            Serial.printf("BATTERY: enabled, GPIO%u, divider x%g; awaiting 25 samples\n",
                          batteryPin, batteryDivider);
        } else {
            Serial.println("ERROR: invalid battery ADC configuration");
        }
    } else {
        battery_.disable();
        Serial.println("BATTERY: disabled (USB profile); no measurement or automatic shutdown");
    }

    ledsReady_ = leds_.begin();
    if (!ledsReady_) {
        Serial.println("ERROR: LED PWM initialization failed.");
        return;
    }
    updateLeds(millis());
    group_.setBatteryStatus(battery_.status(), millis());
    webReady_ = network_.begin("Prestatir-test-", web_, [this, &settings] {
        if (!discovery_.begin(group_)) return false;
        discovery_.setName(settings.name);
        return true;
    }, [this] { publish(); });
    if (network_.lastError()) Serial.printf("ERROR: %s\n", network_.lastError());
}

void Application::publish() {
    web_.publish(group_, discovery_, store_.state(), millis());
}

void Application::update() {

    updateBattery(millis());

    const bool maintenance = webReady_ && !web_.enterLoop();
    network_.updateRadio(discovery_, maintenance);
    if (webReady_ && !maintenance) {
        VoyantWeb::Command command;
        if (web_.takeCommand(command)) {
            group_.execute(command, millis());
        }
        VoyantWeb::SettingsRequest settingsRequest;
        if (web_.takeSettings(settingsRequest)) {
            applySettings(settingsRequest, millis());
        }
    }
    updateLeds(millis());
    if (webReady_) {
        publish();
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
    if (!battery_.update(nowMs)) return;
    group_.setBatteryStatus(battery_.status(), nowMs);
    if (battery_.status().state == BatteryState::Shutdown) {
        Serial.println("WARN: low battery confirmed; local series stopped, other indicators continue");
    }
}

void Application::applySettings(const VoyantWeb::SettingsRequest& request, uint32_t nowMs) {
    const bool idle = allowsSettings(group_.seriesSession().state());
    using Mode = VoyantWeb::SettingsRequest::Mode;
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
    if (store_.save(request.settings)) {
        group_.setBrightness(request.settings.redPercent, request.settings.greenPercent);
        if (network_.radioReady()) discovery_.setName(request.settings.name);
    } else {
        Serial.println("ERROR: settings could not be saved");
    }
    web_.sendSettingsResult(request, store_.state().saveFailed ? "storage" : "none");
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
        red = previewRed_ ? LedDriver::scaleLevel(activeLevel, previewRedPercent_) : 0;
        green = previewGreen_ ? LedDriver::scaleLevel(activeLevel, previewGreenPercent_) : 0;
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
        red = LedDriver::scaleLevel(red, redPercent);
        green = LedDriver::scaleLevel(green, greenPercent);
    }
    group_.ledOverride(nowMs, red, green);
    if (battery_.status().state == BatteryState::Shutdown) {
        const uint32_t elapsed = nowMs - battery_.shutdownSinceMs();
        red = elapsed < 1800 && (elapsed / 300) % 2 == 0 ? 50 : 0;
        green = 0;
    }
    if (displayedRed_ != red || displayedGreen_ != green) {
        leds_.set(red, green);
        displayedRed_ = red;
        displayedGreen_ = green;
    }
}

} // namespace prestatir
