// The instruments of The Long Ebb's fight cockpit, flown through the game as a player has it: the
// panel's lights show each socket of the tug and its bars the tug's power, drive, screens, plating
// and craft as they change; the target's display and the view of a craft that has been launched are
// drawn with the meshes of the ships they show. Set EBB_COCKPIT_SHOTS to a folder to have the
// pictures the tests look at written there (960 x 540).
#include "content/content.h"
#include "formats/modern/png.h"
#include "formats/modern/png_read.h"
#include "games/common/campaign/campaign.h"
#include "games/common/combat/ship_model.h"
#include "games/common/replay.h"
#include "games/common/screens/cockpit_compositor.h"
#include "games/common/screens/cockpit_instruments.h"
#include "games/common/screens/cockpit_layout_json.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

/// The game started to a new game on its chart, and fights opened from it.
struct cockpit_game {
    explicit cockpit_game(const char* saves) : run(fresh_dir(saves)) {}

    /// Starts the game, takes the first talk to its end, and leaves the chart on top.
    ::testing::AssertionResult begin() {
        if (auto ok = run.start(); !ok)
            return ok;
        walk = std::make_unique<games::headless_run>(*run.session);
        if (!through_the_title(*walk))
            return ::testing::AssertionFailure() << "the title does not end";
        if (!press(*walk, "key:return") || walk->screen_name() != "talk" ||
            !leave_the_talk(*walk, *run.session) || walk->screen_name() != "chart")
            return ::testing::AssertionFailure() << "a new game does not open the chart";
        return ::testing::AssertionSuccess();
    }

    /// Opens a fight against `species` at `level` and runs `ticks` of it; null if it does not open.
    games::screens::combat_screen* fight(int species, int level, int ticks) {
        auto screen = run.game->make_combat(species, level, false);
        auto* const combat = dynamic_cast<games::screens::combat_screen*>(screen.get());
        if (!combat)
            return nullptr;
        run.session->screens().push(std::move(screen));
        walk->run_ticks(static_cast<std::uint64_t>(ticks));
        return combat;
    }

    /// The tug as the fight holds it, to be changed as a fight would change it.
    static games::combat::ship_model& tug(games::screens::combat_screen& screen) {
        return const_cast<games::combat::ship_model&>(screen.ship_model());
    }
    /// The fight's world, to be changed as a fight would change it.
    static games::combat::wide::wide_world& world_of(games::screens::combat_screen& screen) {
        return wide_world_of(screen);
    }
    /// The number of a game's item.
    int item(const char* id) const { return run.host->data().items->find(id); }

    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;
};

/// A colour of the picture.
struct rgb {
    int r = 0, g = 0, b = 0;
    bool operator==(const rgb&) const = default;
};

/// The game's palette: the colour of each entry, as the pictures show it.
std::vector<rgb> palette() {
    std::vector<rgb> out;
    for (const auto& c : json_of("tools/palette.json").at("colours"))
        out.push_back({c[0].get<int>(), c[1].get<int>(), c[2].get<int>()});
    return out;
}

/// The colour of a pixel of the picture shown (two to a unit of the 960 x 540 space).
rgb at(const content::image& picture, int x, int y) {
    const auto* const p =
        &picture.pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(picture.width) +
                         static_cast<std::size_t>(x)) *
                        4];
    return {p[0], p[1], p[2]};
}

/// How many pixels of the part of the space (x, y, w, h in units) are exactly `colour`.
int count_of(const content::image& picture, int x, int y, int w, int h, const rgb& colour) {
    int found = 0;
    for (int j = 2 * y; j < 2 * (y + h); ++j)
        for (int i = 2 * x; i < 2 * (x + w); ++i)
            found += at(picture, i, j) == colour;
    return found;
}

/// The places of the cockpit's record that the tests read.
struct places {
    json lights = json_of("content/cockpit.json").at("lights");
    json layout = json_of("layouts/cockpit.json");
    std::vector<rgb> colours = palette();

    /// The colour the light of socket number `index` (bay by bay) shows in the middle.
    rgb light(const content::image& picture, int index) const {
        const auto& l = lights.at(static_cast<std::size_t>(index));
        return at(picture, 2 * (l.at("x").get<int>() + l.at("width").get<int>() / 2),
                  2 * (l.at("y").get<int>() + l.at("height").get<int>() / 2));
    }
    /// The colour of palette entry `entry`.
    rgb entry(int number) const { return colours.at(static_cast<std::size_t>(number)); }
    /// The palette entries of a light that holds nothing, one that is fitted and does not work, one
    /// that works and one that was hit.
    std::array<int, 4> light_entries() const {
        const auto& c = layout.at("lights").at("colours");
        return {c[0].get<int>(), c[1].get<int>(), c[2].get<int>(), c[3].get<int>()};
    }
    /// Whether the picture is where the layout puts it: a frame's corners are where its first bar's
    /// are. (A hit or a bump shakes the picture for a while, which moves every light and bar.)
    bool unshaken(const content::image& picture) const {
        const auto& bar = layout.at("bars").at(0);
        const auto& a = bar.at("area");
        const auto frame = entry(bar.at("frame").get<int>());
        const int x = 2 * a.at("x").get<int>(), y = 2 * a.at("y").get<int>();
        const int right = 2 * (a.at("x").get<int>() + a.at("w").get<int>()) - 1,
                  bottom = 2 * (a.at("y").get<int>() + a.at("h").get<int>()) - 1;
        return at(picture, x, y) == frame && at(picture, right, bottom) == frame &&
               at(picture, x, bottom) == frame && at(picture, right, y) == frame;
    }
    /// Whether bar `index` stands upright (it grows up) or lies across.
    bool upright(std::size_t index) const {
        return layout.at("bars").at(index).value("grows", std::string("right")) == "up";
    }
    /// How long bar `index` is for a reading: the reading's share of its inside along the way it
    /// grows.
    int expected_length(std::size_t index, int reading) const {
        const auto& bar = layout.at("bars").at(index);
        const int length = bar.at("area").at(upright(index) ? "h" : "w").get<int>() - 2;
        const int full = bar.at("full").get<int>();
        return reading <= 0 ? 0 : reading >= full ? length : std::max(1, length * reading / full);
    }
    /// How many units of bar `index` are lit (its colour; a bar's inside is its area less a frame).
    int lit(const content::image& picture, std::size_t index) const {
        const auto& bar = layout.at("bars").at(index);
        const auto& a = bar.at("area");
        const int border = bar.contains("frame") ? 1 : 0;
        const int x = a.at("x").get<int>() + border, y = a.at("y").get<int>() + border;
        const int w = a.at("w").get<int>() - 2 * border, h = a.at("h").get<int>() - 2 * border;
        // (A unit is two pixels each way: the pixels of the colour are four to a unit.)
        const int pixels = count_of(picture, x, y, w, h, entry(bar.at("colour").get<int>()));
        return pixels / 4 / (upright(index) ? w : h);
    }
    /// How many units of the frames of `sheet` cut at each of `cuts` and laid over each other
    /// (entry 0 shows what is under it) are not what the picture shows with the frame's corner at
    /// `corner`: none, where the picture is those frames.
    int unlike(const content::image& picture, const content::image& sheet,
               const std::vector<games::screens::cockpit_point>& cuts,
               const games::screens::cockpit_point& corner, int w, int h) const {
        int wrong = 0;
        for (int j = 0; j < h; ++j)
            for (int i = 0; i < w; ++i) {
                int laid = 0;
                for (const auto& cut : cuts) {
                    const int value = sheet.pixels[static_cast<std::size_t>(cut.y + j) *
                                                       static_cast<std::size_t>(sheet.width) +
                                                   static_cast<std::size_t>(cut.x + i)];
                    laid = value ? value : laid;
                }
                if (laid && at(picture, 2 * (corner.x + i), 2 * (corner.y + j)) != entry(laid))
                    ++wrong;
            }
        return wrong;
    }
};

