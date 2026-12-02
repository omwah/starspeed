#pragma once
// The campaign's ship subsystem. The player's ship, its engine room and the viewer of ships.
#include "games/common/campaign/subsystem.h"

namespace starspeed::games::common {

/// The player's ship, its engine room and the viewer of ships.
class ship_subsystem final : public campaign_subsystem {
public:
    static constexpr std::string_view subsystem_name = subsystem_names::ship;
    std::string_view name() const override { return subsystem_name; }
};

} // namespace starspeed::games::common
