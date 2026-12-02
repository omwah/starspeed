#pragma once
#include "content/cluster.h"
#include "content/content.h"
#include "content/tables.h"
#include "core/error.h"
#include "core/rng.h"
#include "ext/event_bus.h"
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/campaign/chart_subsystem.h"
#include "games/common/campaign/default_rules.h"
#include "games/common/campaign/ending_screen.h"
#include "games/common/campaign/ending_subsystem.h"
#include "games/common/campaign/ending_text.h"
#include "games/common/campaign/fights_subsystem.h"
#include "games/common/campaign/mining_subsystem.h"
#include "games/common/campaign/ship_subsystem.h"
#include "games/common/campaign/subsystem.h"
#include "games/common/campaign/talk_events.h"
#include "games/common/campaign/talks_subsystem.h"
#include "games/common/campaign/trade_subsystem.h"
#include "games/common/campaign/travel.h"
#include "games/common/campaign/travel_subsystem.h"
#include "games/common/combat/species_makers.h"
#include "games/common/controls/catalog.h"
#include "games/common/dialog/dialog.h"
#include "games/common/hooks/events.h"
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/game_flow.h"
#include "games/common/hooks/game_pages.h"
#include "games/common/hooks/menu_lines.h"
#include "games/common/hooks/mod_states.h"
#include "games/common/hooks/port_pages.h"
#include "games/common/hooks/screen_catalog.h"
#include "games/common/present/presentation.h"
#include "games/common/screens/chart_screen.h"
#include "games/common/screens/cockpit_menu.h"
#include "games/common/screens/credits_screen.h"
#include "games/common/screens/engine_room.h"
#include "games/common/screens/file_dialog.h"
#include "games/common/screens/screens.h"
#include "games/common/screens/status_screen.h"
#include "games/common/screens/trade_page.h"
#include "games/common/supply/content_source.h"
#include "games/common/trade/trade_components.h"
#include "games/common/ui/ui.h"
#include "import/detect.h"
#include "save/save.h"
#include "vfs/vfs.h"

#include <entt/entt.hpp>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <set>

namespace starspeed::games {
class preferences;
}
namespace starspeed::settings {
struct settings;
}

namespace starspeed::games::common {

/// Whether a world reached is given its species' mark again: always, but in a game whose taken worlds keep the
/// mark of their taking.
inline bool remarked_on_arrival(bool taken, bool taken_keep_their_mark) { return !taken || !taken_keep_their_mark; }

/// Lightspeed (1990) as a game pack: its data, loaded from the player's own files, and the
/// screens built from it. This is the first slice of the game: the title menu, the star
/// chart of each cluster, system pages, a sample conversation, and saving and loading.
class campaign {
    friend class campaign_view_adapter;

public:
    /// The title menu's viewer of the ships; null if its data is not there.
    std::unique_ptr<ui::screen> make_ship_view();
    /// As `make_ship_view`, with the player's ships and then those of the species that live in `cluster`.
    std::unique_ptr<ui::screen> make_cluster_ship_view(int cluster);
    /// A cluster the first menu's sub-menus offer.
    struct cluster_choice {
        std::string name;
        int number = 1;
    };
    void set_cluster_choices(std::vector<cluster_choice> choices) { cluster_choices_ = std::move(choices); }
    /// The species that live in `cluster`, by the program's table.
    std::vector<int> cluster_species(int cluster) const;
    /// "Practice Combat": the cluster, then which of its species to fight.
    std::unique_ptr<ui::screen> make_practice_clusters();
    /// "View Ships": the cluster whose ships to see.
    std::unique_ptr<ui::screen> make_view_clusters();
    /// Whether the first menu has the port's own lines and sub-menus (as it does when there are settings to change).
    bool has_port_menus() const { return preferences_ != nullptr; }
    /// Reads the game's data from `files` (which must hold a supported Lightspeed release). `chance` is the stream
    /// of random numbers the game draws from.
    static core::result<std::unique_ptr<campaign>>
    load(const vfs::vfs& files, const std::filesystem::path& save_dir, core::shared_rng chance = {});
    /// What a game is started from, apart from the files its mods change.
    struct start {
        std::string build_id;  ///< what names the game in a save
        hooks::game_data data; ///< the rules and species its module gives
        std::unique_ptr<const supply::content_source> content; ///< its words, tables and pictures
    };
    /// Starts a game from its parts, found without detecting a release of an original: a game
    /// whose content is in code or in its own files. `files` holds what the mods add and must
    /// outlive the campaign.
    static core::result<std::unique_ptr<campaign>> load_with(const vfs::vfs& files,
                                                             const std::filesystem::path& save_dir,
                                                             start from,
                                                             core::shared_rng chance = {});

