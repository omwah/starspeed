#pragma once
// The campaign's talks subsystem. The conversation graphs, the translator and the talk actions.
#include "games/common/campaign/subsystem.h"

namespace starspeed::games::common {

/// The conversation graphs, the translator and the talk actions.
class talks_subsystem final : public campaign_subsystem {
public:
    static constexpr std::string_view subsystem_name = subsystem_names::talks;
    std::string_view name() const override { return subsystem_name; }
};

} // namespace starspeed::games::common
