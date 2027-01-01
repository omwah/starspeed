#pragma once
// A part of the scripts' API that a side of the program gives, beside what every game's scripts
// have: the wide side gives the packs' 3D scenes (`ss.scene3d`, lua_scene3d.h), rooms
// (`ss.room`, lua_room.h) and the models in flight (`ss.flight`, lua_flight.h). The loader makes
// each part once, from what all mods' parts share, in the order the top level gives them
// (`lua_sources::parts`), gives each mod each part's functions in that order, and asks them for the
// scenes and rooms the scripts registered.

#include "games/common/hooks/campaign_view.h"
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/room_scripts.h"
#include "games/common/hooks/scene3d_scripts.h"
#include "games/common/hooks/script_requests.h"
#include "games/common/screens/model_order.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace starspeed::script {
class lua_runtime;
class lua_mod;
} // namespace starspeed::script

namespace starspeed::games::script {

/// What every mod's parts share, as the loader gives it.
struct lua_part_sources {
    starspeed::script::lua_runtime* runtime = nullptr;
    std::shared_ptr<hooks::script_requests> requests;
    const hooks::game_data* data = nullptr;
    /// The game's variables, at the time of a call (null: no game is being played).
    std::function<hooks::variable_map*()> variables;
    std::weak_ptr<const void> there; ///< gone when the loader is
    /// The place of the system the ship is at (`ss.ship_system`; none: no game is being played).
    std::function<std::optional<int>()> ship_system{};
    /// Has a model of the cockpit's world move (`lua_sources::order_model`).
    std::function<screens::model_answer(const screens::model_order&)> order_model{};
};

class lua_part {
public:
    virtual ~lua_part() = default;
    /// Gives `mod` the part's functions; `unsettled` is told of a part that is not settled as the
    /// mod uses it.
    virtual void give(starspeed::script::lua_mod& mod,
                      const std::function<void(std::string_view)>& unsettled) = 0;
    /// `mod` has registered the action `name` (its whole name), a key of the mod's in the rooms.
    virtual void room_action(const starspeed::script::lua_mod& mod, const std::string& name) {
        static_cast<void>(mod), static_cast<void>(name);
    }
    /// `mod` has registered the action `name` (its whole name) of its conversations: the function
    /// at `function` of its stack, which a script of the part's may call too.
    virtual void talk_action(starspeed::script::lua_mod& mod, const std::string& name,
                             int function) {
        static_cast<void>(mod), static_cast<void>(name), static_cast<void>(function);
    }
    /// Forgets what `mod` registered (its loading failed, and nothing it registered is to run).
    virtual void forget(const starspeed::script::lua_mod& mod) = 0;
    /// The 3D scenes registered through the part, as the game finds them (null: it has none).
    virtual std::unique_ptr<hooks::scene3d_scripts> scenes3d() const { return nullptr; }
    /// The rooms registered through the part, as the game finds them (null: it has none).
    virtual std::unique_ptr<hooks::room_scripts> rooms() const { return nullptr; }
};

/// What makes a part (one of the side's, given by the top level).
using lua_part_maker = std::unique_ptr<lua_part> (*)(const lua_part_sources& sources);

} // namespace starspeed::games::script
