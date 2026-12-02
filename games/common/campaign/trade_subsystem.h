#pragma once
// The campaign's trade subsystem. The items and holdings, the prices and the trade page.
#include "games/common/campaign/subsystem.h"

namespace starspeed::games::common {

/// The items and holdings, the prices and the trade page.
class trade_subsystem final : public campaign_subsystem {
public:
    static constexpr std::string_view subsystem_name = subsystem_names::trade;
    std::string_view name() const override { return subsystem_name; }
};

} // namespace starspeed::games::common
