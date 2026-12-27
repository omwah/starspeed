// The host: one stream of random numbers for it and the game it keeps.
#include "dos16/audio/opl_synth.h"
#include "dos16/import/detect.h"
#include "ext/mod_manifest.h"
#include "game_data.h"
#include "games/builtin_modules.h"
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/hooks/front_end.h"
#include "games/common/hooks/game_pages.h"
#include "games/common/hooks/menu_lines.h"
#include "games/common/hooks/port_pages.h"
#include "games/common/hooks/screen_catalog.h"
#include "games/common/hooks/sound_setup.h"
#include "games/common/hooks/species_rules.h"
#include "games/common/hooks/talk_actions.h"
#include "games/common/hooks/world_events.h"
#include "games/common/host/game_host.h"
#include "games/common/screens/mod_page.h"
#include "games/common/session.h"
#include "games/common/trade/trade_components.h"
#include "games/common/ui/ui.h"
#include "games/originals/combat/original_species.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

using namespace starspeed;

namespace {

void holds_the_game(const char* marker, bool hyperspeed) {
    const auto dir = starspeed::test::find_game_dir(marker);
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with " << marker;
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir);
    ASSERT_TRUE(source);
    files.mount("game", std::move(*source));
    auto host = games::host::game_host::open(files);
    ASSERT_TRUE(host) << host.error().message;
    EXPECT_EQ(&(*host)->files(), &files);
    const auto found = import::detect_game(files);
    ASSERT_TRUE(found);
    EXPECT_EQ(found->build->game == import::game_id::hyperspeed, hyperspeed);
    EXPECT_EQ((*host)->game_module(), found->build->module_id);
    EXPECT_EQ((*host)->campaign(), nullptr);

    // The common module, then the game's own; loading them draws nothing from the stream.
    (*host)->random().seed(99);
    ext::player_mods mine;
    mine.mods.push_back({});
    mine.mods.back().manifest.id = "mine";
    mine.mods.back().manifest.ver = {1, 2, 0};
    const auto modules = (*host)->load_modules(games::builtin_modules(), mine);
    ASSERT_TRUE(modules) << modules.error().message;
    const std::string game_module = hyperspeed ? "starspeed.hyperspeed" : "starspeed.lightspeed";
    EXPECT_EQ((*host)->loaded(), (std::vector<std::string>{"starspeed.common", game_module, "mine"}));
    // (What a saved game lists is the player's mods alone.)
    EXPECT_EQ((*host)->player_loaded(), std::vector<std::string>{"mine"});
    ASSERT_EQ((*host)->player_mod_records().size(), 1u);
    EXPECT_EQ((*host)->player_mod_records()[0].id, "mine");
    EXPECT_EQ((*host)->player_mod_records()[0].version, "1.2.0");
    EXPECT_EQ((*host)->random().state(), 99u);
    EXPECT_EQ((*host)->services().chain<games::hooks::travel_rules>(), std::vector<std::string>{"starspeed.common"});
    EXPECT_EQ((*host)->services().chain<games::hooks::trade_rules>(), std::vector<std::string>{"starspeed.common"});
    EXPECT_EQ((*host)->services().chain<games::hooks::combat_rules>(), std::vector<std::string>{"starspeed.common"});
    EXPECT_EQ((*host)->services().chain<games::hooks::fight_rules>(), std::vector<std::string>{"starspeed.common"});
    EXPECT_EQ((*host)->species_maker_catalog().names(),
              games::combat::original_species_makers().names());
    EXPECT_EQ((*host)->services().chain<games::hooks::mining_rules>(),
              std::vector<std::string>{"starspeed.common"});
    // (The second game's species are driven by events and its talks open with more: its module
    // wraps the common rules.)
    for (const auto& chain : {(*host)->services().chain<games::hooks::talk_actions>(),
                              (*host)->services().chain<games::hooks::ending_rules>(),
                              (*host)->services().chain<games::hooks::game_pages>(),
                              (*host)->services().chain<games::hooks::world_events>(),
                              (*host)->services().chain<games::hooks::species_rules>()})
        EXPECT_EQ(chain, hyperspeed ? (std::vector<std::string>{"starspeed.common",
                                                                "starspeed.hyperspeed"})
                                    : std::vector<std::string>{"starspeed.common"});
    EXPECT_EQ((*host)->species_handler_catalog().aftermath_names().size(), hyperspeed ? 26u : 0u);
    EXPECT_EQ((*host)->data().last_species(), hyperspeed ? 30 : 18);
    EXPECT_EQ((*host)->data().clusters.size(), hyperspeed ? 4u : 2u);
    // A decorator over the common rules: what it does not override is the original's answer.
    class counting_drive final : public games::hooks::travel_rules_forward {
    public:
        counting_drive(std::unique_ptr<games::hooks::travel_rules> next, int& asked)
            : travel_rules_forward(std::move(next)), asked_(asked) {}
        std::vector<int> legs(int distance) const override {
            ++asked_;
            return travel_rules_forward::legs(distance);
        }

    private:
        int& asked_;
    };
    int asked = 0;
    (*host)->services().decorate<games::hooks::travel_rules>(
        "test", [&](std::unique_ptr<games::hooks::travel_rules> next) -> std::unique_ptr<games::hooks::travel_rules> {
            return std::make_unique<counting_drive>(std::move(next), asked);
        });
    EXPECT_EQ((*host)->services().chain<games::hooks::travel_rules>(),
              (std::vector<std::string>{"starspeed.common", "test"}));
    const games::hooks::travel_rules& rules = *ext::service_ref<games::hooks::travel_rules>((*host)->services());
    EXPECT_EQ(rules.legs(120), games::common::journey_legs(120));
    EXPECT_EQ(rules.fuel_for(50, 6), games::common::spindrive_fuel(50, 6));
    EXPECT_EQ(asked, 1);
    // The second game goes back to the first menu of its own screens.
    EXPECT_EQ((*host)->services().chain<games::hooks::port_pages>(),
              hyperspeed ? (std::vector<std::string>{"starspeed.common", "starspeed.hyperspeed"})
                         : std::vector<std::string>{"starspeed.common"});
    // The game's own sound: its drivers from its files, and the second game's tune under its
    // opening.
    EXPECT_EQ((*host)->services().chain<games::hooks::sound_setup>(),
              (std::vector<std::string>{"starspeed.common", game_module}));
    games::hooks::sound_setup& sound =
        *ext::service_ref<games::hooks::sound_setup>((*host)->services());
    EXPECT_EQ(sound.startup_cue(**host),
              hyperspeed ? std::optional<std::string_view>("music.title") : std::nullopt);
    audio::opl_synth opl;
    std::string unheard;
    EXPECT_TRUE(sound.adlib(**host, opl, std::chrono::microseconds(14286), unheard)) << unheard;
    EXPECT_EQ(sound.has_mt32_driver(**host), files.exists("rsound.lt"));
    const auto layers = (*host)->flight_layers().layers();
    ASSERT_EQ(layers.size(), 2u);
    EXPECT_EQ(layers[0].name, "original");
    EXPECT_EQ(layers[1].name, "quick");

