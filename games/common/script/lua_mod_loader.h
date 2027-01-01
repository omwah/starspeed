#pragma once
/// Loading mods written in Lua (`kind = "lua"`): each runs in a state of the engine's runtime, with
/// the game's functions in its `starspeed` table:
///
/// - `ss.vars.get(name)`, `ss.vars.set(name, value)`, `ss.vars.add(name, amount)`: the world's
///   named integers (and texts). Any may be read; a mod writes only its own, `mod.<id>.<name>` (a
///   name without that beginning is given it), as numbers; the game's own script writes any by its
///   whole name, a number or a text, with `ss.vars.set_any(name, value)` and
///   `ss.vars.add_any(name, amount)` (experimental);
/// - `ss.scene3d(name, opts, fn)` and `ss.play_scene3d(name, args, opts)`: 3D scenes
///   (lua_scene3d.h), and `ss.room(name, opts, fn)` and `ss.room_open(name, args)`: rooms
///   (lua_room.h), where the top level gives the loader the wide side's parts (lua_parts.h);
/// - `ss.timer.start(name, ticks)`, `ss.timer.stop(name)`, `ss.timer.left(name)`: timers that the
///   cockpit's clock counts down, told as the event `timer_ended`;
/// - `ss.on(event, fn)`: `fn(e)` hears an event (hooks/events.h); an event that can be called off
/// is, if `fn` sets
///   `e.cancelled`. A handler of what is told while a fight is on (`fight_started`, and any event
///   while a screen holds a fight) draws no random number. `ss.on("named:<name>", fn)` hears what a
///   script emits;
/// - `ss.emit(name, table)`: tells every script that hears `named:<name>` (this one too), after the
///   handlers of the event being told, or at the end of the tick, breadth first; each handler is
///   given a copy, made in its own state under its limits (one it has no room for is not told);
///   the counts of a tick are bounded by `most_queued_a_tick` and `most_copied_a_tick`;
/// - `ss.screen.open(name, with)`, `ss.talk.open(species)`, `ss.flow.raise(name)`, `ss.sound(cue)`,
///   `ss.music(cue)`: requests, queued (hooks/script_requests.h); `ss.autosave()`: the game's
///   automatic save, made at the next moment the game may be saved;
/// - `ss.override(rule, fn)`: lays `fn(base, args)` over one of the game's rules (lua_hooks.h,
///   hooks/hook_points.h);
/// - `ss.page(name, fn)`, `ss.menu_line(menu, {label=, opens=})` and a fourth argument of
/// `ss.register_action`
///   naming a page: pages of the mod's own, which the player opens from the `"main_menu"` or
///   `"pause_menu"` or by the action's key (lua_pages.h; not settled yet);
/// - `ss.register_action(name, codes, group, opens)`: adds `mod.<id>.<name>` to the actions the
/// player's keys can be bound to,
///   with codes such as `"key:z"`, used in a `"fight"`, in `"menus"`, in `"both"`, on the
///   `"chart"` or in a `"room"` (whose script hears it by `r.on_key`, lua_room.h);
/// - `ss.game`: `module`, `api`, `clusters` (their numbers), `species_list` (`number` and `name`
/// of each) and `items` (`number`, from 0 as the events give an item, `id` and `name` of each);
/// - `ss.system(name)`: the number of the system the game's files call `name` (experimental);
/// - `ss.system_name(index)`: the name of the system at that place (from 0) of the cluster being
///   played, as the events give a system, or nil (experimental);
/// - `ss.system_visited(index)`, `ss.ship_system()`: whether the ship has been to that system, and
///   the place of the system it is at (-1: none), or nil with no game (experimental);
/// - `ss.data(name)`: what the game's file `data/<name>.json` holds, as new tables (experimental;
///   supply/pack_data.h).
///
/// - `ss.store`: a table of the mod's own, which a saved game keeps with the mod's version
/// (lua_store.h says what it may
///   hold). It is as it was when the mod had loaded in a new game, and as the saved game has it in
///   a loaded one, from before `game_started` and `game_loaded` are told. Its tables are filled
///   anew then: keep hold of `ss.store`, not of a table inside it. A store that cannot be written
///   switches its mod off, and the game is saved without it. A mod switched off for another reason
///   keeps its store, which is saved.
///
/// What registers (`ss.on`, `ss.override`, `ss.register_action`) is done by the main chunk. An
/// error while it runs stops the loading; an error later switches the mod off.
#include "core/rng.h"
#include "ext/mod_discovery.h"
#include "ext/mod_loader.h"
#include "games/common/hooks/campaign_view.h"
#include "games/common/hooks/events.h"
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/mod_host.h"
#include "games/common/hooks/mod_states.h"
#include "games/common/hooks/room_scripts.h"
#include "games/common/hooks/scene3d_scripts.h"
#include "games/common/hooks/script_requests.h"
#include "games/common/screens/chart_overlay.h"
#include "games/common/script/lua_parts.h"
#include "games/common/script/lua_species_binding.h"
#include "games/common/ui/colour_places.h"
#include "games/common/world/text_variables.h"
#include "script/lua_runtime.h"

