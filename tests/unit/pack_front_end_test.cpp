// A pack's front end, from its files: it starts with its title, takes a choice of its menus to a
// new game's chart, loads a saved game, and reads nothing of an original game.
#include "games/builtin_modules.h"
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/hooks/front_end.h"
#include "games/common/hooks/game_flow.h"
#include "games/common/hooks/menu_lines.h"
#include "games/common/hooks/port_pages.h"
#include "games/common/hooks/screen_catalog.h"
#include "games/common/host/game_host.h"
#include "games/common/module/builtin_module.h"
#include "games/common/preferences.h"
#include "games/common/screens/cockpit_menu.h"
#include "games/common/sequence/menu_screen.h"
#include "games/common/session.h"
#include "games/common/ui/quit_prompt.h"
#include "games/common/ui/ui.h"
#include "games/wide/pack/pack_front_end.h"
#include "games/wide/pack/pack_game.h"
#include "games/wide/pack/pack_module.h"
#include "games/wide/pack/withheld_screens.h"
#include "render/raster.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::games::common {
void load_module(hooks::mod_host& host);
}

namespace {

using namespace starspeed;

/// The test pack, run as the launcher runs a pack: its host with the common module and the pack's,
/// its game kept there, and a session with the front end's first screens.
struct pack_run {
    vfs::vfs files;
    std::vector<vfs::file_read> reads;
    std::unique_ptr<games::host::game_host> host;
    std::unique_ptr<games::session> session;
    games::common::campaign* game = nullptr;

    /// Saves go to `saves`; `more` is mounted over the pack (null: nothing). With `only`, the
    /// pack is no more than those of its files; `pack_dir` is the pack's folder (empty: the test
    /// pack).
    explicit pack_run(std::filesystem::path saves,
                      std::unique_ptr<vfs::memory_source> more = nullptr,
                      const std::vector<std::string>& only = {},
                      const std::filesystem::path& pack_dir = {})
        : saves_(std::move(saves)) {
        auto source =
            vfs::directory_source::open(pack_dir.empty() ? std::string(STARSPEED_SOURCE_DIR) +
                                                               "/tests/fixtures/pack"
                                                         : pack_dir.string());
        if (source && only.empty())
            files.mount("pack", std::move(*source));
        else if (source) {
            auto some = std::make_unique<vfs::memory_source>();
            for (const auto& path : only)
                if (auto bytes = (*source)->read(path))
                    some->add(path, std::move(*bytes));
            files.mount("pack", std::move(some));
        }
        if (more)
            files.mount("mod:more", std::move(more));
        files.log_reads(&reads);
    }
    pack_run(const pack_run&) = delete;
    pack_run& operator=(const pack_run&) = delete;

    /// Starts the game; false (with the failure said) if it does not.
    ::testing::AssertionResult start(games::hooks::launch_request request = {}) {
        const auto manifest = games::pack::read_manifest(files);
        if (!manifest)
            return ::testing::AssertionFailure() << manifest.error().message;
        host = games::host::game_host::open_pack(files, games::pack::module_of(*manifest));
        if (auto applied = games::pack::apply_pack_options(host->data_to_set(), *manifest);
            !applied)
            return ::testing::AssertionFailure() << applied.error().message;
        const games::builtin_module table[] = {
            {games::common_module_id, games::load_common_module},
            {games::pack::pack_module_id, games::pack::load_module}};
        if (auto loaded = host->load_modules(table); !loaded)
            return ::testing::AssertionFailure() << loaded.error().message;
        auto loaded = games::pack::load_pack(files, *manifest, saves_, host->random());
        if (!loaded)
            return ::testing::AssertionFailure() << loaded.error().message;
        game = host->keep(std::move(loaded->campaign));
        game->use_services(host->services());
        game->use_events(host->events());
        game->use_game_data(host->data());
        if (before_front)
            before_front();
        auto& front = *ext::service_ref<games::hooks::front_end>(host->services());
        if (std::string why; !front.ready(*host, why))
            return ::testing::AssertionFailure() << why;
        session = std::make_unique<games::session>(front.font(*host), host->actions()->defaults(),
                                                   front.cockpit_font(*host));
        session->set_quit_prompt([this](bool holds) {
            return ext::service_ref<games::hooks::front_end>(host->services())
                ->quit_prompt(*host, holds);
        });
        auto screens = front.start(*host, request);
        if (!screens)
            return ::testing::AssertionFailure() << screens.error().message;
        for (auto& screen : *screens)
            session->screens().push(std::move(screen));
        return ::testing::AssertionSuccess();
    }
    /// The name of the screen on display.
    std::string on_display() const {
        const auto* const top = session->screens().top();
        return top ? std::string(top->name()) : std::string();
    }
    /// Presses a key for a tick, and draws what is then on display.
    void press(const char* code) {
        session->tap(code);
        session->draw();
    }
    /// Every file asked for is of the pack's own layout.
    void expect_only_the_packs_files() const {
        for (const auto& read : reads) {
            EXPECT_TRUE(read.origin.empty() || read.origin == "pack" || read.origin == "mod:more")
                << read.path << " was read from " << read.origin;
            const bool own =
                read.path == "game.toml" || read.path == "menus.json" || read.path == "cues.json" ||
                read.path.rfind("content/", 0) == 0 || read.path.rfind("clusters/", 0) == 0 ||
                read.path.rfind("fonts/", 0) == 0 || read.path.rfind("pictures/", 0) == 0 ||
                read.path.rfind("sequences/", 0) == 0 || read.path.rfind("layouts/", 0) == 0 ||
                read.path.rfind("rules/", 0) == 0;
            EXPECT_TRUE(own) << "asked for " << read.path;
        }
    }

