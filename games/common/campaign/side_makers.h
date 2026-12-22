#pragma once
// What the top level gives a game's rules for the parts each side of the program makes: the
// cockpits of its fights, and the original games' opening movie and saved games. The table of
// built-in modules gives those of both sides (`games::make_side_makers`); a campaign of an original
// game run without modules is given the original games' (`originals::default_rules`).

#include "ext/context.h"
#include "games/common/campaign/original_saves.h"
#include "games/common/screens/cockpit_maker.h"
#include "games/common/screens/opening_maker.h"

#include <cstddef>
#include <memory>

namespace starspeed::games::common {

struct side_makers {
    side_makers() = default;
    side_makers(std::nullptr_t) {}
    /// (Only the cockpits: what a test of a fight needs.)
    side_makers(std::unique_ptr<screens::cockpit_maker> made) // NOLINT(google-explicit-constructor)
        : cockpits(std::move(made)) {}

    std::unique_ptr<screens::cockpit_maker> cockpits; ///< the cockpits of the game's fights
    std::unique_ptr<screens::opening_maker> openings; ///< the opening movie and the arrival
    std::unique_ptr<original_saves> saves;            ///< the original's saved games
};

/// Provides each maker `makers` holds as a service of `context` (none held: none provided).
void provide_side_makers(ext::context& context, side_makers makers);

} // namespace starspeed::games::common
