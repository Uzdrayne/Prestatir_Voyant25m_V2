#include "CentralWebSocket.h"
#include "CentralMsgSchema.h"
#include "../../WiFiManager/WiFiManager.h"
#include "../../Discovery/Discovery.h"
#include "../../GameEngine/GameEngine.h"
#include "../../HardwareController/HardwareController.h"
#include "../HTTP/HTTPWebSocket.h"
#include "debug.h"
#include <Arduino.h>

namespace CentralWebSocket {

// WebSocket client
static WebSocketsClient _wsClient;
static bool _connected = false;
static bool _isApproved = false;
static bool _isBlacklisted = false;
static bool _wsActive = false;  // Contrôle si le WS doit être actif
static String _serverUrl;
static uint32_t _lastReconnectAttempt = 0;
static uint32_t _registrationTime = 0;
static uint32_t _lastHeartbeatReceived = 0;
static bool _hasPendingStart = false;
static uint32_t _pendingStartAt = 0;
static bool _hasPendingStop = false;
static uint32_t _pendingStopAt = 0;
static bool _hasPendingSkip = false;
static uint32_t _pendingSkipAt = 0;
static const uint32_t RECONNECT_INTERVAL = 5000;  // 5s for approved devices
static const uint32_t NOT_APPROVED_RETRY_INTERVAL = 10000;  // 10s for not approved
static const uint32_t APPROVAL_TIMEOUT = 5000;  // 5s timeout for approval response
static const uint32_t HEARTBEAT_TIMEOUT = 30000;  // 30s sans heartbeat = déconnexion

// Prototypes internes
static void _onEvent(WStype_t type, uint8_t* payload, size_t length);
static void _processMessage(const char* json);
static inline bool _isTimeReached(uint32_t now, uint32_t target);
static inline bool _isGameRunning();
static void _executeStopNow(const char* reason, uint32_t now);
static void _executeSkipNow(const char* reason, uint32_t now);

static inline bool _isTimeReached(uint32_t now, uint32_t target) {
    return (int32_t)(now - target) >= 0;
}

static inline bool _isGameRunning() {
    GameEngine::GameState state = GameEngine::getState();
    return state != GameEngine::GameState::WaitStart && state != GameEngine::GameState::Finish;
}

static void _executeStopNow(const char* reason, uint32_t now) {
    if (_hasPendingStart) {
        DEBUG_CENTRAL_PRINTF("[CentralWS] STOP (%s) - annulation START pending (target=%u)\n", reason, _pendingStartAt);
        _hasPendingStart = false;
    }
    if (_hasPendingSkip) {
        DEBUG_CENTRAL_PRINTF("[CentralWS] STOP (%s) - annulation SKIP pending (target=%u)\n", reason, _pendingSkipAt);
        _hasPendingSkip = false;
    }

    if (_isGameRunning()) {
        DEBUG_CENTRAL_PRINTF("[CentralWS] STOP exécuté à t=%u (%s)\n", now, reason);
        GameEngine::stop();
    } else {
        DEBUG_CENTRAL_PRINTF("[CentralWS] STOP ignoré à t=%u (%s) - aucune partie en cours (state=%s)\n",
                          now, reason, GameEngine::stateToString(GameEngine::getState()));
    }
}

static void _executeSkipNow(const char* reason, uint32_t now) {
    if (GameEngine::getState() == GameEngine::GameState::ReloadTime) {
        DEBUG_CENTRAL_PRINTF("[CentralWS] SKIP exécuté à t=%u (%s)\n", now, reason);
        GameEngine::skipReloadTime();
    } else {
        DEBUG_CENTRAL_PRINTF("[CentralWS] SKIP ignoré à t=%u (%s) - état courant=%s (attendu=ReloadTime)\n",
                          now, reason, GameEngine::stateToString(GameEngine::getState()));
    }
}

void begin() {
    DEBUG_CENTRAL_PRINTLN("[CentralWS] Initialisation");
}

void update() {
    // Appeler loop() uniquement si le WebSocket doit être actif
    if (_wsActive) {
        _wsClient.loop();
    }

    uint32_t now = millis();

    bool stopDue = _hasPendingStop && _isTimeReached(now, _pendingStopAt);
    bool startDue = _hasPendingStart && _isTimeReached(now, _pendingStartAt);
    bool skipDue = _hasPendingSkip && _isTimeReached(now, _pendingSkipAt);

    // Priorité absolue: STOP. Si plusieurs commandes sont dues au même tick, STOP l'emporte.
    if (stopDue) {
        _hasPendingStop = false;
        if (startDue) {
            DEBUG_CENTRAL_PRINTF("[CentralWS] STOP prioritaire - START dû ignoré (target=%u)\n", _pendingStartAt);
            _hasPendingStart = false;
            startDue = false;
        }
        if (skipDue) {
            DEBUG_CENTRAL_PRINTF("[CentralWS] STOP prioritaire - SKIP dû ignoré (target=%u)\n", _pendingSkipAt);
            _hasPendingSkip = false;
            skipDue = false;
        }
        DEBUG_CENTRAL_PRINTF("[CentralWS] STOP déclenché à t=%u (target=%u)\n", now, _pendingStopAt);
        _executeStopNow("pending", now);
    }

    // START non bloquant: exécuter quand l'échéance est atteinte (même si déconnecté)
    if (startDue) {
        _hasPendingStart = false;
        DEBUG_CENTRAL_PRINTF("[CentralWS] START déclenché à t=%u (target=%u)\n", now, _pendingStartAt);
        GameEngine::start();
    }

    // SKIP non bloquant: exécuter quand l'échéance est atteinte
    if (skipDue) {
        _hasPendingSkip = false;
        DEBUG_CENTRAL_PRINTF("[CentralWS] SKIP déclenché à t=%u (target=%u)\n", now, _pendingSkipAt);
        _executeSkipNow("pending", now);
    }
    
    // Si blacklisté, aucune reconnexion automatique
    if (_isBlacklisted) {
        return;
    }
    
    // Tentative de connexion si serveur découvert
    if (!_connected && Discovery::hasServer()) {
        uint32_t now = millis();
        
        // Interval différent selon l'état d'approbation
        uint32_t retryInterval = _isApproved ? RECONNECT_INTERVAL : NOT_APPROVED_RETRY_INTERVAL;
        
        if (now - _lastReconnectAttempt >= retryInterval) {
            _lastReconnectAttempt = now;
            
            const char* url = Discovery::getWSUrl();
            if (strlen(url) > 0 && _serverUrl != url) {
                connectToServer(url);
            }
        }
    }
    
    // Timeout d'approbation: si connecté mais pas de réponse après 5s
    if (_connected && !_isApproved && _registrationTime > 0) {
        uint32_t now = millis();
        if (now - _registrationTime >= APPROVAL_TIMEOUT) {
            DEBUG_CENTRAL_PRINTLN("[CentralWS] Timeout d'approbation - déconnexion");
            _registrationTime = 0;
            _wsActive = false;  // Désactiver AVANT disconnect
            _wsClient.disconnect();
        }
    }
    
    // Watchdog heartbeat: si approuvé mais aucun heartbeat depuis 30s
    if (_connected && _isApproved && _lastHeartbeatReceived > 0) {
        uint32_t now = millis();
        if (now - _lastHeartbeatReceived >= HEARTBEAT_TIMEOUT) {
            DEBUG_CENTRAL_PRINTLN("[CentralWS] Timeout heartbeat - aucun message depuis 30s");
            _lastHeartbeatReceived = 0;
            _wsActive = false;  // Désactiver AVANT disconnect
            _wsClient.disconnect();
        }
    }
    
    // Si déconnecté trop longtemps, forcer un nouveau broadcast
    static uint32_t disconnectedSince = 0;
    if (!_connected) {
        if (disconnectedSince == 0) {
            disconnectedSince = millis();
        } else if (millis() - disconnectedSince > Discovery::REDISCOVER_DELAY) {
            // Seulement si on n'est pas déjà en mode recherche
            if (Discovery::hasServer()) {
                DEBUG_CENTRAL_PRINTLN("[CentralWS] Retour en recherche après déconnexion prolongée");
                Discovery::resetToWaiting();
            }
            disconnectedSince = 0;
        }
    } else {
        disconnectedSince = 0;
    }
}

void connectToServer(const char* url) {
    if (url == nullptr || strlen(url) == 0) return;  // Protection
    
    // Fermer proprement toute connexion existante AVANT d'en ouvrir une nouvelle
    if (_wsActive) {
        DEBUG_CENTRAL_PRINTLN("[CentralWS] Fermeture connexion existante avant reconnexion");
        _wsActive = false;
        _wsClient.disconnect();
        delay(50);  // Laisser le temps à la lib de nettoyer ses ressources
    }
    
    _serverUrl = url;
    _wsActive = true;  // Activer le WebSocket
    
    // Parser l'URL ws://host:port/path
    String urlStr = url;
    
    // Supprimer le préfixe ws://
    if (urlStr.startsWith("ws://")) {
        urlStr = urlStr.substring(5);
    }
    
    // Extraire host, port et path
    int colonIdx = urlStr.indexOf(':');
    int slashIdx = urlStr.indexOf('/');
    
    String host;
    uint16_t port = 80;
    String path = "/";
    
    if (colonIdx > 0) {
        host = urlStr.substring(0, colonIdx);
        if (slashIdx > colonIdx) {
            port = urlStr.substring(colonIdx + 1, slashIdx).toInt();
            path = urlStr.substring(slashIdx);
        } else {
            port = urlStr.substring(colonIdx + 1).toInt();
        }
    } else if (slashIdx > 0) {
        host = urlStr.substring(0, slashIdx);
        path = urlStr.substring(slashIdx);
    } else {
        host = urlStr;
    }
    
    DEBUG_CENTRAL_PRINTF("[CentralWS] Connexion à %s:%d%s\n", host.c_str(), port, path.c_str());
    
    _wsClient.onEvent(_onEvent);
    _wsClient.begin(host.c_str(), port, path.c_str());
    //_wsClient.enableHeartbeat(15000, 3000, 2);  // Ping toutes les 15s, timeout 3s, 2 essais
    _wsClient.setReconnectInterval(0);  // Désactiver la reconnexion auto de la lib (gérée manuellement)
}

bool isConnected() {
    return _connected;
}

bool isApproved() {
    return _isApproved;
}

bool isBlacklisted() {
    return _isBlacklisted;
}

void sendState(const JsonObject& state) {
    if (!_connected) {
        return;
    }
    
    // Utiliser MsgSchema::buildState
    String json = MsgSchema::buildState(WiFiManager::getName(), state);
    _wsClient.sendTXT(json);
    
    DEBUG_CENTRAL_PRINTF("[CentralWS] État envoyé: %s\n", json.c_str());
}

// === Fonctions internes ===

static void _onEvent(WStype_t type, uint8_t* payload, size_t length) {
    switch (type) {

        case WStype_DISCONNECTED:{
            DEBUG_CENTRAL_PRINTF("[CentralWS] Déconnecté (t=%u)\n", millis());
            
            // Sauvegarder l'état AVANT de modifier les variables
            bool hadServer = (_serverUrl.length() > 0);
            
            // Mettre à jour les flags
            _connected = false;
            _registrationTime = 0;
            _wsActive = false;
            _lastHeartbeatReceived = 0;
            
            // Vider l'URL proprement
            _serverUrl.clear();
            
            // Libérer le contrôle GameEngine
            GameEngine::releaseCentralControl();
            
            // Actions de rediscovery EN DERNIER
            if (hadServer) {
                Discovery::resetToWaiting();
                DEBUG_CENTRAL_PRINTLN("[CentralWS] Serveur perdu - retour en mode Discovery");
            }
            break;
        }
        case WStype_CONNECTED: {
            _connected = true;
            _registrationTime = millis();  // Démarrer le timeout d'approbation
            DEBUG_CENTRAL_PRINTF("[CentralWS] Connecté à %s (t=%u)\n", _serverUrl.c_str(), millis());
            // Note: broadcasts déjà arrêtés par l'état SERVER_DISCOVERED

            // Envoyer le message d'enregistrement
            {
                String json = MsgSchema::buildRegister(
                    WiFiManager::getName(),
                    WiFiManager::getMAC().c_str(),
                    WiFiManager::getVersion(),
                    WiFiManager::getHardwareType()
                );
                _wsClient.sendTXT(json);
                
                DEBUG_CENTRAL_PRINTF("[CentralWS] Enregistrement envoyé: %s\n", json.c_str());
            }
            break;
        }
        case WStype_TEXT: {
            // Créer une copie temporaire null-terminated
            char* msgBuffer = (char*)malloc(length + 1);
            if (msgBuffer) {
                memcpy(msgBuffer, payload, length);
                msgBuffer[length] = '\0';
                _processMessage(msgBuffer);
                free(msgBuffer);
            } else {
                DEBUG_CENTRAL_PRINTLN("[CentralWS] Erreur allocation mémoire");
            }
            break;
        }
        
        case WStype_PING:
        case WStype_PONG:
        case WStype_ERROR:
        case WStype_BIN:
        case WStype_FRAGMENT_TEXT_START:
        case WStype_FRAGMENT_BIN_START:
        case WStype_FRAGMENT:
        case WStype_FRAGMENT_FIN:
            break;
    }
}

static void _processMessage(const char* json) {
    //DEBUG_CENTRAL_PRINTF("[CentralWS] Message reçu: %s\n", json);

    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, json);

