// Colours of the cockpit, its radar and the effects of blows that a pack gives by name or as red,
// green and blue: each is drawn in an entry nothing else there is drawn in.
#include "games/common/campaign/game_data_files.h"
#include "games/common/combat/fight_effects.h"
#include "games/common/hooks/game_data.h"
#include "games/wide/pack/pack_content.h"
#include "pack_picture_files.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <set>
#include <string>
#include <utility>

namespace {

using namespace starspeed;
namespace fs = std::filesystem;

/// A pack of `files` (each a path and its text), its cockpit a palette picture drawn in the
/// entries from 60 to 191 where `painted`.
struct small_pack {
    fs::path dir;
    vfs::vfs files;
    small_pack(const std::string& name, bool painted,
               std::initializer_list<std::pair<const char*, const char*>> texts)
        : dir(test_files::temp_root() / "cockpit_colours" / name) {
        fs::remove_all(dir);
        for (const auto& [path, text] : texts) {
            fs::create_directories((dir / path).parent_path());
            std::ofstream(dir / path) << text;
        }
        if (painted) {
            fs::create_directories(dir / "pictures");
            test_files::write_palette_picture(dir / "pictures/cockpit.png", 320, 200,
                                              test_files::spread_palette(),
                                              [](int x, int) { return 60 + x % 132; });
        }
        files.mount("pack", std::move(*vfs::directory_source::open(dir)));
    }
};

constexpr const char* colours = R"({"named_colours": {"gold": [241, 201, 61]}})";
constexpr const char* layout = R"({
  "message": {"colour": "gold"}, "sight_colour": [1, 250, 3], "glare_colour": 57,
  "lights": {"colours": ["gold", 58, [9, 8, 201], 59]},
  "bars": [{"area": {"x": 1, "y": 150, "w": 9, "h": 3}, "source": "power", "full": 9,
            "colour": "gold", "back": 56, "frame": [1, 250, 3]}]})";
constexpr const char* cockpit_file = R"({"picture": "cockpit",
  "radar": {"range": [10, 20, 30], "colours": {"rings": [9, 8, 201], "friend": 55}}})";

content::rgb shown(const games::supply::content_source& of, int entry) {
    return of.colours("ships")->colors.colors[static_cast<std::size_t>(entry)];
}

} // namespace

TEST(cockpit_colours, each_is_drawn_in_one_entry_that_nothing_else_is_drawn_in) {
    const small_pack pack("entries", true,
                          {{"colours.json", colours},
                           {"layouts/cockpit.json", layout},
                           {"content/cockpit.json", cockpit_file}});
    const auto read = games::pack::read_pack_content(pack.files);
    ASSERT_TRUE(read) << read.error().message;
    const auto& made = **read;
    const auto l = made.cockpit_layout();
    ASSERT_TRUE(l);
    ASSERT_EQ(l->own.size(), 3u);
    EXPECT_EQ(shown(made, l->message.colour), (content::rgb{241, 201, 61}));
    EXPECT_EQ(l->bars[0].colour, l->message.colour);
    EXPECT_EQ((*l->lights.colours)[0], l->message.colour);
    EXPECT_EQ(shown(made, l->sight_colour), (content::rgb{1, 250, 3}));
    EXPECT_EQ(*l->bars[0].frame, l->sight_colour);
    EXPECT_EQ(made.cockpit().radar->colours.rings, (*l->lights.colours)[2]);
    EXPECT_EQ(made.cockpit().radar->colours.friendly, 55);
    EXPECT_EQ(made.cockpit().radar->colours.ship, 15);
    for (const auto& own : l->own) {
        EXPECT_GT(own.entry, 16);
        EXPECT_LT(own.entry, 55) << "not one of the picture's, nor a number the layout gives";
    }
    // (The same colour again, from a fight's effects, is in the same entry.)
    EXPECT_EQ(made.fight_entry(games::ui::own_colour({1, 250, 3})), l->sight_colour);
    EXPECT_EQ(made.fight_entry(77), 77);
}

