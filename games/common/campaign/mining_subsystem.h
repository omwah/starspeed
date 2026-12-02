#pragma once
// The campaign's mining subsystem. The deposits on systems and the mine action.
#include "games/common/campaign/subsystem.h"

namespace starspeed::games::common {

/// The deposits on systems and the mine action.
class mining_subsystem final : public campaign_subsystem {
public:
    static constexpr std::string_view subsystem_name = subsystem_names::mining;
    std::string_view name() const override { return subsystem_name; }
    std::vector<std::string_view> needs() const override { return {subsystem_names::trade}; }
};

} // namespace starspeed::games::common
