// A game whose content is made in code starts and reaches its chart without asking for any file
// of an original game.
#include "audio/cue_map.h"
#include "audio/mixer.h"
#include "ext/mod_discovery.h"
#include "ext/registry.h"
#include "formats/modern/png.h"
#include "formats/modern/wav.h"
#include "games/builtin_modules.h"
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/game_data_files.h"
#include "games/common/host/game_host.h"
#include "games/common/module/builtin_module.h"
#include "games/common/present/presentation.h"
#include "games/common/supply/content_source.h"
#include "games/dos16/present/original_presentation.h"
#include "games/wide/pack/font_atlas.h"
#include "games/wide/pack/pack_game.h"
#include "games/wide/pack/pack_manifest.h"
#include "games/wide/pack/pack_module.h"
#include "render/two_plane_renderer.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using games::supply::content_source;

/// A content source with nothing but what a chart needs: a small cluster and a font.
class code_content final : public content_source {
public:
    const content::string_table& strings() const override { return strings_; }
    const games::supply::cockpit_content& cockpit() const override { return cockpit_; }
    const games::supply::fight_words& fight() const override { return fight_; }
    const games::supply::world_names& names() const override { return names_; }
    const games::supply::screen_words& screens() const override { return screens_; }
    const games::supply::opening_content& opening() const override { return opening_; }
    const games::supply::ending_content& ending() const override { return ending_; }
    const games::supply::ship_tables& ships() const override { return ships_; }
    const games::supply::trade_content& trading() const override { return trade_; }
    const std::optional<games::supply::engine_room_content>& engine_room() const override {
        return room_;
    }
    const games::supply::translator_content& translator() const override { return translator_; }
    std::shared_ptr<const content::image> picture(std::string_view) const override {
        return nullptr;
    }
    std::shared_ptr<const formats::pan_file> animation(std::string_view) const override {
        return nullptr;
    }
    std::shared_ptr<const formats::model_catalog> model_set(std::string_view) const override {
        return nullptr;
    }
    bool has_models(std::string_view) const override { return false; }
    std::optional<formats::palette_range> colours(std::string_view) const override {
        return std::nullopt;
    }
    core::result<std::vector<content::font>> fonts(std::string_view) const override {
        content::font font;
        font.first_char = 32, font.glyph_count = 1, font.height = 1, font.fixed_width = 1;
        font.glyphs.assign(1, std::vector<std::uint8_t>{0});
        return std::vector<content::font>{font, font};
    }
    std::optional<core::result<content::cluster>> cluster(int number) const override {
        if (number != 1)
            return std::nullopt;
        content::cluster made;
        for (int i = 0; i < 3; ++i) {
            content::star_system system;
            system.name = "Star " + std::to_string(i);
            system.x = static_cast<std::int16_t>(100 * i), system.y = 50, system.z = 10;
            system.species = i == 0 ? 1 : 0;
            system.trailer[5] = i == 0 ? 2 : 0xFF;
            made.systems.push_back(system);
        }
        return made;
    }
    bool has_cluster(int number) const override { return number == 1; }
    std::optional<core::result<formats::dialog_bin>> dialogue(std::string_view) const override {
        return std::nullopt;
    }
    std::optional<std::vector<std::string>> text_pages(std::string_view) const override {
        return std::nullopt;
    }
    std::optional<std::vector<std::string>> ending_words() const override { return std::nullopt; }

private:
    content::string_table strings_;
    games::supply::cockpit_content cockpit_;
    games::supply::fight_words fight_;
    games::supply::world_names names_;
    games::supply::screen_words screens_;
    games::supply::opening_content opening_;
    games::supply::ending_content ending_;
    games::supply::ship_tables ships_;
    games::supply::trade_content trade_;
    std::optional<games::supply::engine_room_content> room_;
    games::supply::translator_content translator_;
};

} // namespace

TEST(game_in_code, reaches_its_chart_without_asking_for_an_original) {
    vfs::vfs files; // (nothing mounted: there are no original files, and no mods)
    std::vector<vfs::file_read> reads;
    files.log_reads(&reads);
    games::common::campaign::start from;
    from.build_id = "in_code";
    from.data.program.conversations.clear(); // (the game has no conversations)
    from.content = std::make_unique<code_content>();
    auto loaded = games::common::campaign::load_with(
        files, starspeed::test_files::temp_root() / "starspeed_in_code_test", std::move(from));
    ASSERT_TRUE(loaded) << loaded.error().message;

    const auto screen = (*loaded)->begin_new_game(1);
    ASSERT_TRUE(screen);
    EXPECT_EQ(screen->name(), "chart");
    EXPECT_EQ((*loaded)->world().view<games::star_system_info>().size(), 3u);
    // (A game that is not an original's reads nothing of one: the log has no file at all.)
    for (const auto& read : reads)
        ADD_FAILURE() << "asked for " << read.path;
}

TEST(game_in_code, has_no_saved_game_of_an_original_unless_it_says_so) {
    namespace fs = std::filesystem;
    const auto dir = starspeed::test_files::temp_root() / "starspeed_in_code_saves_test";
    fs::remove_all(dir);
    fs::create_directories(dir);
    std::ofstream(dir / "OLD.SAV", std::ios::binary) << "not a saved game";
    vfs::vfs files;
    games::common::campaign::start from;
    from.build_id = "in_code";
    from.data.program.conversations.clear();
    from.data.program.save_layout = 0;
    from.content = std::make_unique<code_content>();
    auto loaded = games::common::campaign::load_with(files, dir, std::move(from));
    ASSERT_TRUE(loaded) << loaded.error().message;
    auto& game = **loaded;
    EXPECT_FALSE(game.has_original_saves());
    EXPECT_TRUE(game.saved_names().empty()); // (the file is no game of this one)
    EXPECT_FALSE(game.export_original_save(dir / "NEW.SAV"));
    EXPECT_FALSE(fs::exists(dir / "NEW.SAV"));
    EXPECT_FALSE(game.import_original_save(dir / "OLD.SAV"));
}

