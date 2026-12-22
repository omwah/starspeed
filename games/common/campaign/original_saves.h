#pragma once
// The saved games of the original games (`*.SAV`), which a campaign writes and reads through what
// the top level gives its rules (`common::side_makers`): the original games' side does it
// (`make_original_saves`, original_campaign.h).

#include "core/error.h"
#include "games/common/ui/screen.h"

#include <filesystem>
#include <memory>

namespace starspeed::games::common {

class campaign;

class original_saves {
public:
    virtual ~original_saves() = default;
    /// Writes the game `game` is playing to `file` as the original's saved game.
    virtual core::result<void> write(campaign& game, const std::filesystem::path& file) const = 0;
    /// Takes the original's saved game in `file` into `game`; the screen it resumes at.
    virtual core::result<std::unique_ptr<ui::screen>> read(campaign& game,
                                                           const std::filesystem::path& file) const = 0;
};

} // namespace starspeed::games::common
