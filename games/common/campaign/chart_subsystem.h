#pragma once
// The campaign's chart subsystem. The star chart and its information page: choosing a destination.
#include "content/content.h"
#include "games/common/campaign/subsystem.h"

#include <optional>
#include <string>
#include <vector>

namespace starspeed::games::common {

/// The star chart and its information page: choosing a destination.
class chart_subsystem final : public campaign_subsystem {
public:
    static constexpr std::string_view subsystem_name = subsystem_names::chart;
    std::string_view name() const override { return subsystem_name; }

    // What it keeps.
    /// The star chart's colours (the cockpit's, the ship's upper range, the chart's own over them).
    std::optional<content::palette> chart_palette;
    std::vector<std::string> chart_text; ///< the fuel needed, the fuel aboard, unknown, gathering
};

} // namespace starspeed::games::common
