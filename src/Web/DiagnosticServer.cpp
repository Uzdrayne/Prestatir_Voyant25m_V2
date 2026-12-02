#include "DiagnosticServer.h"

#include <string.h>

#include "EmbeddedAssets.h"

namespace prestatir {

bool DiagnosticServer::begin(const IPAddress& address, const char* ssid, bool discoveryReady) {
    ssid_ = ssid;
    portalUrl_ = "http://" + address.toString() + "/";
    discoveryReady_ = discoveryReady;
    if (!dns_.start(53, "*", address)) {
        Serial.println("ERROR: captive DNS server failed");
        return false;
    }
    server_.on("/api/status", HTTP_GET, [this](AsyncWebServerRequest* request) {
        sendStatus(request);
    });
    server_.onNotFound([this](AsyncWebServerRequest* request) {
        handleOtherRequest(request);
    });
    server_.begin();
    return true;
}

void DiagnosticServer::publish(const Discovery& discovery) {
    Snapshot next;
    memcpy(next.devices, discovery.devices(), sizeof(next.devices));
    next.droppedEvents = discovery.droppedEvents();
    portENTER_CRITICAL(&snapshotLock_);
    snapshot_ = next;
    portEXIT_CRITICAL(&snapshotLock_);
}

void DiagnosticServer::sendStatus(AsyncWebServerRequest* request) {
    Snapshot snapshot;
    portENTER_CRITICAL(&snapshotLock_);
    snapshot = snapshot_;
    portEXIT_CRITICAL(&snapshotLock_);

    String json = "{\"ap\":\"" + ssid_ + "\",\"discoveryReady\":";
    json += discoveryReady_ ? "true" : "false";
    json += ",\"devices\":[";
    bool first = true;
    const uint32_t nowMs = millis();
    for (const auto& device : snapshot.devices) {
        if (!device.active) {
            continue;
        }
        if (!first) {
            json += ',';
        }
        first = false;
        char address[18];
        snprintf(address, sizeof(address), "%02X:%02X:%02X:%02X:%02X:%02X",
                 device.mac[0], device.mac[1], device.mac[2],
                 device.mac[3], device.mac[4], device.mac[5]);
        json += "{\"mac\":\"";
        json += address;
        json += "\",\"ageMs\":";
        json += String(nowMs - device.lastSeenMs);
        json += '}';
    }
    json += "],\"droppedEvents\":";
    json += String(snapshot.droppedEvents);
    json += '}';
    AsyncWebServerResponse* response = request->beginResponse(200, "application/json; charset=utf-8", json);
    response->addHeader("Cache-Control", "no-store");
    request->send(response);
}

void DiagnosticServer::handleOtherRequest(AsyncWebServerRequest* request) {
    const String path = request->url();
    if (request->method() == HTTP_GET) {
        if (path == "/generate_204" || path == "/gen_204"
            || path == "/hotspot-detect.html" || path == "/connecttest.txt"
            || path == "/ncsi.txt" || path == "/redirect" || path == "/fwlink") {
            request->redirect(portalUrl_);
            return;
        }
        const String assetPath = path == "/" ? "/index.html" : path;
        for (size_t i = 0; i < embeddedAssetCount; ++i) {
            const auto& asset = embeddedAssets[i];
            if (assetPath == asset.path) {
                AsyncWebServerResponse* response = request->beginResponse(
                    200, asset.contentType, asset.data, asset.size);
                response->addHeader("Cache-Control", "no-store");
                request->send(response);
                return;
            }
        }
    }
    request->send(404, "text/plain; charset=utf-8", "Not found");
}

} // namespace prestatir