/// A picture of the game's, as its entries of the palette.
content::image entries_of(const char* file) {
    const auto bytes = text_of(file);
    auto picture =
        formats::decode_png({reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()});
    EXPECT_TRUE(picture) << file;
    return picture ? *picture : content::image{};
}

/// Writes the picture now, halved to 960 x 540, to `name` in the folder EBB_COCKPIT_SHOTS (nothing
/// when it is not set).
void shoot(const content::image& picture, const std::string& name) {
    const char* const folder = std::getenv("EBB_COCKPIT_SHOTS");
    if (!folder || picture.format != content::pixel_format::rgba8 || picture.width != 1920)
        return;
    content::image small;
    small.width = 960, small.height = 540;
    small.format = content::pixel_format::rgba8;
    small.pixels.resize(960 * 540 * 4);
    for (int y = 0; y < 540; ++y)
        for (int x = 0; x < 960; ++x)
            for (int c = 0; c < 4; ++c) {
                int sum = 0;
                for (int j = 0; j < 2; ++j)
                    for (int i = 0; i < 2; ++i)
                        sum += picture.pixels[(static_cast<std::size_t>(2 * y + j) * 1920 +
                                               static_cast<std::size_t>(2 * x + i)) *
                                                  4 +
                                              static_cast<std::size_t>(c)];
                small.pixels[(static_cast<std::size_t>(y) * 960 + static_cast<std::size_t>(x)) * 4 +
                             static_cast<std::size_t>(c)] = static_cast<std::uint8_t>(sum / 4);
            }
    std::filesystem::create_directories(folder);
    if (const auto png = formats::encode_png(small))
        std::ofstream(std::filesystem::path(folder) / name, std::ios::binary)
            .write(reinterpret_cast<const char*>(png->data()),
                   static_cast<std::streamsize>(png->size()));
}

/// The prefix of the colours the models of a fleet's ships are made of.
const char* fleet_prefix(int species) {
    return species == 2 ? "vellid_" : species == 3 ? "orrow_" : "sesh_";
}

/// How much of each colour a colour is (so that a shaded colour is the same as a lit one).
using chroma = std::array<double, 3>;
chroma chroma_of(const rgb& c) {
    const double sum = std::max(1, c.r + c.g + c.b);
    return {c.r / sum, c.g / sum, c.b / sum};
}

/// The colours the ships of a fleet are made of (their models' flat colours).
std::vector<chroma> fleet_chromas(const char* prefix) {
    std::vector<chroma> out;
    for (const auto& [name, value] : json_of("tools/ships_colours.json").at("colours").items()) {
        if (name.rfind(prefix, 0) != 0)
            continue;
        const auto text = value.get<std::string>();
        out.push_back(chroma_of({std::stoi(text.substr(1, 2), nullptr, 16),
                                 std::stoi(text.substr(3, 2), nullptr, 16),
                                 std::stoi(text.substr(5, 2), nullptr, 16)}));
    }
    return out;
}

/// How many lit pixels of a part of the picture are of a colour of a fleet's (shaded or not), and
/// how many of the other fleets' colours that are not the fleet's.
struct fleet_pixels {
    int own = 0, strange = 0;
};
fleet_pixels fleet_pixels_in(const content::image& picture, int left, int top, int right,
                             int bottom, int species) {
    const auto own = fleet_chromas(fleet_prefix(species));
    std::vector<chroma> others;
    for (const int other : {2, 3, 4})
        if (other != species)
            for (const auto& c : fleet_chromas(fleet_prefix(other)))
                others.push_back(c);
    const auto near = [](const chroma& a, const std::vector<chroma>& list) {
        return std::ranges::any_of(list, [&](const chroma& b) {
            return std::abs(a[0] - b[0]) + std::abs(a[1] - b[1]) + std::abs(a[2] - b[2]) < 0.08;
        });
    };
    // (The sky's own colours, which the stars and the dust are drawn in, are not a ship's.)
    std::vector<rgb> stars;
    for (const auto& c : json_of("layouts/cockpit.json").at("sky").at("rgb"))
        stars.push_back({c[0].get<int>(), c[1].get<int>(), c[2].get<int>()});
    fleet_pixels out;
    for (int y = top; y < bottom; ++y)
        for (int x = left; x < right; ++x) {
            const auto c = at(picture, x, y);
            if (c.r + c.g + c.b < 120)
                continue; // (dark: the black of the display, the sky)
            if (std::ranges::find(stars, c) != stars.end())
                continue;
            const auto shade = chroma_of(c);
            if (near(shade, own))
                ++out.own;
            else if (near(shade, others))
                ++out.strange;
        }
    return out;
}

} // namespace

TEST(long_ebb_cockpit, a_lights_colour_follows_its_socket_as_the_ship_changes) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_cockpit_lights");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(3, 1, 30);
    ASSERT_NE(screen, nullptr);
    const places p;
    const auto entries = p.light_entries();
    const rgb empty = p.entry(entries[0]), dim = p.entry(entries[1]), working = p.entry(entries[2]),
              hit = p.entry(entries[3]);
    ASSERT_EQ(p.lights.size(), 28u) << "a light for each socket of the tug's five bays";
    EXPECT_EQ(std::set<int>(entries.begin(), entries.end()).size(), 4u);
    const auto shown = [&](int light) {
        game.walk->run_ticks(6);
        return p.light(game.walk->picture(), light);
    };
    auto& bays = *cockpit_game::tug(*screen).declared();
    // The tug starts with six of the drive's eight sockets fitted, all of them working.
    EXPECT_EQ(shown(0), working);
    EXPECT_EQ(shown(5), working);
    EXPECT_EQ(shown(6), empty) << "the drive's seventh socket holds nothing";
    EXPECT_EQ(shown(7), empty);
    // A part is lost from the first socket: its light is the colour of nothing.
    bays.bays[0][0].part = -1;
    bays.refresh();
    EXPECT_EQ(shown(0), empty);
    EXPECT_EQ(shown(1), working) << "the others are as they were";
    // A part is knocked out of the second: the colour of a hit.
    bays.bays[0][1].part = -1;
    bays.bays[0][1].hit = true;
    bays.refresh();
    EXPECT_EQ(shown(1), hit);
    // A part is fitted and does not work: the dim colour.
    bays.bays[0][2].working = false;
    EXPECT_EQ(shown(2), dim);
    // A light of another bay follows its own socket (the lance's first is the ninth light).
    EXPECT_EQ(shown(8), working);
    bays.bays[1][0].part = -1;
    bays.refresh();
    EXPECT_EQ(shown(8), empty);
    EXPECT_EQ(shown(9), working);
    // The last light is the eyes' last socket.
    EXPECT_EQ(shown(27), working);
    bays.bays[4][3].part = -1;
    bays.bays[4][3].hit = true;
    bays.refresh();
    EXPECT_EQ(shown(27), hit);
    shoot(game.walk->picture(), "lights_changed.png");
}