    std::filesystem::path saves_;
    /// What is done once the game is loaded, before the front end is asked anything (null:
    /// nothing).
    std::function<void()> before_front;
};

std::filesystem::path fresh_dir(const char* name) {
    const auto dir = starspeed::test_files::temp_root() / name;
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

} // namespace

TEST(pack_front_end, shows_its_title_then_its_menu_and_a_choice_starts_a_new_game_at_the_chart) {
    pack_run run(fresh_dir("starspeed_pack_front_test"));
    ASSERT_TRUE(run.start());
    EXPECT_EQ(run.on_display(), "sequence.title");
    run.session->tick();
    const auto& frame = run.session->draw();
    // (The title's picture is up, at its place, in its own colours.)
    ASSERT_EQ(frame.width, 320);
    EXPECT_EQ(frame.pixels[static_cast<std::size_t>(60 * 320 + 144)], 1);
    ASSERT_TRUE(frame.pal);
    EXPECT_EQ(frame.pal->colors[1].r, 200);
    run.press("key:space"); // (a key ends the title)
    EXPECT_EQ(run.on_display(), "main_menu");
    run.press("key:return"); // (its first line: a new game)
    EXPECT_EQ(run.on_display(), "chart");
    EXPECT_EQ(run.game->world().view<games::star_system_info>().size(), 3u);
    EXPECT_FALSE(run.reads.empty());
    run.expect_only_the_packs_files();
    run.press("key:escape"); // (leaving the chart goes back to the menu)
    EXPECT_EQ(run.on_display(), "main_menu");
}

TEST(pack_front_end, a_line_locked_until_a_flag_is_greyed_says_what_unlocks_it_and_refuses) {
    auto more = std::make_unique<vfs::memory_source>();
    more->add("menus.json", R"({"pages": {"main_menu": {"choices": [
        {"label": "Quit", "action": "quit"},
        {"label": "Credits", "action": "sequence", "sequence": "credits",
         "locked_until": "game.beaten", "locked_says": "Credits: finish the game"},
        {"label": "Plain credits", "action": "sequence", "sequence": "credits"}]}}})");
    pack_run run(fresh_dir("starspeed_pack_front_locked_test"), std::move(more));
    ASSERT_TRUE(run.start());
    run.press("key:space");
    ASSERT_EQ(run.on_display(), "main_menu");
    const auto menu = [&] {
        return dynamic_cast<games::sequence::menu_screen*>(run.session->screens().top());
    };
    ASSERT_NE(menu(), nullptr);
    ASSERT_EQ(menu()->items().size(), 3u);
    EXPECT_FALSE(menu()->items()[1].enabled) << "locked: greyed";
    EXPECT_EQ(menu()->items()[1].label, "Credits: finish the game") << "and says what unlocks it";
    EXPECT_TRUE(menu()->items()[2].enabled);
    EXPECT_EQ(menu()->items()[2].label, "Plain credits");
    run.press("key:down");
    EXPECT_EQ(menu()->selected(), 2) << "the cursor goes past the locked line";
    run.press("key:up");
    EXPECT_EQ(menu()->selected(), 0) << "and cannot be put on it";
    run.press("key:down");
    // The flag is set in the game in hand: once the page is asked again the line is open.
    games::common::campaign_view_adapter(*run.game).vars()["game.beaten"] = 1;
    run.press("key:return"); // (the plain line opens the credits)
    EXPECT_NE(run.on_display(), "main_menu");
    run.press("key:escape");
    ASSERT_EQ(run.on_display(), "main_menu");
    run.session->tick(); // (the page asks for its lines again)
    ASSERT_NE(menu(), nullptr);
    EXPECT_TRUE(menu()->items()[1].enabled) << "the flag is set: open";
    EXPECT_EQ(menu()->items()[1].label, "Credits");
}

TEST(pack_front_end, loads_a_saved_game_from_its_menu) {
    const auto dir = fresh_dir("starspeed_pack_front_load_test");
    {
        pack_run first(dir);
        ASSERT_TRUE(first.start());
        first.press("key:space");
        auto* const menu = first.session->screens().top();
        ASSERT_EQ(menu->name(), "main_menu");
        first.press(
            "key:down"); // (with no saved game, loading cannot be chosen: it is passed over)
        auto* const page = dynamic_cast<games::sequence::menu_screen*>(menu);
        ASSERT_TRUE(page);
        EXPECT_EQ(page->items()[static_cast<std::size_t>(page->selected())].label, "About");
        EXPECT_FALSE(page->items()[1].enabled);
        // A game is begun and saved, as a journey's pause menu would save it.
        ASSERT_TRUE(first.game->begin_new_game(1));
        ASSERT_TRUE(first.game->save_to(first.game->save_file_named("first")));
    }
    pack_run second(dir);
    ASSERT_TRUE(second.start());
    second.press("key:space");
    ASSERT_EQ(second.on_display(), "main_menu");
    second.press("key:down");
    second.press("key:return"); // (loading, which can now be chosen)
    ASSERT_EQ(second.on_display(), "load_game");
    second.press("key:return"); // (the one saved game)
    EXPECT_EQ(second.on_display(), "chart");
    EXPECT_EQ(second.game->world().view<games::star_system_info>().size(), 3u);
    second.expect_only_the_packs_files();
}

