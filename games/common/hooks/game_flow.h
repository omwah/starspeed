#pragma once
#include "games/common/hooks/campaign_view.h"
#include "games/common/hooks/ids.h"
#include "games/common/hooks/screen_catalog.h"

#include <entt/entt.hpp>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace starspeed::games::hooks {

/// Something that happened, after which the game says which screen comes next.
struct flow_event {
    enum class kind {
        game_started, ///< a new game has been made (`cluster`)
        arrived,      ///< the ship has come to a system (`system`)
        talk_ended,   ///< a conversation is over (`species`, `system` where there is one)
        fight_ended,  ///< a fight is over (`species`, `level`, `won`)
        ship_lost,    ///< the ship is gone and the pod has come home
        named,        ///< an event of the game's own (`name`)
    };
    kind what = kind::named;
    std::string name;                    ///< for `named`: the game's word for it
    int cluster = 0;                     ///< the cluster being played
    species_number species = no_species; ///< who, for a talk or a fight
    int level = 0;                       ///< for a fight: its level
    bool won = false;                    ///< for a fight: whether the ship won it
    entt::entity system = entt::null;    ///< the system it happened at, if there is one
};

/// Where to go: a screen of the campaign's catalogue by name, with what it is asked for.
struct flow_step {
    std::string screen;
    screen_args args;
};

/// The way the game moves between screens. The campaign tells the service of each event and opens
/// the screen it names; an answer of none leaves the campaign to do what it has always done, which
/// is what the originals' service answers every time. A name the campaign cannot make is refused
/// with a message on the error stream, and the campaign then does what it has always done. Not
/// settled yet.
class game_flow {
public:
    virtual ~game_flow() = default;

    /// The screen that comes next, or none for the campaign's own. Must not change the game.
    virtual std::optional<flow_step> next(campaign_view& view, const flow_event& event) = 0;
};

/// The base of a decorator: whatever is not overridden is asked of the flow underneath.
class game_flow_forward : public game_flow {
public:
    /// `next` must not be null.
    explicit game_flow_forward(std::unique_ptr<game_flow> next) : next_(std::move(next)) {}

    std::optional<flow_step> next(campaign_view& view, const flow_event& event) override {
        return next_->next(view, event);
    }

protected:
    /// The flow underneath.
    game_flow& base() const { return *next_; }

private:
    std::unique_ptr<game_flow> next_;
};

} // namespace starspeed::games::hooks
