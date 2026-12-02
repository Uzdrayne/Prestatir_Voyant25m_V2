#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

namespace MsgSchema {

// Enum for message types
enum class MessageType {
    UNKNOWN,
    APPROVED,
    REJECTED,
    DISCONNECT,
    STATE,
    EVENT,
    HEARTBEAT,
    COMMAND
};

// Enum for event types
enum class EventType {
    UNKNOWN,
    CONNECTED,
    DISCONNECTED,
    STATUS_CHANGED
};

// Enum for disconnect reasons
enum class DisconnectReason {
    UNKNOWN,
    MANUAL,
    NOT_APPROVED,
    BLACKLISTED,
    REVOKED
};

// Enum for command types
enum class CommandType {
    UNKNOWN,
    PREPARE,
    START,
    STOP,
    SKIP,
    RESET,
    DISCIPLINE,
    OPTIONS,
    IDENTIFY,
    SET_LED
};


// === Mapping Functions ===

// Map string to MessageType
MessageType getMessageType(const char* type);

// Map string to EventType
EventType getEventType(const char* event);

// Map string to CommandType
CommandType getCommandType(const char* cmd);

// === Build Functions ===
// explicit fields for validation: top-level "type":"cmd", "cmd", "seq", "ts", "payload" (object/string).
String buildCommand(const char* cmd, uint32_t seq, uint32_t ts, const char* payloadJson = nullptr);

// Build a register message: top-level {"type":"register","name":...,"mac":...,"version":...,"hardware":...}
String buildRegister(const char* name, const char* mac, const char* version, const char* hardware);

// Build an ack message: top-level {"type":"ack","name":...,"seq":...,"ts":...}
String buildAck(const char* name, uint32_t seq, uint32_t ts = 0);

// Build an hb_ack message: {"type":"hb_ack","name":...,"seq":...,"ts_client":...,"ts_server":...}
// ts_client should be provided by caller (cached millis() value)
String buildHbAck(const char* name, uint32_t seq, uint32_t ts_client, uint32_t ts_server);

// Build a state message: {"type":"state","name":...,...state data...}
String buildState(const char* name, const JsonObject& stateData);

// Build an event message: {"type":"event","event":...,"name":...,"version":...}
String buildEvent(const char* event, const char* name, const char* version = nullptr);

// === Parser Functions ===

// Parse approval message: {"type":"approved","mac":...,"name":...,"timestamp":...}
bool parseApproved(const JsonObject& obj, String& outMac, String& outName, uint32_t& outTimestamp);

// Parse disconnect message: {"type":"disconnect","mac":...,"reason":...}
bool parseDisconnect(const JsonObject& obj, String& outMac, DisconnectReason& outReason);

// Parse rejected message: {"type":"rejected","mac":...,"name":...,"reason":...}
bool parseRejected(const JsonObject& obj, String& outMac, String& outName, String& outReason);

// Parse heartbeat message: {"type":"hb","seq":...,"ts":...}
bool parseHeartbeat(const JsonObject& obj, uint32_t& outSeq, uint32_t& outTs);

// Parse command message: {"type":"cmd","cmd":...,"seq":...,"ts":...,"payload":...}
bool parseCommand(const JsonObject& obj, String& outCmd, uint32_t& outSeq, uint32_t& outTs, JsonVariantConst& outPayload);

// Parse event message: {"type":"event","event":...,"name":...,...}
bool parseEvent(const JsonObject& obj, String& outEvent, const JsonObject** outData);

// Parse state message: {"type":"state","name":...,...}
bool parseState(const JsonObject& obj, String& outName, const JsonObject** outData);

} // namespace MsgSchema
