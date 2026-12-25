#pragma once
// What the wide world's fights are dressed with, from a pack's data: a system's bodies, placed in
// the fight's space with the wide world's whole-number maths, and the art of the fight's blows. The
// campaign asks the maker the top level gives the game's rules (`common::side_makers`); the wide
// side makes it (`make_wide_fight_parts`, wide_fight_parts_maker.h).

#include "content/content.h"
#include "games/common/combat/fight_effects.h"
#include "games/common/screens/scenery_bodies.h"
#include "games/common/supply/body_layout.h"
#include "games/common/supply/content_source.h"

#include <array>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::screens {

struct blow_art;

class wide_fight_parts {
public:
    virtual ~wide_fight_parts() = default;
    /// The bodies of the system named `name` (in small letters), whose place in the pack's
    /// `scenery.models` is `place`, seen in `direction` (any length): see `system_look`. `turned`
    /// gives a body (by its id) a starting turn of its own in place of the data's, `moved` a place
    /// of its own on the system's map in place of the scenery's (body_layout.h).
    virtual system_look
    look_of_system(const supply::content_source& content,
                   const supply::cockpit_content::scenery_look& look, const std::string& name,
                   const supply::cockpit_content::scenery_look::models_look::place& place,
                   const std::array<int, 3>& direction,
                   const std::map<std::string, int, std::less<>>& turned,
                   const supply::body_places& moved) const = 0;
    /// The blows' art of `effects`, cut from `picture` by the cuts `cuts` (the text of its
    /// .cuts.json); null with `wrong` set where the cuts cannot be read. `lacks` is what the cuts
    /// have none of that `effects` asks for.
    virtual std::shared_ptr<const blow_art>
    read_blow_art(std::string_view cuts, const content::image& picture,
                  const combat::fight_effects& effects, std::string& wrong,
                  std::vector<std::string>& lacks) const = 0;
};

} // namespace starspeed::games::screens
