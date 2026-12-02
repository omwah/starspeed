#pragma once
// The campaign's fights subsystem. The cockpit's fight, the fleets, hails and demands.
#include "games/common/campaign/subsystem.h"

namespace starspeed::games::common {

/// The cockpit's fight, the fleets, hails and demands.
class fights_subsystem final : public campaign_subsystem {
public:
    static constexpr std::string_view subsystem_name = subsystem_names::fights;
    std::string_view name() const override { return subsystem_name; }
    std::vector<std::string_view> needs() const override { return {subsystem_names::ship}; }
};

} // namespace starspeed::games::common