namespace {

/// The pack the tests ship, mounted.
struct test_pack {
    vfs::vfs files;
    std::vector<vfs::file_read> reads;
    test_pack() {
        auto source =
            vfs::directory_source::open(std::string(STARSPEED_SOURCE_DIR) + "/tests/fixtures/pack");
        if (source)
            files.mount("pack", std::move(*source));
        files.log_reads(&reads);
    }
};

std::filesystem::path fresh_dir(const char* name) {
    const auto dir = starspeed::test_files::temp_root() / name;
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

} // namespace

TEST(pack_manifest, reads_what_a_game_toml_says) {
    const auto m = games::pack::read_pack_manifest(
        "id = \"my-game\"\nname = \"My game\"\napi = 1\n[program]\nsave_layout = 0\n");
    ASSERT_TRUE(m) << m.error().message;
    EXPECT_EQ(m->id, "my-game");
    EXPECT_EQ(m->name, "My game");
    EXPECT_EQ(m->runs_on, "starspeed.common");
    EXPECT_EQ(m->build_id(), "pack:my-game");
    EXPECT_NE(m->options.find("save_layout"), std::string::npos);
}

TEST(pack_manifest, refuses_what_is_missing_or_unknown) {
    for (const char* text :
         {"name = \"x\"\napi = 1\n", "id = \"x\"\napi = 1\n", "id = \"x\"\nname = \"x\"\n",
          "id = \"x\"\nname = \"x\"\napi = 2\n", "id = \"X Y\"\nname = \"x\"\napi = 1\n",
          "id = \"x\"\nname = \"x\"\napi = 1\nwho = \"me\"\n",
          "id = \"x\"\nname = \"x\"\napi = 1\nmodule = \"starspeed.other\"\n",
          "id = ", "id = 5\nname = \"x\"\napi = 1\n"})
        EXPECT_FALSE(games::pack::read_pack_manifest(text)) << text;
}

TEST(pack_manifest, a_games_own_keys_are_the_defaults_under_the_players) {
    const std::string head = "id = \"x\"\nname = \"x\"\napi = 1\n";
    const auto m = games::pack::read_pack_manifest(
        head + "[bindings]\n\"flight.heave_up\" = [\"key:w\", \"pad:dpad_up\"]\n"
               "\"flight.airplane\" = []\n\"flight.nothing\" = [\"key:n\"]\n"
               "[bindings.flight]\nspindrive = [\"key:j\"]\n");
    ASSERT_TRUE(m) << m.error().message;
    EXPECT_EQ(m->options.find("heave_up"), std::string::npos); // (no option of the game's)
    games::ui::action_registry actions;
    const auto engine_room = actions.defaults().codes("flight.engine_room");
    // (An action there is none of is told, and the others are given all the same.)
    const auto faults = games::pack::apply_pack_bindings(actions, *m);
    ASSERT_EQ(faults.size(), 1u);
    EXPECT_NE(faults[0].find("flight.nothing"), std::string::npos) << faults[0];
    using codes = std::vector<input::input_code>;
    auto keys = actions.defaults();
    EXPECT_EQ(keys.codes("flight.heave_up"), (codes{"key:w", "pad:dpad_up"}));
    EXPECT_EQ(keys.codes("flight.spindrive"), codes{"key:j"});
    EXPECT_TRUE(keys.codes("flight.airplane").empty());
    EXPECT_EQ(keys.codes("flight.engine_room"), engine_room);
    // The player's settings go over them.
    input::bindings players;
    players.set("flight.heave_up", {"key:p"});
    keys.apply_overrides(players);
    EXPECT_EQ(keys.codes("flight.heave_up"), codes{"key:p"});
    EXPECT_EQ(keys.codes("flight.spindrive"), codes{"key:j"});
    // The next game's actions have the program's own keys again.
    EXPECT_EQ(games::ui::action_registry().defaults().all(), games::ui::default_bindings().all());
    EXPECT_NE(actions.defaults().all(), games::ui::default_bindings().all());
    // The menus can always be worked and left.
    const auto greedy = games::pack::read_pack_manifest(
        head + "[bindings]\n\"ui.select\" = [\"key:x\"]\n\"ui.back\" = []\n");
    ASSERT_TRUE(greedy) << greedy.error().message;
    EXPECT_TRUE(games::pack::apply_pack_bindings(actions, *greedy).empty());
    EXPECT_EQ(actions.defaults().codes("ui.select"), (codes{"key:x", "mouse:left"}));
    EXPECT_EQ(actions.defaults().codes("ui.back"), (codes{"key:escape", "mouse:right"}));
    // What is not in the settings file's form is refused.
    for (const char* bad : {"bindings = 3\n", "[bindings]\n\"flight.fire\" = \"key:w\"\n",
                            "[bindings]\n\"flight.fire\" = [3]\n"}) {
        const auto refused = games::pack::read_pack_manifest(head + bad);
        ASSERT_FALSE(refused) << bad;
        EXPECT_NE(refused.error().message.find("bindings"), std::string::npos)
            << refused.error().message;
    }
}

TEST(pack_manifest, a_key_shared_on_purpose_is_no_clash_and_every_other_is) {
    const std::string head = "id = \"x\"\nname = \"x\"\napi = 1\n";
    const std::string keys = "[bindings]\n\"room.act\" = [\"key:tab\", \"key:up\"]\n";
    const auto clashes = [&](const std::string& shared) {
        const auto m = games::pack::read_pack_manifest(head + keys + shared);
        EXPECT_TRUE(m) << m.error().message;
        games::ui::action_registry actions;
        if (m) {
            EXPECT_EQ(m->options.find("shared_keys"), std::string::npos);
            EXPECT_TRUE(games::pack::apply_pack_bindings(actions, *m).empty());
        }
        return games::ui::binding_conflicts(actions.defaults(), actions.table(), actions.shared());
    };
    EXPECT_EQ(clashes({}).size(), 2u);
    const auto left = clashes("[shared_keys]\n\"key:tab\" = [\"room.next\", \"room.act\"]\n");
    ASSERT_EQ(left.size(), 1u);
    EXPECT_NE(left[0].find("ui.up"), std::string::npos) << left[0];
    EXPECT_EQ(clashes("[shared_keys]\n\"key:tab\" = [\"room.act\", \"ui.up\"]\n").size(), 2u);
    for (const char* bad : {"shared_keys = 3\n", "[shared_keys]\n\"key:tab\" = \"room.act\"\n",
                            "[shared_keys]\n\"key:tab\" = [\"room.act\"]\n",
                            "[shared_keys]\n\"key:tab\" = [\"room.act\", 3]\n"})
        EXPECT_FALSE(games::pack::read_pack_manifest(head + bad)) << bad;
}

TEST(pack_manifest, a_game_may_name_a_module_from_the_list_it_is_given_and_no_other) {
    const std::string_view listed[] = {"starspeed.mine"};
    const auto m = games::pack::read_pack_manifest(
        "id = \"x\"\nname = \"x\"\napi = 1\nmodule = \"starspeed.mine\"\n", listed);
    ASSERT_TRUE(m) << m.error().message;
    EXPECT_EQ(m->runs_on, "starspeed.mine");
    EXPECT_EQ(games::pack::module_of(*m), "starspeed.mine");
    // The common module is always allowed, and brings the pack module.
    const auto common = games::pack::read_pack_manifest(
        "id = \"x\"\nname = \"x\"\napi = 1\nmodule = \"starspeed.common\"\n", listed);
    ASSERT_TRUE(common) << common.error().message;
    EXPECT_EQ(games::pack::module_of(*common), "starspeed.pack");
    // A module that is not listed is refused, and the message names the file and the choices.
    for (const char* name : {"starspeed.other", "starspeed.pack", "starspeed.lightspeed", ""}) {
        const auto bad = games::pack::read_pack_manifest(
            std::string("id = \"x\"\nname = \"x\"\napi = 1\nmodule = \"") + name + "\"\n", listed);
        ASSERT_FALSE(bad) << name;
        EXPECT_NE(bad.error().message.find("game.toml:"), std::string::npos) << bad.error().message;
        EXPECT_NE(bad.error().message.find("starspeed.mine"), std::string::npos)
            << bad.error().message;
    }
    // With no list, only the common module is there.
    EXPECT_FALSE(games::pack::read_pack_manifest(
        "id = \"x\"\nname = \"x\"\napi = 1\nmodule = \"starspeed.mine\"\n"));
    EXPECT_FALSE(
        games::pack::read_pack_manifest("id = \"x\"\nname = \"x\"\napi = 1\nmodule = 3\n", listed));
}

TEST(pack_manifest, reads_the_script_and_the_mods_a_game_bundles) {
    const auto m = games::pack::read_pack_manifest(
        "id = \"x\"\nname = \"x\"\napi = 1\nscript = \"lua/game.lua\"\n"
        "mods = [\"mods/a\", \"b\"]\n[program]\nsave_layout = 0\n");
    ASSERT_TRUE(m) << m.error().message;
    EXPECT_EQ(m->script, "lua/game.lua");
    EXPECT_EQ(m->bundled_mods, (std::vector<std::string>{"mods/a", "b"}));
    EXPECT_NE(m->options.find("save_layout"), std::string::npos);
    EXPECT_EQ(m->options.find("script"), std::string::npos);
    const auto none = games::pack::read_pack_manifest("id = \"x\"\nname = \"x\"\napi = 1\n");
    ASSERT_TRUE(none);
    EXPECT_TRUE(none->script.empty());
    EXPECT_TRUE(none->bundled_mods.empty());
}

TEST(pack_manifest, refuses_a_script_or_a_bundled_mod_that_is_not_inside_the_pack) {
    const std::string head = "id = \"x\"\nname = \"x\"\napi = 1\n";
    std::string many = "mods = [";
    for (std::size_t i = 0; i <= games::pack::most_bundled_mods; ++i)
        many += "\"m" + std::to_string(i) + "\",";
    many += "]\n";
    for (const std::string& line : std::vector<std::string>{
             "script = \"../game.lua\"\n", "script = \"/game.lua\"\n", "script = \"a\\\\b.lua\"\n",
             "script = \"C:/game.lua\"\n", "script = \"game.txt\"\n", "script = \"\"\n",
             "script = 4\n", "script = \"a//b.lua\"\n", "mods = \"a\"\n", "mods = [1]\n",
             "mods = [\"../a\"]\n", "mods = [\"/a\"]\n", "mods = [\"a\", \"a\"]\n",
             "mods = [\"\"]\n", many}) {
        const auto bad = games::pack::read_pack_manifest(head + line);
        ASSERT_FALSE(bad) << line;
        EXPECT_NE(bad.error().message.find("game.toml:"), std::string::npos) << line;
    }
}

TEST(pack_manifest, stays_in_pack_accepts_only_relative_places_below_the_pack) {
    EXPECT_TRUE(games::pack::stays_in_pack("a"));
    EXPECT_TRUE(games::pack::stays_in_pack("a/b/c.lua"));
    for (const char* bad : {"", "/a", "a/", "a/../b", "..", ".", "./a", "a\\b", "c:/a", "a//b"})
        EXPECT_FALSE(games::pack::stays_in_pack(bad)) << bad;
    EXPECT_FALSE(games::pack::stays_in_pack(std::string(201, 'a')));
}

TEST(font_atlas, cuts_glyphs_from_a_picture_by_the_measures) {
    content::image atlas;
    atlas.width = 16;
    atlas.height = 8;
    atlas.pixels.assign(16 * 8, 0);
    atlas.pixels[0] = 1;          // glyph 0: top left
    atlas.pixels[8 + 7 * 16] = 1; // glyph 1: bottom row, left
    const auto font = games::pack::read_font_atlas(
        atlas,
        R"({"first_char": 65, "glyphs": 2, "cell_width": 8, "cell_height": 8, "height": 6, "descender": 2, "fixed_width": 6})");
    ASSERT_TRUE(font) << font.error().message;
    EXPECT_EQ(font->first_char, 65);
    EXPECT_EQ(font->rows(), 8);
    EXPECT_EQ(font->glyphs[0][0], 0x80);
    EXPECT_EQ(font->glyphs[0][7], 0);
    EXPECT_EQ(font->glyphs[1][7], 0x80);
    EXPECT_EQ(font->advance('A'), 6);
    EXPECT_EQ(font->detail, 1);
    // A finer font says how many of its pixels make a unit.
    const auto fine = games::pack::read_font_atlas(
        atlas,
        R"({"first_char": 65, "glyphs": 2, "cell_width": 8, "cell_height": 8, "height": 6, "fixed_width": 6, "detail": 3})");
    ASSERT_TRUE(fine) << fine.error().message;
    EXPECT_EQ(fine->detail, 3);
}

TEST(font_atlas, a_soft_font_keeps_how_much_of_each_pixel_is_ink) {
    content::image atlas;
    atlas.width = 8;
    atlas.height = 4;
    atlas.pixels.assign(8 * 4, 0);
    atlas.pixels[0] = 16; // solid
    atlas.pixels[1] = 5;  // a fifth or so
    atlas.pixels[2] = 8;  // half
    const char* const measures =
        R"({"first_char": 65, "glyphs": 1, "cell_width": 8, "cell_height": 4, "height": 4, "fixed_width": 6, "soft": 1})";
    const auto font = games::pack::read_font_atlas(atlas, measures);
    ASSERT_TRUE(font) << font.error().message;
    ASSERT_TRUE(font->soft());
    EXPECT_EQ(font->coverage[0][0], 16);
    EXPECT_EQ(font->coverage[0][1], 5);
    EXPECT_EQ(font->coverage[0][2], 8);
    EXPECT_EQ(font->coverage[0][3], 0);
    // The bits are what is at least half ink: the old routines see the same shapes, a shade
    // thinner.
    EXPECT_EQ(font->glyphs[0][0], 0xA0);
    // A font without the key keeps no shades, and reads every pixel that is not clear as ink.
    const auto hard = games::pack::read_font_atlas(
        atlas,
        R"({"first_char": 65, "glyphs": 1, "cell_width": 8, "cell_height": 4, "height": 4, "fixed_width": 6})");
    ASSERT_TRUE(hard);
    EXPECT_FALSE(hard->soft());
    EXPECT_EQ(hard->glyphs[0][0], 0xE0);
    // More than 16 is no shade.
    atlas.pixels[3] = 17;
    EXPECT_FALSE(games::pack::read_font_atlas(atlas, measures));
    atlas.pixels[3] = 0;
    EXPECT_FALSE(games::pack::read_font_atlas(
        atlas,
        R"({"first_char": 65, "glyphs": 1, "cell_width": 8, "cell_height": 4, "height": 4, "fixed_width": 6, "soft": 2})"));
}

TEST(font_atlas, refuses_measures_that_do_not_fit_the_picture) {
    content::image atlas;
    atlas.width = 16;
    atlas.height = 8;
    atlas.pixels.assign(16 * 8, 0);
    for (
        const char* measures :
        {R"({"first_char": 65, "glyphs": 3, "cell_width": 8, "cell_height": 8, "height": 6, "fixed_width": 6})",
         R"({"first_char": 65, "glyphs": 2, "cell_width": 8, "cell_height": 8, "height": 6})",
         R"({"first_char": 65, "glyphs": 2, "cell_width": 8, "cell_height": 8, "height": 9, "fixed_width": 6})",
         R"({"first_char": 65, "glyphs": 2, "cell_width": 8, "cell_height": 8, "height": 6, "fixed_width": 6, "colour": 1})",
         R"({"first_char": 65, "glyphs": 2, "cell_width": 8, "cell_height": 8, "height": 6, "fixed_width": 6, "detail": 0})",
         R"({"glyphs": 2})", "[]", "nonsense"})
        EXPECT_FALSE(games::pack::read_font_atlas(atlas, measures)) << measures;
}

namespace {

/// A picture of ink 16 in each pixel of its upper left `w` by `h`, `width` by `height` in all (a
/// soft font's atlas).
vfs::bytes soft_atlas(int width, int height, int w, int h) {
    content::image atlas;
    atlas.width = width;
    atlas.height = height;
    atlas.pixels.assign(static_cast<std::size_t>(width * height), 0);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            atlas.pixels[static_cast<std::size_t>(y * width + x)] = 16;
    const auto png = formats::encode_png(atlas);
    return png ? vfs::bytes(png->begin(), png->end()) : vfs::bytes{};
}

/// The fixture pack with the body fonts of a file that has a font, another and (maybe) a finer finish
/// of the second, each of one glyph: the finish's measures are `fine`.
std::string font_file(const std::string& fine) {
    return R"([
  {"atlas": "a.png", "first_char": 65, "glyphs": 1, "cell_width": 4, "cell_height": 4, "height": 4, "fixed_width": 3, "soft": 1},
  {"atlas": "a.png", "first_char": 65, "glyphs": 1, "cell_width": 4, "cell_height": 4, "height": 4, "fixed_width": 3, "soft": 1})" +
           (fine.empty() ? std::string() : ",\n  " + fine) + "\n]\n";
}

/// The fixture pack with fonts/body.json given, and the pictures it names.
struct pack_with_fonts {
    vfs::vfs files;
    core::result<games::pack::loaded_pack> loaded;
    explicit pack_with_fonts(const std::string& file)
        : loaded(std::unexpected(core::error{core::errc::invalid, "not loaded"})) {
        auto over = std::make_unique<vfs::memory_source>();
        over->add("fonts/body.json", file);
        over->add("fonts/a.png", soft_atlas(4, 4, 3, 3));
        over->add("fonts/f.png", soft_atlas(8, 8, 6, 6));
        auto source = vfs::directory_source::open(std::string(STARSPEED_SOURCE_DIR) +
                                                  "/tests/fixtures/pack");
        if (source)
            files.mount("pack", std::move(*source));
        files.mount("fonts", std::move(over));
        loaded = games::pack::load_pack(files, fresh_dir("starspeed_pack_fine_font_test"));
    }
};

} // namespace