TEST(long_ebb_cockpit, each_bar_is_as_long_as_the_tugs_reading_of_it) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_cockpit_bars");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(3, 1, 30);
    ASSERT_NE(screen, nullptr);
    const places p;
    const auto& bars = p.layout.at("bars");
    ASSERT_EQ(bars.size(), 8u) << "power, drive, two screens, plating and three kinds of craft";
    auto& ship = cockpit_game::tug(*screen);
    auto& declared = *ship.declared();
    const auto expected = [&](std::size_t index, int reading) {
        return p.expected_length(index, reading);
    };
    const auto lengths = [&] {
        game.walk->run_ticks(6);
        std::vector<int> out;
        for (std::size_t i = 0; i < bars.size(); ++i)
            out.push_back(p.lit(game.walk->picture(), i));
        return out;
    };
    const auto plating = static_cast<std::size_t>(game.item("plating")),
               gnat = static_cast<std::size_t>(game.item("gnat")),
               hornet = static_cast<std::size_t>(game.item("hornet")),
               maul = static_cast<std::size_t>(game.item("maul"));
    // The tug as the game gives it: three cells of the four, three coils and three bells, both
    // screens in full, six plates, four gnats, a hornet and a maul.
    EXPECT_EQ(declared.spares[plating], 6);
    EXPECT_EQ(declared.spares[gnat], 4);
    EXPECT_EQ(declared.spares[hornet], 1);
    const auto first = lengths();
    EXPECT_EQ(first,
              (std::vector<int>{expected(0, 72), expected(1, 3), expected(2, 4), expected(3, 4),
                                expected(4, 6), expected(5, 4), expected(6, 1), expected(7, 1)}));
    // A cell is lost: the power bar shortens. A fore screen is lost: the fore bar halves while the
    // aft one stays.
    declared.bays[3][0].part = -1;
    declared.bays[2][0].part = -1;
    declared.refresh();
    auto after = lengths();
    EXPECT_EQ(after[0], expected(0, 48));
    EXPECT_LT(after[0], first[0]);
    EXPECT_EQ(after[2], expected(2, 2));
    EXPECT_LT(after[2], first[2]);
    EXPECT_EQ(after[3], first[3]);
    // The drive: a coil lost.
    declared.bays[0][0].part = -1;
    declared.refresh();
    after = lengths();
    EXPECT_EQ(after[1], expected(1, 2));
    // The plates are spent, and craft are taken aboard and spent.
    ship.add_spare(static_cast<int>(plating), -4);
    ship.add_spare(static_cast<int>(hornet), 3);
    ship.add_spare(static_cast<int>(maul), -1);
    after = lengths();
    EXPECT_EQ(after[4], expected(4, 2));
    EXPECT_EQ(after[6], expected(6, 4));
    EXPECT_EQ(after[7], 0) << "none of a kind aboard: an empty bar";
    EXPECT_EQ(after[5], first[5]);
    shoot(game.walk->picture(), "bars_changed.png");
}

TEST(long_ebb_cockpit, the_target_display_shows_the_mesh_of_the_ship_it_follows) {
    SKIP_WITHOUT_LARGE_FILES();
    // The kites, the hammer's fleet and the skiffs, each in its own colours.
    for (const int species : {2, 3, 4}) {
        cockpit_game game("starspeed_long_ebb_cockpit_display");
        ASSERT_TRUE(game.begin());
        auto* const screen = game.fight(species, 1, 40);
        ASSERT_NE(screen, nullptr) << species;
        ASSERT_GE(screen->target(), 0) << "a ship of the fleet is the target";
        const auto d = json_of("layouts/cockpit.json").at("display");
        const int x = 2 * d.at("x").get<int>(), y = 2 * d.at("y").get<int>(),
                  w = 2 * d.at("w").get<int>(), h = 2 * d.at("h").get<int>();
        const auto& picture = game.walk->picture();
        const auto found = fleet_pixels_in(picture, x, y, x + w, y + h, species);
        EXPECT_GT(found.own, 150) << "the display has the colours of fleet " << species;
        EXPECT_LT(found.strange, found.own / 8 + 1) << "and not those of another's";
        shoot(picture, "display_" + std::to_string(species) + ".png");
        // The fleet is gone: the display is empty again.
        auto& world = cockpit_game::world_of(*screen);
        for (int i = world.count - 1; i >= 2; --i)
            if (world.bodies[static_cast<std::size_t>(i)].category == 5 &&
                world.bodies[static_cast<std::size_t>(i)].owner == species)
                world.remove(i);
        game.walk->run_ticks(30);
        const auto gone = fleet_pixels_in(game.walk->picture(), x, y, x + w, y + h, species);
        EXPECT_LT(gone.own, 20) << "no ship, no mesh in the display";
    }
}

TEST(long_ebb_cockpit, the_view_from_a_launched_craft_has_the_colours_of_the_ships_it_sees) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const int species : {2, 3, 4}) {
        cockpit_game game("starspeed_long_ebb_cockpit_craft");
        ASSERT_TRUE(game.begin());
        auto* const screen = game.fight(species, 1, 4);
        ASSERT_NE(screen, nullptr) << species;
        auto& world = cockpit_game::world_of(*screen);
        ASSERT_TRUE(press(*game.walk, "key:f"));
        game.walk->run_ticks(8);
        const int craft = world.viewpoint;
        ASSERT_GE(craft, 2) << "the launched craft is flown";
        // The tug, which the craft would see among the rest, is put out of its way.
        const auto me = screen->sim().at(craft);
        put_body(world, 0, me.x, me.y - 5000, me.z);
        world.bodies[0].speed = 0;
        const auto in_view = [&] {
            game.walk->run_ticks(
                12); // (a frame of the fight has to run for the view to be taken again)
            return fleet_pixels_in(game.walk->picture(), 150, 40, 1770, 640, species);
        };
        const auto seen = in_view();
        shoot(game.walk->picture(), "craft_" + std::to_string(species) + ".png");
        EXPECT_GT(seen.own, 300) << "the view has the colours of fleet " << species;
        EXPECT_LT(seen.strange, seen.own / 8 + 1) << "and not those of another's";
        // The fleet's ships are gone: so are their colours.
        for (int i = world.count - 1; i >= 2; --i)
            if (world.bodies[static_cast<std::size_t>(i)].category == 5 &&
                world.bodies[static_cast<std::size_t>(i)].owner == species)
                world.remove(i);
        const auto after = in_view();
        shoot(game.walk->picture(), "craft_gone_" + std::to_string(species) + ".png");
        EXPECT_LT(after.own * 10, seen.own) << "hardly any of them with no ship to see";
    }
}

namespace {

/// How many lights show each of the four states, or how many sockets of the ship are in each.
struct light_counts {
    int empty = 0, dim = 0, working = 0, hit = 0;
    bool operator==(const light_counts&) const = default;
};
light_counts lights_shown(const places& p, const content::image& picture) {
    const auto entries = p.light_entries();
    light_counts out;
    for (std::size_t i = 0; i < p.lights.size(); ++i) {
        const auto c = p.light(picture, static_cast<int>(i));
        out.empty += c == p.entry(entries[0]);
        out.dim += c == p.entry(entries[1]);
        out.working += c == p.entry(entries[2]);
        out.hit += c == p.entry(entries[3]);
    }
    return out;
}
light_counts lights_held(const games::combat::ship_model& ship) {
    light_counts out;
    for (int bay = 0; bay < ship.bay_count(); ++bay)
        for (int socket = 0; socket < ship.socket_count(bay); ++socket) {
            if (ship.was_hit(bay, socket))
                ++out.hit;
            else if (!ship.is_fitted(bay, socket))
                ++out.empty;
            else if (ship.is_working(bay, socket))
                ++out.working;
            else
                ++out.dim;
        }
    return out;
}

} // namespace