    const auto saves = starspeed::test_files::temp_root() / "starspeed_host_test";
    auto loaded = games::common::campaign::load(files, saves, (*host)->random());
    ASSERT_TRUE(loaded) << loaded.error().message;
    games::common::campaign* const campaign = loaded->get();
    EXPECT_EQ((*host)->keep(std::move(*loaded)), campaign);
    EXPECT_EQ((*host)->campaign(), campaign);
    EXPECT_TRUE(campaign->chance().same_stream((*host)->random()));
    // (Asked before the game's front end has read anything.)
    campaign->use_services((*host)->services());
    {
        games::common::campaign_view_adapter seen(*campaign);
        const auto title =
            ext::service_ref<games::hooks::port_pages>((*host)->services())->title(seen);
        ASSERT_TRUE(title);
        // (Each game's is its main menu: the second's is not the program's own.)
        EXPECT_EQ(title->name(), "main_menu");
    }

    // The game's own start: its title, the menu and the opening, or what the command line asks for
    // on top.
    EXPECT_EQ((*host)->services().chain<games::hooks::front_end>(),
              (std::vector<std::string>{"starspeed.common", game_module}));
    games::hooks::front_end& front =
        *ext::service_ref<games::hooks::front_end>((*host)->services());
    std::string why;
    EXPECT_TRUE(front.ready(**host, why)) << why;
    EXPECT_FALSE(front.font(**host).glyphs.empty());
    const auto started = [&](games::hooks::launch_request request) {
        std::vector<std::string> names;
        if (auto screens = front.start(**host, request))
            for (const auto& screen : *screens)
                names.emplace_back(screen->name());
        return names;
    };
    games::hooks::launch_request request;
    const auto played = started(request);
    request.intro = false;
    const auto without = started(request);
    EXPECT_EQ(without.size(), hyperspeed ? 2u : 1u);
    EXPECT_GT(played.size(), without.size());
    // Alt-Q puts the front end's question up, once, and only in a session that has been given it.
    for (const bool wired : {false, true}) {
        games::session session(front.font(**host), games::ui::default_bindings());
        if (wired)
            session.set_quit_prompt([&](bool holds) { return front.quit_prompt(**host, holds); });
        auto screens = front.start(**host, request);
        ASSERT_TRUE(screens);
        for (auto& screen : *screens)
            session.screens().push(std::move(screen));
        const auto before = session.screens().size();
        for (int i = 0; i < 2; ++i) {
            session.feed({input::input_event::kind::button, "key:left_alt", true, 0, 0});
            session.tap("key:q");
            session.feed({input::input_event::kind::button, "key:left_alt", false, 0, 0});
            session.tick();
        }
        EXPECT_EQ(session.screens().size(), before + (wired ? 1 : 0));
        EXPECT_EQ(session.screens().top()->name() == "quit_prompt", wired);
    }
    request.species = 2;
    const auto fight = started(request);
    ASSERT_FALSE(fight.empty());
    EXPECT_EQ(fight.back(), "cockpit");
    request.species = 99;
    const auto refused = front.start(**host, request);
    ASSERT_FALSE(refused);
    EXPECT_EQ(refused.error().message, "no practice fight against species 99 here");
    // Asked for together, each goes over the one before, and any of them that cannot be had refuses
    // the start.
    request.species = 2;
    request.ending = true;
    const auto both = started(request);
    ASSERT_EQ(both.size(), without.size() > 1 && !hyperspeed ? without.size() + 2 : 3u);
    EXPECT_EQ(both[both.size() - 2], "ending");
    EXPECT_EQ(both.back(), "cockpit");
    request.species = 99;
    EXPECT_FALSE(front.start(**host, request));
    request = {};
    request.import_file = saves / "no-such.SAV";
    EXPECT_FALSE(front.start(**host, request));

    // What happens is told of on the host's events.
    std::vector<std::string> told;
    campaign->use_events((*host)->events());
    (void)(*host)->events().subscribe<games::hooks::game_started>(
        [&](games::hooks::game_started& e) { told.push_back("started " + std::to_string(e.cluster)); });
    (void)(*host)->events().subscribe<games::hooks::before_save>(
        [&](games::hooks::before_save&) { told.push_back("saving"); });
    (void)(*host)->events().subscribe<games::hooks::game_loaded>(
        [&](games::hooks::game_loaded&) { told.push_back("loaded"); });

    // A saved game lists the player's mods and nothing built in; loading it without one of them says so, and loads.
    ASSERT_NE(campaign->start_new_game(1), nullptr);
    EXPECT_EQ(told, std::vector<std::string>{"started 1"});
    told.clear();
    const auto file = saves / "mods.json";
    const auto listed = [&]() {
        EXPECT_TRUE(campaign->save_to(file));
        std::ifstream in(file);
        return save::json::parse(in)["mods"];
    };
    EXPECT_EQ(listed(), save::json::array());
    EXPECT_EQ(told, std::vector<std::string>{"saving"});
    campaign->set_player_mods({{"shorter-laser", "1.2.0"}});
    EXPECT_EQ(listed(), save::json::parse(R"([{"id": "shorter-laser", "version": "1.2.0"}])"));
    testing::internal::CaptureStderr();
    EXPECT_TRUE(campaign->load_from(file));
    EXPECT_EQ(testing::internal::GetCapturedStderr().find("shorter-laser"), std::string::npos);
    campaign->set_player_mods({});
    told.clear();
    testing::internal::CaptureStderr();
    EXPECT_TRUE(campaign->load_from(file));
    EXPECT_EQ(told, std::vector<std::string>{"loaded"});
    EXPECT_NE(testing::internal::GetCapturedStderr().find("shorter-laser"), std::string::npos);
    (*host)->random().seed(1234);
    EXPECT_EQ(campaign->chance().state(), 1234u);
}

/// Loads the host with these two modules for the common one and the game's, and returns what it
/// says against them. Pages that note what they are asked for, over the program's own.
class counted_pages final : public games::hooks::port_pages_forward {
public:
    counted_pages(std::unique_ptr<port_pages> next, std::vector<std::string>& asked)
        : port_pages_forward(std::move(next)), asked_(asked) {}
    std::unique_ptr<games::ui::screen> pause_menu(games::hooks::campaign_view& view,
                                                  pause_answer answer, bool practice,
                                                  bool no_save) override {
        asked_.push_back(practice ? "practice pause" : "pause");
        return base().pause_menu(view, std::move(answer), practice, no_save);
    }

private:
    std::vector<std::string>& asked_;
};

