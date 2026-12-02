#include "HTTPWebSocket.h"
#include "HTTPMsgSchema.h"
#include "../../WiFiManager/WiFiManager.h"
#include "../../GameEngine/GameEngine.h"
#include "../../GameEngine/Disciplines.h"
#include "../../HardwareController/HardwareController.h"
#include "debug.h"
#include <Arduino.h>
#include <Preferences.h>

namespace HTTPWebSocket {

// Serveur WebSocket
static AsyncWebSocket* _wsServer = nullptr;


// Heartbeat for web clients (browsers)
static const uint32_t HEARTBEAT_WEB_INTERVAL = 2000; // ms
static uint32_t _lastWebHeartbeat = 0;
static uint32_t _webHbSeq = 1;


// Prototype interne
static void _onEvent(AsyncWebSocket* server, AsyncWebSocketClient* client,
                     AwsEventType type, void* arg, uint8_t* data, size_t len);

void begin() {
    DEBUG_HTTP_PRINTLN("[HTTPWebSocket] Initialisation");
}

void update() {
    if (_wsServer) {
        _wsServer->cleanupClients();

        uint32_t now = millis();

        // Envoyer heartbeat web périodique (aux browsers)
        if (now - _lastWebHeartbeat >= HEARTBEAT_WEB_INTERVAL) {
            _lastWebHeartbeat = now;
            String name = WiFiManager::getName();
            String ip = WiFiManager::getIP().toString();
            String mac = WiFiManager::getMAC();
            String version = WiFiManager::getVersion();
            String mode = WiFiManager::isAPMode() ? "AP" : "STA";
            uint32_t uptime = millis() / 1000;
            int8_t rssi = WiFiManager::getRSSI();
            uint8_t batpct = HardwareController::getBatteryPercentage();
            String s = HTTPMsgSchema::buildHeartbeat(_webHbSeq++, now, name, ip, mac, version, mode, uptime, rssi, batpct);
            broadcastToWebClients(s);
        }
    }
}

void attachToServer(AsyncWebServer* server) {
    if (!_wsServer) {
        _wsServer = new AsyncWebSocket("/ws");
        _wsServer->onEvent(_onEvent);
        server->addHandler(_wsServer);
        DEBUG_HTTP_PRINTLN("[HTTPWebSocket] WebSocket attaché sur /ws");
    } else {
        DEBUG_HTTP_PRINTLN("[HTTPWebSocket] Serveur déjà attaché");
    }
}

bool hasClients() {
    return _wsServer && _wsServer->count() > 0;
}

uint8_t getClientCount() {
    return _wsServer ? _wsServer->count() : 0;
}

void sendState(const JsonObject& state) {
    if (!hasClients()) {
        return;
    }
    
    String json = HTTPMsgSchema::buildGameState(state, WiFiManager::getName());
    _wsServer->textAll(json);
    
    DEBUG_HTTP_PRINTF("[HTTPWebSocket] État envoyé à %d client(s)\n", _wsServer->count());
}

void broadcastToWebClients(const String& message) {
    if (!hasClients()) {
        return;
    }
    
    _wsServer->textAll(message);
    
    //DEBUG_HTTP_PRINTF("[HTTPWebSocket] Message broadcast à %d client(s) web: %s\n", 
     //                 _wsServer->count(), message.c_str());
}

// === Fonction interne ===

static void _onEvent(AsyncWebSocket* server, AsyncWebSocketClient* client,
                     AwsEventType type, void* arg, uint8_t* data, size_t len) {
    switch (type) {
        case WS_EVT_CONNECT: {
            DEBUG_HTTP_PRINTF("[HTTPWebSocket] Client #%u connected from %s\n", 
                          client->id(), client->remoteIP().toString().c_str());
            
            // Notify hardware that user is active (stops inactivity breathing)
            HardwareController::notifyLedChange();
            
            // Send current state to new client
            JsonDocument doc;
            JsonObject state = doc.to<JsonObject>();
            GameEngine::getStateJson(state);
            
            String json = HTTPMsgSchema::buildGameState(state, WiFiManager::getName());
            client->text(json);
            
            DEBUG_HTTP_PRINTLN("[HTTPWebSocket] Initial state sent to client");
            break;
        }
            
        case WS_EVT_DISCONNECT: {
            DEBUG_HTTP_PRINTF("[HTTPWebSocket] Client #%u disconnected\n", client->id());
            break;
        }   
        
        case WS_EVT_DATA: {
            AwsFrameInfo* info = (AwsFrameInfo*)arg;
            
            // Vérifier que c'est un message texte complet
            if (info->final && info->index == 0 && info->len == len && info->opcode == WS_TEXT) {
                // Copier dans un buffer statique pour éviter buffer overflow
                static char msgBuffer[512];
                if (len >= sizeof(msgBuffer)) {
                    DEBUG_HTTP_PRINTLN("[HTTPWebSocket] Message too long, ignored");
                    return;
                }
                memcpy(msgBuffer, data, len);
                msgBuffer[len] = '\0';

                // Parser le JSON
                JsonDocument doc;
                DeserializationError error = deserializeJson(doc, msgBuffer);
                
                if (error) {
                    DEBUG_HTTP_PRINTF("[HTTPWebSocket] JSON parse error: %s\n", error.c_str());
                    return;
                }
                
                JsonObject obj = doc.as<JsonObject>();
                
                // Vérifier si c'est un web_hb_ack (réponse au heartbeat)
                const char* type = obj["type"] | "";

                HTTPMsgSchema::MessageType msgType = HTTPMsgSchema::getMessageType(type);
                
                // Extraire request_id s'il existe
                int requestId = doc["request_id"].is<int>() ? doc["request_id"].as<int>() : -1;

                switch (msgType) {

                    // ============ Heartbeat Acknowledgment ============

                    case HTTPMsgSchema::MessageType::WEB_HB_ACK: {
                        uint32_t seq, tsClient, tsServer;
                        if (!HTTPMsgSchema::parseHeartbeatAck(doc.as<JsonVariantConst>(), seq, tsClient, tsServer)) {
                            DEBUG_HTTP_PRINTLN("[WS_Web] web_hb_ack invalid or missing fields");
                            return;
                        }
                        
                        break;
                    }

                    // ============ WiFi Configuration Handlers ============
                    
                    case HTTPMsgSchema::MessageType::WIFI_SCAN_START: {
                        DEBUG_HTTP_PRINTLN("[HTTPWebSocket] WiFi scan started");
                        WiFiManager::startScan();
                        String resp = HTTPMsgSchema::buildResponse("wifi_scan_start", true, "Scan started", nullptr, requestId);
                        client->text(resp);
                        break;
                    }
            
                    case HTTPMsgSchema::MessageType::WIFI_SCAN_RESULTS: {
                        String results = WiFiManager::getScanResults();
                        
                        JsonDocument responseDoc;
                        if (results == "WAITING") {
                            responseDoc["status"] = "waiting";
                            responseDoc["networks"] = JsonArray();
                        } else if (results == "NOT_STARTED") {
                            responseDoc["status"] = "not_started";
                            responseDoc["networks"] = JsonArray();
                        } else {
                            // results is a JSON array of networks
                            responseDoc["status"] = "complete";
                            JsonDocument networksDoc;
                            deserializeJson(networksDoc, results);
                            responseDoc["networks"] = networksDoc.as<JsonArray>();
                        }
                        
                        JsonObject dataObj = responseDoc.as<JsonObject>();
                        String resp = HTTPMsgSchema::buildResponse("wifi_scan_results", true, nullptr, &dataObj, requestId);
                        client->text(resp);
                        DEBUG_HTTP_PRINTF("[WS_Web] WiFi scan results: %s\n", results.substring(0, 50).c_str());
                        break;
                    }
            
                    case HTTPMsgSchema::MessageType::WIFI_GET_CONFIG: {
                        JsonDocument responseDoc;
                        responseDoc["mode"] = WiFiManager::isAPMode() ? "AP" : "STA";
                        responseDoc["sta_ssid"] = WiFiManager::getSTASSID();
                        responseDoc["sta_pass_length"] = WiFiManager::getSTAPasswordLength();
                        responseDoc["name"] = WiFiManager::getName();
                        responseDoc["defaultname"] = WiFiManager::generateDefaultName();
                        responseDoc["ip"] = WiFiManager::getIP().toString();
                        responseDoc["mac"] = WiFiManager::getMAC();
                        responseDoc["version"] = WiFiManager::getVersion();
                        responseDoc["connected"] = WiFiManager::isConnected();
                        responseDoc["rssi"] = WiFiManager::getRSSI();
                        
                        JsonObject dataObj = responseDoc.as<JsonObject>();
                        String resp = HTTPMsgSchema::buildResponse("wifi_get_config", true, nullptr, &dataObj, requestId);
                        client->text(resp);
                        DEBUG_HTTP_PRINTLN("[WS_Web] WiFi config sent");
                        break;
                    }
            
                    case HTTPMsgSchema::MessageType::WIFI_SAVE_CONFIG: {
                        // Parse name and/or credentials from request
                        bool saved = false;
                        String message = "";
                        
                        if (doc["name"].is<const char*>()) {
                            String name = doc["name"].as<String>();
                            if (name.length() > 0) {
                                WiFiManager::saveName(name);
                                message += "Name saved. ";
                                saved = true;
                                DEBUG_HTTP_PRINTF("[WS_Web] WiFi name saved: %s\n", name.c_str());
                            }
                        }
                
                        if (doc["ssid"].is<const char*>()) {
                            String ssid = doc["ssid"].as<String>();
                            String password = doc["password"].is<const char*>() ? doc["password"].as<String>() : "";
                            if (ssid.length() > 0) {
                                WiFiManager::saveSTACredentials(ssid, password);
                                message += "Credentials saved. ";
                                saved = true;
                                DEBUG_HTTP_PRINTF("[WS_Web] WiFi credentials saved: SSID=%s\n", ssid.c_str());
                            }
                        }
                    
                        if (saved) {
                            message += "Reboot to apply changes.";
                            String resp = HTTPMsgSchema::buildResponse("wifi_save_config", true, message.c_str(), nullptr, requestId);
                            client->text(resp);
                        } else {
                            String resp = HTTPMsgSchema::buildResponse("wifi_save_config", false, "No valid configuration provided", nullptr, requestId);
                            client->text(resp);
                        }
                        break;
                    }
                
                    case HTTPMsgSchema::MessageType::SYSTEM_REBOOT: {
                        DEBUG_HTTP_PRINTLN("[WS_Web] System reboot requested");
                        // Send response before rebooting
                        String resp = HTTPMsgSchema::buildResponse("system_reboot", true, "Rebooting in 1 second...", nullptr, requestId);
                        client->text(resp);
                        // Schedule reboot after a short delay to allow message to be sent
                        delay(100); // Let the message be sent
                        ESP.restart();
                        break;
                    }


                    // ============ UI / THEME ============
                    case HTTPMsgSchema::MessageType::THEME_GET: {
                        DEBUG_HTTP_PRINTLN("[HTTPWebSocket] Theme get requested");

                        Preferences prefs;
                        prefs.begin("ui", true); // read-only
                        String theme = prefs.getString("theme", "dark");
                        prefs.end();

                        JsonDocument dataDoc;
                        JsonObject dataObj = dataDoc.to<JsonObject>();
                        dataObj["theme"] = theme;

                        String resp = HTTPMsgSchema::buildResponse("theme_get", true, nullptr, &dataObj, requestId);
                        client->text(resp);
                        DEBUG_HTTP_PRINTF("[HTTPWebSocket] Theme sent: %s\n", theme.c_str());
                        break;
                    }

                    case HTTPMsgSchema::MessageType::THEME_SET: {
                        DEBUG_HTTP_PRINTLN("[HTTPWebSocket] Theme set requested");

                        const char* theme = obj["theme"] | "dark";
                        if (strcmp(theme, "dark") != 0 && strcmp(theme, "light") != 0) {
                            String resp = HTTPMsgSchema::buildResponse("theme_set", false, "Invalid theme value", nullptr, requestId);
                            client->text(resp);
                            break;
                        }

                        Preferences prefs;
                        prefs.begin("ui", false); // read-write
                        prefs.putString("theme", theme);
                        prefs.end();

                        JsonDocument dataDoc;
                        JsonObject dataObj = dataDoc.to<JsonObject>();
                        dataObj["theme"] = theme;

                        String resp = HTTPMsgSchema::buildResponse("theme_set", true, "Theme saved", &dataObj, requestId);
                        client->text(resp);
                        DEBUG_HTTP_PRINTF("[HTTPWebSocket] Theme saved: %s\n", theme);
                        break;
                    }


                    // ============ Disciplines ============
                    case HTTPMsgSchema::MessageType::GET_DISCIPLINES: {
                        DEBUG_HTTP_PRINTLN("[HTTPWebSocket] Get disciplines requested");
                        String disciplinesData = HTTPMsgSchema::buildDisciplinesData();
                        
                        // Parser le JSON pour l'inclure dans la réponse
                        JsonDocument dataDoc;
                        deserializeJson(dataDoc, disciplinesData);
                        JsonObject dataObj = dataDoc.as<JsonObject>();
                        
                        String resp = HTTPMsgSchema::buildResponse("get_disciplines", true, nullptr, &dataObj, requestId);
                        client->text(resp);
                        DEBUG_HTTP_PRINTLN("[HTTPWebSocket] Disciplines data sent");
                        break;
                    }

                    case HTTPMsgSchema::MessageType::SAVE_DISCIPLINE: {
                        DEBUG_HTTP_PRINTLN("[HTTPWebSocket] Save discipline requested");
                        
                        uint8_t id;
                        if (!HTTPMsgSchema::parseSaveDiscipline(obj, id)) {
                            String resp = HTTPMsgSchema::buildResponse("save_discipline", false, "Missing or invalid 'id' parameter", nullptr, requestId);
                            client->text(resp);
                            break;
                        }
                        
                        if (id >= DISCIPLINE_COUNT) {
                            String resp = HTTPMsgSchema::buildResponse("save_discipline", false, "Invalid discipline ID", nullptr, requestId);
                            client->text(resp);
                            break;
                        }
                        
                        // Sélectionner ET sauvegarder dans NVS
                        if (GameEngine::isCentralControlled()) {
                            String resp = HTTPMsgSchema::buildResponse("save_discipline", false, "Verrouillé par centralisateur", nullptr, requestId);
                            client->text(resp);
                            DEBUG_HTTP_PRINTLN("[HTTPWebSocket] save_discipline bloqué - mode centralisateur actif");
                            break;
                        }
                        
                        GameEngine::setDiscipline(id);
                        GameEngine::saveDiscipline();
                        
                        String resp = HTTPMsgSchema::buildResponse("save_discipline", true, "Discipline saved to NVS", nullptr, requestId);
                        client->text(resp);
                        DEBUG_HTTP_PRINTF("[HTTPWebSocket] Discipline %d saved to NVS\n", id);
                        break;
                    }

                    case HTTPMsgSchema::MessageType::SET_CUSTOM_DISCIPLINE: {
                        DEBUG_HTTP_PRINTLN("[HTTPWebSocket] Set custom discipline requested");
                        
                        uint32_t tempsRouge, tempsVert;
                        uint8_t repetitions;
                        
                        if (!HTTPMsgSchema::parseSetCustomDiscipline(obj, tempsRouge, tempsVert, repetitions)) {
                            String resp = HTTPMsgSchema::buildResponse("set_custom_discipline", false, "Missing or invalid parameters", nullptr, requestId);
                            client->text(resp);
                            break;
                        }
                        
                        // Sauvegarder la discipline personnalisée (sauvegarde automatiquement dans NVS)
                        if (GameEngine::isCentralControlled()) {
                            String resp = HTTPMsgSchema::buildResponse("set_custom_discipline", false, "Verrouillé par centralisateur", nullptr, requestId);
                            client->text(resp);
                            DEBUG_HTTP_PRINTLN("[HTTPWebSocket] set_custom_discipline bloqué - mode centralisateur actif");
                            break;
                        }
                        
                        GameEngine::setCustomDiscipline(tempsRouge, tempsVert, repetitions);
                        
                        String resp = HTTPMsgSchema::buildResponse("set_custom_discipline", true, "Custom discipline saved", nullptr, requestId);
                        client->text(resp);
                        DEBUG_HTTP_PRINTF("[HTTPWebSocket] Custom discipline saved: R=%lu V=%lu Rep=%d\n", tempsRouge, tempsVert, repetitions);
                        break;
                    }

                    case HTTPMsgSchema::MessageType::GET_OPTIONS: {
                        DEBUG_HTTP_PRINTLN("[HTTPWebSocket] Get options requested");
                        String optionsData = HTTPMsgSchema::buildOptionsData();
                        
                        // Parser le JSON pour l'inclure dans la réponse
                        JsonDocument dataDoc;
                        deserializeJson(dataDoc, optionsData);
                        JsonObject dataObj = dataDoc.as<JsonObject>();
                        
                        String resp = HTTPMsgSchema::buildResponse("get_options", true, nullptr, &dataObj, requestId);
                        client->text(resp);
                        DEBUG_HTTP_PRINTLN("[HTTPWebSocket] Options data sent");
                        break;
                    }

                    case HTTPMsgSchema::MessageType::SET_OPTIONS: {
                        DEBUG_HTTP_PRINTLN("[HTTPWebSocket] Set options requested");
                        
                        uint8_t reloadTime, greenLevel, redLevel;
                        
                        if (!HTTPMsgSchema::parseSetOptions(obj, reloadTime, greenLevel, redLevel)) {
                            String resp = HTTPMsgSchema::buildResponse("set_options", false, "No valid parameters provided", nullptr, requestId);
                            client->text(resp);
                            break;
                        }
                        
                        // Mettre à jour les options présentes
                        if (!obj["reloadTime"].isNull()) GameEngine::setReloadTime(reloadTime);
                        if (!obj["greenLevel"].isNull()) GameEngine::setGreenLevel(greenLevel);
                        if (!obj["redLevel"].isNull()) GameEngine::setRedLevel(redLevel);
                        
                        // Sauvegarder dans NVS
                        GameEngine::saveOptions();
                        
                        String resp = HTTPMsgSchema::buildResponse("set_options", true, "Options saved", nullptr, requestId);
                        client->text(resp);
                        DEBUG_HTTP_PRINTF("[HTTPWebSocket] Options saved: reload=%d green=%d red=%d\n", reloadTime, greenLevel, redLevel);
                        break;
                    }

                    case HTTPMsgSchema::MessageType::SET_LED: {
                        bool hasRed, hasGreen;
                        uint8_t red, green;
                        
                        if (!HTTPMsgSchema::parseSetLed(obj, hasRed, red, hasGreen, green)) {
                            String resp = HTTPMsgSchema::buildResponse("set_led", false, "No LED values provided", nullptr, requestId);
                            client->text(resp);
                            break;
                        }
                        
                        // Contrôler les LEDs avec SOURCE_MANUAL (priorité)
                        if (hasRed) {
                            HardwareController::setRed(red, HardwareController::SOURCE_MANUAL);
                            DEBUG_HTTP_PRINTF("[HTTPWebSocket] LED Red: %d (MANUAL)\n", red);
                        }
                        if (hasGreen) {
                            HardwareController::setGreen(green, HardwareController::SOURCE_MANUAL);
                            DEBUG_HTTP_PRINTF("[HTTPWebSocket] LED Green: %d (MANUAL)\n", green);
                        }
                        
                        String resp = HTTPMsgSchema::buildResponse("set_led", true, "LEDs updated", nullptr, requestId);
                        client->text(resp);
                        break;
                    }
                    
                    case HTTPMsgSchema::MessageType::UNKNOWN:
                    default: {
                        // Ne pas logger ici: tenter d'abord le fallback via "cmd".
                        // Le log d'erreur ne sera émis que si le fallback échoue aussi.
                        break;
                    }

                }

                // Notify activity for non-read-only messages
                // This stops inactivity breathing on any user action (except reads and heartbeat)
                if (msgType != HTTPMsgSchema::MessageType::UNKNOWN &&
                    msgType != HTTPMsgSchema::MessageType::WEB_HB_ACK &&
                    msgType != HTTPMsgSchema::MessageType::GET_DISCIPLINES &&
                    msgType != HTTPMsgSchema::MessageType::GET_OPTIONS &&
                    msgType != HTTPMsgSchema::MessageType::WIFI_GET_CONFIG &&
                    msgType != HTTPMsgSchema::MessageType::THEME_GET) {
                    HardwareController::notifyLedChange();
                }

                // Si le message a été traité, ne pas continuer
                if (msgType != HTTPMsgSchema::MessageType::UNKNOWN) {
                    break;  // Sortir du case WS_EVT_DATA
                }

                // Sinon, traiter comme une commande
                const char* cmd = obj["cmd"] | "";
                
                DEBUG_HTTP_PRINTF("[HTTPWebSocket] Exécution commande: %s\n", cmd);
                
                // Dispatcher les commandes via switch-case
                HTTPMsgSchema::CommandType cmdType = HTTPMsgSchema::getCommandType(cmd);
                
                switch (cmdType) {
                    case HTTPMsgSchema::CommandType::RED_LIGHT: {
                        bool hasPwm, hasState, stateOn;
                        uint8_t pwm;
                        
                        if (HTTPMsgSchema::parseLedCommand(obj, hasPwm, pwm, hasState, stateOn)) {
                            if (hasPwm) {
                                HardwareController::setRed(pwm);
                                DEBUG_HTTP_PRINTF("[HTTPWebSocket] LED Red PWM=%d\n", pwm);
                            } 
                            else if (hasState) {
                                HardwareController::setRed(stateOn ? 255 : 0);
                                DEBUG_HTTP_PRINTF("[HTTPWebSocket] LED Red %s\n", stateOn ? "ON" : "OFF");
                            }
                        }
                        break;
                    }
                    
                    case HTTPMsgSchema::CommandType::GREEN_LIGHT: {
                        bool hasPwm, hasState, stateOn;
                        uint8_t pwm;
                        
                        if (HTTPMsgSchema::parseLedCommand(obj, hasPwm, pwm, hasState, stateOn)) {
                            if (hasPwm) {
                                HardwareController::setGreen(pwm);
                                DEBUG_HTTP_PRINTF("[HTTPWebSocket] LED Green PWM=%d\n", pwm);
                            } 
                            else if (hasState) {
                                HardwareController::setGreen(stateOn ? 255 : 0);
                                DEBUG_HTTP_PRINTF("[HTTPWebSocket] LED Green %s\n", stateOn ? "ON" : "OFF");
                            }
                        }
                        break;
                    }
                    
                    case HTTPMsgSchema::CommandType::START: {
                        if (GameEngine::isCentralControlled()) {
                            DEBUG_HTTP_PRINTLN("[HTTPWebSocket] START bloqué - mode centralisateur actif");
                            // Ne pas envoyer de réponse pour les commandes (pas de requestId)
                            break;
                        }
                        GameEngine::start();
                        break;
                    }
                    
                    case HTTPMsgSchema::CommandType::STOP: {
                        if (GameEngine::isCentralControlled()) {
                            DEBUG_HTTP_PRINTLN("[HTTPWebSocket] STOP bloqué - mode centralisateur actif");
                            break;
                        }
                        GameEngine::stop();
                        break;
                    }
                    
                    case HTTPMsgSchema::CommandType::SKIP: {
                        if (GameEngine::isCentralControlled()) {
                            DEBUG_HTTP_PRINTLN("[HTTPWebSocket] SKIP bloqué - mode centralisateur actif");
                            break;
                        }
                        GameEngine::skipReloadTime();
                        break;
                    }
                    
                    case HTTPMsgSchema::CommandType::RESET: {
                        if (GameEngine::isCentralControlled()) {
                            DEBUG_HTTP_PRINTLN("[HTTPWebSocket] RESET bloqué - mode centralisateur actif");
                            break;
                        }
                        GameEngine::reset();
                        break;
                    }
                    
                    case HTTPMsgSchema::CommandType::DISCIPLINE: {
                        if (GameEngine::isCentralControlled()) {
                            DEBUG_HTTP_PRINTLN("[HTTPWebSocket] DISCIPLINE bloqué - mode centralisateur actif");
                            break;
                        }
                        
                        uint8_t id;
                        if (HTTPMsgSchema::parseDisciplineCommand(obj, id)) {
                            GameEngine::setDiscipline(id);
                        } else {
                            DEBUG_HTTP_PRINTLN("[HTTPWebSocket] Commande 'discipline' ignorée : paramètre 'id' manquant");
                        }
                        break;
                    }
                    
                    case HTTPMsgSchema::CommandType::OPTIONS: {
                        if (GameEngine::isCentralControlled()) {
                            DEBUG_HTTP_PRINTLN("[HTTPWebSocket] OPTIONS bloqué - mode centralisateur actif");
                            break;
                        }
                        
                        uint32_t tempsRouge, tempsVert;
                        uint8_t repetitions;
                        
                        if (HTTPMsgSchema::parseOptionsCommand(obj, tempsRouge, tempsVert, repetitions)) {
                            GameEngine::setCustomDiscipline(tempsRouge, tempsVert, repetitions);
                        } else {
                            DEBUG_HTTP_PRINTLN("[HTTPWebSocket] Commande 'options' ignorée : paramètres manquants");
                        }
                        break;
                    }
                    
                    case HTTPMsgSchema::CommandType::IDENTIFY: {
                        HardwareController::breatheGreen();
                        DEBUG_HTTP_PRINTLN("[HTTPWebSocket] Commande IDENTIFY - démarrage effet breathing vert");
                        break;
                    }
                    
                    case HTTPMsgSchema::CommandType::UNKNOWN:
                    default: {
                        DEBUG_HTTP_PRINTF("[WS_Web] Message non reconnu (client=%u, type='%s', cmd='%s', raw=%s)\n",
                                          client->id(), type, cmd, msgBuffer);
                        String responseType;
                        if (strlen(type) > 0) {
                            responseType = type;
                        } else if (strlen(cmd) > 0) {
                            responseType = cmd;
                        } else {
                            responseType = "unknown";
                        }
                        String resp = HTTPMsgSchema::buildResponse(responseType.c_str(), false, "Message not recognized", nullptr, requestId);
                        client->text(resp);
                        break;
                    }
                }

            }
            break;
        }
            
        case WS_EVT_ERROR:{
            DEBUG_HTTP_PRINTF("[HTTPWebSocket] Erreur client #%u\n", client->id());
            break;
        }    
        case WS_EVT_PONG:{
            // Ignore
            break;
        }
    }
}

}  // namespace HTTPWebSocket
