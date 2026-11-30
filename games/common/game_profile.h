#pragma once
// What differs between the games the lightspeed engine runs, named by what it changes, so the engine asks
// "does this game rotate its status words?" and never "is this Hyperspeed?". The one place that looks at which
// game it is is `game_profile::for_build`.
#include <cstdint>
#include <optional>
#include <string_view>

namespace starspeed::games {

struct game_profile {
    const char* dialog_set = "species";   ///< which species-dialog table the game uses
    const char* sound_description = "lightspeed"; ///< which shipped AdLib driver description it uses
    std::uint16_t hit_box_table =
        0x888;                   ///< where the collision boxes' table of box lists is in its block
    bool v3_save_layout = false; ///< the original's saved game has the later layout

    /// The profile for a game build, or nothing if the engine does not run it.
    static std::optional<game_profile> for_build(std::string_view id) {
        game_profile p;
        if (id == "lightspeed-1990")
            return p;
        if (!id.starts_with("hyperspeed"))
            return std::nullopt;
        p.dialog_set = "hs_species";
        p.sound_description = "hyperspeed";
        p.hit_box_table = 0xB62;
        p.v3_save_layout = true;
        return p;
    }
};

} // namespace starspeed::games