/// Pages whose title gives nothing.
class no_title final : public games::hooks::port_pages_forward {
public:
    using port_pages_forward::port_pages_forward;
    std::unique_ptr<games::ui::screen> title(games::hooks::campaign_view&) override {
        return nullptr;
    }
};

/// A line of a mod's below the pause menu's own.
class noted_line final : public games::hooks::menu_lines_forward {
public:
    noted_line(std::unique_ptr<menu_lines> next, int& chosen)
        : menu_lines_forward(std::move(next)), chosen_(chosen) {}
    std::vector<games::hooks::menu_line> below(games::hooks::campaign_view& view,
                                               std::string_view menu) override {
        auto lines = base().below(view, menu);
        if (menu == "pause_menu")
            lines.push_back({{"Noted", true}, [chosen = &chosen_] {
                                 ++*chosen;
                                 return games::ui::screen_action::none();
                             }});
        return lines;
    }

private:
    int& chosen_;
};

// What a cockpit puts up on Escape is the pause the services give.
void pauses_through_the_services(const char* program, bool /*hyperspeed*/) {
    const auto dir = starspeed::test::find_game_dir(program);
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with " << program;
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto host = games::host::game_host::open(files);
    ASSERT_TRUE(host) << host.error().message;
    const auto modules = (*host)->load_modules(games::builtin_modules(), ext::player_mods{});
    ASSERT_TRUE(modules) << modules.error().message;
    std::vector<std::string> asked;
    (*host)->services().decorate<games::hooks::port_pages>(
        "test.pages",
        [&](std::unique_ptr<games::hooks::port_pages> next)
            -> std::unique_ptr<games::hooks::port_pages> {
            return std::make_unique<counted_pages>(std::move(next), asked);
        });
    int chosen = 0;
    (*host)->services().decorate<games::hooks::menu_lines>(
        "test.lines",
        [&](std::unique_ptr<games::hooks::menu_lines> next)
            -> std::unique_ptr<games::hooks::menu_lines> {
            return std::make_unique<noted_line>(std::move(next), chosen);
        });
    const auto saves = starspeed::test_files::temp_root() / "starspeed_pages_test";
    auto loaded = games::common::campaign::load(files, saves, (*host)->random());
    ASSERT_TRUE(loaded) << loaded.error().message;
    games::common::campaign* const game = (*host)->keep(std::move(*loaded));
    game->use_services((*host)->services());
    games::session session(game->font(), games::ui::default_bindings(), game->cockpit_font());
    session.screens().push(game->make_practice(2));
    for (int i = 0; i < 10; ++i)
        ASSERT_TRUE(session.tick());
    session.tap("key:escape");
    session.tick();
    EXPECT_EQ(asked, std::vector<std::string>{"practice pause"});
    ASSERT_TRUE(session.screens().top());
    ASSERT_EQ(session.screens().top()->name(), "pause_menu");
    // The line added is the last (the choice stops there).
    for (int i = 0; i < 8; ++i) {
        session.tick();
        session.tap("key:down");
    }
    session.tick();
    session.tap("key:return");
    for (int i = 0; i < 4; ++i)
        session.tick();
    EXPECT_EQ(chosen, 1);
    EXPECT_EQ(session.screens().top()->name(), "pause_menu");
}

TEST(game_host, a_cockpit_of_the_first_game_pauses_through_the_services) {
    pauses_through_the_services("lightspd.exe", false);
}
TEST(game_host, a_cockpit_of_the_second_game_pauses_through_the_services) {
    pauses_through_the_services("HYPER.EXE", true);
}

// Every name the game's catalogue lists makes a screen that reports that name, in an expedition
// just begun.
void makes_every_screen_by_name(const char* program, bool hyperspeed) {
    const auto dir = starspeed::test::find_game_dir(program);
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with " << program;
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto host = games::host::game_host::open(files);
    ASSERT_TRUE(host) << host.error().message;
    ASSERT_TRUE((*host)->load_modules(games::builtin_modules(), ext::player_mods{}));
    const auto saves = starspeed::test_files::temp_root() / "starspeed_catalog_test";
    auto loaded = games::common::campaign::load(files, saves, (*host)->random());
    ASSERT_TRUE(loaded) << loaded.error().message;
    games::common::campaign* const game = (*host)->keep(std::move(*loaded));
    game->use_services((*host)->services());
    ASSERT_TRUE(game->start_new_game(1));
    entt::entity home = entt::null;
    for (const auto e : game->world().view<games::star_system_info>())
        if (game->world().get<games::star_system_info>(e).species == games::hooks::player_species)
            home = e;
    ASSERT_NE(home, static_cast<entt::entity>(entt::null));

    games::hooks::screen_catalog& catalog =
        *ext::service_ref<games::hooks::screen_catalog>((*host)->services());
    const auto names = catalog.names();
    ASSERT_FALSE(names.empty());
    for (const auto& name : names) {
        games::hooks::screen_args args;
        args.system = home;
        std::unique_ptr<games::ui::screen> screen;
        if (name == "talk" || name == "trade") // (with whichever species of the cluster has one)
            for (int species = 2; species <= 30 && !screen; ++species) {
                args.numbers["species"] = species;
                screen = catalog.make(**host, name, args);
            }
        else
            screen = catalog.make(**host, name, args);
        ASSERT_TRUE(screen) << name;
        EXPECT_EQ(screen->name(), name);
    }
    EXPECT_FALSE(catalog.make(**host, "no_such_screen", {}));
    EXPECT_FALSE(catalog.make(**host, "system_page", {})) << "it needs a system";
    EXPECT_FALSE(catalog.make(**host, "system_view", {})) << "it needs a system";
    games::hooks::screen_args args;
    args.texts["table"] = "no_such_table";
    args.numbers["species"] = 2;
    EXPECT_FALSE(catalog.make(**host, "trade", args));

    // A system that is no longer in the world is none.
    const auto gone = game->world().create();
    game->world().destroy(gone);
    args = {};
    args.system = gone;
    for (const char* name : {"system_page", "system_view", "cockpit", "docking"})
        EXPECT_FALSE(catalog.make(**host, name, args)) << name;

    // The engine room by name opens on what the hold has.
    entt::entity player = entt::null;
    for (const auto e : game->world().view<games::player_tag>())
        player = e;
    ASSERT_NE(player, static_cast<entt::entity>(entt::null));
    auto& parts = game->world().get_or_emplace<games::trade::ship_cargo>(player).goods.components;
    for (auto& held : parts)
        held = 3;
    {
        const auto room = catalog.make(**host, "engine_room", {});
        ASSERT_TRUE(room);
        std::size_t fitted = 0;
        for (const auto spare : game->player_ship().spares)
            fitted += spare == 3 ? 1 : 0;
        EXPECT_GE(fitted, parts.size());
    }

    // Left for the main menu, a journey comes to a title even if a mod's pages give none.
    (*host)->services().decorate<games::hooks::port_pages>(
        "test.title",
        [](std::unique_ptr<games::hooks::port_pages> next)
            -> std::unique_ptr<games::hooks::port_pages> {
            return std::make_unique<no_title>(std::move(next));
        });
    games::session session(game->font(), games::ui::default_bindings(), game->cockpit_font());
    session.screens().push(game->make_combat(games::no_species, 2, false, home));
    for (int i = 0; i < 10; ++i)
        ASSERT_TRUE(session.tick());
    session.tap("key:escape");
    session.tick();
    ASSERT_EQ(session.screens().top()->name(), "pause_menu");
    for (int i = 0; i < 3; ++i) { // (resume, save, load, then the main menu)
        session.tap("key:down");
        session.tick();
    }
    session.tap("key:return");
    session.tick();
    session.tap("key:y");
    for (int i = 0; i < 4; ++i)
        ASSERT_TRUE(session.tick());
    ASSERT_TRUE(session.screens().top());
    // (The program's own: the first game's is its main menu.)
    EXPECT_EQ(session.screens().top()->name(), hyperspeed ? "development_title" : "main_menu");
}

