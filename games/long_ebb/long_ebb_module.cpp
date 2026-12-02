#include "games/long_ebb/long_ebb_module.h"

#include "games/common/pack/pack_module.h"

namespace starspeed::games::long_ebb {

void load_module(hooks::mod_host& host) {
    // The game's title, menus and screens are those its files describe: the pack module brings that
    // front end, as it does for a game that names the common module. Nothing of the game is in
    // code yet that its files do not give; what follows here is added as each part is built:
    //  - its rules (days and legs, the deal, attacks, meetings, mining) and the ship's arithmetic,
    //  - the talk actions that take parts and fuel, and the story event that drowns systems,
    //  - the ending's outcome and its page,
    //  - the front end's start (the Warden's talk) and arrival at a system.
    pack::load_module(host);
}

} // namespace starspeed::games::long_ebb
