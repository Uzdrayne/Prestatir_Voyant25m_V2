#ifndef GAME_ENGINE_H
#define GAME_ENGINE_H

#include <Arduino.h>
#include <ArduinoJson.h>
#include <functional>
#include "Disciplines.h"

namespace GameEngine {

/**
 * États possibles du jeu
 */
enum class GameState : uint8_t {
    WaitStart = 0,      // En attente du démarrage
    ReloadTime = 1,     // Temps de rechargement (peut être passé)
    Rouge = 2,          // Phase rouge (préparation)
    Vert = 3,           // Phase verte (tir autorisé)
    PauseEntreReps = 4, // Pause entre les répétitions
    Finish = 5          // Partie terminée
};

/**
 * Callback appelé lors d'un changement d'état
 */
using StateChangeCallback = std::function<void(const JsonObject& state)>;

/**
 * Initialise le moteur de jeu
 */
void begin();

/**
 * À appeler dans loop() pour gérer les timers et transitions
 */
void update();

/**
 * Démarre le jeu avec la discipline sélectionnée
 */
void start();

/**
 * Arrête le jeu et passe à l'état Finish
 */
void stop();

/**
 * Remet le jeu en état d'attente (WaitStart)
 */
void reset();

/**
 * Passe le temps de rechargement (skip) - passe directement au Rouge
 */
void skipReloadTime();

/**
 * Prépare le jeu avec une discipline fournie par le centralisateur
 * Active le mode "contrôle centralisateur" et passe en état WaitStart
 * @param targetTimestamp Timestamp futur pour synchronisation (en ms locaux)
 * @param tempsRouge Durée phase rouge (ms)
 * @param tempsVert Durée phase verte (ms)
 * @param repetitions Nombre de répétitions
 * @param reloadTime Temps de rechargement (ms)
 */
void prepare(uint32_t targetTimestamp, uint32_t tempsRouge, uint32_t tempsVert, uint8_t repetitions, uint32_t reloadTime);

/**
 * Vérifie si le voyant est actuellement contrôlé par un centralisateur
 * @return true si en mode contrôle centralisateur
 */
bool isCentralControlled();

/**
 * Désactive le mode centralisateur et restaure la discipline locale
 */
void releaseCentralControl();

/**
 * Sélectionne une discipline par son ID (en mémoire uniquement)
 * @param id Index de la discipline (0-8)
 * @return true si succès
 */
bool setDiscipline(uint8_t id);

/**
 * Sauvegarde la discipline actuelle dans la NVS
 * À appeler uniquement lors du lancement de la séance pour réduire l'usure flash
 */
void saveDiscipline();

/**
 * Définit les paramètres de la discipline personnalisée
 */
void setCustomDiscipline(uint32_t tempsRouge, uint32_t tempsVert, 
                         uint8_t repetitions);

/**
 * Retourne les paramètres de la discipline personnalisée
 */
void getCustomDiscipline(uint32_t& tempsRouge, uint32_t& tempsVert,
                         uint8_t& repetitions);

/**
 * Définit le callback pour les changements d'état
 */
void setOnStateChange(StateChangeCallback callback);

/**
 * Retourne l'état actuel sous forme JSON
 */
void getStateJson(JsonObject& doc);

/**
 * Retourne l'état actuel
 */
GameState getState();

/**
 * Retourne l'ID de la discipline actuelle
 */
uint8_t getCurrentDisciplineId();

/**
 * Retourne le nom de la discipline actuelle
 */
const char* getCurrentDisciplineName();

/**
 * Retourne le temps écoulé dans la phase actuelle (ms)
 */
uint32_t getElapsedTime();

/**
 * Retourne la répétition actuelle
 */
uint8_t getCurrentRep();

/**
 * Retourne le nombre total de répétitions
 */
uint8_t getTotalReps();

/**
 * Convertit l'état en string
 */
const char* stateToString(GameState state);

/**
 * Configure le temps de rechargement (en secondes)
 */
void setReloadTime(uint32_t seconds);

/**
 * Retourne le temps de rechargement (en secondes)
 */
uint32_t getReloadTime();

/**
 * Configure le niveau PWM des LEDs vertes (0-255)
 */
void setGreenLevel(uint8_t pwmValue);

/**
 * Retourne le niveau PWM des LEDs vertes (0-255)
 */
uint8_t getGreenLevel();

/**
 * Configure le niveau PWM des LEDs rouges (0-255)
 */
void setRedLevel(uint8_t pwmValue);

/**
 * Retourne le niveau PWM des LEDs rouges (0-255)
 */
uint8_t getRedLevel();

/**
 * Sauvegarde les options dans NVS
 */
void saveOptions();

}  // namespace GameEngine

#endif  // GAME_ENGINE_H
