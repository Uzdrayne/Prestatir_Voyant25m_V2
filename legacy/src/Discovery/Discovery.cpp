#include "Discovery.h"
#include "../WiFiManager/WiFiManager.h"
#include "debug.h"
#include <ArduinoJson.h>
#include <ESPAsyncWebServer.h>

namespace Discovery {

// Variables internes
static WiFiUDP _udp;
static State _state = State::WAITING_FOR_SERVER;
static String _wsUrl;
static uint32_t _lastBroadcastTime = 0;
static uint32_t _nextBroadcastDelay = BROADCAST_INTERVAL;
static char _packetBuffer[512];

// Calcule le prochain délai avec jitter aléatoire asymétrique
static uint32_t calculateNextDelay(bool isConnected = false) {
    uint32_t baseInterval = isConnected ? BROADCAST_INTERVAL_CONNECTED : BROADCAST_INTERVAL;
    uint32_t randomJitter = esp_random() % (JITTER_RANGE + 1);  // [0-6000]
    
    // Protection underflow: si baseInterval < JITTER_NEG, pas de jitter négatif
    if (baseInterval < JITTER_NEG) {
        return baseInterval + randomJitter;
    }
    
    // Jitter asymétrique: 5000 - 2000 + [0-6000] = [3000-9000]ms
    uint32_t totalDelay = baseInterval - JITTER_NEG + randomJitter;
    
   // DEBUG_DISCOVERY_PRINTF("[Discovery] Prochain broadcast dans %dms (base=%d, jitter=%d)\n", 
   //                        totalDelay, baseInterval, (int32_t)randomJitter - (int32_t)JITTER_NEG);
    return totalDelay;
}

// Envoie le paquet broadcast de découverte
static void sendBroadcast() {
    // Construire le paquet JSON
    JsonDocument doc;
    doc["type"] = "discover";
    doc["name"] = WiFiManager::getName();
    doc["ip"] = WiFiManager::getIP().toString();
    doc["port"] = 80;  // Port HTTP du voyant
    doc["version"] = WiFiManager::getVersion();
    doc["mac"] = WiFiManager::getMAC();
    doc["hardware"] = WiFiManager::getHardwareType();
    
    // Ajouter le statut et serveur connecté
    if (_state == State::CONNECTED_APPROVED) {
        doc["status"] = "not_available";
        if (_wsUrl.length() > 0) {
            // Extraire l'IP du serveur depuis ws://IP:PORT/path
            String serverIP = _wsUrl;
            if (serverIP.startsWith("ws://")) {
                serverIP = serverIP.substring(5);  // Enlever "ws://"
                int colonIdx = serverIP.indexOf(':');
                int slashIdx = serverIP.indexOf('/');
                if (colonIdx > 0) {
                    serverIP = serverIP.substring(0, colonIdx);
                } else if (slashIdx > 0) {
                    serverIP = serverIP.substring(0, slashIdx);
                }
                doc["server"] = serverIP;
            }
        }
    } else {
        doc["status"] = "available";
    }
    
    String packet;
    serializeJson(doc, packet);
    
    // Calculer l'adresse de broadcast depuis l'IP et le masque de sous-réseau
    IPAddress localIP = WiFi.localIP();
    IPAddress mask = WiFi.subnetMask();
    IPAddress broadcastIP;
    for (int i = 0; i < 4; ++i) {
        broadcastIP[i] = static_cast<uint8_t>((localIP[i] & mask[i]) | (~mask[i] & 0xFF));
    }
    
    _udp.beginPacket(broadcastIP, UDP_PORT);
    _udp.print(packet);
    _udp.endPacket();
    
    DEBUG_DISCOVERY_PRINTF("[Discovery] Broadcast envoyé à %s:%d\n", 
                  broadcastIP.toString().c_str(), UDP_PORT);
    
    // Calculer le prochain délai avec jitter (différent si connecté)
    _nextBroadcastDelay = calculateNextDelay(_state == State::CONNECTED_APPROVED);
}

// Vérifie si un ACK est reçu et met à jour l'état
static void checkForAck() {
    int packetSize = _udp.parsePacket();
    if (packetSize > 0) {
        DEBUG_DISCOVERY_PRINTF("[Discovery] UDP packet détecté, taille=%d\n", packetSize);
    }

    if (packetSize > 0 && packetSize < sizeof(_packetBuffer)) {
        int len = _udp.read(_packetBuffer, sizeof(_packetBuffer) - 1);
        if (len > 0) {
            _packetBuffer[len] = '\0';
            
            DEBUG_DISCOVERY_PRINTF("[Discovery] Paquet reçu de %s: %s\n", 
                          _udp.remoteIP().toString().c_str(), _packetBuffer);
            
            // Parser le JSON
            JsonDocument doc;
            DeserializationError error = deserializeJson(doc, _packetBuffer);
            
            if (!error) {
                const char* type = doc["type"] | "";
                
                if (strcmp(type, "ack") == 0) {
                    // ACK du maître reçu
                    const char* wsUrl = doc["ws_url"] | "";
                    if (strlen(wsUrl) > 0) {
                        // Ignorer si on a déjà cette URL
                        if (_state == State::SERVER_DISCOVERED && _wsUrl == wsUrl) {
                            DEBUG_DISCOVERY_PRINTLN("[Discovery] ACK ignoré (URL déjà connue)");
                            return;
                        }
                        
                        _wsUrl = wsUrl;
                        _state = State::SERVER_DISCOVERED;
                        
                        DEBUG_DISCOVERY_PRINTF("[Discovery] ACK reçu! WS URL: %s - État: SERVER_DISCOVERED\n", _wsUrl.c_str());
                    }
                }
            }
        }
    } else if (packetSize >= (int)sizeof(_packetBuffer)) {
        DEBUG_DISCOVERY_PRINTF("[Discovery] Paquet trop grand (%d bytes), ignoré\n", packetSize);
    }
}

void begin() {
    if (WiFiManager::isAPMode()) {
        DEBUG_DISCOVERY_PRINTLN("[Discovery] Mode AP - Découverte désactivée");
        return;
    }
    
    _state = State::WAITING_FOR_SERVER;
    _wsUrl = "";
    _nextBroadcastDelay = calculateNextDelay();
    
    if (ENABLE_UDP_DISCOVERY) {
        _udp.begin(UDP_PORT);
        DEBUG_DISCOVERY_PRINTF("[Discovery] UDP initialisé sur port %d\n", UDP_PORT);
    }
    
    DEBUG_DISCOVERY_PRINTF("[Discovery] Démarré (UDP=%d, mDNS=%d) - État: WAITING_FOR_SERVER\n", 
                          ENABLE_UDP_DISCOVERY, ENABLE_MDNS_DISCOVERY);
}

void update() {
    if (WiFiManager::isAPMode()) {
        return;  // Pas de découverte en mode AP
    }
    
    if (!WiFiManager::isConnected()) {
        return;  // Pas de WiFi
    }
    
    uint32_t now = millis();
    
    switch (_state) {
        case State::WAITING_FOR_SERVER:
            if (ENABLE_UDP_DISCOVERY) {
                // Envoyer broadcast périodiquement
                if (now - _lastBroadcastTime >= _nextBroadcastDelay) {
                    _lastBroadcastTime = now;
                    sendBroadcast();
                }
                // Vérifier si un ACK arrive
                checkForAck();
            }
            break;
            
        case State::SERVER_DISCOVERED:
            // Attente de connexion WebSocket - ne plus checker les ACK
            break;
            
        case State::CONNECTED_APPROVED:
            if (ENABLE_UDP_DISCOVERY) {
                // Connexion établie et approuvée - continuer broadcast lent pour signaler présence
                if (now - _lastBroadcastTime >= _nextBroadcastDelay) {
                    _lastBroadcastTime = now;
                    sendBroadcast();
                }
            }
            break;
    }
}

bool hasServer() {
    bool result = _state >= State::SERVER_DISCOVERED;
     return result;
}

const char* getWSUrl() {
    //DEBUG_DISCOVERY_PRINTF("[Discovery] getWSUrl()=%s (state=%d)\n", _wsUrl.c_str(), (int)_state);
    return _wsUrl.c_str();
}

void markApproved() {
    if (_state == State::SERVER_DISCOVERED) {
        _state = State::CONNECTED_APPROVED;
        DEBUG_DISCOVERY_PRINTLN("[Discovery] Connexion approuvée - État: CONNECTED_APPROVED");
        
        // Mettre à jour mDNS avec status not_available et IP serveur
        if (ENABLE_MDNS_DISCOVERY) {
            String serverIP = "";
            if (_wsUrl.startsWith("ws://")) {
                serverIP = _wsUrl.substring(5);
                int colonIdx = serverIP.indexOf(':');
                int slashIdx = serverIP.indexOf('/');
                if (colonIdx > 0) serverIP = serverIP.substring(0, colonIdx);
                else if (slashIdx > 0) serverIP = serverIP.substring(0, slashIdx);
            }
            WiFiManager::updateMDNS("not_available", serverIP.c_str());
        }
    }
}

void resetToWaiting() {
    _state = State::WAITING_FOR_SERVER;
    _wsUrl = "";  // Effacer l'URL pour forcer une vraie redécouverte
    // Réinitialiser le timing pour forcer un délai avant le prochain broadcast
    _lastBroadcastTime = millis();
    _nextBroadcastDelay = calculateNextDelay(false);  // Mode recherche (5s)
    
    // Vider le buffer UDP pour ignorer les ACK en attente
    while (_udp.parsePacket() > 0) {
        _udp.flush();
    }
    
    DEBUG_DISCOVERY_PRINTLN("[Discovery] Retour en mode recherche - État: WAITING_FOR_SERVER");
    
    // Mettre à jour mDNS avec status available
    if (ENABLE_MDNS_DISCOVERY) {
        WiFiManager::updateMDNS("available", "");
    }
}

void setServerUrl(const char* wsUrl) {
    // Ignorer si déjà connecté et approuvé
    if (_state == State::CONNECTED_APPROVED) {
        DEBUG_DISCOVERY_PRINTLN("[Discovery] Requête HTTP ignorée - déjà connecté");
        return;
    }
    
    if (strlen(wsUrl) > 0) {
        // Ignorer si on a déjà cette URL
        if (_state == State::SERVER_DISCOVERED && _wsUrl == wsUrl) {
            DEBUG_DISCOVERY_PRINTLN("[Discovery] URL ignorée (déjà connue)");
            return;
        }
        
        _wsUrl = wsUrl;
        _state = State::SERVER_DISCOVERED;
        
        DEBUG_DISCOVERY_PRINTF("[Discovery] URL définie via HTTP: %s - État: SERVER_DISCOVERED\n", _wsUrl.c_str());
    }
}

void setupHTTPHandler(AsyncWebServer* server) {
    server->on("/api/connect", HTTP_POST, [](AsyncWebServerRequest *request) {
        // Traité dans onBody
    }, NULL, [](AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) {
        JsonDocument doc;
        DeserializationError error = deserializeJson(doc, data, len);
        
        if (error) {
            request->send(400, "application/json", "{\"error\":\"Invalid JSON\"}");
            return;
        }
        
        const char* wsUrl = doc["ws_url"] | "";
        
        if (strlen(wsUrl) == 0) {
            request->send(400, "application/json", "{\"error\":\"Missing ws_url\"}");
            return;
        }
        
        // Mode STA uniquement
        if (WiFiManager::isAPMode()) {
            request->send(400, "application/json", "{\"error\":\"Not in STA mode\"}");
            return;
        }
        
        // Définir l'URL du serveur
        setServerUrl(wsUrl);
        DEBUG_DISCOVERY_PRINTF("[Discovery] Connexion HTTP demandée: %s\n", wsUrl);
        request->send(200, "application/json", "{\"success\":true,\"message\":\"Connecting to server\"}");
    });
    
    DEBUG_DISCOVERY_PRINTLN("[Discovery] Route HTTP /api/connect configurée");
}

}  // namespace Discovery
