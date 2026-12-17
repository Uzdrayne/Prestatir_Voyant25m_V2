#pragma once

#include <Group/GroupConfig.h>
#include "../Voyant/VoyantProtocol.h"

namespace prestatir {

class VoyantController;

struct VoyantGroupConfig : network::GroupConfig {
    using Controller = VoyantController;
    using Codec = VoyantGroupCodec;
    static constexpr uint16_t capabilities = network::Maintenance;
    static constexpr bool enabled = true;
    static constexpr bool canCreateGroup = true;
    static constexpr bool canBeLeader = true;
    static constexpr bool canBeFollower = true;
    static constexpr bool synchronized = true;
    static constexpr size_t maxDevices = 5;
};

class ExternalCoordinator;

struct ExternalGroupConfig : VoyantGroupConfig {
    using Controller = ExternalCoordinator;
    static constexpr bool localParticipant = false;
    static constexpr bool canBeFollower = false;
    static constexpr uint16_t capabilities = 0;
};

} // namespace prestatir
