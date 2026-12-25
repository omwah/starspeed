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

std::string_view trade_refusal_word(trade::status status) {
    switch (status) {
    case trade::status::ok:
        return {};
    case trade::status::invalid_item:
        return "invalid_item";
    case trade::status::not_traded:
        return "not_traded";
    case trade::status::none_left:
        return "none_left";
    case trade::status::table_full:
        return "table_full";
    case trade::status::fuel_unavailable:
        return "fuel_unavailable";
    case trade::status::refused:
        return "refused";
    }
    return "invalid_item";
}

} // namespace starspeed::games::screens
