#pragma once
#include "settings/settings.h"
#include "content/cluster.h"
#include "content/content.h"
#include "content/tables.h"
#include "core/error.h"
#include "core/rng.h"
#include "ext/event_bus.h"
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/campaign/chart_subsystem.h"
#include "games/common/campaign/default_rules.h"
#include "games/common/campaign/ending_reckoner.h"
#include "games/common/campaign/ending_screen.h"
#include "games/common/campaign/ending_subsystem.h"
#include "games/common/campaign/ending_text.h"
#include "games/common/campaign/fights_subsystem.h"
#include "games/common/campaign/mining_subsystem.h"
#include "games/common/campaign/original_saves.h"
#include "games/common/campaign/scenes_and_rooms.h"
#include "games/common/campaign/ship_subsystem.h"
#include "games/common/campaign/subsystem.h"
#include "games/common/campaign/subsystem_services.h"
#include "games/common/campaign/talk_events.h"
#include "games/common/campaign/talks_subsystem.h"
#include "games/common/campaign/trade_subsystem.h"
#include "games/common/campaign/travel.h"
#include "games/common/campaign/travel_subsystem.h"
#include "games/common/campaign/view_label.h"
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
#include "games/common/hooks/save_sections.h"
#include "games/common/hooks/screen_catalog.h"
#include "games/common/hooks/script_requests.h"
#include "games/common/present/presentation.h"
#include "games/common/screens/chart_screen.h"
#include "games/common/screens/cockpit_menu.h"
#include "games/common/screens/credits_screen.h"
#include "games/common/screens/default_pages.h"
#include "games/common/screens/engine_room.h"
#include "games/common/screens/file_dialog.h"
#include "games/common/screens/opening_maker.h"
#include "games/common/screens/pilot.h"
#include "games/common/screens/screens.h"
#include "games/common/screens/status_screen.h"
#include "games/common/screens/trade_page.h"
#include "games/common/supply/body_layout.h"
#include "games/common/supply/content_source.h"
#include "games/common/trade/trade_components.h"
#include "games/common/ui/ui.h"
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
namespace scene3d {
class scene_script;
class screen;
} // namespace scene3d
namespace room {
class screen;
class director;
class room_script;
struct kept_room;
} // namespace room
namespace hooks {
class scene3d_scripts;
class room_scripts;
}
namespace screens {
struct system_look;
}
}
namespace starspeed::settings {
struct settings;
}

namespace starspeed::games::common {

/// Whether a world reached is given its species' mark again: always, but in a game whose taken worlds keep the
/// mark of their taking.
inline bool remarked_on_arrival(bool taken, bool taken_keep_their_mark) { return !taken || !taken_keep_their_mark; }

/// How a room is entered (docs/modding/experimental/rooms.md): by an entry of its set file (empty:
/// none), after how many rooms gone through one after another at their first ticks (an exit or
/// `r.go_to` going on), and, where a saved game is loaded in it, what the saved game kept of it.
struct room_entering {
    std::string entry;
    int chain = 0;
    std::shared_ptr<const room::kept_room> kept;
    /// Entered where a save would leave something behind that a load could not bring back (a
    /// talk between ships met on a journey): the room is never saved in.
    bool unsaved = false;
    /// The screen the room is over, where a game saved in it resumes on that screen in place of
    /// the checkpoint the game names a room inside (empty: that checkpoint).
    std::string over = {};
    /// Whether nothing of the game is under the room (a new game starts in it, or a saved game
    /// loads in it alone): the player does not leave it for the title by the leave key, which
    /// opens the Pause menu instead.
    bool alone = false;
    /// Whether it is entered over another room (`r.visit`, a talk in a room), which goes on as it
    /// is left: it is not the room the program or a test entered, and tells `set_room_done`
    /// nothing.
    bool over_room = false;
};

/// Lightspeed (1990) as a game pack: its data, loaded from the player's own files, and the
/// screens built from it. This is the first slice of the game: the title menu, the star
/// chart of each cluster, system pages, a sample conversation, and saving and loading.
class original_save_codec;
class wide_campaign_scenes;

class campaign {
    friend class campaign_view_adapter;
    friend class original_save_codec;  // (the original games' side: their saved games)
    friend class wide_campaign_scenes; // (the wide side: the packs' 3D scenes and rooms)

public:
    /// Whether the game's chart is the star map in three dimensions (its layout's mode `space`):
    /// Settings then have its line, and the Keys page its keys in place of the chart's.
    bool star_map_offered() const;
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
    /// The colours of the game's menus made of controls (its window pages' `menu_controls`), for
    /// the menus of its other pages.
    ui::page_scheme menu_scheme() const;
    /// Whether the first menu has the port's own lines and sub-menus (as it does when there are settings to change).
    bool has_port_menus() const { return preferences_ != nullptr; }
    /// Whether the Settings and Pause pages are made of the interface's controls: a pack game, unless
    /// its player asks for the pages of words (the settings' `[menus] new_pages = false`).
    bool new_menus() const;
    /// Reads the game's data from `files` (which must hold a supported Lightspeed release).
    /// `chance` is the stream of random numbers the game draws from. (Defined by the original
    /// games' side, with their content: original_campaign.cpp, which a program that loads them
    /// links.)
    static core::result<std::unique_ptr<campaign>>
    load(const vfs::vfs& files, const std::filesystem::path& save_dir, core::shared_rng chance = {});
    /// What a game is started from, apart from the files its mods change.
    struct start {
        std::string build_id;  ///< what names the game in a save
        hooks::game_data data; ///< the rules and species its module gives
        std::unique_ptr<const supply::content_source> content; ///< its words, tables and pictures
        /// The subsystems the game has, by name (none given: all eight). One that needs another
        /// cannot be there without it (see `subsystem_registry::unmet_needs`).
        std::optional<std::vector<std::string>> subsystems;
        /// The frame the game is drawn in, for a pack's game on the common module: set, the pages
        /// the game gives no layout for (the chart, the system page, the plain trade and talk
        /// pages) are laid out for that frame and moved with the menu's keys. Unset (the original
        /// games, and games with a module of their own): they are the original games' own.
        std::optional<screens::default_page_frame> default_pages;
        bool pack = false; ///< a game made of a pack's files (not an original game)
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
    const std::vector<std::string>& ending_program_words() const {
        return ending_part().ending_program_words;
    }
    std::uint64_t ticks() const { return ticks_; }
    /// Builds the ending's screen for a page (the game's pages decide the page).
    std::unique_ptr<ui::screen> make_ending_screen(ending_page page, int variant,
                                                   const std::string& scene = {});
    int current_cluster() const { return current_cluster_; }
    const std::vector<std::uint8_t>& ending_presence() const {
        return ending_part().ending_presence;
    }
    const std::vector<std::string>& fourth_cluster_names() const {
        return ending_part().fourth_names;
    }
    /// The status page's words, in the order the pages read them.
    std::vector<std::string> status_words() const;
    const std::vector<std::string>& congratulation() const { return ending_part().congratulation; }
    /// How many of each resource the cluster being played asks for.
    int resource_goal();
    const std::vector<int>& status_divisors() const { return ending_part().status_divisors; }
    const combat::ship_systems& player_ship() const { return ships().player_ship(); }
    /// The player's ship, whatever its shape.
    const combat::ship_model& player_model() const { return *ships().player_model(); }
    /// How many talks are open (a talk's screen, or one held in a room or a cockpit).
    int talks_open() const { return *talks_part().talks_open; }
    /// What the instruments in the cockpit's frame read: those of the cockpit there is, else those of the ship
    /// at rest.
    screens::instrument_readings instruments();
    /// The collision boxes of every model (null when the game's files gave none).
    const combat::hit_boxes* hit_boxes() const { return fights_part().hit_boxes.get(); }
    /// A conversation's world change (the action `event:<spec>` of its graph).
    void apply_event(const std::string& spec);
    /// What the trading page is drawn from, by its layout record (null when the game has none).
    const screens::trade_page::assets* trade_page_assets() const {
        return trade_part().trade_ui ? &*trade_part().trade_ui : nullptr;
    }
    const screens::engine_room::assets* engine_room_assets() const {
        return ship_part().engine_ui ? &*ship_part().engine_ui : nullptr;
    }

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
    /// The name of the subsystem the game leaves out that owns the screen `name` (empty: the
    /// screen's owner is there, or it is not a screen of the catalogue).
    std::string_view screen_left_out_by(std::string_view name) const;
    /// The sections of the saved game that modules keep (null: the campaign has no services yet).
    hooks::save_sections* module_sections() const {
        return services_ && services_->has<hooks::save_sections>()
                   ? &*ext::service_ref<hooks::save_sections>(*services_)
                   : nullptr;
    }
    /// Drops what a loaded game kept of the subsystems the game leaves out.
    void drop_left_out_components();
    /// Whether the game has the subsystem (all eight unless it leaves some out).
    bool has_subsystem(std::string_view name) const { return !subsystems_.is_left_out(name); }
    /// The screens of the catalogue the game has: all but those of the subsystems it leaves out.
    std::vector<std::string> available_screen_names() const;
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
    /// The screen a script's request asks for (hooks/script_requests.h), made now: a screen of the
    /// catalogue, a talk at the system the ship is at, or what the game's flow names for an event
    /// of the game's own (at the system the ship is at). Null where nothing is to be opened: `why`
    /// then says what could not be made (empty where the flow has no answer). A sound or a tune is
    /// not made here.
    std::unique_ptr<ui::screen> make_requested(const hooks::script_request& request,
                                               std::string& why);
    /// The screen of a 3D scene that `script` plays (scene3d/scene3d_screen.h), with its set file
    /// read and its bodies made: null where it cannot be made (`why` says why). The scene tells
    /// `scene3d_started` and `scene3d_ended`, and with a game being played it sets
    /// `scene3d.<name>.seen` as it begins.
    std::unique_ptr<ui::screen> make_scene3d(std::shared_ptr<scene3d::scene_script> script,
                                             std::string& why);
    /// The screen of the 3D scene a script registered as `name`, given `arguments` (JSON; empty:
    /// none): null where there is none or it cannot be made (`why` says why).
    std::unique_ptr<ui::screen> make_scene3d(std::string_view name, const std::string& arguments,
                                             std::string& why);
    /// Whether the game has the model `<set>:<mesh>` a 3D scene's body may be of (a mesh by its
    /// name, or by its number from 0).
    bool has_scene_model(std::string_view model) const;
    /// The name of the system at `index` of the cluster being played (its place in the cluster's
    /// file, from 0; with no game begun, the cluster the game would begin in): none where there is
    /// none (`starspeed.system_name`).
    std::optional<std::string> system_name_of(int index);
    /// What the game's files call that system (`star_system_info::key`).
    std::optional<std::string> system_key_of(int index);
    /// The number of the system of the game being played that the files call `key` (capital letters
    /// do not count): none where the game has none.
    std::optional<int> system_number_called(std::string_view key);
    /// Whether the ship has been to the system at `index` of the game being played (as
    /// `system_name_of` numbers them): none where there is no such system or no game
    /// (`starspeed.system_visited`).
    std::optional<bool> system_visited_of(int index);
    /// The place of the system the ship is at in the cluster's file (from 0), -1 where it is at
    /// none; none with no game (`starspeed.ship_system`).
    std::optional<int> ship_system_index();
    /// Puts the ship in the docking port named `<system>.<port id>` of the system it is at, which
    /// must be one that holds a ship: in the cockpit shown, or in the next one there. No docking is
    /// told (`starspeed.dock_ship`). False with `why`: it is not put there.
    bool dock_ship(std::string_view port_name, std::string& why);
    /// Has a model of the cockpit's world move as `order` says (`starspeed.flight`).
    screens::model_answer order_model(const screens::model_order& order);
    /// A call a script offers (`starspeed.offer_call`; campaign_calls.cpp).
    struct call_offer {
        bool story = false;      ///< rings in a fight, and again where it rings out
        int system = -1;         ///< the only system it rings at, by its place (-1: any)
        int ring_ticks = 2100;   ///< how long it rings
        int again_ticks = 4200;  ///< a story call: how long before it rings once more
    };
    /// False with `why` (full sentences): it is not offered.
    bool offer_call(int species, const call_offer& how, std::string& why);
    /// The species whose call is offered now (`starspeed.offered_call`).
    std::optional<int> offered_call();
    /// The offer is taken back (`starspeed.cancel_call`).
    void cancel_call();
    /// A line for the cockpit's console, said when it is free (`starspeed.notice`): false with no
    /// game, or with too many waiting. One left in a practice fight is that fight's alone.
    bool leave_notice(std::string_view line);
    /// The game's variable `name` as the cockpit's bars and dials read one (`variable_reading`).
    int variable_read(std::string_view name);
    /// Sets the mark the mod `mod` has on the chart by the system numbered `system`, or takes it
    /// away (no `mark`): false with no game, or no such system. The marks are kept as texts among
    /// the game's variables.
    bool mark_on_chart(std::string_view mod, int system,
                       const std::optional<screens::chart_mark>& mark);
    /// Puts the scripts' marks over the chart, after what the rules put there.
    void add_script_marks(screens::chart_overlay& overlay);
    /// A line put on the console of the cockpit there is at once, over what it shows, and kept
    /// nowhere: false where there is none, or its console holds the last line of the cockpit.
    bool say_notice_now(std::string_view line);
    /// The name, `<system>.<port id>`, of the docking port that holds the ship now, which a saved
    /// game keeps and `starspeed.docked_port` gives (empty: none holds it).
    std::string docked_port_name();
    /// Where a line for each call of a 3D scene's script goes (`--log`; none: nowhere).
    void set_scene3d_log(std::function<void(const std::string&)> log) {
        scene3d_log_ = std::move(log);
    }
    /// With no player (`--answers`): the answers the 3D scenes made from now on take at once at
    /// their choices, in order (the default past their end), each key they wait for pressed at
    /// once. None: the player answers again.
    void set_scene3d_answers(std::optional<std::vector<int>> answers) {
        scene3d_answers_ = std::move(answers);
    }
    /// Told as a 3D scene made from now on ends, with its screen (the walk; none: nothing).
    void set_scene3d_done(std::function<void(const scene3d::screen&)> done) {
        scene3d_done_ = std::move(done);
    }
    /// The system (its place in the cluster being played, from 0) a 3D scene's `here` and
    /// `bound` are taken to be, in place of the ship's and its journey's: the walk's, whose game
    /// has no journey (none: the ship's and its journey's).
    void set_scene3d_stand_in(std::optional<int> system) { scene3d_stand_in_ = system; }
    /// The 3D scenes the scripts have registered (null: the program runs no scripts).
    const hooks::scene3d_scripts* scene3d_scripts() const;
    /// The screen of the room a script registered as `name` (room/room_screen.h), given
    /// `arguments` (JSON; empty: none), with its set file read and its objects made: null where
    /// there is none or it cannot be made (`why` says why). The room tells `room_entered`,
    /// `room_clicked` and `room_left`, and with a game being played it counts its entries in the
    /// variable `room.<name>.entered`, from which (with its seeds) its own random numbers are
    /// seeded as it is entered.
    std::unique_ptr<ui::screen> make_room(std::string_view name, const std::string& arguments,
                                          std::string& why, const room_entering& how = {});
    /// Who a talk a room shows is with: the id of an object of the room, and its name (empty: the
    /// conversation's own).
    struct talked_with {
        std::string id, name;
    };
    /// The talk with the species `species` a room's script asks for (`r.talk`), at the system the
    /// ship is at: shown in the room through `presenter`, or (none) on its own page. Null with
    /// `why` where there is none, or a talk is open already (the room was entered from one).
    /// (`named_talk`'s number is taken for one that belongs to a name, wherever the ship is.)
    /// `with` is the object of the room it is with.
    std::unique_ptr<ui::screen> make_room_talk(int whose,
                                               std::shared_ptr<screens::talk_presenter> presenter,
                                               std::string& why, talked_with with = {});
    /// With no player (`--room --answers`, the walk): the answers the rooms made from now on take
    /// at once at their choices, in order, each word a handler waits on skipped at once. None: the
    /// player answers again.
    void set_room_answers(std::optional<std::vector<int>> answers) {
        room_answers_ = std::move(answers);
    }
    /// Told as a room made from now on is left, with its screen (tests; none: nothing).
    void set_room_done(std::function<void(const room::screen&)> done) {
        room_done_ = std::move(done);
    }
    /// The rooms the scripts have registered (null: the program runs no scripts).
    const hooks::room_scripts* room_scripts() const;

