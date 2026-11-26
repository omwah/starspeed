#pragma once
// Where a game built on the Lightspeed campaign differs from it, as something the campaign asks: the game gives the
// campaign one of these (see `campaign::set_extension`) and the campaign's own code names no game.
#include "games/common/screens/status_screen.h"
#include "games/common/ui/screen.h"

#include <cstdint>
#include <map>
#include <memory>
#include <string>

namespace starspeed::games::common {

class campaign;

class game_extension {
public:
    virtual ~game_extension() = default;
    /// The races take stock of what the ship has done to them (for a game whose races are driven by events).
    virtual void race_events(std::map<std::string, std::int64_t>& vars) const = 0;
    /// What a conversation with this race has tallied is folded into the race's record (the games that keep such tallies).
    virtual void settle_tally(std::map<std::string, std::int64_t>&, int /*race*/) const {}
    /// What a fight won in a cluster past the first does to the races. False if the game has no sheet of its own
    /// (the campaign's applies); `mend` is set if the broken panels are to be mended.
    virtual bool fight_won(campaign&, std::map<std::string, std::int64_t>& /*vars*/, int /*race*/, int /*level*/,
                           bool& /*mend*/) const {
        return false;
    }
    /// The game's own ending, built from the campaign's state (null if its files lack what it needs).
    virtual std::unique_ptr<ui::screen> ending(campaign& g) const = 0;
    /// The game's own status page.
    virtual std::unique_ptr<ui::screen> status_page(campaign& g, screens::status_screen::assets a) const = 0;
};

} // namespace starspeed::games::common
