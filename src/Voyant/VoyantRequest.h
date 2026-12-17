#pragma once

#include "VoyantProtocol.h"

namespace prestatir {

struct VoyantRequest {
    Action action = Action::Create;
    MacAddress target;
    SeriesConfig seriesConfig{0, 0, 0, 0};
    uint32_t requestId = 0;

    bool operator==(const VoyantRequest& other) const {
        return action == other.action && target == other.target && seriesConfig == other.seriesConfig;
    }
};

} // namespace prestatir
