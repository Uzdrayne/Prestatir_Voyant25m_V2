#include "DiagnosticServer.h"

#include <ArduinoJson.h>
#include <string.h>

namespace prestatir {
namespace {
bool clientToken(const char* token) {
    if (!token || strlen(token) != 16) return false;
    for (size_t i = 0; i < 16; ++i) {
        if (!((token[i] >= '0' && token[i] <= '9') || (token[i] >= 'a' && token[i] <= 'f'))) return false;
    }
    return true;
}

bool readMac(const char* text, MacAddress& mac) {
    if (!text || strlen(text) != 17) return false;
    for (size_t i = 0; i < 6; ++i) {
        uint8_t value = 0;
        for (size_t j = 0; j < 2; ++j) {
            const char c = text[i * 3 + j];
            const int digit = c >= '0' && c <= '9' ? c - '0'
                : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
            if (digit < 0) return false;
            value = static_cast<uint8_t>(value * 16 + digit);
        }
        if (i < 5 && text[i * 3 + 2] != ':') return false;
        mac.bytes[i] = value;
    }
    return true;
}

bool readSeriesConfig(JsonVariantConst value, SeriesConfig& config) {
    if (!value.is<JsonObjectConst>()) return false;
    const JsonObjectConst object = value.as<JsonObjectConst>();
    if (!object["reloadMs"].is<uint32_t>() || !object["redMs"].is<uint32_t>()
        || !object["greenMs"].is<uint32_t>() || !object["repetitions"].is<uint32_t>()) {
        return false;
    }
    const uint32_t repetitions = object["repetitions"].as<uint32_t>();
    if (repetitions > UINT8_MAX) return false;
    config = {object["reloadMs"].as<uint32_t>(), object["redMs"].as<uint32_t>(),
              object["greenMs"].as<uint32_t>(), static_cast<uint8_t>(repetitions)};
    return true;
}
}

void DiagnosticServer::socketEvent(AsyncWebSocketClient* client, AwsEventType type,
                                   void* arg, uint8_t* data, size_t length) {
    SocketEvent event;
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
    event.receivedMs = millis();
#endif
    event.client = client->id();
    if (type == WS_EVT_CONNECT) {
        if (socket_.count() > maxClients) {
            Serial.println("ERROR: WebSocket client limit reached");
            client->close(1013, "client-limit");
            return;
        }
        client->setCloseClientOnQueueFull(true);
        client->keepAlivePeriod(5);
        event.type = EventType::Connect;
    } else if (type == WS_EVT_DISCONNECT) {
        event.type = EventType::Disconnect;
    } else if (type == WS_EVT_DATA) {
        const auto* info = static_cast<const AwsFrameInfo*>(arg);
        if (info->message_opcode != WS_TEXT) {
            client->close(1003, "text-required");
            return;
        }
        if (length > TextFrame::maxBytes || info->len > TextFrame::maxBytes || info->index > TextFrame::maxBytes) {
            Serial.println("ERROR: WebSocket message too large");
            client->close(1009, "message-too-large");
            return;
        }
        event.type = EventType::Data;
        event.frame = info->num;
        event.index = static_cast<uint32_t>(info->index);
        event.frameLength = static_cast<uint32_t>(info->len);
        event.final = info->final;
        event.length = static_cast<uint16_t>(length);
        memcpy(event.data, data, length);
    } else {
        if (type == WS_EVT_ERROR) {
            if (arg) {
                Serial.printf("WARN: WebSocket peer close: client=%lu atMs=%lu code=%u\n",
                    static_cast<unsigned long>(client->id()), static_cast<unsigned long>(millis()),
                    static_cast<unsigned>(*static_cast<const uint16_t*>(arg)));
            } else {
                Serial.printf("ERROR: WebSocket error without close code: client=%lu atMs=%lu\n",
                    static_cast<unsigned long>(client->id()), static_cast<unsigned long>(millis()));
            }
        }
        return;
    }
    if (xQueueSend(events_, &event, 0) != pdTRUE) {
        Serial.println("ERROR: WebSocket event queue full");
        client->close(1013, "event-queue-full");
    }
}

void DiagnosticServer::detach(Session& session) {
    if (session.journal >= 0) journal_.disconnect(session.journal);
    session = Session{};
}

void DiagnosticServer::update() {
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
    const uint32_t startedUs = micros();
    const uint32_t updateMs = millis();
    const uint32_t gapMs = updateMs - lastUpdateMs_;
    lastUpdateMs_ = updateMs;
    for (auto& session : sessions_) {
        if (session.active && gapMs > session.maxLoopGapMs) session.maxLoopGapMs = gapMs;
    }
#endif
    dns_.processNextRequest();
    SocketEvent event;
    for (size_t count = 0; count < 16 && xQueueReceive(events_, &event, 0) == pdTRUE; ++count) {
        Session* session = nullptr;
        for (auto& candidate : sessions_) {
            if (candidate.active && candidate.client == event.client) session = &candidate;
        }
        if (event.type == EventType::Connect) {
            for (auto& candidate : sessions_) {
                if (!candidate.active) {
                    session = &candidate;
                    *session = Session{};
                    session->active = true;
                    session->client = event.client;
                    session->lastHeardMs = millis();
                    break;
                }
            }
            if (!session) socket_.close(event.client, 1013, "session-limit");
        } else if (session && event.type == EventType::Disconnect) {
            detach(*session);
        } else if (session && event.type == EventType::Data) {
            const auto result = session->frame.append(event.frame, event.index, event.frameLength,
                                                       event.final, event.data, event.length);
            if (result == FrameResult::Complete) {
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
                session->receivedMs = event.receivedMs;
#endif
                handleMessage(*session);
            } else if (result == FrameResult::Invalid || result == FrameResult::TooLarge) {
                Serial.println("ERROR: invalid WebSocket fragmentation");
                socket_.close(event.client, result == FrameResult::TooLarge ? 1009 : 1002, "invalid-frame");
                detach(*session);
            }
        }
    }
    const uint32_t nowMs = millis();
    for (auto& session : sessions_) {
        const uint32_t timeoutMs = session.journal < 0 ? 5000U : 10000U;
        if (session.active && nowMs - session.lastHeardMs >= timeoutMs) {
            Serial.printf("ERROR: WebSocket %s expired: client=%lu atMs=%lu silentMs=%lu timeoutMs=%lu journal=%d\n",
                session.journal < 0 ? "unregistered session" : "application heartbeat",
                static_cast<unsigned long>(session.client), static_cast<unsigned long>(nowMs),
                static_cast<unsigned long>(nowMs - session.lastHeardMs),
                static_cast<unsigned long>(timeoutMs), session.journal);
            socket_.close(session.client, 1008, "heartbeat-timeout");
            detach(session);
        }
    }
    // Disconnect callbacks already remove clients; only the fallback sweep needs polling.
    if (nowMs - lastCleanupMs_ >= 50U) {
        lastCleanupMs_ = nowMs;
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
        const uint32_t cleanupStartUs = micros();
#endif
        socket_.cleanupClients(maxClients);
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
        cleanupUs_ += micros() - cleanupStartUs;
#endif
    }
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
    updateUs_ += micros() - startedUs;
    ++updateCount_;
#endif
}

void DiagnosticServer::sendFrame(uint32_t client, const String& frame) {
    auto* connection = socket_.client(client);
    if (connection && connection->status() == WS_CONNECTED
        && (connection->queueLen() >= maxQueuedFrames || !connection->text(frame))) {
        Serial.println("ERROR: WebSocket send queue full or allocation failed");
        connection->close(1013, "send-queue-full");
    }
}

void DiagnosticServer::flushStates() {
    // A slow client retains a dirty bit, never a backlog of obsolete snapshots.
    String frame;
    for (auto& session : sessions_) {
        if (!session.active || session.journal < 0 || !session.statePending || session.awaitingRevision) continue;
        if (frame.isEmpty()) {
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
            const uint32_t startedUs = micros();
#endif
            if (++revision_ == 0) ++revision_;
            frame = "{\"v\":1,\"type\":\"state\",\"revision\":" + String(revision_) + ",\"status\":";
            appendStatus(frame, snapshot_);
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
            frame += ",\"serverMs\":" + String(millis());
#endif
            frame += '}';
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
            serializeUs_ += micros() - startedUs;
            ++stateCount_;
#endif
        }
        session.statePending = false;
        if (session.stateAck) session.awaitingRevision = revision_;
        sendFrame(session.client, frame);
    }
}

void DiagnosticServer::sendError(uint32_t client, const char* error, uint32_t sequence) {
    sendFrame(client, "{\"v\":1,\"type\":\"error\",\"bootId\":" + String(snapshot_.boot)
        + ",\"seq\":" + String(sequence) + ",\"code\":\"" + error + "\"}");
}

void DiagnosticServer::sendReceipt(uint32_t client, const WebReceipt& receipt, const Session* source) {
    const char* phase = receipt.phase == WebPhase::Accepted ? "accepted"
        : receipt.phase == WebPhase::Completed ? "completed" : "rejected";
    const char* error = receipt.error == WebError::Busy ? "busy"
        : receipt.error == WebError::Unavailable ? "radio-unavailable" : "none";
    String frame = "{\"v\":1,\"type\":\"command\",\"bootId\":" + String(snapshot_.boot)
        + ",\"seq\":" + String(receipt.sequence) + ",\"requestId\":" + String(receipt.requestId)
        + ",\"phase\":\"" + phase + "\",\"error\":\"" + error + "\"";
    if (receipt.phase == WebPhase::Completed) {
        frame += ",\"operation\":";
        appendOperation(frame, receipt.operation);
    }
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
    if (source) frame += ",\"receivedMs\":" + String(source->receivedMs);
    if (receipt.phase == WebPhase::Completed) {
        const auto& probes = receipt.operation.probes;
        frame += ",\"blockedPolls\":" + String(probes.blocked)
            + ",\"probeTimeouts\":" + String(probes.timeouts)
            + ",\"probeSendFailures\":" + String(probes.sendFailures);
    }
    const auto* connection = socket_.client(client);
    if (connection) frame += ",\"queued\":" + String(connection->queueLen());
    frame += ",\"serverMs\":" + String(millis());
#else
    (void)source;
#endif
    frame += '}';
    sendFrame(client, frame);
}

void DiagnosticServer::handleMessage(Session& session) {
    JsonDocument document;
    const auto error = deserializeJson(document, session.frame.data(), session.frame.size(),
                                        DeserializationOption::NestingLimit(4));
    if (error || !document.is<JsonObject>() || !document["v"].is<uint8_t>() || document["v"].as<uint8_t>() != 1
        || !document["type"].is<const char*>()) {
        Serial.println("ERROR: invalid WebSocket protocol message");
        sendError(session.client, "invalid-message");
        socket_.close(session.client, 1008, "invalid-message");
        detach(session);
        return;
    }
    const char* type = document["type"];
    if (strcmp(type, "hello") == 0 && session.journal < 0) {
        const char* token = document["client"] | static_cast<const char*>(nullptr);
        if (!clientToken(token) || !document["seq"].is<uint32_t>()) {
            sendError(session.client, "invalid-hello");
            return;
        }
        const int slot = journal_.open(token, document["seq"].as<uint32_t>(), millis());
        if (slot < 0) {
            sendError(session.client, "journal-full");
            socket_.close(session.client, 1013, "journal-full");
            return;
        }
        for (auto& old : sessions_) {
            if (&old != &session && old.active && old.journal == slot) {
                old.journal = -1;
                socket_.close(old.client, 1008, "session-replaced");
            }
        }
        session.journal = slot;
        session.lastHeardMs = millis();
        session.stateAck = document["stateAck"].is<bool>() && document["stateAck"].as<bool>();
        sendFrame(session.client, "{\"v\":1,\"type\":\"welcome\",\"bootId\":" + String(snapshot_.boot)
            + (session.stateAck ? ",\"stateAck\":true}" : "}"));
        session.statePending = true;
        flushStates();
        if (!document["pending"].isNull()) {
            if (!document["pending"]["seq"].is<uint32_t>() || !document["pending"]["bootId"].is<uint32_t>()) {
                sendError(session.client, "invalid-pending");
                return;
            }
            const uint32_t sequence = document["pending"]["seq"];
            const auto* receipt = journal_.lookup(slot, sequence);
            if (document["pending"]["bootId"].as<uint32_t>() != snapshot_.boot) {
                sendError(session.client, "restarted", sequence);
            } else if (receipt) {
                sendReceipt(session.client, *receipt);
            } else {
                sendError(session.client, "unknown", sequence);
            }
        }
        return;
    }
    if (session.journal < 0) {
        sendError(session.client, "hello-required");
        return;
    }
    if (strcmp(type, "state-ack") == 0 && session.stateAck) {
        if (!document["revision"].is<uint32_t>() || !session.awaitingRevision
            || document["revision"].as<uint32_t>() != session.awaitingRevision) {
            sendError(session.client, "invalid-state-ack");
            return;
        }
        session.awaitingRevision = 0;
        return;
    }
    if (strcmp(type, "ping") == 0 && document["id"].is<uint32_t>()) {
        session.lastHeardMs = millis();
        String pong = "{\"v\":1,\"type\":\"pong\",\"bootId\":" + String(snapshot_.boot)
            + ",\"id\":" + String(document["id"].as<uint32_t>());
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
        pong += ",\"maxLoopGapMs\":" + String(session.maxLoopGapMs);
        session.maxLoopGapMs = 0;
        if (document["profile"].is<bool>() && document["profile"].as<bool>()) {
            pong += ",\"updates\":" + String(updateCount_);
            pong += ",\"updateUs\":" + String(updateUs_);
            pong += ",\"cleanupUs\":" + String(cleanupUs_);
            pong += ",\"publishUs\":" + String(publishUs_);
            pong += ",\"serializeUs\":" + String(serializeUs_);
            pong += ",\"states\":" + String(stateCount_);
            pong += ",\"stackFreeMin\":" + String(uxTaskGetStackHighWaterMark(nullptr));
        }
        pong += ",\"dispatchMs\":" + String(millis() - session.receivedMs);
#endif
        pong += '}';
        sendFrame(session.client, pong);
        return;
    }
    if (ota_.active()) {
        if (strcmp(type, "settings") == 0) {
            SettingsRequest denied;
            denied.client = session.client;
            denied.sequence = document["seq"] | 0U;
            if (denied.sequence) sendSettingsResult(denied, "busy");
            else sendError(session.client, "busy");
        } else {
            sendError(session.client, "busy", document["seq"] | 0U);
        }
        return;
    }
    if (strcmp(type, "settings") == 0) {
        handleSettings(session, document);
        return;
    }
    if (strcmp(type, "command") != 0 || !document["seq"].is<uint32_t>() || document["seq"].as<uint32_t>() == 0
        || !document["bootId"].is<uint32_t>()) {
        sendError(session.client, "invalid-command");
        return;
    }
    const uint32_t sequence = document["seq"];
    if (document["bootId"].as<uint32_t>() != snapshot_.boot) {
        sendError(session.client, "restarted", sequence);
        return;
    }
    Command command;
    const char* name = document["action"] | "";
    bool known = false;
    for (Action action : {Action::Create, Action::Pair, Action::Unpair, Action::Identify,
                          Action::GreenOn, Action::GreenOff, Action::Dissolve,
                          Action::SeriesPrepare, Action::SeriesCancel, Action::SeriesStart,
                          Action::SeriesSkipReload, Action::SeriesStop, Action::SeriesRecover}) {
        if (strcmp(name, actionName(action)) == 0) {
            command.action = action;
            known = true;
            break;
        }
    }
    if (!known || ((command.action == Action::Pair || command.action == Action::Unpair || command.action == Action::Identify)
        && !readMac(document["mac"] | static_cast<const char*>(nullptr), command.target))
        || (command.action == Action::SeriesPrepare
            && !readSeriesConfig(document["config"], command.seriesConfig))) {
        sendError(session.client, "invalid-command", sequence);
        return;
    }
    session.lastHeardMs = millis();
    command.requestId = nextRequestId_ + 1;
    if (!command.requestId) command.requestId = 1;
    const auto admission = journal_.submit(session.journal, sequence, command.action, command.target,
                                            command.seriesConfig, command.requestId, commandInFlight_,
                                            discoveryReady_, millis());
    if (admission == Admission::Stale || admission == Admission::Conflict || admission == Admission::InFlight) {
        sendError(session.client, admission == Admission::Stale ? "stale"
            : admission == Admission::Conflict ? "conflict" : "busy", sequence);
        return;
    }
    const auto& receipt = journal_.receipt(session.journal);
    if (admission == Admission::New && receipt.phase == WebPhase::Accepted) {
        if (xQueueSend(commands_, &command, 0) != pdTRUE) {
            Serial.println("ERROR: web command queue invariant violated");
            sendError(session.client, "queue-full", sequence);
            GroupOperation failed;
            failed.requestId = command.requestId;
            failed.action = command.action;
            failed.result = Result::Busy;
            journal_.complete(failed);
            return;
        }
        nextRequestId_ = command.requestId;
        pendingRequestId_ = command.requestId;
        commandInFlight_ = true;
    }
    sendReceipt(session.client, receipt, &session);
}

void DiagnosticServer::setSettings(const DeviceSettings& settings, uint32_t revision, bool saveFailed) {
    settings_ = settings;
    settingsRevision_ = revision;
    settingsSaveFailed_ = saveFailed;
}

bool DiagnosticServer::takeSettings(SettingsRequest& request) {
    if (!settingsPending_) return false;
    request = pendingSettings_;
    settingsPending_ = false;
    return true;
}

void DiagnosticServer::sendSettingsResult(const SettingsRequest& request, const char* error) {
    sendFrame(request.client, "{\"v\":1,\"type\":\"settings-result\",\"bootId\":" + String(snapshot_.boot)
        + ",\"seq\":" + String(request.sequence) + ",\"error\":\"" + error + "\"}");
}

void DiagnosticServer::handleSettings(Session& session, JsonDocument& document) {
    const char* mode = document["mode"] | "";
    SettingsRequest request;
    request.client = session.client;
    if (strcmp(mode, "save") == 0) {
        if (!document["seq"].is<uint32_t>() || !document["seq"].as<uint32_t>()) {
            sendError(session.client, "invalid-settings");
            return;
        }
        request.sequence = document["seq"].as<uint32_t>();
    }
    const auto reject = [&](const char* error) {
        if (request.sequence) sendSettingsResult(request, error);
        else sendError(session.client, error);
    };
    if (!document["bootId"].is<uint32_t>() || document["bootId"].as<uint32_t>() != snapshot_.boot) {
        reject("restarted");
        return;
    }
    session.lastHeardMs = millis();
    if (strcmp(mode, "preview-end") == 0) {
        request.mode = SettingsRequest::Mode::PreviewEnd;
    } else if (strcmp(mode, "preview") == 0 || strcmp(mode, "save") == 0) {
        request.mode = mode[0] == 'p' ? SettingsRequest::Mode::Preview : SettingsRequest::Mode::Save;
        if (!document["red"].is<uint32_t>() || !document["green"].is<uint32_t>()
            || !validBrightnessPercent(document["red"].as<uint32_t>())
            || !validBrightnessPercent(document["green"].as<uint32_t>())) {
            reject("invalid-settings");
            return;
        }
        request.settings.redPercent = static_cast<uint8_t>(document["red"].as<uint32_t>());
        request.settings.greenPercent = static_cast<uint8_t>(document["green"].as<uint32_t>());
        if (request.mode == SettingsRequest::Mode::Preview) {
            // L'aperçu allume les couleurs cochées sur la page, à la luminosité de leur curseur.
            if (!document["litRed"].is<bool>() || !document["litGreen"].is<bool>()) {
                sendError(session.client, "invalid-settings");
                return;
            }
            request.previewRed = document["litRed"].as<bool>();
            request.previewGreen = document["litGreen"].as<bool>();
        }
        if (request.mode == SettingsRequest::Mode::Save) {
            if (!document["revision"].is<uint32_t>() || document["revision"].as<uint32_t>() != settingsRevision_) {
                reject("stale");
                return;
            }
            if (settingsPending_ && pendingSettings_.mode == SettingsRequest::Mode::Save) {
                reject("busy");
                return;
            }
            const char* name = document["name"] | static_cast<const char*>(nullptr);
            if (!name || (name[0] != '\0' && !validDeviceName(name))) {
                reject("invalid-settings");
                return;
            }
            strncpy(request.settings.name, name, sizeof(request.settings.name) - 1);
        }
    } else {
        sendError(session.client, "invalid-settings");
        return;
    }
    if (request.mode != SettingsRequest::Mode::PreviewEnd
        && (snapshot_.seriesState == SeriesSessionState::Prepared
            || snapshot_.seriesState == SeriesSessionState::Scheduled
            || snapshot_.seriesState == SeriesSessionState::Running)) {
        reject("series-active");
        return;
    }
    // Un enregistrement en attente ne doit pas être écrasé par un aperçu plus récent.
    if (!settingsPending_ || pendingSettings_.mode != SettingsRequest::Mode::Save) {
        pendingSettings_ = request;
        settingsPending_ = true;
    }
}

bool DiagnosticServer::changed(const Snapshot& a, const Snapshot& b) const {
    if (a.self != b.self || a.owner != b.owner || a.role != b.role || a.group != b.group
        || a.boot != b.boot || a.droppedEvents != b.droppedEvents || a.green != b.green || a.busy != b.busy
        || a.seriesSessionId != b.seriesSessionId || a.seriesStartAtMs != b.seriesStartAtMs
        || a.seriesState != b.seriesState || a.seriesPhase != b.seriesPhase
        || a.seriesConfig.reloadMs != b.seriesConfig.reloadMs
        || a.seriesConfig.redMs != b.seriesConfig.redMs
        || a.seriesConfig.greenMs != b.seriesConfig.greenMs
        || a.seriesConfig.repetitions != b.seriesConfig.repetitions
        || a.seriesRepetition != b.seriesRepetition
        || a.seriesPreparedConfirmed != b.seriesPreparedConfirmed
        || a.seriesUncertain != b.seriesUncertain
        || a.seriesRecoveryAvailable != b.seriesRecoveryAvailable || a.battery != b.battery
        || a.settingsRevision != b.settingsRevision || a.settingsSaveFailed != b.settingsSaveFailed
        || a.settings.redPercent != b.settings.redPercent || a.settings.greenPercent != b.settings.greenPercent
        || strcmp(a.settings.name, b.settings.name) != 0) return true;
    for (size_t i = 0; i < GroupController::maxPeers; ++i) {
        const auto& x = a.devices[i];
        const auto& y = b.devices[i];
        if (x.active != y.active || x.mac != y.mac || x.boot != y.boot
            || x.protocolVersion != y.protocolVersion || x.compatible != y.compatible || x.role != y.role
            || x.owner != y.owner || x.group != y.group || x.battery != y.battery
            || strcmp(x.name, y.name) != 0
            || a.batteryFresh[i] != b.batteryFresh[i]) return true;
    }
    for (size_t i = 0; i < GroupController::maxMembers - 1; ++i) {
        const auto& x = a.members[i];
        const auto& y = b.members[i];
        if (x.used != y.used || x.paired != y.paired || x.mac != y.mac || x.boot != y.boot
            || a.reachable[i] != b.reachable[i] || a.clockReady[i] != b.clockReady[i]) return true;
    }
    const auto& x = a.operation;
    const auto& y = b.operation;
    if (x.requestId != y.requestId || x.action != y.action || x.result != y.result
        || x.running != y.running || x.scheduled != y.scheduled || x.count != y.count
        || x.recoveryPairing != y.recoveryPairing
        || x.sessionId != y.sessionId || x.startAtMs != y.startAtMs
        || x.rollbackAttempted != y.rollbackAttempted
        || x.rollingBack != y.rollingBack || x.rollbackComplete != y.rollbackComplete) return true;
    for (size_t i = 0; i < x.count; ++i) {
        if (x.targets[i].mac != y.targets[i].mac || x.targets[i].confirmation != y.targets[i].confirmation
            || x.targets[i].result != y.targets[i].result
            || x.targets[i].rollbackRequired != y.targets[i].rollbackRequired
            || x.targets[i].rollbackConfirmation != y.targets[i].rollbackConfirmation
            || x.targets[i].rollbackResult != y.targets[i].rollbackResult) return true;
    }
    return false;
}

} // namespace prestatir
