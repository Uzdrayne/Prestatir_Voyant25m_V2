#pragma once

#include <Group/GroupConfig.h>
#include <Discovery/Announcement.h>

namespace prestatir {

class VoyantController;
struct VoyantGroupCodec;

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

} // namespace prestatir