    const content::font& font() const { return font_; }
    /// The small lettering of the cockpit's messages.
    const content::font& cockpit_font() const { return message_font_; }
    const content::string_table& strings() const { return strings_; }
    entt::registry& world() { return world_; }
    const entt::registry& world() const { return world_; }
    // What a game's pages read of the campaign's state.
    const std::vector<std::string>& ending_program_words() const { return ending_program_words_; }
    std::uint64_t ticks() const { return ticks_; }
    /// Builds the ending's screen for a page (the game's pages decide the page).
    std::unique_ptr<ui::screen> make_ending_screen(ending_page page, int variant);
    int current_cluster() const { return current_cluster_; }
    const std::vector<std::uint8_t>& ending_presence() const { return ending_presence_; }
    const std::vector<std::string>& fourth_cluster_names() const { return fourth_names_; }
    /// The status page's words, in the order the pages read them.
    std::vector<std::string> status_words() const;
    const std::vector<std::string>& congratulation() const { return congratulation_; }
    /// How many of each resource the cluster being played asks for.
    int resource_goal();
    const std::vector<int>& status_divisors() const { return status_divisors_; }
    const combat::ship_systems& player_ship() const { return player_ship_; }
    /// What the instruments in the cockpit's frame read: those of the cockpit there is, else those of the ship
    /// at rest.
    screens::instrument_readings instruments() const;
    /// The collision boxes of every model (null when the game's files gave none).
    const combat::hit_boxes* hit_boxes() const { return hit_boxes_.get(); }
    /// A conversation's world change (the action `event:<spec>` of its graph).
    void apply_event(const std::string& spec);
    /// What the trading page is drawn from, by its layout record (null when the game has none).
    const screens::trade_page::assets* trade_page_assets() const { return trade_ui_ ? &*trade_ui_ : nullptr; }
    const screens::engine_room::assets* engine_room_assets() const { return engine_ui_ ? &*engine_ui_ : nullptr; }

    /// The subsystems the campaign is made of, in the order they were registered.
    const subsystem_registry& subsystems() const { return subsystems_; }
    /// The subsystem called `name` (null if the campaign has none).
    campaign_subsystem* subsystem(std::string_view name) const { return subsystems_.find(name); }

    /// The files the game was started from.
    const vfs::vfs& files() const { return *files_; }
    const supply::content_source& content_of_game() const { return *content_; }
    /// The names of the screens `make_named` knows, and the screen of one of them (see
    /// `hooks::screen_catalog`).
    static std::vector<std::string> screen_names();
    std::unique_ptr<ui::screen> make_named(std::string_view name, const hooks::screen_args& args);
    /// The screen a talk's action hands over to (see `hooks::talk_result::follow_up`), made for the
    /// conversation with `species`; null for none, or for a name that cannot be made (said on the
    /// error stream).
    std::unique_ptr<ui::screen> follow_up_screen(int species, const hooks::talk_result& result);
    /// Tells the game's flow of an event of the game's own, by name, and returns the screen it
    /// names (null: the flow has no answer, or names a screen that cannot be made, which is said on
    /// the error stream). The caller opens it.
    std::unique_ptr<ui::screen> raise_flow_event(const std::string& name,
                                                 entt::entity system = entt::null);

    /// The page of the system the ship is at (null in open space): where talk and trade are reached.
    std::unique_ptr<ui::screen> make_page_here();
    /// The cluster's status page, over the cockpit (null if the game's pictures for it cannot be read).
    std::unique_ptr<ui::screen> make_status_page();
    /// The star chart of the cluster (the ship's view of it).
    std::unique_ptr<ui::screen> make_chart();
    /// Where a saved game goes on: the cockpit, where the ship was saved (near its system, with the ships in sight
    /// there, or in open space).
    std::unique_ptr<ui::screen> make_loaded_cockpit();
    /// The ship's translator with the species (null if the species has no talk in this cluster); `kind` is
    /// the system's record byte that picks the scene (1 a colony, 2 a home world).
    /// Speaks the dialogue of another cluster in the world already made (for tests that compare with the original's probe).
    void speak_as_cluster(int cluster) { current_cluster_ = cluster; }
    std::unique_ptr<ui::screen> meet(int species, int kind) { return make_conversation(species, kind); }
    std::unique_ptr<ui::screen> make_title_screen();
    /// A development menu: the title backdrop with the practice fights (fleets and each species'
    /// single fight) listed, which the original's menu does not have.
    std::unique_ptr<ui::screen> make_plain_title_screen();
    /// A practice fight against `species` in a new ship (Escape leaves it). Null if the fight's data
    /// is not there.
    std::unique_ptr<ui::screen> make_practice(int species);
    /// The cockpit with no ship in sight, by `system` (or in open space).
    std::unique_ptr<ui::screen> make_cockpit(entt::entity system);
    /// The first screens of the game (the logos), to go over the title screen: nullptr if the
    /// pictures are not there.
    std::unique_ptr<ui::screen> make_intro();
    /// The opening movie (what is done of it), which the game plays after the logos; null if the
    /// game's files lack what it needs.
    std::unique_ptr<ui::screen> make_opening();
    /// The ship's arrival at the home base (the movie's last stretch, the bay, the doors); null if
    /// the game's files lack what it needs.
    std::unique_ptr<ui::screen> make_docking(std::optional<std::uint32_t> chance = {});
    /// The docking and then the cockpit the ship leaves the bay into.
    std::unique_ptr<ui::screen> make_arrival(entt::entity home, std::optional<std::uint32_t> chance = {});

    /// Whether arriving at the system ends the game: the goals' page has been read and a colony site is mined there.
    bool colony_ship_waits(entt::entity system) const;
    /// Gives the status page its second page when every resource is at its goal and a colony is settled.
    void congratulate_if_met(screens::status_screen::data& page);
    /// The ending, as the original's end of the game shows it, for the game as it stands: the way
    /// the expedition went is read from the world (the resources in the hold, the score, the
    /// species whose systems are gone, the treaty with the species the ending names). Null if the
    /// game's files lack what it needs.
    std::unique_ptr<ui::screen> make_ending();
    /// The same for a given account of the expedition.
    std::unique_ptr<ui::screen> make_ending(const ending_state& state);

