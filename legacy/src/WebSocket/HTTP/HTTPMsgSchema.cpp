#include "HTTPMsgSchema.h"
#include "debug.h"
#include "../../GameEngine/GameEngine.h"
#include "../../GameEngine/Disciplines.h"

namespace HTTPMsgSchema {


MessageType getMessageType(const char* type) {
    if (strcmp(type, "web_hb_ack") == 0) return MessageType::WEB_HB_ACK;


    // WiFi messages
    if (strcmp(type, "wifi_scan_start") == 0) return MessageType::WIFI_SCAN_START;
    if (strcmp(type, "wifi_scan_results") == 0) return MessageType::WIFI_SCAN_RESULTS;
    if (strcmp(type, "wifi_get_config") == 0) return MessageType::WIFI_GET_CONFIG;
    if (strcmp(type, "wifi_save_config") == 0) return MessageType::WIFI_SAVE_CONFIG;
    // System messages
    if (strcmp(type, "system_reboot") == 0) return MessageType::SYSTEM_REBOOT;
    // UI / Theme
    if (strcmp(type, "theme_get") == 0) return MessageType::THEME_GET;
    if (strcmp(type, "theme_set") == 0) return MessageType::THEME_SET;
    // Game data
    if (strcmp(type, "get_disciplines") == 0) return MessageType::GET_DISCIPLINES;
    if (strcmp(type, "save_discipline") == 0) return MessageType::SAVE_DISCIPLINE;
    if (strcmp(type, "set_custom_discipline") == 0) return MessageType::SET_CUSTOM_DISCIPLINE;
    if (strcmp(type, "get_options") == 0) return MessageType::GET_OPTIONS;
    if (strcmp(type, "set_options") == 0) return MessageType::SET_OPTIONS;
    if (strcmp(type, "set_led") == 0) return MessageType::SET_LED;
    return MessageType::UNKNOWN;
}    

String buildResponse(const char* requestType, bool success, const char* message, const JsonObject* data, int requestId) {
    JsonDocument doc;
    doc["type"] = "response";
    if (requestId >= 0) {
        doc["request_id"] = requestId;
    }
    doc["request_type"] = requestType;
    doc["success"] = success;
    if (message) {
        doc["message"] = message;
    }
    if (data) {
        doc["data"] = *data;
    }
    String out;
    serializeJson(doc, out);
    return out;
}



String buildGameState(const JsonObject& state, const char* deviceName) {
    JsonDocument doc;
    
    // Copier tous les champs de l'état
    for (JsonPair p : state) {
        doc[p.key()] = p.value();
    }
    
    // Ajouter le nom du voyant
    doc["name"] = deviceName;
    
    String result;
    serializeJson(doc, result);
    return result;
}

String buildHeartbeat(uint32_t seq, uint32_t ts, const String& name, const String& ip, const String& mac, const String& version, const String& mode, uint32_t uptime, int8_t rssi, uint8_t batpct) {
    JsonDocument doc;
    doc["type"] = "web_hb";
    doc["seq"] = seq;
    doc["ts"] = ts;
    
    // Add system info
    JsonObject sysinfo = doc["sysinfo"].to<JsonObject>();
    sysinfo["name"] = name;
    sysinfo["ip"] = ip;
    sysinfo["mac"] = mac;
    sysinfo["version"] = version;
    sysinfo["mode"] = mode;
    sysinfo["uptime"] = uptime;
    sysinfo["rssi"] = rssi;
    sysinfo["batpct"] =batpct;
    
    String out;
    serializeJson(doc, out);
    return out;
}

bool parseHeartbeatAck(const JsonVariantConst& docVar, uint32_t& outSeq, uint32_t& outTsClient, uint32_t& outTsServer) {
    // Accepter int, unsigned int, long ou unsigned long pour les nombres
    bool seqIsNum = (docVar["seq"].is<int>() || docVar["seq"].is<unsigned int>() || 
                     docVar["seq"].is<long>() || docVar["seq"].is<unsigned long>());
    bool tsClientIsNum = (docVar["ts_client"].is<int>() || docVar["ts_client"].is<unsigned int>() || 
                          docVar["ts_client"].is<long>() || docVar["ts_client"].is<unsigned long>());
    
    if (!seqIsNum || !tsClientIsNum) return false;
    
    outSeq = docVar["seq"].as<uint32_t>();
    outTsClient = docVar["ts_client"].as<uint32_t>();
    
    bool tsServerIsNum = (docVar["ts_server"].is<int>() || docVar["ts_server"].is<unsigned int>() || 
                          docVar["ts_server"].is<long>() || docVar["ts_server"].is<unsigned long>());
    outTsServer = tsServerIsNum ? docVar["ts_server"].as<uint32_t>() : 0;
    
    return true;
}



CommandType getCommandType(const char* cmd) {
    if (strcmp(cmd, "RedLight") == 0) {
        return CommandType::RED_LIGHT;
    }
    if (strcmp(cmd, "GreenLight") == 0) {
        return CommandType::GREEN_LIGHT;
    }
    if (strcmp(cmd, "start") == 0) {
        return CommandType::START;
    }
    if (strcmp(cmd, "stop") == 0) {
        return CommandType::STOP;
    }
    if (strcmp(cmd, "skip") == 0) {
        return CommandType::SKIP;
    }
    if (strcmp(cmd, "reset") == 0) {
        return CommandType::RESET;
    }
    if (strcmp(cmd, "discipline") == 0) {
        return CommandType::DISCIPLINE;
    }
    if (strcmp(cmd, "options") == 0) {
        return CommandType::OPTIONS;
    }
    if (strcmp(cmd, "identify") == 0) {
        return CommandType::IDENTIFY;
    }
    return CommandType::UNKNOWN;
}

bool parseLedCommand(const JsonObject& obj, bool& hasPwm, uint8_t& pwm, bool& hasState, bool& stateOn) {
    hasPwm = false;
    hasState = false;
    pwm = 0;
    stateOn = false;
    
    // Vérifier le paramètre "pwm"
    if (!obj["pwm"].isNull()) {
        hasPwm = true;
        pwm = obj["pwm"] | 0;
        return true;
    }
    
    // Vérifier le paramètre "state"
    if (!obj["state"].isNull()) {
        const char* state = obj["state"] | "";
        if (strcmp(state, "on") == 0) {
            hasState = true;
            stateOn = true;
            return true;
        } 
        else if (strcmp(state, "off") == 0) {
            hasState = true;
            stateOn = false;
            return true;
        }
    }
    
    return false;
}

bool parseDisciplineCommand(const JsonObject& obj, uint8_t& id) {
    if (obj["id"].isNull()) {
        return false;
    }
    
    id = obj["id"] | 0;
    return true;
}

bool parseOptionsCommand(const JsonObject& obj, uint32_t& tempsRouge, uint32_t& tempsVert, uint8_t& repetitions) {
    if (obj["tempsRouge"].isNull() || obj["tempsVert"].isNull() || obj["repetitions"].isNull()) {
        return false;
    }
    
    tempsRouge = obj["tempsRouge"] | 3000;
    tempsVert = obj["tempsVert"] | 3000;
    repetitions = obj["repetitions"] | 1;
    
    return true;
}

String buildDisciplinesData() {
    JsonDocument doc;
    
    // Créer le tableau des disciplines
    JsonArray disciplines = doc["disciplines"].to<JsonArray>();
    
    for (uint8_t i = 0; i < DISCIPLINE_COUNT; i++) {
        JsonObject obj = disciplines.add<JsonObject>();
        obj["id"] = i;
        obj["name"] = DISCIPLINES[i].name;
        
        if (i == DISCIPLINE_COUNT - 1) {
            // Discipline custom - récupérer les valeurs runtime
            uint32_t tempsRouge, tempsVert;
            uint8_t repetitions;
            GameEngine::getCustomDiscipline(tempsRouge, tempsVert, repetitions);
            obj["tempsRouge"] = tempsRouge;
            obj["tempsVert"] = tempsVert;
            obj["repetitions"] = repetitions;
        } else {
            obj["tempsRouge"] = DISCIPLINES[i].tempsRouge;
            obj["tempsVert"] = DISCIPLINES[i].tempsVert;
            obj["repetitions"] = DISCIPLINES[i].repetitions;
        }
    }
    
    // Ajouter l'ID de la discipline active
    doc["activeDisciplineId"] = GameEngine::getCurrentDisciplineId();
    
    String result;
    serializeJson(doc, result);
    return result;
}

bool parseSaveDiscipline(const JsonObject& obj, uint8_t& id) {
    if (obj["id"].isNull()) {
        return false;
    }
    
    id = obj["id"] | 0;
    return true;
}

bool parseSetCustomDiscipline(const JsonObject& obj, uint32_t& tempsRouge, uint32_t& tempsVert, uint8_t& repetitions) {
    if (obj["tempsRouge"].isNull() || obj["tempsVert"].isNull() || obj["repetitions"].isNull()) {
        return false;
    }
    
    tempsRouge = obj["tempsRouge"] | 3000;
    tempsVert = obj["tempsVert"] | 3000;
    repetitions = obj["repetitions"] | 1;
    
    return true;
}

String buildOptionsData() {
    JsonDocument doc;
    
    doc["reloadTime"] = GameEngine::getReloadTime();  // En secondes
    doc["greenLevel"] = GameEngine::getGreenLevel();  // 0-255
    doc["redLevel"] = GameEngine::getRedLevel();      // 0-255
    
    String result;
    serializeJson(doc, result);
    return result;
}

bool parseSetOptions(const JsonObject& obj, uint8_t& reloadTime, uint8_t& greenLevel, uint8_t& redLevel) {
    bool hasAny = false;
    
    if (!obj["reloadTime"].isNull()) {
        reloadTime = obj["reloadTime"] | 7;
        hasAny = true;
    }
    
    if (!obj["greenLevel"].isNull()) {
        greenLevel = obj["greenLevel"] | 100;
        hasAny = true;
    }
    
    if (!obj["redLevel"].isNull()) {
        redLevel = obj["redLevel"] | 100;
        hasAny = true;
    }
    
    return hasAny;
}

bool parseSetLed(const JsonObject& obj, bool& hasRed, uint8_t& red, bool& hasGreen, uint8_t& green) {
    hasRed = false;
    hasGreen = false;
    
    if (!obj["red"].isNull()) {
        red = obj["red"] | 0;
        hasRed = true;
    }
    
    if (!obj["green"].isNull()) {
        green = obj["green"] | 0;
        hasGreen = true;
    }
    
    return hasRed || hasGreen;
}

}  // namespace HTTPMsgSchema