TEST(pack_front_end, a_page_of_another_size_plays_a_sequence_and_goes_back) {
    pack_run run(fresh_dir("starspeed_pack_front_about_test"));
    ASSERT_TRUE(run.start({.import_file = {}, .intro = false})); // (without the title)
    ASSERT_EQ(run.on_display(), "main_menu");
    run.press("key:down"); // (to "About": loading, with no saved game, is passed over)
    run.press("key:return");
    ASSERT_EQ(run.on_display(), "about");
    EXPECT_EQ(run.session->screens().layout().width, 640);
    EXPECT_EQ(run.session->draw().width, 640);
    run.press("key:return"); // (the credits)
    EXPECT_EQ(run.on_display(), "sequence.credits");
    for (int i = 0; i < 40; ++i)
        run.session->tick();
    EXPECT_EQ(run.on_display(), "about");
    run.press("key:escape");
    EXPECT_EQ(run.on_display(), "main_menu");
    run.press("key:escape"); // (backing out of the first page asks whether to quit)
    EXPECT_EQ(run.on_display(), "quit_prompt");
    run.press("key:n");
    run.session->tick(); // (the question is answered as the key is let up)
    EXPECT_EQ(run.on_display(), "main_menu");
}

TEST(pack_front_end, a_game_left_goes_back_to_the_first_page) {
    pack_run run(fresh_dir("starspeed_pack_front_title_test"));
    ASSERT_TRUE(run.start());
    games::common::campaign_view_adapter view(*run.game);
    const auto title =
        ext::service_ref<games::hooks::port_pages>(run.host->services())->title(view);
    ASSERT_TRUE(title);
    EXPECT_EQ(title->name(), "main_menu");
}

TEST(pack_front_end, its_catalogue_withholds_the_screens_its_content_cannot_make) {
    pack_run run(fresh_dir("starspeed_pack_front_catalog_test"));
    ASSERT_TRUE(run.start());
    auto& catalog = *ext::service_ref<games::hooks::screen_catalog>(run.host->services());
    EXPECT_EQ(catalog.names(), (std::vector<std::string>{"chart", "system_page", "system_view"}));
    ASSERT_TRUE(run.game->begin_new_game(1));
    const auto before = run.reads.size();
    for (const char* name : {"cockpit", "practice_fight", "talk", "trade", "engine_room", "ending",
                             "intro", "opening", "main_menu", "status_page"})
        EXPECT_FALSE(catalog.make(*run.host, name, {})) << name;
    EXPECT_EQ(run.reads.size(), before) << "a withheld screen asks for nothing";
    const auto chart = catalog.make(*run.host, "chart", {});
    ASSERT_TRUE(chart);
    EXPECT_EQ(chart->name(), "chart");
}

TEST(pack_front_end, its_catalogue_withholds_even_when_asked_before_the_front_end) {
    pack_run run(fresh_dir("starspeed_pack_front_catalog_first_test"));
    bool made = true;
    std::vector<std::string> names;
    run.before_front = [&] {
        auto& catalog = *ext::service_ref<games::hooks::screen_catalog>(run.host->services());
        made = catalog.make(*run.host, "cockpit", {}) != nullptr;
        names = catalog.names(); // (the run is known from the first question that names it)
    };
    ASSERT_TRUE(run.start());
    EXPECT_FALSE(made);
    EXPECT_EQ(names, (std::vector<std::string>{"chart", "system_page", "system_view"}));
}

TEST(pack_front_end, the_list_of_saved_games_shows_every_one) {
    const auto dir = fresh_dir("starspeed_pack_front_list_test");
    pack_run run(dir);
    ASSERT_TRUE(run.start({.import_file = {}, .intro = false}));
    ASSERT_TRUE(run.game->begin_new_game(1));
    for (int i = 0; i < 33; ++i)
        ASSERT_TRUE(run.game->save_to(run.game->save_file_named("game" + std::to_string(i))));
    run.press("key:escape"); // (the first page is told its lines again after the question)
    run.press("key:n");
    run.session->tick();
    ASSERT_EQ(run.on_display(), "main_menu");
    run.press("key:down");
    run.press("key:return");
    ASSERT_EQ(run.on_display(), "load_game");
    const auto* const list =
        dynamic_cast<const games::sequence::menu_screen*>(run.session->screens().top());
    ASSERT_TRUE(list);
    EXPECT_EQ(list->items().size(), 33u);
}

TEST(pack_front_end, content_makes_a_screen_only_with_what_it_is_made_from) {
    pack_run run(fresh_dir("starspeed_pack_front_content_test"));
    ASSERT_TRUE(run.start());
    const auto& content = run.game->content_of_game();
    EXPECT_TRUE(games::pack::content_makes(content, "chart"));
    EXPECT_FALSE(games::pack::content_makes(content, "cockpit"));
    EXPECT_FALSE(games::pack::content_makes(content, "trade"));
    EXPECT_TRUE(games::pack::content_makes(content, "mod.someone.page")); // (not the catalogue's)
}

TEST(pack_front_end, a_menu_line_opens_only_a_screen_it_can_and_the_settings_only_if_drawn) {
    const auto menus = [](const std::string& choice) {
        auto more = std::make_unique<vfs::memory_source>();
        more->add("menus.json",
                  R"({"pages": {"main_menu": {"choices": [{"label": "Quit", "action": "quit"}, )" +
                      choice + "]}}}");
        return more;
    };
    struct bad_case {
        std::string choice;
        std::string said;
    };
    for (const auto& [choice, said] : std::vector<bad_case>{
             {R"({"label": "Go", "action": "screen", "screen": "cockpit"})",
              "menus.json: page 'main_menu', choice 2: the screen 'cockpit' is not one this "
              "game can show"},
             {R"({"label": "Go", "action": "screen", "screen": "system_page"})",
              "menus.json: page 'main_menu', choice 2: the screen 'system_page' cannot be "
              "opened from a menu"},
             {R"({"label": "Go", "action": "screen", "screen": "chart"})",
              "the screen 'chart' cannot be opened from a menu"},
             {R"({"label": "Settings", "action": "settings"})",
              "menus.json: page 'main_menu', choice 2: this game cannot show the settings"}}) {
        pack_run run(fresh_dir("starspeed_pack_front_screen_test"), menus(choice));
        const auto started = run.start();
        ASSERT_FALSE(started) << choice;
        EXPECT_NE(std::string(started.message()).find(said), std::string::npos)
            << started.message();
    }
}