    /// The page of the system the ship is at (null in open space): where talk and trade are reached.
    std::unique_ptr<ui::screen> make_page_here();
    /// The cluster's status page, over the cockpit (null if the game's pictures for it cannot be read).
    std::unique_ptr<ui::screen> make_status_page();
    /// The star chart of the cluster (the ship's view of it). It tells `chart_opened` as it comes
    /// on display, and `chart_closed` as it goes or as a journey is taken from it.
    std::unique_ptr<ui::screen> make_chart();
    /// `chart` (a chart make_chart made) given the save and load keys of a game that says where it may be saved.
    std::unique_ptr<ui::screen> chart_with_file_keys(std::unique_ptr<ui::screen> chart);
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
    /// A practice fight against `species` in a new ship (Escape leaves it), or, in a game with a
    /// practice ship, in a copy of that ship as it is fitted, whose engine room the fight opens.
    /// Null if the fight's data is not there.
    std::unique_ptr<ui::screen> make_practice(int species, int level = 3);
    /// Whether the game has a practice ship: rules of its own and a `practice` entry in its ship.
    bool has_practice_room() const;
    /// The practice ship with its stock: made as a new game's ship the first time it is asked for,
    /// and kept while the program runs. Null for a game with no practice ship.
    combat::ship_holder* practice_ship();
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
    /// What an arrival at `to` shows, once the world has the ship there, told of nothing (a
    /// journey's end tells `drive_exit` and `arrived` as it comes on display). At the home base of
    /// a game with fights it is the docking, or the home's page where there is no docking; in a
    /// game without fights, what an arrival elsewhere shows. (`movie`: set where it is the
    /// docking.)
    std::unique_ptr<ui::screen> arrival_screen_of(entt::entity to, bool& movie);

    /// Whether arriving at the system ends the game: the goals' page has been read and a colony site is mined there.
    bool colony_ship_waits(entt::entity system) const;
    /// Gives the status page its second page when every resource is at its goal and a colony is settled.
    void congratulate_if_met(screens::status_screen::data& page);
    /// The ending, as the original's end of the game shows it, for the game as it stands: the way
    /// the expedition went is read from the world (the resources in the hold, the score, the
    /// species whose systems are gone, the treaty with the species the ending names). Null if the
    /// game's files lack what it needs.
    /// The ending for the rules' outcome, or for the outcome the layout declares as `outcome_name`.
    /// Tells `before_ending` (which may call it off: null) and `ending_reached` first, unless
    /// `told` is false (the launcher's own screens).
    std::unique_ptr<ui::screen> make_ending(const std::string& outcome_name = {}, bool told = true);
    /// The same for a given account of the expedition.
    std::unique_ptr<ui::screen> make_ending(const expedition_record& record);
    /// Why `make_ending()` cannot make a screen for the game as it stands: what the game's files
    /// lack, as a line an author can act on. Empty if nothing it can name is wrong (it makes one,
    /// or something its words cannot say stops it). Changes nothing.
    std::string ending_problem();
    /// Whether the game has a conversation with `species` in the cluster it is in.
    bool has_conversation(int species) const;
    /// The number `meet` and `has_conversation` take for the conversation that belongs to the name
    /// `name` and to no species (below 0), or 0 where the game has none.
    int named_talk(const std::string& name) const;
    /// The names of those conversations.
    std::vector<std::string> named_talks() const;
    /// Whether a system's page has a Fly line (what it opens is the screen `flat_flight`): the
    /// original games' page always has, a pack's game has one when it has `fights` and the ship's
    /// models and its layout does not leave `fly` out of its menu.
    bool system_page_offers_flying() const;