#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::script {

struct lua_pages;
struct lua_named_events;

/// What the loader needs of the program.
struct lua_sources {
    core::shared_rng stream; ///< the game's one stream
    /// What a mod registers through while it loads.
    std::function<std::unique_ptr<hooks::mod_host>(ext::context&)> make_host;
    /// The world's named integers, at the time of a call (null: no game is being played).
    std::function<hooks::variable_map*()> variables;
    /// The world's variables that hold text, beside them (null: no game is being played).
    std::function<text_map*()> texts;
    /// What a socket of the declared ship holds (`ss.ship.socket`): the id of the item fitted
    /// (empty: none), whether it works and whether a hit knocked it out. Nothing if there is no
    /// such socket or no declared ship.
    struct socket_view {
        std::string part;
        bool working = false, hit = false;
    };
    std::function<std::optional<socket_view>(std::string_view bay, int index)> ship_socket;
    /// How many of an item the hold carries (`ss.hold.count`); nothing, with why, where it cannot
    /// be counted.
    std::function<std::optional<long long>(std::string_view item, std::string& why)> hold_count;
    /// The name of the system at a place in the cluster being played (`ss.system_name`; with no
    /// game begun, the cluster a game would begin in): nothing where there is none.
    std::function<std::optional<std::string>(int index)> system_name;
    /// The number of the system the game's files call `name` (`ss.system`): nothing where only a
    /// cluster not being played has it, an error where none has.
    std::function<core::result<std::optional<int>>(std::string_view name)> system_called;
    /// Whether the ship has been to the system at a place (`ss.system_visited`): nothing where
    /// there is none or no game is being played.
    std::function<std::optional<bool>(int index)> system_visited;
    /// The place of the system the ship is at, -1 at none (`ss.ship_system`): nothing with no
    /// game being played.
    std::function<std::optional<int>()> ship_system;
    /// Puts the ship in a docking port of the system it is at, by the port's name
    /// (`ss.dock_ship`): false with why it is not put there. None: no game is being played.
    std::function<bool(std::string_view port, std::string& why)> dock_ship;
    /// Has a model of the cockpit's world move (`ss.flight`). None: no game is being played.
    std::function<screens::model_answer(const screens::model_order& order)> order_model;
    /// Offers a call that rings in the cockpit (`ss.offer_call`): false with why it is not.
    std::function<bool(int species, bool story, int system, int ring_ticks, int again_ticks,
                       std::string& why)>
        offer_call;
    /// The species whose call is offered (`ss.offered_call`; none).
    std::function<std::optional<int>()> offered_call;
    /// Takes the offer back (`ss.cancel_call`).
    std::function<void()> cancel_call;
    /// Sets a mod's mark on the chart by a system, or takes it away (`ss.chart_mark`): false with
    /// no game, or no such system.
    std::function<bool(std::string_view mod, int system,
                       const std::optional<screens::chart_mark>& mark)>
        chart_mark;
    /// The colours the game's content names (null: it names none).
    std::function<const ui::colour_names*()> colour_names;
    /// Leaves a line for the cockpit's console, or puts it there `now` (`ss.notice`): false where
    /// it is not kept, or not shown.
    std::function<bool(std::string_view line, bool now)> notice;
    /// The name of the docking port that holds the ship now (`ss.docked_port`): empty where none
    /// does, or no game is being played.
    std::function<std::string()> docked_port;
    /// Whether the game has the model `<set>:<mesh>` (`ss.has_model`; none: it has none).
    std::function<bool(std::string_view model)> has_model;
    /// The text of a file of the game's, as the mods over it leave it (`ss.data`; none: it has no
    /// files).
    std::function<core::result<std::string>(const std::string& path)> read_file;
    const hooks::game_data* data = nullptr; ///< the game's data, which `ss.game` shows
    std::string game_module;                ///< the id of the game's module
    /// The most instructions a call into a mod may run, as the game says (0: no limit). A tool's
    /// own limit (`core::tool_script_limit`) is over it.
    std::uint64_t script_instructions = 0;
    /// Writes a line of a mod's (none given: to the error output).
    std::function<void(std::string_view mod, std::string_view line)> log;
    /// Where the scripts' requests are queued (none given: a queue of the loader's own).
    std::shared_ptr<hooks::script_requests> requests;
    /// The parts of the API the sides of the program give (lua_parts.h: the wide side's 3D scenes
    /// and rooms), in the order each mod is given them (none: the scripts have none).
    std::vector<lua_part_maker> parts;
    /// The worlds a mod's species functions fly (`ss.species`; lua_species_binding.h: the flat
    /// world of the original games' side, the wide one of the wide side), given by the top level
    /// (none: a species' functions fly none).
    std::vector<const lua_world*> worlds;
};