TEST(pack, a_font_can_be_given_a_finer_finish_that_measures_as_it_does) {
    const std::string finish =
        R"({"atlas": "f.png", "first_char": 65, "glyphs": 1, "cell_width": 8, "cell_height": 8, "height": 8, "fixed_width": 6, "soft": 1, "detail": 2, "fine_of": 1})";
    const pack_with_fonts made(font_file(finish));
    const auto& loaded = made.loaded;
    ASSERT_TRUE(loaded) << loaded.error().message;
    const auto& font = loaded->campaign->font();
    ASSERT_TRUE(font.fine) << "the finish is kept with the font it finishes";
    EXPECT_EQ(font.fine->detail, 2);
    EXPECT_EQ(font.fine->rows(), 8);
    EXPECT_FALSE(loaded->campaign->cockpit_font().fine) << "the other font has none";
    // Without a finish nothing changes.
    const pack_with_fonts plain(font_file(""));
    ASSERT_TRUE(plain.loaded) << plain.loaded.error().message;
    EXPECT_FALSE(plain.loaded->campaign->font().fine);
}

TEST(pack, a_finer_finish_that_does_not_measure_as_its_font_does_is_refused) {
    const auto with = [](const std::string& changes) {
        std::string record =
            R"({"atlas": "f.png", "first_char": 65, "glyphs": 1, "cell_width": 8, "cell_height": 8, "height": 8, "fixed_width": 6, "soft": 1, "detail": 2, "fine_of": 1})";
        for (const auto& [from, to] : std::vector<std::pair<std::string, std::string>>{
                 {"\"height\": 8", "\"height\": 7"}, {"\"fixed_width\": 6", "\"fixed_width\": 5"},
                 {"\"detail\": 2", "\"detail\": 1"}, {"\"fine_of\": 1", "\"fine_of\": 2"},
                 {"\"soft\": 1, ", ""}})
            if (changes == from)
                record.replace(record.find(from), from.size(), to);
        return record;
    };
    for (const char* wrong : {"\"height\": 8", "\"fixed_width\": 6", "\"detail\": 2", "\"fine_of\": 1",
                              "\"soft\": 1, "}) {
        const pack_with_fonts made(font_file(with(wrong)));
        const auto& loaded = made.loaded;
        ASSERT_FALSE(loaded) << wrong;
        EXPECT_NE(loaded.error().message.find("fonts/body.json"), std::string::npos)
            << loaded.error().message;
    }
}