/// A probe talking to a species from its system is no fight: only shooting is.
void a_probe_tells_of_no_fight(const char* program) {
    const auto dir = starspeed::test::find_game_dir(program);
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with " << program;
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto host = games::host::game_host::open(files);
    ASSERT_TRUE(host) << host.error().message;
    const auto modules = (*host)->load_modules(games::builtin_modules(), ext::player_mods{});
    ASSERT_TRUE(modules) << modules.error().message;
    const auto saves = starspeed::test_files::temp_root() / "starspeed_probe_test";
    auto loaded = games::common::campaign::load(files, saves, (*host)->random());
    ASSERT_TRUE(loaded) << loaded.error().message;
    games::common::campaign* const game = (*host)->keep(std::move(*loaded));
    game->use_services((*host)->services());
    game->use_events((*host)->events());
    std::vector<std::string> told;
    (void)(*host)->events().subscribe<games::hooks::fight_started>(
        [&](games::hooks::fight_started&) { told.push_back("started"); });
    (void)(*host)->events().subscribe<games::hooks::fight_ended>(
        [&](games::hooks::fight_ended&) { told.push_back("ended"); });
    ASSERT_NE(game->start_new_game(1), nullptr);

    // A system whose species answers a probe.
    int talked = 0;
    for (const auto system : game->world().view<games::star_system_info>()) {
        const int species = game->world().get<games::star_system_info>(system).species;
        auto cockpit = game->make_combat(species, 2, true, system);
        if (species < 2 || !cockpit)
            continue;
        told.clear();
        games::session session(game->font(), games::ui::default_bindings(), game->cockpit_font());
        session.screens().push(std::move(cockpit));
        ASSERT_TRUE(session.tick());
        session.tap("key:p");
        bool talking = false;
        for (int i = 0; i < 300 && !talking; ++i) {
            ASSERT_TRUE(session.tick());
            talking = session.screens().top()->name() == "talk";
        }
        if (!talking)
            continue;
        EXPECT_EQ(told, std::vector<std::string>{}) << "species " << species;
        if (++talked == 3)
            break;
    }
    EXPECT_GT(talked, 0) << "no species answered a probe";

    // Where the enemy is already firing, the fight is told of at once.
    told.clear();
    games::session session(game->font(), games::ui::default_bindings(), game->cockpit_font());
    session.screens().push(game->make_combat(2, 2));
    ASSERT_TRUE(session.tick());
    EXPECT_EQ(told, std::vector<std::string>{"started"});
}

// An original game's cockpits are those of its own world: where its data asked for the wide world
// (only a pack flies that), neither a fight nor the empty cockpit opens.
void an_original_game_opens_no_cockpit_of_the_wide_world(const char* program) {
    const auto dir = starspeed::test::find_game_dir(program);
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with " << program;
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto host = games::host::game_host::open(files);
    ASSERT_TRUE(host) << host.error().message;
    const auto modules = (*host)->load_modules(games::builtin_modules(), ext::player_mods{});
    ASSERT_TRUE(modules) << modules.error().message;
    const auto saves = starspeed::test_files::temp_root() / "starspeed_wide_empty_test";
    auto loaded = games::common::campaign::load(files, saves, (*host)->random());
    ASSERT_TRUE(loaded) << loaded.error().message;
    games::common::campaign* const game = (*host)->keep(std::move(*loaded));
    game->use_services((*host)->services());
    game->use_events((*host)->events());
    auto data = (*host)->data();
    game->use_game_data(data);
    ASSERT_NE(game->start_new_game(1), nullptr);
    const auto system = *game->world().view<games::star_system_info>().begin();
    EXPECT_NE(game->make_combat(games::no_species, 2, false, system, true), nullptr)
        << "the original's world: the empty cockpit opens";
    EXPECT_NE(game->make_combat(2, 2), nullptr);

    data.fight_world.world = games::combat::fight_world::kind::wide;
    game->use_game_data(data);
    EXPECT_EQ(game->make_combat(2, 2), nullptr) << "no fight of the wide world";
    EXPECT_EQ(game->make_combat(games::no_species, 2, false, system, true), nullptr)
        << "nor the empty cockpit: an original game's cockpits fly its own world only";
}
TEST(game_host, the_first_game_opens_no_cockpit_of_the_wide_world) {
    an_original_game_opens_no_cockpit_of_the_wide_world("lightspd.exe");
}
TEST(game_host, the_second_game_opens_no_cockpit_of_the_wide_world) {
    an_original_game_opens_no_cockpit_of_the_wide_world("HYPER.EXE");
}

TEST(game_host, a_probe_to_a_species_of_the_first_game_is_no_fight) {
    a_probe_tells_of_no_fight("lightspd.exe");
}
TEST(game_host, a_probe_to_a_species_of_the_second_game_is_no_fight) {
    a_probe_tells_of_no_fight("HYPER.EXE");
}

TEST(game_host, makes_every_screen_of_the_first_game_by_name) {
    makes_every_screen_by_name("lightspd.exe", false);
}
TEST(game_host, makes_every_screen_of_the_second_game_by_name) {
    makes_every_screen_by_name("HYPER.EXE", true);
}