    /// A visit to the home base: what the game's world events make of the ship as it arrives (the
    /// original's: the tanks, the missiles and the mining pods are filled and the armour reserve
    /// grows with the time since the last visit).
    void visit_home();
    /// The pod's work (what the game's world events say it is: in the original a new ship at the
    /// home base, for the time it takes); false if there is no home.
    bool bring_pod_home();
    /// What a won fight against a system's base does to the system: it is taken (its flag set,
    /// no longer a home or colony), its name is marked as a former one, and the ship's tanks are filled.
    void take_system(entt::entity system, int species);
    /// What a fight won at `system` (or in open space) against `species` at `level` leaves behind.
    void win_fight(entt::entity system, int species, int level, bool opening = false);
    /// Whether, in a game with `fleets_stay_gone`, the fleet at `system` was beaten in this visit
    /// (kept in the player's variables, so a save keeps it): set by a won fight, cleared by the
    /// next arrival.
    bool fleet_beaten_at(entt::entity system) const;
    void set_fleet_beaten_at(entt::entity system);
    /// The ship moves on from the system it is at (a drive, a pod landing, a talk that carries it
    /// off): in a game with `fleets_stay_gone` the visit is over and the fleet there may meet it
    /// again.
    void end_the_visit();
    /// What a fight won against `species` at `level` does to the species: it is counted, and the cluster's species take
    /// stock of it.
    void take_stock_after_fight(int species, int level);
    /// How many of the species' worlds have not been taken.
    int live_worlds(int species) const;

    /// The species that is about to find the ship (0 when none).
    [[nodiscard]] int forced_meeting() const { return travel_part().forced_meeting; }
    std::vector<std::string>
        delivery_names_; ///< Hyperspeed: the world of the delivery, a colony and a homeworld

    /// A practice fight against enemy species `species` (2 to 18; in Hyperspeed to 30) at `level` (0 to 3, the original's four
    /// difficulty levels: 0 and 1 bring a carrier where the species has one). Null if the game's files
    /// lack what the fight needs.
    /// With `empty` the ship is in open space with no enemy (the cockpit of a ship adrift).
    /// The lines the approach to a fight puts up (see `combat::fight_message`).
    const std::array<std::string, 12>& combat_messages() const {
        return fights_part().combat_messages;
    }
    /// The spindrive's rush (the cockpit with the stars streaming past) for `frames` game frames,
    /// then `next`. (With the cockpit's assets missing, `next` itself.)
    std::unique_ptr<ui::screen> drive_view(std::unique_ptr<ui::screen> next, int frames);
    /// (With no species, the one the empty cockpit is made with.) A `scratch` fight is fought in a
    /// new ship of its own and leaves nothing in the game: not the ship, its hold, the world, the
    /// species' standing or what the game's flow is told.
    std::unique_ptr<ui::screen> make_combat(int species = hooks::no_species, int level = 2,
                                            bool approach = false, entt::entity system = entt::null,
                                            bool empty = false, bool opening = false,
                                            bool scratch = false);

    /// The encounter on now: what the pack's file says, where it is, whose ships are there, and
    /// what the ship and its hold had as it began (for what the file does not keep).
    struct encounter_on {
        supply::place_encounter def;
        entt::entity system = entt::null;
        int species = hooks::no_species; ///< who answers a hail (none: there are no ships)
        std::vector<int> peoples;        ///< every species there, by number, lowest first
        combat::ship_holder ship;
        trade::ship_cargo cargo;
        survey::mining_hold mined;
        /// The ship as it was before what the encounter changes was lent to it, while it is.
        std::optional<combat::declared_ship> own;
    };
    std::optional<encounter_on> encounter_;
    /// The encounter that ended at peace, while the ship stays: its cockpit keeps the same ships.
    std::optional<encounter_on> encounter_ships_stay_;
    /// Begins a new game that is thrown away in the first cluster with a system `wanted` accepts by
    /// its key, and puts the ship there: that system (null: there is none, or it could not be
    /// made, and `key` is then the system's where one was found).
    entt::entity start_try_at(const std::function<bool(const std::string& key)>& wanted,
                              std::string& key);
    std::string tried_encounter_; ///< the encounter `try_encounter` asks for (else empty)
    /// Who the talk now being made for a room is with (else null).
    const talked_with* talk_with_ = nullptr;
    /// The variables `try_talk` was given, while it makes the talk (else null).
    std::shared_ptr<const variables> tried_talk_;
    /// A game made to try an encounter or a conversation: nothing of it is saved.
    bool throwaway_ = false;
    bool encounter_put_back_ = false; ///< the last end changed the ship: the cockpit takes it
    bool call_cut_ = false; ///< a live call is being cut short: its talk's end leads to nothing
    entt::entity encounter_back_to_ = entt::null; ///< where an escape pod that never left is
    /// Keeps the number the chances of this game's encounters are worked out from, where the pack
    /// has encounters and the game has none yet.
    void note_encounter_game();
    int species_called(const std::string& name) const;
    /// The encounter whose ships the cockpit at `system` with `species` has, or null.
    const encounter_on* encounter_ships_at(entt::entity system, int species) const;
    const supply::place_encounter* choose_encounter(entt::entity to);
    /// The cockpit of the encounter an arrival at `to` meets, or null for an arrival as ever.
    std::unique_ptr<ui::screen> begin_encounter(entt::entity to);
    void put_back_after(const encounter_on& on, std::string_view outcome);
    /// Fits and wears the ship as the encounter on says, once; and takes that back (true if
    /// there was anything to take).
    void lend_to_encounter();
    bool take_back_from_encounter();
    /// Ends the encounter on, if one is: `outcome` as `encounter_ended` tells it.
    void end_encounter(std::string_view outcome);

    /// Starts a new game in cluster `index` (1 or 2): fills the world and returns the chart screen.
    std::unique_ptr<ui::screen> start_new_game(int cluster_index);
    /// What the menus start: a new game as the original begins it, in the cockpit with the opening
    /// fight (the opening species), then the ship adrift in its cockpit. (With the fight's assets
    /// missing, the chart.)
    std::unique_ptr<ui::screen> begin_new_game(int cluster_index);
    /// What a menu's new game opens: where the game asks for a pilot (`pilot.json`), the page that
    /// makes one, which then begins the game with it; else as `begin_new_game`.
    std::unique_ptr<ui::screen> new_game_from_menu(int cluster_index);
    /// The screen of one of the places a new game starts at (`rules/new_game.json`), in the game in
    /// hand: null with `why` where it cannot be made.
    std::unique_ptr<ui::screen> make_new_game_place(std::size_t index, std::string& why);
    /// What makes the places that are the front end's, a sequence and a page of the menus (none:
    /// the program has neither).
    using front_place_maker =
        std::function<std::unique_ptr<ui::screen>(const hooks::new_game_place&, std::string& why)>;
    void set_front_places(front_place_maker maker) { front_places_ = std::move(maker); }

