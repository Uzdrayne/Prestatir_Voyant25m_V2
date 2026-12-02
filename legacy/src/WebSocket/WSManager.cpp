#include "WSManager.h"
#include "debug.h"
#include "HTTP/HTTPWebSocket.h"
#include "CentralWebSocket/CentralWebSocket.h"
#include "../WiFiManager/WiFiManager.h"
#include <ESPAsyncWebServer.h>

namespace WSManager {

    
/*
void begin() {
    DEBUG_CENTRAL_PRINTLN("[WSManager] Initialisation façade WebSocket");
    
    if (WiFiManager::isAPMode()) {
        HTTPWebSocket::begin();
        DEBUG_CENTRAL_PRINTLN("[WSManager] Mode AP - HTTPWebSocket initialisé");
    } else {
        CentralWebSocket::begin();
        DEBUG_CENTRAL_PRINTLN("[WSManager] Mode STA - CentralWebSocket initialisé");
    }
}

void update() {
    if (WiFiManager::isAPMode()) {
        HTTPWebSocket::update();
    } else {
        CentralWebSocket::update();
    }
}

void attachToServer(AsyncWebServer* server) {
    if (WiFiManager::isAPMode()) {
        HTTPWebSocket::attachToServer(server);
        DEBUG_CENTRAL_PRINTLN("[WSManager] HTTPWebSocket attaché au serveur web");
    }
}
*/

void begin() {
    HTTPWebSocket::begin();  // Toujours init
    if (!WiFiManager::isAPMode()) {
        CentralWebSocket::begin();  // + client en mode STA
    }
}

void update() {
    HTTPWebSocket::update();  // Toujours update
    if (!WiFiManager::isAPMode()) {
        CentralWebSocket::update();  // + client en mode STA
    }
}

void attachToServer(AsyncWebServer* server) {
    HTTPWebSocket::attachToServer(server);
    DEBUG_CENTRAL_PRINTLN("[WSManager] HTTPWebSocket attaché au serveur web");
}

bool isConnected() {
    if (WiFiManager::isAPMode()) {
        return HTTPWebSocket::hasClients();
    }
    return CentralWebSocket::isConnected();
}

void sendState(const JsonObject& state) {
    // Toujours envoyer aux clients web locaux
    HTTPWebSocket::sendState(state);
    
    // En mode STA, envoyer aussi au centralisateur
    if (!WiFiManager::isAPMode()) {
        CentralWebSocket::sendState(state);
    }
}

void connectToServer(const char* url) {
    if (!WiFiManager::isAPMode()) {
        CentralWebSocket::connectToServer(url);
    } else {
        DEBUG_CENTRAL_PRINTLN("[WSManager] connectToServer() ignoré en mode AP");
    }
}

uint8_t getClientCount() {
    if (WiFiManager::isAPMode()) {
        return HTTPWebSocket::getClientCount();
    }
    return 0;
}



}  // namespace WSManager

// Déclaration externe pour l'attachement au serveur (compatibilité)
extern void WSManager_attachToServer(AsyncWebServer* server);
void WSManager_attachToServer(AsyncWebServer* server) {
    WSManager::attachToServer(server);
}