// A copy of the second game without what its fights are made from still starts, at its own screens.
TEST(game_host, the_second_games_menu_comes_up_without_a_campaign) {
    const auto dir = starspeed::test::find_game_dir("HYPER.EXE");
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with HYPER.EXE";
    const auto copy = starspeed::test_files::temp_root() / "starspeed_no_campaign_test";
    std::filesystem::remove_all(copy);
    std::filesystem::create_directories(copy);
    for (const auto& entry : std::filesystem::directory_iterator(dir)) {
        if (entry.is_regular_file())
            std::filesystem::copy_file(entry.path(), copy / entry.path().filename());
    }
    std::ofstream(copy / "ship_stats.json") << "not ship stats"; // (the campaign refuses it)
    vfs::vfs files;
    auto source = vfs::directory_source::open(copy);
    ASSERT_TRUE(source);
    files.mount("game", std::move(*source));
    auto host = games::host::game_host::open(files);
    ASSERT_TRUE(host) << host.error().message;
    const auto modules = (*host)->load_modules(games::builtin_modules(), {});
    ASSERT_TRUE(modules) << modules.error().message;
    ASSERT_FALSE(games::common::campaign::load(files, copy / "saves", (*host)->random()));

    games::hooks::front_end& front =
        *ext::service_ref<games::hooks::front_end>((*host)->services());
    std::string why;
    ASSERT_TRUE(front.ready(**host, why)) << why;
    EXPECT_FALSE(front.cockpit_font(**host).glyphs.empty());
    const auto started = front.start(**host, {});
    ASSERT_TRUE(started) << started.error().message;
    ASSERT_GE(started->size(), 2u);
    EXPECT_EQ((*started)[1]->name(), "main_menu");

    games::hooks::screen_catalog& catalog =
        *ext::service_ref<games::hooks::screen_catalog>((*host)->services());
    EXPECT_TRUE(catalog.make(**host, "main_menu", {}));
    EXPECT_TRUE(catalog.make(**host, "intro", {}));
    (void)catalog.make(**host, "credits",
                       {}); // (shown or not, as the copy allows: neither needs the campaign)
    EXPECT_FALSE(catalog.make(**host, "alien_menu", {}));
    EXPECT_FALSE(catalog.make(**host, "cluster_menu", {}));
    EXPECT_FALSE(catalog.make(**host, "ship_view", {}));
    std::filesystem::remove_all(copy); // (no copy of the game is left behind)
}

std::string refusal_of(void (*common)(games::hooks::mod_host&), void (*game)(games::hooks::mod_host&)) {
    const auto dir = starspeed::test::find_game_dir("lightspd.exe");
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir);
    if (!source)
        return "no game";
    files.mount("game", std::move(*source));
    auto host = games::host::game_host::open(files);
    if (!host)
        return "no host";
    const games::builtin_module table[] = {{games::common_module_id, common}, {"starspeed.lightspeed", game}};
    const auto loaded = (*host)->load_modules(table, {});
    return loaded ? std::string() : loaded.error().message;
}

} // namespace

TEST(game_host, gives_the_first_game_its_stream) { holds_the_game("lightspd.exe", false); }
TEST(game_host, gives_the_second_game_its_stream) { holds_the_game("HYPER.EXE", true); }

TEST(game_host, refuses_files_that_hold_no_game) {
    const vfs::vfs nothing;
    EXPECT_FALSE(games::host::game_host::open(nothing));
}

TEST(game_host, says_which_module_registers_wrongly) {
    if (starspeed::test::find_game_dir("lightspd.exe").empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with lightspd.exe";
    const auto wrong = refusal_of([](games::hooks::mod_host&) {}, [](games::hooks::mod_host& host) {
        host.context().decorate<games::hooks::travel_rules>(
            [](std::unique_ptr<games::hooks::travel_rules> next) { return next; });
    });
    EXPECT_NE(wrong.find("starspeed.lightspeed"), std::string::npos) << wrong;
}

TEST(game_host, refuses_a_data_file_it_cannot_read) {
    if (starspeed::test::find_game_dir("lightspd.exe").empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with lightspd.exe";
    const auto wrong = refusal_of([](games::hooks::mod_host&) {}, [](games::hooks::mod_host& host) {
        (void)host.add_data("species.json", "{");
    });
    EXPECT_NE(wrong.find("species.json"), std::string::npos) << wrong;
}

// The example mod of data: a game it is for takes its tables and prices; the other leaves it out.
TEST(game_host, the_example_data_mod_changes_journeys_prices_and_an_attack) {
    for (const bool hyperspeed : {false, true}) {
        const auto dir = starspeed::test::find_game_dir(hyperspeed ? "hyper.exe" : "lightspd.exe");
        if (dir.empty())
            continue;
        vfs::vfs files;
        auto source = vfs::directory_source::open(dir);
        ASSERT_TRUE(source);
        files.mount("game", std::move(*source));
        auto host = games::host::game_host::open(files);
        ASSERT_TRUE(host) << host.error().message;
        const ext::builtin_names names{
            {"starspeed.common", "starspeed.lightspeed", "starspeed.hyperspeed"},
            {"starspeed.common", hyperspeed ? "starspeed.hyperspeed" : "starspeed.lightspeed"}};
        const auto mods = ext::find_player_mods(std::filesystem::path(STARSPEED_SOURCE_DIR) / "mods" / "examples",
                                                std::vector<std::string>{"busy-space"}, {}, names);
        ASSERT_TRUE(mods) << mods.error().message;
        ASSERT_EQ(mods->mods.size(), hyperspeed ? 0u : 1u);
        const auto loaded = (*host)->load_modules(games::builtin_modules(), *mods);
        ASSERT_TRUE(loaded) << loaded.error().message;
        const auto& data = (*host)->data();
        EXPECT_EQ(data.encounters_of(1)->meet_one_in, hyperspeed ? 4 : 2);
        EXPECT_EQ(data.attack_rule_of(1, 5).what, hyperspeed ? games::common::attack_rule::kind::never
                                                             : games::common::attack_rule::kind::chance);
        if (hyperspeed)
            continue;
        const auto saves = starspeed::test_files::temp_root() / "starspeed_host_mod_test";
        auto campaign = games::common::campaign::load(files, saves, (*host)->random());
        ASSERT_TRUE(campaign) << campaign.error().message;
        ASSERT_NE((*campaign)->price_row_of(4), nullptr);
        const auto program = *(*campaign)->price_row_of(4);
        (*campaign)->use_game_data(data);
        EXPECT_EQ((*campaign)->price_row_of(4)->sells, data.prices.at("didin").sells);
        EXPECT_EQ((*campaign)->price_row_of(4)->buys, data.prices.at("didin").buys);
        EXPECT_NE((*campaign)->price_row_of(4)->sells, program.sells);
    }
}

// The data files of a mod are read whatever its kind, and a file that cannot be read names the mod.
TEST(game_host, reads_the_data_files_of_a_mod_of_any_kind) {
    const auto dir = starspeed::test::find_game_dir("lightspd.exe");
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with lightspd.exe";
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir);
    ASSERT_TRUE(source);
    files.mount("game", std::move(*source));
    const auto root = starspeed::test_files::temp_root() / "starspeed_host_kind_test";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root);
    std::ofstream(root / "species.json") << R"({"species": [{"number": 4, "never_met_on_journeys": true}]})";
    for (const bool good : {true, false}) {
        if (!good)
            std::ofstream(root / "clusters.json") << "not json";
        auto host = games::host::game_host::open(files);
        ASSERT_TRUE(host) << host.error().message;
        ext::player_mods mine;
        mine.mods.push_back({});
        mine.mods.back().manifest.id = "scripted";
        mine.mods.back().manifest.kind = ext::mod_kind::plugin; // (its code is not run)
        mine.mods.back().dir = root;
        const auto loaded = (*host)->load_modules(games::builtin_modules(), mine);
        ASSERT_EQ(static_cast<bool>(loaded), good) << (good ? loaded.error().message : "");
        if (good) {
            EXPECT_TRUE((*host)->data().traits(4)->never_met_on_journeys);
            // (The mod does not say it uses what is experimental, so its maker is told.)
            ASSERT_EQ((*host)->notices().size(), 1u);
            EXPECT_NE((*host)->notices().front().find("species.json"), std::string::npos);
        } else
            EXPECT_NE(loaded.error().message.find("mod scripted: clusters.json"), std::string::npos)
                << loaded.error().message;
    }
    std::filesystem::remove_all(root);
}

