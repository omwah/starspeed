#pragma once
// The campaign's travel subsystem. Journeys in legs: fuel, time added and meetings rolled.
#include "games/common/campaign/subsystem.h"

namespace starspeed::games::common {

/// Journeys in legs: fuel, time added and meetings rolled.
class travel_subsystem final : public campaign_subsystem {
public:
    static constexpr std::string_view subsystem_name = subsystem_names::travel;
    std::string_view name() const override { return subsystem_name; }
};

} // namespace starspeed::games::common