    /// What a won fight against a system's base does to the system: it is taken (its flag set,
    /// no longer a home or colony), its name is marked as a former one, and the ship's tanks are filled.
    void take_system(entt::entity system, int species);
    /// What a fight won at `system` (or in open space) against `species` at `level` leaves behind.
    void win_fight(entt::entity system, int species, int level, bool opening = false);
    /// What a fight won against `species` at `level` does to the species: it is counted, and the cluster's species take
    /// stock of it.
    void take_stock_after_fight(int species, int level);
    /// How many of the species' worlds have not been taken.
    int live_worlds(int species) const;

    /// The species that is about to find the ship (0 when none).
    [[nodiscard]] int forced_meeting() const { return forced_meeting_; }
    std::vector<std::string>
        delivery_names_; ///< Hyperspeed: the world of the delivery, a colony and a homeworld

    /// A practice fight against enemy species `species` (2 to 18; in Hyperspeed to 30) at `level` (0 to 3, the original's four
    /// difficulty levels: 0 and 1 bring a carrier where the species has one). Null if the game's files
    /// lack what the fight needs.
    /// With `empty` the ship is in open space with no enemy (the cockpit of a ship adrift).
    /// The lines the approach to a fight puts up (see `combat::world::message`).
    const std::array<std::string, 12>& combat_messages() const { return combat_messages_; }
    /// The spindrive's rush (the cockpit with the stars streaming past) for `frames` game frames,
    /// then `next`. (With the cockpit's assets missing, `next` itself.)
    std::unique_ptr<ui::screen> drive_view(std::unique_ptr<ui::screen> next, int frames);
    /// (With no species, the one the empty cockpit is made with.)
    std::unique_ptr<ui::screen> make_combat(int species = hooks::no_species, int level = 2,
                                            bool approach = false, entt::entity system = entt::null,
                                            bool empty = false, bool opening = false);

    /// Starts a new game in cluster `index` (1 or 2): fills the world and returns the chart screen.
    std::unique_ptr<ui::screen> start_new_game(int cluster_index);
    /// What the menus start: a new game as the original begins it, in the cockpit with the opening
    /// fight (the opening species), then the ship adrift in its cockpit. (With the fight's assets
    /// missing, the chart.)
    std::unique_ptr<ui::screen> begin_new_game(int cluster_index);

    /// Saves to / loads from the quick-save file in the save directory.
    core::result<void> save_game();
    core::result<void> save_to(const std::filesystem::path& file);
    /// A hash of the game's state as a save holds it (the world, the ship, prices, the mods' state
    /// and the position of the random stream), without writing a file or telling the mods a save
    /// is made. Two runs that did the same things hash alike; a different input leads to a
    /// different hash wherever it changed what a save keeps. (What only a screen holds, such as a
    /// fight in progress, is not in it.)
    std::uint64_t state_hash();
    core::result<std::unique_ptr<ui::screen>> load_from(const std::filesystem::path& file);
    /// The saved games (names), newest first, as the file dialog lists them.
    std::vector<std::string> saved_names() const;
    /// Whether the game has saved games of an original to read and write.
    bool has_original_saves() const { return data().program.save_layout != 0; }
    std::filesystem::path save_file_named(const std::string& name) const;
    /// Has `menu` left as the game's first menu is for a game.
    void set_menu_departure(screens::cockpit_menu_screen& menu) const;
    /// The pause menu over a journey's cockpit, or a practice fight's; `no_save` in a battle.
    std::unique_ptr<ui::screen> make_pause_menu(std::shared_ptr<screens::combat_screen::assets::pause_request> asked,
                                                bool practice, bool no_save);
    /// Puts below a menu's own lines those the services give for it (on a first menu, "Settings"
    /// and "Quit game").
    void add_menu_lines(screens::cockpit_menu_screen& menu);
    /// A new game chosen on `menu`: its first cockpit goes on with the menu's stars.
    std::unique_ptr<ui::screen> begin_new_game_from(const screens::cockpit_menu_screen& menu, int cluster_index);
    /// The original's save (`saving`) or load dialog. With a `sink` the screen a load comes to is
    /// put there and the dialog closes; without, the dialog is replaced by it.
    std::unique_ptr<ui::screen> make_file_dialog(bool saving,
                                                 std::shared_ptr<std::unique_ptr<ui::screen>> sink = nullptr);
    /// The save or load dialog as the game's services give it (what menus open).
    std::unique_ptr<ui::screen> file_dialog_page(bool saving,
                                                 hooks::port_pages::screen_sink sink = nullptr);
    core::result<std::unique_ptr<ui::screen>> load_game();
    /// Takes a saved game of the original (`*.SAV`): the cluster, where the ship is, its systems,
    /// hold, fuel, missiles and score, the species' records and the prices. Returns the chart screen,
    /// as loading does.
    /// Writes the game as a saved game of the original (version 1 for Lightspeed, 3 for Hyperspeed). What an imported
    /// one held that this game does not use is written out again.
    core::result<void> export_original_save(const std::filesystem::path& file);
    core::result<std::unique_ptr<ui::screen>> import_original_save(const std::filesystem::path& file);
    std::filesystem::path save_path() const { return save_dir_ / "quicksave.json"; }
    /// Whether the copy of the game has what the cockpit is drawn from: its menus, fights and arrivals need it.
    bool has_cockpit();
    bool has_save() const { return std::filesystem::exists(save_path()); }

