#pragma once
#include "core/error.h"
#include "core/rng.h"
#include "core/words.h"
#include "ext/context.h"
#include "ext/mod_discovery.h"
#include "ext/mod_loader.h"
#include "games/common/combat/species_makers.h"
#include "games/common/controls/catalog.h"
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/game_kind.h"
#include "games/common/hooks/host_view.h"
#include "games/common/hooks/mod_states.h"
#include "games/common/hooks/script_requests.h"
#include "games/common/hooks/species_handlers.h"
#include "games/common/module/builtin_module.h"
#include "games/common/ui/ui.h"
#include "save/save.h"
#include "vfs/vfs.h"

#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace starspeed::games::common {
class campaign;
}

namespace starspeed::games::host {

/// What a run of the program is made of, outside the screens: the player's files and what was found in them, the
/// registry and the events modules register with, the mod loader, the one stream of random numbers, and the game
/// that was loaded.
class game_host final : public hooks::host_view {
public:
    /// Looks at `files` (the player's game directory, with any data mods over it), which must
    /// outlive the host, for one of the original games, which runs on its module besides the common
    /// one. (The original games' side finds them: original_run.cpp.)
    static core::result<std::unique_ptr<game_host>> open(const vfs::vfs& files);
    /// The same for a pack in `files`, which runs on the module `game_module`, besides the common
    /// one.
    static std::unique_ptr<game_host> open_pack(const vfs::vfs& files, std::string game_module);

    game_host(const game_host&) = delete;
    game_host& operator=(const game_host&) = delete;

    const vfs::vfs& files() const override { return files_; }
    ext::registry& hooks() override { return services_; }
    /// The id of the built-in module the game runs on, besides the common one.
    const std::string& game_module() const { return game_module_; }
    /// The kind of game: an original game's (`open`) or a pack's (`open_pack`).
    hooks::game_kind kind() const { return kind_; }
    /// The game's data, for what sets it before the modules load (a pack's options).
    hooks::game_data& data_to_set() { return data_; }
    ext::registry& services() { return services_; }
    ext::event_bus& events() override { return events_; }
    /// Runs the common module and then the detected game's, out of `table`, then the player's mods. Draws no random
    /// number.
    core::result<void> load_modules(std::span<const builtin_module> table, const ext::player_mods& mods = {});
    /// The player's mods that have loaded, as a saved game lists them (never the built-in modules).
    std::vector<std::string> notices_;
    const std::vector<save::mod_record>& player_mod_records() const { return records_; }
    /// Where the scripts' requests are queued (hooks/script_requests.h).
    const std::shared_ptr<hooks::script_requests>& requests() const { return requests_; }
    /// What the loaded mods keep with a game (null: none of them keeps anything).
    const std::shared_ptr<hooks::mod_states>& mod_states() const { return mod_states_; }
    /// Runs the text of a Lua script in the state of the game's own script
    /// (`lua_mod_loader::run_in_own_script`); `named` is what its errors call it.
    core::result<void> run_script(std::string_view text, const std::string& named) {
        return run_script_(text, named);
    }
    /// The ids of the player's mods that have loaded, and of those among them whose code was not run.
    const std::vector<std::string>& player_loaded() const { return loader_.player_loaded(); }
    const std::vector<std::string>& skipped() const { return loader_.skipped(); }
    /// What the makers of the loaded mods are to be told, a line each.
    const std::vector<std::string>& notices() const { return notices_; }
    /// The ids of what has loaded, in load order.
    const std::vector<std::string>& loaded() const { return loader_.loaded(); }
    /// The flight control layers the modules have registered.
    const controls::flight_layer_catalog& flight_layers() const { return flight_layers_; }
    /// The actions the player's keys can be bound to, the program's own and those registered.
    std::shared_ptr<const ui::action_registry> actions() const { return actions_; }
    /// The same, for what sets their default keys after the modules have loaded (a pack's
    /// `[bindings]`), before anything asks for them.
    ui::action_registry& actions_to_set() { return *actions_; }
    /// What builds each species' rules, as the modules have registered it.
    const combat::species_makers& species_maker_catalog() const { return *species_makers_; }
    /// The behaviour species' data picks by name, as the modules have registered it.
    const hooks::species_handlers& species_handler_catalog() const { return *handlers_; }
    /// The game's data, as the modules have given it.
    const hooks::game_data& data() const { return data_; }
    /// The game's one stream of random numbers: whoever loads a game gives it this handle.
    core::shared_rng& random() { return random_; }
    core::shared_rng random() const override { return random_; }