TEST(pack, a_game_of_files_reaches_its_chart_and_asks_for_nothing_else) {
    test_pack pack;
    ASSERT_TRUE(games::pack::holds_pack(pack.files));
    auto loaded = games::pack::load_pack(pack.files, fresh_dir("starspeed_pack_test"));
    ASSERT_TRUE(loaded) << loaded.error().message;
    EXPECT_EQ(loaded->manifest.id, "test-pack");
    const auto screen = loaded->campaign->begin_new_game(1);
    ASSERT_TRUE(screen);
    EXPECT_EQ(screen->name(), "chart");
    EXPECT_EQ(loaded->campaign->world().view<games::star_system_info>().size(), 3u);
    // Every file asked for is of the pack's own layout, found there or not found at all.
    for (const auto& read : pack.reads) {
        EXPECT_TRUE(read.origin.empty() || read.origin == "pack")
            << read.path << " was read from " << read.origin;
        const bool own =
            read.path == "game.toml" || read.path == "cues.json" ||
            read.path.rfind("content/", 0) == 0 || read.path.rfind("clusters/", 0) == 0 ||
            read.path.rfind("fonts/", 0) == 0 || read.path.rfind("pictures/", 0) == 0 ||
            read.path.rfind("layouts/", 0) == 0 || read.path.rfind("rules/", 0) == 0;
        EXPECT_TRUE(own) << "asked for " << read.path;
    }
    EXPECT_FALSE(pack.reads.empty());
}

