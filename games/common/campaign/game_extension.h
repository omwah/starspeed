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
    /// What a fight won in a cluster past the first does to the species. False if the game has no sheet of its own
    /// (the campaign's applies); `mend` is set if the broken panels are to be mended.
    virtual bool fight_won(campaign&, std::map<std::string, std::int64_t>& /*vars*/, int /*species*/, int /*level*/,
                           bool& /*mend*/) const {
        return false;
    }
    /// The game's own ending, built from the campaign's state (null if its files lack what it needs).
    virtual std::unique_ptr<ui::screen> ending(campaign& g) const = 0;
    /// The game's own status page.
    virtual std::unique_ptr<ui::screen> status_page(campaign& g, screens::status_screen::assets a) const = 0;
};

} // namespace starspeed::games::common