TEST(long_ebb_cockpit,
     the_pilot_flying_each_fleet_sees_the_lights_and_bars_keep_step_with_the_tug) {
    SKIP_WITHOUT_LARGE_FILES();
    struct fleet {
        int species, level;
    };
    for (const auto& f : {fleet{2, 1}, fleet{3, 0}, fleet{3, 1}, fleet{4, 0}, fleet{4, 1}}) {
        cockpit_game game("starspeed_long_ebb_cockpit_pilot");
        ASSERT_TRUE(game.begin());
        game.run.host->random().seed(7);
        auto screen = game.run.game->make_combat(f.species, f.level, false);
        auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
        ASSERT_NE(cockpit, nullptr);
        const auto watching = cockpit->watch();
        game.run.session->screens().push(std::move(screen));
        const places p;
        const std::string name = "pilot_" + std::to_string(f.species) + std::to_string(f.level);
        int checks = 0, wrong = 0, last_change = 0;
        light_counts last_held = lights_held(cockpit->ship_model());
        bool shot_flying = false, shot_lost = false;
        const int working_at_start = working_parts(cockpit->ship_model());
        const auto before_tick = [&](int tick) {
            if (watching.expired())
                return;
            // (The kites are never fought: a few seconds of looking at them is enough.)
            if (f.species == 2 && tick == 420)
                game.run.session->screens().pop();
            if (watching.expired())
                return;
            const auto& ship = cockpit->ship_model();
            // (A look is taken a few frames after the tug last changed: the lights are painted as
            // the fight's frames come, not between them; nor while a hit or a bump shakes the
            // picture.)
            if (const auto held = lights_held(ship); held != last_held) {
                last_held = held;
                last_change = tick;
            }
            if (tick % 30 != 10 || tick - last_change < 12)
                return;
            const auto& picture = game.walk->picture();
            if (!p.unshaken(picture))
                return;
            ++checks;
            wrong += lights_shown(p, picture) != lights_held(ship);
            // The power and drive bars are as long as the ship's rules read them.
            wrong += p.lit(picture, 0) != p.expected_length(0, ship.power_capacity());
            wrong += p.lit(picture, 1) != p.expected_length(1, ship.drive_working());
            if (!shot_flying && tick >= 400) {
                shot_flying = true;
                shoot(picture, name + "_flying.png");
            }
            if (!shot_lost && working_at_start - working_parts(ship) > 0) {
                shot_lost = true;
                shoot(picture, name + "_parts_lost.png");
            }
        };
        const auto out = fly_cockpit(*game.walk, cockpit, f.species, f.level, 7, before_tick);
        EXPECT_GT(checks, 3) << name;
        EXPECT_EQ(wrong, 0) << name << ": the lights and bars were out of step with the tug "
                            << wrong << " times in " << checks << " looks";
        if (f.species != 2)
            EXPECT_TRUE(out.won) << name;
        if (f.species == 3 && f.level == 1)
            EXPECT_GT(out.parts_lost, 0) << "the hammer's fight costs the tug parts";
        game.walk->run_ticks(240);
        if (!watching.expired())
            game.run.session->screens().pop();
    }
}

TEST(long_ebb_cockpit, nothing_the_cockpit_draws_is_in_a_colour_the_engine_animates) {
    SKIP_WITHOUT_LARGE_FILES();
    // The engine turns the four blinking entries and the five of the glow through colours every
    // frame: a picture drawn in one of them would flash.
    const auto layout = json_of("layouts/cockpit.json");
    std::set<int> animated;
    for (const auto& [name, entry] : layout.at("blink_entries").items())
        animated.insert(entry.get<int>());
    const int glow = layout.at("glow_first").get<int>();
    for (int i = 0; i < 5; ++i)
        animated.insert(glow + i);
    EXPECT_EQ(animated.size(), 9u) << "nine different entries";
    for (const int entry : animated)
        EXPECT_GE(entry, 225) << "an entry of the game's own colours (1 to 224) is animated";
    // The pictures the cockpit shows hold none of them.
    for (const char* const file : {"pictures/cockpit.png", "pictures/hornet_panel.png"}) {
        const auto bytes = text_of(file);
        const auto picture = formats::decode_png(
            {reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()});
        ASSERT_TRUE(picture) << file;
        ASSERT_EQ(picture->format, content::pixel_format::indexed8) << file;
        std::set<int> used(picture->pixels.begin(), picture->pixels.end());
        for (const int entry : animated)
            EXPECT_EQ(used.count(entry), 0u) << file << " is drawn in animated entry " << entry;
    }
    // Nor do the colours the layout paints with.
    for (const auto& colour : layout.at("lights").at("colours"))
        EXPECT_EQ(animated.count(colour.get<int>()), 0u);
    for (const auto& bar : layout.at("bars")) {
        for (const char* const key : {"colour", "back", "frame"})
            EXPECT_EQ(animated.count(bar.at(key).get<int>()), 0u) << key;
    }
}

TEST(long_ebb_cockpit, the_sky_and_the_dust_are_drawn_in_entries_nothing_else_uses) {
    SKIP_WITHOUT_LARGE_FILES();
    // The stars and the dust have palette entries of their own, past the game's own 224 colours and
    // the nine the engine animates (225 to 233), so that they cannot flash with the lights.
    const auto layout = json_of("layouts/cockpit.json");
    const auto& sky = layout.at("sky");
    EXPECT_EQ(layout.at("streak").at("sublight").get<int>(), 0) << "the sky is still at sublight";
    EXPECT_GT(sky.at("stars").get<int>(), 0);
    EXPECT_GT(layout.at("dust").at("count").get<int>(), 0);
    ASSERT_EQ(sky.at("colours").size(), sky.at("rgb").size());
    std::set<int> mine;
    for (const auto& entry : sky.at("colours"))
        mine.insert(entry.get<int>());
    for (const auto& entry : layout.at("dust").at("colours"))
        mine.insert(entry.get<int>());
    for (const int entry : mine) {
        EXPECT_GE(entry, 234) << "an entry of the game's colours or the engine's animation";
        EXPECT_LE(entry, 239) << "an entry the toolkit keeps";
    }
    for (const char* const file : {"pictures/cockpit.png", "pictures/hornet_panel.png"}) {
        const auto bytes = text_of(file);
        const auto picture = formats::decode_png(
            {reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()});
        ASSERT_TRUE(picture) << file;
        const std::set<int> used(picture->pixels.begin(), picture->pixels.end());
        for (const int entry : mine)
            EXPECT_EQ(used.count(entry), 0u) << file << " is drawn in entry " << entry;
    }
}