    /// The title backdrop: a conversation scene with its alien drawn in. Null if the game's files
    /// lack it.
    std::shared_ptr<const content::image> backdrop();
    /// A fresh animated copy of the title backdrop (null if the files lack it).
    std::shared_ptr<screens::animated_scene> title_scene();

    /// Seeds the generator behind the chances of a journey (the same seed, the same meetings).
    void seed_random(std::uint32_t seed) { rng_.seed(seed); }
    /// A handle on the game's stream of random numbers, for a screen made outside the campaign.
    core::shared_rng chance() const { return rng_; }

    /// The control layer of the cockpits made from now on (empty: the original's).
    void set_flight_controls(controls::flight_controls_factory make) { flight_controls_ = std::move(make); }
    /// Where the campaign's rules are asked for (it must outlive the campaign and hold every one of them); without
    /// this, the program's own.
    void use_services(ext::registry& services) { services_ = &services; }
    /// Where they are asked for now.
    ext::registry& services() const { return *services_; }
    /// As `use_services`, with a registry the campaign keeps: what a game built on it adds, when no
    /// modules run.
    void use_own_services(std::shared_ptr<ext::registry> services) {
        own_services_ = std::move(services);
        services_ = own_services_.get();
    }
    /// Where what happens in the game is told of (it must outlive the campaign); without this, nowhere.
    void use_events(ext::event_bus& events) { events_ = &events; }
    /// The game's data (it must outlive the campaign); without this, what the program ships for the game.
    /// Its price rows take the place of the program's; give the data before a game is started or loaded.
    void use_game_data(const hooks::game_data& data);
    const hooks::game_data& data() const { return *data_; }
    /// The services this game still has as the original games' rules (see `inherited_rules` in
    /// `default_rules.h`).
    std::vector<std::string> inherited_rules() const;
    /// The mining hold of the ship `player`, made with the game's starting pods when it has none
    /// yet.
    survey::mining_hold& mining_hold_of(entt::entity player) {
        if (auto* held = world_.try_get<survey::mining_hold>(player))
            return *held;
        return world_.emplace<survey::mining_hold>(
            player, survey::mining_hold{data().numbers.starting_pods, {}});
    }
    /// What the fuel gauge shows for `fuel`: the original's scale is a tank of 500, so the game's
    /// tank is stretched or shrunk to it.
    int gauge_fuel(int fuel) const {
        const int tank = data().numbers.tank;
        return tank == trade::rule_numbers::original_tank || tank <= 0
                   ? fuel
                   : static_cast<int>(static_cast<long long>(fuel) *
                                      trade::rule_numbers::original_tank / tank);
    }
    /// What a new ship carries: the game's starting goods, and as much fuel and as many craft as
    /// its rule numbers say.
    trade::ship_cargo fresh_cargo() const {
        return trade::ship_cargo{starting_goods_, data().numbers.tank, data().numbers.craft_store};
    }
    /// What a species charges and pays now (null: it has no row).
    const trade::price_row* price_row_of(int species) const {
        const int row = species - 2;
        return row < 0 || static_cast<std::size_t>(row) >= prices_.size() ? nullptr
                                                                           : &prices_[static_cast<std::size_t>(row)];
    }
    /// The layers the settings choose from, which must outlive the campaign (before `set_preferences`; without
    /// this, the program's own).
    void set_flight_layers(const controls::flight_layer_catalog& layers) { flight_layers_ = &layers; }
    /// The player's mods that are loaded: a saved game lists them, and loading one that lists others says so.
    void set_player_mods(std::vector<save::mod_record> mods) { player_mods_ = std::move(mods); }
    /// The actions the settings' pages of keys show (without this, the program's own).
    void set_actions(std::shared_ptr<const ui::action_registry> actions) {
        actions_ = std::move(actions);
    }
    /// What the loaded mods keep with a game, saved and loaded with it.
    void set_mod_states(std::shared_ptr<hooks::mod_states> states) {
        mod_states_ = std::move(states);
    }
    /// The world's named integers, for a mod to read and write (null: no game is being played).
    std::map<std::string, std::int64_t>* mod_variables();
    /// A mod's page over the game being played (null if it cannot be drawn).
    std::unique_ptr<ui::screen> make_mod_page(screens::page_source source);
    /// The page this tick's keys ask for, over a cockpit or a chart (null: none).
    std::unique_ptr<ui::screen> page_for_keys(const input::input_state& in);
    /// Takes airplane control and the graphics detail from the player's settings, and keeps there what the cockpit's
    /// keys change of them.
    void set_preferences(std::shared_ptr<preferences> kept);
    /// By key: the names this copy's talks give systems they empty or hand over (`rename_system`).
    const std::map<std::string, std::string>& talk_names() const { return talk_names_; }

    /// What the status page of any game is drawn from (nothing if the game's pictures for it cannot
    /// be read).
    std::optional<screens::status_screen::assets> status_assets();

