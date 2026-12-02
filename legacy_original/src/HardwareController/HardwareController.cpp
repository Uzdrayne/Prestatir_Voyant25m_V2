#include "HardwareController.h"
#include "debug.h"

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
static const uint8_t BREATH_CYCLES = 10;
static const uint8_t BREATH_MIN_INTENSITY = 5;
static bool _gameActive = false;  // Partie en cours
static uint32_t _manualOverrideUntil = 0;  // Override manuel temporaire  

// Canaux PWM
static const uint8_t PWM_CHANNEL_RED = 0;
static const uint8_t PWM_CHANNEL_GREEN = 1;

void begin() {
    // Configuration PWM pour ESP32-S3 (ancienne API)
    ledcSetup(PWM_CHANNEL_RED, PWM_FREQ, PWM_RESOLUTION);
    ledcSetup(PWM_CHANNEL_GREEN, PWM_FREQ, PWM_RESOLUTION);
    ledcAttachPin(PIN_RED, PWM_CHANNEL_RED);
    ledcAttachPin(PIN_GREEN, PWM_CHANNEL_GREEN);
    
    // Éteindre les LEDs au démarrage
    allOff();
    
    DEBUG_HW_PRINTLN("[HardwareController] Initialisé - RED: GPIO4, GREEN: GPIO5");
}

void update() {
    uint32_t now = millis();
    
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
            // Fin du breathing, retour à l'état normal
            _breathing = false;
            ledcWrite(PWM_CHANNEL_RED, _redLevel);
            ledcWrite(PWM_CHANNEL_GREEN, _greenLevel);
            DEBUG_HW_PRINTLN("[HardwareController] Breathing terminé");
        } else {
            // Calcul de l'intensité avec sinus pour BREATH_CYCLES cycles
            // sin(PI * t / (BREATH_DURATION / BREATH_CYCLES / 2)) donne BREATH_CYCLES cycles complets
            float t = (float)elapsed;
            float intensity = sin(PI * t / (BREATH_DURATION / BREATH_CYCLES / 2.0));
            // Assurer que l'intensité est positive et mapper de 0-1 à BREATH_MIN_INTENSITY-255
            if (intensity < 0) intensity = 0;
            uint8_t pwm = (uint8_t)(BREATH_MIN_INTENSITY + intensity * (255 - BREATH_MIN_INTENSITY));
            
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
    // Override manuel temporaire (page Option)
    bool manualOverride = (source == SOURCE_MANUAL || millis() < _manualOverrideUntil);
    
    if (source == SOURCE_MANUAL) {
        _manualOverrideUntil = millis() + 10000;  // 10 secondes
        DEBUG_HW_PRINTLN("[HardwareController] Override manuel activé (10s)");
    }
    
    DEBUG_HW_PRINTF("[HardwareController] setRed: %d (source:%d, game:%d, override:%d, blink:%d, connLost:%d)\n", 
                    level, source, _gameActive, manualOverride, _blinking, _connectionLost);
    
    _redLevel = level;
    
    // Si partie en cours OU override manuel : ignorer toutes les protections
    if (_gameActive || manualOverride) {
        ledcWrite(PWM_CHANNEL_RED, level);
        DEBUG_HW_PRINTF("[HardwareController] LED Rouge PWM écrit: %d (priorité)\n", level);
        return;
    }
    
    // Sinon, respecter les protections
    if (!_blinking && !_connectionLost) {
        ledcWrite(PWM_CHANNEL_RED, level);
        DEBUG_HW_PRINTF("[HardwareController] LED Rouge PWM écrit: %d\n", level);
    } else {
        DEBUG_HW_PRINTLN("[HardwareController] LED Rouge NON écrit (blinking ou connLost actif)");
    }
}

void setGreen(uint8_t level, LedSource source) {
    // Override manuel temporaire (page Option)
    bool manualOverride = (source == SOURCE_MANUAL || millis() < _manualOverrideUntil);
    
    if (source == SOURCE_MANUAL) {
        _manualOverrideUntil = millis() + 10000;  // 10 secondes
    }
    
    DEBUG_HW_PRINTF("[HardwareController] setGreen: %d (source:%d, override:%d)\n", level, source, manualOverride);
    _greenLevel = level;
    ledcWrite(PWM_CHANNEL_GREEN, level);
    DEBUG_HW_PRINTF("[HardwareController] LED Verte PWM écrit: %d\n", level);
}

void allOff() {
    _redLevel = 0;
    _greenLevel = 0;
    _blinking = false;
    ledcWrite(PWM_CHANNEL_RED, 0);
    ledcWrite(PWM_CHANNEL_GREEN, 0);
}

void blinkRed(uint32_t intervalMs) {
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
    DEBUG_HW_PRINTLN("[HardwareController] Démarrage breathing vert (5 cycles sur 5s)");
}

void setGameActive(bool active) {
    _gameActive = active;
    if (active) {
        // Partie en cours : désactiver le clignotement connLost
        if (_connectionLost) {
            _connectionLost = false;
            ledcWrite(PWM_CHANNEL_RED, _redLevel);
            DEBUG_HW_PRINTLN("[HardwareController] Partie active - connLost désactivé");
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
            DEBUG_HW_PRINTLN("[HardwareController] Connexion rétablie - clignotement vert");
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

} // namespace HardwareController