TEST(pack_front_end, the_screens_a_menu_may_open_need_no_system_or_species) {
    EXPECT_TRUE(games::pack::opens_from_a_menu("credits"));
    EXPECT_TRUE(games::pack::opens_from_a_menu("practice_fight"));
    for (const char* name : {"chart", "system_page", "system_view", "cockpit", "docking", "talk",
                             "trade", "engine_room", "ending", "status_page", "no_such_screen"})
        EXPECT_FALSE(games::pack::opens_from_a_menu(name)) << name;
}

TEST(pack_front_end, the_rules_for_withholding_name_only_screens_of_the_catalogue) {
    const auto names = games::common::campaign::screen_names();
    const auto ruled = games::pack::screens_with_rules();
    for (const auto name : ruled)
        EXPECT_NE(std::ranges::find(names, name), names.end()) << name;
    // (And every screen of the catalogue has a rule.)
    for (const auto& name : names)
        EXPECT_NE(std::ranges::find(ruled, name), ruled.end()) << name;
}

TEST(pack_front_end, a_bad_file_stops_the_game_naming_it) {
    struct bad_case {
        const char* path;
        const char* text;
        const char* said;
    };
    for (
        const auto& [path, text, said] : std::vector<bad_case>{
            {"menus.json", R"({"pages": {"main_menu": {"choices": [], "size": 1}}})",
             "menus.json: page 'main_menu': there is nothing called 'size'"},
            {"sequences/title.json", R"({"steps": [{"wait": 1, "for": 2}]})",
             "sequences/title.json: step 1: there is nothing called 'for'"},
            {"sequences/title.json", R"({"steps": [{"picture": "none_such"}]})",
             "sequences/title.json: there is no picture 'none_such'"},
            {"sequences/credits.json", "[]", "sequences/credits.json: must be an object"},
            {"menus.json",
             R"({"pages": {"main_menu": {"choices": [{"label": "x", "action": "sequence", "sequence": "nothing"}]}}})",
             "there is no sequences/nothing.json"}}) {
        auto more = std::make_unique<vfs::memory_source>();
        more->add(path, text);
        pack_run run(fresh_dir("starspeed_pack_front_bad_test"), std::move(more));
        const auto started = run.start();
        ASSERT_FALSE(started) << path;
        EXPECT_NE(std::string(started.message()).find(said), std::string::npos)
            << started.message();
    }
}

TEST(pack_front_end, a_pack_with_no_menus_starts_a_new_game_at_once) {
    pack_run run(fresh_dir("starspeed_pack_front_bare_test"), nullptr,
                 {"game.toml", "clusters/1.json", "fonts/body.json", "fonts/body.png",
                  "content/screen_words.json"});
    ASSERT_TRUE(run.start());
    EXPECT_EQ(run.on_display(), "chart");
}

namespace {

/// A pack's own layout of the window pages at 1280 by 720, with the words of its file dialog and
/// menu lines for the settings and for loading.
std::unique_ptr<vfs::memory_source> laid_out_pages() {
    auto more = std::make_unique<vfs::memory_source>();
    const auto add = [&more](const char* path, const std::string& text) {
        more->add(path, vfs::bytes(text.begin(), text.end()));
    };
    add("layouts/window_pages.json", R"({"space": [1280, 720], "shape": "square",
        "window": [100, 50, 1000, 500], "backdrop": "title", "clear": 241,
        "menu": {"text_x": 300, "text_w": 600, "title_y": 120, "rule_y": 140, "rule_centre": 600,
                 "first_y": 170, "line_step": 24, "green": 250, "white": 252},
        "file_dialog": {"green": 250, "white": 252, "red": 251, "list": [30, 80], "column_step": 240,
                        "row_step": 20},
        "quit_prompt": {"margin": 13, "side": 21}})");
    add("content/screen_words.json",
        R"({"file_dialog": ["Name:", "", "No such game", "", "Save Game", "", "Load Game", "", "Bad game",
                            "", "Cannot save"]})");
    add("menus.json", R"({"pages": {"main_menu": {"choices": [
        {"label": "New game", "action": "new_game"}, {"label": "Load game", "action": "load_game"},
        {"label": "Settings", "action": "settings"}, {"label": "Quit", "action": "quit"}]}}})");
    return more;
}

} // namespace