    /// What draws the game's screens.
    present::presentation& presentation_service() const {
        return *ext::service_ref<present::presentation>(*services_);
    }

private:
    campaign();
    /// The campaign's subsystems, each by its type (they are all there until a game may leave some
    /// out).
    chart_subsystem& chart_part() const { return subsystems_.get<chart_subsystem>(); }
    travel_subsystem& travel_part() const { return subsystems_.get<travel_subsystem>(); }
    ship_subsystem& ship_part() const { return subsystems_.get<ship_subsystem>(); }
    fights_subsystem& fights_part() const { return subsystems_.get<fights_subsystem>(); }
    trade_subsystem& trade_part() const { return subsystems_.get<trade_subsystem>(); }
    mining_subsystem& mining_part() const { return subsystems_.get<mining_subsystem>(); }
    talks_subsystem& talks_part() const { return subsystems_.get<talks_subsystem>(); }
    ending_subsystem& ending_part() const { return subsystems_.get<ending_subsystem>(); }
    bool menu_assets(screens::cockpit_menu_screen::assets& a);
    std::unique_ptr<ui::screen> make_options_menu();
    /// The Settings pages (null without the player's settings: see `set_preferences`).
    std::unique_ptr<ui::screen> make_settings_menu();
    /// The opening's credits: the cockpit as the bay's doors open, then the pages. Null if the copy lacks them.
    std::unique_ptr<screens::credits_screen> make_credits();
    std::shared_ptr<content::image> load_bay_doors();
    std::unique_ptr<ui::screen> make_alien_menu();
    ending_state ending_state_of_world() const;
    std::unique_ptr<ui::screen> original_status_page();
    std::unique_ptr<ui::screen> ending_screen_of(const ending_state& state,
                                                 const ending_outcome& outcome);
    hooks::game_pages& pages_service() const {
        return *ext::service_ref<hooks::game_pages>(*services_);
    }
    int journey_distance(entt::entity to) const;
    std::string journey_line(entt::entity to) const;
    /// Tells whoever listens; false if one of them called it off.
    template <class Event> bool publish(Event event) const { return !events_ || events_->publish(event); }
    /// A deposit in `system` has been mined.
    void tell_mined(entt::entity system, int type) const;
    // The port's pages, asked for through their service; the originals of them are the public
    // `make_*`.
    std::unique_ptr<ui::screen> title_page();
    std::unique_ptr<ui::screen> pause_page(hooks::port_pages::pause_answer answer, bool practice,
                                           bool no_save);
    std::unique_ptr<ui::screen> settings_page();
    /// The program's own title, which a game left goes back to where no pages give another: its
    /// first screen.
    std::unique_ptr<ui::screen> original_title() { return make_title_screen(); }
    /// The program's own lines below a menu: on a first menu that has the port's lines, the
    /// settings and the way out.
    std::vector<hooks::menu_line> original_menu_lines(std::string_view menu);
    hooks::menu_lines& menu_lines_service() const {
        return *ext::service_ref<hooks::menu_lines>(*services_);
    }
    hooks::port_pages& port_pages_service() const {
        return *ext::service_ref<hooks::port_pages>(*services_);
    }
    hooks::travel_rules& travel_service() const { return *ext::service_ref<hooks::travel_rules>(*services_); }
    hooks::trade_rules& trade_service() const { return *ext::service_ref<hooks::trade_rules>(*services_); }
    hooks::combat_rules& combat_service() const { return *ext::service_ref<hooks::combat_rules>(*services_); }
    hooks::fight_rules& fight_service() const { return *ext::service_ref<hooks::fight_rules>(*services_); }
    hooks::mining_rules& mining_service() const { return *ext::service_ref<hooks::mining_rules>(*services_); }
    hooks::ending_rules& ending_service() const { return *ext::service_ref<hooks::ending_rules>(*services_); }
    hooks::species_rules& species_service() const {
        return *ext::service_ref<hooks::species_rules>(*services_);
    }
    campaign_view_adapter view() { return campaign_view_adapter(*this); }
    hooks::world_events& world_event_service() const {
        return *ext::service_ref<hooks::world_events>(*services_);
    }
    hooks::game_flow& flow_service() const {
        return *ext::service_ref<hooks::game_flow>(*services_);
    }
    /// Tells the flow of an event and makes the screen it answers with: null for no answer, and for
    /// a name or arguments the campaign cannot make a screen of (the reason is said on the error
    /// stream, once for each name).
    std::unique_ptr<ui::screen> follow_flow(const hooks::flow_event& event);
    /// The screen a flow step names, or null with the reason in `why`.
    std::unique_ptr<ui::screen> screen_of_step(const hooks::flow_step& step, std::string& why);
    std::set<std::string>
        refused_screens_; ///< names a flow gave that no screen answers to, each told of once
    hooks::talk_actions& talk_service() const {
        return *ext::service_ref<hooks::talk_actions>(*services_);
    }
    /// An action of the conversation with `species`: asked of the service, and the screen it names
    /// built (null: the conversation goes on). `sync` carries the ship to and from the variables
    /// (see `hooks::talk_call`).
    std::unique_ptr<ui::screen> talk_action(int species, const std::string& action,
                                            std::map<std::string, std::int64_t>& vars,
                                            const std::function<void(bool)>& sync);
    /// The original's answer to an action, which the common module's service gives.
    hooks::talk_result original_talk_action(int species, const std::string& action,
                                            std::map<std::string, std::int64_t>& vars,
                                            const std::function<void(bool)>& exchange_ship);
    /// What the "%s" of the talk now opening stands for: the species its graph names, or else
    /// `words`, which the species' own handler made (empty: nothing).
    std::function<std::string(int)> original_talk_insert_for(hooks::species_number species,
                                                             std::function<std::string(int)> words);
    std::set<std::string> unknown_actions_; ///< actions no layer knew, each told of once
    std::array<std::int16_t, 3> ship_position() const;
    bool treaty_with(int species) const;
    bool takes_no_system(int species) const;
    std::unique_ptr<ui::screen> make_system_screen(entt::entity system);
    std::optional<content::palette> load_named_palette(const std::string& member);
    std::optional<content::palette> status_palette_;
    std::vector<std::string> status_words_;
    std::vector<std::string> fourth_names_; ///< Hyperspeed: the worlds the fourth cluster's fights are told apart by
    std::vector<std::string> congratulation_; ///< Hyperspeed's page for a cluster ready for its colony
    std::vector<int> status_goals_, status_divisors_; ///< Hyperspeed: by cluster (the status page)
    std::vector<std::string> dialog_words_; ///< the file dialog's words
    std::vector<std::string> menu_words_; ///< the cockpit menus' title and choices
    std::vector<std::vector<std::string>> word_pages_; ///< the pages of words drawn in the cockpit (credits first)
    std::string status_picture_name_;
    std::string mine_from_chart(entt::entity system, int body);
    std::vector<std::string> mine_words_; ///< the mine key's refusals
    /// Sets the ship off for a system (burning fuel and taking time leg by leg) and returns the
    /// screen it leads to, or null with a `refusal`, or null if the ship is already there.
    std::unique_ptr<ui::screen> travel_to(entt::entity to, std::string& refusal);
    std::unique_ptr<ui::screen> fly_on();
    void begin_journey(entt::entity to);
    std::string emergency_refusal(const combat::ship_systems& ship) const;
    /// Makes the system the chart's cursor was left on the drive's destination.
    void aim_at_chosen_system();
    /// A drive a talk has tampered with, asked for: it does not go, `ship` takes its harm, and what is said
    /// is returned (empty: nothing is wrong with it).
    std::string spring_drive_trap(combat::ship_systems& ship);
    std::unique_ptr<ui::screen> plain_spindrive(const combat::ship_systems& ship, int missiles);
    /// (The ten hits are shown over `cockpit`, so no screen is returned.)
    std::unique_ptr<ui::screen> emergency_spindrive(bool in_battle, combat::ship_systems& ship, int missiles, core::rng& rng,
                                                    screens::combat_screen& cockpit);
    /// A visit to the home base: the tanks, the missiles and the mining pods are filled and the
    /// armour reserve grows with the time since the last visit.
    void visit_home();
    /// The first two parts of a species' gift (1: the home visit's refit, 2: the gifted ship with
    /// an empty hold); a game gives the third.
    void give_gift(int part);
    /// `count` components of those `species`'s wrecks leave, each chosen by chance, join the hold.
    void give_components(int species, int count);
    int forced_meeting_ =
        0; ///< a species that is about to find the ship (see `encounter_world::forced`)
    std::string probe_launched_text_, probe_no_reply_text_; ///< the probe key's lines
    std::string pod_home_text_; ///< what the pod key says when there is no home base to go to
    std::vector<std::string> third_names_; ///< Hyperspeed's third cluster: husk, homeworld, two new colonies
    std::vector<std::uint8_t> species_symbols_; ///< the header byte of each species' systems
    /// The escape pod: a new ship at the home base, at the cost of time. Returns what to say, or
    /// empty if the ship is not stranded.
    screens::combat_screen::assets::navigation navigate_from_fight(const combat::ship_systems& ship,
                                                                   bool fighting);
    /// The pod's work (a new ship at the home base, for the time it takes); false if there is no home.
    bool bring_pod_home();
    combat::ship_systems new_ship_; ///< a new Trailblazer, as the escape pod brings
    std::string travel_words(std::size_t index) const;
    /// `kind` is the system's record byte that chooses the scene's terrain (1 a colony, 2 a home
    /// world). `flow_after`: whether the end of the talk is told to the game's flow, which may name
    /// the screen that follows (a caller that goes on by itself says no).
    std::unique_ptr<ui::screen> make_conversation(int species, int kind = 1,
                                                  bool flow_after = true);
    std::optional<screens::conversation_screen::translator> make_translator(int key, int kind);
    void load_ship_assets();
    void fill_world_inputs(const dialog::conversation& conversation,
                           std::map<std::string, std::int64_t>& vars);
    std::unique_ptr<ui::screen> make_trade(int species, std::span<const std::uint8_t> special = {});
    std::unique_ptr<ui::screen> make_flight();

