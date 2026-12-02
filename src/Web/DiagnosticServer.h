#pragma once

#include <DNSServer.h>
#include <ESPAsyncWebServer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include "../Group/GroupController.h"

namespace prestatir {

class DiagnosticServer {
public:
    struct Command {
        Action action = Action::Create;
        MacAddress target;
        uint32_t requestId = 0;
    };

    bool begin(const IPAddress& address, const char* ssid, bool discoveryReady);
    void publish(const GroupController& group, uint32_t droppedEvents, uint32_t nowMs);
    bool takeCommand(Command& command) { return xQueueReceive(commands_, &command, 0) == pdTRUE; }
    void update() { dns_.processNextRequest(); }

private:
    struct Snapshot {
        GroupPeer devices[GroupController::maxPeers]{};
        GroupMember members[GroupController::maxMembers - 1]{};
        bool reachable[GroupController::maxMembers - 1]{};
        GroupOperation operation;
        MacAddress self;
        MacAddress owner;
        Role role = Role::Free;
        uint32_t group = 0;
        uint32_t boot = 0;
        uint32_t droppedEvents = 0;
        bool green = false;
    };

    void sendStatus(AsyncWebServerRequest* request);
    void acceptCommand(AsyncWebServerRequest* request);
    void handleOtherRequest(AsyncWebServerRequest* request);

    DNSServer dns_;
    AsyncWebServer server_{80};
    portMUX_TYPE snapshotLock_ = portMUX_INITIALIZER_UNLOCKED;
    Snapshot snapshot_;
    String ssid_;
    String portalUrl_;
    bool discoveryReady_ = false;
    QueueHandle_t commands_ = nullptr;
    uint32_t nextRequestId_ = 0;
    uint32_t pendingRequestId_ = 0;
    bool commandInFlight_ = false;
};

} // namespace prestatir
