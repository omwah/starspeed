#include "games/long_ebb/long_ebb_module.h"

#include "games/common/campaign/game_data_files.h"
#include "games/common/hooks/mod_host.h"
#include "games/common/pack/pack_module.h"
#include "games/long_ebb/long_ebb_rules.h"

#include <array>
#include <stdexcept>
#include <string>
#include <string_view>

namespace starspeed::games::long_ebb {

namespace {

/// The data files the program is given as the module loads, each the game's own: who the species
/// are and what they do, which systems have a cluster's rules, who is met on a journey, and what
/// each species charges. They are read in this order (a price names the game's items, which the
/// launcher read from `rules/items.json` before the modules load).
constexpr std::array<std::string_view, 6> data_files{"species.json",     "clusters.json",
                                                     "encounters.json",  "prices.json",
                                                     "talk_prices.json", "game.json"};

} // namespace

void load_module(hooks::mod_host& host) {
    // The game's title, menus and screens are those its files describe: the pack module brings that
    // front end, as it does for a game that names the common module.
    // (The program's own rules are replaced first, so that what the front end wraps is the game's.)
    replace_rules(host);
    pack::load_module(host);
    for (const std::string_view file : data_files) {
        const auto text = common::shipped_game_data_file(host.id(), file);
        if (text.empty())
            throw std::runtime_error("the game's own data file " + std::string(file) +
                                     " is not in the program");
        if (const auto added = host.add_data(file, text); !added)
            throw std::runtime_error(added.error().message);
    }
}

} // namespace starspeed::games::long_ebb