#ifdef STARSPEED_HAVE_LUA
// A mod written in Lua runs in the host: it hears the game that is started, writes its own
// variables there, and is shown the data as the data files of every mod leave it.
TEST(game_host, runs_a_mod_written_in_lua) {
    const auto dir = starspeed::test::find_game_dir("lightspd.exe");
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with lightspd.exe";
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir);
    ASSERT_TRUE(source);
    files.mount("game", std::move(*source));
    const auto root = starspeed::test_files::temp_root() / "starspeed_host_lua_test";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root);
    std::ofstream(root / "main.lua") << R"(
        local ss = starspeed
        ss.on("game_started", function(e)
            ss.store.games = (ss.store.games or 0) + 1
            ss.vars.set("cluster", e.cluster)
            ss.vars.set("draw", ss.random(100))
            for _, s in ipairs(ss.game.species_list) do
                if s.number == 4 then ss.vars.set("fourth", s.name == "didin" and 1 or 0) end
            end
        end))";
    auto host = games::host::game_host::open(files);
    ASSERT_TRUE(host) << host.error().message;
    ext::player_mods mine;
    mine.mods.push_back({});
    mine.mods.back().manifest.id = "scripted";
    mine.mods.back().manifest.kind = ext::mod_kind::lua;
    mine.mods.back().dir = root;
    (*host)->random().seed(99);
    const auto loaded = (*host)->load_modules(games::builtin_modules(), mine);
    ASSERT_TRUE(loaded) << loaded.error().message;
    EXPECT_TRUE((*host)->skipped().empty());
    EXPECT_EQ((*host)->random().state(), 99u);

    auto made = games::common::campaign::load(files, root / "saves", (*host)->random());
    ASSERT_TRUE(made) << made.error().message;
    auto* const campaign = (*host)->keep(std::move(*made));
    campaign->use_services((*host)->services());
    campaign->use_events((*host)->events());
    campaign->use_game_data((*host)->data());
    EXPECT_EQ(campaign->mod_variables(), nullptr) << "no game yet";
    ASSERT_NE(campaign->start_new_game(1), nullptr);
    const auto* const vars = campaign->mod_variables();
    ASSERT_NE(vars, nullptr);
    EXPECT_EQ(vars->at("mod.scripted.cluster"), 1);
    EXPECT_EQ(vars->at("mod.scripted.fourth"), 1);
    EXPECT_TRUE(vars->contains("mod.scripted.draw"));

    // What the mod keeps is saved with the game and given back with it, and a mod that is not there
    // keeps its own.
    campaign->set_player_mods((*host)->player_mod_records());
    campaign->set_mod_states((*host)->mod_states());
    const auto file = root / "kept.json";
    ASSERT_NE(campaign->start_new_game(1), nullptr);
    ASSERT_TRUE(campaign->save_to(file));
    const auto read = [&] {
        std::ifstream in(file);
        return nlohmann::json::parse(in);
    };
    auto doc = read();
    EXPECT_EQ(doc["mod_state"]["scripted"]["store"], nlohmann::json({{"games", 1}}));
    doc["mod_state"]["scripted"]["store"]["games"] = 7;
    doc["mod_state"]["gone"] = {{"version", "1.0.0"}, {"store", {{"x", 1}}}};
    std::ofstream(file) << doc.dump();
    ASSERT_TRUE(campaign->load_from(file));
    ASSERT_TRUE(campaign->save_to(file));
    doc = read();
    EXPECT_EQ(doc["mod_state"]["scripted"]["store"], nlohmann::json({{"games", 7}}));
    EXPECT_EQ(doc["mod_state"]["gone"]["store"], nlohmann::json({{"x", 1}}));
    // (A new game has neither.)
    ASSERT_NE(campaign->start_new_game(1), nullptr);
    ASSERT_TRUE(campaign->save_to(file));
    doc = read();
    EXPECT_EQ(doc["mod_state"].size(), 1u);
    EXPECT_EQ(doc["mod_state"]["scripted"]["store"], nlohmann::json({{"games", 1}}));
    // Without the mod's keeping, a saved game has no `mod_state` at all.
    campaign->set_mod_states(nullptr);
    ASSERT_NE(campaign->start_new_game(1), nullptr);
    ASSERT_TRUE(campaign->save_to(file));
    EXPECT_FALSE(read().contains("mod_state"));
    std::filesystem::remove_all(root);
}

