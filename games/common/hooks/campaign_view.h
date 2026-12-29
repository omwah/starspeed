#pragma once
#include "content/tables.h"
#include "core/rng.h"
#include "games/common/combat/ship_model.h"
#include "games/common/combat/ship_systems.h"
#include "games/common/hooks/ids.h"
#include "games/common/trade/trade.h"

#include <cstdint>
#include <entt/entt.hpp>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::ui {
class screen;
}
namespace starspeed::games::screens {
struct page_source;
}

namespace starspeed::games::hooks {

struct species_traits;
struct game_data;

/// The world's named integers (the player entity's variables).
using variable_map = std::map<std::string, std::int64_t>;
/// What the variables that hold the scripts' timers begin with: `mod_timer.<mod>.<name>`.
inline const std::string timer_prefix = "mod_timer.";

/// A running campaign as rule code sees it. A reference is good for the call it is given to.
class campaign_view {
public:
    virtual ~campaign_view() = default;

    virtual entt::registry& world() = 0;
    virtual variable_map& vars() = 0;
    /// The cluster the ship is in, from 1.
    virtual int cluster() const = 0;
    /// The cluster's systems in the order of the cluster's file.
    virtual std::vector<entt::entity> systems() const = 0;
    /// How many systems of a species are still its own.
    virtual int live_worlds(species_number species) const = 0;
    virtual bool treaty_with(species_number species) const = 0;
    /// The player's ship as the last fight left it, of the original games' shape: a game that
    /// gives its own ship (`rules/ship.json`) has none, and its modules ask `player_model`.
    virtual combat::ship_systems& player_ship() = 0;
    /// The same ship, whatever its shape (a game of its own shape's modules ask this one; the
    /// answer for a view that has no ship is a failure).
    virtual combat::ship_model& player_model() {
        throw std::logic_error("this view has no ship model");
    }
    virtual trade::holdings& cargo() = 0;

    /// The game's one stream of random numbers.
    virtual core::rng& random() = 0;
    virtual const content::string_table& strings() const = 0;
    /// Ticks since the game began (saved with it).
    virtual std::uint64_t ticks() const = 0;
    /// How many of each resource the cluster being played asks for.
    virtual int resource_goal() = 0;
    /// The species of that name, or `no_species`.
    virtual species_number species_of(std::string_view name) const = 0;
    /// What is known of a species (null for one the game does not have).
    virtual const species_traits* traits(species_number species) const = 0;
    virtual const game_data& data() const = 0;

    /// What puts a mod's page up in the cockpit's dark view (empty: the game cannot). Unlike the
    /// view, it is good for as long as the campaign is.
    virtual std::function<std::unique_ptr<ui::screen>(screens::page_source)> page_maker() {
        return {};
    }

    /// What enters the room `room` by its entry `entry` over a system's page, for the page to put
    /// over itself (empty: the game cannot). A game saved in it resumes on that page. Good for as
    /// long as the campaign is.
    virtual std::function<std::unique_ptr<ui::screen>()>
    room_over_system_page(std::string /*room*/, std::string /*entry*/) {
        return {};
    }
};

} // namespace starspeed::games::hooks