TEST(pack, a_saved_game_names_the_pack_and_another_pack_refuses_it) {
    test_pack pack;
    const auto dir = fresh_dir("starspeed_pack_saves_test");
    auto loaded = games::pack::load_pack(pack.files, dir);
    ASSERT_TRUE(loaded) << loaded.error().message;
    ASSERT_TRUE(loaded->campaign->begin_new_game(1));
    ASSERT_TRUE(loaded->campaign->save_to(dir / "mine.json"));
    {
        std::ifstream in(dir / "mine.json");
        const std::string text((std::istreambuf_iterator<char>(in)),
                               std::istreambuf_iterator<char>());
        EXPECT_NE(text.find("pack:test-pack"), std::string::npos);
    }
    EXPECT_TRUE(loaded->campaign->load_from(dir / "mine.json"));

    // The same files under another id.
    vfs::vfs other;
    auto base =
        vfs::directory_source::open(std::string(STARSPEED_SOURCE_DIR) + "/tests/fixtures/pack");
    ASSERT_TRUE(base);
    other.mount("pack", std::move(*base));
    auto changed = std::make_unique<vfs::memory_source>();
    changed->add("game.toml", "id = \"other-pack\"\nname = \"Another\"\napi = 1\n");
    other.mount("mod:another", std::move(changed));
    auto second = games::pack::load_pack(other, dir);
    ASSERT_TRUE(second) << second.error().message;
    EXPECT_EQ(second->manifest.id, "other-pack");
    const auto refused = second->campaign->load_from(dir / "mine.json");
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("pack:test-pack"), std::string::npos);
}

TEST(pack, a_mods_words_change_the_packs_and_a_bad_file_stops_it) {
    test_pack pack;
    auto mod = std::make_unique<vfs::memory_source>();
    mod->add("content/fight_words.json", R"({"surrender": "We give up."})");
    pack.files.mount("mod:words", std::move(mod));
    auto loaded = games::pack::load_pack(pack.files, fresh_dir("starspeed_pack_words_test"));
    ASSERT_TRUE(loaded) << loaded.error().message;
    EXPECT_EQ(loaded->campaign->content_of_game().fight().surrender, "We give up.");

    test_pack bad;
    auto broken = std::make_unique<vfs::memory_source>();
    broken->add("content/fight_words.json", R"({"nothing_like_it": "x"})");
    bad.files.mount("mod:broken", std::move(broken));
    const auto result = games::pack::load_pack(bad.files, fresh_dir("starspeed_pack_bad_test"));
    ASSERT_FALSE(result);
    EXPECT_NE(result.error().message.find("mod:broken"), std::string::npos);
}

