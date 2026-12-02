#include "HardwareController.h"
#include "debug.h"
#include <esp_sleep.h>
#include <WiFi.h>

namespace HardwareController {

// Variables internes
static uint8_t _redLevel = 0;
static uint8_t _greenLevel = 0;
static bool _blinking = false;
static bool _blinkingRed = false;
static bool _blinkingGreen = false;
static uint32_t _blinkInterval = 500;
static uint32_t _lastBlinkTime = 0;
static bool _blinkState = false;
static bool _connectionLost = false;
static bool _connectionRestored = false;
static uint32_t _connectionRestoredStartTime = 0;
static const uint32_t CONNECTION_RESTORED_DURATION = 3000;  // 3 secondes de clignotement vert
static bool _breathing = false;
static uint32_t _breathStartTime = 0;
static const uint32_t BREATH_DURATION = 5000;
static const uint8_t BREATH_MIN_INTENSITY = 1;
static const uint8_t BREATH_MAX_INTENSITY = 20;
static bool _gameActive = false;  // Partie en cours
static uint32_t _manualOverrideUntil = 0;  // Override manuel temporaire

// Gestion inactivité et heartbeat
static const uint32_t INACTIVITY_TIMEOUT_MS = 120000;  // 120 secondes
static uint32_t _lastLedChangeTime = 0;  // Dernier changement d'état LED
static bool _inactivityBreathing = false;  // Breathing inactivité en cours

// Canaux PWM
static const uint8_t PWM_CHANNEL_RED = 0;
static const uint8_t PWM_CHANNEL_GREEN = 1;


// Battery voltage measurement

static const float BATTERY_MIN_V = 3.45f; // Minimum battery voltage (for scaling)
static const float BATTERY_MAX_V = 4.18f;  // Maximum battery voltage (for scaling)

static const float BATTERY_THRESHOLD_SHUTDOWN_V = 3.5f;  // Shutdown if below this voltage

static uint32_t _lastBatteryRead = 0;
static float _batteryVoltage = 0.0f;
static const uint32_t BATTERY_READ_INTERVAL = 200;  // Read every 200 ms
static const uint8_t BATTERY_SAMPLES = 25;  // Average over 25 samples
float BatteryVoltage[BATTERY_SAMPLES] = {0} ;
uint8_t BatterySampleIndex = 0;
static uint8_t _validSampleCount = 0;  // Track how many valid samples we have
static const float BATTERY_VOLTAGE_SCALE = 2.0f / 1000.0f;  // 2 (voltage divider) / 1000 (mV to V)
static const uint32_t BATTERY_CHECK_INTERVAL_MS = 10000;  // Check every 10 seconds
uint32_t lastBatteryCheckTime = 0;
static bool _lowBatteryShutdownTriggered = false;  // Prevent multiple shutdown attempts



void begin() {
    // Configuration PWM pour ESP32-S3 (ancienne API)
    ledcSetup(PWM_CHANNEL_RED, PWM_FREQ, PWM_RESOLUTION);
    ledcSetup(PWM_CHANNEL_GREEN, PWM_FREQ, PWM_RESOLUTION);
    ledcAttachPin(PIN_RED, PWM_CHANNEL_RED);
    ledcAttachPin(PIN_GREEN, PWM_CHANNEL_GREEN);
    
    // Init pin adc for battery voltage measurement
    pinMode(PIN_ADC_BAT, INPUT);
    digitalWrite(PIN_ADC_BAT, LOW);
    analogSetAttenuation(ADC_11db);  // 0-3.6V range
    analogReadResolution(12);  // 12-bit resolution (0-4095)


    // Éteindre les LEDs au démarrage
    allOff();
    
    // Initialiser le timer d'inactivité
    _lastLedChangeTime = millis();
    
}



void update() {
    uint32_t now = millis();
    
    //Prioté 0: Vérifier le niveau de batterie et déclencher shutdown si nécessaire
    // Battery voltage measurement (throttled to avoid noise)
    if (now - _lastBatteryRead >= BATTERY_READ_INTERVAL) {
        _lastBatteryRead = now;
        
        BatteryVoltage[BatterySampleIndex] = analogReadMilliVolts(PIN_ADC_BAT);
        BatterySampleIndex = (BatterySampleIndex + 1) % BATTERY_SAMPLES;

        // Increment valid sample count until we reach BATTERY_SAMPLES
        if (_validSampleCount < BATTERY_SAMPLES) {
            _validSampleCount++;
        }

        // Calculate average voltage using only valid samples
        float sum = 0.0f;   
        for (uint8_t i = 0; i < BATTERY_SAMPLES; i++) {
            sum += BatteryVoltage[i];
        }
        // Divide by actual valid count, not BATTERY_SAMPLES
        float avgRaw = sum / _validSampleCount;  // ← ici!

        _batteryVoltage = avgRaw * BATTERY_VOLTAGE_SCALE;

        //DEBUG_HW_PRINTF("[HardwareController] Battery: %.4fV \n", _batteryVoltage);
    }

    // Battery monitoring (throttled every 10 seconds)
    if (now - lastBatteryCheckTime >= BATTERY_CHECK_INTERVAL_MS) {
        lastBatteryCheckTime = now;
        checkBatteryLevelSafe(_batteryVoltage);
    }

    // Priorité 1: Vérifier si connexion perdue pendant le clignotement vert
    if (_connectionLost && _connectionRestored) {
        // Connexion re-perdue pendant le clignotement vert -> annuler le clignotement vert
        _connectionRestored = false;
        _blinkingGreen = false;
        DEBUG_HW_PRINTLN("[HardwareController] Connexion re-perdue - annulation du clignotement vert");
    }
    
    // Priorité 1: Vérifier si connexion perdue pendant le breathing
    if (_connectionLost && _breathing) {
        // Connexion perdue pendant le breathing -> annuler le breathing
        _breathing = false;
        DEBUG_HW_PRINTLN("[HardwareController] Connexion perdue - annulation du breathing");
    }
    
    // Gestion du breathing (priorité 2 - avant connexion rétablie)
    if (_breathing) {
        uint32_t elapsed = now - _breathStartTime;
        if (elapsed >= BREATH_DURATION) {
            // Fin du breathing
            if (_inactivityBreathing) {
                // Breathing inactivité: relancer une autre respiration (boucle infinie)
                _breathStartTime = now;
            } else {
                // Breathing ponctuel: arrêter et retour à l'état normal
                _breathing = false;
                ledcWrite(PWM_CHANNEL_RED, _redLevel);
                ledcWrite(PWM_CHANNEL_GREEN, _greenLevel);
                DEBUG_HW_PRINTLN("[HardwareController] Breathing finished");
            }
        } else {
            // Calcul de l'intensité avec cosinus pour une courbe lisse (0→1→0)
            // Formule: 0.5 - 0.5 * cos(2*PI * t / BREATH_DURATION) donne une onde lisse sans saccades
            float t = (float)elapsed;
            float intensity = 0.5 - 0.5 * cos(2.0 * PI * t / BREATH_DURATION);
            uint8_t pwm = (uint8_t)(BREATH_MIN_INTENSITY + intensity * (BREATH_MAX_INTENSITY - BREATH_MIN_INTENSITY));
            
            ledcWrite(PWM_CHANNEL_RED, 0);
            ledcWrite(PWM_CHANNEL_GREEN, pwm);
        }
        return;
    }
    
    // Gestion du clignotement après connexion rétablie (temporaire)
    if (_connectionRestored) {
        if (now - _connectionRestoredStartTime >= CONNECTION_RESTORED_DURATION) {
            // Fin du clignotement vert, retour à l'état normal
            _connectionRestored = false;
            _blinkingGreen = false;
            ledcWrite(PWM_CHANNEL_RED, _redLevel);
            ledcWrite(PWM_CHANNEL_GREEN, _greenLevel);
        } else {
            // Clignotement vert en cours
            if (now - _lastBlinkTime >= _blinkInterval) {
                _lastBlinkTime = now;
                _blinkState = !_blinkState;
                ledcWrite(PWM_CHANNEL_GREEN, _blinkState ? 255 : 0);
            }
        }
        return;
    }
    
    // Gestion du clignotement rouge (connexion perdue)
    if (_connectionLost) {
        if (now - _lastBlinkTime >= _blinkInterval) {
            _lastBlinkTime = now;
            _blinkState = !_blinkState;
            ledcWrite(PWM_CHANNEL_RED, _blinkState ? 255 : 0);
        }
        return;
    }
    
    // Détection de l'inactivité et breathing inactivité
    // ⚠️ IMPORTANT: Vérifier APRÈS les autres états de priorité mais AVANT le clignotement manuel
    // Le breathing inactivité est indépendant de _blinking car c'est une protection d'inactivité
    uint32_t inactivityDuration = now - _lastLedChangeTime;
    if (!_connectionLost && !_connectionRestored && !_blinking && inactivityDuration >= INACTIVITY_TIMEOUT_MS) {
        // Inactivité détectée: démarrer breathing inactivité (en boucle)
        if (!_breathing) {
            _breathing = true;
            _inactivityBreathing = true;
            _breathStartTime = now;
            DEBUG_HW_PRINTLN("[HardwareController] Inactivity breathing started (120s elapsed)");
        }
    }
    
    // Gestion du clignotement manuel
    if (_blinking) {
        if (now - _lastBlinkTime >= _blinkInterval) {
            _lastBlinkTime = now;
            _blinkState = !_blinkState;
            if (_blinkingRed) {
                ledcWrite(PWM_CHANNEL_RED, _blinkState ? 255 : 0);
            } else if (_blinkingGreen) {
                ledcWrite(PWM_CHANNEL_GREEN, _blinkState ? 255 : 0);
            }
        }
    }
    


}

void setRed(uint8_t level, LedSource source) {
    // Notify that user is active (stops inactivity breathing)
    notifyLedChange();
    
    // Override manuel temporaire (page Option)
    bool manualOverride = (source == SOURCE_MANUAL || millis() < _manualOverrideUntil);
    
    if (source == SOURCE_MANUAL) {
        _manualOverrideUntil = millis() + 10000;  // 10 secondes
        DEBUG_HW_PRINTLN("[HardwareController] Manual override activated (10s)");
    }
    
    DEBUG_HW_PRINTF("[HardwareController] setRed: %d (source:%d, game:%d, override:%d, blink:%d, connLost:%d)\n", 
                    level, source, _gameActive, manualOverride, _blinking, _connectionLost);
    
    _redLevel = level;
    
    // Si partie en cours OU override manuel : ignorer toutes les protections
    if (_gameActive || manualOverride) {
        ledcWrite(PWM_CHANNEL_RED, level);
        DEBUG_HW_PRINTF("[HardwareController] LED Red PWM written: %d (priority)\n", level);
        return;
    }
    
    // Sinon, respecter les protections
    if (!_blinking && !_connectionLost) {
        ledcWrite(PWM_CHANNEL_RED, level);
        DEBUG_HW_PRINTF("[HardwareController] LED Red PWM written: %d\n", level);
    } else {
        DEBUG_HW_PRINTLN("[HardwareController] LED Rouge NON écrit (blinking ou connLost actif)");
    }
}

void setGreen(uint8_t level, LedSource source) {
    // Notify that user is active (stops inactivity breathing)
    notifyLedChange();
    
    // Override manuel temporaire (page Option)
    bool manualOverride = (source == SOURCE_MANUAL || millis() < _manualOverrideUntil);
    
    if (source == SOURCE_MANUAL) {
        _manualOverrideUntil = millis() + 10000;  // 10 secondes
    }
    
    DEBUG_HW_PRINTF("[HardwareController] setGreen: %d (source:%d, override:%d)\n", level, source, manualOverride);
    _greenLevel = level;
    ledcWrite(PWM_CHANNEL_GREEN, level);
    DEBUG_HW_PRINTF("[HardwareController] LED Green PWM written: %d\n", level);
}

void allOff() {
    _redLevel = 0;
    _greenLevel = 0;
    _blinking = false;
    ledcWrite(PWM_CHANNEL_RED, 0);
    ledcWrite(PWM_CHANNEL_GREEN, 0);
}

void blinkRed(uint32_t intervalMs) {
    notifyLedChange();  // Réinitialiser le timer d'inactivité
    _blinking = true;
    _blinkingRed = true;
    _blinkingGreen = false;
    _blinkInterval = intervalMs;
    _lastBlinkTime = millis();
    _blinkState = true;
    ledcWrite(PWM_CHANNEL_RED, 255);
    ledcWrite(PWM_CHANNEL_GREEN, 0);
}

void blinkGreen(uint32_t intervalMs) {
    notifyLedChange();  // Réinitialiser le timer d'inactivité
    _blinking = true;
    _blinkingRed = false;
    _blinkingGreen = true;
    _blinkInterval = intervalMs;
    _lastBlinkTime = millis();
    _blinkState = true;
    ledcWrite(PWM_CHANNEL_RED, 0);
    ledcWrite(PWM_CHANNEL_GREEN, 255);
}

void stopBlink() {
    _blinking = false;
    _blinkingRed = false;
    _blinkingGreen = false;
    _blinkState = false;
    // Restaurer le niveau précédent
    ledcWrite(PWM_CHANNEL_RED, _redLevel);
    ledcWrite(PWM_CHANNEL_GREEN, _greenLevel);
}

void breatheGreen() {
    _breathing = true;
    _breathStartTime = millis();
    DEBUG_HW_PRINTLN("[HardwareController] Starting green breathing (5s)");
}

void enableImmediateInactivityBreathing() {
    _lastLedChangeTime = millis() - INACTIVITY_TIMEOUT_MS;
    DEBUG_HW_PRINTLN("[HardwareController] Immediate inactivity breathing enabled");
}

void setGameActive(bool active) {
    _gameActive = active;
    if (active) {
        // Partie en cours : désactiver le clignotement connLost
        if (_connectionLost) {
            _connectionLost = false;
            ledcWrite(PWM_CHANNEL_RED, _redLevel);
            DEBUG_HW_PRINTLN("[HardwareController] Game active - connLost disabled");
        }
    }
    DEBUG_HW_PRINTF("[HardwareController] setGameActive: %d\n", active);
}

void setConnectionLost(bool lost) {
    if (lost != _connectionLost) {
        _connectionLost = lost;
        if (lost) {
            _blinkInterval = 500;
            _lastBlinkTime = millis();
            _blinkState = true;
            ledcWrite(PWM_CHANNEL_GREEN, 0);
            DEBUG_HW_PRINTLN("[HardwareController] Connexion perdue - clignotement rouge");
        } else {
            // Démarrer le clignotement vert temporaire
            _connectionRestored = true;
            _connectionRestoredStartTime = millis();
            _blinkInterval = 500;
            _lastBlinkTime = millis();
            _blinkState = true;
            _blinkingGreen = true;
            ledcWrite(PWM_CHANNEL_RED, 0);
            ledcWrite(PWM_CHANNEL_GREEN, 255);
            DEBUG_HW_PRINTLN("[HardwareController] Connection restored - green blinking");
        }
    }
}

bool isBlinking() {
    return _blinking || _connectionLost || _connectionRestored || _breathing;
}

uint8_t getRedLevel() {
    return _redLevel;
}

uint8_t getGreenLevel() {
    return _greenLevel;
}

float getBatteryVoltage() {
    return _batteryVoltage;
}

float getBootBatteryVoltage() {
      // Average over BATTERY_SAMPLES readings
        uint32_t sum = 0;
        for (uint8_t i = 0; i < BATTERY_SAMPLES; i++) {
            sum += analogReadMilliVolts(PIN_ADC_BAT);
            delay(10);  // Small delay between readings for stability
        }
        uint16_t avgRaw = sum / BATTERY_SAMPLES;
        
        // Convert to voltage (compensate for voltage divider by 2)
        _batteryVoltage = avgRaw * BATTERY_VOLTAGE_SCALE;
        return _batteryVoltage;
}

uint8_t getBatteryPercentage(){
    // Map battery voltage to percentage
    // 3.25V = 0%, 4.20V = 100%
    
    const float MIN_V = BATTERY_MIN_V;
    const float MAX_V = BATTERY_MAX_V;
    const float RANGE_V = MAX_V - MIN_V;  // 0.95V
    
    // Calculate percentage
    float percentage = ((_batteryVoltage - MIN_V) / RANGE_V) * 100.0f;
    
    // Clamp between 0 and 100
    if (percentage < 0.0f) percentage = 0.0f;
    if (percentage > 100.0f) percentage = 100.0f;
    
    //DEBUG_HW_PRINTF("[HardwareController] Battery: %.2fV -> %d%%\n", _batteryVoltage, (uint8_t)percentage);
    
    return (uint8_t)percentage;
}


void notifyLedChange() {
    // Réinitialiser le timer d'inactivité
    _lastLedChangeTime = millis();
    
    // Arrêter le breathing inactivité s'il est en cours
    if (_inactivityBreathing) {
        _inactivityBreathing = false;
        _breathing = false;
        ledcWrite(PWM_CHANNEL_RED, _redLevel);
        ledcWrite(PWM_CHANNEL_GREEN, _greenLevel);
        DEBUG_HW_PRINTLN("[HardwareController] Inactivity breathing stopped (LED change detected)");
    }
}

// ==================== Battery Shutdown Protection ====================

static void shutdownAndEnterDeepSleep() {
    DEBUG_HW_PRINTLN("[HardwareController] Shutting down and entering deep sleep...");
    
    // Disable WiFi and modem to save power
    WiFi.disconnect();
    WiFi.mode(WIFI_OFF);
    WiFi.setSleep(false);
    
    // Turn off both LEDs
    ledcWrite(PWM_CHANNEL_RED, 0);
    ledcWrite(PWM_CHANNEL_GREEN, 0);
    
    // Wait a moment for serial output to complete
    delay(100);
    
    // Enter deep sleep indefinitely (user must reset with power switch)
    DEBUG_HW_PRINTLN("[HardwareController] Entering deep sleep...");
    esp_deep_sleep_start();
    
    // This line never executes (deep sleep is infinite until reset)
}

static void handleLowBatteryShutdown() {
    DEBUG_HW_PRINTLN("[HardwareController] LOW BATTERY - Starting shutdown sequence");
    
    // Blink red 3 times as warning
    const uint8_t blink_count = 3;
    const uint32_t blink_interval = 300;  // 300ms on, 300ms off
    
    for (uint8_t i = 0; i < blink_count; i++) {
        // ON
        ledcWrite(PWM_CHANNEL_RED, 50);
        ledcWrite(PWM_CHANNEL_GREEN, 0);
        delay(blink_interval);
        
        // OFF
        ledcWrite(PWM_CHANNEL_RED, 0);
        delay(blink_interval);
    }
    
    // Wait a moment, then shutdown
    delay(500);
    shutdownAndEnterDeepSleep();
}

void checkBatteryLevelSafe(float batteryVoltage) {
    // Prevent multiple shutdown attempts
    if (_lowBatteryShutdownTriggered) {
        return;
    }
    
    // Check if battery is critically low
    if (batteryVoltage < BATTERY_THRESHOLD_SHUTDOWN_V) {
        DEBUG_HW_PRINTF("[HardwareController] Battery critical: %.2fV < %.2fV threshold\n", batteryVoltage, BATTERY_THRESHOLD_SHUTDOWN_V);
        _lowBatteryShutdownTriggered = true;
        handleLowBatteryShutdown();
        // Never returns (deep sleep)
    }
    else{
        //DEBUG_HW_PRINTF("[HardwareController] Battery OK: %.2fV >= %.2fV threshold\n", batteryVoltage, BATTERY_THRESHOLD_SHUTDOWN_V);
    }
}


void ShowBatteryLevel(float batteryVoltage){
//Affiche le niveau de batterie 'rouge : <30% , rouge+vert : 30-70% , vert : >70%'
    
    _batteryVoltage = batteryVoltage;  // Mettre à jour la tension de batterie actuelle

    uint8_t batteryPercentage = getBatteryPercentage();
    if (batteryPercentage < 30) {
        // Rouge
        ledcWrite(PWM_CHANNEL_RED, 5);
        ledcWrite(PWM_CHANNEL_GREEN, 0);
    } else if (batteryPercentage < 70) {
        // Rouge + Vert
        ledcWrite(PWM_CHANNEL_RED, 5);
        ledcWrite(PWM_CHANNEL_GREEN, 5);
    } else {
        // Vert
        ledcWrite(PWM_CHANNEL_RED, 0);
        ledcWrite(PWM_CHANNEL_GREEN, 5);
    }

    delay(2000); // Affiche le niveau de batterie pendant 2 secondes

    ledcWrite(PWM_CHANNEL_RED, 0);
    ledcWrite(PWM_CHANNEL_GREEN, 0);

}



} // namespace HardwareController