    subsystem_registry
        subsystems_; ///< the parts of the campaign (see `subsystem.h`), registered in `campaign()`
    const vfs::vfs* files_ = nullptr;
    std::filesystem::path save_dir_;
    std::uint16_t hit_box_table_ = 0; ///< where the collision boxes' table of box lists is in its block
    std::string build_id_;
    content::font font_;
    content::font
        message_font_; ///< the first of the game's fonts: the small one the fight's lines use
    content::string_table strings_;
    entt::registry world_;
    save::component_serializers serializers_;
    std::map<int, std::shared_ptr<const dialog::conversation>> conversations_; // by species number
    std::map<int, std::string> talk_graph_; // each conversation's name in the list of them
    std::shared_ptr<const dialog::conversation>
        opening_graph_; // of the talk now opening, while it asks its words
    std::optional<screens::conversation_screen::translator> talk_view_; ///< what every scene shares
    std::vector<content::font> talk_fonts_; ///< the species' fonts: each species' words are set in
                                            ///< the font of its number less two
    std::optional<screens::talk_layout>
        talk_layout_; ///< where the translator display puts its parts
    std::map<int, int>
        talk_font_; ///< which of the species' fonts sets their words (named per conversation)
    std::map<int, std::string> talk_scenes_;                                  ///< the species' animation file
    std::map<int, std::shared_ptr<const formats::dialog_bin>>
        dialog_files_; // the species' dialogue file
    std::vector<trade::price_row>
        prices_;                     ///< one per species, from the program file (species number - 2)
    trade::holdings starting_goods_; ///< what a new game's ship carries
    /// Where each of the 18 components is among the ship's three rows of eleven spares.
    std::array<std::size_t, trade::component_count> spare_cell_{};
    std::shared_ptr<const content::image> backdrop_;
    /// What the ship viewer needs; empty if the models or palette are missing.
    std::optional<screens::ship_view_screen::assets> ship_assets_;
    std::shared_ptr<const screens::trade_page> trade_page_; ///< (made when first needed)
    std::optional<screens::trade_page::assets>
        trade_ui_; ///< the trading page, when the game lays one out
    std::optional<screens::engine_room::assets> engine_ui_; ///< the engine room, if there is one
    std::shared_ptr<const screens::engine_room> engine_room_;
    /// "Airplane control" (the up and down steering turned round), switched in flight and kept from fight to fight.
    controls::flight_controls_factory flight_controls_;
    const controls::flight_layer_catalog* flight_layers_ = &controls::flight_layer_catalog::shipped();
    std::vector<save::mod_record> player_mods_;
    std::shared_ptr<hooks::mod_states> mod_states_;
    std::shared_ptr<const ui::action_registry> actions_ = std::make_shared<ui::action_registry>();
    /// What the saved game being played holds for mods that are not loaded, to be saved with it
    /// again.
    nlohmann::json absent_mod_states_ = nlohmann::json::object();
    /// The `mod_state` of the game as it is now.
    nlohmann::json mod_state_now();
    /// What a save writes, as a document (the world, the ship, the prices and the mods' state).
    nlohmann::json save_document();
    std::shared_ptr<preferences> preferences_;
    int controls_serial_ = 0; ///< changes with the choice of control layer
    std::shared_ptr<controls::flight_tuning> flight_tuning_ = std::make_shared<controls::flight_tuning>();
    /// A line of a Settings page: what it reads now; what choosing it, or left and right, do to the settings; or the
    /// page it opens.
    struct settings_line {
        std::function<std::string(const settings::settings&)> words;
        std::function<void(settings::settings&, int way)> change;
        std::function<std::unique_ptr<ui::screen>()> open = {};
        int chosen_way = 1; ///< which way choosing the line goes through its values
    };
    std::unique_ptr<ui::screen> make_settings_page(const std::string& title, std::vector<settings_line> lines);
    /// The page of the actions whose names start with `group`.
    std::unique_ptr<ui::screen> make_keys_page(const std::string& title, const std::string& group);
    std::shared_ptr<bool> airplane_control_ = std::make_shared<bool>(false);
    std::shared_ptr<int> detail_ = std::make_shared<int>(3); ///< the graphics detail chosen in a cockpit
    std::string detail_text_;
    std::string frame_rate_text_;
    void load_trade_page();
    void load_engine_room();
    /// The engine room over `ship`; null when the program has no engine room. `on_leave` runs as it is left.
    std::unique_ptr<ui::screen> make_engine_room(combat::ship_systems& ship, std::function<void()> on_leave);
    /// The components in the hold and the engine room's spares of those items are one thing (in the original,
    /// the same words): whichever of the two has just changed is copied to the other.
    void hold_into_spares();
    void spares_into_hold();
    void load_talk_tables();
    std::shared_ptr<const flight::flight_math> flight_math_;
    std::shared_ptr<const combat::hit_boxes> hit_boxes_;
    std::shared_ptr<const formats::model_catalog> shield_box_;
    bool fights_ =
        false; ///< the numbers the first species fights by are there, so a fight can be made
    combat::stats_book
        ship_stats_; ///< the game's book of the species' ships, with mods' changes over it
    std::map<std::string, core::byte_vector>
        species_files_; ///< the numbers species are built from, by maker
    std::array<std::string, 12> combat_messages_;
    void read_approach_lines();
    std::vector<std::uint8_t> salvage_table_;       ///< eight items for each species, from species 2
    std::shared_ptr<const content::image> cockpit_; ///< the fight's cockpit picture
    std::string cockpit_name_, bracket_picture_name_;
    std::string refit_text_, doors_picture_name_; ///< the line said when the refit ends, and the picture of the bay's doors (Hyperspeed)
    bool leaving_bay_ = false; ///< the next cockpit is the one the ship leaves the bay into

