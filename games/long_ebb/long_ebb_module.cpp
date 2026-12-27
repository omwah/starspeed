#include "games/long_ebb/long_ebb_module.h"

#include "games/common/campaign/game_data_files.h"
#include "games/common/hooks/mod_host.h"
#include "games/long_ebb/long_ebb_rules.h"
#include "games/wide/pack/pack_module.h"

#include <array>
#include <stdexcept>
#include <string>
#include <string_view>

namespace starspeed::games::long_ebb {

namespace {

/// The data files the program is given as the module loads, each the game's own: who the species
/// are and what they do, which systems have a cluster's rules, who is met on a journey, and what
/// each species charges. The pack's own files are the game's; these copies stand in for a file the
/// pack does not have. They are read in this order (a price names the game's items, which the
/// launcher read from `rules/items.json` before the modules load).
constexpr std::array<std::string_view, 6> data_files{"species.json",     "clusters.json",
                                                     "encounters.json",  "prices.json",
                                                     "talk_prices.json", "game.json"};

} // namespace

const std::vector<std::pair<std::string, std::vector<std::string>>>& action_defaults() {
    // W and S heave, A and D sway, Q and E roll (the pad's d-pad, West and North buttons too), R
    // and F are the surge thrusters' (a burst ahead and astern; the throttle keeps = and -). What
    // was on those keys is moved: the spindrive to J (Alt-J the emergency drive; with the engine
    // room to Tab, the fighter to H (Alt-H is still the attitude hold), the kamikaze to M, and with
    // Ctrl held: J the jettison, R the recall, D the detail and M the match speed. The airplane
    // steering has no key (it is in the Settings, under Controls). V looks out of the cabin's next
    // window (Alt-V stays the program's sound switch).
    static const std::vector<std::pair<std::string, std::vector<std::string>>> table{
        {"flight.heave_up", {"key:w", "pad:dpad_up"}},
        {"flight.heave_down", {"key:s", "pad:dpad_down"}},
        {"flight.sway_left", {"key:a", "pad:dpad_left"}},
        {"flight.sway_right", {"key:d", "pad:dpad_right"}},
        {"flight.roll_left", {"key:q", "pad:west"}},
        {"flight.roll_right", {"key:e", "pad:north"}},
        {"flight.surge_forward", {"key:r"}},
        {"flight.surge_back", {"key:f"}},
        {"flight.throttle_up", {"key:=", "key:keypad_+"}},
        {"flight.throttle_down", {"key:_", "key:keypad__"}},
        {"flight.spindrive", {"key:j"}},
        {"flight.engine_room", {"key:tab"}},
        {"flight.fighter", {"key:h"}},
        {"flight.kamikaze", {"key:m"}},
        {"flight.missile_return", {"key:r"}},
        {"flight.detail", {"key:d"}},
        {"flight.match_speed", {"key:m"}},
        {"flight.airplane", {}},
        {"flight.window_next", {"key:v"}},
    };
    return table;
}

void load_module(hooks::mod_host& host) {
    // The game's title, menus and screens are those its files describe: the pack module brings that
    // front end, as it does for a game that names the common module.
    // (The program's own rules are replaced first, so that what the front end wraps is the game's.)
    replace_rules(host);
    pack::load_module(host);
    for (const auto& [action, codes] : action_defaults())
        if (const auto given = host.set_action_defaults(action, codes); !given)
            throw std::runtime_error(given.error().message);
    for (const std::string_view file : data_files) {
        const auto text = common::shipped_game_data_file(host.id(), file);
        if (text.empty())
            throw std::runtime_error("the game's own data file " + std::string(file) +
                                     " is not in the program");
        if (const auto added = host.add_data_the_pack_lacks(file, text); !added)
            throw std::runtime_error(added.error().message);
    }
}

} // namespace starspeed::games::long_ebb