/// The names of the events a mod can hear (`ss.on`).
std::vector<std::string_view> event_names();
/// Each of those events with its kind and the names of its fields, as its description gives them.
struct event_shape {
    std::string_view name;
    hooks::event_kind kind = hooks::event_kind::notice;
    std::vector<std::string_view> fields;
};
std::vector<event_shape> event_shapes();

class lua_mod_loader final : public ext::code_loader, public hooks::mod_states {
public:
    /// `mods` are where the mods' files are.
    lua_mod_loader(lua_sources sources, const std::vector<ext::found_mod>& mods);

    ext::mod_kind kind() const override { return ext::mod_kind::lua; }
    core::result<void> load(const ext::mod_manifest& mod, ext::context& ctx) override;
    /// Gives every mod `ss.game` again, from the data as it now stands: once all of it is read.
    void finish();

    /// Runs `text` in the state of the game's own script, as if a handler of its own ran it, and
    /// then delivers the scripts' own events it raised. An error has the script's words and the
    /// calls that led to it; `named` is what they call the script.
    core::result<void> run_in_own_script(std::string_view text, const std::string& named);

    void new_game() override;
    nlohmann::json restore(const nlohmann::json& saved) override;
    bool holds_state() override;
    nlohmann::json collect() override;

    /// The state of a mod that was loaded (null: none).
    starspeed::script::lua_mod* mod(std::string_view id) { return runtime_.mod(id); }
    /// The runtime the mods run in (their threads: `on_thread_end`).
    starspeed::script::lua_runtime& runtime() { return runtime_; }
    /// Where the scripts' requests are queued.
    const std::shared_ptr<hooks::script_requests>& requests() const { return sources_.requests; }
    /// The 3D scenes the scripts register (`ss.scene3d`), as the game finds them by name (null:
    /// no part the loader was given registers them).
    std::unique_ptr<hooks::scene3d_scripts> scenes3d() const;
    /// The rooms the scripts register (`ss.room`), as the game finds them by name (null: no part
    /// the loader was given registers them).
    std::unique_ptr<hooks::room_scripts> rooms() const;

    /// The scripts' own events queued in one tick past which the rest of that tick's are dropped (a
    /// technical ceiling, against a loop of `ss.emit`).
    static constexpr int most_queued_a_tick = 10'000;
    /// What the copies of the scripts' own events may come to in one tick, past which the rest of
    /// that tick's are dropped (a technical ceiling, against copies that would run out of memory):
    /// each value counts 16 bytes and each string its length besides, once for each handler.
    static constexpr std::size_t most_copied_a_tick = std::size_t{256} << 20;

private:
    core::result<std::string> read(std::string_view mod, std::string_view path) const;
    /// What the data file called `name` holds (`ss.data`), read once.
    core::result<std::shared_ptr<const nlohmann::json>> data_file(std::string_view name);
    /// `says_experimental`: the mod's manifest says it uses parts that are not settled.
    void give_functions(starspeed::script::lua_mod& mod, const std::shared_ptr<lua_pages>& pages,
                        bool says_experimental);
    void give_game(starspeed::script::lua_mod& mod) const;
    /// `ss.screen.open`, `ss.talk.open`, `ss.flow.raise`, `ss.sound` and `ss.music`.
    /// (`unsettled` tells a mod that does not say it is experimental of what it uses.)
    void give_requests(starspeed::script::lua_mod& mod,
                       const std::function<void(std::string_view)>& unsettled);

    lua_sources sources_;
    std::map<std::string, std::filesystem::path, std::less<>> directories_;
    /// A mod that has loaded.
    struct loaded_mod {
        std::string id, version;
        nlohmann::json first_store; ///< its store as the main chunk left it
    };
    std::vector<loaded_mod> loaded_;
    std::map<std::string, std::shared_ptr<const nlohmann::json>> data_files_; ///< by path
    hooks::mod_host* registering_ = nullptr; ///< what the mod now loading registers through
    starspeed::script::lua_runtime runtime_;
    std::shared_ptr<lua_named_events> named_;
    std::vector<std::unique_ptr<lua_part>> parts_; ///< made from `lua_sources::parts`, in order
    /// The game's own script: it writes any of the game's variables, not only its own.
    std::set<std::string, std::less<>> own_scripts_;
    std::shared_ptr<const void> there_ = std::make_shared<char>(); ///< gone when the loader is
};

} // namespace starspeed::games::script