    std::vector<std::string> intro_pictures_; ///< the pictures the game opens with
    flight::starfield::tables star_tables_;
    flight::radar::tables radar_tables_;
    /// The ship viewer's list: each species' ships with the distance each comes to, and the eye's slant.
    std::vector<std::vector<screens::ship_view_screen::shot>> viewer_species_;
    std::vector<cluster_choice> cluster_choices_{{"Hyades", 1}, {"Cerberus", 2}};
    /// The ship viewer's parade of the original's lists; false if its data is not there.
    bool ship_parade(screens::ship_view_screen::parade& p);
    std::unique_ptr<ui::screen> make_cluster_menu(std::string name,
        std::function<std::unique_ptr<ui::screen>(int cluster)> then);
    std::unique_ptr<ui::screen> make_cluster_aliens(int cluster, std::size_t page);
    std::uint16_t viewer_pitch_ = 0;
    /// A species' ships and colours, as a fight at `level` shows them (species 1: the player's own).
    std::optional<screens::ship_view_screen::fleet> load_fleet(int species, int level) const;
    /// The colours of the fleet whose files' name is `stem`.
    std::optional<content::palette> fleet_palette(std::string_view stem) const;
    flight::palette_blink::tables blink_tables_;
    std::array<std::uint8_t, 29> gauge_bars_{};
    std::array<std::string, 6> system_names_;
    std::shared_ptr<const content::image> missile_panel_; ///< the picture a missile is flown from
    std::array<int, 6> glow_shades_{163, 163, 164, 165, 165, 164}; ///< palette entries