namespace {

std::string read_text(const std::string& path) {
    std::ifstream in(path);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

} // namespace

TEST(pack, the_schemas_name_the_keys_the_test_packs_files_use) {
    const std::string root = std::string(STARSPEED_SOURCE_DIR);
    const auto cluster =
        nlohmann::json::parse(read_text(root + "/docs/modding/schemas/cluster.schema.json"));
    const auto systems = cluster.at("properties").at("systems").at("items").at("properties");
    const auto file =
        nlohmann::json::parse(read_text(root + "/tests/fixtures/pack/clusters/1.json"));
    for (const auto& system : file.at("systems"))
        for (const auto& [key, value] : system.items())
            EXPECT_TRUE(systems.contains(key)) << key;
    const auto fonts =
        nlohmann::json::parse(read_text(root + "/docs/modding/schemas/fonts.schema.json"));
    const auto font_keys = fonts.at("items").at("properties");
    for (const auto& font :
         nlohmann::json::parse(read_text(root + "/tests/fixtures/pack/fonts/body.json")))
        for (const auto& [key, value] : font.items())
            EXPECT_TRUE(font_keys.contains(key)) << key;
    // And the other way: every key the readers know is in the schema.
    for (const char* key :
         {"name", "position", "species", "kind", "surveyed", "visited", "taken", "deposits"})
        EXPECT_TRUE(systems.contains(key)) << key;
    for (const char* key : {"atlas", "first_char", "glyphs", "cell_width", "cell_height", "height",
                            "descender", "spacing", "fixed_width", "widths"})
        EXPECT_TRUE(font_keys.contains(key)) << key;
    // game.toml: the keys the manifest reader knows, and the bounds of the display table.
    const auto game =
        nlohmann::json::parse(read_text(root + "/docs/modding/schemas/game.schema.json"));
    const auto game_keys = game.at("properties");
    for (const char* key : {"id", "name", "api", "module", "display", "script", "mods", "own_rules",
                            "script_instructions"})
        EXPECT_TRUE(game_keys.contains(key)) << key;
    EXPECT_EQ(game_keys.at("script_instructions").at("minimum").get<std::int64_t>(),
              games::pack::pack_manifest::fewest_script_instructions);
    const auto display = game_keys.at("display");
    EXPECT_FALSE(display.at("additionalProperties").get<bool>());
    for (const char* key : {"width", "height"}) {
        EXPECT_EQ(display.at("properties").at(key).at("minimum").get<int>(),
                  games::pack::pack_display::smallest);
        EXPECT_EQ(display.at("properties").at(key).at("maximum").get<int>(),
                  games::pack::pack_display::largest);
    }
    EXPECT_TRUE(display.at("properties").contains("truecolour"));
    EXPECT_EQ(game_keys.at("mods").at("maxItems").get<std::size_t>(),
              games::pack::most_bundled_mods);
}

TEST(pack, may_limit_the_instructions_of_a_call_into_its_scripts) {
    const std::string head = "id = \"x\"\nname = \"X\"\napi = 1\n";
    const auto none = games::pack::read_pack_manifest(head);
    ASSERT_TRUE(none) << none.error().message;
    EXPECT_EQ(none->script_instructions, 0u);
    const auto some = games::pack::read_pack_manifest(head + "script_instructions = 20_000_000\n");
    ASSERT_TRUE(some) << some.error().message;
    EXPECT_EQ(some->script_instructions, 20'000'000u);
    games::hooks::game_data data;
    ASSERT_TRUE(games::pack::apply_pack_options(data, *some));
    EXPECT_EQ(data.program.script_instructions, 20'000'000u);
    ASSERT_TRUE(games::pack::apply_pack_options(data, *none));
    EXPECT_EQ(data.program.script_instructions, 0u);
    for (const char* const wrong : {"0", "9999", "-1", "2.5", "\"many\"", "true"}) {
        const auto refused =
            games::pack::read_pack_manifest(head + "script_instructions = " + wrong + "\n");
        ASSERT_FALSE(refused) << wrong;
        EXPECT_NE(refused.error().message.find("'script_instructions' must be a whole number"),
                  std::string::npos)
            << refused.error().message;
    }
}

TEST(pack, a_picture_keeps_its_indices_so_that_one_palette_entry_changes_only_its_own_pixels) {
    // Entries 1 and 2 are the same colour, as a pack's art may have them (two parts that are one
    // colour until a game recolours one).
    content::image art;
    art.width = 4;
    art.height = 1;
    art.pixels = {0, 1, 2, 1};
    content::palette pal;
    pal.colors[0] = {0, 0, 0};
    pal.colors[1] = {250, 40, 40};
    pal.colors[2] = {250, 40, 40};
    art.pal = pal;
    const auto png = formats::encode_png(art);
    ASSERT_TRUE(png);
    test_pack pack;
    auto mod = std::make_unique<vfs::memory_source>();
    mod->add("pictures/two.png", vfs::bytes(png->begin(), png->end()));
    pack.files.mount("mod:art", std::move(mod));
    auto loaded = games::pack::load_pack(pack.files, fresh_dir("starspeed_pack_art_test"));
    ASSERT_TRUE(loaded) << loaded.error().message;
    const auto picture = loaded->campaign->content_of_game().picture("two");
    ASSERT_TRUE(picture);
    ASSERT_TRUE(picture->pal);
    EXPECT_EQ(picture->pixels, art.pixels);
    auto changed = *picture->pal;
    changed.colors[1] = {0, 255, 0};
    const auto shown = [&](const content::palette& p, int x) {
        return p.colors[picture->pixels[static_cast<std::size_t>(x)]];
    };
    EXPECT_NE(shown(changed, 1), shown(*picture->pal, 1));
    EXPECT_NE(shown(changed, 3), shown(*picture->pal, 3));
    EXPECT_EQ(shown(changed, 2),
              shown(*picture->pal, 2)); // (entry 2 was the same colour, and stays)
    EXPECT_EQ(shown(changed, 0), shown(*picture->pal, 0));
}

TEST(pack, its_options_set_the_data_a_host_gives_the_game) {
    const auto manifest = games::pack::read_pack_manifest(
        "id = \"p\"\nname = \"P\"\napi = 1\n[program]\nstock_taken_everywhere = true\n");
    ASSERT_TRUE(manifest) << manifest.error().message;
    starspeed::games::hooks::game_data
        data; // (what a host starts from: an original's layout and conversations)
    ASSERT_TRUE(games::pack::apply_pack_options(data, *manifest));
    EXPECT_EQ(data.program.save_layout, 0);
    EXPECT_TRUE(data.program.conversations.empty());
    EXPECT_TRUE(data.program.stock_taken_everywhere);
}

TEST(pack, a_cluster_with_something_a_deposit_does_not_have_is_refused) {
    test_pack pack;
    auto mod = std::make_unique<vfs::memory_source>();
    mod->add(
        "clusters/1.json",
        R"({"systems":[{"name":"A","position":[1,2,3],"deposits":[{"type":1,"colour":2},null,null,null,null,null,null,null,null,null,null]}]})");
    pack.files.mount("mod:cluster", std::move(mod));
    auto loaded = games::pack::load_pack(pack.files, fresh_dir("starspeed_pack_deposit_test"));
    ASSERT_TRUE(loaded) << loaded.error().message;
    const auto cluster = loaded->campaign->content_of_game().cluster(1);
    ASSERT_TRUE(cluster);
    EXPECT_FALSE(*cluster);
}

TEST(pack, a_cluster_with_a_number_too_large_for_64_bits_is_refused_not_wrapped) {
    // 18446744073709551615 read as a signed 64-bit number is -1, a place the position allows.
    test_pack pack;
    auto mod = std::make_unique<vfs::memory_source>();
    mod->add("clusters/1.json",
             R"({"systems":[{"name":"A","position":[18446744073709551615,2,3]}]})");
    pack.files.mount("mod:cluster", std::move(mod));
    auto loaded = games::pack::load_pack(pack.files, fresh_dir("starspeed_pack_huge_test"));
    ASSERT_TRUE(loaded) << loaded.error().message;
    const auto cluster = loaded->campaign->content_of_game().cluster(1);
    ASSERT_TRUE(cluster);
    ASSERT_FALSE(*cluster);
    EXPECT_NE(cluster->error().message.find("'position' must be three whole numbers"),
              std::string::npos)
        << cluster->error().message;
}

TEST(pack, plays_its_sounds_from_its_recordings_and_a_mod_can_replace_one) {
    vfs::vfs files;
    auto own = std::make_unique<vfs::memory_source>();
    own->add("game.toml", "id = \"loud\"\nname = \"Loud\"\napi = 1\n");
    own->add("cues.json", R"({"cues": {
        "effect.ui.confirm": {"sources": [{"recording": "audio/confirm.wav"}]},
        "music.title": {"sources": [{"recording": "audio/title.wav", "loop": true}]}}})");
    const auto wav = [](std::int16_t value) {
        const std::vector<std::int16_t> samples(4, value);
        const auto file = formats::encode_wav(samples, 1000);
        return vfs::bytes(file.begin(), file.end());
    };
    own->add("audio/confirm.wav", wav(100));
    own->add("audio/title.wav", wav(7));
    files.mount("pack", std::move(own));
    auto mod = std::make_unique<vfs::memory_source>();
    const std::string layer =
        R"({"cues": {"music.title": {"sources": [{"recording": "audio/new_title.wav"}]}}})";
    mod->add("cues.json", layer); // (read by the host from the mod's own folder, not as the pack's)
    mod->add("audio/new_title.wav", wav(9));
    files.mount("mod:louder", std::move(mod));

    games::hooks::game_data data;
    std::vector<std::string> warnings;
    ASSERT_TRUE(games::pack::read_pack_cues(files, data, warnings));
    EXPECT_TRUE(warnings.empty());
    EXPECT_EQ(data.cues.find("music.title")->sources.size(), 1u); // (the pack's own copy only)
    ASSERT_TRUE(games::common::add_mod_data(data, "cues.json", layer, &warnings));

    struct no_driver final : audio::sound_driver {
        void play(int, int) override { ++played; }
        void stop() override {}
        void tick() override {}
        int played = 0;
    } driver;
    audio::mixer mixed;
    audio::cue_player player(data.cues, driver);
    player.play_recordings(mixed, [&files](std::string_view path) { return files.read(path); });
    const auto heard = [&] {
        std::vector<std::int16_t> out(2);
        mixed.render(out, 1000);
        return out[0];
    };
    player.play("effect.ui.confirm");
    EXPECT_EQ(heard(), 100);
    player.stop();
    player.play("music.title");
    EXPECT_EQ(heard(), 9); // (the mod's recording, in front of the pack's)
    EXPECT_EQ(driver.played, 0);
}