    /// Keeps the loaded campaign for as long as the host lives. Once, and before the game's front
    /// end or screen catalogue is asked for anything: a game's own screens hold on to the campaign
    /// they first find here.
    template <class Campaign> Campaign* keep(std::unique_ptr<Campaign> campaign) {
        static_assert(std::is_same_v<Campaign, common::campaign>);
        Campaign* const kept = campaign.get();
        campaign_ = std::move(campaign);
        return kept;
    }
    common::campaign* campaign() const { return campaign_.get(); }
    /// Why the campaign could not be loaded, for whoever cannot do without it (empty: nothing was
    /// said).
    void no_campaign(std::string why) { no_campaign_ = std::move(why); }
    const std::string& why_no_campaign() const { return no_campaign_; }

private:
    game_host(const vfs::vfs& files, std::string game_module, hooks::game_kind kind)
        : files_(files), game_module_(std::move(game_module)), kind_(kind) {}
    /// Whether each system `prices.json` gives prices of its own is one of the game's clusters'.
    core::result<void> check_price_systems() const;
    /// A system as the pack's files number it.
    struct numbered_system {
        int cluster = 0, number = 0;
        std::string key;    ///< what other files call it, in small letters (`trade::system_key`)
        std::string called; ///< the same as its file spells it
    };
    /// The systems of the pack's clusters (`clusters/<n>.json`), cluster by cluster; none where a
    /// file cannot be read, which is told as it is read for the game.
    std::optional<std::vector<numbered_system>> systems_in_files() const;
    /// The number of the system the files call `name`, for a script (`ss.system`): in the cluster
    /// being played, or with no game the first cluster that has it. None where only another
    /// cluster has it; an error where none has.
    core::result<std::optional<int>> system_called(std::string_view name);
    core::result<void> add_data_of(const ext::found_mod& mod);
    /// Whether every trade table that a conversation (`dialog/*.json`) opens by name
    /// (`trade_special:<name>`) is one the game gives in `talk_prices.json`.
    core::result<void> check_talk_tables() const;

    const vfs::vfs& files_;
    std::string game_module_;
    hooks::game_kind kind_;
    ext::registry services_;
    ext::event_bus events_;
    ext::module_loader loader_;
    controls::flight_layer_catalog flight_layers_;
    std::shared_ptr<ui::action_registry> actions_ = std::make_shared<ui::action_registry>();
    std::shared_ptr<combat::species_makers> species_makers_ = std::make_shared<combat::species_makers>();
    std::shared_ptr<hooks::species_handlers> handlers_ =
        std::make_shared<hooks::species_handlers>();
    std::vector<save::mod_record> records_;
    std::shared_ptr<hooks::mod_states> mod_states_;
    std::function<core::result<void>(std::string_view, const std::string&)> run_script_ =
        [](std::string_view, const std::string&) -> core::result<void> {
        return core::fail(core::errc::unsupported, core::tr("game_host.no_scripts_in_this_build"));
    };
    std::shared_ptr<hooks::script_requests> requests_ = std::make_shared<hooks::script_requests>();
    hooks::game_data data_;
    core::result<void> data_read_;
    core::shared_rng random_;
    std::string no_campaign_;
    /// `systems_in_files` as the scripts ask for it, read once.
    std::optional<std::vector<numbered_system>> systems_read_;
    std::shared_ptr<common::campaign> campaign_; ///< last: it may use everything above
};

} // namespace starspeed::games::host