    if (error) {
        DEBUG_CENTRAL_PRINTF("[CentralWS] Erreur JSON: %s\n", error.c_str());
        return;
    }

    JsonObject obj = doc.as<JsonObject>();
    const char* type = obj["type"] | "";
    
    MsgSchema::MessageType msgType = MsgSchema::getMessageType(type);
    
    switch (msgType) {

        case MsgSchema::MessageType::APPROVED: {
            _lastHeartbeatReceived = millis();  // Mise à jour watchdog
            String mac, name;
            uint32_t timestamp;
            if (MsgSchema::parseApproved(obj, mac, name, timestamp)) {
                DEBUG_CENTRAL_PRINTF("[CentralWS] Approbation reçue - name=%s, ts=%u\n", name.c_str(), timestamp);
                _isApproved = true;
                _registrationTime = 0;  // Annuler le timeout
                Discovery::markApproved();  // Passer en état CONNECTED_APPROVED
            }
            break;
        }

        case MsgSchema::MessageType::REJECTED: {
            _lastHeartbeatReceived = millis();  // Mise à jour watchdog
            String mac, name, reason;
            if (MsgSchema::parseRejected(obj, mac, name, reason)) {
                DEBUG_CENTRAL_PRINTF("[CentralWS] Rejet reçu - name=%s, raison=%s\n", name.c_str(), reason.c_str());
                _isApproved = false;
                _isBlacklisted = true;  // Traiter le rejet comme un blacklist
                _hasPendingStart = false;
                _hasPendingStop = false;
                _hasPendingSkip = false;
                _wsActive = false;  // Désactiver le WebSocket
                _serverUrl.clear();  // Effacer l'URL proprement
                _wsClient.disconnect();
                Discovery::resetToWaiting();
            }
            break;
        }

        case MsgSchema::MessageType::DISCONNECT: {
            _lastHeartbeatReceived = millis();  // Mise à jour watchdog
            DEBUG_CENTRAL_PRINT("[CentralWS] Message de déconnexion reçu : ");
            String mac;
            MsgSchema::DisconnectReason reason;
            if (MsgSchema::parseDisconnect(obj, mac, reason)) {
                switch (reason) {
                    case MsgSchema::DisconnectReason::MANUAL:
                        DEBUG_CENTRAL_PRINTLN("Déconnexion manuelle - repasse en mode Discovery");
                        break;
                        
                    case MsgSchema::DisconnectReason::NOT_APPROVED:
                        DEBUG_CENTRAL_PRINTLN("Déconnexion - non approuvé");
                        break;
                        
                    case MsgSchema::DisconnectReason::BLACKLISTED:
                        DEBUG_CENTRAL_PRINTLN("Déconnexion - blacklisté (permanent)");
                        _isBlacklisted = true;
                        break;
                        
                    case MsgSchema::DisconnectReason::REVOKED:
                        DEBUG_CENTRAL_PRINTLN("Déconnexion - approbation révoquée");
                        break;
                        
                    case MsgSchema::DisconnectReason::UNKNOWN:
                    default:
                        DEBUG_CENTRAL_PRINTLN("Déconnexion - raison inconnue");
                        break;
                }
                
                // Actions communes à toutes les déconnexions
                _isApproved = false;
                _wsActive = false;
                _serverUrl.clear();  // Effacer l'URL proprement
                _wsClient.disconnect();
                Discovery::resetToWaiting();
            }
            break;
        }

        case MsgSchema::MessageType::HEARTBEAT: {
            uint32_t now = millis();  // Cache millis() pour éviter double appel
            _lastHeartbeatReceived = now;
            uint32_t seq, ts;
            if (MsgSchema::parseHeartbeat(obj, seq, ts)) {
                String ack = MsgSchema::buildHbAck(WiFiManager::getName(), seq, now, ts);
                _wsClient.sendTXT(ack);
               // DEBUG_CENTRAL_PRINTLN("[CentralWS] Send -> Hb_ACK");
            } else {
                DEBUG_CENTRAL_PRINTLN("[CentralWS] Erreur parsing heartbeat");
            }
            break;
        }

        case MsgSchema::MessageType::COMMAND: {
            _lastHeartbeatReceived = millis();  // Mise à jour watchdog
            String cmdStr;
            uint32_t seq, ts;
            JsonVariantConst payload;
            
            if (!MsgSchema::parseCommand(obj, cmdStr, seq, ts, payload)) {
                DEBUG_CENTRAL_PRINTLN("[CentralWS] Erreur parsing commande");
                break;
            }
            
            // Vérification MAC - Ignorer la commande si elle n'est pas pour nous
            if (obj["mac"].is<const char*>()) {
                const char* targetMac = obj["mac"];
                String ourMac = WiFiManager::getMAC();
                if (strcmp(targetMac, ourMac.c_str()) != 0) {
                    DEBUG_CENTRAL_PRINTF("[CentralWS] Commande ignorée - MAC incorrect (attendu: %s, reçu: %s)\n", 
                                      ourMac.c_str(), targetMac);
                    break;  // Ignorer cette commande silencieusement
                }
            }
            
            DEBUG_CENTRAL_PRINTF("[CentralWS] Exécution commande: %s\n", cmdStr.c_str());
            
            MsgSchema::CommandType cmdType = MsgSchema::getCommandType(cmdStr.c_str());
            
            switch (cmdType) {

                case MsgSchema::CommandType::PREPARE: {
                    // Commande PREPARE - préparation synchronisée avec discipline
                    if (payload.is<JsonObjectConst>()) {
                        JsonObjectConst payloadObj = payload.as<JsonObjectConst>();
                        uint32_t targetTimestamp = payloadObj["timestamp"] | 0;
                        uint32_t tempsRouge = payloadObj["tempsRouge"] | 7000;
                        uint32_t tempsVert = payloadObj["tempsVert"] | 10000;
                        uint8_t repetitions = payloadObj["repetitions"] | 1;
                        uint32_t reloadTime = payloadObj["reloadTime"] | 30000;
                        
                        DEBUG_CENTRAL_PRINTF("[CentralWS] PREPARE - ts=%u R=%u V=%u Rep=%u Reload=%u\n",
                                          targetTimestamp, tempsRouge, tempsVert, repetitions, reloadTime);
                        
                        GameEngine::prepare(targetTimestamp, tempsRouge, tempsVert, repetitions, reloadTime);
                        
                        // Forcer la navigation des clients web vers la page Game
                        HTTPWebSocket::broadcastToWebClients("{\"type\":\"navigate\",\"url\":\"/Game.html\"}");
                    } else {
                        DEBUG_CENTRAL_PRINTLN("[CentralWS] PREPARE ignoré : payload manquant");
                    }
                    break;
                }

                case MsgSchema::CommandType::SET_LED: {
                    // Commande SET_LED - contrôle direct des LEDs
                    if (payload.is<JsonObjectConst>()) {
                        JsonObjectConst payloadObj = payload.as<JsonObjectConst>();
                        const char* mode = payloadObj["mode"] | "off";
                        
                        if (strcmp(mode, "red") == 0) {
                            HardwareController::setRed(GameEngine::getRedLevel());
                            HardwareController::setGreen(0);
                            HardwareController::notifyLedChange();
                            DEBUG_CENTRAL_PRINTLN("[CentralWS] SET_LED: mode RED");
                        } else if (strcmp(mode, "green") == 0) {
                            HardwareController::setRed(0);
                            HardwareController::setGreen(GameEngine::getGreenLevel());
                            HardwareController::notifyLedChange();
                            DEBUG_CENTRAL_PRINTLN("[CentralWS] SET_LED: mode GREEN");
                        } else if (strcmp(mode, "off") == 0) {
                            HardwareController::allOff();
                            HardwareController::notifyLedChange();
                            DEBUG_CENTRAL_PRINTLN("[CentralWS] SET_LED: mode OFF");
                        } else {
                            DEBUG_CENTRAL_PRINTF("[CentralWS] SET_LED: mode inconnu '%s'\n", mode);
                        }
                    } else {
                        DEBUG_CENTRAL_PRINTLN("[CentralWS] SET_LED ignoré : payload manquant");
                    }
                    break;
                }

                case MsgSchema::CommandType::START:{
                    bool startNow = true;

                    // Synchronisation temporelle sans blocage
                    if (payload.is<JsonObjectConst>()) {
                        JsonObjectConst payloadObj = payload.as<JsonObjectConst>();
                        if (!payloadObj["timestamp"].isNull()) {
                            uint32_t targetTime = payloadObj["timestamp"] | 0;
                            uint32_t now = millis();
                            int32_t deltaT = (int32_t)(targetTime - now);

                            // Toujours afficher le deltaT (positif = attente, négatif = retard)
                            DEBUG_CENTRAL_PRINTF("[CentralWS] START - deltaT=%dms (target=%u, now=%u)\n",
                                              deltaT, targetTime, now);

                            if (deltaT > 0) {
                                if (_hasPendingStop && _pendingStopAt == targetTime) {
                                    DEBUG_CENTRAL_PRINTF("[CentralWS] START ignoré - STOP prioritaire au même timestamp (t=%u)\n", targetTime);
                                    startNow = false;
                                    break;
                                }

                                if (_hasPendingStart) {
                                    DEBUG_CENTRAL_PRINTF("[CentralWS] START pending remplacé (ancien=%u, nouveau=%u)\n",
                                                      _pendingStartAt, targetTime);
                                }
                                _hasPendingStart = true;
                                _pendingStartAt = targetTime;
                                startNow = false;
                                DEBUG_CENTRAL_PRINTF("[CentralWS] START planifié pour t=%u\n", targetTime);
                            } else {
                                DEBUG_CENTRAL_PRINTLN("[CentralWS] START en retard - démarrage immédiat");
                            }
                        }
                    }

                    if (startNow) {
                        if (_hasPendingStart) {
                            DEBUG_CENTRAL_PRINTF("[CentralWS] START immédiat - annulation pending existant (target=%u)\n", _pendingStartAt);
                            _hasPendingStart = false;
                        }
                        DEBUG_CENTRAL_PRINTF("[CentralWS] START exécuté immédiatement à t=%u\n", millis());
                        GameEngine::start();
                    }
                    break;
                }   
                case MsgSchema::CommandType::STOP:{
                    bool stopNow = true;

                    if (payload.is<JsonObjectConst>()) {
                        JsonObjectConst payloadObj = payload.as<JsonObjectConst>();
                        if (!payloadObj["timestamp"].isNull()) {
                            uint32_t targetTime = payloadObj["timestamp"] | 0;
                            uint32_t now = millis();
                            int32_t deltaT = (int32_t)(targetTime - now);

                            DEBUG_CENTRAL_PRINTF("[CentralWS] STOP - deltaT=%dms (target=%u, now=%u)\n",
                                              deltaT, targetTime, now);

                            if (deltaT > 0) {
                                if (_hasPendingStop) {
                                    DEBUG_CENTRAL_PRINTF("[CentralWS] STOP pending remplacé (ancien=%u, nouveau=%u)\n",
                                                      _pendingStopAt, targetTime);
                                }
                                _hasPendingStop = true;
                                _pendingStopAt = targetTime;
                                stopNow = false;

                                if (_hasPendingStart && _pendingStartAt == targetTime) {
                                    DEBUG_CENTRAL_PRINTF("[CentralWS] STOP planifié - annulation START au même timestamp (t=%u)\n", targetTime);
                                    _hasPendingStart = false;
                                }
                                if (_hasPendingSkip && _pendingSkipAt == targetTime) {
                                    DEBUG_CENTRAL_PRINTF("[CentralWS] STOP planifié - annulation SKIP au même timestamp (t=%u)\n", targetTime);
                                    _hasPendingSkip = false;
                                }

                                DEBUG_CENTRAL_PRINTF("[CentralWS] STOP planifié pour t=%u\n", targetTime);
                            } else {
                                DEBUG_CENTRAL_PRINTLN("[CentralWS] STOP en retard - exécution immédiate");
                            }
                        }
                    }

                    if (stopNow) {
                        _executeStopNow("immédiat", millis());
                    }
                    break;
                }   
                case MsgSchema::CommandType::SKIP:{
                    bool skipNow = true;

                    if (payload.is<JsonObjectConst>()) {
                        JsonObjectConst payloadObj = payload.as<JsonObjectConst>();
                        if (!payloadObj["timestamp"].isNull()) {
                            uint32_t targetTime = payloadObj["timestamp"] | 0;
                            uint32_t now = millis();
                            int32_t deltaT = (int32_t)(targetTime - now);

                            DEBUG_CENTRAL_PRINTF("[CentralWS] SKIP - deltaT=%dms (target=%u, now=%u)\n",
                                              deltaT, targetTime, now);

                            if (deltaT > 0) {
                                if (_hasPendingStop && _pendingStopAt == targetTime) {
                                    DEBUG_CENTRAL_PRINTF("[CentralWS] SKIP ignoré - STOP prioritaire au même timestamp (t=%u)\n", targetTime);
                                    skipNow = false;
                                    break;
                                }

                                if (_hasPendingSkip) {
                                    DEBUG_CENTRAL_PRINTF("[CentralWS] SKIP pending remplacé (ancien=%u, nouveau=%u)\n",
                                                      _pendingSkipAt, targetTime);
                                }
                                _hasPendingSkip = true;
                                _pendingSkipAt = targetTime;
                                skipNow = false;
                                DEBUG_CENTRAL_PRINTF("[CentralWS] SKIP planifié pour t=%u\n", targetTime);
                            } else {
                                DEBUG_CENTRAL_PRINTLN("[CentralWS] SKIP en retard - exécution immédiate");
                            }
                        }
                    }

                    if (skipNow) {
                        _executeSkipNow("immédiat", millis());
                    }
                    break;
                }
                case MsgSchema::CommandType::RESET:{    
                    if (_hasPendingStart) {
                        DEBUG_CENTRAL_PRINTF("[CentralWS] RESET - annulation START pending (target=%u)\n", _pendingStartAt);
                        _hasPendingStart = false;
                    }
                    if (_hasPendingStop) {
                        DEBUG_CENTRAL_PRINTF("[CentralWS] RESET - annulation STOP pending (target=%u)\n", _pendingStopAt);
                        _hasPendingStop = false;
                    }
                    if (_hasPendingSkip) {
                        DEBUG_CENTRAL_PRINTF("[CentralWS] RESET - annulation SKIP pending (target=%u)\n", _pendingSkipAt);
                        _hasPendingSkip = false;
                    }
                    GameEngine::releaseCentralControl();
                    GameEngine::reset();
                    break;
                }   
                case MsgSchema::CommandType::DISCIPLINE:{
                    if (!obj["id"].isNull()) {
                        uint8_t id = obj["id"] | 0;
                        GameEngine::setDiscipline(id);
                    } else {
                        DEBUG_CENTRAL_PRINTLN("[CentralWS] Commande 'discipline' ignorée : paramètre 'id' manquant");
                    }
                    break;
                }   
                case MsgSchema::CommandType::OPTIONS:{
                    if (!obj["tempsRouge"].isNull() && !obj["tempsVert"].isNull() && !obj["repetitions"].isNull()) {
                        GameEngine::setCustomDiscipline(
                            obj["tempsRouge"] | 3000,
                            obj["tempsVert"] | 3000,
                            obj["repetitions"] | 1
                        );
                    } else {
                        DEBUG_CENTRAL_PRINTLN("[CentralWS] Commande 'options' ignorée : paramètres manquants");
                    }
                    break;
                }   
                case MsgSchema::CommandType::IDENTIFY:{
                    HardwareController::breatheGreen();
                    HardwareController::notifyLedChange();
                    DEBUG_CENTRAL_PRINTLN("[CentralWS] Commande IDENTIFY - démarrage effet breathing vert");
                    break;
                }
                case MsgSchema::CommandType::UNKNOWN:{
                    DEBUG_CENTRAL_PRINTF("[CentralWS] Commande inconnue: %s\n", cmdStr.c_str());
                    break;
                }
                default:{
                    DEBUG_CENTRAL_PRINTF("[CentralWS] Commande erreur: %s\n", cmdStr.c_str());
                    break;
                }
            }
            
            // Envoyer l'ACK
            String ack = MsgSchema::buildAck(WiFiManager::getName(), seq, millis());
            _wsClient.sendTXT(ack);
            DEBUG_CENTRAL_PRINTF("[CentralWS] Command ACK envoyé (cmd=%s, seq=%u)\n", cmdStr.c_str(), seq);
            break;
        }
        
        case MsgSchema::MessageType::STATE: {
            String name;
            const JsonObject* data = nullptr;
            if (MsgSchema::parseState(obj, name, &data)) {
                const char* version = (*data)["version"] | "inconnu";
                DEBUG_CENTRAL_PRINTF("[CentralWS] État reçu - Name: %s, Version: %s\n", name.c_str(), version);
                // TODO: Traiter l'état du centralisateur si nécessaire
            }
            break;
        }

        case MsgSchema::MessageType::EVENT: {
            String eventStr;
            const JsonObject* data = nullptr;
            if (MsgSchema::parseEvent(obj, eventStr, &data)) {
                MsgSchema::EventType eventType = MsgSchema::getEventType(eventStr.c_str());
                
                switch (eventType) {

                    case MsgSchema::EventType::CONNECTED: {
                        const char* deviceName = (*data)["name"] | "inconnu";
                        const char* deviceIP = (*data)["ip"] | "inconnu";
                        const char* deviceMAC = (*data)["mac"] | "inconnu";
                        DEBUG_CENTRAL_PRINTF("[CentralWS] Événement: Device connecté - %s (%s / %s)\n", 
                                         deviceName, deviceIP, deviceMAC);
                        break;
                    }
                    
                    case MsgSchema::EventType::DISCONNECTED: {
                        const char* deviceName = (*data)["name"] | "inconnu";
                        DEBUG_CENTRAL_PRINTF("[CentralWS] Événement: Device déconnecté - %s\n", deviceName);
                        break;
                    }
                    
                    case MsgSchema::EventType::STATUS_CHANGED: {
                        const char* deviceName = (*data)["name"] | "inconnu";
                        const char* deviceMAC = (*data)["mac"] | "inconnu";
                        const char* status = (*data)["status"] | "inconnu";
                        DEBUG_CENTRAL_PRINTF("[CentralWS] Événement: Status changé - %s (%s) -> %s\n", 
                                         deviceName, deviceMAC, status);
                        break;
                    }
                    
                    case MsgSchema::EventType::UNKNOWN:
                    default:
                        DEBUG_CENTRAL_PRINTF("[CentralWS] Événement inconnu: %s\n", eventStr.c_str());
                        break;
                }
            }
            break;
        }

        case MsgSchema::MessageType::UNKNOWN: {
            DEBUG_CENTRAL_PRINTF("[CentralWS] Type de message inconnu: %s\n", type);
            break;
        }
        
        default: {
            DEBUG_CENTRAL_PRINTF("[CentralWS] Type de message non géré: %s\n", type);
            break;
        }    
    }
}

}  // namespace CentralWebSocket