    /// A try of the pack's encounter `name`: a new game that is thrown away, the ship at the
    /// first place the encounter names, and the encounter begun there whatever its conditions,
    /// chance and count say. Nothing of such a game is saved. Null with `why` where it cannot be
    /// made.
    std::unique_ptr<ui::screen> try_encounter(const std::string& name, std::string& why);
    /// A try of the approach to a station: a new game that is thrown away, and the ship coming out
    /// of the drive in its cockpit at the station's system, with no fleet, encounter or scene in
    /// the way. `name` is a docking port's name (`haven.arm`), or its system's alone for the first
    /// port there. `told` is given a line that says how far the port is from where the ship starts.
    /// Null with `why` where it cannot be made.
    std::unique_ptr<ui::screen> try_station(const std::string& name, std::string& told,
                                            std::string& why);
    /// A try of the conversation `name` (its graph's name in the game's list): a new game that is
    /// thrown away, the ship at a system of the people spoken to, and the talk opened there as the
    /// game opens it. `given` is a JSON object of variables, name to whole number or text (empty:
    /// none), which hold as the talk opens whatever the game itself would say of them, and until
    /// the talk changes them. Null with `why` where it cannot be made.
    std::unique_ptr<ui::screen> try_talk(const std::string& name, const std::string& given,
                                         std::string& why);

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
    /// The pilot's name a saved game holds (empty: none, or the file is no saved game of this
    /// game's).
    std::string saved_pilot(const std::string& name) const;
    /// Whether the game has saved games of an original to read and write.
    bool case_names() const { return content_->window_pages().dialog.case_names != 0; }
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
    /// hold, fuel, missiles and score, the species' records and the prices. Returns the chart
    /// screen, as loading does. Writes the game as a saved game of the original (version 1 for
    /// Lightspeed, 3 for Hyperspeed). What an imported one held that this game does not use is
    /// written out again. (Both through the codec the game's rules hold, `original_saves`: none,
    /// and the game has none.)
    core::result<void> export_original_save(const std::filesystem::path& file);
    core::result<std::unique_ptr<ui::screen>> import_original_save(const std::filesystem::path& file);
    /// A game saved by this program, as `load_from` reads it (the screen it resumes at unmarked).
    core::result<std::unique_ptr<ui::screen>> load_saved_game(const std::filesystem::path& file);
    std::filesystem::path save_path() const { return save_dir_ / "quicksave.json"; }
    /// Whether the game may be saved on the screen or page named (see `hooks::save_points`): a game
    /// that declares where it may be saved allows it at its checkpoints and the pages inside them;
    /// the original games' rule is decided by the cockpit.
    /// (Never while an encounter is on.)
    /// (Never while a room is in the stack, whatever is over it, but from the room itself
    /// (`room`), where the game names it inside a checkpoint and one room is up.)
    bool may_save_on(std::string_view screen) const {
        if (screen == "room")
            return room_save_refusal().empty();
        return !encounter_ && !throwaway_ && *rooms_open_ == 0 && data().saving.allows(screen);
    }
    /// Saves the game to `file` from the screen or page named `screen`. Where saving is not allowed
    /// it is refused, naming the screen. The saved game resumes at the checkpoint the screen is, or
    /// is inside (made with `args`, which are those the checkpoint is made with: the system it
    /// shows and the like); what is only on a page, such as an offer on a table, is not in it. A
    /// game that declares no places saves as `save_to` does.
    /// Why the room shown may not be saved in now (empty: it may): the game names no room inside a
    /// checkpoint, no one room is up, or what the checkpoint is made with would leave something
    /// behind that is pending or under way: a journey (a meeting, a warning, the drive), a fight,
    /// a fleet near the cockpit, or a room entered from a talk between ships. In the game's own
    /// words for a place it may not be saved at.
    std::string room_save_refusal() const;
    /// Whether the game could be saved were it not for the page that is up, or for what goes on in
    /// the room: the room allows it, or, with none up, the game may be saved at the cockpit, the
    /// chart or a system's page.
    bool may_save_under_page() const;
    /// Saved from a room (`room`), `room` is what it keeps (its name, arguments and state).
    core::result<void> save_from(std::string_view screen, const hooks::screen_args& args,
                                 const std::filesystem::path& file,
                                 const std::optional<nlohmann::json>& room = std::nullopt,
                                 const std::string& room_over = {});
    /// The name of the game's automatic save, which a script asks for (`starspeed.autosave`), as
    /// the load dialog lists it.
    static constexpr const char* autosave_name = "autosave";
    /// The entry of a saved game that says it is an automatic one.
    static constexpr const char* automatic_key = "automatic";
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
    void use_events(ext::event_bus& events);
    ~campaign();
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
            player, survey::mining_hold{data().numbers.starting_pods,
                                        std::vector<int>(data().systems.kinds.size())});
    }
    /// What one pod of each kind of deposit gives the hold, by kind: an item's number, or -1 for
    /// nothing (a kind that yields nothing, or an id the game's list lacks).
    std::vector<int> deposit_yields() const {
        std::vector<int> out;
        for (const auto& kind : data().systems.kinds)
            out.push_back(kind.yields.empty() ? -1 : data().items->find(kind.yields));
        return out;
    }
    /// A deposit's site as the game's own kinds have it: a game that declared its layout gives
    /// the kind's item, not the original's resource of that number.
    void give_site_its_yield(survey::mining_site& site) const {
        if (!data().systems.declared)
            return;
        site.yields_to_hold = false;
        const auto yields = deposit_yields();
        const auto type = static_cast<std::size_t>(survey::deposit_type(site.deposit));
        site.yields_item = type < yields.size() ? yields[type] : -1;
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
        return trade::ship_cargo{trading().starting_goods(), data().numbers.tank,
                                 data().numbers.craft_store};
    }
    /// What a species charges and pays now (null: it has no row).
    const trade::price_row* price_row_of(int species) const {
        const int row = species - 2;
        return row < 0 || static_cast<std::size_t>(row) >= trading().prices().size()
                   ? nullptr
                   : &trading().prices()[static_cast<std::size_t>(row)];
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
    /// The world's variables that hold text, beside them (null: no game is being played).
    text_map* mod_texts();
    /// What a socket of the declared ship holds, for a script: the fitted item's id (empty: none),
    /// whether it works and whether a hit knocked it out. Nothing without such a socket.
    struct socket_look {
        std::string part;
        bool working = false, hit = false;
    };
    std::optional<socket_look> look_at_socket(std::string_view bay, int index) const;
    /// How many of an item (by id) the hold carries; nothing where it cannot be counted, with the
    /// reason in `why`. In a game without trade, which has no hold, the loose parts of a ship of
    /// the game's own shape are counted where the ship keeps them.
    std::optional<long long> hold_count_of(std::string_view item, std::string* why = nullptr) const;
    /// How many spares of the item `number` the ship keeps itself; nothing where the item is no
    /// part of a ship of the game's own shape (the money is none).
    std::optional<long long> ship_spares_of(int number) const;
    /// A mod's page over the game being played (null if it cannot be drawn).
    std::unique_ptr<ui::screen> make_mod_page(screens::page_source source);
    /// The pages of the mods a key or a line of a menu opens, each once, as it opens them.
    std::vector<std::unique_ptr<ui::screen>> mod_pages();
    /// The page this tick's keys ask for, over a cockpit or a chart (null: none).
    std::unique_ptr<ui::screen> page_for_keys(const input::input_state& in);
    /// Takes airplane control and the graphics detail from the player's settings, and keeps there what the cockpit's
    /// keys change of them.
    void set_preferences(std::shared_ptr<preferences> kept);
    /// By key: the names this copy's talks give systems they empty or hand over (`rename_system`).
    const std::map<std::string, std::string>& talk_names() const { return talks_part().talk_names; }

    /// What the status page of any game is drawn from (nothing if the game's pictures for it cannot
    /// be read).
    std::optional<screens::status_screen::assets> status_assets();

    /// What draws the game's screens.
    present::presentation& presentation_service() const {
        return *ext::service_ref<present::presentation>(*services_);
    }
    /// Whether the display draws full colour (not, where nothing says what draws the screens).
    bool draws_full_colour() const {
        return services_ && services_->has<present::presentation>() &&
               presentation_service().draws_full_colour();
    }
    /// Whether it draws words and shapes in colours of their own too, not in palette entries.
    bool draws_own_colours() const {
        return draws_full_colour() && presentation_service().draws_own_colours();
    }
    /// What makes the opening movie and the arrival at the home base (null: the game's rules hold
    /// none).
    const screens::opening_maker* opening_maker() const {
        return services_ && services_->has<screens::opening_maker>()
                   ? &*ext::service_ref<screens::opening_maker>(*services_)
                   : nullptr;
    }
    /// What the wide world's fights are dressed with (null: the game's rules hold none).
    const screens::wide_fight_parts* wide_fight_parts() const {
        return services_ && services_->has<screens::wide_fight_parts>()
                   ? &*ext::service_ref<screens::wide_fight_parts>(*services_)
                   : nullptr;
    }
    /// What makes the packs' 3D scenes and rooms (null: the game's rules hold none).
    const scenes_and_rooms* scenes_and_rooms_held() const {
        return services_ && services_->has<scenes_and_rooms>()
                   ? &*ext::service_ref<scenes_and_rooms>(*services_)
                   : nullptr;
    }
    /// A saved game's room, judged by the maker of the rooms (`read_saved_room`); none: refused.
    core::result<saved_room> read_room_saved(const nlohmann::json& in) const;
    /// How the default ending rules reckon how the expedition went (the rules' own, else a record
    /// of the game's own species).
    const ending_reckoner& ending_reckoning() const {
        return services_ && services_->has<ending_reckoner>()
                   ? *ext::service_ref<ending_reckoner>(*services_)
                   : own_species_reckoning();
    }
    /// The codec of the original games' saved games (null: the game's rules hold none).
    const original_saves* original_saves_held() const {
        return services_ && services_->has<original_saves>()
                   ? &*ext::service_ref<original_saves>(*services_)
                   : nullptr;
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
    /// What the subsystems ask of each other (see `subsystem_services.h`).
    trade_access& trading() const { return trade_part(); }
    travel_access& travelling() const { return travel_part(); }
    ship_access& ships() const { return ship_part(); }
    cockpit_access& cockpits() const { return fights_part(); }
    /// The cockpit that has the ship in hand, the one the drive has led to among them (null: none).
    /// The one to ask but for what a page draws (see `cockpit_access::cockpit_pages_show`).
    screens::combat_screen* cockpit_in_hand() const {
        for (const auto* const known :
             {&cockpits().cockpit_pages_show(), &cockpits().cockpit_come_to()})
            if (const auto there = known->lock())
                return *there;
        return nullptr;
    }
    bool menu_assets(screens::cockpit_menu_screen::assets& a);
    std::unique_ptr<ui::screen> make_options_menu();
    /// What follows a ship destroyed: the game is forgotten, and a page offers to load a saved
    /// one, to go to the main menu or to quit. Never null.
    std::unique_ptr<ui::screen> make_destroyed_page();
    /// The Settings pages (null without the player's settings: see `set_preferences`).
    std::unique_ptr<ui::screen> make_settings_menu();
    /// The opening's credits: the cockpit as the bay's doors open, then the pages. Null if the copy lacks them.
    std::unique_ptr<screens::credits_screen> make_credits();
    std::shared_ptr<content::image> load_bay_doors();
    std::unique_ptr<ui::screen> make_alien_menu();
    /// How the expedition went, as far as the world knows: a record of as many species as the
    /// rules' reckoning asks for (`ending_reckoning`).
    expedition_record expedition_of_world() const;
    std::unique_ptr<ui::screen> original_status_page();
    std::unique_ptr<ui::screen> ending_screen_of(const expedition_record& record,
                                                 const ending_outcome& outcome);
    /// The page the original's sentence plan makes for the outcome, over the ending's scene.
    std::unique_ptr<ui::screen> ending_screen_of_words(const expedition_record& record,
                                                       const ending_outcome& outcome);
    /// Whether the original's sentence plan has all the words it needs (a pack has none).
    bool ending_plan_complete();
    hooks::game_pages& pages_service() const {
        return *ext::service_ref<hooks::game_pages>(*services_);
    }
    int journey_distance(entt::entity to) const;
    std::string journey_line(entt::entity to) const;
    /// Tells whoever listens; false if one of them called it off.
    template <class Event> bool publish(Event event) const { return !events_ || events_->publish(event); }
    /// A deposit in `system` has been mined.
    void tell_mined(entt::entity system, int type);
    /// Mining in `system` has come to `result`: told where it has not mined.
    void tell_mining_failed(entt::entity system, survey::mine_result result);
    /// Tells what is found changed since it was last told, by comparing: the ship's parts, the
    /// hold (changed by `why`), the species' standings and the systems' fields. Nothing is told
    /// while a saved game is loaded, or the first time after a game was started or loaded (what
    /// there is then is only taken as it is).
    void tell_compared(std::string_view why);
    /// What `tell_compared` last saw.
    struct compared {
        bool taken = false;
        int cluster = 0;
        std::shared_ptr<const trade::item_table> items; ///< the list the hold counted
        std::vector<std::int64_t> hold;                 ///< by item number
        std::vector<std::string> bays;                  ///< the ship's bays, by name
        std::vector<std::vector<std::string>> parts;    ///< by bay, by socket ("": none)
        std::vector<std::string> standing_names;        ///< the variable of each species' standing
        std::vector<std::int64_t> standings;            ///< by species, from the first alien
        std::vector<std::vector<std::int64_t>> systems; ///< by system in file order: its fields
        std::vector<int> system_numbers;                ///< each one's place in the file
    };
    compared compared_;
    ext::event_bus::token settling_token_ = 0;
    /// A base beaten in a fight, told after the fight's end (see `tell_base_beaten`).
    std::optional<hooks::base_beaten> beaten_untold_;
    bool beaten_after_end_ = false; ///< a fight's end is handing the ship back
    /// Has a trade page tell `trade_opened` and `trade_closed` as it comes and goes.
    void tell_trade_shown(ui::screen& page, int species);
    /// Tells the base beaten in the fight that has ended, if one was.
    void tell_base_beaten();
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
    /// The places a new game starts at: whether each screen named is one of the game's, those from
    /// `index` on, one after another, and the first of them with the ship put at its system (null:
    /// the game names none, or none can be made, as the error stream says).
    core::result<void> judge_new_game() const;
    std::unique_ptr<ui::screen> new_game_places_from(std::size_t index);
    std::unique_ptr<ui::screen> start_of_new_game();
    front_place_maker front_places_;
    /// What the end of a talk held at a system leads to.
    struct system_talk_end {
        enum class kind {
            stay,    ///< the ship is where it was
            hostile, ///< the system's fleet fights
            moved,   ///< the talk has moved the ship elsewhere
            page,    ///< the game's flow opens a page (an ending, say)
        };
        kind what = kind::stay;
        std::unique_ptr<ui::screen> page;    ///< the flow's (for `page` alone)
        std::optional<std::string> greeting; ///< what a cockpit made after it says
    };
    /// What is done as a talk with `species` at `system` has ended: the game's flow is told, the
    /// ship moved where the talk moved it, and the talk's hostility taken up.
    system_talk_end after_system_talk(entt::entity system, int species);
    /// The screen that follows a talk held at a system on the talk's own page: a cockpit made
    /// afresh, or what the talk led to.
    std::unique_ptr<ui::screen> screen_after_system_talk(system_talk_end end, entt::entity system,
                                                         int species, int level);
    /// The screen a flow step names, or null with the reason in `why`.
    std::unique_ptr<ui::screen> screen_of_step(const hooks::flow_step& step, std::string& why);
    std::set<std::string>
        refused_screens_; ///< names a flow gave that no screen answers to, each told of once
    /// The end of a fight is held, to be told once the escape's damage is drawn (see
    /// `combat_screen::assets::hold_end_told`), and what tells it.
    bool fight_end_held_ = false;
    std::function<void()> held_fight_end_;
    /// The screens made now are a saved game's being loaded: they tell nothing of the game (the
    /// saved game holds what was told before).
    bool untold_ = false;
    /// The talk made now is put at the state a saved game has it in: the actions of its opening,
    /// whose outcome the saved game holds, are not run again, nor does what its opening changes go
    /// into the ship and the world.
    bool talk_resumed_ = false;
    /// What tells the chart a journey is being taken from is left (told as the ship sets out).
    std::function<void()> chart_left_;
    /// A system's place in its cluster's file, as the events give it (-1: none).
    int system_number(entt::entity system) const;
    /// That of the system the ship is at (-1: it is in open space).
    int here_number() const;
    /// The order of what a screen tells as it comes on display (`ui::screen::tell_when_shown`):
    /// out of the drive, the arrival, a docking, then the screen's own.
    enum shown_order : int { exit_told = 0, arrival_told = 1, dock_told = 2, screen_told = 3 };
    /// Tells `drive_exit` at `system` as `shown` comes on display.
    void tell_drive_exit(ui::screen& shown, entt::entity system);
    /// `next`, which a hail held in the drive leads to, told as the ship out of the drive in open
    /// space (unless it is the drive's rush going on).
    std::unique_ptr<ui::screen> out_of_the_drive(std::unique_ptr<ui::screen> next);
    /// The ship sets out on the journey begun to `to` from `from` (a place, as `system_number`):
    /// `journey_chosen` and `departed` are told.
    void tell_set_out(int from, entt::entity to);
    std::set<std::string>
        missing_pictures_; ///< system pictures the layout asks for that are not there, told of once
    /// The pictures of the star map's dots, kept while the game is played.
    std::shared_ptr<screens::star_map::dot_store> star_map_dots_;
    hooks::talk_actions& talk_service() const {
        return *ext::service_ref<hooks::talk_actions>(*services_);
    }
    /// Gives a script's function that is called for a talk the calls of the room shown, for as long
    /// as what this answers lives (see `scenes_and_rooms::lend_room`).
    std::shared_ptr<void> lend_room();
    /// An action of the conversation with `species`: asked of the service, and the screen it names
    /// built (null: the conversation goes on). `sync` carries the ship to and from the variables
    /// (see `hooks::talk_call`).
    std::unique_ptr<ui::screen> talk_action(int whose, const std::string& action,
                                            std::map<std::string, std::int64_t>& vars,
                                            const std::function<void(bool)>& sync);
    /// The original's answer to an action, which the common module's service gives.
    /// The 3D scene the talk on display asked to have played after it (`scene3d_after:`), made
    /// and forgotten (null: none, or it cannot be made, which is said).
    std::unique_ptr<ui::screen> scene_after_talk();
    hooks::talk_result original_talk_action(int species, const std::string& action,
                                            std::map<std::string, std::int64_t>& vars,
                                            const std::function<void(bool)>& exchange_ship);
    /// What the "%s" of the talk now opening stands for: the species its graph names, or else
    /// `words`, which the species' own handler made (empty: nothing).
    std::function<std::string(int)> original_talk_insert_for(hooks::species_number species,
                                                             std::function<std::string(int)> words);
    std::array<std::int16_t, 3> ship_position() const;
    bool treaty_with(int species) const;
    bool takes_no_system(int species) const;
    std::unique_ptr<ui::screen> make_system_screen(entt::entity system);
    /// The cockpit at a system as an arrival finds it: the people whose base stands there are in
    /// sight (at peace, as an approach is), whether or not they have been spoken to, and the
    /// system's name is the greeting. In open space, or at a system with nobody, the plain cockpit.
    std::unique_ptr<ui::screen> make_system_cockpit(entt::entity system);
    /// What the probe brings up at a system: the page the game's flow names for the `probe` event
    /// (null where it names none), after the probe's scan has been made as the page's layout asks.
    std::unique_ptr<ui::screen> probe_page_of(entt::entity system);
    /// Whether the game's flow gives a page for the probe at this system.
    bool flow_answers_probe(entt::entity system);
    /// Makes the scan the probe makes (the second, where the layout's `scan_probes` is 2) at a
    /// system whose page hides what is not scanned: reads its deposits unless its people refuse
    /// (`scan_refused_` says so for the page being made).
    void scan_system(entt::entity system);
    /// The system's people will not have it scanned: their attack rule on a standing is met now.
    bool scan_refused_by(int species);
    std::optional<content::palette> load_named_palette(const std::string& member);
    std::vector<std::string> dialog_words_; ///< the file dialog's words
    std::vector<std::string> menu_words_; ///< the cockpit menus' title and choices
    std::vector<std::vector<std::string>>
        word_pages_; ///< the pages of words drawn in the cockpit (credits first)
    std::string mine_from_chart(entt::entity system, int body);
    /// Brings the ship's spares in line with the hold after a mining rule has run.
    void mining_changed_hold();
    /// Sets the ship off for a system (burning fuel and taking time leg by leg) and returns the
    /// screen it leads to, or null with a `refusal`, or null if the ship is already there.
    std::unique_ptr<ui::screen> travel_to(entt::entity to, std::string& refusal);
    std::unique_ptr<ui::screen> fly_on();
    /// Flies a journey just begun (`fly_on`) and returns the rush that leads to what it came to.
    /// With `in_the_drive` (the flow of `journey_meetings`: a meeting held in the drive has let the ship go) the rush
    /// carries on the drive that was running: its hum and its stars go on.
    std::unique_ptr<ui::screen> drive_on(bool in_the_drive = false);
    /// What follows a meeting that lets the ship go, or a talk that ends in peace: in the flow of `journey_meetings`
    /// the rest of the journey is played in the drive (`drive_on`), for the time of the legs it flies, to the next
    /// meeting or the arrival; otherwise the journey is flown on at once (`fly_on`).
    std::unique_ptr<ui::screen> go_on(bool in_the_drive);
    /// In the flow of `journey_meetings`: the frames the drive's rush lasts for the legs `from` to `to` (exclusive) of
    /// the journey, the rush of the whole journey (as the original games have it) shared out among its legs.
    int drive_frames_for(std::size_t from, std::size_t to) const;
    /// What an arrival at `to` leads to, once the world has the ship there; it tells `drive_exit`
    /// and `arrived` as it comes on display.
    std::unique_ptr<ui::screen> arrival_screen(entt::entity to);
    /// A fleet met on a journey is hailed: its conversation opens, and when it ends the fight
    /// `fight` makes follows if the talk said the fleet attacks, otherwise the journey goes on. A fleet with no
    /// conversation opens `fight`, except where `goes_on_without_talk` (the flow of `journey_meetings`, for a fleet that
    /// did not decide to attack): the journey goes on.
    std::unique_ptr<ui::screen> hail_fleet(int species, int level,
                                           std::function<std::unique_ptr<ui::screen>()> fight,
                                           bool goes_on_without_talk = false);
    /// Whether the game has a conversation for `species` in this cluster (one a hail would open).
    bool has_talk_with(int species) const;
    /// Whether the game can fly a fight at all (it has the fights and the ship, and their data is ready): a
    /// game that cannot meets no one on a journey in the flow of `journey_meetings`.
    bool can_fly_fights() const;
    /// In a game with `journey_meetings`: whether the leg just flown meets a fleet, by the cluster's `meet_one_in` or
    /// `meet_percent` (the numbers are drawn here, before the rules are asked who is met).
    bool leg_meets_a_fleet();
    /// Whether a fleet of `species` met on a journey attacks, by its rule for the cluster (the
    /// rule's chance is drawn each time).
    bool attack_rolled(int species);
    /// The fight with a fleet that attacks on a journey: the ship is pulled out of the drive, the
    /// journey ends where it is, and the cockpit says who attacks.
    std::unique_ptr<ui::screen> attack_screen(int species, int level, bool from_the_drive = true);
    /// The cockpit that holds the ship while a fleet that may be hailed is met on a journey in a
    /// game whose meeting may be flown (see `combat_screen::meet`); null if there is none.
    /// With `engaged` the fleet has engaged the ship already (a warning in the drive ended in it):
    /// a ship that stands still is attacked, with no roll.
    std::unique_ptr<ui::screen> flown_meeting(int species, int level, bool engaged = false,
                                              bool from_the_drive = true);
    /// In a game with `meetings_warn_first`: the cockpit that keeps the ship in the drive while a
    /// fleet of `species` is near (see `combat_screen::warn`), the warning `run` frames in. A fleet
    /// that engages (`engage_at` above -1) drops the ship out at that frame into the meeting, the
    /// probe key drops it out into the hail, and otherwise the journey goes on. Null if there is
    /// no cockpit to warn in.
    std::unique_ptr<ui::screen> warning_in_drive(int species, int level, int engage_at,
                                                 int run = 0);
    /// In a game with `meetings_never_block`: the cockpit of a fleet of `species` met on a journey,
    /// flown as any cockpit is, with the fleet's line up (see `combat_screen::meet_open`), the
    /// meeting `run` frames in. The probe key hails the fleet; a fleet that engages (`engage_at`
    /// above -1) attacks at that frame, and otherwise the journey goes on when the time has run.
    /// Null if there is no cockpit to meet in.
    /// In a game with `journey_meetings` the meeting lasts the cluster's seconds (as the rules say, asked once: a save
    /// that was made in one keeps `length`, in frames, and a load does not ask again), a fleet that attacks
    /// (`engage_at` 0 or more, whatever it is) ambushes at the end of them, and a hail is answered only as
    /// `travel_rules::answers_hail` says (`hailed`: a fleet that ignored one is not hailed again).
    std::unique_ptr<ui::screen> open_meeting(int species, int level, int engage_at, int run = 0,
                                             int length = 0, bool hailed = false);
    /// In a game with `journey_meetings`: the meeting with a fleet of `species` met on a journey,
    /// held in the drive (see `combat_screen::meet_in_warp`), `run` frames in, lasting `length`
    /// frames (0: as the rules say now, asked once). The ship does not drop out of the drive unless
    /// a hail the fleet answers is made (the hail key, free: its talk opens; a hail that is ignored
    /// is told so and the meeting goes on in the drive, to its end, `hailed` keeping that it was
    /// made), or the time runs out on a fleet that `attacks` (its fight opens, the ship dropping
    /// out of the drive into it). A fleet that does not attack lets the ship go on in the drive,
    /// the journey going on from the leg. Null if there is no cockpit to hold it in.
    std::unique_ptr<ui::screen> warp_meeting(int species, int level, bool attacks, int run = 0,
                                             int length = 0, bool hailed = false);
    /// The stretches a journey of `distance` is flown in: the cluster's `leg_length` in a game with
    /// `journey_meetings` that has an encounter table, else the rules'.
    std::vector<int> legs_for(int distance) const;
    /// In a game with `journey_meetings`: how many frames a meeting with `species` lasts.
    int meeting_frames(int species) const;
    /// Puts the journey a save made on one was on, as `args` say (where it set out, how many legs
    /// were flown, where it was bound); false if they do not name one of this world.
    bool resume_journey(const hooks::screen_args& args);
    /// The meeting a saved game was made in, as `args` (see `save_site_for`) say: the journey is
    /// put as it was, and the cockpit holds the ship as it did.
    std::unique_ptr<ui::screen> resume_meeting(const hooks::screen_args& args);
    /// The warning in the drive a saved game was made in, as `args` say: the journey as it was,
    /// and the warning as far run.
    std::unique_ptr<ui::screen> resume_warning(const hooks::screen_args& args);
    /// What a save made in a cockpit resumes with, if it is made in a meeting or near a fleet that
    /// has not turned on the ship: the fleet, and the meeting's state (empty for neither).
    hooks::screen_args cockpit_resume(const screens::combat_screen& cockpit, int species, int level,
                                      bool approach, entt::entity system);
    void begin_journey(entt::entity to);
    std::string emergency_refusal(const combat::ship_model& ship);
    /// Why the game's rules will not let the ship set out for `to` (empty: they will).
    std::string rules_refuse_journey(entt::entity to);
    /// The game's warning for a journey to `to` that is let go (empty: none).
    std::string rules_journey_note(entt::entity to);
    /// `rush` (the drive's cockpit), saying `note` as it starts if there is one.
    static std::unique_ptr<ui::screen> with_drive_note(std::unique_ptr<ui::screen> rush,
                                                       const std::string& note);
    /// The fuel a leg of this length takes a ship: its own rules say, or else the travel rules do,
    /// by the working parts of its drive.
    int fuel_for_leg(const combat::ship_model& ship, int length) const;
    /// What the journey to `to` burns from where the ship is: the first game's chart shows the
    /// distance's cost as one leg; a game whose journeys must be paid shows and asks for every
    /// leg's.
    int fuel_for_journey(const combat::ship_model& ship, entt::entity to) const;
    /// The words before the numbers a plain chart tells of a journey (the fuel it needs, the fuel
    /// aboard, the distance), the game's own where it has them.
    screens::starmap_screen::journey_words chart_journey_words() const;
    /// What the game shows now for `name` of `lists` (a family of the content's stand-ins).
    std::string stood_in(const supply::stand_ins::by_name& lists, const std::string& name) const;
    /// The picture of the system called `system` in `folder` (`screens::find_system_picture`), or
    /// what stands in for it now; `name` is told the one looked for.
    std::shared_ptr<const content::image> system_picture(std::string_view folder,
                                                         std::string_view system,
                                                         std::string* name = nullptr) const;
    /// Makes the system the chart's cursor was left on the drive's destination.
    void aim_at_chosen_system();
    /// A drive a talk has tampered with, asked for: it does not go, `ship` takes its harm, and what is said
    /// is returned (empty: nothing is wrong with it).
    std::string spring_drive_trap(combat::ship_model& ship);
    std::unique_ptr<ui::screen> plain_spindrive(const combat::ship_model& ship, int missiles);
    /// (The ten hits are shown over `cockpit`, so no screen is returned.)
    std::unique_ptr<ui::screen> emergency_spindrive(bool in_battle, combat::ship_model& ship,
                                                    int missiles, core::rng& rng,
                                                    screens::combat_screen& cockpit);
    /// The first two parts of a species' gift (1: the home visit's refit, 2: the gifted ship with
    /// an empty hold); a game gives the third.
    void give_gift(int part);
    /// `count` components of those `species`'s wrecks leave, each chosen by chance, join the hold.
    void give_components(int species, int count);
    std::string probe_launched_text_, probe_no_reply_text_; ///< the probe key's lines
    std::string hail_no_reply_text_; ///< what the hail key says when a fleet met on a journey gives
                                     ///< no answer
    std::string probe_none_text_; ///< the warning's probe refused: there is none to spend
    std::string fleet_near_text_; ///< the chart's refusal of a journey while a fleet is meeting the ship
    std::string hold_on_text_, hold_off_text_;              ///< the attitude hold key's lines
    std::string assist_on_text_, assist_off_text_;          ///< the flight assist key's lines
    std::string leash_text_, recall_on_text_, recall_off_text_,
        recall_failed_text_;               ///< the craft leash's and recall's lines
    std::string gunner_text_;              ///< what the console says as the turret's mind fires
    std::string wingman_text_;             ///< what the console says as the fighter's mind fires
    std::string wingman_tug_text_;         ///< and as it takes the ship
    std::string docked_text_;              ///< what the console says on docking
    std::string undock_first_text_;        ///< and when a held ship is asked to leave another way
    supply::port_readout_words port_words_; ///< the docking readout's words
    std::string undock_hint_text_;          ///< and after the docking line, to name the undock key
    std::string board_hint_text_;           ///< and after that, to name the board key
    supply::hoist_words hoist_words_;       ///< the words of the cockpit's hoist
    /// The docking port that held the ship as its cockpit gave way to another screen (a talk, a
    /// page): the next cockpit at that system begins held there.
    struct held_at {
        entt::entity system = entt::null;
        std::string body, port;
    };
    std::optional<held_at> held_at_;
    /// The port, by its name, that `dock_ship` was asked for (or a saved game held) while the ship
    /// was adrift by its system, as a new game that opens on the chart has it. A journey to that
    /// system docks the ship there as it arrives. A journey to another leaves the port behind, and
    /// a cockpit that begins held has met it.
    struct berth_ahead {
        entt::entity system = entt::null;
        std::string port_name;
    };
    std::optional<berth_ahead> berth_ahead_;
    /// Has the next cockpit at the port's system begin held there.
    void hold_next_at(const held_at& port, std::string_view port_name);
    /// As a saved game made docked is loaded: the next cockpit at the ship's system begins held at
    /// the port named. A port the game no longer has is warned of, and the ship begins free.
    void hold_as_saved(const std::string& port_name);
    /// The port named `<system>.<port id>` at the system the ship is at, where it is one that holds
    /// a ship.
    std::optional<held_at> holding_port(std::string_view port_name);
    /// The words of a ship with a hull and of the page after it is destroyed (`fight_words`).
    struct hull_words {
        std::string hit, low, breached, title, load, menu, quit;
    } hull_text_;
    std::vector<std::string> window_view_text_; ///< what it says as the view goes to each window
    screens::view_label_words view_label_text_; ///< what the view's label says for each view
    std::vector<std::string> third_names_; ///< Hyperspeed's third cluster: husk, homeworld, two new colonies
    std::vector<std::uint8_t> species_symbols_; ///< the header byte of each species' systems
    /// The escape pod: a new ship at the home base, at the cost of time. Returns what to say, or
    /// empty if the ship is not stranded.
    screens::combat_screen::assets::navigation navigate_from_fight(const combat::ship_model& ship,
                                                                   bool fighting, bool no_save, bool held);
    /// Makes `chart` (a star chart; null where it is not) take its journeys as the chart of
    /// `navigate_from_fight` does, and returns what says the departure.
    std::shared_ptr<int> chart_from_fight(ui::screen& chart, const combat::ship_model& ship,
                                          bool fighting, bool no_save, bool held);
    /// The keys of the save and load dialog on the chart and the pages of a system, in a game that
    /// says where it may be saved (none in a game that does not: the original games' dialog is the
    /// cockpit's alone). A save made with them resumes where the screen says (see `save_from`).
    /// `extra`, if given, says what else the screen is made with when the game resumes there (the
    /// talk's state, the trade page's species), asked as the save key is pressed.
    screens::file_keys::opener page_file_keys(std::function<hooks::screen_args()> extra = {});
    /// The line a save key on one of those screens is answered with where the game does not let
    /// the screen be saved at: the game's own refusal, else the dialog's "not now" line.
    std::string page_refusal() const;
    /// The system the ship is at (see `save_from`).
    entt::entity ship_system();
    std::string travel_words(std::size_t index) const;
    /// `kind` is the system's record byte that chooses the scene's terrain (1 a colony, 2 a home
    /// world). `flow_after`: whether the end of the talk is told to the game's flow, which may name
    /// the screen that follows (a caller that goes on by itself says no).
    /// `between_ships`: the talk is a call from ship to ship (a hail met on a journey), not with a
    /// place; a conversation that has a ship terrain is then shown over it and offers no trade.
    /// `whose` is the species, or `named_talk`'s number.
    std::unique_ptr<ui::screen> make_conversation(int whose, int kind = 1, bool flow_after = true,
                                                  bool between_ships = false, bool in_call = false);
    /// Whether the game holds its talks over the live cockpit (the talk layout's `live_call`).
    bool holds_live_calls() const;
    /// A talk with `species` has begun: an offer of its call is answered.
    void call_answered(int species);
    /// The ship has arrived somewhere: a story call that waited for that rings again.
    void call_arrived();
    /// A tick of the call offered, in a cockpit at `system`: what rings there, if anything.
    std::optional<screens::combat_screen::assets::ringing> ring_call(entt::entity system,
                                                                     bool fight);
    /// The next line left for the console, taken (empty: none).
    std::string take_notice();
    /// The lines left in the practice fight there is, which no saved game keeps, and whether one is
    /// being made.
    std::deque<std::string> practice_notices_;
    bool practising_ = false;
    /// What follows as the ship comes to the system `to`.
    std::unique_ptr<ui::screen> reach_system(entt::entity to);
    /// Puts the ship at the system `to` with no journey (`starspeed.ship_move`): what the arrival
    /// there leads to.
    std::unique_ptr<ui::screen> put_ship_at(entt::entity to);
    /// Leaves the game for its main menu, and the question that is asked before it.
    ui::screen_action leave_for_title();
    std::unique_ptr<ui::screen> ask_for_title();
    /// A tick of the scripts' timers (`starspeed.timer`), which are the game's variables
    /// `mod_timer.<mod>.<name>`, each the ticks left: one that runs out goes, and is told of.
    void run_timers();
    /// Writes the automatic save where the screen `autosave_over` asked resumes (`save_site_`).
    void make_autosave();
    /// The file of the automatic save: `autosave`, or the first of `autosave-2`, `autosave-3`, ...
    /// that is not there or is an automatic save itself, so that none the player made is written
    /// over. Empty: every one is taken.
    std::filesystem::path autosave_file() const;
    /// Has the screen ask for the automatic save. False: it is no place or time for one. `why`:
    /// it could not be written.
    bool autosave_over(ui::screen& shown, std::string& why);
    bool autosaving_ = false; ///< a screen is being asked for the automatic save
    std::optional<core::result<void>> autosaved_; ///< what came of it (none: not made)
    /// The call the cockpit `cockpit` places to `system` (null: none can be placed).
    std::unique_ptr<screens::live_call> make_live_call(entt::entity system,
                                                       screens::combat_screen& cockpit,
                                                       const hooks::screen_args* saved = nullptr,
                                                  int offered_species = -1);
    /// The call a saved game held, for the cockpit about to be made.
    std::optional<hooks::screen_args> saved_call_;
    /// The contact with a system's people is noted on the system.
    void note_contact(entt::entity system);
    std::optional<screens::conversation_screen::translator>
    make_translator(int key, int kind, bool between_ships = false);
    void load_ship_assets();
    /// Gives the player a ship of the game's own shape when the game declares one.
    void fit_ship_to_game();
    void fill_world_inputs(const dialog::conversation& conversation,
                           std::map<std::string, std::int64_t>& vars);
    /// The price row `row` as it stands where the ship is: the people's, with what the system the
    /// ship is at changes in it (the `systems` of `prices.json`).
    trade::price_row prices_here(int row);
    /// `table` names the special table `special` is, for a saved game to open the page again at it.
    std::unique_ptr<ui::screen> make_trade(int species, std::span<const std::uint8_t> special = {},
                                           bool one_table = false, std::string table = {});
    /// What the buttons a pack adds to the trading page do (see `screens::trade_extra_button`): open a
    /// page of the game, with the species being traded with, or tell the scripts an action.
    screens::trade_extra_ways trade_button_ways(int species);
    std::unique_ptr<ui::screen> make_flight();
    /// What a system page's Fly line opens: in a pack's game the cockpit at the system (the page
    /// of flying is a stand-in that draws nothing a pack's ships can be seen in), in the original
    /// games the flight page.
    std::unique_ptr<ui::screen> make_flying_page(entt::entity system);

    const vfs::vfs* files_ = nullptr;
    std::filesystem::path save_dir_;
    std::string build_id_;
    content::font font_;
    content::font
        message_font_; ///< the first of the game's fonts: the small one the fight's lines use
    content::string_table strings_;
    entt::registry world_;
    save::component_serializers serializers_;
    std::shared_ptr<const content::image> backdrop_;
    /// "Airplane control" (the up and down steering turned round), switched in flight and kept from fight to fight.
    controls::flight_controls_factory flight_controls_;
    const controls::flight_layer_catalog* flight_layers_ = &controls::flight_layer_catalog::shipped();
    std::vector<save::mod_record> player_mods_;
    std::shared_ptr<hooks::mod_states> mod_states_;
    std::shared_ptr<const ui::action_registry> actions_ = std::make_shared<ui::action_registry>();
    /// What the saved game being played holds for mods that are not loaded, to be saved with it
    /// again.
    nlohmann::json absent_mod_states_ = nlohmann::json::object();
    /// Where the saved game being written resumes (see `save_from`).
    struct resume_point {
        std::string screen;
        hooks::screen_args args;
        /// A room saved in, entered again over the checkpoint as it was (rooms.md, saving): its
        /// name, arguments and state, as JSON (none: none).
        std::optional<nlohmann::json> room;
        /// The screen a room saved in is over (empty: the checkpoint the game names it inside).
        std::string room_over = {};
    };
    std::optional<resume_point> pending_resume_;
    /// The system the cockpit was last made in (null: none), which a save from it resumes at.
    entt::entity cockpit_system_ = entt::null;
    /// Where the save dialog being made saves from (empty: the cockpit); taken by the dialog.
    std::optional<resume_point> save_site_;
    /// Saves the game to `file` from where `site` says (none: the cockpit), as the save dialog
    /// does.
    core::result<void> save_at_site(const std::optional<resume_point>& site,
                                    const std::filesystem::path& file);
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
        /// The line as a control of the new pages (none: a button with its words), and what that
        /// control's new value does.
        std::function<bool(ui::control_page&, const settings::settings&, const std::string& id,
                           const render::renderer&, const content::font&)>
            control = {};
        std::function<void(settings::settings&, int value)> set = {};
    };
    /// A page of the Settings. `grows_in_a_window`: it has lines that only a run with a window has.
    std::unique_ptr<ui::screen> make_settings_page(const std::string& title,
                                                   std::vector<settings_line> lines,
                                                   bool grows_in_a_window = false);
    /// The page of the actions whose names start with `group`.
    std::unique_ptr<ui::screen> make_keys_page(const std::string& title, const std::string& group);
    std::shared_ptr<bool> airplane_control_ = std::make_shared<bool>(false);
    std::shared_ptr<bool> view_label_ = std::make_shared<bool>(true); ///< name the view (Settings)
    /// What the player has chosen of the cinematic views (Settings), read by the fights.
    std::shared_ptr<screens::cinematic_choice> cinematic_choice_ =
        std::make_shared<screens::cinematic_choice>();
    std::shared_ptr<bool> hit_effects_ =
        std::make_shared<bool>(true);                        ///< show what a blow does (Settings)
    std::shared_ptr<int> antialias_ = std::make_shared<int>(
        0); ///< the samples a pixel of the 3D scenes (Settings; 0: not smoothed)
    /// The lighting of the 3D scenes of a pack that asks for it (Settings).
    std::shared_ptr<settings::lights_choice> lights_ =
        std::make_shared<settings::lights_choice>(settings::lights_choice::automatic);
    std::shared_ptr<int> detail_ = std::make_shared<int>(3); ///< the graphics detail chosen in a cockpit
    std::shared_ptr<int> field_of_view_ =
        std::make_shared<int>(0); ///< the field of view chosen in the settings (0: the game's)
    std::string detail_text_;
    std::string frame_rate_text_;
    void load_trade_page();
    /// `full_colour`: its pictures are for a display that draws full colour (else they are in the
    /// nearest entries of the room's palette).
    void load_engine_room(bool full_colour = true);
    /// The engine room over `ship`; null when the program has no engine room. `on_leave` runs as it is left.
    std::unique_ptr<ui::screen> make_engine_room(combat::ship_model& ship,
                                                 std::function<void()> on_leave);
    /// The engine room's screen over `ship`, with nothing of a game told to it (no keepsakes, no
    /// saving); null when there is no room for the ship.
    std::unique_ptr<screens::engine_room_screen>
    engine_room_screen_over(combat::ship_model& ship, std::function<void()> on_leave);
    /// The engine room over `flown`, the ship a practice fight flies, with the spare parts of
    /// `stock` to hand: they are its spares while the room is open and `stock` again after. What is
    /// moved in it is moved in the practice ship too (the hits the fight has done are not), and
    /// nothing in it touches a game. Null when there is no room for the ship.
    std::unique_ptr<ui::screen> make_practice_fight_room(combat::ship_model& flown,
                                                         std::shared_ptr<std::vector<int>> stock);
    /// Gives a ship of the game's own shape the loose things a new game's hold starts with.
    void give_new_stores(combat::declared_ship& ship);
    /// The components in the hold and the engine room's spares of those items are one thing (in the original,
    /// the same words): whichever of the two has just changed is copied to the other.
    void hold_into_spares();
    /// Tells the game's rules that the ship is at the system it is at, if it is at one.
    void tell_at_system(bool departing);
    /// What pays for a probe with one of the item the fight's shape names, from the hold, false
    /// where there is none (empty: the game names no item).
    std::function<bool()> probe_payment();
    void spares_into_hold();
    /// The ship is the cockpit's while it flies and the game's while something outside the cockpit
    /// acts on it (a talk, a trade): it is handed over before, and given back after.
    void take_ship_from_cockpit(screens::combat_screen& cockpit);
    void give_ship_to_cockpit(screens::combat_screen& cockpit);
    /// The cockpit that waits under the page or the room on show with the game's ship in hand
    /// (null: none does; a practice fight's ship is not the game's).
    screens::combat_screen* cockpit_beneath() const;
    /// The same for whatever cockpit is beneath, if one is. The first is asked before a page reads
    /// or changes the ship or the hold, and takes the ship once while the cockpit waits; the second
    /// after each change.
    void take_ship_from_beneath();
    void give_ship_to_beneath();
    /// Before a save: a ship with a hull is kept as the cockpit has it now.
    void take_ship_of(const screens::combat_screen& cockpit);
    void load_talk_tables();
    void read_approach_lines();
    std::string refit_text_, doors_picture_name_; ///< the line said when the refit ends, and the picture of the bay's doors (Hyperspeed)
    bool scan_refused_ =
        false; ///< the scan just tried was refused, for the page that follows to say so
    bool leaving_bay_ = false; ///< the next cockpit is the one the ship leaves the bay into
    /// Where `fly_on` puts an arrival that is to be made as the drive ends (null: at once).
    std::function<std::unique_ptr<ui::screen>()>* arrival_waits_ = nullptr;
    /// The cockpit being made is a meeting's on a journey: it is at no system, as the drive's is.
    bool journey_cockpit_ = false;
    /// Such an arrival, for the cockpit of the drive being made.
    std::function<std::unique_ptr<ui::screen>()> drive_arrival_;

    std::vector<std::string> intro_pictures_; ///< the pictures the game opens with
    std::vector<cluster_choice> cluster_choices_{{"Hyades", 1}, {"Cerberus", 2}};
    /// The ship viewer's parade of the original's lists; false if its data is not there.
    bool ship_parade(screens::ship_view_screen::parade& p);
    std::unique_ptr<ui::screen> make_cluster_menu(std::string name,
        std::function<std::unique_ptr<ui::screen>(int cluster)> then);
    std::unique_ptr<ui::screen> make_cluster_aliens(int cluster, std::size_t page);
    /// A species' ships and colours, as a fight at `level` shows them (species 1: the player's own).
    std::optional<screens::ship_view_screen::fleet> load_fleet(int species, int level) const;
    /// The colours of the fleet whose files' name is `stem`.
    std::optional<content::palette> fleet_palette(std::string_view stem) const;

    std::shared_ptr<const content::image> load_cockpit();
    /// The cockpit's layout: the content's record, or the original games' cockpit.
    screens::cockpit_layout cockpit_layout_in_use() const;
    /// Whether the game names the views of its fights: its rule `view_label`, and a ship with windows
    /// or a turret to look out of. The Settings then have the choice.
    bool view_label_offered() const;
    /// Whether the game has cinematic views (cameras outside the ship): the keys page offers F2 and
    /// the Settings' Display page offers the two choices of them.
    bool cinematic_views_offered() const;
    /// The sheet of each dial of the cockpit's layout, in their order (a missing picture: null).
    std::vector<std::shared_ptr<const content::image>> dial_sheets_in_use() const;
    /// The sprites of a blow the pack's effects name (null: it names none, or they are not there:
    /// told of once on stderr).
    std::shared_ptr<const screens::blow_art> blow_art_for(const combat::fight_effects& effects);
    /// The system chosen on the chart as the next stop (or null: none, or the one the ship is at).
    entt::entity chosen_destination();
    /// The system the chart's cursor was left on (null: none).
    entt::entity system_kept_chosen();
    /// Gives the systems of a game just loaded the ids their cluster's file has since given them.
    void take_system_ids();
    /// The direction in the world a far-off body of the system called `name` (in lower case) is
    /// drawn in, one of the pack's by a sum of the name's letters; none when the pack gives none.
    std::optional<std::array<int, 3>> scenery_direction(std::string name) const;
    /// The bodies of the system called `name` (any case) as a flight there has them, each body
    /// named in `turned` (by its id, `sys.world`, `sys.second` or `sys.sun`) given that starting
    /// turn (65536 to the turn) in place of the data's; none where the pack shows no bodies there.
    screens::system_look system_look_of(std::string name,
                                        const std::map<std::string, int, std::less<>>& turned,
                                        const supply::body_places& over = {}) const;
    /// The places the pack's layout of the system named `name` gives its bodies (none: none).
    supply::body_places body_layout_of(const std::string& name) const;
    void load_chart_palette();
    std::shared_ptr<const content::image> load_bracket();
    /// Loads the picture a missile is flown from, once, into the fights' part.
    void load_missile_panel();
    /// The game's picture `name` as a page of `space` takes it, in full colour or not
    /// (`screens::lay_picture`); no entry of `changing` is taken for it. `over` names a picture in
    /// full colour that is seen over a palette picture (empty: none).
    screens::laid_picture laid_picture_of(const std::string& name, const core::layout_space& space,
                                          const std::bitset<256>& changing = {},
                                          const std::string& over = {}) const;
    /// The frame `name` of a craft's view, over which the view is seen where it is clear: on a
    /// display of 256 colours one in full colour is made once, in the nearest entries of those that
    /// do not change.
    std::shared_ptr<const content::image>
    craft_frame_of(const std::string& name, const screens::cockpit_layout& layout) const;
    /// The pictures of the glows of `layout`, in their order.
    std::vector<std::shared_ptr<const content::image>>
    glow_pictures_of(const screens::cockpit_layout& layout) const;
    /// A dial's sheet, read once: the picture's name and what it holds (null if there is none).
    struct dial_sheet {
        std::string name;
        std::shared_ptr<const content::image> picture;
    };
    mutable std::vector<dial_sheet> dial_sheet_cache_;
    std::shared_ptr<const content::image>
        backdrop_picture_; ///< the title picture, without its alien
    std::shared_ptr<const formats::pan_file> backdrop_pan_;
    std::string backdrop_animation_; ///< the animation file drawn over the title backdrop ///< see
                                     ///< `combat_screen::assets::messages`
    /// What the chart's information key needs, read from the program's data and the pictures.
    screens::starmap_screen::assets::information load_chart_information();
    core::shared_rng rng_; ///< the game's one stream of random numbers: every screen is given it
    std::shared_ptr<ext::registry> own_services_ = default_rules();
    ext::registry* services_ = own_services_.get(); ///< where the rules are asked for
    ext::event_bus* events_ = nullptr;              ///< where what happens is told of
    std::function<void(const std::string&)> scene3d_log_; ///< (see `set_scene3d_log`)
    std::optional<std::vector<int>> scene3d_answers_; ///< (see `set_scene3d_answers`)
    std::function<void(const scene3d::screen&)> scene3d_done_; ///< (see `set_scene3d_done`)
    std::optional<std::vector<int>> room_answers_;             ///< (see `set_room_answers`)
    std::function<void(const room::screen&)> room_done_;       ///< (see `set_room_done`)
    /// The most rooms open one over another (technical: each is held whole under the next).
    static constexpr int most_rooms_open = 8;
    /// Why no room may be entered over those open now (empty: one may).
    std::string room_over_refusal() const;
    /// How many rooms' screens live now: only one that is alone is saved in.
    std::shared_ptr<int> rooms_open_ = std::make_shared<int>(0);
    /// The room shown now, which a talk's `room_state:` acts on: its playing and its name (none:
    /// none is shown). Set as it is entered; as its screen goes, the room under it is shown again.
    struct room_shown {
        room::director* room = nullptr;
        std::string name;
        bool unsaved = false; ///< entered where it is never saved in (see `room_entering`)
        room::room_script* script = nullptr; ///< what runs its script
        std::vector<room_shown> under; ///< the rooms under it, the nearest last
        /// Shows the room `next`, over the one shown now.
        void enter(room_shown next);
        /// The room `gone` goes: the one shown now, or one under it.
        void leave(const room::director* gone);
    };
    /// A talk between ships runs its actions (a room entered from it is never saved in).
    bool talk_between_ships_ = false;
    std::shared_ptr<room_shown> room_shown_ = std::make_shared<room_shown>();
    /// How many tunes the rooms have asked for all told (a room counts those of one over it).
    std::shared_ptr<std::uint64_t> room_tunes_ = std::make_shared<std::uint64_t>(0);
    /// The deals the trade pages have made all told (a room counts those of a page over it).
    std::uint64_t deals_made_ = 0;
    std::optional<int> scene3d_stand_in_;                      ///< (see `set_scene3d_stand_in`)
    hooks::game_data own_data_;
    const hooks::game_data* data_ = &own_data_;
    std::unique_ptr<const supply::content_source> content_;
    std::optional<screens::pilot_choice> new_pilot_; ///< the pilot of the new game being begun
    std::optional<screens::default_page_frame> default_pages_; ///< see `start::default_pages`
    bool pack_ = false;                                        ///< see `start::pack`
    /// The measures of the default pages (none: this game has none), for the body font.
    std::optional<screens::default_metrics> default_page_metrics() const;
    /// Forgets what a game played before has left outside the world, before another is started or loaded.
    void forget_game();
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
    std::uint64_t ticks_ = 0;
    /// The parts of the campaign (see `subsystem.h`), registered in `campaign()`. Last, so that what they
    /// keep is gone before what they were built on.
    subsystem_registry subsystems_;
};

} // namespace starspeed::games::common