namespace {

/// The places a layout draws in or reads at run time, with the names to say which: the 3D view,
/// the radar, the display, the hull bar's row, the message bar, the meter, the missile crosses,
/// the slider's and the tank's columns, every bar and every dial (and its plate).
std::vector<std::pair<std::string, games::screens::cockpit_rect>>
runtime_places(const games::screens::cockpit_layout& l) {
    using games::screens::cockpit_rect;
    std::vector<std::pair<std::string, cockpit_rect>> out;
    out.push_back({"radar", l.radar});
    out.push_back({"display", l.display});
    out.push_back({"hull bar",
                   {l.hull_bar.clear_from, l.hull_bar.y,
                    l.hull_bar.clear_to - l.hull_bar.clear_from + 1, 1}});
    out.push_back({"message", l.message.clear});
    out.push_back({"meter", l.meter});
    out.push_back({"crosses", l.crosses});
    out.push_back(
        {"slider", {l.slider.x, l.slider.top, l.slider.w, l.slider.max_y - l.slider.top}});
    out.push_back({"fuel", {l.fuel.x, l.slider.top, l.fuel.w, l.fuel.max_y - l.slider.top}});
    for (int i = 0; i < l.bar_count; ++i)
        out.push_back({"bar " + std::to_string(i), l.bars[static_cast<std::size_t>(i)].area});
    for (int i = 0; i < l.dial_count; ++i) {
        const auto& d = l.dials[static_cast<std::size_t>(i)];
        out.push_back({"dial " + std::to_string(i), {d.at.x, d.at.y, d.frame_w, d.frame_h}});
        if (d.plate.has)
            out.push_back({"dial " + std::to_string(i) + "'s plate",
                           {d.plate.at.x, d.plate.at.y, d.plate.w, d.plate.h}});
    }
    return out;
}

/// What is wrong with the places of a layout: one outside the space, in the 3D view, or over
/// another.
std::vector<std::string> place_problems(const games::screens::cockpit_layout& l) {
    const auto apart = [](const games::screens::cockpit_rect& a,
                          const games::screens::cockpit_rect& b) {
        return a.x >= b.x + b.w || b.x >= a.x + a.w || a.y >= b.y + b.h || b.y >= a.y + a.h;
    };
    std::vector<std::string> problems;
    const auto places = runtime_places(l);
    for (std::size_t i = 0; i < places.size(); ++i) {
        const auto& [name, r] = places[i];
        if (r.x < 0 || r.y < 0 || r.x + r.w > l.space.width || r.y + r.h > l.space.height)
            problems.push_back(name + " is outside the space");
        if (!apart(r, l.window))
            problems.push_back(name + " is in the view");
        for (std::size_t j = 0; j < i; ++j)
            if (!apart(r, places[j].second))
                problems.push_back(name + " overlaps " + places[j].first);
    }
    return problems;
}

} // namespace

TEST(long_ebb_cockpit,
     no_place_the_cockpit_draws_in_lies_over_another_or_the_view_in_either_layout) {
    SKIP_WITHOUT_LARGE_FILES();
    // The layout the game has, and the same console's record that the tools keep under its own
    // name: each is read as a pack's record is, and holds the same rules.
    for (const char* const path : {"layouts/cockpit.json", "tools/cockpit_next.json"}) {
        const auto read = games::screens::read_cockpit_layout(text_of(path), path);
        ASSERT_TRUE(read) << path << ": " << read.error().message;
        EXPECT_EQ(read->space.width, 960) << path;
        EXPECT_EQ(read->space.height, 540) << path;
        const auto problems = place_problems(*read);
        for (const auto& p : problems)
            ADD_FAILURE() << path << ": " << p;
    }
}

namespace {

/// The cockpit's own record and picture, composed as the panel is, with a wait of the lance and a
/// speed.
struct composed_panel {
    games::screens::cockpit_layout layout;
    content::image picture;
    std::vector<std::uint8_t> panel;
    std::array<std::uint8_t, 4> lights{};

    composed_panel() {
        const auto text = text_of("layouts/cockpit.json");
        auto read = games::screens::read_cockpit_layout(text, "layouts/cockpit.json");
        EXPECT_TRUE(read);
        layout = *read;
        const auto bytes = text_of("pictures/cockpit.png");
        auto decoded = formats::decode_png(
            {reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()});
        EXPECT_TRUE(decoded);
        picture = *decoded;
        panel = picture.pixels;
        for (std::size_t i = 0; i < 4; ++i)
            lights[i] = static_cast<std::uint8_t>(layout.lights.colours->at(i));
    }
    /// The picture composed for `readings`.
    games::screens::cockpit_compositor
    compose(const games::screens::cockpit_compositor::panel_readings& readings) const {
        games::screens::cockpit_compositor c(layout);
        c.compose_panel(panel, picture, readings, lights);
        return c;
    }
    /// How many of the meter's rows, from the top, are the dark colour right across.
    int dark_rows(games::screens::cockpit_compositor& c) const {
        const auto& m = layout.meter;
        int rows = 0;
        while (rows < m.h) {
            bool all = true;
            for (int x = 0; x < m.w; ++x)
                all = all && c.at(m.x + x, m.y + rows) == lights[0];
            if (!all)
                break;
            ++rows;
        }
        return rows;
    }
    /// The row the slider's piece starts at: the first row of its column that is not the well's
    /// black.
    int slider_row(games::screens::cockpit_compositor& c) const {
        const auto& s = layout.slider;
        for (int y = s.top; y <= s.max_y; ++y)
            if (c.at(s.x + s.w / 2, y) != 0)
                return y;
        return -1;
    }
};

} // namespace

TEST(long_ebb_cockpit, the_lances_meter_drains_in_proportion_whatever_the_guns_delay) {
    SKIP_WITHOUT_LARGE_FILES();
    const composed_panel p;
    // The lance waits 60 frames with no emitter working and 24 with three: the meter is dark at
    // the start of either wait, half dark at half of it, and lit when the lance is ready.
    ASSERT_EQ(p.layout.meter_full, 60);
    for (const int delay : {60, 48, 36, 24}) {
        auto ready = p.compose({.gun_wait = 0, .gun_delay = delay});
        EXPECT_EQ(p.dark_rows(ready), 0) << delay;
        auto fired = p.compose({.gun_wait = delay, .gun_delay = delay});
        EXPECT_EQ(p.dark_rows(fired), p.layout.meter.h) << delay;
        auto half = p.compose({.gun_wait = delay / 2, .gun_delay = delay});
        EXPECT_EQ(p.dark_rows(half), p.layout.meter.h / 2) << delay;
        auto later = p.compose({.gun_wait = delay / 4, .gun_delay = delay});
        EXPECT_EQ(p.dark_rows(later), p.layout.meter.h / 4) << delay;
    }
}

TEST(long_ebb_cockpit, the_speed_slider_stands_at_the_top_at_the_best_engines_speed) {
    SKIP_WITHOUT_LARGE_FILES();
    const composed_panel p;
    // Four cells give the tug 96 (24 each): the slider's column ends at that, as its power bar
    // does.
    ASSERT_EQ(p.layout.slider.full, 96);
    EXPECT_EQ(p.layout.slider.full, p.layout.bars.at(0).full);
    auto top = p.compose({.speed = 96});
    auto half = p.compose({.speed = 48});
    auto stopped = p.compose({.speed = 0});
    EXPECT_EQ(p.slider_row(top), p.layout.slider.top);
    EXPECT_EQ(p.slider_row(half), p.layout.slider.top + p.layout.slider.travel / 2);
    EXPECT_EQ(p.slider_row(stopped), p.layout.slider.top + p.layout.slider.travel);
}