TEST(pack, without_a_cues_file_has_no_sounds_but_takes_a_mods) {
    test_pack pack;
    games::hooks::game_data data;
    std::vector<std::string> warnings;
    ASSERT_TRUE(games::pack::read_pack_cues(pack.files, data, warnings));
    EXPECT_TRUE(data.cues.empty());
    EXPECT_TRUE(data.cues.takes_layers());
    auto broken = std::make_unique<vfs::memory_source>();
    broken->add("cues.json", R"({"cues": {"effect.x": {"sources": [{"recording": "x.txt"}]}}})");
    vfs::vfs bad;
    auto base =
        vfs::directory_source::open(std::string(STARSPEED_SOURCE_DIR) + "/tests/fixtures/pack");
    ASSERT_TRUE(base);
    bad.mount("pack", std::move(*base));
    bad.mount("mod:broken", std::move(broken)); // (a mod's copy is not the pack's)
    EXPECT_TRUE(games::pack::read_pack_cues(bad, data, warnings));
    // The pack's own copy, broken, stops it.
    vfs::vfs own;
    auto files = std::make_unique<vfs::memory_source>();
    files->add("game.toml", "id = \"p\"\nname = \"P\"\napi = 1\n");
    files->add("cues.json", R"({"cues": {"effect.x": {"sources": [{"recording": "x.txt"}]}}})");
    own.mount("pack", std::move(files));
    const auto refused = games::pack::read_pack_cues(own, data, warnings);
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("cues.json"), std::string::npos)
        << refused.error().message;
}

TEST(pack_manifest, reads_how_the_game_is_shown_and_refuses_what_is_wrong_with_it) {
    const std::string head = "id = \"x\"\nname = \"x\"\napi = 1\n";
    const auto none = games::pack::read_pack_manifest(head);
    ASSERT_TRUE(none) << none.error().message;
    ASSERT_TRUE(none->display);
    EXPECT_FALSE(none->display->own_size) << "the original games' window unless the game says";

    const auto shown = games::pack::read_pack_manifest(
        head +
        "[display]\nwidth = 1920\nheight = 1080\ntruecolour = true\n[program]\nsave_layout = 0\n");
    ASSERT_TRUE(shown) << shown.error().message;
    ASSERT_TRUE(shown->display);
    EXPECT_EQ(shown->display->width, 1920);
    EXPECT_EQ(shown->display->height, 1080);
    EXPECT_TRUE(shown->display->truecolour);
    // (The table is the launcher's, not an option of the game.)
    EXPECT_EQ(shown->options.find("display"), std::string::npos);
    EXPECT_NE(shown->options.find("save_layout"), std::string::npos);

    // What is left out is the original games' size, in true colour.
    const auto part = games::pack::read_pack_manifest(head + "[display]\nwidth = 640\n");
    ASSERT_TRUE(part) << part.error().message;
    EXPECT_EQ(part->display->width, 640);
    EXPECT_EQ(part->display->height, 200);
    EXPECT_TRUE(part->display->truecolour);
    EXPECT_TRUE(part->display->own_size);

    // Soft text is on and the window's smoothing off unless the game says.
    EXPECT_TRUE(shown->display->soft_text);
    EXPECT_FALSE(shown->display->smooth);
    const auto said = games::pack::read_pack_manifest(
        head + "[display]\nwidth = 1920\nheight = 1080\nsoft_text = false\nsmooth = true\n");
    ASSERT_TRUE(said) << said.error().message;
    EXPECT_FALSE(said->display->soft_text);
    EXPECT_TRUE(said->display->smooth);

    for (const char* bad :
         {"[display]\nsoft_text = 1\n", "[display]\nsmooth = \"yes\"\n", "display = 3\n",
          "[display]\nwidth = 159\n", "[display]\nwidth = 7681\n", "[display]\nheight = 1080.5\n",
          "[display]\nwidth = \"wide\"\n", "[display]\ntruecolour = 1\n",
          "[display]\nfullscreen = true\n"}) {
        const auto r = games::pack::read_pack_manifest(head + bad);
        ASSERT_FALSE(r) << bad;
        EXPECT_NE(r.error().message.find("display"), std::string::npos) << r.error().message;
    }
}