TEST(pack_front_end, a_pack_that_lays_out_its_window_pages_has_settings_a_file_dialog_and_a_pause) {
    const auto dir = fresh_dir("starspeed_pack_front_window_pages_test");
    {
        pack_run first(dir);
        ASSERT_TRUE(first.start());
        ASSERT_TRUE(first.game->begin_new_game(1));
        ASSERT_TRUE(first.game->save_to(first.game->save_file_named("first")));
    }
    pack_run run(dir, laid_out_pages());
    run.before_front = [&run] {
        run.game->set_preferences(std::make_shared<games::preferences>(settings::settings{}));
    };
    ASSERT_TRUE(run.start()) << "the settings line is taken where the pages are laid out";
    EXPECT_TRUE(games::pack::content_draws_window_pages(run.game->content_of_game()));
    EXPECT_FALSE(games::pack::content_draws_cockpit(run.game->content_of_game()));
    run.press("key:space");
    ASSERT_EQ(run.on_display(), "main_menu");
    // The settings, in the layout's space.
    run.press("key:down");
    run.press("key:down");
    run.press("key:return");
    ASSERT_EQ(run.on_display(), "settings");
    EXPECT_EQ(run.session->screens().top()->layout().width, 1280);
    EXPECT_EQ(run.session->draw().width, 1280);
    run.press("key:escape");
    ASSERT_EQ(run.on_display(), "main_menu");
    // Loading opens the program's dialog, laid out by the pack, and takes the game saved.
    run.press("key:up");
    run.press("key:return");
    ASSERT_EQ(run.on_display(), "file_dialog");
    EXPECT_EQ(run.session->screens().top()->layout().height, 720);
    {
        const auto& frame = run.session->draw();
        const auto title = run.game->content_of_game().picture("title");
        ASSERT_TRUE(title);
        EXPECT_EQ(frame.pixels[0], title->pixels[0]) << "the backdrop at the space's corner";
        EXPECT_EQ(frame.pixels[719 * 1280 + 1279], 241) << "the clear colour beside it";
        EXPECT_EQ(frame.pixels[540 * 1280 + 1090], 0) << "the window, cleared";
        EXPECT_EQ(frame.pixels[540 * 1280 + 1110], 241) << "and beside it the clear colour";
    }
    run.press("key:return");
    EXPECT_EQ(run.on_display(), "chart");
    // The pause the program asks for is laid out the same way.
    games::common::campaign_view_adapter view(*run.game);
    auto answer = std::make_shared<games::screens::combat_screen::assets::pause_request>();
    auto pause = ext::service_ref<games::hooks::port_pages>(run.host->services())
                     ->pause_menu(view, answer, false, false);
    ASSERT_TRUE(pause);
    EXPECT_EQ(pause->name(), "pause_menu");
    EXPECT_EQ(pause->layout().width, 1280);
    // And the question asked before the game ends takes the pack's place for it.
    auto asked = ext::service_ref<games::hooks::front_end>(run.host->services())
                     ->quit_prompt(*run.host, false);
    const auto* const prompt = dynamic_cast<games::ui::confirm_prompt*>(asked.get());
    ASSERT_TRUE(prompt);
    EXPECT_EQ(prompt->place().side, 21);
    EXPECT_EQ(prompt->place().margin, 13);
    run.expect_only_the_packs_files();
}

TEST(pack_front_end, a_bad_layout_of_the_window_pages_stops_the_game_naming_the_place) {
    for (const auto& [text, said] : std::vector<std::pair<std::string, std::string>>{
             {R"({"menu": {"text_y": 3}})",
              "layouts/window_pages.json: menu: there is nothing called 'text_y'"},
             {R"({"menu": {"line_step": 0}})",
              "menu: 'line_step' must be a whole number from 1 to 256"},
             {R"({"file_dialog": {"list": [1]}})",
              "file_dialog: 'list' must be a list of 2 whole numbers"},
             {R"({"space": [640, 400], "backdrop": "", "window": [600, 0, 50, 10]})",
              "'window' must be inside"},
             {R"({"space": [640, 400]})", "the cockpit is 320 by 200"},
             {R"({"status_page": {"icons": [[1, 2]]}})", "'icons' must be a list of 4 places"},
             {R"({"clear": "black"})", "'clear' must be a whole number"},
             {R"({"colour": 1})", "there is nothing called 'colour'"},
             {R"([1)", "is not JSON"}}) {
        auto more = std::make_unique<vfs::memory_source>();
        more->add("layouts/window_pages.json", vfs::bytes(text.begin(), text.end()));
        pack_run run(fresh_dir("starspeed_pack_front_bad_layout_test"), std::move(more));
        const auto started = run.start();
        ASSERT_FALSE(started) << text;
        EXPECT_NE(std::string(started.message()).find(said), std::string::npos)
            << started.message();
    }
}

TEST(pack_front_end, the_settings_offer_a_window_in_percent_to_a_game_that_names_its_own_size) {
    for (const int largest : {0, 130}) {
        const auto dir = fresh_dir("starspeed_pack_front_window_size_test");
        pack_run run(dir, laid_out_pages());
        const auto kept = std::make_shared<games::preferences>(settings::settings{});
        kept->set_largest_percent(largest); // (0: the game does not name a size)
        run.before_front = [&] { run.game->set_preferences(kept); };
        ASSERT_TRUE(run.start());
        run.press("key:space");
        ASSERT_EQ(run.on_display(), "main_menu");
        run.press("key:down"); // (past New game: Load game cannot be chosen while there are no
                               // saved games)
        run.press("key:return");
        ASSERT_EQ(run.on_display(), "settings");
        for (int i = 0; i < 3; ++i)
            run.press("key:down"); // (Controls, Keys, Sound, then Display)
        run.press("key:return");
        ASSERT_EQ(run.on_display(), "settings");
        if (largest == 0) {
            run.press("key:right");
            EXPECT_EQ(kept->values().video.scale, 4)
                << "a multiple of 320 x 200, as the original games'";
            EXPECT_EQ(kept->values().video.window_percent, 0);
            continue;
        }
        // (Half is the size in force until one is chosen; the steps go up to what the screen holds,
        // then round.)
        for (const int want : {75, 100, 125, 25, 50}) {
            run.press("key:right");
            EXPECT_EQ(kept->values().video.window_percent, want);
        }
        run.press("key:left");
        EXPECT_EQ(kept->values().video.window_percent, 25);
        EXPECT_EQ(kept->values().video.scale, 3) << "the multiple of 320 x 200 is left alone";
    }
}

