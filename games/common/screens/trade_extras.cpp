#include "games/common/screens/trade_extras.h"

#include <algorithm>

namespace starspeed::games::screens {

const std::vector<std::string>& trade_extra_page_names() {
    static const std::vector<std::string> names{"chart",  "engine_room", "system",
                                                "talk",   "status",      "ship_view"};
    return names;
}

std::string trade_extra_page_of(std::string_view written) {
    if (written == "system" || written == "system_view")
        return "system_view";
    if (written == "status" || written == "status_page")
        return "status_page";
    if (written == "chart" || written == "engine_room" || written == "talk" ||
        written == "ship_view")
        return std::string(written);
    return {};
}

} // namespace starspeed::games::screens
