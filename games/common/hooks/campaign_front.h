#pragma once
#include "games/common/hooks/ids.h"

#include "core/error.h"
#include "games/common/screens/cockpit_menu.h"
#include "games/common/ui/screen.h"

#include <entt/entt.hpp>

#include <filesystem>
#include <memory>
#include <vector>

namespace starspeed::games::hooks {

/// What a game's front end (its title, menus and opening) asks of the campaign. Rule code is not given this.
/// Calls that make screens answer null, or an error, when the copy of the game lacks what they need.
class campaign_front {
public:
    virtual ~campaign_front() = default;

    virtual std::unique_ptr<ui::screen> start_new_game(int cluster) = 0;
    /// As `start_new_game`, from a cockpit menu, whose stars the first cockpit goes on with.
    virtual std::unique_ptr<ui::screen> begin_new_game_from(const screens::cockpit_menu_screen& menu,
                                                            int cluster) = 0;
    /// Loads a saved game of this program.
    virtual core::result<std::unique_ptr<ui::screen>> load_from(const std::filesystem::path& file) = 0;
    /// Starts from a saved game of the original.
    virtual core::result<std::unique_ptr<ui::screen>> import_original_save(const std::filesystem::path& file) = 0;
    virtual std::unique_ptr<ui::screen> make_combat(species_number species, int level, bool approach) = 0;
    /// The cockpit of a ship at rest at a system (`entt::null`: in open space), with no enemy.
    virtual std::unique_ptr<ui::screen> make_cockpit(entt::entity system) = 0;
    /// Forgets what a game played before left outside the world.
    virtual void forget_game() = 0;
    /// Fills a cockpit menu's pictures from the game's files; false when they are not there.
    virtual bool menu_assets(screens::cockpit_menu_screen::assets& assets) = 0;
    /// Gives a cockpit menu what is heard and seen as a game is started from it.
    virtual void set_menu_departure(screens::cockpit_menu_screen& menu) const = 0;
    /// The species that live in a cluster, in the menus' order.
    virtual std::vector<species_number> cluster_species(int cluster) const = 0;
};

} // namespace starspeed::games::hooks
