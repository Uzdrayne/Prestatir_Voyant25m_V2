#include "CentralMsgSchema.h"
#include "debug.h"

namespace MsgSchema {

// === Mapping Functions ===

MessageType getMessageType(const char* type) {
    if (strcmp(type, "approved") == 0) return MessageType::APPROVED;
    if (strcmp(type, "rejected") == 0) return MessageType::REJECTED;
    if (strcmp(type, "disconnect") == 0) return MessageType::DISCONNECT;
    if (strcmp(type, "state") == 0) return MessageType::STATE;
    if (strcmp(type, "event") == 0) return MessageType::EVENT;
    if (strcmp(type, "hb") == 0) return MessageType::HEARTBEAT;
    if (strcmp(type, "cmd") == 0) return MessageType::COMMAND;
    return MessageType::UNKNOWN;
}

EventType getEventType(const char* event) {
    if (strcmp(event, "connected") == 0) return EventType::CONNECTED;
    if (strcmp(event, "disconnected") == 0) return EventType::DISCONNECTED;
    if (strcmp(event, "status_changed") == 0) return EventType::STATUS_CHANGED;
    return EventType::UNKNOWN;
}

CommandType getCommandType(const char* cmd) {
    if (strcmp(cmd, "prepare") == 0) return CommandType::PREPARE;
    if (strcmp(cmd, "start") == 0) return CommandType::START;
    if (strcmp(cmd, "stop") == 0) return CommandType::STOP;
    if (strcmp(cmd, "skip") == 0) return CommandType::SKIP;
    if (strcmp(cmd, "reset") == 0) return CommandType::RESET;
    if (strcmp(cmd, "discipline") == 0) return CommandType::DISCIPLINE;
    if (strcmp(cmd, "options") == 0) return CommandType::OPTIONS;
    if (strcmp(cmd, "identify") == 0) return CommandType::IDENTIFY;
    if (strcmp(cmd, "set_led") == 0) return CommandType::SET_LED;
    return CommandType::UNKNOWN;
}

// === Build Functions ===

String buildCommand(const char* cmd, uint32_t seq, uint32_t ts, const char* payloadJson) {
    JsonDocument doc;
    doc["type"] = "cmd";
    doc["cmd"] = cmd;
    doc["seq"] = seq;
    doc["ts"] = ts;
    if (payloadJson && strlen(payloadJson) > 0) {
        // try to parse payloadJson into a nested object; if fail, store as string
        JsonDocument payloadDoc;
        DeserializationError err = deserializeJson(payloadDoc, payloadJson);
        if (!err) {
            doc["payload"] = payloadDoc.as<JsonObject>();
        } else {
            doc["payload"] = payloadJson;
        }
    }
    String out;
    serializeJson(doc, out);
    return out;
}

String buildRegister(const char* name, const char* mac, const char* version, const char* hardware) {
    JsonDocument doc;
    doc["type"] = "register";
    doc["name"] = name;
    doc["mac"] = mac;
    doc["version"] = version;
    doc["hardware"] = hardware;
    String out;
    serializeJson(doc, out);
    return out;
}

String buildAck(const char* name, uint32_t seq, uint32_t ts) {
    JsonDocument d;
    d["type"] = "ack";
    d["name"] = name;
    d["seq"] = seq;
    if (ts != 0) d["ts"] = ts;
    String out;
    serializeJson(d, out);
    return out;
}

String buildHbAck(const char* name, uint32_t seq, uint32_t ts_client, uint32_t ts_server) {
    JsonDocument d;
    d["type"] = "hb_ack";
    d["name"] = name;
    d["seq"] = seq;
    d["ts_client"] = ts_client;
    d["ts_server"] = ts_server;
    String out;
    serializeJson(d, out);
    return out;
}

String buildState(const char* name, const JsonObject& stateData) {
    JsonDocument doc;
    doc["type"] = "state";
    doc["name"] = name;
    
    // Copy all state data into the document
    for (JsonPair p : stateData) {
        doc[p.key()] = p.value();
    }
    
    String out;
    serializeJson(doc, out);
    return out;
}

String buildEvent(const char* event, const char* name, const char* version) {
    JsonDocument doc;
    doc["type"] = "event";
    doc["event"] = event;
    doc["name"] = name;
    if (version && strlen(version) > 0) {
        doc["version"] = version;
    }
    String out;
    serializeJson(doc, out);
    return out;
}

// === Parser Functions ===

bool parseApproved(const JsonObject& obj, String& outMac, String& outName, uint32_t& outTimestamp) {
    const char* type = obj["type"] | "";
    if (strcmp(type, "approved") != 0) return false;
    
    if (!obj["mac"].is<const char*>()) return false;
    if (!obj["name"].is<const char*>()) return false;
    
    outMac = String(obj["mac"].as<const char*>());
    outName = String(obj["name"].as<const char*>());
    outTimestamp = obj["timestamp"] | 0;
    
    return true;
}

bool parseDisconnect(const JsonObject& obj, String& outMac, DisconnectReason& outReason) {
    const char* type = obj["type"] | "";
    if (strcmp(type, "disconnect") != 0) return false;
    
    outMac = String(obj["mac"].as<const char*>());
    
    const char* reason = obj["reason"] | "";
    if (strcmp(reason, "manual") == 0) {
        outReason = DisconnectReason::MANUAL;
    } else if (strcmp(reason, "not_approved") == 0) {
        outReason = DisconnectReason::NOT_APPROVED;
    } else if (strcmp(reason, "blacklisted") == 0) {
        outReason = DisconnectReason::BLACKLISTED;
    } else if (strcmp(reason, "revoked") == 0) {
        outReason = DisconnectReason::REVOKED;
    } else {
        outReason = DisconnectReason::UNKNOWN;
    }
    
    return true;
}

bool parseRejected(const JsonObject& obj, String& outMac, String& outName, String& outReason) {
    const char* type = obj["type"] | "";
    if (strcmp(type, "rejected") != 0) return false;
    
    if (!obj["mac"].is<const char*>()) return false;
    if (!obj["name"].is<const char*>()) return false;
    
    outMac = String(obj["mac"].as<const char*>());
    outName = String(obj["name"].as<const char*>());
    outReason = String(obj["reason"] | "");
    
    return true;
}

bool parseHeartbeat(const JsonObject& obj, uint32_t& outSeq, uint32_t& outTs) {
    const char* type = obj["type"] | "";
    if (strcmp(type, "hb") != 0) return false;
    
    outSeq = obj["seq"] | 0;
    outTs = obj["ts"] | 0;
    
    return true;
}

bool parseCommand(const JsonObject& obj, String& outCmd, uint32_t& outSeq, uint32_t& outTs, JsonVariantConst& outPayload) {
    const char* type = obj["type"] | "";
    if (strcmp(type, "cmd") != 0) return false;
    
    if (!obj["cmd"].is<const char*>()) return false;
    
    outCmd = String(obj["cmd"].as<const char*>());
    outSeq = obj["seq"] | 0;
    outTs = obj["ts"] | 0;
    outPayload = obj["payload"];
    
    return true;
}

bool parseEvent(const JsonObject& obj, String& outEvent, const JsonObject** outData) {
    const char* type = obj["type"] | "";
    if (strcmp(type, "event") != 0) return false;
    
    if (!obj["event"].is<const char*>()) return false;
    
    outEvent = String(obj["event"].as<const char*>());
    *outData = &obj;  // Return pointer to full object for additional fields
    
    return true;
}

bool parseState(const JsonObject& obj, String& outName, const JsonObject** outData) {
    const char* type = obj["type"] | "";
    if (strcmp(type, "state") != 0) return false;
    
    if (!obj["name"].is<const char*>()) return false;
    
    outName = String(obj["name"].as<const char*>());
    *outData = &obj;  // Return pointer to full object for state data
    
    return true;
}

} // namespace MsgSchema