TEST(pack_front_end, every_settings_line_fits_the_menus_text_area_with_a_very_long_device_name) {
    const std::string long_card =
        "vulkan, NVIDIA GeForce RTX 4090 Laptop GPU with a name no window holds, 555.42.06 "
        "(proprietary driver built for a kernel nobody has heard of)";
    for (const bool long_names : {true, false}) {
        const auto dir = fresh_dir("starspeed_pack_front_settings_fit_test");
        pack_run run(dir, laid_out_pages());
        const auto kept = std::make_shared<games::preferences>(settings::settings{});
        kept->set_graphics(
            [&] { return long_names ? long_card : std::string("vulkan, Card, 1.0"); });
        kept->set_mt32_missing(long_names ? std::string(200, 'W') : std::string("no MT-32 ROMs"));
        run.before_front = [&] { run.game->set_preferences(kept); };
        ASSERT_TRUE(run.start());
        run.press("key:space");
        ASSERT_EQ(run.on_display(), "main_menu");
        run.press("key:down");
        run.press("key:return");
        ASSERT_EQ(run.on_display(), "settings");
        // The lines the page shows, each of them as wide as the text area at the most.
        const auto page_lines = [&run] {
            const auto* const menu = dynamic_cast<const games::screens::cockpit_menu_screen*>(
                run.session->screens().top());
            std::vector<std::string> out;
            if (!menu) {
                ADD_FAILURE() << "not a menu";
                return out;
            }
            for (const auto& item : menu->items()) {
                out.push_back(item.label);
                EXPECT_LE(render::raster::text_width(menu->font(), item.label),
                          menu->page_layout().menu.text_w)
                    << item.label;
            }
            return out;
        };
        const auto find = [](const std::vector<std::string>& lines, const std::string& start) {
            for (const auto& line : lines)
                if (line.starts_with(start))
                    return line;
            return std::string("(none)");
        };
        EXPECT_EQ(page_lines().size(), 5u);
        // Each page: Controls, Keys, Sound and Display.
        std::vector<std::string> graphics, device;
        for (int page = 0; page < 4; ++page) {
            for (int i = 0; i < page; ++i)
                run.press("key:down");
            run.press("key:return");
            const auto lines = page_lines();
            EXPECT_GT(lines.size(), 1u) << "page " << page;
            if (page == 2)
                device.push_back(find(lines, "Device: "));
            if (page == 3)
                graphics.push_back(find(lines, "Graphics: "));
            run.press("key:escape");
            ASSERT_EQ(run.on_display(), "settings");
            for (int i = 0; i < page; ++i)
                run.press("key:up");
        }
        ASSERT_EQ(graphics.size(), 1u);
        ASSERT_EQ(device.size(), 1u);
        if (long_names) {
            EXPECT_TRUE(graphics[0].starts_with("Graphics: vulkan, NVIDIA")) << graphics[0];
            EXPECT_TRUE(graphics[0].ends_with("...")) << "the card's name is cut: " << graphics[0];
            EXPECT_TRUE(device[0].starts_with("Device: AdLib (WWW")) << device[0];
            EXPECT_TRUE(device[0].ends_with("...")) << device[0];
        } else {
            EXPECT_EQ(graphics[0], "Graphics: vulkan, Card, 1.0") << "a short name is not touched";
            EXPECT_EQ(device[0], "Device: AdLib (no MT-32 ROMs)");
        }
    }
}

namespace {

/// A copy of the test pack in a folder of its own: with views in the wide world when `views` is
/// true (a game's own rules are only read from the pack, not from what is laid over it).
std::filesystem::path pack_copy(bool views) {
    const auto to = fresh_dir(views ? "starspeed_pack_front_views_pack"
                                    : "starspeed_pack_front_plain_pack");
    std::filesystem::copy(std::string(STARSPEED_SOURCE_DIR) + "/tests/fixtures/pack", to,
                          std::filesystem::copy_options::recursive);
    if (views) {
        std::filesystem::create_directories(to / "rules");
        std::filesystem::create_directories(to / "layouts");
        std::ofstream(to / "rules/fight_world.json") << R"({"world": "wide"})";
        std::ofstream(to / "layouts/cinematic.json")
            << R"({"views": [{"id": "bow", "at": [720, 1104, 360], "look_at": [0, 96, 24]}]})";
    }
    return to;
}

/// The labels of the lines of the menu on top.
std::vector<std::string> labels_of(games::session& session) {
    std::vector<std::string> out;
    if (const auto* const menu =
            dynamic_cast<const games::screens::cockpit_menu_screen*>(session.screens().top()))
        for (const auto& item : menu->items())
            out.push_back(item.label);
    return out;
}

} // namespace