TEST(long_ebb_cockpit,
     the_tugs_top_speed_is_twenty_four_for_each_working_cell_and_the_slider_shows_it) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_cockpit_top_speed");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(3, 1, 30);
    ASSERT_NE(screen, nullptr);
    auto& declared = *cockpit_game::tug(*screen).declared();
    // Three cells of the four, as the game gives the tug.
    EXPECT_EQ(cockpit_game::world_of(*screen).bodies[0].top_speed, 72);
    // The fourth cell, fitted and working, takes the top speed to what the slider's column ends at.
    declared.bays[3][3].part = game.item("cell_stack");
    declared.refresh();
    game.walk->run_ticks(6);
    EXPECT_EQ(cockpit_game::world_of(*screen).bodies[0].top_speed, 96);
    // A cell lost: 24 the less.
    declared.bays[3][0].part = -1;
    declared.refresh();
    game.walk->run_ticks(6);
    EXPECT_EQ(cockpit_game::world_of(*screen).bodies[0].top_speed, 72);
}

TEST(long_ebb_cockpit, the_compass_dial_works_only_while_a_star_compass_is_fitted_and_working) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_cockpit_compass");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(3, 1, 30);
    ASSERT_NE(screen, nullptr);
    auto& ship = cockpit_game::tug(*screen);
    auto& declared = *ship.declared();
    const auto read = games::screens::read_cockpit_layout(text_of("layouts/cockpit.json"),
                                                          "layouts/cockpit.json");
    ASSERT_TRUE(read) << read.error().message;
    ASSERT_GE(read->dial_count, 1);
    ASSERT_EQ(read->dials[0].item_id(), "star_compass");
    games::screens::compass_reading chosen;
    chosen.chosen = true;
    const auto fitted = [&] {
        return games::screens::dial_states(*read, &ship, 0, 0, chosen)[0].fitted;
    };
    // The tug starts with two compasses in the eyes' bay (and two range eyes).
    EXPECT_TRUE(fitted());
    const int compass = game.item("star_compass");
    int first = -1, second = -1;
    for (std::size_t s = 0; s < declared.bays[4].size(); ++s)
        if (declared.bays[4][s].part == compass)
            (first < 0 ? first : second) = static_cast<int>(s);
    ASSERT_GE(second, 0);
    // One destroyed, the other still works.
    declared.bays[4][static_cast<std::size_t>(first)].working = false;
    EXPECT_TRUE(fitted());
    // Both destroyed: the empty seat.
    declared.bays[4][static_cast<std::size_t>(second)].working = false;
    EXPECT_FALSE(fitted());
    // One taken out and put back working.
    declared.bays[4][static_cast<std::size_t>(second)].working = true;
    EXPECT_TRUE(fitted());
    // Both taken out: the same.
    declared.bays[4][static_cast<std::size_t>(first)].part = -1;
    declared.bays[4][static_cast<std::size_t>(second)].part = -1;
    declared.refresh();
    EXPECT_FALSE(fitted());
}

TEST(long_ebb_cockpit,
     the_dials_are_drawn_as_their_frames_the_compass_its_empty_seat_and_the_gauges_readings) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_cockpit_dials");
    ASSERT_TRUE(game.begin());
    const auto choose = [&](int number) {
        for (const auto e : game.run.game->world().view<games::variables>())
            game.run.game->world().get<games::variables>(e).values["chart.selected"] = number;
    };
    auto* const screen = game.fight(3, 1, 40);
    ASSERT_NE(screen, nullptr);
    const places p;
    const auto read = games::screens::read_cockpit_layout(text_of("layouts/cockpit.json"),
                                                          "layouts/cockpit.json");
    ASSERT_TRUE(read) << read.error().message;
    ASSERT_EQ(read->dial_count, 3) << "the compass, the speed and the working parts";
    const auto& compass = read->dials[0];
    const auto& speed = read->dials[1];
    const auto& integrity = read->dials[2];
    ASSERT_TRUE(compass.socket) << "the live layout has the empty seat's frame";
    ASSERT_NE(speed.face, integrity.face) << "each gauge has its own face";
    const auto compass_sheet = entries_of("pictures/compass_sheet.png");
    const auto gauge_sheet = entries_of("pictures/gauge_sheet.png");
    ASSERT_EQ(compass_sheet.format, content::pixel_format::indexed8);
    ASSERT_EQ(gauge_sheet.format, content::pixel_format::indexed8);
    using games::screens::cockpit_point;
    const auto needle_of = [](const games::screens::cockpit_dial& d, int number) {
        return cockpit_point{d.needle_cut.x + (number % d.needle_columns) * d.frame_w,
                             d.needle_cut.y + (number / d.needle_columns) * d.frame_h};
    };
    // The picture a few frames on, with nothing shaking it.
    const auto look = [&]() -> const content::image& {
        game.walk->run_ticks(6);
        for (int i = 0; i < 40 && !p.unshaken(game.walk->picture()); ++i)
            game.walk->run_ticks(3);
        EXPECT_TRUE(p.unshaken(game.walk->picture()));
        return game.walk->picture();
    };
    auto& world = cockpit_game::world_of(*screen);
    auto& ship = cockpit_game::tug(*screen);
    auto& declared = *ship.declared();

    // A fight in view, a place chosen on the chart, every instrument at work.
    for (int number = 1; number <= 7; ++number) {
        choose(number);
        if (screen->compass_reading_now().chosen)
            break;
    }
    {
        const auto& picture = look();
        const auto reading = screen->compass_reading_now();
        ASSERT_TRUE(reading.chosen);
        // (The frames compass.md names: the face, the bead, the needle, the lamp.)
        const int needle = ((reading.bearing + 512) >> 10) & 63;
        const int place = 4 + std::clamp((reading.elevation + 512) >> 10, -4, 4);
        std::vector<cockpit_point> frames{
            compass.face,
            {compass.elevation_cut.x + place * compass.frame_w, compass.elevation_cut.y},
            needle_of(compass, needle)};
        if (reading.in_sight)
            frames.push_back(*compass.pip);
        EXPECT_EQ(p.unlike(picture, compass_sheet, frames, compass.at, 64, 64), 0)
            << "the compass with a place chosen is its lit face, bead and needle " << needle;
        // The plate is lit, with the place's name on it in the plate's colour.
        const auto words = p.entry(compass.plate.colour);
        EXPECT_GT(count_of(picture, compass.plate.at.x, compass.plate.at.y, compass.plate.w,
                           compass.plate.h, words),
                  40)
            << reading.name;
        shoot(picture, "console_fight_course_chosen.png");
    }

    // No place chosen: the dark face, the needle stowed, the idle words.
    choose(0);
    {
        const auto& picture = look();
        ASSERT_FALSE(screen->compass_reading_now().chosen);
        EXPECT_EQ(p.unlike(picture, compass_sheet, {*compass.face_dim, *compass.stowed}, compass.at,
                           64, 64),
                  0);
        shoot(picture, "console_fight_no_course.png");
    }

    // The fleet gone, so that nothing knocks the tug about while the gauges are read.
    for (int i = world.count - 1; i >= 2; --i)
        if (world.bodies[static_cast<std::size_t>(i)].category == 5 &&
            world.bodies[static_cast<std::size_t>(i)].owner == 3)
            world.remove(i);
    // The fourth cell fitted: the tug's best speed is the gauge's full reading.
    declared.bays[3][3].part = game.item("cell_stack");
    declared.refresh();
    game.walk->run_ticks(6);
    ASSERT_EQ(speed.full, 96);
    ASSERT_EQ(integrity.full, 28);
    // (The cells first, then the drive: a tug with half its parts working still flies.)
    const auto every_socket = [&](auto&& change) {
        for (const std::size_t bay : {3u, 0u, 1u, 2u, 4u})
            for (auto& socket : declared.bays[bay])
                change(socket, declared.bays[bay]);
    };
    every_socket([&](auto& socket, auto& bay) {
        if (socket.part < 0)
            socket.part = bay[0].part;
    });
    declared.refresh();
    struct stage {
        const char* name;
        int speed, working;
    };
    for (const auto& s : {stage{"empty", 0, 0}, stage{"half", 54, 14}, stage{"full", 96, 28}}) {
        // Every socket is fitted with a part of its bay; the first `working` of them work.
        int count = 0;
        every_socket([&](auto& socket, auto&) { socket.working = count++ < s.working; });
        // (The tug is not thrusting, so it slows: it is given its speed again before each frame,
        // and has lost at most a little of it when the picture is taken.)
        for (int tick = 0; tick < 8; ++tick) {
            world.bodies[0].speed = s.speed;
            game.walk->run_ticks(1);
        }
        const auto& picture = game.walk->picture();
        ASSERT_TRUE(p.unshaken(picture)) << s.name;
        const int flown = screen->instruments().speed;
        EXPECT_LE(flown, s.speed) << s.name;
        EXPECT_GE(flown, s.speed - 5) << s.name;
        const int speed_needle =
            (std::clamp(flown, 0, speed.full) * 46 + speed.full) / (2 * speed.full);
        const int parts_needle = (s.working * 46 + integrity.full) / (2 * integrity.full);
        EXPECT_EQ(p.unlike(picture, gauge_sheet, {speed.face, needle_of(speed, speed_needle)},
                           speed.at, 36, 36),
                  0)
            << s.name << ": the speed's needle is frame " << speed_needle;
        EXPECT_EQ(p.unlike(picture, gauge_sheet,
                           {integrity.face, needle_of(integrity, parts_needle)}, integrity.at, 36,
                           36),
                  0)
            << s.name << ": the working parts' needle is frame " << parts_needle;
        if (std::string(s.name) == "empty") {
            EXPECT_EQ(speed_needle, 0);
            EXPECT_EQ(parts_needle, 0);
            // No part works, the star compasses among them: the empty seat, and the dark plate
            // with no words.
            EXPECT_EQ(p.unlike(picture, compass_sheet, {*compass.socket}, compass.at, 64, 64), 0);
            EXPECT_EQ(p.unlike(picture, compass_sheet, {compass.plate.cut_dim}, compass.plate.at,
                               compass.plate.w, compass.plate.h),
                      0);
        } else if (std::string(s.name) == "full") {
            EXPECT_EQ(speed_needle, 23);
            EXPECT_EQ(parts_needle, 23);
        } else {
            EXPECT_EQ(speed_needle, 12);
            EXPECT_EQ(parts_needle, 12);
        }
        shoot(picture, std::string("console_gauges_") + s.name + ".png");
    }
}