// The journal example, run as the program runs it: conversations are read back on its pages, from
// its key and the Pause menu, and the saved game keeps them.
void keeps_a_journal(const char* marker) {
    const auto dir = starspeed::test::find_game_dir(marker);
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with " << marker;
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir);
    ASSERT_TRUE(source);
    files.mount("game", std::move(*source));
    const auto saves =
        starspeed::test_files::temp_root() / (std::string("starspeed_journal_") + marker);
    std::filesystem::remove_all(saves);
    std::filesystem::create_directories(saves);
    const auto mod_dir =
        std::filesystem::path(STARSPEED_SOURCE_DIR) / "mods/examples/encounter-journal";
    std::ifstream toml(mod_dir / "mod.toml", std::ios::binary);
    const auto manifest =
        ext::parse_manifest(std::string(std::istreambuf_iterator<char>(toml), {}));
    ASSERT_TRUE(manifest) << manifest.error().message;
    auto host = games::host::game_host::open(files);
    ASSERT_TRUE(host) << host.error().message;
    const auto found = import::detect_game(files);
    ASSERT_TRUE(found);
    ASSERT_EQ(found->build->game == import::game_id::hyperspeed,
              std::string(marker) == "HYPER.EXE");
    ASSERT_EQ((*host)->game_module(), found->build->module_id);
    ext::player_mods mine;
    mine.mods.push_back({*manifest, mod_dir});
    const auto loaded = (*host)->load_modules(games::builtin_modules(), mine);
    ASSERT_TRUE(loaded) << loaded.error().message;
    auto made = games::common::campaign::load(files, saves, (*host)->random());
    ASSERT_TRUE(made) << made.error().message;
    auto* const campaign = (*host)->keep(std::move(*made));
    campaign->use_services((*host)->services());
    campaign->use_events((*host)->events());
    campaign->use_game_data((*host)->data());
    campaign->set_player_mods((*host)->player_mod_records());
    campaign->set_mod_states((*host)->mod_states());
    campaign->set_actions((*host)->actions());

    games::session session(campaign->font(), (*host)->actions()->defaults());
    session.set_page_keys(
        [campaign](const input::input_state& in) { return campaign->page_for_keys(in); });
    const auto run = [&](int ticks) {
        for (int i = 0; i < ticks; ++i) {
            session.tick();
            session.draw();
        }
    };
    const auto tap = [&](const char* key) {
        session.tap(key);
        run(2);
    };
    auto chart = campaign->start_new_game(1);
    ASSERT_NE(chart, nullptr);
    session.screens().push(std::move(chart));
    run(2);
    const auto on_chart = session.screens().size();
    auto talk = campaign->meet(5, 1);
    ASSERT_NE(talk, nullptr);
    session.screens().push(std::move(talk));
    run(40);
    tap("key:return"); // the first choice
    run(40);
    while (session.screens().size() > on_chart)
        session.screens().pop();
    run(2);

    const auto page = [&] {
        return dynamic_cast<games::screens::mod_page_screen*>(session.screens().top());
    };
    const auto words = [&] {
        std::string out;
        if (const auto* shown = page())
            for (const auto& row : shown->laid_out())
                for (const auto& piece : row.pieces)
                    out += piece.words.text + "\n";
        return out;
    };
    tap("key:l");
    ASSERT_NE(page(), nullptr) << session.screens().top()->name();
    EXPECT_EQ(page()->name(), "mod.encounter-journal.visits");
    const std::string first = words();
    EXPECT_NE(first.find("Species: all"), std::string::npos) << first;
    EXPECT_NE(first.find("HOME BASE"), std::string::npos) << first;
    tap("key:down");
    tap("key:down");
    tap("key:return");
    ASSERT_NE(page(), nullptr);
    EXPECT_EQ(page()->name(), "mod.encounter-journal.visit");
    const std::string visit = words();
    EXPECT_NE(visit.find("> "), std::string::npos) << "the choice taken is marked: " << visit;
    EXPECT_NE(visit.find("(broken off)"), std::string::npos) << visit;
    EXPECT_GT(visit.size(), 80u) << visit;
    tap("key:escape");
    tap("key:escape");
    EXPECT_EQ(session.screens().size(), on_chart);

    // The Pause menu has a line for it too.
    {
        games::common::campaign_view_adapter seen(*campaign);
        auto lines = ext::service_ref<games::hooks::menu_lines>((*host)->services())
                         ->below(seen, "pause_menu");
        ASSERT_EQ(lines.size(), 1u);
        EXPECT_EQ(lines[0].item.label, "Journal");
        auto opened = lines[0].choose();
        ASSERT_TRUE(opened.next);
        EXPECT_EQ(opened.next->name(), "mod.encounter-journal.visits");
    }

    // It goes with the saved game, as it was then.
    // (Another game takes the old one's screens with it, as in the program.)
    const auto show_only = [&](std::unique_ptr<games::ui::screen> screen) {
        while (!session.screens().empty())
            session.screens().pop();
        session.screens().push(std::move(screen));
        run(2);
    };
    ASSERT_TRUE(campaign->save_to(saves / "talked.json"));
    show_only(campaign->start_new_game(1));
    tap("key:l");
    EXPECT_NE(words().find("Nothing yet."), std::string::npos) << words();
    tap("key:escape");
    ASSERT_TRUE(campaign->load_from(saves / "talked.json"));
    show_only(campaign->make_chart());
    tap("key:l");
    EXPECT_EQ(words(), first);
    tap("key:escape");
    // A saved game in the original's format has no room for it.
    ASSERT_TRUE(campaign->export_original_save(saves / "ORIG.SAV"));
    ASSERT_TRUE(campaign->load_from(saves / "ORIG.SAV"));
    show_only(campaign->make_chart());
    tap("key:l");
    EXPECT_NE(words().find("Nothing yet."), std::string::npos) << words();
    std::filesystem::remove_all(saves);
}

TEST(game_host, keeps_a_journal_of_the_first_games_talks) {
    keeps_a_journal("lightspd.exe");
}
TEST(game_host, keeps_a_journal_of_the_second_games_talks) {
    keeps_a_journal("HYPER.EXE");
}
#endif

namespace {

namespace present = starspeed::games::present;

/// What a painter was asked to draw.
struct drawn {
    std::string catalog;
    int object;
};

class noting_painter final : public present::model_painter {
public:
    noting_painter(std::unique_ptr<present::model_painter> below, std::vector<drawn>& seen)
        : below_(std::move(below)), seen_(seen) {}
    void begin(const present::view3d& view, present::paint_target target) override {
        below_->begin(view, target);
    }
    void draw(const present::draw_object& object) override {
        seen_.push_back({std::string(object.model.catalog), object.model.object});
        below_->draw(object);
    }
    void end() override { below_->end(); }

private:
    std::unique_ptr<present::model_painter> below_;
    std::vector<drawn>& seen_;
};

/// The presentation underneath, noting the models it is asked for.
class noting_presentation final : public present::presentation {
public:
    noting_presentation(std::unique_ptr<present::presentation> below, std::vector<drawn>& seen)
        : below_(std::move(below)), seen_(seen) {}
    std::unique_ptr<starspeed::render::renderer> make_renderer() override {
        return below_->make_renderer();
    }
    int pixels_per_unit(const starspeed::core::layout_space& space) const override {
        return below_->pixels_per_unit(space);
    }
    std::unique_ptr<present::model_painter>
    make_painter(const starspeed::games::space3d::trig& trig) override {
        return std::make_unique<noting_painter>(below_->make_painter(trig), seen_);
    }

private:
    std::unique_ptr<present::presentation> below_;
    std::vector<drawn>& seen_;
};

} // namespace