    std::vector<screens::combat_screen::assets::light_rect> lights_;
    std::shared_ptr<const content::image> bracket_; ///< the target bracket, cut from a picture
    std::shared_ptr<const content::image> load_cockpit();
    /// The cockpit's layout: the content's record, or the original games' cockpit.
    screens::cockpit_layout cockpit_layout_in_use() const;
    /// The star chart's colours (the cockpit's, the ship's upper range, the chart's own over them).
    std::optional<content::palette> chart_palette_;
    std::vector<std::string> chart_text_; ///< the fuel needed, the fuel aboard, unknown, gathering
    void load_chart_palette();
    std::shared_ptr<const content::image> load_bracket();
    combat::ship_systems player_ship_; ///< the ship as the last fight left it
    std::weak_ptr<screens::combat_screen* const> cockpit_shown_; ///< the cockpit there is, while there is one
    std::shared_ptr<const content::image>
        backdrop_picture_; ///< the title picture, without its alien
    std::shared_ptr<const formats::pan_file> backdrop_pan_;
    std::string backdrop_animation_; ///< the animation file drawn over the title backdrop ///< see
                                     ///< `combat_screen::assets::messages`
    std::shared_ptr<const combat::weapon_stats> weapon_stats_;
    std::vector<std::uint8_t> ending_presence_; ///< which species live in which cluster (3 bytes a species)
    std::vector<std::string> travel_text_; ///< the words of a journey
    struct {
        bool active = false;
        entt::entity to = entt::null;
        std::vector<int> legs;
        std::size_t next = 0;
        journey_position at;
    } journey_;
    /// What the chart's information key needs, read from the program's data and the pictures.
    screens::starmap_screen::assets::information load_chart_information();
    bool ship_adrift_ =
        false; ///< the ship is a little way off its system (as a new game starts it)
    bool teleported_ = false;  ///< the talk now ending has moved the ship elsewhere
    std::string teleported_words_; ///< what the cockpit then says, in a game that says it
    entt::entity journey_from_ = entt::null; ///< the system the last journey set out from (boxed on the chart)
    std::shared_ptr<const flight::starfield> carried_stars_; ///< for the next cockpit made (see `begin_new_game_from`)
    core::shared_rng rng_; ///< the game's one stream of random numbers: every screen is given it
    std::shared_ptr<ext::registry> own_services_ = default_rules();
    ext::registry* services_ = own_services_.get(); ///< where the rules are asked for
    ext::event_bus* events_ = nullptr;              ///< where what happens is told of
    hooks::game_data own_data_;
    const hooks::game_data* data_ = &own_data_;
    std::array<std::int16_t, 3> space_position_{}; ///< where the ship is between systems
    std::map<std::string, std::vector<std::uint8_t>> trade_tables_; ///< the talks' special offers and reshuffles
    bool prices_reshuffled_ = false; ///< a talk that reshuffles prices only once has done so
    emptied_system emptied_;           ///< what a system a species gives up is left as
    std::map<std::string, std::string>
        talk_names_; ///< by key: the names talks give systems they empty or hand over
    std::string former_text_, new_text_; ///< the words of a taken system's name
    std::string ending_picture_name_;
    std::unique_ptr<const supply::content_source> content_;
    /// Forgets what a game played before has left outside the world, before another is started or loaded.
    void forget_game();
    std::optional<std::vector<trade::price_row>> first_prices_; ///< the prices as the program has them
    std::vector<std::string> ending_program_words_;
    std::optional<ending_layout> ending_layout_; ///< where the ending puts what it shows
    int current_cluster_ = 1;
    /// The species a ship arriving at `system` finds there: none where the system is taken, or where its people
    /// have yet to be met (they stay out of sight until the probe finds them).
    int species_in_sight(entt::entity system) const;
    /// The name a species' files are known by (its colours), for a fight of `level`; empty for no such species.
    std::string fleet_stem(int species, int level) const;
    /// The name of the file its ships' models are in.
    std::string models_stem(int species, int level) const;
    /// Which of a species' fleets a system brings: 0 at its home, 1 at a colony.
    static int fleet_level(const star_system_info& info) { return info.trailer[5] == 2 ? 0 : 1; }
    /// What the cockpit says as the ship arrives at `system`.
    std::string arrival_words(entt::entity system) const;
    /// What is said as `species` falls on the ship in the drive.
    std::string attack_words(int species) const;
    std::string greeting_; ///< said by the next cockpit made
    int drive_frames_ = 0; ///< asked of the next cockpit made (see `drive_view`)
    std::shared_ptr<std::unique_ptr<ui::screen>> drive_next_;
    std::uint64_t ticks_ = 0;
};

} // namespace starspeed::games::common