// (The chart and the cinematic views are seen with the cockpit's colours up too, and an instrument
// whose colours the pack does not give is drawn in entries of its own.)
TEST(cockpit_colours, the_numbers_of_the_pages_over_the_cockpit_and_those_unsaid_are_not_taken) {
    const small_pack pack(
        "pages", true,
        {{"layouts/cockpit.json", R"({"sight_colour": [1, 250, 3], "glare_colour": [2, 250, 3]})"},
         {"content/cockpit.json", R"({"picture": "cockpit", "stars": {"vga_ramp": true}})"},
         {"layouts/chart.json", R"({"marks": {"course": 59, "chosen": 58}})"},
         {"layouts/cinematic.json", R"({"free": {"allowed": true}, "banner": {"outline": 57}})"}});
    const auto read = games::pack::read_pack_content(pack.files);
    ASSERT_TRUE(read) << read.error().message;
    const auto own = (*read)->cockpit_layout()->own;
    ASSERT_EQ(own.size(), 2u);
    for (const auto& one : own)
        EXPECT_TRUE(one.entry > 16 && one.entry < 36) << one.entry;
    const small_pack bare("bare", false, {{"layouts/cockpit.json", R"({"sight_colour": 3})"}});
    const auto plain = games::pack::read_pack_content(bare.files);
    ASSERT_TRUE(plain) << plain.error().message;
    for (int i = 0; i < 200; ++i) {
        const int entry = (*plain)->fight_entry(games::ui::own_colour(
            {static_cast<std::uint8_t>(i), 77, static_cast<std::uint8_t>(255 - i)}));
        const bool given = std::ranges::any_of((*plain)->fight_colours(),
                                               [&](const auto& one) { return one.entry == entry; });
        EXPECT_FALSE(given && std::set<int>({73, 168, 174, 163, 164, 165}).contains(entry))
            << entry;
    }
}

TEST(cockpit_colours, a_pack_that_gives_only_numbers_changes_no_entry) {
    const small_pack pack("numbers", true,
                          {{"layouts/cockpit.json", R"({"sight_colour": 57})"},
                           {"content/cockpit.json", R"({"picture": "cockpit"})"}});
    const auto read = games::pack::read_pack_content(pack.files);
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_TRUE((*read)->cockpit_layout()->own.empty());
    EXPECT_EQ((*read)->colours("ships")->colors.colors, test_files::spread_palette().colors);
}

TEST(cockpit_colours, a_name_the_pack_has_not_is_refused_naming_it) {
    const small_pack pack(
        "unknown", false,
        {{"colours.json", colours}, {"layouts/cockpit.json", R"({"sight_colour": "silver"})"}});
    const auto read = games::pack::read_pack_content(pack.files);
    ASSERT_FALSE(read);
    EXPECT_NE(read.error().message.find("silver"), std::string::npos) << read.error().message;
}

TEST(cockpit_colours, what_a_blow_shows_takes_them_and_each_is_put_in_its_entry) {
    games::hooks::game_data data;
    const games::ui::colour_names names{{"gold", {241, 201, 61}}};
    const auto added = games::common::add_game_data(
        data, "rules/fight_effects.json",
        R"({"dealt": {"bolt": {"hull": {"colours": ["gold", 7, [1, 2, 3]], "life": 5}}},
            "viewport": {"damage_per_mark": 5, "flash_colour": "gold"},
            "destroyed": [{"life": 9, "sparks": {"colours": ["gold"], "count": 1, "speed": 1,
                                                  "frames": 2}}]})",
        &names);
    ASSERT_TRUE(added) << added.error().message;
    games::combat::replace_colours(data.fight_effects, [](int colour) {
        return games::ui::is_own_colour(colour) ? games::ui::rgb_of_own(colour).r : colour;
    });
    EXPECT_EQ(data.fight_effects.dealt[0][0].colours, (std::vector<int>{241, 7, 1}));
    EXPECT_EQ(data.fight_effects.viewport.flash_colour, 241);
    EXPECT_EQ(data.fight_effects.destroyed[0].spark_colours, std::vector<int>{241});
}