TEST(pack_manifest, a_game_that_says_soft_text_off_draws_its_soft_fonts_as_bits) {
    for (const bool soft : {true, false}) {
        ext::registry services;
        services.provide<games::present::presentation>(
            "starspeed.common", games::present::make_original_presentation());
        games::pack::pack_manifest manifest;
        manifest.display = games::pack::pack_display{1920, 1080, true, soft, false};
        games::pack::apply_display(services, manifest);
        const ext::service_ref<games::present::presentation> drawing(services);
        const auto made = drawing->make_renderer();
        const auto* planes = dynamic_cast<render::two_plane_renderer*>(made.get());
        ASSERT_NE(planes, nullptr);
        EXPECT_EQ(planes->soft_text(), soft);
    }
}

TEST(pack_manifest,
     a_game_that_says_truecolour_is_drawn_in_it_and_others_keep_the_presentation_they_have) {
    for (const bool truecolour : {false, true}) {
        ext::registry services;
        services.provide<games::present::presentation>(
            "starspeed.common", games::present::make_original_presentation());
        games::pack::pack_manifest manifest;
        manifest.display = games::pack::pack_display{1920, 1080, truecolour};
        games::pack::apply_display(services, manifest);
        const ext::service_ref<games::present::presentation> drawing(services);
        EXPECT_EQ(drawing->pixels_per_unit({960, 540}), truecolour ? 2 : 1);
        EXPECT_EQ(drawing->pixels_per_unit({1920, 1080}), 1);
        EXPECT_EQ(drawing->wants_gpu(), truecolour);
    }
    // Without a [display] nothing is done.
    ext::registry services;
    services.provide<games::present::presentation>("starspeed.common",
                                                   games::present::make_original_presentation());
    games::pack::apply_display(services, {});
    EXPECT_EQ(services.chain<games::present::presentation>().size(), 1u);
}

// (What asks the presentation leaves the pictures in full colour where it says so; what draws asks
// the renderer.)
TEST(pack_manifest, a_presentation_says_full_colour_where_its_renderer_draws_it) {
    for (const bool truecolour : {false, true})
        for (const bool full_sprite : {false, true}) {
            auto source = std::make_unique<vfs::memory_source>();
            if (full_sprite) {
                std::vector<std::uint8_t> png(26);
                png[25] = 6; // (an RGBA picture's kind, where its header has it)
                source->add("sprites/warden.json", R"({"sheet": "warden.png"})");
                source->add("sprites/warden.png", png);
            }
            vfs::vfs files;
            files.mount("pack", std::move(source));
            ext::registry services;
            services.provide<games::present::presentation>(
                "starspeed.common", games::present::make_original_presentation());
            games::pack::pack_manifest manifest;
            manifest.display = games::pack::pack_display{640, 360, truecolour};
            games::pack::apply_display(services, manifest, &files);
            const ext::service_ref<games::present::presentation> drawing(services);
            EXPECT_EQ(drawing->draws_full_colour(), truecolour || full_sprite);
            EXPECT_EQ(drawing->draws_full_colour(), drawing->make_renderer()->draws_full_colour());
        }
}

namespace starspeed::games::common {
void load_module(hooks::mod_host& host);
}

namespace {

/// What the launcher says when the game's data is read with a bundled mod's `species.json` laid
/// over the pack's own (empty: it was read).
std::string launcher_says_of_a_bundled_species_file(const std::string& species_json) {
    namespace fs = std::filesystem;
    const fs::path pack = test_files::temp_root() / "bundled_species";
    fs::remove_all(pack);
    fs::create_directories(pack.parent_path());
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "tests/fixtures/own_data_pack", pack,
             fs::copy_options::recursive);
    fs::create_directories(pack / "mods/extra");
    std::ofstream(pack / "mods/extra/mod.toml")
        << "id = \"extra\"\nname = \"Extra\"\nversion = \"1.0.0\"\nkind = \"data\"\napi = 1\n"
           "experimental = true\n";
    std::ofstream(pack / "mods/extra/species.json") << species_json;

    vfs::vfs files;
    files.mount("pack", std::move(*vfs::directory_source::open(pack.string())));
    const auto manifest = games::pack::read_manifest(files);
    if (!manifest)
        return manifest.error().message;
    auto host = games::host::game_host::open_pack(files, games::pack::module_of(*manifest));
    auto& data = host->data_to_set();
    std::vector<std::string> warnings;
    for (const auto& done : {games::pack::apply_pack_options(data, *manifest),
                             games::pack::read_pack_cues(files, data, warnings),
                             games::pack::read_pack_numbers(files, data),
                             games::pack::read_pack_species_fields(files, data),
                             games::pack::read_pack_systems(files, data),
                             games::pack::read_pack_game_data(files, data)})
        if (!done)
            return done.error().message;
    ext::found_mod mod;
    mod.manifest.id = "extra";
    mod.manifest.api = 1;
    mod.manifest.experimental = true;
    mod.dir = pack / "mods/extra";
    mod.by_game = true;
    ext::player_mods mods;
    mods.mods.push_back(mod);
    const games::builtin_module table[] = {{games::common_module_id, games::load_common_module},
                                           {games::pack::pack_module_id, games::pack::load_module}};
    const auto loaded = host->load_modules(table, mods);
    return loaded ? std::string() : loaded.error().message;
}

} // namespace

TEST(pack, a_bundled_mod_cannot_add_a_species_the_pack_lacks_but_may_change_one_it_has) {
    // The pack's own species are 2 and 3. A mod that the game bundles changes the fields of one
    // of them, and cannot add a ninth.
    EXPECT_EQ(launcher_says_of_a_bundled_species_file(
                  R"({"species": [{"number": 3, "hailable": false}]})"),
              "");
    const auto said = launcher_says_of_a_bundled_species_file(R"({"species": [{"number": 9}]})");
    EXPECT_NE(said.find("mod extra"), std::string::npos) << said;
    EXPECT_NE(said.find("species.json"), std::string::npos) << said;
    EXPECT_NE(said.find("a mod cannot add one yet"), std::string::npos) << said;
}
