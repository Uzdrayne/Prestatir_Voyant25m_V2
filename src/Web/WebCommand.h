#pragma once

#include "../Voyant/VoyantProtocol.h"

namespace prestatir {

struct WebCommand {
    Action action = Action::Create;
    MacAddress target;
    SeriesConfig seriesConfig{0, 0, 0, 0};
    uint32_t requestId = 0;

    bool operator==(const WebCommand& other) const {
        return action == other.action && target == other.target
            && seriesConfig.reloadMs == other.seriesConfig.reloadMs
            && seriesConfig.redMs == other.seriesConfig.redMs
            && seriesConfig.greenMs == other.seriesConfig.greenMs
            && seriesConfig.repetitions == other.seriesConfig.repetitions;
    }
};

} // namespace prestatir
