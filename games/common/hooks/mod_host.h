#pragma once
#include "core/error.h"
#include "core/words.h"
#include "ext/context.h"
#include "games/common/combat/species_makers.h"
#include "games/common/controls/catalog.h"
#include "games/common/hooks/game_kind.h"
#include "games/common/hooks/species_handlers.h"
#include "games/common/ui/ui.h"

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace starspeed::games::hooks {

/// What a module is given while it loads: the one way to register anything. What is registered is
/// put to the module's name. Do not keep a reference to it or to its context; registering draws no
/// random number.
class mod_host {
public:
    virtual ~mod_host() = default;

    /// The module now loading.
    virtual std::string_view id() const = 0;
    /// The kind of game the modules load for (decided as its host was opened).
    virtual game_kind kind() const = 0;
    virtual ext::context& context() = 0;

    /// Adds a flight control layer; one of the same name replaces what was there.
    virtual void register_flight_layer(controls::flight_layer_spec layer) = 0;

    /// Adds an action the player's keys can be bound to; refused as `ui::action_registry::add`
    /// refuses.
    virtual core::result<void> register_action(ui::binding_entry action) = 0;

    /// Gives one of the program's own actions the codes it has by default in this game (the keys of
    /// a game that differs from the original games'); refused as
    /// `ui::action_registry::set_defaults` refuses. A host that has no registry refuses every one.
    virtual core::result<void> set_action_defaults(const std::string& action,
                                                   std::vector<input::input_code> codes) {
        (void)action, (void)codes;
        return core::fail(core::errc::invalid, core::tr("mod_host.host_has_no_actions_give"));
    }

    /// Registers what builds a species' rules, by name; one of the same name replaces what was
    /// there.
    virtual void register_species_maker(std::string name, combat::species_makers::maker make) = 0;
    /// As above, for a species built from the numbers the player's data files hold (see
    /// `combat::species_makers::add_from_files`).
    virtual void register_species_from_files(std::string name,
                                             combat::species_makers::file_maker make) = 0;
    /// Registers the book of the species' ships' numbers the makers read: JSON of the form of
    /// `combat::stats_book::from_text`. A second registration replaces the first; a text that
    /// cannot be read stops the loading of the modules.
    virtual core::result<void> register_ship_stats(std::string_view json_text) = 0;
    /// The makers registered, for whoever looks species up by name: what is registered later is in
    /// it too.
    virtual std::shared_ptr<const combat::species_makers> species_maker_catalog() const = 0;

    /// Registers behaviour a species' data picks by name; one of the same name replaces what was
    /// there.
    virtual void register_aftermath(std::string name, species_handlers::aftermath handler) = 0;
    virtual void register_spared_base(std::string name, species_handlers::spared_base handler) = 0;
    /// As above, for what a cluster's data names.
    virtual void register_story_event(std::string name, species_handlers::story_event handler) = 0;
    virtual void register_stock_rule(std::string name, species_handlers::stock_rule rule) = 0;
    /// Registers what a won fight does to the species' standings (see
    /// `species_handlers::fight_sheet`).
    virtual void register_fight_sheet(species_handlers::fight_sheet sheet) = 0;
    /// Registers what a game adds to its conversations: actions, the words of their "%s", the
    /// world's variables they ask for, the colours of the translator's picture.
    virtual void register_talk_extras(species_handlers::talk_extras extras) = 0;
    /// The handlers registered, for whoever looks them up: what is registered later is in it too.
    virtual std::shared_ptr<const species_handlers> species_handler_catalog() const = 0;

    /// Adds a data file (`species.json`, `clusters.json`, `encounters.json`, `prices.json`,
    /// `game.json`) to the game's data: a species or cluster entry changes the fields it gives, as
    /// a cluster's table of encounters the game has does; a table of prices replaces the one
    /// before. A file that cannot be read stops the loading of the modules.
    virtual core::result<void> add_data(std::string_view file, std::string_view json_text) = 0;

    /// Adds the program's own copy of a data file of a game made of files, where that game's pack
    /// brings none of that name (which is then told at the launch). Where the pack has the file,
    /// what the pack says is the game's, and this copy is not used.
    virtual core::result<void> add_data_the_pack_lacks(std::string_view file,
                                                       std::string_view json_text) {
        return add_data(file, json_text);
    }

    /// Whether the game has its own rules: every rule of the original games that the common module
    /// provides then stops the program if it is reached, so the game's modules must replace each
    /// one.
    virtual bool own_rules() const { return false; }

    /// Installs a behaviour's default.
    template <class T> void provide(std::unique_ptr<T> impl) {
        context().provide<T>(std::move(impl));
    }

    /// Wraps a behaviour in `Forward`, made from the behaviour so far and then `args`.
    template <class Forward, class T, class... Args> void decorate(Args... args) {
        context().decorate<T>(
            [... args = std::move(args)](std::unique_ptr<T> next) mutable -> std::unique_ptr<T> {
                return std::make_unique<Forward>(std::move(next), std::move(args)...);
            });
    }

    template <class Event>
    ext::event_bus::token on(std::function<void(Event&)> handler,
                             int prio = ext::event_bus::normal) {
        return context().on<Event>(std::move(handler), prio);
    }
};

} // namespace starspeed::games::hooks
