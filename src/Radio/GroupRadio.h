#pragma once

#include <Arduino.h>
#include <PrestatirNetwork.h>

#include "../Group/GroupController.h"

namespace prestatir {

class GroupRadio : public GroupTransport, public network::Discovery {
public:
    bool begin(GroupController& controller);
    void update();
    bool send(const MacAddress& target, const GroupMessage& message) override;

private:
    bool acceptsProduct(size_t size) const override;
    void receiveProduct(const Event& event, uint32_t nowMs) override;
    bool canForget(const MacAddress& mac) const override { return controller_->canForgetPeer(mac); }
    GroupController* controller_ = nullptr;
};

} // namespace prestatir