TEST(long_ebb_cockpit, the_compass_reads_the_system_chosen_on_the_chart_in_the_ships_own_frame) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_cockpit_bearing");
    ASSERT_TRUE(game.begin());
    const auto choose = [&](int number) {
        for (const auto e : game.run.game->world().view<games::variables>())
            game.run.game->world().get<games::variables>(e).values["chart.selected"] = number;
    };
    // No place is chosen: nothing is read.
    auto* const screen = game.fight(3, 1, 30);
    ASSERT_NE(screen, nullptr);
    EXPECT_FALSE(screen->compass_reading_now().chosen);
    // Two systems that are not the one the ship is at: each is read, by its name, at a bearing
    // and an elevation of the frame the ship's camera turns the world by; the readings differ
    // between systems whose bodies are in different directions.
    std::set<std::pair<int, int>> seen;
    std::set<std::string> names;
    for (int number = 1; number <= 7; ++number) {
        choose(number);
        const auto reading = screen->compass_reading_now();
        if (!reading.chosen)
            continue; // (the system the ship is at)
        EXPECT_FALSE(reading.name.empty());
        EXPECT_GE(reading.bearing, 0);
        EXPECT_LT(reading.bearing, 65536);
        EXPECT_LE(std::abs(reading.elevation), 16384);
        seen.insert({reading.bearing, reading.elevation});
        names.insert(reading.name);
    }
    EXPECT_GE(names.size(), 5u);
    EXPECT_GE(seen.size(), 2u);
    // A turn of the ship moves the bearing the opposite way: the world has not moved.
    choose(2);
    const auto before = screen->compass_reading_now();
    ASSERT_TRUE(before.chosen);
    game.walk->run_ticks(1);
    const auto after = screen->compass_reading_now();
    EXPECT_EQ(after.name, before.name);
}

TEST(long_ebb_cockpit, each_working_range_eye_lengthens_the_radars_reach_by_a_quarter) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_cockpit_range_eye");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(3, 1, 30);
    ASSERT_NE(screen, nullptr);
    auto& declared = *cockpit_game::tug(*screen).declared();
    const int eyes = 4, range_eye = game.item("range_eye");
    const auto reach = [&] {
        declared.refresh();
        game.walk->run_ticks(6);
        return std::pair{screen->ship_model().radar_reach(), screen->radar().range()};
    };
    // The starting tug has two range eyes (and two compasses) in the eyes' bay: a reach of 150
    // percent, the radar's middle level of 6400 seen to 9600.
    ASSERT_EQ(declared.bays[4].size(), static_cast<std::size_t>(eyes));
    EXPECT_EQ(reach(), (std::pair{150, 9600}));
    // One knocked out by a hit still stands in its socket but does not work: it gives nothing.
    int hit_one = -1;
    for (int i = 0; i < eyes; ++i)
        if (declared.bays[4][static_cast<std::size_t>(i)].part == range_eye && hit_one < 0)
            hit_one = i;
    ASSERT_GE(hit_one, 0);
    declared.bays[4][static_cast<std::size_t>(hit_one)].hit = true;
    declared.bays[4][static_cast<std::size_t>(hit_one)].working = false;
    EXPECT_EQ(screen->ship_model().radar_reach(), 125);
    game.walk->run_ticks(6);
    EXPECT_EQ(screen->radar().range(), 8000);
    // Taken out of its socket: the same, and with the other one gone too, the usual reach.
    declared.bays[4][static_cast<std::size_t>(hit_one)].part = -1;
    for (auto& socket : declared.bays[4])
        if (socket.part == range_eye)
            socket.part = -1;
    EXPECT_EQ(reach(), (std::pair{100, 6400}));
    // All four sockets fitted with range eyes: twice the reach.
    for (auto& socket : declared.bays[4])
        socket.part = range_eye;
    EXPECT_EQ(reach(), (std::pair{200, 12800}));
}

namespace {

/// The columns of the window (in the picture's pixels) in which any pixel is in one of `colours`,
/// as runs with at most `gap` clear columns inside one: the first and last column of each.
std::vector<std::pair<int, int>> body_runs(const content::image& picture,
                                           const games::screens::cockpit_rect& window,
                                           const std::set<std::array<int, 3>>& colours, int gap) {
    std::vector<std::pair<int, int>> runs;
    for (int x = 2 * window.x; x < 2 * (window.x + window.w); ++x) {
        bool found = false;
        for (int y = 2 * window.y; y < 2 * (window.y + window.h) && !found; ++y) {
            const auto c = at(picture, x, y);
            found = colours.count({c.r, c.g, c.b}) > 0;
        }
        if (!found)
            continue;
        if (!runs.empty() && x - runs.back().second <= gap)
            runs.back().second = x;
        else
            runs.push_back({x, x});
    }
    return runs;
}

/// The colours (as values) of the entries a picture of the pack's uses, leaving out its clear one.
std::set<std::array<int, 3>> picture_colours(const std::vector<rgb>& colours,
                                             const std::string& file) {
    std::set<std::array<int, 3>> out;
    for (const int entry : entries_of(file.c_str()).pixels)
        if (entry > 0) {
            const auto& c = colours.at(static_cast<std::size_t>(entry));
            out.insert({c.r, c.g, c.b});
        }
    return out;
}

} // namespace

