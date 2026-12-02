#pragma once
// The campaign's ending subsystem. The endings, and the status page that leads up to them.
#include "content/content.h"
#include "games/common/campaign/ending_layout.h"
#include "games/common/campaign/subsystem.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::games::common {

/// The endings, and the status page that leads up to them.
class ending_subsystem final : public campaign_subsystem {
public:
    static constexpr std::string_view subsystem_name = subsystem_names::ending;
    std::string_view name() const override { return subsystem_name; }

    // What it keeps.
    std::optional<ending_layout> layout; ///< where the ending puts what it shows
    std::string ending_picture_name;
    std::vector<std::uint8_t>
        ending_presence; ///< which species live in which cluster (3 bytes a species)
    std::vector<std::string> ending_program_words;
    std::vector<std::string>
        congratulation; ///< Hyperspeed's page for a cluster ready for its colony
    std::vector<int> status_goals, status_divisors; ///< Hyperspeed: by cluster (the status page)
    std::vector<std::string> status_words;
    std::optional<content::palette> status_palette;
    std::string status_picture_name;
    std::vector<std::string>
        fourth_names; ///< Hyperspeed: the worlds the fourth cluster's fights are told apart by
};

} // namespace starspeed::games::common