TEST(pack_front_end, the_display_settings_have_the_cinematic_lines_only_in_a_game_with_views) {
    std::vector<std::string> without_views;
    for (const bool views : {false, true}) {
        pack_run run(fresh_dir("starspeed_pack_front_cinematic_settings_test"), laid_out_pages(), {},
                     pack_copy(views));
        // (The pages of words, where the arrows and Return step through a line's values.)
        settings::settings asked;
        asked.menus.new_pages = false;
        const auto kept = std::make_shared<games::preferences>(asked);
        run.before_front = [&] { run.game->set_preferences(kept); };
        ASSERT_TRUE(run.start());
        run.press("key:space");
        ASSERT_EQ(run.on_display(), "main_menu");
        run.press("key:down");
        run.press("key:return");
        ASSERT_EQ(run.on_display(), "settings");
        for (int i = 0; i < 3; ++i)
            run.press("key:down"); // (Controls, Keys, Sound, then Display)
        run.press("key:return");
        auto lines = labels_of(*run.session);
        ASSERT_FALSE(lines.empty());
        if (!views) {
            without_views = lines;
            for (const auto& line : lines) {
                EXPECT_FALSE(line.starts_with("Cinematic")) << line;
                EXPECT_FALSE(line.starts_with("Automatic")) << line;
            }
            continue;
        }
        // The old lines are all there, in their order, and the three new ones follow them.
        ASSERT_EQ(lines.size(), without_views.size() + 3);
        EXPECT_TRUE(std::equal(without_views.begin(), without_views.end(), lines.begin()));
        EXPECT_EQ(lines[lines.size() - 3], "Cinematic views: Look only");
        EXPECT_EQ(lines[lines.size() - 2], "Automatic shots: On");
        EXPECT_EQ(lines[lines.size() - 1], "Free camera: On");
        const int first = static_cast<int>(lines.size()) - 3;
        for (int i = 0; i < first; ++i)
            run.press("key:down");
        // The arrows go through steer, look only and off, both ways, round.
        const auto choice = [&] { return kept->values().video.cinematic; };
        // (A line reads its new words a tick after it is chosen.)
        const auto words = [&] {
            run.session->tick();
            run.session->draw();
            return labels_of(*run.session);
        };
        using settings::cinematic_way;
        EXPECT_EQ(choice(), cinematic_way::look);
        run.press("key:right");
        EXPECT_EQ(choice(), cinematic_way::off);
        EXPECT_EQ(words()[static_cast<std::size_t>(first)], "Cinematic views: Off");
        run.press("key:right");
        EXPECT_EQ(choice(), cinematic_way::steer);
        EXPECT_EQ(words()[static_cast<std::size_t>(first)], "Cinematic views: Steer");
        run.press("key:right");
        EXPECT_EQ(choice(), cinematic_way::look);
        run.press("key:left");
        EXPECT_EQ(choice(), cinematic_way::steer);
        run.press("key:return"); // (a click or Return goes forward)
        EXPECT_EQ(choice(), cinematic_way::look);
        // The second line is a switch.
        run.press("key:down");
        EXPECT_TRUE(kept->values().video.cinematic_auto);
        run.press("key:return");
        EXPECT_FALSE(kept->values().video.cinematic_auto);
        EXPECT_EQ(words()[static_cast<std::size_t>(first) + 1], "Automatic shots: Off");
        run.press("key:left");
        EXPECT_TRUE(kept->values().video.cinematic_auto);
        run.press("key:right");
        EXPECT_FALSE(kept->values().video.cinematic_auto);
        // Every line, long names or not, is within the text area.
        const auto* const menu = dynamic_cast<const games::screens::cockpit_menu_screen*>(
            run.session->screens().top());
        ASSERT_NE(menu, nullptr);
        for (const auto& item : menu->items())
            EXPECT_LE(render::raster::text_width(menu->font(), item.label),
                      menu->page_layout().menu.text_w)
                << item.label;
        // Restore all defaults, on the first page, puts both back.
        run.press("key:escape");
        ASSERT_EQ(run.on_display(), "settings");
        kept->change([](settings::settings& s) { s.video.cinematic = cinematic_way::off; });
        run.press("key:down"); // (past Display, to Restore all defaults)
        run.press("key:return");
        EXPECT_EQ(choice(), cinematic_way::look);
        EXPECT_TRUE(kept->values().video.cinematic_auto);
    }
}

TEST(pack_front_end, the_fight_keys_page_offers_the_cinematic_key_only_in_a_game_with_views) {
    for (const bool views : {false, true}) {
        pack_run run(fresh_dir("starspeed_pack_front_cinematic_keys_test"), laid_out_pages(), {},
                     pack_copy(views));
        const auto kept = std::make_shared<games::preferences>(settings::settings{});
        run.before_front = [&] { run.game->set_preferences(kept); };
        ASSERT_TRUE(run.start());
        run.press("key:space");
        ASSERT_EQ(run.on_display(), "main_menu");
        run.press("key:down");
        run.press("key:return");
        ASSERT_EQ(run.on_display(), "settings");
        run.press("key:down"); // (Keys)
        run.press("key:return");
        for (int i = 0; i < 3; ++i)
            run.press("key:down"); // (Menus, Chart, Trading, then Fight)
        run.press("key:return");
        bool offered = false;
        for (const auto& line : labels_of(*run.session))
            if (line.starts_with("Cinematic view")) {
                offered = true;
                EXPECT_NE(line.find("F2"), std::string::npos) << line;
                EXPECT_NE(line.find("Pad back"), std::string::npos) << line;
            }
        EXPECT_EQ(offered, views);
    }
}

namespace {

/// A flow for the tests: it notes each event it is told of, and answers the kinds it was given a
/// screen for (the home base stands for "the system", which a screen is asked with).
class scripted_flow final : public games::hooks::game_flow_forward {
public:
    scripted_flow(std::unique_ptr<games::hooks::game_flow> next, pack_run& run)
        : game_flow_forward(std::move(next)), run_(run) {}

    /// The screens answered with, by the kind of event.
    std::map<games::hooks::flow_event::kind, std::string> answers;
    /// What it has been told of.
    std::vector<games::hooks::flow_event> heard;