TEST(long_ebb_cockpit, the_window_shows_each_systems_world_and_its_sun_on_arrival) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_cockpit_pair");
    ASSERT_TRUE(game.begin());
    const auto colours = palette();
    const auto frame = json_of("layouts/cockpit.json").at("window");
    const games::screens::cockpit_rect window{frame.at("x").get<int>(), frame.at("y").get<int>(),
                                              frame.at("w").get<int>(), frame.at("h").get<int>()};
    // (Where the world and the sun stand for a level ship at heading 0, in the window's units: the
    // world's middle, and the sun's, which is the offset to the left and level.)
    struct expect {
        const char* name;
        int world, sun;
    };
    int seen = 0, way_in = 0;
    for (const expect& e :
         {expect{"harbour", 539, 355}, expect{"margin", 391, 190}, expect{"lectern", 539, 355},
          expect{"anvil", 274, 69}, expect{"slag", 464, 278}, expect{"shepherd", 464, 278},
          expect{"lowwater", 573, 385}}) {
        entt::entity system = entt::null;
        for (const auto entity : game.run.game->world().view<games::star_system_info>()) {
            std::string name = game.run.game->world().get<games::star_system_info>(entity).name;
            std::ranges::transform(name, name.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });
            if (name == e.name)
                system = entity;
        }
        ASSERT_TRUE(system != entt::null) << e.name;
        auto screen = game.run.game->make_cockpit(system);
        auto* cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
        ASSERT_NE(cockpit, nullptr) << e.name;
        cockpit->come_out_of_drive();
        game.run.session->screens().push(std::move(screen));
        const std::string name = e.name;
        auto both = picture_colours(colours, "pictures/suns/" + name + ".png");
        const auto world_colours = picture_colours(colours, "pictures/bodies/" + name + ".png");
        both.insert(world_colours.begin(), world_colours.end());
        // Half way in (by the ticks the way in takes), and at rest.
        if (!way_in) {
            while (cockpit->coming_in() && way_in < 2000) {
                game.walk->run_ticks(1);
                ++way_in;
            }
            ASSERT_GT(way_in, 4);
            screen = game.run.game->make_cockpit(system);
            cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
            cockpit->come_out_of_drive();
            game.run.session->screens().pop();
            game.run.session->screens().push(std::move(screen));
        }
        game.walk->run_ticks(static_cast<std::uint64_t>(way_in / 2));
        shoot(game.walk->picture(), "arrival_" + name + "_middle.png");
        game.walk->run_ticks(500);
        const auto& picture = game.walk->picture();
        shoot(picture, "arrival_" + name + "_rest.png");
        const auto runs = body_runs(picture, window, both, 16);
        ASSERT_EQ(runs.size(), 2u) << e.name;
        const auto middle_of = [&](const std::pair<int, int>& run) {
            return (run.first + run.second) / 4.0 - window.x; // (in the window's units)
        };
        // The world is the wide one, to the right; the sun is to its left, the offset away (Anvil's
        // is cut by the window's edge).
        EXPECT_NEAR(middle_of(runs[1]), e.world, 8) << e.name;
        if (name != "anvil")
            EXPECT_NEAR(middle_of(runs[0]), e.sun, 8) << e.name;
        EXPECT_LT(runs[0].second - runs[0].first, runs[1].second - runs[1].first) << e.name;
        ++seen;
        game.run.session->screens().pop();
    }
    EXPECT_EQ(seen, 7);
}

namespace {

/// The box round the pixels of a part of the picture that differ between two pictures: its width
/// and height in pixels (0 and 0 where they do not differ).
struct pixel_box {
    int width = 0, height = 0, pixels = 0;
};
pixel_box changed_box(const content::image& a, const content::image& b, int left, int top,
                      int right, int bottom) {
    int x0 = right, y0 = bottom, x1 = left - 1, y1 = top - 1, count = 0;
    for (int y = top; y < bottom; ++y)
        for (int x = left; x < right; ++x) {
            if (at(a, x, y) == at(b, x, y))
                continue;
            x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y),
            ++count;
        }
    return count ? pixel_box{x1 - x0 + 1, y1 - y0 + 1, count} : pixel_box{};
}

} // namespace

TEST(long_ebb_cockpit, a_ship_in_the_view_is_drawn_as_wide_as_it_is_high_in_square_pixels) {
    SKIP_WITHOUT_LARGE_FILES();
    // One ship straight ahead, seen with the tug level and then rolled a quarter turn about its
    // line of sight: the picture of the ship turns a quarter in its plane, whatever its shape, so
    // the box round it is as high at one roll as it is wide at the other. (The box is where the
    // picture differs from the same view with the ship behind the tug; the hammers' fleet is left
    // out, its hulls being as dark as the sky.)
    const auto view = json_of("layouts/cockpit.json").at("window");
    const int left = 2 * view.at("x").get<int>(), top = 2 * view.at("y").get<int>();
    const int right = left + 2 * view.at("w").get<int>(),
              bottom = top + 2 * view.at("h").get<int>();
    for (const int species : {2, 4}) {
        cockpit_game game("starspeed_long_ebb_cockpit_shape");
        ASSERT_TRUE(game.begin());
        auto* const screen = game.fight(species, 1, 4);
        ASSERT_NE(screen, nullptr) << species;
        auto& world = cockpit_game::world_of(*screen);
        int ship = -1;
        for (int i = world.count - 1; i >= 2; --i) {
            auto& b = world.bodies[static_cast<std::size_t>(i)];
            if (b.category == 5 && b.owner == species && ship < 0)
                ship = i;
            else if (b.category == 5 || b.category == 3)
                world.remove(i);
        }
        ASSERT_GE(ship, 2) << species;
        const auto shown = [&](int roll, int ahead) {
            put_body(world, 0, 0, 0, 0);
            turn_body(world, 0, 0, 0, roll);
            world.bodies[0].speed = 0;
            put_body(world, ship, 0, ahead, 0);
            turn_body(world, ship, 0, 0, 0);
            world.bodies[static_cast<std::size_t>(ship)].speed = 0;
            game.walk->run_ticks(12);
            return game.walk->picture();
        };
        const auto level = shown(0, 3000), level_without = shown(0, -3000);
        const auto rolled = shown(0x4000, 3000), rolled_without = shown(0x4000, -3000);
        const auto flat = changed_box(level, level_without, left, top, right, bottom);
        const auto turned = changed_box(rolled, rolled_without, left, top, right, bottom);
        ASSERT_GT(flat.pixels, 500) << "the ship is drawn, species " << species;
        ASSERT_GT(turned.pixels, 500) << species;
        EXPECT_NEAR(static_cast<double>(flat.height) / turned.width, 1.0, 0.08)
            << "species " << species << ": " << flat.width << " x " << flat.height << " and "
            << turned.width << " x " << turned.height;
        EXPECT_NEAR(static_cast<double>(turned.height) / flat.width, 1.0, 0.08)
            << "species " << species;
    }
}
