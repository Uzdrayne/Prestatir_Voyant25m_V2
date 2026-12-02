#include "GameEngine.h"
#include "../HardwareController/HardwareController.h"
#include "debug.h"
#include <Preferences.h>

static Preferences _prefs;

namespace GameEngine {

// Variables internes
static GameState _state = GameState::WaitStart;
static uint8_t _disciplineId = 0;
static CustomDiscipline _customDiscipline;
static uint8_t _currentRep = 0;
static uint32_t _phaseStartTime = 0;
static uint32_t _elapsedTime = 0;
static StateChangeCallback _onStateChange = nullptr;

// Niveaux LED configurables
static uint8_t _ledRedLevel = 255;
static uint8_t _ledGreenLevel = 255;

// Temps de rechargement en ms (configurable)
static uint32_t RELOAD_TIME_MS = 7000;  // 7 secondes par défaut

// Mode contrôle centralisateur
static bool _isCentralControlled = false;
static Discipline _preparedDiscipline;  // Discipline fournie par PREPARE
static uint32_t _preparedTimestamp = 0;  // Timestamp de préparation
static uint32_t _preparedReloadTime = 0;  // Temps de rechargement du centralisateur (ms)

// Prototypes internes
static void _transitionTo(GameState newState);
static void _notifyStateChange();
static const Discipline& _getCurrentDiscipline();
static uint32_t _getReloadTime();  // Retourne le bon temps de rechargement selon le mode

void begin() {
    _state = GameState::WaitStart;
    _currentRep = 0;
    
    // Charger les paramètres depuis NVS
    _prefs.begin("game", true);  // lecture seule
    _disciplineId = _prefs.getUChar("discipline", 0);
    RELOAD_TIME_MS = _prefs.getUInt("reloadTime", 7) * 1000;  // Stocké en secondes, utilisé en ms
    _ledGreenLevel = _prefs.getUChar("greenLevel", 255);      // 0-255 PWM
    _ledRedLevel = _prefs.getUChar("redLevel", 255);          // 0-255 PWM
    
    // Charger la discipline personnalisée
    _customDiscipline.tempsRouge = _prefs.getUInt("customRouge", 3000);    // ms
    _customDiscipline.tempsVert = _prefs.getUInt("customVert", 3000);      // ms
    _customDiscipline.repetitions = _prefs.getUChar("customRep", 3);
    _prefs.end();
    
    // Vérifier que l'ID est valide
    if (_disciplineId >= DISCIPLINE_COUNT) {
        _disciplineId = 0;
    }
    
    DEBUG_GAMEENGINE_PRINTF("[GameEngine] Initialisé - Discipline: %s\n", 
                  DISCIPLINES[_disciplineId].name);
    DEBUG_GAMEENGINE_PRINTF("[GameEngine] Options: ReloadTime=%lus, GreenPWM=%d, RedPWM=%d\n",
                  RELOAD_TIME_MS / 1000, _ledGreenLevel, _ledRedLevel);
    DEBUG_GAMEENGINE_PRINTF("[GameEngine] Custom: R=%lums V=%lums Rep=%d\n",
                  _customDiscipline.tempsRouge, _customDiscipline.tempsVert,
                  _customDiscipline.repetitions);
}

void update() {
    if (_state == GameState::WaitStart || _state == GameState::Finish) {
        return;  // Pas de timer actif
    }
    
    uint32_t now = millis();
    _elapsedTime = now - _phaseStartTime;
    
    const Discipline& disc = _getCurrentDiscipline();
    
    switch (_state) {
        case GameState::ReloadTime:
            // Temps de rechargement (utilise tempsRouge comme durée)
            // Note: peut être passé via skipReloadTime()
            if (_elapsedTime >= _getReloadTime()) {
                _transitionTo(GameState::Rouge);
            }
            break;
            
        case GameState::Rouge:
            if (_elapsedTime >= disc.tempsRouge) {
                _transitionTo(GameState::Vert);
            }
            break;
            
        case GameState::Vert:
            if (_elapsedTime >= disc.tempsVert) {
                _currentRep++;
                
                if (_currentRep >= disc.repetitions) {
                    _transitionTo(GameState::Finish);
                } else {
                    _transitionTo(GameState::PauseEntreReps);
                }
            }
            break;
            
        case GameState::PauseEntreReps:
            // Transition immédiate vers Rouge
            _transitionTo(GameState::Rouge);
            break;
            
        default:
            break;
    }
}

void start() {
    if (_state == GameState::WaitStart || _state == GameState::Finish) {
        DEBUG_GAMEENGINE_PRINTF("[GameEngine] Démarrage - Discipline: %s\n", 
                      _getCurrentDiscipline().name);
        _currentRep = 0;
        
        HardwareController::setGameActive(true);
        _transitionTo(GameState::ReloadTime);
    }
}

void stop() {
    DEBUG_GAMEENGINE_PRINTLN("[GameEngine] Arrêt -> Finish");
    HardwareController::setGameActive(false);
    _transitionTo(GameState::Finish);
}

void reset() {
    DEBUG_GAMEENGINE_PRINTLN("[GameEngine] Reset -> WaitStart");
    HardwareController::setGameActive(false);
    _transitionTo(GameState::WaitStart);
    HardwareController::allOff();
}

void skipReloadTime() {
    if (_state == GameState::ReloadTime) {
        DEBUG_GAMEENGINE_PRINTLN("[GameEngine] Skip temps de rechargement");
        _transitionTo(GameState::Rouge);
    }
}

void prepare(uint32_t targetTimestamp, uint32_t tempsRouge, uint32_t tempsVert, uint8_t repetitions, uint32_t reloadTime) {
    DEBUG_GAMEENGINE_PRINTF("[GameEngine] PREPARE reçu - R=%lums V=%lums Rep=%d Reload=%lums\n",
                  tempsRouge, tempsVert, repetitions, reloadTime);
    
    // Activer le mode contrôle centralisateur
    _isCentralControlled = true;
    
    // Stocker les paramètres de discipline (ne pas écraser _customDiscipline)
    _preparedDiscipline.name = "Centralisateur";
    _preparedDiscipline.tempsRouge = tempsRouge;
    _preparedDiscipline.tempsVert = tempsVert;
    _preparedDiscipline.repetitions = repetitions;
    _preparedTimestamp = targetTimestamp;
    _preparedReloadTime = reloadTime;
    
    // Forcer l'utilisation de cette discipline
    _disciplineId = 255;  // ID spécial pour discipline préparée
    
    // Passer en état WaitStart
    HardwareController::setGameActive(false);
    _transitionTo(GameState::WaitStart);
    HardwareController::allOff();
    
    DEBUG_GAMEENGINE_PRINTLN("[GameEngine] Mode centralisateur activé - État: WaitStart");
}

bool isCentralControlled() {
    return _isCentralControlled;
}

void releaseCentralControl() {
    if (_isCentralControlled) {
        _isCentralControlled = false;
        // Restaurer la discipline locale depuis NVS
        _prefs.begin("game", true);
        _disciplineId = _prefs.getUChar("discipline", 0);
        _prefs.end();
        if (_disciplineId >= DISCIPLINE_COUNT) _disciplineId = 0;
        DEBUG_GAMEENGINE_PRINTLN("[GameEngine] Mode centralisateur désactivé - retour discipline locale");
    }
}

bool setDiscipline(uint8_t id) {
    if (id >= DISCIPLINE_COUNT) {
        return false;
    }
    _disciplineId = id;
    
    DEBUG_GAMEENGINE_PRINTF("[GameEngine] Discipline sélectionnée (mémoire): %s\n", 
                  DISCIPLINES[id].name);
    return true;
}

void saveDiscipline() {
    // Sauvegarder la discipline actuelle dans NVS
    _prefs.begin("game", false);  // lecture/écriture
    _prefs.putUChar("discipline", _disciplineId);
    _prefs.end();
    
    DEBUG_GAMEENGINE_PRINTF("[GameEngine] Discipline sauvegardée dans NVS: %s\n", 
                  DISCIPLINES[_disciplineId].name);
}

void setCustomDiscipline(uint32_t tempsRouge, uint32_t tempsVert,  uint8_t repetitions) {
    // Vérifier si les valeurs ont changé
    bool hasChanged = (tempsRouge != _customDiscipline.tempsRouge) ||
                      (tempsVert != _customDiscipline.tempsVert) ||
                      (repetitions != _customDiscipline.repetitions);
    
    if (!hasChanged) {
        DEBUG_GAMEENGINE_PRINTLN("[GameEngine] Discipline perso inchangée, NVS non modifié");
        return;
    }
    
    _customDiscipline.tempsRouge = tempsRouge;
    _customDiscipline.tempsVert = tempsVert;
    _customDiscipline.repetitions = repetitions;
    
    // Sauvegarder dans NVS
    _prefs.begin("game", false);  // lecture/écriture
    _prefs.putUInt("customRouge", tempsRouge);
    _prefs.putUInt("customVert", tempsVert);
    _prefs.putUChar("customRep", repetitions);
    _prefs.end();
    
    DEBUG_GAMEENGINE_PRINTF("[GameEngine] Discipline perso sauvegardée: R=%lu V=%lu Rep=%d\n",
                  tempsRouge, tempsVert, repetitions);
}

void getCustomDiscipline(uint32_t& tempsRouge, uint32_t& tempsVert,uint8_t& repetitions) {
    tempsRouge = _customDiscipline.tempsRouge;
    tempsVert = _customDiscipline.tempsVert;
    repetitions = _customDiscipline.repetitions;
}

void setOnStateChange(StateChangeCallback callback) {
    _onStateChange = callback;
}

void getStateJson(JsonObject& doc) {
    const Discipline& disc = _getCurrentDiscipline();
    
    doc["state"] = stateToString(_state);
    doc["stateId"] = static_cast<uint8_t>(_state);
    doc["chrono"] = _elapsedTime;
    doc["ts"] = millis();
    
    // Affichage des répétitions:
    // - WaitStart: 0/total
    // - Finish: total/total (capé au max)
    // - Autres: rep actuelle + 1
    uint8_t displayRep;
    if (_state == GameState::WaitStart) {
        displayRep = 0;
    } else if (_state == GameState::Finish) {
        displayRep = disc.repetitions;  // Afficher total/total
    } else {
        displayRep = _currentRep + 1;
    }
    doc["rep"] = displayRep;
    doc["totalRep"] = disc.repetitions;
    
    doc["ledR"] = HardwareController::getRedLevel();
    doc["ledG"] = HardwareController::getGreenLevel();
    doc["discipline"] = disc.name;
    doc["disciplineId"] = _disciplineId;
    doc["centralMode"] = _isCentralControlled;
    
    // Temps cible de la phase actuelle
    if (_state == GameState::WaitStart) {
        // En attente : afficher le temps de rechargement à venir
        doc["phaseTime"] = _getReloadTime();
    } else if (_state == GameState::ReloadTime) {
        doc["phaseTime"] = _getReloadTime();
    } else if (_state == GameState::Rouge) {
        doc["phaseTime"] = disc.tempsRouge;
    } else if (_state == GameState::Vert) {
        doc["phaseTime"] = disc.tempsVert;
    } else {
        doc["phaseTime"] = 0;
    }
}

GameState getState() {
    return _state;
}

uint8_t getCurrentDisciplineId() {
    return _disciplineId;
}

const char* getCurrentDisciplineName() {
    return _getCurrentDiscipline().name;
}

uint32_t getElapsedTime() {
    return _elapsedTime;
}

uint8_t getCurrentRep() {
    return _currentRep;
}

uint8_t getTotalReps() {
    return _getCurrentDiscipline().repetitions;
}

const char* stateToString(GameState state) {
    switch (state) {
        case GameState::WaitStart:      return "WaitStart";
        case GameState::ReloadTime:     return "ReloadTime";
        case GameState::Rouge:          return "Rouge";
        case GameState::Vert:           return "Vert";
        case GameState::PauseEntreReps: return "PauseEntreReps";
        case GameState::Finish:         return "Finish";
        default:                        return "Unknown";
    }
}

// === Fonctions internes ===

static const Discipline& _getCurrentDiscipline() {
    // Si en mode centralisateur, utiliser la discipline préparée
    if (_isCentralControlled && _disciplineId == 255) {
        return _preparedDiscipline;
    }
    
    if (_disciplineId == DISCIPLINE_COUNT - 1) {
        // Discipline personnalisée - créer une struct temporaire
        static Discipline customDisc;
        customDisc.name = "Partie perso.";
        customDisc.tempsRouge = _customDiscipline.tempsRouge;
        customDisc.tempsVert = _customDiscipline.tempsVert;
        customDisc.repetitions = _customDiscipline.repetitions;
        return customDisc;
    }
    return DISCIPLINES[_disciplineId];
}

static uint32_t _getReloadTime() {
    // Si en mode centralisateur, utiliser le temps de rechargement préparé
    if (_isCentralControlled && _preparedReloadTime > 0) {
        return _preparedReloadTime;
    }
    // Sinon, utiliser le temps de rechargement local
    return RELOAD_TIME_MS;
}

static void _transitionTo(GameState newState) {
    _state = newState;
    _phaseStartTime = millis();
    _elapsedTime = 0;
    
    // Contrôle des LEDs selon l'état
    switch (newState) {
        case GameState::WaitStart:
            HardwareController::allOff();
            break;
            
        case GameState::ReloadTime:
            HardwareController::allOff();
            DEBUG_GAMEENGINE_PRINTLN("[GameEngine] -> Temps de rechargement");
            break;
            
        case GameState::Rouge:
            HardwareController::setGreen(0);
            HardwareController::setRed(_ledRedLevel);
            DEBUG_GAMEENGINE_PRINTF("[GameEngine] -> Rouge (Rep %d/%d)\n",
                          _currentRep + 1, _getCurrentDiscipline().repetitions);
            break;
            
        case GameState::Vert:
            HardwareController::setRed(0);
            HardwareController::setGreen(_ledGreenLevel);
            DEBUG_GAMEENGINE_PRINTLN("[GameEngine] -> Vert");
            break;
            
        case GameState::PauseEntreReps:
            HardwareController::allOff();
            DEBUG_GAMEENGINE_PRINTLN("[GameEngine] -> Pause");
            break;
            
        case GameState::Finish:
            HardwareController::setGreen(0);
            HardwareController::setRed(_ledRedLevel);
            DEBUG_GAMEENGINE_PRINTLN("[GameEngine] -> Terminé");
            break;
    }
    
    _notifyStateChange();
    HardwareController::notifyLedChange();  // Réinitialiser le timer d'inactivité
}

static void _notifyStateChange() {
    if (_onStateChange) {
        JsonDocument doc;
        JsonObject obj = doc.to<JsonObject>();
        getStateJson(obj);
        _onStateChange(obj);
    }
}

// ==================== Options ====================

void setReloadTime(uint32_t seconds) {
    RELOAD_TIME_MS = seconds * 1000;
    DEBUG_GAMEENGINE_PRINTF("[GameEngine] ReloadTime -> %lu s\n", seconds);
}

uint32_t getReloadTime() {
    return RELOAD_TIME_MS / 1000;
}

void setGreenLevel(uint8_t pwmValue) {
    _ledGreenLevel = pwmValue;  // Directement 0-255
    DEBUG_GAMEENGINE_PRINTF("[GameEngine] GreenLevel -> PWM %d\n", _ledGreenLevel);
}

uint8_t getGreenLevel() {
    return _ledGreenLevel;  // Retourne directement 0-255
}

void setRedLevel(uint8_t pwmValue) {
    _ledRedLevel = pwmValue;  // Directement 0-255
    DEBUG_GAMEENGINE_PRINTF("[GameEngine] RedLevel -> PWM %d\n", _ledRedLevel);
}

uint8_t getRedLevel() {
    return _ledRedLevel;  // Retourne directement 0-255
}

void saveOptions() {
    _prefs.begin("game", false);  // lecture/écriture
    _prefs.putUInt("reloadTime", RELOAD_TIME_MS / 1000);  // Sauvegarder en secondes
    _prefs.putUChar("greenLevel", _ledGreenLevel);        // 0-255 PWM
    _prefs.putUChar("redLevel", _ledRedLevel);            // 0-255 PWM
    _prefs.end();
    DEBUG_GAMEENGINE_PRINTF("[GameEngine] Options sauvegardées: ReloadTime=%lus, GreenPWM=%d, RedPWM=%d\n",
                  RELOAD_TIME_MS / 1000, _ledGreenLevel, _ledRedLevel);
}

}  // namespace GameEngine