    /// Notes the event, and answers it if it has a screen for its kind.
    std::optional<games::hooks::flow_step> next(games::hooks::campaign_view& view,
                                                const games::hooks::flow_event& event) override {
        heard.push_back(event);
        const auto at = answers.find(event.what);
        if (at == answers.end())
            return base().next(view, event);
        games::hooks::flow_step step;
        step.screen = at->second;
        for (const auto [system, info] : run_.game->world().view<games::star_system_info>().each())
            if (info.species ==
                games::player_species) { // (the home base: a page of it can be made)
                step.args.system = system;
                break;
            }
        return step;
    }

private:
    pack_run& run_;
};

/// Has a scripted flow put over the pack's once the game is loaded; `flow` is set when it is.
void install_flow(pack_run& run, scripted_flow*& flow) {
    run.before_front = [&run, &flow] {
        run.host->services().decorate<games::hooks::game_flow>(
            "test", [&run, &flow](std::unique_ptr<games::hooks::game_flow> next) {
                auto made = std::make_unique<scripted_flow>(std::move(next), run);
                flow = made.get();
                return made;
            });
    };
}

using flow_kind = games::hooks::flow_event::kind;

} // namespace

TEST(game_flow, with_no_answer_a_new_game_goes_to_its_chart_and_the_flow_is_told_of_it) {
    pack_run run(fresh_dir("starspeed_game_flow_default_test"));
    scripted_flow* flow = nullptr;
    install_flow(run, flow);
    ASSERT_TRUE(run.start());
    ASSERT_NE(flow, nullptr);
    const auto first = run.game->begin_new_game(1);
    ASSERT_TRUE(first);
    EXPECT_EQ(first->name(), "chart");
    ASSERT_EQ(flow->heard.size(), 1u);
    EXPECT_EQ(flow->heard[0].what, flow_kind::game_started);
    EXPECT_EQ(flow->heard[0].cluster, 1);
}

TEST(game_flow, the_flow_sends_a_new_game_from_the_menu_to_the_screen_it_names) {
    pack_run run(fresh_dir("starspeed_game_flow_start_test"));
    scripted_flow* flow = nullptr;
    install_flow(run, flow);
    ASSERT_TRUE(run.start());
    flow->answers[flow_kind::game_started] = "development_title";
    run.press("key:space");
    run.press("key:return"); // (a new game)
    EXPECT_EQ(run.on_display(), "development_title");
}

TEST(game_flow, the_flow_sends_an_arrival_to_the_screen_it_names) {
    for (const bool asked : {false, true}) {
        pack_run run(fresh_dir("starspeed_game_flow_arrival_test"));
        scripted_flow* flow = nullptr;
        install_flow(run, flow);
        ASSERT_TRUE(run.start());
        if (asked)
            flow->answers[flow_kind::arrived] = "development_title";
        run.press("key:space");
        run.press("key:return"); // (a new game, at its chart)
        ASSERT_EQ(run.on_display(), "chart");
        run.press("key:.");      // (the next system out)
        run.press("key:return"); // (the spindrive)
        const auto arrivals = std::ranges::count_if(
            flow->heard, [](const auto& e) { return e.what == flow_kind::arrived; });
        EXPECT_EQ(arrivals, 1) << asked;
        // The campaign's own arrival is the page of the system; the flow's answer is the plain
        // title.
        EXPECT_EQ(run.on_display(), asked ? "development_title" : "system_view") << asked;
        EXPECT_TRUE(flow->heard.back().system != entt::null);
    }
}

TEST(game_flow,
     a_name_the_game_names_is_answered_and_one_it_does_not_have_is_refused_with_a_message) {
    pack_run run(fresh_dir("starspeed_game_flow_named_test"));
    scripted_flow* flow = nullptr;
    install_flow(run, flow);
    ASSERT_TRUE(run.start());
    ASSERT_TRUE(run.game->begin_new_game(1));
    flow->answers[flow_kind::named] = "development_title";
    const auto page = run.game->raise_flow_event("gauntlet");
    ASSERT_TRUE(page);
    EXPECT_EQ(page->name(), "development_title");
    EXPECT_EQ(flow->heard.back().name, "gauntlet");

    flow->answers[flow_kind::named] = "no_such_screen";
    flow->answers[flow_kind::game_started] = "no_such_screen";
    testing::internal::CaptureStderr();
    EXPECT_FALSE(run.game->raise_flow_event("gauntlet"));
    // (A new game whose flow names nothing real starts as it always has.)
    const auto first = run.game->begin_new_game(1);
    const auto said = testing::internal::GetCapturedStderr();
    ASSERT_TRUE(first);
    EXPECT_EQ(first->name(), "chart");
    EXPECT_NE(said.find("no screen named \"no_such_screen\""), std::string::npos) << said;
}

TEST(game_flow, a_talks_follow_up_may_name_any_screen_of_the_catalogue) {
    pack_run run(fresh_dir("starspeed_game_flow_follow_up_test"));
    ASSERT_TRUE(run.start());
    ASSERT_TRUE(run.game->begin_new_game(1));
    games::hooks::talk_result result;
    result.handled = true;
    result.follow_up = "chart";
    const auto chart = run.game->follow_up_screen(2, result);
    ASSERT_TRUE(chart);
    EXPECT_EQ(chart->name(), "chart");
    result.follow_up = "no_such_screen";
    testing::internal::CaptureStderr();
    EXPECT_FALSE(run.game->follow_up_screen(2, result));
    EXPECT_NE(testing::internal::GetCapturedStderr().find("no screen named"), std::string::npos);
    result.follow_up = "talk"; // (a second conversation while the first runs)
    testing::internal::CaptureStderr();
    EXPECT_FALSE(run.game->follow_up_screen(2, result));
    EXPECT_NE(testing::internal::GetCapturedStderr().find("may not hand over to a conversation"),
              std::string::npos);
    result.follow_up.clear(); // (no follow-up: the talk goes on)
    EXPECT_FALSE(run.game->follow_up_screen(2, result));
}
