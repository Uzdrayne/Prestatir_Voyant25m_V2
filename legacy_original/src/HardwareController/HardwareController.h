#ifndef HARDWARE_CONTROLLER_H
#define HARDWARE_CONTROLLER_H

#include <Arduino.h>

namespace HardwareController {

// Configuration GPIO
constexpr uint8_t PIN_RED = 4;
constexpr uint8_t PIN_GREEN = 5;

// Configuration PWM
constexpr uint32_t PWM_FREQ = 5000;
constexpr uint8_t PWM_RESOLUTION = 8;  // 0-255

/**
 * Source de la commande LED
 */
enum LedSource {
    SOURCE_AUTO,      // GameEngine ou système automatique
    SOURCE_MANUAL     // Commande manuelle (page Option)
};

/**
 * Initialise les LEDs avec PWM
 */
void begin();

/**
 * À appeler dans loop() pour gérer le clignotement
 */
void update();

/**
 * Définit le niveau de la LED rouge (0-255)
 * @param level Niveau PWM (0-255)
 * @param source Source de la commande (AUTO par défaut)
 */
void setRed(uint8_t level, LedSource source = SOURCE_AUTO);

/**
 * Définit le niveau de la LED verte (0-255)
 * @param level Niveau PWM (0-255)
 * @param source Source de la commande (AUTO par défaut)
 */
void setGreen(uint8_t level, LedSource source = SOURCE_AUTO);

/**
 * Indique si une partie est en cours (désactive connLost)
 * @param active true si partie en cours
 */
void setGameActive(bool active);

/**
 * Éteint les deux LEDs
 */
void allOff();

/**
 * Démarre le clignotement de la LED rouge
 * @param intervalMs Intervalle de clignotement en ms
 */
void blinkRed(uint32_t intervalMs = 500);

/**
 * Démarre le clignotement de la LED verte
 * @param intervalMs Intervalle de clignotement en ms
 */
void blinkGreen(uint32_t intervalMs = 500);

/**
 * Arrête le clignotement
 */
void stopBlink();

/**
 * Démarre l'effet de respiration verte (5 cycles sur 5 secondes)
 */
void breatheGreen();

/**
 * Définit l'état de connexion perdue (active le clignotement rouge automatique)
 */
void setConnectionLost(bool lost);

/**
 * Retourne true si en mode clignotement
 */
bool isBlinking();

/**
 * Obtient le niveau actuel de la LED rouge
 */
uint8_t getRedLevel();

/**
 * Obtient le niveau actuel de la LED verte
 */
uint8_t getGreenLevel();

} // namespace HardwareController

#endif // HARDWARE_CONTROLLER_H
