#pragma once
// Where a game built on the Lightspeed campaign differs from it, as something the campaign asks: the game gives the
// campaign one of these (see `lightspeed_game::set_extension`) and the campaign's own code names no game.
#include "games/common/screens/status_screen.h"
#include "games/common/ui/screen.h"

#include <cstdint>
#include <map>
#include <memory>
#include <string>

namespace starspeed::games::lightspeed {

class lightspeed_game;

class game_extension {
public:
    virtual ~game_extension() = default;
    /// The races take stock of what the ship has done to them (for a game whose races are driven by events).
    virtual void race_events(std::map<std::string, std::int64_t>& vars) const = 0;
    /// The game's own ending, built from the campaign's state (null if its files lack what it needs).
    virtual std::unique_ptr<ui::screen> ending(lightspeed_game& g) const = 0;
    /// The game's own status page.
    virtual std::unique_ptr<ui::screen> status_page(lightspeed_game& g, screens::status_screen::assets a) const = 0;
};

} // namespace starspeed::games::lightspeed