// The models of the game's screens are drawn by the painter of whatever presentation is in force,
// each by name, and the picture is the same when that presentation passes them on.
TEST(game_host, draws_models_through_the_presentation_in_force) {
    const auto dir = starspeed::test::find_game_dir("lightspd.exe");
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with lightspd.exe";
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir);
    ASSERT_TRUE(source);
    files.mount("game", std::move(*source));
    const auto saves = starspeed::test_files::temp_root() / "starspeed_presentation_test";
    std::vector<drawn> seen;
    const auto picture = [&](bool noted) {
        auto host = games::host::game_host::open(files);
        EXPECT_TRUE(host) << host.error().message;
        EXPECT_TRUE((*host)->load_modules(games::builtin_modules(), {}));
        if (noted)
            (*host)->services().decorate<present::presentation>(
                "test",
                [&](std::unique_ptr<present::presentation> below)
                    -> std::unique_ptr<present::presentation> {
                    return std::make_unique<noting_presentation>(std::move(below), seen);
                });
        (*host)->random().seed(5);
        auto made = games::common::campaign::load(files, saves, (*host)->random());
        EXPECT_TRUE(made) << made.error().message;
        auto* const campaign = (*host)->keep(std::move(*made));
        campaign->use_services((*host)->services());
        games::session session(campaign->font(), games::ui::default_bindings());
        session.screens().push(campaign->make_ship_view());
        for (int i = 0; i < 200; ++i)
            session.tick();
        return session.draw().pixels;
    };
    const auto plain = picture(false);
    EXPECT_TRUE(seen.empty());
    EXPECT_EQ(picture(true), plain);
    ASSERT_FALSE(seen.empty());
    EXPECT_EQ(seen.back().catalog, "us3d.zdt");
}

namespace {
// An original game's cockpit tells the window the frames it has made (ui::screen::frames_made),
// which the window holds each for 4 refreshes at 60 Hz (sim::frame_cadence): 3 in every 14 ticks,
// at most one a tick, counted on through the fight. The picture drawn after each tick is compared
// with the one before, its indices and its palette apart: what changes at a tick that made no
// frame (the sight's blinking colours, a shake of the rows) is what a picture held until the next
// frame's refresh shows a refresh or two late. The counts are told; the test asserts the frames
// alone.
void tells_its_frames(const char* program) {
    const auto dir = starspeed::test::find_game_dir(program);
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with " << program;
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto host = games::host::game_host::open(files);
    ASSERT_TRUE(host) << host.error().message;
    ASSERT_TRUE((*host)->load_modules(games::builtin_modules(), ext::player_mods{}));
    const auto saves = starspeed::test_files::temp_root() / "starspeed_frames_made_test";
    auto loaded = games::common::campaign::load(files, saves, (*host)->random());
    ASSERT_TRUE(loaded) << loaded.error().message;
    games::common::campaign* const game = (*host)->keep(std::move(*loaded));
    game->use_services((*host)->services());
    games::session session(game->font(), games::ui::default_bindings(), game->cockpit_font());
    session.screens().push(game->make_practice(2));
    ASSERT_TRUE(session.frames_made()) << "the cockpit of an original game";
    std::vector<std::uint64_t> made{*session.frames_made()};
    content::image last = session.draw();
    int changed_with_frame = 0, pixels_without = 0, palette_without = 0, ticks_without = 0;
    for (int t = 1; t <= 420; ++t) {
        if (t == 20)
            session.feed({input::input_event::kind::button, "key:a", true, 0, 0});
        if (t == 30)
            session.feed({input::input_event::kind::button, "key:left", true, 0, 0});
        if (t == 90)
            session.feed({input::input_event::kind::button, "key:left", false, 0, 0});
        ASSERT_TRUE(session.tick());
        const auto now = session.frames_made();
        ASSERT_TRUE(now) << t;
        ASSERT_GE(*now, made.back()) << t;
        ASSERT_LE(*now, made.back() + 1) << "at most a frame a tick, at " << t;
        const bool frame = *now > made.back();
        made.push_back(*now);
        content::image now_drawn = session.draw();
        ASSERT_TRUE(now_drawn.pal && last.pal);
        const bool pixels = now_drawn.pixels != last.pixels;
        const bool colours = now_drawn.pal->colors != last.pal->colors;
        if (frame && (pixels || colours))
            ++changed_with_frame;
        if (!frame) {
            ++ticks_without;
            pixels_without += pixels ? 1 : 0;
            palette_without += colours ? 1 : 0;
        }
        last = std::move(now_drawn);
    }
    for (std::size_t t = 14; t < made.size(); ++t)
        ASSERT_EQ(made[t] - made[t - 14], 3u) << "3 frames in every 14 ticks, at " << t;
    std::printf("[ measure  ] %s: %d ticks made a frame and changed the picture; of %d ticks with "
                "no frame %d changed its indices and %d its palette\n",
                program, changed_with_frame, ticks_without, pixels_without, palette_without);
    EXPECT_GT(changed_with_frame, 60) << "the frames move the picture";
}
} // namespace

TEST(game_host, the_first_games_cockpit_tells_its_frames) {
    tells_its_frames("lightspd.exe");
}
TEST(game_host, the_second_games_cockpit_tells_its_frames) {
    tells_its_frames("HYPER.EXE");
}

namespace {

/// An original game whose data gives a system prices of its own.
void refuses_prices_of_a_system(const char* marker) {
    const auto dir = starspeed::test::find_game_dir(marker);
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with " << marker;
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir);
    ASSERT_TRUE(source);
    files.mount("game", std::move(*source));
    auto host = games::host::game_host::open(files);
    ASSERT_TRUE(host) << host.error().message;
    auto& data = (*host)->data_to_set();
    data.system_prices["terra"].sells.change[0] = 1;
    const auto modules = (*host)->load_modules(games::builtin_modules(), ext::player_mods{});
    ASSERT_FALSE(modules);
    EXPECT_NE(modules.error().message.find("this is one of the original games"), std::string::npos)
        << modules.error().message;
}

} // namespace

TEST(game_host, the_first_game_refuses_the_prices_of_a_single_system) {
    refuses_prices_of_a_system("lightspd.exe");
}
TEST(game_host, the_second_game_refuses_the_prices_of_a_single_system) {
    refuses_prices_of_a_system("HYPER.EXE");
}
