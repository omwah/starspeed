#pragma once
// The campaign's chart subsystem. The star chart and its information page: choosing a destination.
#include "games/common/campaign/subsystem.h"

namespace starspeed::games::common {

/// The star chart and its information page: choosing a destination.
class chart_subsystem final : public campaign_subsystem {
public:
    static constexpr std::string_view subsystem_name = subsystem_names::chart;
    std::string_view name() const override { return subsystem_name; }
};

} // namespace starspeed::games::common
