#pragma once
// The campaign's ending subsystem. The endings, and the status page that leads up to them.
#include "games/common/campaign/subsystem.h"

namespace starspeed::games::common {

/// The endings, and the status page that leads up to them.
class ending_subsystem final : public campaign_subsystem {
public:
    static constexpr std::string_view subsystem_name = subsystem_names::ending;
    std::string_view name() const override { return subsystem_name; }
};

} // namespace starspeed::games::common
