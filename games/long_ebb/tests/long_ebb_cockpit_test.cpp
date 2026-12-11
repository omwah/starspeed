// The instruments of The Long Ebb's fight cockpit, flown through the game as a player has it: the
// panel's lights show each socket of the tug and its bars the tug's power, drive, screens, plating
// and craft as they change; the target's display and the view of a craft that has been launched are
// drawn with the meshes of the ships they show. Set EBB_COCKPIT_SHOTS to a folder to have the
// pictures the tests look at written there (960 x 540).
#include "content/content.h"
#include "formats/modern/gltf_read.h"
#include "formats/modern/png.h"
#include "formats/modern/png_read.h"
#include "games/common/campaign/campaign.h"
#include "games/common/combat/ship_model.h"
#include "games/common/combat/wide/contact.h"
#include "games/common/combat/wide/wide_fight.h"
#include "games/common/combat/wide/wide_math.h"
#include "games/common/flight/projection.h"
#include "games/common/present/mesh_painter.h"
#include "games/common/replay.h"
#include "games/common/screens/cockpit_compositor.h"
#include "games/common/screens/cockpit_instruments.h"
#include "games/common/screens/cockpit_layout_json.h"
#include "games/common/screens/fight_view_wide.h"
#include "games/common/screens/scenery_sun.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/common/supply/hit_boxes_json.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <numbers>
#include <set>
#include <span>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

/// How the far-off bodies of the cockpit's window are drawn in a game of these tests: as discs cut
/// from pictures (the pack with its models and bodies taken out), as first-stage models
/// (`tools/scenery_next.json`), or not at all.
/// `space` puts them in the fight's own space (the models and `scenery.bodies`, as the pack has
/// them; its rules allow four); `forbidden` asks for that and the rules are made to allow none.
/// `live` is the pack's own record as it ships: its worlds and suns in the fight's sky, at their
/// true size and distance; `flat` is the same with the sky taken out, the worlds and suns then
/// bodies of the fight's space at the distances they look from (and with the pack's masses).
enum class bodies { discs, models, none, space, forbidden, live, flat };

/// The pack's cockpit record, with its bodies drawn as `how` and then `change` made to it.
std::string cockpit_record(bodies how, const std::function<void(json&)>& change) {
    auto record = json_of("content/cockpit.json");
    if (how == bodies::live || how == bodies::flat) {
        if (how == bodies::flat)
            record.at("scenery").erase("sky");
        if (change)
            change(record);
        return record.dump();
    }
    if (record.contains("scenery")) {
        record.at("scenery").erase("sky");
        record.at("scenery").erase("models");
        record.at("scenery").erase("second");
        record.at("scenery").erase("bodies");
    }
    if (how == bodies::none)
        record.erase("scenery");
    else if (how != bodies::discs) {
        const auto staged = json_of("tools/scenery_next.json").at("scenery");
        record.at("scenery")["models"] = staged.at("models");
        record.at("scenery")["second"] = staged.at("second");
    }
    if (how == bodies::space || how == bodies::forbidden)
        record.at("scenery")["bodies"] = {{"world_distance", 25000}, {"sun_distance", 1000000}};
    if (change)
        change(record);
    return record.dump();
}

/// The game started to a new game on its chart, and fights opened from it.
struct cockpit_game {
    /// A game whose cockpit record has its bodies as `how` and is then changed by `change`.
    explicit cockpit_game(const char* saves, bodies how = bodies::discs,
                          const std::function<void(json&)>& change = {})
        : run(fresh_dir(saves)) {
        {
            auto record = std::make_unique<vfs::memory_source>();
            record->add("content/cockpit.json", cockpit_record(how, change));
            run.files.mount("bodies", std::move(record));
        }
    }

    /// Starts the game, takes the first talk to its end, and leaves the chart on top.
    ::testing::AssertionResult begin() {
        if (auto ok = run.start(); !ok)
            return ok;
        walk = std::make_unique<games::headless_run>(*run.session);
        if (!through_the_title(*walk))
            return ::testing::AssertionFailure() << "the title does not end";
        if (!press(*walk, "key:return") || walk->screen_name() != "talk" ||
            !leave_the_first_talk(*walk, *run.session, *run.game))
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

/// Writes the picture now, whole (1920 x 1080), as `shoot` does.
void shoot_full(const content::image& picture, const std::string& name) {
    const char* const folder = std::getenv("EBB_COCKPIT_SHOTS");
    if (!folder || picture.format != content::pixel_format::rgba8)
        return;
    std::filesystem::create_directories(folder);
    if (const auto png = formats::encode_png(picture))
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
    // The last four lights are the eyes' sockets: the Ebb clock is in the third.
    EXPECT_EQ(shown(27), empty) << "the wingman's socket holds nothing";
    EXPECT_EQ(shown(26), working);
    bays.bays[4][2].part = -1;
    bays.bays[4][2].hit = true;
    bays.refresh();
    EXPECT_EQ(shown(26), hit);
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
    // The tug as the game gives it: two cells of the four, three coils and three bells, both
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
    EXPECT_EQ(after[0], expected(0, 36));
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
        // (Balance tests run at the old speed until the fast setting is rebalanced.)
        at_a_ship_speed_of_100(game.run);
        ASSERT_TRUE(game.begin());
        // (The cockpit that is back when the fleet is gone names its view in grey, a colour the
        // fleets' ships have too, and this counts the fleets' colours: the label is off here.)
        game.run.preferences->change([](settings::settings& s) { s.video.view_label = false; });
        auto* const screen = game.fight(species, 1, 4);
        ASSERT_NE(screen, nullptr) << species;
        auto& world = cockpit_game::world_of(*screen);
        // (The gnat, which has the plain panel: the hornet's canopy has steel of its own in the
        // view.)
        const int craft = world.launch_missile(1, -1);
        ASSERT_GE(craft, 2) << "the launched craft is flown";
        world.bodies[static_cast<std::size_t>(craft)].eject = 0;
        world.bodies[static_cast<std::size_t>(craft)].release_left = 0;
        world.viewpoint = craft;
        // (It is held to looking ahead: a gnat with no ship to go for turns for the tug.)
        world.bodies[static_cast<std::size_t>(craft)].turn_rate = 0;
        game.walk->run_ticks(8);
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
        // (Balance tests run at the old speed until the fast setting is rebalanced.)
        at_a_ship_speed_of_100(game.run);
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
    for (const char* const file : {"pictures/cockpit.png", "pictures/hornet_panel.png",
                                   "pictures/craft_hornet.png", "pictures/craft_hornet_frame.png",
                                   "pictures/craft_maul.png", "pictures/craft_maul_frame.png"}) {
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
    for (const char* const file : {"pictures/cockpit.png", "pictures/hornet_panel.png",
                                   "pictures/craft_hornet.png", "pictures/craft_hornet_frame.png",
                                   "pictures/craft_maul.png", "pictures/craft_maul_frame.png"}) {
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
    // Four cells give the tug a power of 144 (36 each), which fills its power bar. A fourth bell
    // adds 15 percent of speed: the slider's column ends at that, 166 (the speed it is given is the
    // tug's less the pack's speed percent).
    ASSERT_EQ(p.layout.slider.full, 166);
    EXPECT_EQ(p.layout.bars.at(0).full, 144);
    auto top = p.compose({.speed = 166});
    auto half = p.compose({.speed = 83});
    auto stopped = p.compose({.speed = 0});
    EXPECT_EQ(p.slider_row(top), p.layout.slider.top);
    EXPECT_EQ(p.slider_row(half), p.layout.slider.top + p.layout.slider.travel / 2);
    EXPECT_EQ(p.slider_row(stopped), p.layout.slider.top + p.layout.slider.travel);
}

TEST(long_ebb_cockpit,
     the_tugs_top_speed_is_forty_five_for_each_working_cell_and_the_slider_shows_its_share) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_cockpit_top_speed");
    at_a_pace_of_100(game.run);
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(3, 1, 30);
    ASSERT_NE(screen, nullptr);
    auto& declared = *cockpit_game::tug(*screen).declared();
    // Two cells of the four, as the game gives the tug: a power of 72 and, at the pack's 125
    // percent taken by the ships' percent (1,437), a top speed of 1,034 (it was 90).
    EXPECT_EQ(cockpit_game::world_of(*screen).bodies[0].top_speed, 1034);
    // The slider stands by the share of the best engines.
    cockpit_game::world_of(*screen).bodies[0].speed = 1034;
    EXPECT_EQ(screen->instruments().speed, 72);
    // The third and fourth cells, fitted and working, and the fourth bell: the best the tug can
    // have, 2,379 (207 at the old speed), at which the slider is at the top of its column.
    declared.bays[3][2].part = game.item("cell_stack");
    declared.bays[3][3].part = game.item("cell_stack");
    declared.refresh();
    game.walk->run_ticks(6);
    EXPECT_EQ(cockpit_game::world_of(*screen).bodies[0].top_speed, 2069); // (180)
    declared.bays[0][7].part = game.item("thrust_bell");
    declared.refresh();
    game.walk->run_ticks(6);
    EXPECT_EQ(cockpit_game::world_of(*screen).bodies[0].top_speed, 2379);
    cockpit_game::world_of(*screen).bodies[0].speed = 2379;
    // (Read to the nearest: 2,379 at 1,437 percent is 165.6 of power, which the meter reads as the
    // 166 that is the column's top, where a cut to 165 left the best tug a hair short of full.)
    EXPECT_EQ(screen->instruments().speed, 166) << "full at the best the tug can do";
    // The bell and three cells lost: 517 (45 at the old speed).
    declared.bays[0][7].part = -1;
    for (int s = 1; s < 4; ++s)
        declared.bays[3][static_cast<std::size_t>(s)].part = -1;
    declared.refresh();
    game.walk->run_ticks(6);
    EXPECT_EQ(cockpit_game::world_of(*screen).bodies[0].top_speed, 517);
}

TEST(long_ebb_cockpit, the_clock_dial_works_only_while_an_ebb_clock_is_fitted_and_working) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_cockpit_clock");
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
    // The tug starts with one Ebb clock, in the bottom socket of the eyes' bay.
    EXPECT_TRUE(fitted());
    const auto compass = static_cast<std::size_t>(2);
    ASSERT_EQ(declared.bays[4][compass].part, game.item("star_compass"));
    // Destroyed: the empty seat.
    declared.bays[4][compass].working = false;
    EXPECT_FALSE(fitted());
    // Working again.
    declared.bays[4][compass].working = true;
    EXPECT_TRUE(fitted());
    // Taken out: the same.
    declared.bays[4][compass].part = -1;
    declared.refresh();
    EXPECT_FALSE(fitted());
}

TEST(long_ebb_cockpit,
     the_dials_are_drawn_as_their_frames_the_clock_its_empty_seat_and_the_gauges_readings) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_cockpit_dials");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(3, 1, 40);
    ASSERT_NE(screen, nullptr);
    const places p;
    const auto read = games::screens::read_cockpit_layout(text_of("layouts/cockpit.json"),
                                                          "layouts/cockpit.json");
    ASSERT_TRUE(read) << read.error().message;
    ASSERT_EQ(read->dial_count, 4)
        << "the Ebb clock, the thrusters, the working parts and the hull's plate";
    const auto& clock = read->dials[0];
    const auto& thrusters = read->dials[1];
    const auto& integrity = read->dials[2];
    ASSERT_EQ(clock.what, games::screens::cockpit_dial::kind::gauge);
    ASSERT_EQ(clock.source, games::screens::bar_source::ebb_days);
    ASSERT_EQ(clock.full, 40);
    ASSERT_EQ(clock.item_id(), "star_compass");
    ASSERT_TRUE(clock.socket) << "the live layout has the empty seat's frame";
    ASSERT_TRUE(clock.pip);
    ASSERT_EQ(thrusters.source, games::screens::bar_source::thrusters);
    ASSERT_EQ(thrusters.full, 1000);
    ASSERT_NE(thrusters.face, integrity.face) << "each gauge has its own face";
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
    const auto set_day = [&](int day) {
        for (const auto e : game.run.game->world().view<games::variables>())
            game.run.game->world().get<games::variables>(e).values["mod.long-ebb.day"] = day;
    };
    auto& world = cockpit_game::world_of(*screen);
    auto& ship = cockpit_game::tug(*screen);
    auto& declared = *ship.declared();

    // The clock: the needle is the day of the forty, from the first frame to the last, with the
    // plate lit and the day on it.
    int plate_words[3] = {};
    int lamps = 0;
    for (const auto [slot, day] : {std::pair{0, 0}, std::pair{1, 20}, std::pair{2, 40}}) {
        set_day(day);
        const auto& picture = look();
        const auto reading = screen->instruments().clock;
        ASSERT_EQ(reading.day, day);
        const int needle = (day * (clock.needles - 1) * 2 + clock.full) / (2 * clock.full);
        EXPECT_EQ(needle, slot == 0 ? 0 : slot == 1 ? 32 : clock.needles - 1);
        std::vector<cockpit_point> frames{clock.face, needle_of(clock, needle)};
        if (reading.warning)
            frames.push_back(*clock.pip), ++lamps;
        EXPECT_EQ(p.unlike(picture, compass_sheet, frames, clock.at, 64, 64), 0)
            << "day " << day << ": the face and the needle " << needle
            << (reading.warning ? " and the lamp" : "");
        plate_words[slot] = count_of(picture, clock.plate.at.x, clock.plate.at.y, clock.plate.w,
                                     clock.plate.h, p.entry(clock.plate.colour));
        EXPECT_GT(plate_words[slot], 20) << "the day is written on the plate: day " << day;
        shoot(picture, "console_clock_day_" + std::to_string(day) + ".png");
    }
    EXPECT_NE(plate_words[0], plate_words[2]) << "'DAY 0/40' and 'DAY 40/40' are not alike";
    // The lamp is lit by the Ebb's warning: while a system is within its ten days of drowning
    // (Lowwater on day 16 and Margin on day 30 do), and not on the first day, nor when the
    // next is further off or all that will have drowned have.
    set_day(0);
    EXPECT_FALSE(screen->instruments().clock.warning);
    set_day(8);
    EXPECT_TRUE(screen->instruments().clock.warning);
    set_day(38);
    EXPECT_FALSE(screen->instruments().clock.warning);
    EXPECT_GT(lamps, 0) << "day 20 is within ten days of Margin's";
    set_day(20);

    // The fleet gone, so that nothing knocks the tug about while the gauges are read.
    for (int i = world.count - 1; i >= 2; --i)
        if (world.bodies[static_cast<std::size_t>(i)].category == 5 &&
            world.bodies[static_cast<std::size_t>(i)].owner == 3)
            world.remove(i);
    // The fourth cell fitted.
    declared.bays[3][3].part = game.item("cell_stack");
    declared.refresh();
    game.walk->run_ticks(6);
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
        int working;
    };
    for (const auto& s : {stage{"empty", 0}, stage{"half", 14}, stage{"full", 28}}) {
        // Every socket is fitted with a part of its bay; the first `working` of them work.
        int count = 0;
        every_socket([&](auto& socket, auto&) { socket.working = count++ < s.working; });
        game.walk->run_ticks(8);
        const auto& picture = game.walk->picture();
        ASSERT_TRUE(p.unshaken(picture)) << s.name;
        const int parts_needle = (s.working * 46 + integrity.full) / (2 * integrity.full);
        // (No thruster is asked for: the thrusters' needle is at rest.)
        EXPECT_EQ(p.unlike(picture, gauge_sheet, {thrusters.face, needle_of(thrusters, 0)},
                           thrusters.at, 36, 36),
                  0)
            << s.name << ": the thrusters' needle rests";
        EXPECT_EQ(p.unlike(picture, gauge_sheet,
                           {integrity.face, needle_of(integrity, parts_needle)}, integrity.at, 36,
                           36),
                  0)
            << s.name << ": the working parts' needle is frame " << parts_needle;
        if (std::string(s.name) == "empty") {
            EXPECT_EQ(parts_needle, 0);
            // No part works, the Ebb clocks among them: the empty seat, and the dark plate with
            // no words.
            EXPECT_EQ(p.unlike(picture, compass_sheet, {*clock.socket}, clock.at, 64, 64), 0);
            EXPECT_EQ(p.unlike(picture, compass_sheet, {clock.plate.cut_dim}, clock.plate.at,
                               clock.plate.w, clock.plate.h),
                      0);
            EXPECT_EQ(count_of(picture, clock.plate.at.x, clock.plate.at.y, clock.plate.w,
                               clock.plate.h, p.entry(clock.plate.colour)),
                      0);
        } else if (std::string(s.name) == "full") {
            EXPECT_EQ(parts_needle, 23);
        } else {
            EXPECT_EQ(parts_needle, 12);
        }
        shoot(picture, std::string("console_gauges_") + s.name + ".png");
    }
}

TEST(long_ebb_cockpit,
     the_thrusters_dial_rises_with_the_keys_and_eases_back_and_a_craft_flown_reads_none) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_cockpit_thrusters");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(3, 1, 40);
    ASSERT_NE(screen, nullptr);
    auto& world = cockpit_game::world_of(*screen);
    // The fleet far off, so that nothing is in the way.
    for (int i = world.count - 1; i >= 2; --i)
        if (world.bodies[static_cast<std::size_t>(i)].category == 5 &&
            world.bodies[static_cast<std::size_t>(i)].owner == 3)
            world.remove(i);
    const auto use = [&] { return screen->instruments().thrust_use; };
    EXPECT_EQ(use(), 0);
    // W held: the needle rises with the thrusters' ease-in, to a fifth of the dial or more (one
    // axis of the four at its whole force reads 500).
    game.walk->feed(key("key:w", true));
    std::vector<int> rising;
    for (int f = 0; f < 10; ++f) {
        game.walk->run_ticks(2);
        rising.push_back(use());
    }
    EXPECT_GT(rising.back(), 100);
    EXPECT_LE(rising.back(), 500);
    EXPECT_TRUE(std::ranges::is_sorted(rising)) << "it rises and does not fall";
    EXPECT_GT(rising.back(), rising.front());
    const int top = use();
    // W and D together read more than W alone: the size of the push of two axes.
    game.walk->feed(key("key:d", true));
    for (int f = 0; f < 10; ++f)
        game.walk->run_ticks(2);
    EXPECT_GT(use(), top);
    EXPECT_LE(use(), 1000);
    shoot(game.walk->picture(), "console_thrusters_up_and_right.png");
    game.walk->feed(key("key:d", false));
    // Let go: it falls to rest, not at once.
    game.walk->feed(key("key:w", false));
    game.walk->run_ticks(2);
    const int first = use();
    EXPECT_GT(first, 0) << "the needle is eased back, not dropped";
    std::vector<int> falling{first};
    for (int f = 0; f < 80 && falling.back() > 0; ++f) {
        game.walk->run_ticks(2);
        falling.push_back(use());
    }
    EXPECT_EQ(falling.back(), 0) << "and comes to rest";
    // (The key's last push is still latched for a frame: it may rise once more, then it only
    // falls.)
    const auto peak = std::ranges::max_element(falling);
    EXPECT_TRUE(std::is_sorted(peak, falling.end(), std::greater<>()))
        << "it only falls: " << ::testing::PrintToString(falling);
    EXPECT_GE(*peak - falling.back(), 300) << "from well up the dial";
    EXPECT_GT(falling.size(), 3u);
    // A craft flown: the tug's thrusters are not worked; the needle is the fighter's own (the tests
    // of the craft's cockpits have it read), and falls to rest when the keys are let go.
    ASSERT_TRUE(press(*game.walk, "key:h"));
    game.walk->run_ticks(8);
    ASSERT_GE(screen->sim().viewpoint(), 2) << "the hornet is flown";
    game.walk->feed(key("key:w", true));
    for (int f = 0; f < 10; ++f)
        game.walk->run_ticks(2);
    game.walk->feed(key("key:w", false));
    EXPECT_EQ(cockpit_game::world_of(*screen).player_thrusters.heave, 0)
        << "the tug's thrusters are not asked while a craft is flown";
    for (int f = 0; f < 120 && use() > 0; ++f)
        game.walk->run_ticks(2);
    EXPECT_EQ(use(), 0);
}

TEST(long_ebb_cockpit, the_part_that_fits_the_clock_is_an_ebb_clock_with_the_id_the_saves_know) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_cockpit_clock_item");
    ASSERT_TRUE(game.begin());
    const auto& items = *game.run.host->data().items;
    const int number = items.find("star_compass");
    ASSERT_GE(number, 0) << "the id is kept";
    EXPECT_EQ(items.at(number).name, "Ebb clock");
    for (const char* text :
         {"words/screens.json", "layouts/engine_room.json", "layouts/trade.json"}) {
        const auto file = text_of(text);
        EXPECT_NE(file.find("Ebb clock"), std::string::npos) << text;
        EXPECT_EQ(file.find("Star compass"), std::string::npos) << text;
        EXPECT_EQ(file.find("Star compasses"), std::string::npos) << text;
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

TEST(long_ebb_cockpit, a_working_range_eye_lengthens_the_radars_reach_by_a_half) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_cockpit_range_eye");
    at_a_pace_of_100(game.run);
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
    // The starting tug has its one range eye, in the top socket of the eyes' bay: a reach of 150
    // percent, the radar's middle level of 6400 seen to 9600.
    ASSERT_EQ(declared.bays[4].size(), static_cast<std::size_t>(eyes));
    ASSERT_EQ(declared.bays[4][0].part, range_eye);
    EXPECT_EQ(reach(), (std::pair{150, 9600}));
    // Knocked out by a hit it still stands in its socket but does not work: it gives nothing.
    declared.bays[4][0].hit = true;
    declared.bays[4][0].working = false;
    EXPECT_EQ(screen->ship_model().radar_reach(), 100);
    game.walk->run_ticks(6);
    EXPECT_EQ(screen->radar().range(), 6400);
    // Taken out of its socket: the same.
    declared.bays[4][0].part = -1;
    declared.bays[4][0].hit = false;
    EXPECT_EQ(reach(), (std::pair{100, 6400}));
    declared.bays[4][0].part = range_eye;
    EXPECT_EQ(reach(), (std::pair{150, 9600}));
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
    // (The view's label, at the window's top left, is in a grey that a world's picture has too, and
    // this looks for runs of the pictures' colours: the label is off here.)
    game.run.preferences->change([](settings::settings& s) { s.video.view_label = false; });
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

/// A body of the window in a picture: its middle (x, y) and its radius, half the larger side of
/// its box, in the picture's own pixels.
struct body_mark {
    double x = 0, y = 0, radius = 0;
};

/// The bodies that show where two pictures differ in the cockpit's window, from the left: the
/// runs the differing columns make with at most `gap` clear columns inside one. A body's width is
/// that of the columns in which a fifth of the run's most pixels differ (so that a ring, a tail or
/// a corona does not widen a ball), its middle that of those columns and the middle of their
/// pixels' rows (the median).
std::vector<body_mark> marks_between(const content::image& a, const content::image& b,
                                     const games::screens::cockpit_rect& window, int gap) {
    struct column {
        int x, count, y0, y1;
    };
    std::vector<std::vector<column>> runs;
    for (int x = 2 * window.x; x < 2 * (window.x + window.w); ++x) {
        column c{x, 0, 1 << 20, -1};
        for (int y = 2 * window.y; y < 2 * (window.y + window.h); ++y)
            if (!(at(a, x, y) == at(b, x, y)))
                ++c.count, c.y0 = std::min(c.y0, y), c.y1 = std::max(c.y1, y);
        if (c.count == 0)
            continue;
        if (!runs.empty() && x - runs.back().back().x <= gap)
            runs.back().push_back(c);
        else
            runs.push_back({c});
    }
    std::vector<body_mark> marks;
    for (const auto& run : runs) {
        int most = 0;
        for (const auto& c : run)
            most = std::max(most, c.count);
        std::vector<column> body;
        for (const auto& c : run)
            if (c.count * 5 >= most)
                body.push_back(c);
        std::vector<double> middles;
        for (const auto& c : body)
            middles.push_back((c.y0 + c.y1 + 1) / 2.0);
        std::ranges::sort(middles);
        marks.push_back({(body.front().x + body.back().x + 1) / 2.0, middles[middles.size() / 2],
                         (body.back().x - body.front().x + 1) / 2.0});
    }
    return marks;
}

/// The picture of the cockpit just come out of the drive at the system `name`, after `ticks` of
/// it (empty if there is no such system).
content::image arrival_picture(cockpit_game& game, const std::string& name, int ticks,
                               int* frames = nullptr) {
    entt::entity system = entt::null;
    for (const auto entity : game.run.game->world().view<games::star_system_info>()) {
        std::string lower = game.run.game->world().get<games::star_system_info>(entity).name;
        std::ranges::transform(lower, lower.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (lower == name)
            system = entity;
    }
    if (system == entt::null)
        return {};
    auto screen = game.run.game->make_cockpit(system);
    auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
    if (!cockpit)
        return {};
    cockpit->come_out_of_drive();
    game.run.session->screens().push(std::move(screen));
    game.walk->run_ticks(static_cast<std::uint64_t>(ticks));
    auto picture = game.walk->picture();
    if (frames)
        *frames = cockpit->frames();
    game.run.session->screens().pop();
    return picture;
}

const char* const system_names[] = {"harbour", "margin",   "lectern", "anvil",
                                    "slag",    "shepherd", "lowwater"};

/// Whether the system has a second body of scenery: the ark at Harbour, a station at the three
/// systems of the peoples.
bool has_a_second_body(const std::string& name) {
    return name == "harbour" || name == "lectern" || name == "anvil" || name == "shepherd";
}

/// The pack's cockpit record with the three stations taken out: Harbour then has its ark, the
/// others their world and sun only (as the tests that look at a world and its sun alone want).
void without_the_stations(json& record) {
    auto& places = record.at("scenery").at("second").at("places");
    for (const char* const name : {"lectern", "anvil", "shepherd"})
        places.erase(name);
}

} // namespace

TEST(long_ebb_cockpit, the_bodies_as_models_stand_where_the_discs_stand_in_all_seven_systems) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game discs("starspeed_long_ebb_bodies_discs", bodies::discs);
    cockpit_game models("starspeed_long_ebb_bodies_models", bodies::models);
    cockpit_game bare("starspeed_long_ebb_bodies_none", bodies::none);
    for (auto* game : {&discs, &models, &bare})
        ASSERT_TRUE(game->begin());
    const auto frame = json_of("layouts/cockpit.json").at("window");
    const games::screens::cockpit_rect window{frame.at("x").get<int>(), frame.at("y").get<int>(),
                                              frame.at("w").get<int>(), frame.at("h").get<int>()};
    for (const char* const name : system_names) {
        SCOPED_TRACE(name);
        // On the way in: both bodies open by the same mask as the discs do (a unit of the window
        // is shown only where the mask lets it, at the level the frame has come to).
        int frames = 0;
        const auto middle_discs = arrival_picture(discs, name, 40, &frames);
        const auto middle_models = arrival_picture(models, name, 40);
        const auto middle_none = arrival_picture(bare, name, 40);
        shoot(middle_discs, std::string("bodies_") + name + "_middle_discs.png");
        shoot(middle_models, std::string("bodies_") + name + "_middle_models.png");
        const int fade = std::min(16, 16 * (frames + 1) / 40);
        ASSERT_LT(fade, 16);
        for (const auto* shown : {&middle_discs, &middle_models}) {
            int drawn = 0;
            for (int y = 2 * window.y; y < 2 * (window.y + window.h); ++y)
                for (int x = 2 * window.x; x < 2 * (window.x + window.w); ++x)
                    if (!(at(*shown, x, y) == at(middle_none, x, y))) {
                        ++drawn;
                        EXPECT_TRUE(games::screens::cockpit_compositor::fade_shows(
                            x / 2 - window.x, y / 2 - window.y, fade))
                            << x << " " << y << " at " << fade;
                        if (drawn > 20000)
                            break;
                    }
            EXPECT_GT(drawn, 0) << (shown == &middle_discs ? "discs" : "models");
        }
        // At rest: where each body is and how wide, to the pixel or two the models' shapes allow.
        const auto with_discs = arrival_picture(discs, name, 700);
        const auto with_models = arrival_picture(models, name, 700);
        const auto without = arrival_picture(bare, name, 700);
        ASSERT_FALSE(with_discs.pixels.empty());
        shoot(with_discs, std::string("bodies_") + name + "_rest_discs.png");
        shoot(with_models, std::string("bodies_") + name + "_rest_models.png");
        const auto flat = marks_between(with_discs, without, window, 16);
        const auto round = marks_between(with_models, without, window, 16);
        ASSERT_EQ(flat.size(), 2u);
        ASSERT_EQ(round.size(), 2u);
        const bool ball = std::string(name) == "margin" || std::string(name) == "slag";
        for (std::size_t i = 0; i < 2; ++i) {
            SCOPED_TRACE(i ? "world" : "sun");
            // (Pixels are two to a unit. The comet's picture has its head left of the picture's
            // middle, which is where its model's middle is.)
            EXPECT_NEAR(round[i].x, flat[i].x, std::string(name) == "shepherd" && i ? 20 : 8);
            EXPECT_NEAR(round[i].y, flat[i].y, 6);
            // (A sun's model has no corona; a world's has the rings, tails and lamps its disc has
            // only in part.)
            EXPECT_LE(round[i].radius, flat[i].radius + 3);
            EXPECT_GE(round[i].radius, flat[i].radius * (i ? 0.65 : 0.3));
            if (ball && i)
                EXPECT_NEAR(round[i].radius, flat[i].radius, 3);
        }
    }
}

namespace {

/// The pixels of the cockpit's window (in the picture's own) in which two pictures differ.
int differing_pixels(const content::image& a, const content::image& b,
                     const games::screens::cockpit_rect& window) {
    int count = 0;
    for (int y = 2 * window.y; y < 2 * (window.y + window.h); ++y)
        for (int x = 2 * window.x; x < 2 * (window.x + window.w); ++x)
            count += !(at(a, x, y) == at(b, x, y));
    return count;
}

/// The window of the cockpit, in the layout's units.
games::screens::cockpit_rect cockpit_window() {
    const auto frame = json_of("layouts/cockpit.json").at("window");
    return {frame.at("x").get<int>(), frame.at("y").get<int>(), frame.at("w").get<int>(),
            frame.at("h").get<int>()};
}

/// The cockpit just come out of the drive at the system `name`, its picture after each of the
/// `steps` (ticks, one after another).
std::vector<content::image> arrival_over_time(cockpit_game& game, const std::string& name,
                                              const std::vector<int>& steps) {
    std::vector<content::image> pictures;
    entt::entity system = entt::null;
    for (const auto entity : game.run.game->world().view<games::star_system_info>()) {
        std::string lower = game.run.game->world().get<games::star_system_info>(entity).name;
        std::ranges::transform(lower, lower.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (lower == name)
            system = entity;
    }
    auto screen = game.run.game->make_cockpit(system);
    if (!dynamic_cast<games::screens::combat_screen*>(screen.get()))
        return pictures;
    dynamic_cast<games::screens::combat_screen*>(screen.get())->come_out_of_drive();
    game.run.session->screens().push(std::move(screen));
    for (const int ticks : steps) {
        game.walk->run_ticks(static_cast<std::uint64_t>(ticks));
        pictures.push_back(game.walk->picture());
    }
    game.run.session->screens().pop();
    return pictures;
}

} // namespace

TEST(long_ebb_cockpit, the_world_is_drawn_over_its_sun_where_they_overlap) {
    SKIP_WITHOUT_LARGE_FILES();
    // The sun a degree from the world is wholly inside the world's disc: with the world over it
    // the picture is the world's alone.
    cockpit_game alone("starspeed_long_ebb_bodies_alone", bodies::models,
                       [](json& record) { record.at("scenery").erase("sun"); });
    cockpit_game covered("starspeed_long_ebb_bodies_covered", bodies::models, [](json& record) {
        auto& sun = record.at("scenery").at("sun");
        sun["offset_degrees"] = 1;
        sun.erase("offsets");
    });
    cockpit_game apart("starspeed_long_ebb_bodies_apart", bodies::models);
    for (auto* game : {&alone, &covered, &apart})
        ASSERT_TRUE(game->begin());
    const auto window = cockpit_window();
    for (const char* const name : {"lectern", "margin"}) {
        const auto world = arrival_picture(alone, name, 700);
        const auto both = arrival_picture(covered, name, 700);
        const auto sun_beside = arrival_picture(apart, name, 700);
        ASSERT_FALSE(world.pixels.empty());
        EXPECT_EQ(differing_pixels(world, both, window), 0) << name;
        EXPECT_GT(differing_pixels(world, sun_beside, window), 100) << name << ": a sun is drawn";
    }
}

TEST(long_ebb_cockpit, a_ship_in_the_view_is_drawn_over_the_bodies_models) {
    SKIP_WITHOUT_LARGE_FILES();
    // One ship put straight in front of the world's model (its direction at Lectern is the
    // pack's first) covers it where it stands, with the ship's own pixels as they are without a
    // body.
    const auto window = cockpit_window();
    const auto direction = json_of("content/cockpit.json").at("scenery").at("directions").at(0);
    const int species = 4;
    const auto pictures = [&](bodies how) {
        cockpit_game game("starspeed_long_ebb_bodies_over", how);
        std::vector<content::image> out;
        if (!game.begin())
            return out;
        entt::entity system = entt::null;
        for (const auto entity : game.run.game->world().view<games::star_system_info>())
            if (game.run.game->world().get<games::star_system_info>(entity).name == "Lectern")
                system = entity;
        auto screen = game.run.game->make_combat(species, 1, false, system);
        auto* const combat = dynamic_cast<games::screens::combat_screen*>(screen.get());
        if (!combat)
            return out;
        game.run.session->screens().push(std::move(screen));
        game.walk->run_ticks(2000); // (the way in)
        auto& world = cockpit_game::world_of(*combat);
        int ship = -1;
        for (int i = world.count - 1; i >= 2; --i) {
            auto& b = world.bodies[static_cast<std::size_t>(i)];
            if (b.category == 5 && b.owner == species && ship < 0)
                ship = i;
            else if (b.category == 5 || b.category == 3)
                world.remove(i);
        }
        if (ship < 2)
            return out;
        for (const int ahead : {3000, -3000}) {
            put_body(world, 0, 0, 0, 0);
            turn_body(world, 0, 0, 0, 0);
            world.bodies[0].speed = 0;
            const int k = ahead / 1000;
            put_body(world, ship, direction.at(0).get<int>() * k, direction.at(1).get<int>() * k,
                     direction.at(2).get<int>() * k);
            turn_body(world, ship, 0, 0, 0);
            world.bodies[static_cast<std::size_t>(ship)].speed = 0;
            game.walk->run_ticks(12);
            out.push_back(game.walk->picture());
        }
        return out;
    };
    const auto with_body = pictures(bodies::models);
    const auto without_body = pictures(bodies::none);
    ASSERT_EQ(with_body.size(), 2u);
    ASSERT_EQ(without_body.size(), 2u);
    // (Ship in front, ship behind the tug: the ship's pixels are where the first differs from the
    // second without a body.)
    int ship_pixels = 0, over_the_body = 0;
    for (int y = 2 * window.y; y < 2 * (window.y + window.h); ++y)
        for (int x = 2 * window.x; x < 2 * (window.x + window.w); ++x) {
            if (at(without_body[0], x, y) == at(without_body[1], x, y))
                continue;
            ++ship_pixels;
            EXPECT_EQ(at(with_body[0], x, y), at(without_body[0], x, y)) << x << " " << y;
            over_the_body += !(at(with_body[1], x, y) == at(without_body[1], x, y));
        }
    EXPECT_GT(ship_pixels, 500);
    EXPECT_GT(over_the_body, 200) << "the ship stands in front of the model";
}

TEST(long_ebb_cockpit, a_model_is_clipped_to_the_window_as_a_disc_is) {
    SKIP_WITHOUT_LARGE_FILES();
    // The pack's directions all put to the far left, the world is cut by the window's edge.
    const auto left = [](json& record) {
        record.at("scenery")["directions"] = json::array({json::array({-900, 1000, 0})});
    };
    cockpit_game models("starspeed_long_ebb_bodies_cut_models", bodies::models, left);
    cockpit_game none("starspeed_long_ebb_bodies_cut_none", bodies::none);
    for (auto* game : {&models, &none})
        ASSERT_TRUE(game->begin());
    const auto window = cockpit_window();
    const auto with = arrival_picture(models, "lectern", 700);
    const auto without = arrival_picture(none, "lectern", 700);
    int inside = 0, outside = 0;
    for (int y = 0; y < with.height; ++y)
        for (int x = 0; x < with.width; ++x) {
            if (at(with, x, y) == at(without, x, y))
                continue;
            const bool in = x >= 2 * window.x && x < 2 * (window.x + window.w) &&
                            y >= 2 * window.y && y < 2 * (window.y + window.h);
            (in ? inside : outside) += 1;
        }
    EXPECT_GT(inside, 2000);
    EXPECT_EQ(outside, 0);
}

TEST(long_ebb_cockpit, without_the_key_or_with_nothing_to_show_the_discs_are_drawn_as_before) {
    SKIP_WITHOUT_LARGE_FILES();
    // A record that names no system of the game's, one whose set is not the pack's and one whose
    // mesh the set has not, each draw the pictures' discs, pixel for pixel as a record without
    // the key does.
    const auto models = [](const char* set, const char* place, const char* mesh) {
        return [=](json& record) {
            record.at("scenery")["models"] = {
                {"set", set}, {"places", {{place, {{"model", mesh}, {"sun", "no_such_sun"}}}}}};
        };
    };
    cockpit_game as_before("starspeed_long_ebb_bodies_before", bodies::discs);
    cockpit_game unnamed("starspeed_long_ebb_bodies_unnamed", bodies::discs,
                         models("bodies", "nowhere", "lectern"));
    cockpit_game no_set("starspeed_long_ebb_bodies_no_set", bodies::discs,
                        models("missing", "lectern", "lectern"));
    cockpit_game no_mesh("starspeed_long_ebb_bodies_no_mesh", bodies::discs,
                         models("bodies", "lectern", "no_such_mesh"));
    for (auto* game : {&as_before, &unnamed, &no_set, &no_mesh})
        ASSERT_TRUE(game->begin());
    for (const char* const name : {"lectern", "harbour"}) {
        const auto expected = arrival_over_time(as_before, name, {40, 700});
        ASSERT_EQ(expected.size(), 2u);
        for (auto* game : {&unnamed, &no_set, &no_mesh}) {
            const auto got = arrival_over_time(*game, name, {40, 700});
            ASSERT_EQ(got.size(), 2u) << name;
            EXPECT_EQ(got[0].pixels, expected[0].pixels) << name;
            EXPECT_EQ(got[1].pixels, expected[1].pixels) << name;
        }
    }
}

TEST(long_ebb_cockpit, a_set_with_a_file_missing_leaves_the_discs_drawn_not_nothing) {
    SKIP_WITHOUT_LARGE_FILES();
    // The pack's list with one more mesh, whose file is not there: the set cannot be read whole,
    // and the bodies are the pictures' discs, pixel for pixel, as in a game without models.
    cockpit_game as_before("starspeed_long_ebb_bodies_discs_only", bodies::discs);
    cockpit_game broken("starspeed_long_ebb_bodies_broken_set", bodies::models);
    auto list = json_of("models/bodies.json");
    list.at("meshes").push_back(
        {{"name", "gone"}, {"file", "gone.glb"}, {"scale", 1.0}, {"radius", 100}});
    auto lists = std::make_unique<vfs::memory_source>();
    lists->add("models/bodies.json", list.dump());
    broken.run.files.mount("broken_list", std::move(lists));
    for (auto* game : {&as_before, &broken})
        ASSERT_TRUE(game->begin());
    for (const char* const name : {"lectern", "harbour"}) {
        const auto expected = arrival_over_time(as_before, name, {40, 700});
        const auto got = arrival_over_time(broken, name, {40, 700});
        ASSERT_EQ(expected.size(), 2u) << name;
        ASSERT_EQ(got.size(), 2u) << name;
        EXPECT_EQ(got[0].pixels, expected[0].pixels) << name;
        EXPECT_EQ(got[1].pixels, expected[1].pixels) << name;
    }
}

namespace {

/// A game whose cockpit has the bodies as `how` with a world of `world_radius` and a sun of
/// `sun_radius` (in world units, a sun 5 degrees from the world), run with a field of view of
/// `degrees`.
struct sized_bodies {
    sized_bodies(const char* saves, bodies how, int world_radius, int sun_radius, int degrees)
        : game(saves, how, [=](json& record) {
              auto& scenery = record.at("scenery");
              scenery.at("distances")["body_radius"] = world_radius;
              scenery.at("world")["body_radius"] = world_radius;
              scenery.at("sun")["body_radius"] = sun_radius;
              scenery.at("sun")["offset_degrees"] = 5;
              scenery.at("sun").erase("offsets");
          }) {
        EXPECT_TRUE(game.begin());
        game.run.preferences->change(
            [=](settings::settings& s) { s.video.field_of_view = degrees; });
    }
    cockpit_game game;
};

} // namespace

TEST(long_ebb_cockpit, a_sun_is_a_disc_where_its_world_falls_back_to_its_own) {
    SKIP_WITHOUT_LARGE_FILES();
    // At 60 degrees the world of 100 is two pixels across, a speck 72,000 units off: further than
    // the painter's depths hold, so it stays a disc, and the sun of 150 (4 pixels, 36,000 off),
    // which a model could be drawn for, is then a disc too: a mesh sun would be over the disc.
    sized_bodies discs("starspeed_long_ebb_far_discs", bodies::discs, 100, 150, 60);
    sized_bodies models("starspeed_long_ebb_far_models", bodies::models, 100, 150, 60);
    for (const char* const name : {"lectern", "margin"}) {
        const auto expected = arrival_picture(discs.game, name, 700);
        const auto got = arrival_picture(models.game, name, 700);
        ASSERT_FALSE(expected.pixels.empty());
        EXPECT_EQ(got.pixels, expected.pixels) << name;
    }
}

TEST(long_ebb_cockpit, a_body_whose_disc_is_wider_than_a_model_can_be_made_stays_a_disc) {
    SKIP_WITHOUT_LARGE_FILES();
    // At 150 degrees the picture plane is 223 away and a model at its nearest (twice its radius
    // off) is 111 pixels across: a world whose disc is wider is drawn as the disc.
    sized_bodies discs("starspeed_long_ebb_wide_discs", bodies::discs, 40000, 3000, 150);
    sized_bodies models("starspeed_long_ebb_wide_models", bodies::models, 40000, 3000, 150);
    for (const char* const name : {"lectern", "margin"}) {
        const auto expected = arrival_picture(discs.game, name, 700);
        const auto got = arrival_picture(models.game, name, 700);
        ASSERT_FALSE(expected.pixels.empty());
        EXPECT_EQ(got.pixels, expected.pixels) << name;
    }
}

TEST(long_ebb_cockpit, the_worlds_model_turns_by_the_fights_frames_and_the_ark_lies_still) {
    SKIP_WITHOUT_LARGE_FILES();
    // (Without suns: a sun's model turns too, once in 900 seconds.)
    const auto no_sun = [](json& record) { record.at("scenery").erase("sun"); };
    // (The ark is Harbour's second body, which the fight's space places: here, in the disc and
    // mesh passes, she is given the world's place, with the model, the axis, the light and the turn
    // her staged keys give her.)
    const auto the_ark = [](json& record) {
        record.at("scenery").erase("sun");
        const auto staged =
            json_of("tools/scenery_next.json").at("scenery").at("second").at("places");
        json ark = json::object();
        for (const char* key : {"model", "axis", "light", "turn_seconds", "turned"})
            ark[key] = staged.at("harbour").at(key);
        record.at("scenery").at("models").at("places")["harbour"] = ark;
    };
    cockpit_game first("starspeed_long_ebb_bodies_turn_a", bodies::models, no_sun);
    cockpit_game second("starspeed_long_ebb_bodies_turn_b", bodies::models, no_sun);
    cockpit_game ark_first("starspeed_long_ebb_bodies_ark_a", bodies::models, the_ark);
    cockpit_game ark_second("starspeed_long_ebb_bodies_ark_b", bodies::models, the_ark);
    for (auto* game : {&first, &second, &ark_first, &ark_second})
        ASSERT_TRUE(game->begin());
    const auto window = cockpit_window();
    // Lectern's world turns once in 240 seconds, Shepherd's comet in 120, Harbour's world in 480;
    // the ark does not.
    struct turning {
        const char* name;
        bool turns, ark;
    };
    for (const auto& [name, turns, ark] :
         {turning{"lectern", true, false}, turning{"shepherd", true, false},
          turning{"harbour", true, false}, turning{"harbour", false, true}}) {
        const auto a = arrival_over_time(ark ? ark_first : first, name, {700, 6000});
        const auto b = arrival_over_time(ark ? ark_second : second, name, {700, 6000});
        ASSERT_EQ(a.size(), 2u) << name;
        ASSERT_EQ(b.size(), 2u) << name;
        // (Two runs give the same pictures.)
        EXPECT_EQ(a[0].pixels, b[0].pixels) << name;
        EXPECT_EQ(a[1].pixels, b[1].pixels) << name;
        const int moved = differing_pixels(a[0], a[1], window);
        if (turns)
            EXPECT_GT(moved, 300) << name << " turns";
        else
            EXPECT_EQ(moved, 0) << name << " lies still";
    }
}

TEST(long_ebb_cockpit, the_packs_nineteen_bodies_load_through_the_games_glTF_reader_within_budget) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto list = json_of("models/bodies.json").at("meshes");
    ASSERT_EQ(list.size(), 19u);
    std::map<std::string, int> triangles;
    for (const auto& entry : list) {
        const std::string file = entry.at("file").get<std::string>();
        const auto bytes = text_of("models/" + file);
        const auto model = formats::decode_gltf(
            {reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()});
        ASSERT_TRUE(model) << file << ": " << (model ? "" : model.error().message);
        int count = 0;
        double farthest = 0;
        for (const auto& mesh : model->meshes) {
            count += static_cast<int>(mesh.indices.size() / 3);
            ASSERT_EQ(mesh.normals.size(), mesh.positions.size()) << file;
            for (const auto& p : mesh.positions)
                farthest = std::max(farthest, std::sqrt(double{p[0]} * p[0] + double{p[1]} * p[1] +
                                                        double{p[2]} * p[2]));
        }
        triangles[entry.at("name").get<std::string>()] = count;
        // (The pack's rule: a sun, a station and the comet's tails under 2,000 triangles, a world
        // under 20,000, the ark, whose rows of windows are a window each, under 3,500, and at most
        // 64 colours a file; no point further than the list's radius, which is what the body's
        // size on the picture is worked from.)
        const std::string body = entry.at("name").get<std::string>();
        const bool world = body != "ark" && body != "shepherd_tail" && !body.ends_with("_sun") &&
                           !body.ends_with("_station");
        EXPECT_LT(count, world ? 20000 : body == "ark" ? 3500 : 2000) << file;
        if (body == "ark")
            EXPECT_GT(count, 3000) << "she has her rows of windows";
        EXPECT_LE(model->meshes.size(), 64u) << file;
        EXPECT_GT(count, 100) << file;
        // A world's ball is cut fine, so that its ground is drawn by its faces: at rest a face
        // is some three units across. (The comet is a fifth of a world across.)
        if (world)
            EXPECT_GT(count, body == "shepherd" ? 4000 : 15000) << file;
        // Every material has a colour run (a face has a colour of its own by night), of one
        // entry or of five; a lamp, which glows, is of one.
        for (const auto& mesh : model->meshes) {
            EXPECT_TRUE(mesh.run.size() == 1 || mesh.run.size() == 5) << file << " " << mesh.name;
            if (mesh.emissive != std::array<float, 3>{})
                EXPECT_EQ(mesh.run.size(), 1u) << file << " " << mesh.name;
        }
        EXPECT_LE(farthest * entry.at("scale").get<double>(), entry.at("radius").get<int>() * 1.001)
            << file;
        EXPECT_EQ(entry.at("radius").get<int>(), 100) << file;
        // (A mesh is made from it as the game makes one.)
        const auto mesh = games::present::make_mesh_model(*model, entry.at("scale").get<float>());
        EXPECT_EQ(mesh.parts.size(), model->meshes.size()) << file;
    }
    // The game's own reading of the set (the pack's content source) and the staged keys: each
    // place names a system, a mesh the set has, and a world and its sun together are within the
    // budget of a place.
    cockpit_game game("starspeed_long_ebb_bodies_load", bodies::models);
    ASSERT_TRUE(game.begin());
    const auto set = game.run.game->content_of_game().meshes("bodies");
    ASSERT_TRUE(set) << set.error().message;
    ASSERT_TRUE(*set);
    EXPECT_EQ((*set)->models.size(), 19u);
    const auto names = game.run.game->content_of_game().mesh_names("bodies");
    ASSERT_EQ(names.size(), 19u);
    const auto places = json_of("tools/scenery_next.json").at("scenery").at("models").at("places");
    std::set<std::string> systems;
    for (const auto entity : game.run.game->world().view<games::star_system_info>()) {
        std::string lower = game.run.game->world().get<games::star_system_info>(entity).name;
        std::ranges::transform(lower, lower.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        systems.insert(lower);
    }
    EXPECT_EQ(places.size(), 7u);
    for (const auto& [system, place] : places.items()) {
        EXPECT_TRUE(systems.count(system)) << system;
        int total = 0;
        for (const char* key : {"model", "still", "sun"}) {
            if (!place.contains(key))
                continue;
            const auto name = place.at(key).get<std::string>();
            ASSERT_TRUE(triangles.count(name)) << system << " " << key << " " << name;
            total += triangles.at(name);
        }
        EXPECT_LE(total, 22000) << system;
    }
    // A place's second body (the ark at Harbour, a station at each of Lectern, Anvil and
    // Shepherd) names a system, a mesh the set has and, where it has one, a picture the pack has
    // (a station has no disc).
    const auto second = json_of("tools/scenery_next.json").at("scenery").at("second");
    EXPECT_EQ(second.at("places").size(), 4u);
    for (const auto& [system, body] : second.at("places").items()) {
        EXPECT_TRUE(systems.count(system)) << system;
        EXPECT_TRUE(triangles.count(body.at("model").get<std::string>())) << system;
        if (!body.contains("picture")) {
            EXPECT_NE(system, "harbour");
            continue;
        }
        EXPECT_FALSE(entries_of(("pictures/" + second.at("folder").get<std::string>() + "/" +
                                 body.at("picture").get<std::string>() + ".png")
                                    .c_str())
                         .pixels.empty())
            << system;
    }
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
        without_target_mark(game.run); // (its corners are not the ship's width)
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

namespace {

/// The cockpit of the system `name` just come out of the drive, on the screens' stack, or null.
games::screens::combat_screen* open_cockpit(cockpit_game& game, const std::string& name) {
    entt::entity system = entt::null;
    for (const auto entity : game.run.game->world().view<games::star_system_info>()) {
        std::string lower = game.run.game->world().get<games::star_system_info>(entity).name;
        std::ranges::transform(lower, lower.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (lower == name)
            system = entity;
    }
    if (system == entt::null)
        return nullptr;
    auto screen = game.run.game->make_cockpit(system);
    auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
    if (!cockpit)
        return nullptr;
    cockpit->come_out_of_drive();
    game.run.session->screens().push(std::move(screen));
    return cockpit;
}

/// The bodies of scenery of a fight, in the table's order.
std::vector<const games::combat::wide::body*> scenery_of(const games::screens::combat_screen& c) {
    std::vector<const games::combat::wide::body*> out;
    const auto& world = wide_world_of(c);
    for (int i = 0; i < world.count; ++i)
        if (world.bodies[static_cast<std::size_t>(i)].category == 8)
            out.push_back(&world.bodies[static_cast<std::size_t>(i)]);
    return out;
}

/// The cosine of the angle between a body's place (fine units) and a direction.
double cosine_between(const games::combat::wide::vec& at, const std::array<int, 3>& direction) {
    const double a = std::sqrt(double(at.x) * at.x + double(at.y) * at.y + double(at.z) * at.z);
    const double b =
        std::sqrt(double(direction[0]) * direction[0] + double(direction[1]) * direction[1] +
                  double(direction[2]) * direction[2]);
    return (double(at.x) * direction[0] + double(at.y) * direction[1] +
            double(at.z) * direction[2]) /
           (a * b);
}

double units_away(const games::combat::wide::vec& at) {
    return std::sqrt(double(at.x) * at.x + double(at.y) * at.y + double(at.z) * at.z) / 256.0;
}

} // namespace

TEST(long_ebb_cockpit, each_system_has_its_world_and_sun_placed_in_the_fights_space) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_bodies_space", bodies::space);
    ASSERT_TRUE(game.begin());
    for (const char* name : system_names) {
        auto* const cockpit = open_cockpit(game, name);
        ASSERT_NE(cockpit, nullptr) << name;
        const auto bodies = scenery_of(*cockpit);
        // The world, its still mesh where it has one (Shepherd's tails stay while the comet
        // turns) and its second body (Harbour's ark, the station of Lectern, Anvil or
        // Shepherd), and the sun last.
        ASSERT_EQ(bodies.size(), std::string(name) == "shepherd" ? 4u
                                 : has_a_second_body(name)       ? 3u
                                                                 : 2u)
            << name;
        // (The pack's directions by the system's name: the contract's table of which one each
        // system takes.)
        const int picked = std::string(name) == "harbour"    ? 0
                           : std::string(name) == "margin"   ? 3
                           : std::string(name) == "lectern"  ? 0
                           : std::string(name) == "anvil"    ? 5
                           : std::string(name) == "slag"     ? 2
                           : std::string(name) == "shepherd" ? 2
                                                             : 4;
        const auto listed = json_of("content/cockpit.json").at("scenery").at("directions");
        const std::optional<std::array<int, 3>> direction =
            std::array<int, 3>{listed.at(static_cast<std::size_t>(picked)).at(0).get<int>(),
                               listed.at(static_cast<std::size_t>(picked)).at(1).get<int>(),
                               listed.at(static_cast<std::size_t>(picked)).at(2).get<int>()};
        const auto& world = *bodies[0];
        EXPECT_NEAR(units_away(world.at), 25000.0, 2.0) << name;
        EXPECT_EQ(world.radius, 5000) << name;
        EXPECT_NEAR(cosine_between(world.at, *direction), 1.0, 1e-6) << name;
        // The sun is 1,000,000 units off on its lit side, of the radius that looks as large as its
        // disc does at the world's distance.
        const auto& sun = *bodies.back();
        EXPECT_NEAR(units_away(sun.at), 1000000.0, 4.0) << name;
        EXPECT_EQ(sun.radius, 68000) << name;
        const auto toward = games::screens::sun_direction(*direction, {-1, 0},
                                                          std::string(name) == "anvil" ? 21 : 25);
        EXPECT_NEAR(cosine_between(sun.at, toward), 1.0, 1e-6) << name;
        EXPECT_EQ(world.kind, 1) << name;
        EXPECT_EQ(sun.kind, 1) << name;
        EXPECT_EQ(std::string(name) == "shepherd" ? bodies[1]->kind : 0, 0)
            << "the tails are not solid";
        EXPECT_EQ(std::string(name) == "harbour" ? bodies[1]->kind : 1, 1) << "the ark is solid";
        game.run.session->screens().pop();
    }
}

namespace {

/// A presentation that draws what another does but never meshes: the bodies of the fight's space
/// are then shown as discs, and must be where they are all the same.
class discs_only final : public games::present::presentation {
public:
    explicit discs_only(std::unique_ptr<games::present::presentation> inner)
        : inner_(std::move(inner)) {}
    std::unique_ptr<render::renderer> make_renderer() override { return inner_->make_renderer(); }
    int pixels_per_unit(const core::layout_space& space) const override {
        return inner_->pixels_per_unit(space);
    }
    std::unique_ptr<games::present::model_painter>
    make_painter(const games::space3d::trig& t) override {
        return inner_->make_painter(t);
    }
    bool wants_gpu() const override { return inner_->wants_gpu(); }
    void use_gpu(std::shared_ptr<render::gpu_surface> gpu) override {
        inner_->use_gpu(std::move(gpu));
    }

private:
    std::unique_ptr<games::present::presentation> inner_;
};

} // namespace

TEST(long_ebb_cockpit, a_fight_plays_out_the_same_whether_the_presentation_draws_meshes_or_not) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game meshes("starspeed_long_ebb_same_meshes", bodies::space);
    cockpit_game plain("starspeed_long_ebb_same_plain", bodies::space);
    for (auto* game : {&meshes, &plain})
        ASSERT_TRUE(game->begin());
    plain.run.host->services().decorate<games::present::presentation>(
        "test.discs_only", [](std::unique_ptr<games::present::presentation> inner) {
            return std::make_unique<discs_only>(std::move(inner));
        });
    ASSERT_FALSE(
        ext::service_ref<games::present::presentation>(plain.run.host->services())->draws_meshes());
    ASSERT_TRUE(ext::service_ref<games::present::presentation>(meshes.run.host->services())
                    ->draws_meshes());
    for (const char* name : {"harbour", "shepherd"}) {
        auto* const a = open_cockpit(meshes, name);
        auto* const b = open_cockpit(plain, name);
        ASSERT_NE(a, nullptr) << name;
        ASSERT_NE(b, nullptr) << name;
        // (The bodies are solid in both: the renderer does not decide what is in the space.)
        EXPECT_FALSE(scenery_of(*a).empty()) << name;
        EXPECT_EQ(scenery_of(*a).size(), scenery_of(*b).size()) << name;
        meshes.walk->run_ticks(60);
        plain.walk->run_ticks(60);
        EXPECT_EQ(wide_world_of(*a).hash(), wide_world_of(*b).hash()) << name;
        meshes.run.session->screens().pop();
        plain.run.session->screens().pop();
    }
}

TEST(long_ebb_cockpit, a_pack_whose_rules_allow_no_scenery_places_none) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_bodies_forbidden", bodies::forbidden);
    ASSERT_TRUE(game.begin());
    // (The pack's rules, as a pack that gives no number for scenery has them.)
    const_cast<games::hooks::game_data&>(game.run.host->data()).fight_world.scenery_bodies = 0;
    for (const char* name : {"harbour", "shepherd"}) {
        auto* const cockpit = open_cockpit(game, name);
        ASSERT_NE(cockpit, nullptr) << name;
        EXPECT_TRUE(scenery_of(*cockpit).empty()) << name;
        game.run.session->screens().pop();
    }
}

TEST(long_ebb_cockpit, the_bodies_in_space_stand_where_the_discs_stand_in_all_seven_systems) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game discs("starspeed_long_ebb_space_discs", bodies::discs);
    // (Harbour's ark, a second body that stands before its world, is tested by itself.)
    cockpit_game space("starspeed_long_ebb_space_bodies", bodies::space,
                       [](json& record) { record.at("scenery").erase("second"); });
    cockpit_game bare("starspeed_long_ebb_space_none", bodies::none);
    for (auto* game : {&discs, &space, &bare})
        ASSERT_TRUE(game->begin());
    const auto window = cockpit_window();
    for (const char* const name : system_names) {
        SCOPED_TRACE(name);
        // The bodies are in place from the first frame (no growing, no fade); half way in and at
        // rest the picture is the same.
        const auto middle = arrival_picture(space, name, 20);
        const auto with_discs = arrival_picture(discs, name, 700);
        const auto rest = arrival_picture(space, name, 700);
        const auto without = arrival_picture(bare, name, 700);
        ASSERT_FALSE(rest.pixels.empty());
        shoot(middle, std::string("space_") + name + "_middle.png");
        shoot(with_discs, std::string("space_") + name + "_rest_discs.png");
        shoot(rest, std::string("space_") + name + "_rest.png");
        EXPECT_GT(differing_pixels(middle, without, window), 1000)
            << "the bodies are there at once";
        const auto flat = marks_between(with_discs, without, window, 16);
        const auto solid = marks_between(rest, without, window, 16);
        ASSERT_EQ(flat.size(), 2u);
        ASSERT_EQ(solid.size(), 2u);
        for (std::size_t i = 0; i < 2; ++i) {
            SCOPED_TRACE(i ? "world" : "sun");
            // (Pixels are two to a unit. A body of the fight's space is placed as a ship is, by
            // the ships' own projection: a unit of height is a unit of width, where the disc's
            // place is squashed by the original's three quarters, so the height may differ by a
            // third of its offset from the middle. A real sphere in a wide view is stretched by
            // perspective away from the middle, and the worlds' rims, rings and tails reach past
            // the unit sphere, so the middle of what is seen moves outward by up to a twentieth
            // of the window and the radius grows by a tenth.)
            EXPECT_NEAR(solid[i].x, flat[i].x, std::string(name) == "shepherd" && i ? 32 : 24);
            EXPECT_NEAR(solid[i].y, flat[i].y, 30);
            EXPECT_LE(solid[i].radius, flat[i].radius * 1.12 + 4);
            EXPECT_GE(solid[i].radius, flat[i].radius * (i ? 0.65 : 0.3));
        }
    }
}

TEST(long_ebb_cockpit, a_ship_in_front_of_the_world_is_in_front_and_one_behind_it_is_hidden) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto window = cockpit_window();
    const auto direction = json_of("content/cockpit.json").at("scenery").at("directions").at(0);
    const int species = 4;
    // 0: a ship 3,000 units off toward the world; 1: one 40,000 off, behind it (the world stands
    // 20,000 to 30,000 off); 2: no ship.
    const auto picture = [&](int where) {
        cockpit_game game("starspeed_long_ebb_space_ship", bodies::space);
        if (!game.begin())
            return content::image{};
        entt::entity system = entt::null;
        for (const auto entity : game.run.game->world().view<games::star_system_info>())
            if (game.run.game->world().get<games::star_system_info>(entity).name == "Lectern")
                system = entity;
        auto screen = game.run.game->make_combat(species, 1, false, system);
        auto* const combat = dynamic_cast<games::screens::combat_screen*>(screen.get());
        if (!combat)
            return content::image{};
        game.run.session->screens().push(std::move(screen));
        game.walk->run_ticks(2000);
        auto& world = cockpit_game::world_of(*combat);
        int ship = -1;
        for (int i = world.count - 1; i >= 2; --i) {
            auto& b = world.bodies[static_cast<std::size_t>(i)];
            if (b.category == 5 && b.owner == species && ship < 0)
                ship = i;
            else if (b.category == 5 || b.category == 3)
                world.remove(i);
        }
        if (ship < 2)
            return content::image{};
        put_body(world, 0, 0, 0, 0);
        turn_body(world, 0, 0, 0, 0);
        world.bodies[0].speed = 0;
        if (where == 2) {
            world.remove(ship);
        } else {
            const int k = where == 0 ? 3 : 38;
            put_body(world, ship, direction.at(0).get<int>() * k, direction.at(1).get<int>() * k,
                     direction.at(2).get<int>() * k);
            turn_body(world, ship, 0, 0, 0);
            world.bodies[static_cast<std::size_t>(ship)].speed = 0;
            world.bodies[static_cast<std::size_t>(ship)].top_speed = 0;
        }
        game.walk->run_ticks(12);
        return game.walk->picture();
    };
    const auto front = picture(0), behind = picture(1), none = picture(2);
    ASSERT_FALSE(front.pixels.empty());
    ASSERT_FALSE(behind.pixels.empty());
    ASSERT_FALSE(none.pixels.empty());
    EXPECT_GT(differing_pixels(front, none, window), 200) << "the ship in front is drawn";
    EXPECT_EQ(differing_pixels(behind, none, window), 0) << "the ship behind the world is hidden";
}

TEST(long_ebb_cockpit, a_world_in_space_is_lit_on_the_side_the_pack_gives) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game space("starspeed_long_ebb_space_light", bodies::space, without_the_stations);
    cockpit_game bare("starspeed_long_ebb_space_light_none", bodies::none);
    for (auto* game : {&space, &bare})
        ASSERT_TRUE(game->begin());
    const auto window = cockpit_window();
    for (const char* const name : {"lectern", "margin", "anvil"}) {
        SCOPED_TRACE(name);
        const auto with = arrival_picture(space, name, 700);
        const auto without = arrival_picture(bare, name, 700);
        const auto marks = marks_between(with, without, window, 16);
        ASSERT_EQ(marks.size(), 2u);
        const auto& world = marks[1];
        // The brightness of the left third of the world's disc against the right third.
        long left = 0, right = 0;
        for (int y = static_cast<int>(world.y - world.radius); y < world.y + world.radius; ++y)
            for (int x = static_cast<int>(world.x - world.radius); x < world.x + world.radius;
                 ++x) {
                if (at(with, x, y) == at(without, x, y))
                    continue;
                const auto c = at(with, x, y);
                const long luma = c.r + c.g + c.b;
                if (x < world.x - world.radius / 3)
                    left += luma;
                else if (x > world.x + world.radius / 3)
                    right += luma;
            }
        EXPECT_GT(left, right * 12 / 10) << "the sun is to the left";
    }
}

namespace {

/// The pack's direction for each system (an index of `directions`, by the contract).
std::array<int, 3> world_direction_of(const std::string& name) {
    const int picked = name == "harbour"    ? 0
                       : name == "margin"   ? 3
                       : name == "lectern"  ? 0
                       : name == "anvil"    ? 5
                       : name == "slag"     ? 2
                       : name == "shepherd" ? 2
                                            : 4;
    const auto listed = json_of("content/cockpit.json").at("scenery").at("directions");
    const auto& d = listed.at(static_cast<std::size_t>(picked));
    return {d.at(0).get<int>(), d.at(1).get<int>(), d.at(2).get<int>()};
}

/// Points the tug (body 0) along `direction` and puts it `away` units from the middle of the world
/// of that direction, whose place is `world_at` (fine units), with no speed and no drift.
void put_tug_before(games::combat::wide::wide_world& world, const std::array<int, 3>& direction,
                    const games::combat::wide::vec& world_at, double away) {
    const double n =
        std::sqrt(double(direction[0]) * direction[0] + double(direction[1]) * direction[1] +
                  double(direction[2]) * direction[2]);
    auto& tug = world.bodies[0];
    const auto along = [&](int part, int centre) {
        return static_cast<std::int32_t>(std::lround(centre - away * 256.0 * part / n));
    };
    tug.at = tug.previous = {along(direction[0], world_at.x), along(direction[1], world_at.y),
                             along(direction[2], world_at.z)};
    tug.drift = {};
    tug.speed = 0;
    using games::combat::wide::angle;
    const auto heading = games::combat::wide::atan2_turn(direction[1], direction[0]);
    const auto level = static_cast<std::int64_t>(std::lround(
        std::sqrt(double(direction[0]) * direction[0] + double(direction[1]) * direction[1])));
    const auto pitch = games::combat::wide::atan2_turn(level, direction[2]);
    tug.set_angles(heading, pitch, 0);
}

} // namespace

TEST(long_ebb_cockpit,
     flown_at_the_world_the_tug_grows_it_stops_at_the_surface_and_cannot_reach_the_sun) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_probe_fly", bodies::space);
    ASSERT_TRUE(game.begin());
    for (const char* const name : {"harbour", "anvil"}) {
        SCOPED_TRACE(name);
        auto* const cockpit = open_cockpit(game, name);
        ASSERT_NE(cockpit, nullptr);
        game.walk->run_ticks(700); // (the way in)
        auto& world = wide_world_of(*cockpit);
        const auto bodies = scenery_of(*cockpit);
        ASSERT_GE(bodies.size(), 2u);
        const auto world_at = bodies[0]->at;
        const auto sun_at = bodies.back()->at;
        const auto direction = world_direction_of(name);
        put_tug_before(world, direction, world_at, 25000);
        ASSERT_TRUE(press(*game.walk, "key:+")); // (full throttle; the assist is on)
        const std::int64_t least = std::int64_t{5000} * 256 + world.shape_of_body(0).bound;
        std::int64_t nearest = std::int64_t{1} << 40, last = nearest;
        std::int64_t fastest = 0;
        int frames = 0, stopped_at = -1;
        for (; frames < 4000; ++frames) {
            game.walk->run_ticks(4);
            const auto& tug = world.bodies[0];
            const auto gap = games::combat::wide::length({std::int64_t{tug.at.x} - world_at.x,
                                                          std::int64_t{tug.at.y} - world_at.y,
                                                          std::int64_t{tug.at.z} - world_at.z});
            ASSERT_GE(gap, least) << "inside the world at frame " << frames;
            const auto v = world.velocity_of(tug);
            fastest = std::max(fastest, games::combat::wide::length({v.x, v.y, v.z}));
            nearest = std::min(nearest, gap);
            // (Resting on the surface: the gap no longer shrinks.)
            if (stopped_at < 0 && gap < least + 64 * 256 && last - gap < 8)
                stopped_at = frames;
            last = gap;
            if (stopped_at >= 0 && frames > stopped_at + 20)
                break;
        }
        EXPECT_GE(stopped_at, 0) << "it came to the surface";
        EXPECT_LT(nearest - least, 64 * 256);
        // The tug's own top speed carried it: well under the world's radius a frame (a hundredth of
        // it at the old speed; the same share of it as the speeds grew, 11.5 times: a tenth).
        EXPECT_LT(fastest, at_the_ships_speed(5000 * 256 / 100));
        // The sun is a thousand thousand units off, 68,000 across: at the pack's pace of 200 the
        // engines of this tug at its old best speed needed more than 39 minutes of frames to
        // reach its surface; at the shipped speed (11.5 times as fast) it is the 39 minutes over
        // 11.5, about 3.4 (the sun is no longer out of a pilot's reach at full speed).
        const auto sun_gap =
            games::combat::wide::length({std::int64_t{sun_at.x} - world.bodies[0].at.x,
                                         std::int64_t{sun_at.y} - world.bodies[0].at.y,
                                         std::int64_t{sun_at.z} - world.bodies[0].at.z});
        const std::int64_t frames_of_39_minutes = 39 * 60 * 17;
        EXPECT_GT((sun_gap - std::int64_t{68000} * 256) / std::max<std::int64_t>(1, fastest),
                  frames_of_39_minutes * 100 / shipped_ship_speed);
        if (std::getenv("EBB_PROBE_REPORT"))
            std::fprintf(stderr,
                         "PROBE %s: surface after %d frames, top pace %lld fine a frame, sun %lld "
                         "frames off\n",
                         name, stopped_at, static_cast<long long>(fastest),
                         static_cast<long long>((sun_gap - std::int64_t{68000} * 256) /
                                                std::max<std::int64_t>(1, fastest)));
        game.run.session->screens().pop();
    }
}

TEST(long_ebb_cockpit,
     the_world_grows_in_the_window_as_the_tug_nears_it_and_the_close_views_are_shot) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game space("starspeed_long_ebb_probe_grow", bodies::space, without_the_stations);
    cockpit_game bare("starspeed_long_ebb_probe_grow_none", bodies::none);
    for (auto* game : {&space, &bare})
        ASSERT_TRUE(game->begin());
    const auto window = cockpit_window();
    for (const char* const name : {"harbour", "anvil"}) {
        SCOPED_TRACE(name);
        auto* const with = open_cockpit(space, name);
        auto* const without = open_cockpit(bare, name);
        ASSERT_NE(with, nullptr);
        ASSERT_NE(without, nullptr);
        space.walk->run_ticks(700);
        bare.walk->run_ticks(700);
        const auto world_at = scenery_of(*with)[0]->at;
        const auto direction = world_direction_of(name);
        double last = 0;
        for (const double away : {25000.0, 16000.0, 10000.0, 7000.0, 6000.0, 5600.0}) {
            put_tug_before(wide_world_of(*with), direction, world_at, away);
            put_tug_before(wide_world_of(*without), direction, world_at, away);
            space.walk->run_ticks(12);
            bare.walk->run_ticks(12);
            const auto a = space.walk->picture(), b = bare.walk->picture();
            const auto marks = marks_between(a, b, window, 16);
            ASSERT_FALSE(marks.empty()) << away;
            double biggest = 0;
            for (const auto& m : marks)
                biggest = std::max(biggest, m.radius);
            // (Out to 10,000 units: nearer, it fills the window and its width stops growing.)
            if (away >= 10000)
                EXPECT_GT(biggest, last * 1.15) << "it grows as the tug nears: " << away;
            last = biggest;
            shoot(a, std::string("approach_") + name + "_" +
                         std::to_string(static_cast<int>(away)) + ".png");
        }
        space.run.session->screens().pop();
        bare.run.session->screens().pop();
    }
}

namespace {

/// What a fight with a body of scenery moved next to the tug showed.
struct arena_outcome {
    int closest = 1 << 30, moving = 0;
    int inside = 0;           ///< frames of a ship with its middle inside the body's sphere
    int touching = 0;         ///< frames of a ship whose boxes were left in the body's boxes
    std::int64_t deepest = 0; ///< and the deepest it was left in them (fine units)
    bool tug_clear = true;    ///< the tug's own boxes were outside the body's as the fight began
};

/// The radius of the ark's model in the fight's units (her `body_radius`): she is 1.8265 times
/// that long, 31,050 units, thirty of the tug's lengths.
constexpr int ark_radius = 17000;

/// The ark's own hit boxes, as the pack's cockpit record gives them (her sphere if it gives none).
games::combat::wide::shape hull_of_the_ark() {
    const auto record = json_of("content/cockpit.json");
    const auto boxes = games::supply::read_hit_box_list(
        record.at("scenery").at("second").at("places").at("harbour").at("hull"), "cockpit.json",
        "'hull'");
    if (!boxes)
        return games::combat::wide::shape_of({}, ark_radius);
    return games::combat::wide::shape_of(std::span<const games::combat::hit_box>(*boxes),
                                         ark_radius);
}

/// One fight at the system `system` against `species` with the body of scenery number `which`
/// (in the table's order) of `radius` units moved to `world_x` units to the side of the tug (800
/// ahead): how near a ship of the fleet came to the tug, and how many were under way at the end.
/// No ship of the fleet is ever inside the sphere; or, for a body with hit boxes of its own
/// (`hull`), how often and how deep a ship's boxes were left in them is counted.
arena_outcome arena_fight(const char* system, std::size_t which, int radius, int species, int level,
                          int world_x, const games::combat::wide::shape* hull = nullptr) {
    arena_outcome out;
    cockpit_game game("starspeed_long_ebb_probe_arena", bodies::space);
    if (!game.begin())
        return out;
    entt::entity found = entt::null;
    for (const auto entity : game.run.game->world().view<games::star_system_info>())
        if (game.run.game->world().get<games::star_system_info>(entity).name == system)
            found = entity;
    auto screen = game.run.game->make_combat(species, level, false, found);
    auto* const combat = dynamic_cast<games::screens::combat_screen*>(screen.get());
    if (!combat)
        return out;
    game.run.session->screens().push(std::move(screen));
    game.walk->run_ticks(2000); // (the way in)
    auto& world = cockpit_game::world_of(*combat);
    const auto bodies = scenery_of(*combat);
    if (bodies.size() <= which)
        return out;
    auto& sphere = const_cast<games::combat::wide::body&>(*bodies[which]);
    sphere.at = {world_x * 256, 800 * 256, 0};
    const std::int64_t reach = std::int64_t{radius} * 256;
    if (hull)
        out.tug_clear = !games::combat::wide::touch(world.shape_of_body(0), world.pose_of(0), *hull,
                                                    {sphere.at, sphere.facing})
                             .hit;
    for (int frame = 0; frame < 900; ++frame) {
        game.walk->run_ticks(4);
        for (int i = 2; i < world.count; ++i) {
            const auto& b = world.bodies[static_cast<std::size_t>(i)];
            if (b.state() == 0 || b.category != 5 || b.owner < 2)
                continue;
            const auto from_world = games::combat::wide::length(
                {std::int64_t{b.at.x} - sphere.at.x, std::int64_t{b.at.y} - sphere.at.y,
                 std::int64_t{b.at.z} - sphere.at.z});
            if (hull) {
                const auto hit = games::combat::wide::touch(
                    world.shape_of_body(i), world.pose_of(i), *hull, {sphere.at, sphere.facing});
                if (hit.hit) {
                    ++out.touching;
                    out.deepest = std::max(out.deepest, hit.depth);
                }
            } else
                EXPECT_GE(from_world, reach) << "a ship inside the body at frame " << frame;
            out.inside += from_world < reach;
            const auto to_tug =
                games::combat::wide::length({std::int64_t{b.at.x} - world.bodies[0].at.x,
                                             std::int64_t{b.at.y} - world.bodies[0].at.y,
                                             std::int64_t{b.at.z} - world.bodies[0].at.z});
            out.closest = std::min<int>(out.closest, static_cast<int>(to_tug / 256));
            out.moving += frame > 800 && b.speed != 0;
        }
    }
    return out;
}

} // namespace

TEST(long_ebb_cockpit, fights_with_a_world_in_the_arena_leave_no_ship_inside_it_and_none_stuck) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const int species : {2, 3, 4}) {
        for (const int level : {1, 2}) {
            SCOPED_TRACE("species " + std::to_string(species) + " level " + std::to_string(level));
            const auto near_world = arena_fight("Lectern", 0, 5000, species, level, 6500);
            const auto no_world = arena_fight("Lectern", 0, 5000, species, level, 300000);
            // (They come for the tug as they do without a world there: as near, and as lively.)
            EXPECT_LE(near_world.closest, no_world.closest + 1500);
            EXPECT_GT(near_world.moving * 2 + 2, no_world.moving)
                << "no ship is standing against the world";
        }
    }
}

TEST(long_ebb_cockpit, fights_with_the_ark_in_the_arena_leave_no_ship_inside_her_and_none_stuck) {
    SKIP_WITHOUT_LARGE_FILES();
    // (The ark is the second of Harbour's bodies, after its world. She is her own hit boxes, not
    // the sphere of her model's radius, 17,000 units: a ship may be inside the sphere, and none is
    // left in a box. Her middle is put 4,500 units to the tug's side: the tug is then alongside
    // her, inside the sphere and outside her boxes.)
    const auto hull = hull_of_the_ark();
    int inside = 0;
    for (const int species : {2, 3, 4}) {
        for (const int level : {1, 2}) {
            SCOPED_TRACE("species " + std::to_string(species) + " level " + std::to_string(level));
            const auto near_ark =
                arena_fight("Harbour", 1, ark_radius, species, level, 4500, &hull);
            const auto no_ark =
                arena_fight("Harbour", 1, ark_radius, species, level, 300000, &hull);
            EXPECT_TRUE(near_ark.tug_clear) << "the tug began outside her boxes";
            // (They come for the tug as they do without her there: as near, and as lively.)
            EXPECT_LE(near_ark.closest, no_ark.closest + 1500);
            EXPECT_GT(near_ark.moving * 2 + 2, no_ark.moving)
                << "no ship is standing against the ark";
            inside += near_ark.inside;
            // (A frame may leave a ship a fine unit into a box, by the rounding of its turn after
            // it was put out: never as much as a whole unit, and in few of the 900 frames; a
            // hammer that turns along her hull is so left in nine.)
            EXPECT_LT(near_ark.deepest, 256) << "a ship was left in her boxes";
            // (A spark that keeps its velocity slides along her a little longer.)
            EXPECT_LE(near_ark.touching, 20);
        }
    }
    EXPECT_GT(inside, 0) << "some ship flew where the sphere was";
}

namespace {

/// The pack's cockpit record with the ark taken out: Harbour then has its world and sun only.
void without_the_ark(json& record) {
    record.at("scenery").erase("second");
}

/// Where the ark's middle should be at Harbour in whole units from where the ship arrives, by the
/// contract and in floating point: the world's middle (`world_distance` along the direction) moved
/// by `place` as a level ship that faces the world sees it, scaled by the ratio of the world's
/// distance to `resting` (the world is seen by a mesh's half focal length, and so stands half as
/// far as its disc's distance).
std::array<double, 3> contract_place_of_the_ark(const json& scenery) {
    const auto listed = scenery.at("directions").at(0);
    const double dx = listed.at(0).get<double>(), dy = listed.at(1).get<double>(),
                 dz = listed.at(2).get<double>();
    const double n = std::sqrt(dx * dx + dy * dy + dz * dz);
    const std::array<double, 3> d{dx / n, dy / n, dz / n};
    // right = d x up, made of length 1; above = right x d
    std::array<double, 3> right{d[1], -d[0], 0};
    const double r = std::sqrt(right[0] * right[0] + right[1] * right[1]);
    right = {right[0] / r, right[1] / r, 0};
    const std::array<double, 3> above{right[1] * d[2] - right[2] * d[1],
                                      right[2] * d[0] - right[0] * d[2],
                                      right[0] * d[1] - right[1] * d[0]};
    const auto place = scenery.at("second").at("places").at("harbour").at("place");
    const double world = scenery.at("bodies").at("world_distance").get<double>();
    const double k = world / scenery.at("distances").at("resting").get<double>();
    std::array<double, 3> out{};
    for (std::size_t i = 0; i < 3; ++i)
        out[i] = world * d[i] +
                 k * (place.at(0).get<double>() * right[i] + place.at(1).get<double>() * above[i] -
                      place.at(2).get<double>() * d[i]);
    return out;
}

/// Turns the tug (body 0) to face `target` (fine units) from where it is, with no speed or drift.
void aim_tug_at(games::combat::wide::wide_world& world, const games::combat::wide::vec& target) {
    auto& tug = world.bodies[0];
    const std::int64_t dx = (std::int64_t{target.x} - tug.at.x) / 256,
                       dy = (std::int64_t{target.y} - tug.at.y) / 256,
                       dz = (std::int64_t{target.z} - tug.at.z) / 256;
    const auto level = static_cast<std::int64_t>(std::lround(std::sqrt(double(dx * dx + dy * dy))));
    tug.set_angles(games::combat::wide::atan2_turn(dy, dx),
                   games::combat::wide::atan2_turn(level, dz), 0);
    tug.drift = {};
    tug.speed = 0;
    tug.spin = {};
}

} // namespace

TEST(long_ebb_cockpit, the_pack_places_harbours_ark_as_the_cockpit_records_second_body) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto scenery = json_of("content/cockpit.json").at("scenery");
    // The live record holds what the art job staged, key for key.
    const auto staged = json_of("tools/scenery_next.json").at("scenery");
    EXPECT_EQ(scenery.at("second"), staged.at("second"));
    EXPECT_EQ(scenery.at("models"), staged.at("models"));
    const auto& ark = scenery.at("second").at("places").at("harbour");
    EXPECT_EQ(ark.at("body_radius"), ark_radius);
    EXPECT_EQ(ark.at("place"), (json{-56000, -5000, -1200}));
    EXPECT_EQ(ark.at("model"), "ark");
    EXPECT_EQ(ark.at("picture"), "harbour_ark");
    EXPECT_EQ(ark.at("turn_seconds"), 0);
    EXPECT_EQ(ark.at("turned"), 12124);
    EXPECT_EQ(ark.at("light"), scenery.at("models").at("places").at("harbour").at("light"))
        << "both are lit from the same side";

    cockpit_game game("starspeed_long_ebb_ark_placed", bodies::space);
    cockpit_game bare("starspeed_long_ebb_ark_none", bodies::space, without_the_ark);
    for (auto* g : {&game, &bare})
        ASSERT_TRUE(g->begin());
    auto* const cockpit = open_cockpit(game, "harbour");
    auto* const alone = open_cockpit(bare, "harbour");
    ASSERT_NE(cockpit, nullptr);
    ASSERT_NE(alone, nullptr);
    // The world, the ark, then the sun; without her key, the world and the sun.
    const auto bodies = scenery_of(*cockpit);
    ASSERT_EQ(bodies.size(), 3u);
    ASSERT_EQ(scenery_of(*alone).size(), 2u);
    EXPECT_EQ(bodies[0]->radius, 5000);
    EXPECT_EQ(bodies[2]->radius, 68000);
    const auto& body = *bodies[1];
    EXPECT_EQ(body.radius, ark_radius);
    EXPECT_EQ(body.kind, 1) << "she is solid";
    EXPECT_EQ(body.spin.z, 0) << "she lies still";
    EXPECT_EQ(body.category, 8);
    // Where the contract puts her, to within a unit.
    const auto expected = contract_place_of_the_ark(scenery);
    EXPECT_NEAR(body.at.x / 256.0, expected[0], 1.5);
    EXPECT_NEAR(body.at.y / 256.0, expected[1], 1.5);
    EXPECT_NEAR(body.at.z / 256.0, expected[2], 1.5);
    // She stands 38,000 units off, thirty-one degrees to the left of the tug's heading and five
    // below it, where the window shows her whole beside the sun and the world, and beyond the
    // place the world is drawn at: off the world's place by half her `place` (the world is seen by
    // half the disc's focal length and stands half as far), and not in the ship's way at the start.
    const auto from_world = std::sqrt(std::pow(double(body.at.x - bodies[0]->at.x), 2) +
                                      std::pow(double(body.at.y - bodies[0]->at.y), 2) +
                                      std::pow(double(body.at.z - bodies[0]->at.z), 2)) /
                            256.0;
    EXPECT_NEAR(from_world, 28118.0, 2.0);
    EXPECT_NEAR(units_away(body.at), 38021.0, 3.0);
    EXPECT_NEAR(std::atan2(double(body.at.x), double(body.at.y)) * 180.0 / std::numbers::pi, -31.0,
                0.1);
    EXPECT_LT(cosine_between(body.at, {300, 1000, -40}), 0.7) << "she is well clear of the world";
    // (A flight of four minutes at the tug's nine units a frame, 17.5 frames a second.)
    EXPECT_LE(units_away(body.at), 40000.0);
    // The tug's own boxes are far outside hers where it arrives.
    EXPECT_GT(units_away(body.at), 1.8265 / 2 * ark_radius + 10000.0);
    // The other systems have nothing of the kind.
    for (const char* name : {"margin", "slag", "lowwater"}) {
        auto* const other = open_cockpit(game, name);
        ASSERT_NE(other, nullptr);
        EXPECT_EQ(scenery_of(*other).size(), 2u) << name;
        game.run.session->screens().pop();
    }
    game.run.session->screens().pop();
    bare.run.session->screens().pop();
}

TEST(long_ebb_cockpit,
     at_harbours_arrival_the_ark_stands_large_to_the_left_and_covers_neither_sun_nor_world) {
    SKIP_WITHOUT_LARGE_FILES();
    // The pack as it ships, the same with the ark taken out, and with no bodies at all.
    cockpit_game with("starspeed_long_ebb_ark_look", bodies::live);
    cockpit_game without("starspeed_long_ebb_ark_look_none", bodies::live, without_the_ark);
    cockpit_game bare("starspeed_long_ebb_ark_look_bare", bodies::none);
    for (auto* g : {&with, &without, &bare})
        ASSERT_TRUE(g->begin());
    const auto window = cockpit_window();
    const auto all = arrival_picture(with, "harbour", 700);
    const auto pair = arrival_picture(without, "harbour", 700);
    const auto sky = arrival_picture(bare, "harbour", 700);
    ASSERT_FALSE(all.pixels.empty());
    ASSERT_FALSE(pair.pixels.empty());
    ASSERT_FALSE(sky.pixels.empty());
    shoot(all, "ark_arrival.png");
    // Without her: the sun and the world, the two widest of what the bodies add to the sky (the
    // stars are not the same without bodies), the sun to the left.
    auto others = marks_between(pair, sky, window, 16);
    ASSERT_GE(others.size(), 2u);
    std::ranges::sort(others,
                      [](const body_mark& a, const body_mark& b) { return a.radius > b.radius; });
    const auto &sun = others[0].x < others[1].x ? others[0] : others[1],
               &world = others[0].x < others[1].x ? others[1] : others[0];
    EXPECT_GT(world.radius, 2 * sun.radius);
    EXPECT_GT(sun.radius, 20);
    // What she adds to the picture is all to the left of the sun (so the sun and the world are as
    // they are without her), and inside the window with room to spare: nothing of her is cut by
    // its edge.
    int left = 1 << 20, right = -1, top = 1 << 20, bottom = -1;
    for (int y = 2 * window.y; y < 2 * (window.y + window.h); ++y)
        for (int x = 2 * window.x; x < 2 * (window.x + window.w); ++x)
            if (!(at(all, x, y) == at(pair, x, y))) {
                left = std::min(left, x), right = std::max(right, x);
                top = std::min(top, y), bottom = std::max(bottom, y);
            }
    ASSERT_GE(right, 0);
    EXPECT_LT(right, sun.x - sun.radius - 40) << "she is clear of the sun";
    EXPECT_GT(left, 2 * window.x + 40);
    EXPECT_GT(top, 2 * window.y + 40);
    EXPECT_LT(bottom, 2 * (window.y + window.h) - 40);
    // She reads large: wider than the world's ball and more than twice the width she had when she
    // was 1,826 units long and 10,100 off (some 180 of the picture's pixels, and 60 high).
    EXPECT_GT(right - left, 2 * world.radius);
    EXPECT_GT(right - left, 360);
    // (Her great ring, 13,400 units across, seen from off her bow, is the height of her: 403
    // of the picture's pixels, with the glow of the lamps of the sails' housings at its top and
    // its foot. Nothing stands over it: she has no mast, her sails are in the ring.)
    EXPECT_GT(bottom - top, 390) << "(her ring, seen from off her bow)";
    EXPECT_LT(bottom - top, 415) << "(and nothing stands over her ring)";
    if (std::getenv("EBB_PROBE_REPORT"))
        std::fprintf(stderr, "PROBE arrival: she is %d pixels wide and %d high\n", right - left,
                     bottom - top);
}

TEST(long_ebb_cockpit, the_ark_is_drawn_in_the_fights_space_and_grows_as_the_tug_nears) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game with("starspeed_long_ebb_ark_draw", bodies::space);
    cockpit_game without("starspeed_long_ebb_ark_draw_none", bodies::space, without_the_ark);
    for (auto* g : {&with, &without})
        ASSERT_TRUE(g->begin());
    const auto window = cockpit_window();
    auto* const a = open_cockpit(with, "harbour");
    auto* const b = open_cockpit(without, "harbour");
    ASSERT_NE(a, nullptr);
    ASSERT_NE(b, nullptr);
    with.walk->run_ticks(700);
    without.walk->run_ticks(700);
    const auto ark_at = scenery_of(*a)[1]->at;
    int last = 0;
    // From the arrival (38,000 off) in to near her bow.
    for (const double away : {38000.0, 30000.0, 24000.0, 19000.0, 15000.0}) {
        for (auto* g : {&with, &without}) {
            auto* c = g == &with ? a : b;
            auto& world = wide_world_of(*c);
            auto& tug = world.bodies[0];
            // On the line from the ark's middle to the arrival point, `away` from her middle.
            const double reach = units_away(ark_at);
            tug.at = tug.previous = {
                static_cast<std::int32_t>(std::lround(ark_at.x - ark_at.x * away / reach)),
                static_cast<std::int32_t>(std::lround(ark_at.y - ark_at.y * away / reach)),
                static_cast<std::int32_t>(std::lround(ark_at.z - ark_at.z * away / reach))};
            aim_tug_at(world, ark_at);
        }
        with.walk->run_ticks(12);
        without.walk->run_ticks(12);
        const auto p = with.walk->picture(), q = without.walk->picture();
        const int shown = differing_pixels(p, q, window);
        EXPECT_GT(shown, last) << "she grows as the tug nears: " << away;
        last = shown;
        shoot(p, "ark_approach_" + std::to_string(static_cast<int>(away)) + ".png");
        if (std::getenv("EBB_PROBE_REPORT")) {
            // What a frame's picture costs with her in view and without her, from here.
            const auto cost = [](cockpit_game& g) {
                const auto begun = std::chrono::steady_clock::now();
                for (int n = 0; n < 40; ++n)
                    (void)g.walk->picture();
                return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() -
                                                                 begun)
                           .count() /
                       40.0;
            };
            const double with_her = cost(with), bare = cost(without);
            std::fprintf(stderr,
                         "PROBE ark picture: %d units off, %.3f ms a frame with her, %.3f without "
                         "(%d pixels of her)\n",
                         static_cast<int>(away), with_her, bare, shown);
        }
    }
    if (std::getenv("EBB_PROBE_REPORT")) {
        // Broadside: 8,000 units off her right side, facing her middle, where she fills the
        // window from side to side.
        const auto off = games::combat::wide::rotate(scenery_of(*a)[1]->facing,
                                                     {std::int64_t{8000} * 256, 0, 0});
        for (auto* g : {&with, &without}) {
            auto& world = wide_world_of(*(g == &with ? a : b));
            world.bodies[0].at =
                world.bodies[0].previous = {static_cast<std::int32_t>(ark_at.x + off.x),
                                            static_cast<std::int32_t>(ark_at.y + off.y),
                                            static_cast<std::int32_t>(ark_at.z + off.z)};
            aim_tug_at(world, ark_at);
            g->walk->run_ticks(12);
        }
        const auto frame_of = [](cockpit_game& g) {
            const auto begun = std::chrono::steady_clock::now();
            for (int n = 0; n < 40; ++n)
                (void)g.walk->picture();
            return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() -
                                                             begun)
                       .count() /
                   40.0;
        };
        const double with_her = frame_of(with), bare = frame_of(without);
        std::fprintf(stderr,
                     "PROBE ark picture: broadside 8000 units off, %.3f ms a frame with her, %.3f "
                     "without\n",
                     with_her, bare);
        shoot(with.walk->picture(), "ark_broadside_8000.png");
    }
    with.run.session->screens().pop();
    without.run.session->screens().pop();
}

TEST(long_ebb_cockpit, flown_at_the_ark_from_the_arrival_the_tug_reaches_her_and_rests_on_her) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_probe_ark", bodies::space);
    ASSERT_TRUE(game.begin());
    auto* const cockpit = open_cockpit(game, "harbour");
    ASSERT_NE(cockpit, nullptr);
    game.walk->run_ticks(700); // (the way in)
    auto& world = wide_world_of(*cockpit);
    const auto bodies = scenery_of(*cockpit);
    ASSERT_EQ(bodies.size(), 3u);
    const auto ark_at = bodies[1]->at;
    // From the arrival point (where the ship comes out of the drive), still, facing her.
    auto& tug = world.bodies[0];
    tug.at = tug.previous = {};
    aim_tug_at(world, ark_at);
    ASSERT_TRUE(press(*game.walk, "key:+")); // (full throttle; the assist is on)
    // (A sphere of her model's radius, 17,000 units, would hold the tug with its middle `least`
    // from hers. She is her own hit boxes: the tug comes on inside the sphere and rests against
    // her hull.)
    const std::int64_t least = std::int64_t{ark_radius} * 256 + world.shape_of_body(0).bound;
    const auto hull = hull_of_the_ark();
    const games::combat::wide::pose ark_pose{ark_at, bodies[1]->facing};
    const auto gap_now = [&] {
        return games::combat::wide::length({std::int64_t{tug.at.x} - ark_at.x,
                                            std::int64_t{tug.at.y} - ark_at.y,
                                            std::int64_t{tug.at.z} - ark_at.z});
    };
    const std::int64_t start_gap = gap_now();
    EXPECT_NEAR(start_gap / 256.0, 38021.0, 3.0);
    std::int64_t nearest = start_gap, last = start_gap, fastest = 0;
    int frames = 0, stopped_at = -1, still = 0;
    for (; frames < 8000; ++frames) {
        game.walk->run_ticks(4);
        const auto gap = gap_now();
        ASSERT_FALSE(
            games::combat::wide::touch(world.shape_of_body(0), world.pose_of(0), hull, ark_pose)
                .hit)
            << "in the ark's boxes at frame " << frames;
        const auto v = world.velocity_of(tug);
        fastest = std::max(fastest, games::combat::wide::length({v.x, v.y, v.z}));
        nearest = std::min(nearest, gap);
        // (Resting on her hull: the gap no longer shrinks, for longer than the frames the game's
        // clock leaves out.)
        still = gap < least && last - gap < 8 ? still + 1 : 0;
        if (stopped_at < 0 && still >= 12)
            stopped_at = frames;
        last = gap;
        if (stopped_at >= 0 && frames > stopped_at + 20)
            break;
    }
    EXPECT_GE(stopped_at, 0) << "it came to her hull";
    // (Flown at her middle from the arrival, which is off her bow, it meets her hull with its own
    // bow, which is 534 units ahead of its middle: well inside where a sphere would hold it, and
    // not at her middle, which is 1,768 units or more inside her hull (her back and her bottom
    // are that far from her axis, her flanks 2,100).)
    EXPECT_LT(nearest, least - std::int64_t{5000} * 256) << "a sphere is not what stopped it";
    EXPECT_GT(nearest, std::int64_t{1768} * 256);
    // No tunnelling: the tug's pace is less than her thinnest box a frame (her spokes, 398
    // units through). At the old top speed it was a ninth
    // of that (the bound was 100 units a frame); at the shipped speed a frame of the tug at its top
    // is 259 units, a little less than the box, and the checks above (in none of her boxes in any
    // frame, and at rest on her hull) are what say that it did not go through.
    EXPECT_LT(fastest, std::int64_t{300} * 256);
    // The world is far from her: 28,000 units, where this pack's bodies are in the fight's space.
    EXPECT_GT(units_away(bodies[0]->at) - 5000.0, 10000.0);
    if (std::getenv("EBB_PROBE_REPORT"))
        std::fprintf(stderr,
                     "PROBE ark: at her hull after %d frames, %lld fine from her middle, top pace "
                     "%lld fine a frame\n",
                     stopped_at, static_cast<long long>(nearest), static_cast<long long>(fastest));
    game.run.session->screens().pop();
}

namespace {

/// The ark among a fight's bodies of scenery (the one of her radius), or null.
const games::combat::wide::body* ark_of(const games::screens::combat_screen& cockpit) {
    for (const auto* body : scenery_of(cockpit))
        if (body->radius == ark_radius)
            return body;
    return nullptr;
}

/// A place given in the ark's own frame (x to her right, y to her bow, z up; whole units) in the
/// fight's space (fine units).
games::combat::wide::vec from_the_arks_frame(const games::combat::wide::body& ark, std::int64_t x,
                                             std::int64_t y, std::int64_t z) {
    const auto off = games::combat::wide::rotate(ark.facing, {x * 256, y * 256, z * 256});
    return {static_cast<std::int32_t>(ark.at.x + off.x),
            static_cast<std::int32_t>(ark.at.y + off.y),
            static_cast<std::int32_t>(ark.at.z + off.z)};
}

std::int64_t fine_between(const games::combat::wide::vec& a, const games::combat::wide::vec& b) {
    return games::combat::wide::length(
        {std::int64_t{a.x} - b.x, std::int64_t{a.y} - b.y, std::int64_t{a.z} - b.z});
}

/// A hand on the throttle that brings the tug, flown straight at a docking mark from rest, to rest
/// at the mark: full throttle (pressed by the caller), then the throttle shut as late as the
/// engines can still stop the tug `slack` units short of the mark, then, when it is at rest, one
/// step of the throttle key to creep the rest of the way, and the throttle shut again where the
/// engines stop it at the mark. At the shipped speeds a frame of the tug at its top is 258 units
/// and the dock asks for 40, so the stop from full speed cannot be as exact as the frames it is
/// asked in: the last of the way is a crawl, as a pilot flies it (`tools/speed_report.md`).
struct dock_hand {
    int stage = 0; ///< 0 full throttle, 1 coasting to rest short of the mark, 2 creeping, 3 shut
    std::int64_t slack = 400; ///< units short of the mark that the first stop aims at
    std::int64_t best = 0;    ///< the nearest the creep has been to the mark (fine units)
    int stalled = 0;          ///< frames the creep has gone no nearer

    /// Shift with the down key shuts the throttle.
    static void shut(games::headless_run& walk) {
        walk.feed(key("key:left_shift", true));
        press(walk, "key:_");
        walk.feed(key("key:left_shift", false));
    }

    /// The decision after a frame: `left` fine units from the mark, `pace` fine units a frame.
    void step(games::headless_run& walk, const games::combat::wide::wide_world& world,
              std::int64_t left, std::int64_t pace) {
        // (The engines stop it as hard as the thrust, but the retro thrusters catch up at
        // `throttle_catch_up` a frame when the pack gives it.)
        std::int64_t brake = world.thrust_of_player();
        if (world.numbers().throttle_catch_up > 0)
            brake = std::min<std::int64_t>(brake, world.numbers().throttle_catch_up);
        const std::int64_t stop = pace * pace / (2 * std::max<std::int64_t>(1, brake));
        if (stage == 0 && left <= stop + 2 * pace + slack * 256) {
            shut(walk);
            stage = 1;
        } else if (stage == 1 && pace == 0) {
            press(walk, "key:=");
            stage = 2;
            best = left;
        } else if (stage == 2) {
            stalled = left < best - 64 ? 0 : stalled + 1;
            best = std::min(best, left);
            // (Held off by a hull that is not the dock's, it goes no nearer: it is shut then too.)
            if (left <= stop + 2 * pace || stalled > 60) {
                shut(walk);
                stage = 3;
            }
        }
    }

    /// Whether the throttle has been shut at the mark and the tug is at rest.
    bool done(std::int64_t pace) const { return stage == 3 && pace == 0; }
};

} // namespace

TEST(long_ebb_cockpit, the_arks_boxes_hold_her_hull_and_leave_her_gaps_open) {
    SKIP_WITHOUT_LARGE_FILES();
    namespace wide = games::combat::wide;
    const auto record = json_of("content/cockpit.json");
    const auto& ark = record.at("scenery").at("second").at("places").at("harbour");
    const auto boxes = games::supply::read_hit_box_list(ark.at("hull"), "cockpit.json", "'hull'");
    ASSERT_TRUE(boxes.has_value());
    EXPECT_EQ(boxes->size(), 62u);
    const auto hull = wide::shape_of(std::span<const games::combat::hit_box>(*boxes), ark_radius);
    // Every box is within her model's circle, or little beyond it (her ends are 15,525 off; the
    // bound is counted from each box's middle and half diagonal, so it is a little over).
    EXPECT_LT(hull.bound, std::int64_t{ark_radius} * 11 / 10 * 256);
    // A probe of two units' half side, square to her, at places of her model (tools/ark_mk2.py:
    // one unit of hers is 2,210 here, her middle is the middle of her length, x is to her right,
    // y to her bow and z up).
    const auto probe = wide::shape_of({}, 2);
    const auto touched = [&](int x, int y, int z) {
        wide::pose at;
        at.at = {x * 256, y * 256, z * 256};
        return wide::touch(probe, at, hull, wide::pose{}).hit;
    };
    struct place {
        const char* what;
        int x, y, z;
    };
    const place solid[] = {
        {"her right flank abaft the airlock", 2090, -3000, 0},
        {"her left flank", -2090, 3000, 500},
        {"her back", 0, -6500, 1760},
        {"her bottom", 0, 10500, -1760},
        {"her right shoulder", 1700, -3000, 1320},
        {"her left shoulder", -1700, 6000, 1320},
        {"her right bilge", 1700, 3000, -1320},
        {"her left bilge", -1700, -3000, -1320},
        {"her flank where the wound is (the wound is not open)", 2090, 8000, 300},
        {"the band abaft the airlock", 2185, -1238, 0},
        {"the band before the airlock", 2185, 2873, 0},
        {"the after deckhouse", 0, -4000, 2150},
        {"its second tier", 0, -4000, 2400},
        {"the forward deckhouse", 0, 4500, 2150},
        {"the deckhouse on her bow", 0, 12400, 2100},
        {"the keel under her", 0, 0, -2150},
        {"the bow, its first step", 1900, 12000, 0},
        {"the bow, its last step", 0, 14500, 700},
        {"her nose", 0, 15400, -300},
        {"the airlock's collar", 2135, 818, 0},
        {"the collar's forward edge", 2135, 1400, 0},
        {"the hub", 0, -8398, 2300},
        {"the ring, an eighth up from her right", 4454, -8398, 4454},
        {"the ring, at its top", 0, -8398, 6298},
        {"the ring, low on her left", -5612, -8398, -2859},
        {"the spoke up", 0, -8398, 4000},
        {"the spoke down", 0, -8398, -4000},
        {"the spoke to her right", 4000, -8398, 0},
        {"the spoke to her left", -4000, -8398, 0},
        {"the sail's housing in the ring's top, beside the spoke", 800, -8398, 5500},
        {"the housing on her right, abaft the ring's own width", 5500, -9000, 0},
        {"the housing on her left", -5500, -8398, 800},
        {"the housing under her", -800, -8398, -5500},
        {"the upper bell", 0, -15000, 2300},
        {"the lower bell", 0, -15000, -2300},
        {"the bell on her right", 2300, -15000, 0},
        {"the bell on her left", -2300, -15000, 0},
        {"the upper nacelle", 0, -11000, 1500},
        {"the drive's core, between the nacelles", 700, -12000, 700},
    };
    for (const auto& p : solid)
        EXPECT_TRUE(touched(p.x, p.y, p.z)) << p.what;
    // What a sphere of her radius would shut and her boxes leave open.
    const place open[] = {
        {"where the tug lies at the airlock", 2529, 832, -28},
        {"between the tug and the collar", 2250, 832, 0},
        {"off her flank before the collar", 2135, 1700, 0},
        {"off her flank over the collar", 2135, 818, 800},
        {"off her right flank by the wound", 2300, 8000, 0},
        {"off her right flank between the bands", 2185, 0, 600},
        {"over her back, before the after deckhouse", 0, -1850, 2300},
        {"over her back, where the mast's mount stood", 900, -331, 2000},
        {"where the mast stood", 0, -331, 5500},
        {"where the furled sail lay", 0, 3000, 5415},
        {"in the ring, beside a housing", 2000, -8398, 5000},
        {"abaft a housing", 800, -9300, 5500},
        {"under her keel, where the old hall was", 119, 497, -2928},
        {"under her at the mast's place", 0, -331, -6000},
        {"between the hub and the ring", 3000, -8398, 3000},
        {"abaft the ring", 4454, -9400, 4454},
        {"before the ring", 4454, -7300, 4454},
        {"between two bells", 1800, -15000, 1800},
        {"astern of the bells", 0, -15700, 0},
        {"off her right side", 8000, 0, 0},
        {"ahead of her nose", 0, 16000, 0},
    };
    for (const auto& p : open) {
        EXPECT_FALSE(touched(p.x, p.y, p.z)) << p.what;
        EXPECT_LT(std::int64_t{p.x} * p.x + std::int64_t{p.y} * p.y + std::int64_t{p.z} * p.z,
                  std::int64_t{ark_radius} * ark_radius)
            << p.what << " is in the sphere";
    }
    // The docking place is beside the airlock, and the tug as it lies there touches none of her
    // boxes: the approach's leave to pass her hull is not what lets it lie there.
    const auto& dock = ark.at("dock");
    EXPECT_EQ(dock.at("at"), (json{2529, 832, -28}));
    EXPECT_EQ(dock.at("turn"), (json{-32768, 0, 0}));
    EXPECT_EQ(dock.at("tolerance"), 40);
    EXPECT_EQ(dock.at("approach"), 120);
    EXPECT_EQ(dock.at("speed"), 2);
    EXPECT_EQ(dock.at("lined"), 2048) << "(eleven degrees)";
    EXPECT_EQ(dock.at("hold"), 15);
    const auto turn = [&](std::size_t k) {
        return static_cast<wide::angle>(
                   static_cast<std::uint16_t>(dock.at("turn").at(k).get<int>()))
               << 16;
    };
    const auto tug_boxes = games::supply::read_hit_box_list(
        json_of("content/hit_boxes.json").at("player").at(1), "hit_boxes.json", "the tug");
    ASSERT_TRUE(tug_boxes.has_value());
    const auto tug = wide::shape_of(std::span<const games::combat::hit_box>(*tug_boxes), 1);
    wide::pose docked;
    docked.at = {dock.at("at").at(0).get<int>() * 256, dock.at("at").at(1).get<int>() * 256,
                 dock.at("at").at(2).get<int>() * 256};
    docked.facing = wide::from_angles(turn(0), turn(1), turn(2));
    EXPECT_FALSE(wide::touch(tug, docked, hull, wide::pose{}).hit);
    // (Its nose is to her stern, its up is hers, and so its right side is to her.)
    EXPECT_LT(docked.facing[4], -wide::one + 1024);
    EXPECT_GT(docked.facing[8], wide::one - 1024);
    EXPECT_LT(docked.facing[0], -wide::one + 1024);
    // The tug is 1,040 long, 430 wide and 373 high. It lies alongside her right flank, which is
    // 2,100 units from her axis: its right side, 215 from its middle, is 170 units off the face
    // of the airlock's collar (x 2,144; the collar is 1,326 long and high about y 818, z 0, and
    // the tug's boxes are as far before the airlock's middle as abaft it and as far above it as
    // below). Moved toward her by less than that it is clear, and by more it is in the collar.
    const auto moved = [&](int x, int y, int z) {
        auto at = docked;
        at.at.x += x * 256, at.at.y += y * 256, at.at.z += z * 256;
        return wide::touch(tug, at, hull, wide::pose{}).hit;
    };
    EXPECT_FALSE(moved(-(170 - 8), 0, 0)) << "the collar";
    EXPECT_TRUE(moved(-(170 + 8), 0, 0)) << "the collar";
    // Nothing else of hers is near it: it is clear all the way out to her right, all the way
    // toward her bow, down her right side (the way it comes in by: past the band before the
    // airlock, the wound, the band at her bow and the bow itself), and a long way up, down and
    // toward her stern.
    for (int out = 0; out <= 6000; out += 250)
        EXPECT_FALSE(moved(out, 0, 0)) << out << " units out of the mark to her right";
    for (int ahead = 0; ahead <= 24000; ahead += 250)
        EXPECT_FALSE(moved(0, ahead, 0)) << ahead << " units from the mark toward her bow";
    for (int off = 0; off <= 3000; off += 250) {
        EXPECT_FALSE(moved(0, 0, off)) << off << " units over the mark";
        EXPECT_FALSE(moved(0, 0, -off)) << off << " units under the mark";
        EXPECT_FALSE(moved(0, -off, 0)) << off << " units from the mark toward her stern";
    }
    // With the tolerance's 40 units (toward her, and along her and up or down) and the eleven
    // degrees of a docked tug it is still clear of the collar and of her flank.
    for (const int yaw : {-2048, 2048})
        for (const int pitch : {-2048, 2048})
            for (const int side : {-40, 40}) {
                auto at = docked;
                at.facing = wide::from_angles(
                    static_cast<wide::angle>(static_cast<std::uint16_t>(-32768 + yaw)) << 16,
                    static_cast<wide::angle>(static_cast<std::uint16_t>(pitch)) << 16, 0);
                at.at.x -= 40 * 256, at.at.y += side * 256, at.at.z += side * 256;
                EXPECT_FALSE(wide::touch(tug, at, hull, wide::pose{}).hit)
                    << yaw << " " << pitch << " " << side;
            }
}

TEST(long_ebb_cockpit, the_three_stations_are_larger_than_the_ark_and_each_has_boxes_and_a_bay) {
    SKIP_WITHOUT_LARGE_FILES();
    namespace wide = games::combat::wide;
    const auto record = json_of("content/stations.json");
    const auto set = json_of("models/bodies.json").at("meshes");
    ASSERT_EQ(record.size(), 3u);
    // A probe's places are in hit box units (16 of the fight's), in the station's frame: x to its
    // right, y along its spine, z up. `chord_end` is on a hoop near the end of one of its straight
    // pieces (a box rolled the wrong way would not hold it), `open` inside that hoop, between its
    // spokes.
    struct station {
        const char* system;
        const char* model;
        int longest;
        std::size_t boxes;
        std::array<int, 3> chord_end, open;
    };
    for (const auto& s :
         {station{"lectern", "lectern_station", 64320, 61, {-1111, 168, 73}, {-809, 168, 217}},
          station{"anvil", "anvil_station", 90240, 55, {-1469, -103, 368}, {-1031, -103, 427}},
          station{
              "shepherd", "shepherd_station", 45650, 63, {-1320, 219, 87}, {-1057, 219, 283}}}) {
        ASSERT_TRUE(record.contains(s.system)) << s.system;
        const auto& body = record.at(s.system);
        EXPECT_EQ(body.at("model"), s.model);
        EXPECT_TRUE(
            std::ranges::any_of(set, [&](const json& m) { return m.at("name") == s.model; }))
            << s.model << " is a mesh of the set of bodies";
        // Larger than the ark (31,050 units long): from 40,000 to 400,000 units at its longest.
        const auto size = body.at("size").get<std::array<int, 3>>();
        EXPECT_EQ(std::ranges::max(size), s.longest) << s.system;
        EXPECT_GE(std::ranges::max(size), 40000) << s.system;
        EXPECT_LE(std::ranges::max(size), 400000) << s.system;
        EXPECT_LE(std::ranges::max(size), 2 * body.at("body_radius").get<int>()) << s.system;
        // Its boxes are whole numbers of sixteen units, and read as any model's boxes do.
        ASSERT_EQ(body.at("hull_unit"), 16) << s.system;
        const auto boxes =
            games::supply::read_hit_box_list(body.at("hull"), "stations.json", "'hull'");
        ASSERT_TRUE(boxes.has_value()) << s.system << ": " << boxes.error().message;
        EXPECT_EQ(boxes->size(), s.boxes) << s.system;
        EXPECT_LE(boxes->size(), 64u) << s.system;
        const int radius = body.at("body_radius").get<int>() / 16;
        const auto hull = wide::shape_of(std::span<const games::combat::hit_box>(*boxes), radius);
        // (The bound is counted from each box's middle and half diagonal, so it is a little over.)
        EXPECT_LT(hull.bound, std::int64_t{radius} * 12 / 10 * 256) << s.system;
        const auto probe = wide::shape_of({}, 2);
        const auto touched = [&](int x, int y, int z) {
            wide::pose at;
            at.at = {x * 256, y * 256, z * 256};
            return wide::touch(probe, at, hull, wide::pose{}).hit;
        };
        EXPECT_TRUE(touched(0, 0, 0)) << s.system << ": its spine";
        EXPECT_TRUE(touched(s.chord_end[0], s.chord_end[1], s.chord_end[2])) << s.system;
        EXPECT_FALSE(touched(s.open[0], s.open[1], s.open[2])) << s.system;
        // The bay is 2,000 deep, 912 wide and 800 high, open to the right (the tug is 1,040 long,
        // 430 wide and 373 high).
        const auto bay = body.at("bay").get<std::array<std::array<int, 2>, 3>>();
        EXPECT_EQ(bay[0][1] - bay[0][0], 2000) << s.system;
        EXPECT_EQ(bay[1][1] - bay[1][0], 912) << s.system;
        EXPECT_EQ(bay[2][1] - bay[2][0], 800) << s.system;
        const auto& dock = body.at("dock");
        const auto mark = dock.at("at").get<std::array<int, 3>>();
        for (std::size_t k = 0; k < 3; ++k) {
            EXPECT_GT(mark[k], bay[k][0]) << s.system;
            EXPECT_LT(mark[k], bay[k][1]) << s.system;
            EXPECT_LE(std::abs(mark[k]), 1 << 20) << s.system << ": a dock's mark is within this";
        }
        EXPECT_EQ(dock.at("turn"), (json{-16384, 0, 0})) << s.system;
        // The boom that carries the cradle is to the station's right, and nothing is to its left
        // there.
        EXPECT_TRUE(touched(mark[0] / 32, mark[1] / 16, 0)) << s.system << ": the boom";
        EXPECT_FALSE(touched(-mark[0] / 32, mark[1] / 16, 0)) << s.system;
        // The tug as it lies at the mark, as one box of its own size in hit box units (rounded
        // outward: 448 wide, 1,056 long and 384 high), touches none of the station's boxes; moved
        // by more than the room it has it is in a wall; and the way out of the mouth, to the
        // station's right, is clear all along.
        const std::array<games::combat::hit_box, 1> tug_box{
            games::combat::hit_box{-14, -32, -10, 28, 66, 24}};
        const auto tug = wide::shape_of(tug_box, 1);
        wide::pose docked;
        docked.at = {mark[0] * 16, mark[1] * 16, mark[2] * 16};
        docked.facing = wide::from_angles(
            static_cast<wide::angle>(static_cast<std::uint16_t>(-16384)) << 16, 0, 0);
        const auto moved = [&](int x, int y, int z) {
            auto at = docked;
            at.at.x += x * 16, at.at.y += y * 16, at.at.z += z * 16;
            return wide::touch(tug, at, hull, wide::pose{}).hit;
        };
        EXPECT_FALSE(moved(0, 0, 0)) << s.system;
        struct shift {
            const char* what;
            int x, y, z, room;
        };
        for (const auto& m :
             {shift{"the back wall", -1, 0, 0, 480}, shift{"the forward end", 0, 1, 0, 241},
              shift{"the after end", 0, -1, 0, 241}, shift{"the roof", 0, 0, 1, 213},
              shift{"the floor", 0, 0, -1, 213}}) {
            EXPECT_FALSE(moved(m.x * (m.room - 60), m.y * (m.room - 60), m.z * (m.room - 60)))
                << s.system << " " << m.what;
            EXPECT_TRUE(moved(m.x * (m.room + 40), m.y * (m.room + 40), m.z * (m.room + 40)))
                << s.system << " " << m.what;
        }
        for (int out = 0; out <= 24000; out += 500)
            EXPECT_FALSE(moved(out, 0, 0)) << s.system << " " << out << " units out of the mark";
        EXPECT_FALSE(body.at("lamps").empty()) << s.system;
    }
}

TEST(long_ebb_cockpit, flown_in_from_her_right_the_tug_docks_alongside_at_the_arks_airlock) {
    SKIP_WITHOUT_LARGE_FILES();
    namespace wide = games::combat::wide;
    struct flight {
        bool flown = false, docked = false;
        std::int64_t from_mark = 0;    ///< the tug's middle from the mark at the end (fine units)
        std::int64_t from_middle = 0;  ///< and from her middle
        std::int64_t sphere = 0;       ///< how near her middle the sphere would have let it come
        std::int64_t out_at_first = 0; ///< how far to her right of the mark it began (units)
        std::string banner;
        int frames = 0, said = 0;
        int swayed = 0;                      ///< frames in which the thruster to its right was held
        int in_a_box = 0;                    ///< frames in which its boxes were in one of hers
        std::array<std::int64_t, 3> rests{}; ///< where its middle rests in her frame (units)
    };
    // The pack as it ships, or changed, with the tug put off her right side: 1,000 units farther
    // out to her right than the docking place and 6,000 units before it (toward her bow), lying
    // as the place asks (its nose to her stern, its right side to her), still. Then flown as a
    // pilot flies it. Down her side by the throttle alone: opened, shut when what is left is what
    // the engines need to stop in, and a step of the key to creep the last of the way, to where
    // the airlock is abeam. Then in from her right by the thruster to its right (the D key): held
    // until what is left is what the speed it has given fades in, and let go.
    // (With `shots`, and EBB_COCKPIT_SHOTS set, pictures are written on the way: her side from
    // 3,000 units out, the tug's own view as it is told it has docked, and the tug at the airlock
    // as a craft it has launched sees it from off her side.)
    const auto fly = [](const char* saves, const std::function<void(json&)>& change, bool shots) {
        flight out;
        cockpit_game game(saves, bodies::live, change);
        if (!game.begin())
            return out;
        auto* const cockpit = open_cockpit(game, "harbour");
        if (!cockpit)
            return out;
        game.walk->run_ticks(700); // (the way in)
        auto& world = wide_world_of(*cockpit);
        const auto* const ark = ark_of(*cockpit);
        if (!ark)
            return out;
        const auto dock = json_of("content/cockpit.json")
                              .at("scenery")
                              .at("second")
                              .at("places")
                              .at("harbour")
                              .at("dock");
        const auto turn = [&](std::size_t k) {
            return static_cast<wide::angle>(
                       static_cast<std::uint16_t>(dock.at("turn").at(k).get<int>()))
                   << 16;
        };
        const int mark_x = dock.at("at").at(0).get<int>(), mark_y = dock.at("at").at(1).get<int>(),
                  mark_z = dock.at("at").at(2).get<int>();
        const auto mark = from_the_arks_frame(*ark, mark_x, mark_y, mark_z);
        // (Where the airlock is abeam: 1,000 units to her right of the mark.)
        const auto abeam = from_the_arks_frame(*ark, mark_x + 1000, mark_y, mark_z);
        const auto aim = wide::multiply(ark->facing, wide::from_angles(turn(0), turn(1), turn(2)));
        auto& tug = world.bodies[0];
        const auto back = wide::rotate(aim, {0, -std::int64_t{6000} * 256, 0});
        tug.at = tug.previous = {static_cast<std::int32_t>(abeam.x + back.x),
                                 static_cast<std::int32_t>(abeam.y + back.y),
                                 static_cast<std::int32_t>(abeam.z + back.z)};
        tug.set_facing(aim);
        tug.drift = {}, tug.speed = 0, tug.spin = {};
        out.sphere = std::int64_t{ark_radius} * 256 + world.shape_of_body(0).bound;
        const auto hull = hull_of_the_ark();
        const wide::pose ark_pose{ark->at, ark->facing};
        // How far the tug's middle is to her right of the mark (fine units).
        const auto to_her_right = [&] {
            const auto own = wide::unrotate(ark->facing, {std::int64_t{tug.at.x} - ark->at.x,
                                                          std::int64_t{tug.at.y} - ark->at.y,
                                                          std::int64_t{tug.at.z} - ark->at.z});
            return own.x - std::int64_t{mark_x} * 256;
        };
        out.out_at_first = to_her_right() / 256;
        if (!press(*game.walk, "key:+")) // (full throttle; the assist is on)
            return out;
        out.flown = true;
        bool approach_shot = false, swaying = false, held = false;
        dock_hand hand;
        std::int64_t nearest = fine_between(tug.at, abeam), before = 0, least = 0;
        int stalled = 0;
        for (; out.frames < 2400; ++out.frames) {
            game.walk->run_ticks(4);
            out.in_a_box +=
                wide::touch(world.shape_of_body(0), world.pose_of(0), hull, ark_pose).hit;
            if (cockpit->banner() == "Docked with the ark.") {
                if (shots && !out.docked)
                    shoot(game.walk->picture(), "ark_airlock_docked_from_the_tug.png");
                out.docked = true;
                ++out.said;
            }
            const auto v = world.velocity_of(tug);
            const std::int64_t pace = wide::length({v.x, v.y, v.z});
            if (shots && !approach_shot && fine_between(tug.at, mark) <= std::int64_t{3000} * 256) {
                approach_shot = true;
                shoot(game.walk->picture(), "ark_airlock_approach_3000.png");
            }
            if (!swaying) {
                // Down her side, to where the airlock is abeam.
                const std::int64_t left = fine_between(tug.at, abeam);
                hand.step(*game.walk, world, left, pace);
                nearest = std::min(nearest, left);
                // (Kept from her side by a hull that is not hers, it only goes by: it is given up.)
                if (left > nearest + std::int64_t{2000} * 256)
                    break;
                if (hand.done(pace)) {
                    swaying = true;
                    least = before = to_her_right();
                }
                continue;
            }
            // In from her right. The speed the thruster has given fades by `thruster_settle`
            // thousandths a frame once the key is let go, so it carries the tug 1000 / 80 = 12.5
            // times a frame's way: the key is held while more than that, and three units, is left.
            const std::int64_t left = to_her_right();
            const std::int64_t way = std::max<std::int64_t>(before - left, 0);
            const bool want = left > 12 * way + std::int64_t{3} * 256;
            if (want != held) {
                game.walk->feed(key("key:d", want));
                held = want;
            }
            out.swayed += held;
            stalled = left < least - 64 ? 0 : stalled + 1;
            least = std::min(least, left);
            before = left;
            if ((!held && pace == 0) || stalled > 120)
                break;
        }
        if (held)
            game.walk->feed(key("key:d", false));
        for (int rest = 0; rest < 60; ++rest) {
            game.walk->run_ticks(4);
            const bool told = cockpit->banner() == "Docked with the ark.";
            if (shots && told && !out.docked)
                shoot(game.walk->picture(), "ark_airlock_docked_from_the_tug.png");
            out.docked = out.docked || told;
        }
        out.banner = cockpit->banner();
        out.from_mark = fine_between(tug.at, mark);
        out.from_middle = fine_between(tug.at, ark->at);
        const auto own = wide::unrotate(ark->facing, {std::int64_t{tug.at.x} - ark->at.x,
                                                      std::int64_t{tug.at.y} - ark->at.y,
                                                      std::int64_t{tug.at.z} - ark->at.z});
        out.rests = {own.x / 256, own.y / 256, own.z / 256};
        if (shots && std::getenv("EBB_COCKPIT_SHOTS") && press(*game.walk, "key:h")) {
            // A craft is launched and flown, and put off her right side, forward of the tug and
            // above it, looking at the tug: near, and from far enough to see her length.
            game.walk->run_ticks(8);
            if (const int craft = world.viewpoint; craft >= 2) {
                for (const auto& [name, x, y, z] :
                     {std::tuple{"ark_airlock_tug_alongside.png", 2600, 1900, 900},
                      std::tuple{"ark_airlock_tug_alongside_far.png", 9000, 6500, 3200}}) {
                    auto& eye = world.bodies[static_cast<std::size_t>(craft)];
                    eye.at = eye.previous =
                        from_the_arks_frame(*ark, mark_x + x, mark_y + y, mark_z + z);
                    const std::int64_t dx = (std::int64_t{tug.at.x} - eye.at.x) / 256,
                                       dy = (std::int64_t{tug.at.y} - eye.at.y) / 256,
                                       dz = (std::int64_t{tug.at.z} - eye.at.z) / 256;
                    const auto level = static_cast<std::int64_t>(
                        std::lround(std::sqrt(double(dx * dx + dy * dy))));
                    eye.set_angles(wide::atan2_turn(dy, dx), wide::atan2_turn(level, dz), 0);
                    eye.drift = {}, eye.speed = 0, eye.spin = {};
                    game.walk->run_ticks(12);
                    shoot(game.walk->picture(), name);
                }
            }
        }
        game.run.session->screens().pop();
        return out;
    };
    const auto real = fly("starspeed_long_ebb_dock_real", {}, true);
    ASSERT_TRUE(real.flown);
    EXPECT_NEAR(real.out_at_first, 1000, 1) << "it began 1,000 units to her right of the mark";
    EXPECT_GT(real.swayed, 100) << "it came in from her right by its thruster";
    EXPECT_TRUE(real.docked) << "the console said: " << real.banner;
    EXPECT_LE(real.from_mark, std::int64_t{40} * 256) << "within the dock's tolerance";
    EXPECT_EQ(real.in_a_box, 0)
        << "it flew down her side and in to the airlock and touched nothing";
    // It rests alongside her right flank at the airlock. Its right side, 215 units from its
    // middle, is off the face of the airlock's collar (x 2,144) by the 170 units the mark gives
    // it, give or take the tolerance; it lies along her, nose to her stern (534 units ahead of its
    // middle, 506 behind), across the whole of the hatch (y 376 to 1,260 along her); and the
    // hatch's middle, at the height of her axis, is between its keel (159 under its middle) and
    // its back (214 over).
    EXPECT_GE(real.rests[0] - 215, 2144 + 170 - 40);
    EXPECT_LE(real.rests[0] - 215, 2144 + 170 + 40);
    EXPECT_LT(real.rests[1] - 534, 376);
    EXPECT_GT(real.rests[1] + 506, 1260);
    EXPECT_LT(real.rests[2] - 159, 0);
    EXPECT_GT(real.rests[2] + 214, 0);
    // The sphere is not what stops it: it lies far inside where a sphere would keep it.
    EXPECT_LT(real.from_middle, real.sphere - std::int64_t{500} * 256);
    // The same flight at a sphere of her radius (no boxes, the docking place kept): it is put out
    // to the sphere's surface, never comes to the place and is told nothing.
    const auto sphere = fly(
        "starspeed_long_ebb_dock_sphere",
        [](json& record) {
            record.at("scenery").at("second").at("places").at("harbour").erase("hull");
        },
        false);
    ASSERT_TRUE(sphere.flown);
    EXPECT_FALSE(sphere.docked);
    EXPECT_GE(sphere.from_middle, sphere.sphere);
    EXPECT_GT(sphere.from_mark, std::int64_t{500} * 256);
    if (std::getenv("EBB_PROBE_REPORT"))
        std::fprintf(stderr,
                     "PROBE dock: %d frames (%d with the thruster), %lld fine from the mark, %lld "
                     "from her middle (the sphere: %lld); at the sphere %lld from the mark\n",
                     real.frames, real.swayed, static_cast<long long>(real.from_mark),
                     static_cast<long long>(real.from_middle), static_cast<long long>(real.sphere),
                     static_cast<long long>(sphere.from_mark));
}

TEST(long_ebb_cockpit, a_ship_in_front_of_the_ark_is_in_front_and_one_behind_her_is_hidden) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto window = cockpit_window();
    const int species = 4;
    // The tug 4,500 units off her right side, 6,000 forward of her middle (between the band
    // before her airlock and her wound, where her flanks are 2,100 from her axis), facing her. 0:
    // a ship 2,000 units nearer her than the tug; 1: one 4,500 off her left side, straight beyond
    // her hull (9,000 from the tug:
    // a ship of a broken fleet is gone at 10,000); 2: no ship. With her (`ark`) or without.
    std::array<games::combat::wide::vec, 3> spots{};
    const auto picture = [&](int where, bool ark) {
        cockpit_game game("starspeed_long_ebb_ark_ship", bodies::space,
                          ark ? std::function<void(json&)>{} : without_the_ark);
        without_target_mark(game.run); // (a target behind her is still marked: the ship is not)
        if (!game.begin())
            return content::image{};
        entt::entity system = entt::null;
        for (const auto entity : game.run.game->world().view<games::star_system_info>())
            if (game.run.game->world().get<games::star_system_info>(entity).name == "Harbour")
                system = entity;
        auto screen = game.run.game->make_combat(species, 1, false, system);
        auto* const combat = dynamic_cast<games::screens::combat_screen*>(screen.get());
        if (!combat)
            return content::image{};
        game.run.session->screens().push(std::move(screen));
        game.walk->run_ticks(2000);
        auto& world = cockpit_game::world_of(*combat);
        const auto bodies = scenery_of(*combat);
        if (bodies.size() != (ark ? 3u : 2u))
            return content::image{};
        // (The places are hers, and the same in the game without her.)
        if (ark)
            spots = {from_the_arks_frame(*bodies[1], 4500, 6000, 0),
                     from_the_arks_frame(*bodies[1], 2500, 6000, 0),
                     from_the_arks_frame(*bodies[1], -4500, 6000, 0)};
        int ship = -1;
        for (int i = world.count - 1; i >= 2; --i) {
            auto& b = world.bodies[static_cast<std::size_t>(i)];
            if (b.category == 5 && b.owner == species && ship < 0)
                ship = i;
            else if (b.category == 5 || b.category == 3)
                world.remove(i);
        }
        if (ship < 2)
            return content::image{};
        world.bodies[0].at = world.bodies[0].previous = spots[0];
        aim_tug_at(world, spots[2]);
        if (where == 2) {
            world.remove(ship);
        } else {
            auto& b = world.bodies[static_cast<std::size_t>(ship)];
            b.at = b.previous = spots[where == 0 ? 1 : 2];
            b.drift = {};
            turn_body(world, ship, 0, 0, 0);
            b.speed = 0;
            b.top_speed = 0;
        }
        game.walk->run_ticks(12);
        return game.walk->picture();
    };
    const auto front = picture(0, true), behind = picture(1, true), none = picture(2, true);
    const auto seen = picture(1, false), bare = picture(2, false);
    ASSERT_FALSE(front.pixels.empty());
    ASSERT_FALSE(behind.pixels.empty());
    ASSERT_FALSE(none.pixels.empty());
    ASSERT_FALSE(seen.pixels.empty());
    ASSERT_FALSE(bare.pixels.empty());
    shoot(front, "ark_ship_in_front.png");
    shoot(behind, "ark_ship_behind.png");
    shoot(none, "ark_ship_none.png");
    shoot(seen, "ark_ship_seen_without_her.png");
    EXPECT_GT(differing_pixels(front, none, window), 200) << "the ship in front is drawn";
    EXPECT_EQ(differing_pixels(behind, none, window), 0) << "the ship behind her is hidden";
    EXPECT_GT(differing_pixels(seen, bare, window), 20) << "and is seen there without her";
}

TEST(long_ebb_cockpit,
     a_place_that_gives_its_own_masses_has_them_and_the_others_have_the_shared_ones) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_place_masses", bodies::space, [](json& record) {
        record.at("scenery") = json_of("content/cockpit.json").at("scenery");
        record.at("scenery").erase("sky");
        auto& harbour = record.at("scenery").at("models").at("places").at("harbour");
        harbour["world_mass"] = 777000;
        harbour["sun_mass"] = 888000000;
    });
    ASSERT_TRUE(game.begin());
    auto* const cockpit = open_cockpit(game, "harbour");
    ASSERT_NE(cockpit, nullptr);
    const auto bodies_of = scenery_of(*cockpit);
    ASSERT_EQ(bodies_of.size(), 3u) << "(the world, the ark and the sun)";
    EXPECT_EQ(bodies_of[0]->mass, 777000) << "(the world: the place's own)";
    EXPECT_EQ(bodies_of[1]->mass, 5650000) << "(the ark's own, as it was)";
    EXPECT_EQ(bodies_of[2]->mass, 888000000) << "(the sun: the place's own)";
}

namespace {

/// The tug at Harbour's arrival coasts for ten seconds, with its engines off, in the fight of the
/// pack's own record as it is shipped (masses and all), and `sky` says whether the worlds and suns
/// are in the sky (the pack as it is) or bodies of the fight's space (its sky taken out). The
/// velocity it gains is held to the law the pack's constant gives, `G m / r^2` from each body's
/// true place (the pull of each in fine units a frame a frame), to a hundredth.
void check_harbours_pull(bool sky) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game(sky ? "starspeed_long_ebb_gravity_sky" : "starspeed_long_ebb_gravity",
                      sky ? bodies::live : bodies::flat);
    ASSERT_TRUE(game.begin());
    auto* const cockpit = open_cockpit(game, "harbour");
    ASSERT_NE(cockpit, nullptr);
    auto& world = cockpit_game::world_of(*cockpit);
    const auto bodies_of = scenery_of(*cockpit);
    if (sky) {
        ASSERT_EQ(bodies_of.size(), 1u) << "(the ark; the world and the sun are in the sky)";
        EXPECT_EQ(bodies_of[0]->mass, 5650000);
        ASSERT_EQ(world.sky_count(), 2);
    } else {
        ASSERT_EQ(bodies_of.size(), 3u) << "(the world, the ark and the sun)";
        EXPECT_EQ(bodies_of[0]->mass, 12000000);
        EXPECT_EQ(bodies_of[1]->mass, 5650000);
        EXPECT_EQ(bodies_of[2]->mass, 2000000000);
    }
    // The tug at rest, its engines off, in the arrival's place.
    game.walk->run_ticks(8);
    auto& tug = world.bodies[0];
    tug.speed = tug.want_speed = 0;
    tug.drift = {}, tug.drift_frac = {};
    world.assist_player = false;
    world.player_throttle = 0;
    const auto start = tug.at;
    // The pull each body has on the tug there, in fine units a frame a frame, by the law the
    // pack's constant gives: G * m * 2^40 / (1000 * r^2) in 2^-16 of a fine unit (the tug is
    // outside every body's radius).
    const double constant = json_of("rules/fight_world.json").at("gravity_constant").get<double>();
    double want[3] = {0, 0, 0};
    const auto pull = [&](const double d[3], double mass, double radius) {
        const double r = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        ASSERT_GT(r, radius * 256) << "(outside the body)";
        const double a = constant * mass * 1099511627776.0 / (1000.0 * r * r) / 65536.0;
        for (int k = 0; k < 3; ++k)
            want[k] += a * d[k] / r;
    };
    for (const auto* body : bodies_of) {
        const double d[3] = {double(body->at.x) - start.x, double(body->at.y) - start.y,
                             double(body->at.z) - start.z};
        pull(d, body->mass, body->radius);
    }
    for (int i = 0; i < world.sky_count(); ++i) {
        const auto& body = world.sky_body(i);
        const double d[3] = {double(body.at[0]) * 256 - start.x, double(body.at[1]) * 256 - start.y,
                             double(body.at[2]) * 256 - start.z};
        pull(d, std::ldexp(static_cast<double>(body.mass), body.mass_shift),
             static_cast<double>(body.radius));
    }
    const double law = std::sqrt(want[0] * want[0] + want[1] * want[1] + want[2] * want[2]);
    // Frames of the fight, run here directly (so that they are counted): a hundred and seventy
    // five of them are ten seconds at 17.5 frames a second.
    constexpr int frames = 175;
    for (int f = 0; f < frames; ++f) {
        games::combat::frame_input in;
        world.step(in, nullptr);
    }
    // The tug's velocity, whole: its speed along the nose and its drift (and the part of it that
    // gravity keeps below a fine unit).
    const auto along = world.velocity_of(tug);
    const double v[3] = {along.x + tug.drift_frac.x / 65536.0, along.y + tug.drift_frac.y / 65536.0,
                         along.z + tug.drift_frac.z / 65536.0};
    for (int k = 0; k < 3; ++k)
        EXPECT_NEAR(v[k], want[k] * frames, 0.01 * law * frames + 0.01) << "axis " << k;
    const double gained = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    std::printf("harbour arrival (%s): law %.4f fine/frame^2, measured %.4f, %.3f fine/s^2\n",
                sky ? "sky" : "flat", law, gained / frames, gained * 17.5 / (frames / 17.5));
    // Toward the world, whose place is the first of the sky's or of the scenery's (the ark and
    // the sun pull it a little aside).
    const double dx = sky ? double(world.sky_body(0).at[0]) * 256 - start.x
                          : double(bodies_of[0]->at.x) - start.x;
    const double dy = sky ? double(world.sky_body(0).at[1]) * 256 - start.y
                          : double(bodies_of[0]->at.y) - start.y;
    const double dz = sky ? double(world.sky_body(0).at[2]) * 256 - start.z
                          : double(bodies_of[0]->at.z) - start.z;
    EXPECT_GT(v[0] * dx + v[1] * dy + v[2] * dz,
              0.3 * gained * std::sqrt(dx * dx + dy * dy + dz * dz));
}

} // namespace

TEST(long_ebb_cockpit, harbours_bodies_pull_the_tug_at_its_arrival_as_the_integer_law_says) {
    check_harbours_pull(false);
}

TEST(long_ebb_cockpit, harbours_sky_pulls_the_tug_at_its_arrival_as_the_integer_law_says) {
    check_harbours_pull(true);
}

TEST(long_ebb_cockpit, a_launched_maul_and_gnat_are_their_own_models_in_the_view_and_the_boxes) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto window = cockpit_window();
    // The kinds of craft by the item they spend, in the order of the pack's launch types.
    const auto kinds = json_of("rules/fight_shape.json").at("launch_types");
    const auto kind_of = [&](const std::string& item) {
        for (std::size_t k = 0; k < kinds.size(); ++k)
            if (kinds.at(k).value("item", "") == item)
                return static_cast<int>(k);
        return -1;
    };
    // A craft of the kind sits 1500 units ahead of the tug, still, with nothing else in the fight;
    // `as` is the model it is then given in place of the pack's (-1: the pack's own).
    const auto picture = [&](int kind, int as) {
        cockpit_game game("starspeed_long_ebb_launch_model");
        if (!game.begin())
            return std::pair{content::image{}, -2};
        auto* const screen = game.fight(2, 1, 4);
        if (!screen)
            return std::pair{content::image{}, -2};
        auto& world = cockpit_game::world_of(*screen);
        // (The fleet is sent far behind, not removed: a fight with no ship left is over, and takes
        // back the craft that fly straight.)
        for (int i = world.count - 1; i >= 2; --i)
            if (world.bodies[static_cast<std::size_t>(i)].category == 5) {
                put_body(world, i, 0, -200000, 0);
                world.bodies[static_cast<std::size_t>(i)].speed = 0;
            }
        int model = -2;
        if (kind >= 0) {
            const int n = world.launch_missile(kind, -1);
            if (n < 2)
                return std::pair{content::image{}, -2};
            auto& b = world.bodies[static_cast<std::size_t>(n)];
            model = b.model;
            if (as >= 0)
                b.model = static_cast<std::uint16_t>(as);
            b.eject = 0, b.release_left = 0, b.speed = b.top_speed = 20;
            put_body(world, 0, 0, 0, 0);
            turn_body(world, 0, 0, 0, 0);
            world.bodies[0].speed = 0;
            put_body(world, n, 0, 1500, 0);
            turn_body(world, n, 0, 0, 0);
        }
        game.walk->run_ticks(12);
        return std::pair{game.walk->picture(), model};
    };
    const auto none = picture(-1, -1).first;
    ASSERT_FALSE(none.pixels.empty());
    for (const auto& [item, number] : {std::pair{"maul", 14}, std::pair{"gnat", 15}}) {
        SCOPED_TRACE(item);
        const int kind = kind_of(item);
        ASSERT_GE(kind, 0);
        const auto [named, model] = picture(kind, -1);
        const auto [generic, generic_model] = picture(kind, 2);
        ASSERT_FALSE(named.pixels.empty());
        ASSERT_FALSE(generic.pixels.empty());
        shoot(named, std::string("launched_") + item + ".png");
        shoot(generic, std::string("launched_") + item + "_generic.png");
        EXPECT_EQ(model, number) << "the pack launches it as its own model";
        EXPECT_GT(differing_pixels(named, none, window), 200) << "it is drawn";
        // (The generic missile's mesh is the gnat's own, so the gnat is drawn as it was; the maul
        // is a mesh of its own.)
        if (number == 14)
            EXPECT_GT(differing_pixels(named, generic, window), 100)
                << "not as the one generic missile";
        else
            EXPECT_EQ(differing_pixels(named, generic, window), 0) << "the gnat is drawn as it was";
    }
}

TEST(long_ebb_cockpit, a_launched_hail_buoy_is_seen_leaving_the_tug_in_the_view) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto window = cockpit_window();
    // The Vellid's kites never fire, so nothing else moves in the view while the buoy goes. The
    // same fight is flown twice, once with the probe key pressed and once without.
    const auto picture = [&](bool launch, int frames) {
        cockpit_game game("starspeed_long_ebb_buoy_seen");
        if (!game.begin())
            return content::image{};
        auto* const fight = game.fight(2, 0, 4);
        if (!fight)
            return content::image{};
        if (launch && !press(*game.walk, "key:p"))
            return content::image{};
        game.walk->run_ticks(static_cast<std::uint64_t>(frames));
        return game.walk->picture();
    };
    for (const int frames : {10, 30, 60}) {
        SCOPED_TRACE(frames);
        const auto with = picture(true, frames);
        const auto without = picture(false, frames);
        ASSERT_FALSE(with.pixels.empty());
        ASSERT_FALSE(without.pixels.empty());
        shoot(with, "buoy_" + std::to_string(frames) + "_with.png");
        shoot(without, "buoy_" + std::to_string(frames) + "_without.png");
        EXPECT_GT(differing_pixels(with, without, window), 100)
            << "the buoy is drawn in the view as it leaves";
    }
}

namespace {

/// The pack's own record of a system's sky: the world's and the sun's radius.
json sky_of(const std::string& name) {
    return json_of("content/cockpit.json").at("scenery").at("sky").at("places").at(name);
}

/// A direction's length.
double length_of(const std::array<std::int64_t, 3>& at) {
    return std::sqrt(double(at[0]) * at[0] + double(at[1]) * at[1] + double(at[2]) * at[2]);
}

/// The cosine of the angle between a place in whole units and a direction.
double cosine_of(const std::array<std::int64_t, 3>& at, const std::array<int, 3>& direction) {
    const double b =
        std::sqrt(double(direction[0]) * direction[0] + double(direction[1]) * direction[1] +
                  double(direction[2]) * direction[2]);
    return (double(at[0]) * direction[0] + double(at[1]) * direction[1] +
            double(at[2]) * direction[2]) /
           (length_of(at) * b);
}

} // namespace

TEST(long_ebb_cockpit,
     each_systems_world_and_sun_are_in_the_sky_at_their_true_size_and_look_as_before) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_sky_true", bodies::live);
    ASSERT_TRUE(game.begin());
    for (const char* name : system_names) {
        SCOPED_TRACE(name);
        auto* const cockpit = open_cockpit(game, name);
        ASSERT_NE(cockpit, nullptr);
        const auto& world = wide_world_of(*cockpit);
        // The world (and Shepherd's tail, which does not turn), then the sun, in the sky; the ark
        // alone is a body of the fight's space, and solid.
        const bool tailed = std::string(name) == "shepherd";
        ASSERT_EQ(world.sky_count(), tailed ? 3 : 2);
        EXPECT_EQ(scenery_of(*cockpit).size(), has_a_second_body(name) ? 1u : 0u);
        for (const auto* body : scenery_of(*cockpit))
            EXPECT_EQ(body->kind, 1) << "the ark and the stations are solid";
        const int picked = std::string(name) == "harbour"    ? 0
                           : std::string(name) == "margin"   ? 3
                           : std::string(name) == "lectern"  ? 0
                           : std::string(name) == "anvil"    ? 5
                           : std::string(name) == "slag"     ? 2
                           : std::string(name) == "shepherd" ? 2
                                                             : 4;
        const auto listed = json_of("content/cockpit.json").at("scenery").at("directions");
        const std::array<int, 3> direction{
            listed.at(static_cast<std::size_t>(picked)).at(0).get<int>(),
            listed.at(static_cast<std::size_t>(picked)).at(1).get<int>(),
            listed.at(static_cast<std::size_t>(picked)).at(2).get<int>()};
        const auto record = sky_of(name);
        const auto& planet = world.sky_body(0);
        const auto& sun = world.sky_body(tailed ? 2 : 1);
        EXPECT_EQ(planet.radius, record.at("world").at("radius").get<std::int64_t>());
        EXPECT_EQ(sun.radius, record.at("sun").at("radius").get<std::int64_t>());
        // The world looks as large as the disc and the model did: a fifth of its distance in
        // radius (5,000 at 25,000); the sun 68,000 at 1,000,000. So the true distance is the
        // radius times five, and the sun's fourteen and seven tenths.
        EXPECT_NEAR(length_of(planet.at) / static_cast<double>(planet.radius), 5.0, 1e-6);
        EXPECT_NEAR(static_cast<double>(sun.radius) / length_of(sun.at), 0.068, 0.068e-4);
        EXPECT_NEAR(cosine_of(planet.at, direction), 1.0, 1e-6);
        const auto toward = games::screens::sun_direction(direction, {-1, 0},
                                                          std::string(name) == "anvil" ? 21 : 25);
        EXPECT_NEAR(cosine_of(sun.at, toward), 1.0, 1e-6);
        // Nothing of it is in the table: a tug flies through the place where the world is drawn.
        for (int i = 0; i < world.count; ++i)
            EXPECT_NE(world.bodies[static_cast<std::size_t>(i)].radius, planet.radius);
        // The look at the arrival (seen from the tug, as the view's list has it) is the same as
        // the flat pack gave: the world a fifth of its distance across, the sun 0.068.
        auto& fight = const_cast<games::combat::wide_fight&>(*cockpit->sim().wide());
        const auto seen = games::screens::look_from_wide(fight, 0);
        int skies = 0;
        for (const auto& item : seen) {
            if (!item.sky)
                continue;
            ++skies;
            const double away = std::sqrt(double(item.x) * item.x + double(item.y) * item.y +
                                          double(item.z) * item.z);
            const bool is_sun = item.index == (tailed ? 2 : 1);
            EXPECT_NEAR(item.radius / away, is_sun ? 0.068 : 0.2, is_sun ? 0.0007 : 0.002);
        }
        EXPECT_EQ(skies, tailed ? 3 : 2);
        game.run.session->screens().pop();
    }
}

TEST(long_ebb_cockpit, the_pull_of_the_worlds_and_suns_at_arrival_is_what_the_flat_bodies_gave) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game live("starspeed_long_ebb_sky_pull", bodies::live);
    cockpit_game flat("starspeed_long_ebb_sky_pull_flat", bodies::flat);
    for (auto* game : {&live, &flat})
        ASSERT_TRUE(game->begin());
    for (const char* name : system_names) {
        SCOPED_TRACE(name);
        auto* const a = open_cockpit(live, name);
        auto* const b = open_cockpit(flat, name);
        ASSERT_NE(a, nullptr);
        ASSERT_NE(b, nullptr);
        // The tug coasts for a second in a world of its own, with nothing else about, in both.
        const auto coast = [](const games::screens::combat_screen& cockpit) {
            auto world = wide_world_of(cockpit);
            for (int i = 2; i < world.count; ++i)
                if (world.bodies[static_cast<std::size_t>(i)].category != 8)
                    world.remove(i);
            // (Not a part of a fine unit it has gathered since it came in.)
            world.bodies[0].drift_frac = {};
            world.bodies[0].fall = {};
            // (At rest: the flat bodies are nearer as it flies toward them, the sky's are not.)
            world.bodies[0].speed = world.bodies[0].want_speed = 0;
            world.player_throttle = 0;
            world.assist_player = false;
            for (int f = 0; f < 60; ++f) {
                games::combat::frame_input in;
                world.step(in, nullptr);
            }
            const auto& tug = world.bodies[0];
            return std::array<double, 3>{tug.drift.x + tug.drift_frac.x / 65536.0,
                                         tug.drift.y + tug.drift_frac.y / 65536.0,
                                         tug.drift.z + tug.drift_frac.z / 65536.0};
        };
        const auto sky_pull = coast(*a), flat_pull = coast(*b);
        const double size = std::sqrt(flat_pull[0] * flat_pull[0] + flat_pull[1] * flat_pull[1] +
                                      flat_pull[2] * flat_pull[2]);
        ASSERT_GT(size, 0.0) << "the flat bodies pull";
        for (int k = 0; k < 3; ++k)
            EXPECT_NEAR(sky_pull[k], flat_pull[k], size * 0.01) << k;
        live.run.session->screens().pop();
        flat.run.session->screens().pop();
    }
}

TEST(long_ebb_cockpit, the_sky_looks_where_the_flat_bodies_did_in_all_seven_systems) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game live("starspeed_long_ebb_sky_look", bodies::live);
    cockpit_game flat("starspeed_long_ebb_sky_look_flat", bodies::flat);
    cockpit_game bare("starspeed_long_ebb_sky_look_none", bodies::none);
    for (auto* game : {&live, &flat, &bare})
        ASSERT_TRUE(game->begin());
    const auto window = cockpit_window();
    for (const char* const name : system_names) {
        SCOPED_TRACE(name);
        const auto in_sky = arrival_picture(live, name, 700);
        const auto in_space = arrival_picture(flat, name, 700);
        const auto without = arrival_picture(bare, name, 700);
        ASSERT_FALSE(in_sky.pixels.empty());
        shoot(in_sky, std::string("sky_") + name + "_rest.png");
        shoot(in_space, std::string("sky_") + name + "_rest_flat.png");
        const auto sky_marks = marks_between(in_sky, without, window, 16);
        const auto flat_marks = marks_between(in_space, without, window, 16);
        ASSERT_EQ(sky_marks.size(), flat_marks.size());
        ASSERT_GE(sky_marks.size(), 2u);
        for (std::size_t i = 0; i < sky_marks.size(); ++i) {
            SCOPED_TRACE(i);
            // (The same places, sizes and meshes, by the same angle: but Harbour's ark is a body of
            // the fight in both, and the world is drawn at a drawing distance of its own.)
            EXPECT_NEAR(sky_marks[i].x, flat_marks[i].x, 10);
            EXPECT_NEAR(sky_marks[i].y, flat_marks[i].y, 10);
            EXPECT_NEAR(sky_marks[i].radius, flat_marks[i].radius, 3 + flat_marks[i].radius * 0.05);
        }
    }
}

TEST(long_ebb_cockpit,
     the_worlds_have_a_night_side_in_palette_entries_and_lamps_where_people_live) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game live("starspeed_long_ebb_surfaces", bodies::live, without_the_stations);
    cockpit_game bare("starspeed_long_ebb_surfaces_none", bodies::none);
    for (auto* game : {&live, &bare})
        ASSERT_TRUE(game->begin());
    const auto window = cockpit_window();
    const auto entries = palette();
    const auto entry_of = [&](const rgb& c) {
        const auto found = std::ranges::find(entries, c);
        return found == entries.end() ? -1 : static_cast<int>(found - entries.begin());
    };
    const auto ramps = json_of("tools/palette.json").at("ramps");
    const int glow = ramps.at("glow").at(0).get<int>(), glows = ramps.at("glow").at(1).get<int>();
    for (const char* const name : system_names) {
        SCOPED_TRACE(name);
        const std::string place = name;
        if (place == "shepherd")
            continue; // (no world: a comet a fifth as wide, in its ring)
        const auto shown = arrival_picture(live, name, 700);
        const auto without = arrival_picture(bare, name, 700);
        ASSERT_FALSE(shown.pixels.empty());
        // The world is the last wide body from the left (the ark and the sun are left of it).
        const auto marks = marks_between(shown, without, window, 16);
        const body_mark* world = nullptr;
        for (const auto& mark : marks)
            if (mark.radius > 80)
                world = &mark;
        ASSERT_NE(world, nullptr);
        // Its ball's columns, from the lit limb (the left) to the night limb. (Lowwater's ring is
        // twice as wide as its ball.)
        const int left =
            static_cast<int>(world->x - world->radius * (place == "lowwater" ? 0.5 : 1));
        const int right =
            static_cast<int>(world->x + world->radius * (place == "lowwater" ? 0.5 : 1));
        std::vector<int> day, night;
        int unlisted = 0, drawn = 0, lamps = 0;
        for (int x = left; x <= right; ++x)
            for (int y = 2 * window.y; y < 2 * (window.y + window.h); ++y) {
                const auto c = at(shown, x, y);
                if (c == at(without, x, y))
                    continue;
                ++drawn;
                const int entry = entry_of(c);
                unlisted += entry < 0;
                const int light = c.r + c.g + c.b;
                const double across = static_cast<double>(x - left) / (right - left);
                if (across < 0.4)
                    day.push_back(light);
                else if (across > 0.82)
                    night.push_back(light);
                // (A lamp: the upper half of the ramp of lamps, on the night's half.)
                if (across > 0.5 && entry >= glow + glows / 2 && entry < glow + glows)
                    ++lamps;
            }
        ASSERT_GT(drawn, 20000);
        ASSERT_FALSE(day.empty());
        ASSERT_FALSE(night.empty());
        std::ranges::sort(day);
        std::ranges::sort(night);
        const int day_light = day[day.size() / 2], night_light = night[night.size() / 2];
        // The night side is dark, in a colour of its own, and the day side is not. (Anvil's night
        // limb is its hollow, with the forge in it.)
        EXPECT_GT(day_light, 200);
        if (place != "anvil")
            EXPECT_LT(night_light, 110);
        // Where nothing glows every pixel of the world is an entry of the palette as it stands.
        if (place == "margin" || place == "lowwater")
            EXPECT_EQ(unlisted, 0);
        // The copy houses' lanterns, the lamps of the stacks, the forge and the slag show by
        // night; nothing is built at Harbour's world or at Lowwater.
        if (place == "harbour" || place == "lowwater")
            EXPECT_EQ(lamps, 0);
        else
            EXPECT_GT(lamps, place == "margin" ? 60 : 150);
    }
}

TEST(long_ebb_cockpit, the_radar_marks_the_ark_the_world_and_the_sun_and_clamps_what_is_far) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_sky_radar", bodies::live);
    cockpit_game plain("starspeed_long_ebb_sky_radar_none", bodies::live,
                       [](json& record) { record.erase("radar"); });
    for (auto* g : {&game, &plain})
        ASSERT_TRUE(g->begin());
    auto* const cockpit = open_cockpit(game, "harbour");
    auto* const without = open_cockpit(plain, "harbour");
    ASSERT_NE(cockpit, nullptr);
    ASSERT_NE(without, nullptr);
    auto& world = cockpit_game::world_of(*cockpit);
    const auto marks = cockpit->radar_marks(0);
    const auto ships = without->radar_marks(0);
    // A pack that does not ask for the marks has the ships' only; the others add the ark, the
    // world and the sun, in that order.
    ASSERT_EQ(marks.size(), ships.size() + 3);
    for (std::size_t i = 0; i < ships.size(); ++i) {
        EXPECT_EQ(marks[i].dx, ships[i].dx);
        EXPECT_EQ(marks[i].category, ships[i].category);
    }
    const auto& ark = marks[ships.size()];
    // (She stands 38,000 units off, a dot at the rim like the others: past what the radar sees at
    // its middle level, but at the pack's pace of 200 it sees twice as far, and at its widest she
    // is in range. In range she is the blip of a ship, below.)
    EXPECT_TRUE(ark.dot);
    EXPECT_TRUE(ark.clamp);
    EXPECT_FALSE(cockpit->radar().sees(ark));
    {
        auto wider = cockpit->radar();
        wider.zoom_out();
        EXPECT_TRUE(wider.sees(ark));
    }
    int ark_index = -1;
    for (int i = 0; i < world.count; ++i)
        if (world.bodies[static_cast<std::size_t>(i)].category == 8)
            ark_index = i;
    ASSERT_GE(ark_index, 0);
    const auto ark_from = cockpit->sim().wide()->from_eye(0, ark_index);
    EXPECT_EQ(ark.dx, ark_from[0]);
    EXPECT_EQ(ark.dy, ark_from[1]);
    EXPECT_EQ(ark.dz, ark_from[2]);
    const auto& planet_mark = marks[ships.size() + 1];
    const auto& sun_mark = marks[ships.size() + 2];
    for (const auto* dot : {&planet_mark, &sun_mark}) {
        EXPECT_TRUE(dot->dot);
        EXPECT_TRUE(dot->clamp);
        EXPECT_GT(dot->colour, 0) << "(the colour most of its picture has)";
    }
    // The tug put 5,000 units from her middle (nothing is stepped: only the marks are asked for)
    // sees her as the blip of a ship, in range, and marks the sky as
    // before. The blip is her middle: from her bow or her stern, 15,500 units from it, she is in
    // the range of the widest level only.
    {
        const auto& at = world.bodies[static_cast<std::size_t>(ark_index)].at;
        put_body(world, 0, at.x / 256, at.y / 256 - 5000, at.z / 256);
        const auto near_marks = cockpit->radar_marks(0);
        ASSERT_EQ(near_marks.size(), ships.size() + 3);
        const auto& blip = near_marks[ships.size()];
        EXPECT_EQ(blip.category, 5) << "(a blip like a ship's)";
        EXPECT_FALSE(blip.dot);
        EXPECT_EQ(blip.dy, cockpit->sim().wide()->from_eye(0, ark_index)[1])
            << "(5,000 off, less the eye's 468 ahead of the tug's middle)";
        EXPECT_NEAR(static_cast<double>(blip.dy), 5000.0 - 468.0, 4.0);
        EXPECT_TRUE(cockpit->radar().sees(blip));
        put_body(world, 0, 0, 0, 0);
    }
    // Each is where its body is, in whole units from the eye.
    const auto sight = world.sky_from_eye(0, 0);
    EXPECT_EQ(planet_mark.dx, sight.offset.x >> 8);
    EXPECT_EQ(planet_mark.dy, sight.offset.y >> 8);
    EXPECT_EQ(planet_mark.dz, sight.offset.z >> 8);
    // On the field both are dots at the rim, in the direction of their body, and out of the range
    // they keep their colour; the ark, in range, is where it is.
    struct canvas final : games::flight::radar_canvas {
        struct mark {
            int x, y, colour;
        };
        std::vector<mark> plotted;
        void plot(int x, int y, int colour) override { plotted.push_back({x, y, colour}); }
        void line(int, int, int, int, int) override {}
    };
    const auto& radar = cockpit->radar();
    const auto camera = cockpit->sim().wide()->projection(0);
    std::vector<std::uint8_t> table(games::flight::flight_math::table_bytes);
    for (std::size_t i = 0; i < games::flight::flight_math::table_entries; ++i) {
        const auto v =
            static_cast<std::int16_t>(std::lround(32767 * std::sin(i * std::numbers::pi / 512)));
        table[2 * i] = static_cast<std::uint8_t>(v & 0xFF);
        table[2 * i + 1] = static_cast<std::uint8_t>(v >> 8);
    }
    const games::flight::flight_math math(table);
    for (const auto* dot : {&planet_mark, &sun_mark}) {
        canvas c;
        radar.draw_contact_wide(c, math, camera, *dot);
        ASSERT_EQ(c.plotted.size(), 4u);
        for (const auto& m : c.plotted) {
            EXPECT_EQ(m.colour, dot->colour);
            EXPECT_GE(m.x, 0);
            EXPECT_LT(m.x, games::flight::radar::width);
            EXPECT_GE(m.y, 0);
            EXPECT_LT(m.y, games::flight::radar::height);
        }
    }
    // The radar sees to its range (6,400 at its middle level) and the sun is thirty million times
    // that: without clamping it is not drawn, as any thing past the range is not.
    auto unclamped = sun_mark;
    unclamped.clamp = false;
    canvas none;
    radar.draw_contact_wide(none, math, camera, unclamped);
    EXPECT_TRUE(none.plotted.empty());
}

namespace {

/// A station of the three peoples' systems as the pack records it: the system, the station's mesh
/// and radius, and where it should lie from where the tug arrives (its middle's distance in whole
/// units, the yaw in degrees to the right of the tug's heading, the pitch above it), and its mass.
struct station_look {
    const char* system;
    const char* model;
    int radius;
    double distance, yaw, pitch;
    std::int32_t mass;
};

const station_look stations[] = {
    {"lectern", "lectern_station", 33500, 100000, -31.4, 3.0, 39080000},
    {"anvil", "anvil_station", 47000, 100000, 22.8, 0.2, 39080000},
    {"shepherd", "shepherd_station", 25000, 100000, 29.4, -1.8, 39080000},
};

/// The station among a fight's bodies of scenery (the one of its radius), or null.
const games::combat::wide::body* station_of(const games::screens::combat_screen& cockpit,
                                            int radius) {
    for (const auto* body : scenery_of(cockpit))
        if (body->radius == radius)
            return body;
    return nullptr;
}

/// The box round what differs between two pictures within the window, in the picture's pixels
/// (right < 0 where nothing differs).
struct window_box {
    int left = 1 << 20, right = -1, top = 1 << 20, bottom = -1;
};
window_box differing_box(const content::image& a, const content::image& b,
                         const games::screens::cockpit_rect& window) {
    window_box out;
    for (int y = 2 * window.y; y < 2 * (window.y + window.h); ++y)
        for (int x = 2 * window.x; x < 2 * (window.x + window.w); ++x)
            if (!(at(a, x, y) == at(b, x, y))) {
                out.left = std::min(out.left, x), out.right = std::max(out.right, x);
                out.top = std::min(out.top, y), out.bottom = std::max(out.bottom, y);
            }
    return out;
}

} // namespace

TEST(long_ebb_cockpit,
     at_each_peoples_system_the_arrival_shows_its_station_clear_of_sun_and_world) {
    SKIP_WITHOUT_LARGE_FILES();
    // The pack as it ships, the same with the stations taken out, and with no bodies at all.
    cockpit_game with("starspeed_long_ebb_station_look", bodies::live);
    cockpit_game without("starspeed_long_ebb_station_look_none", bodies::live,
                         without_the_stations);
    cockpit_game bare("starspeed_long_ebb_station_look_bare", bodies::none);
    for (auto* g : {&with, &without, &bare})
        ASSERT_TRUE(g->begin());
    const auto window = cockpit_window();
    for (const auto& s : stations) {
        SCOPED_TRACE(s.system);
        const auto all = arrival_picture(with, s.system, 700);
        const auto pair = arrival_picture(without, s.system, 700);
        const auto sky = arrival_picture(bare, s.system, 700);
        ASSERT_FALSE(all.pixels.empty());
        ASSERT_FALSE(pair.pixels.empty());
        shoot(all, std::string("station_") + s.system + "_arrival.png");
        shoot(pair, std::string("station_") + s.system + "_arrival_without.png");
        // The sun and the world (what the bodies add to the bare sky), the wider the world.
        auto others = marks_between(pair, sky, window, 16);
        ASSERT_GE(others.size(), 2u);
        std::ranges::sort(
            others, [](const body_mark& a, const body_mark& b) { return a.radius > b.radius; });
        const auto& world = others[0];
        const auto& sun = others[1];
        const auto box = differing_box(all, pair, window);
        ASSERT_GE(box.right, 0) << "the station is in the window";
        // Whole in the window with room to spare.
        EXPECT_GT(box.left, 2 * window.x + 20);
        EXPECT_LT(box.right, 2 * (window.x + window.w) - 20);
        EXPECT_GT(box.top, 2 * window.y + 20);
        EXPECT_LT(box.bottom, 2 * (window.y + window.h) - 20);
        // It covers neither the sun nor the world: what it adds to the picture stays outside the
        // two discs (a disc cleared by its radius and twenty pixels).
        int over = 0, shown = 0;
        for (int y = 2 * window.y; y < 2 * (window.y + window.h); ++y)
            for (int x = 2 * window.x; x < 2 * (window.x + window.w); ++x) {
                if (at(all, x, y) == at(pair, x, y))
                    continue;
                ++shown;
                for (const auto* body : {&world, &sun})
                    if (std::hypot(x - body->x, y - body->y) < body->radius + 20)
                        ++over;
            }
        EXPECT_EQ(over, 0) << "it lies over the sun or the world";
        // It reads large: some third of the window's height at least.
        EXPECT_GT(box.bottom - box.top, (2 * window.h) / 3 - 100);
        EXPECT_GT(shown, 20000);
    }
}

namespace {

/// The shape of a second body's boxes as the pack records them, with the unit its `hull_unit`
/// gives (a place's `body_radius` is the shape's radius if it has no boxes).
games::combat::wide::shape hull_of_the_place(const json& place) {
    const auto boxes = games::supply::read_hit_box_list(place.at("hull"), "cockpit.json", "'hull'");
    EXPECT_TRUE(boxes.has_value());
    if (!boxes)
        return {};
    games::combat::wide::shape_parts parts;
    parts.unit = place.value("hull_unit", 1);
    return games::combat::wide::shape_of(std::span<const games::combat::hit_box>(*boxes),
                                         place.at("body_radius").get<int>(), parts);
}

/// The pack's second body of the system `name`.
json second_body_of(const std::string& name) {
    return json_of("content/cockpit.json").at("scenery").at("second").at("places").at(name);
}

} // namespace

TEST(long_ebb_cockpit,
     the_pack_places_a_station_at_each_peoples_system_and_keys_the_ark_to_harbour) {
    SKIP_WITHOUT_LARGE_FILES();
    namespace wide = games::combat::wide;
    const auto scenery = json_of("content/cockpit.json").at("scenery");
    const auto record = json_of("content/stations.json");
    const auto& places = scenery.at("second").at("places");
    // One second body a system: the ark at Harbour, a station at each of the three peoples'.
    ASSERT_EQ(places.size(), 4u);
    for (const char* const name : {"margin", "slag", "lowwater"})
        EXPECT_FALSE(places.contains(name)) << name;
    EXPECT_EQ(places.at("harbour").at("model"), "ark");
    EXPECT_EQ(places.at("harbour").at("body_radius"), ark_radius);
    EXPECT_FALSE(places.at("harbour").contains("hull_unit")) << "the ark's boxes are as they were";
    cockpit_game game("starspeed_long_ebb_stations_placed", bodies::space);
    ASSERT_TRUE(game.begin());
    for (const auto& s : stations) {
        SCOPED_TRACE(s.system);
        // The pack holds the station's record, key for key, and no disc picture.
        const auto& place = places.at(s.system);
        const auto& rec = record.at(s.system);
        for (const char* const key :
             {"model", "body_radius", "place", "axis", "light", "turn_seconds", "turned",
              "body_mass", "hull_unit", "hull", "dock"})
            EXPECT_EQ(place.at(key), rec.at(key)) << key;
        EXPECT_FALSE(place.contains("picture"));
        EXPECT_EQ(place.at("model"), s.model);
        EXPECT_EQ(place.at("body_radius"), s.radius);
        EXPECT_EQ(place.at("body_mass"), s.mass);
        EXPECT_EQ(place.at("hull_unit"), 16);
        EXPECT_EQ(place.at("light"), scenery.at("models").at("places").at(s.system).at("light"))
            << "lit from the same side as its world";
        EXPECT_FALSE(place.at("dock").at("docked").get<std::string>().empty());
        EXPECT_LE(place.at("hull").size(), 64u);
        // In the fight's space: after the world, solid, still, of its radius and mass, where the
        // record says (a distance, a yaw to the right of the tug's heading and a pitch above it).
        auto* const cockpit = open_cockpit(game, s.system);
        ASSERT_NE(cockpit, nullptr);
        const auto* const station = station_of(*cockpit, s.radius);
        ASSERT_NE(station, nullptr);
        EXPECT_EQ(station->kind, 1) << "it is solid";
        EXPECT_EQ(station->mass, s.mass);
        EXPECT_EQ(station->spin.z, 0) << "it lies still";
        EXPECT_EQ(scenery_of(*cockpit).size(), std::string(s.system) == "shepherd" ? 4u : 3u)
            << "the world, the station and the sun (and Shepherd's tails)";
        EXPECT_NEAR(units_away(station->at), s.distance, 6.0);
        const double yaw =
            std::atan2(double(station->at.x), double(station->at.y)) * 180.0 / std::numbers::pi;
        const double pitch = std::atan2(double(station->at.z),
                                        std::hypot(double(station->at.x), double(station->at.y))) *
                             180.0 / std::numbers::pi;
        EXPECT_NEAR(yaw, s.yaw, 0.1);
        EXPECT_NEAR(pitch, s.pitch, 0.1);
        // Its boxes are far from the tug where it arrives, and within its radius's reach.
        const auto hull = hull_of_the_place(place);
        EXPECT_LT(hull.bound, std::int64_t{s.radius} * 12 / 10 * 256);
        EXPECT_GT(static_cast<std::int64_t>(units_away(station->at) * 256),
                  hull.bound + 40000 * 256)
            << "(at least forty thousand units of room)";
        game.run.session->screens().pop();
    }
    // Harbour keeps the ark and has no station; the others of the pack have nothing of the kind.
    auto* const harbour = open_cockpit(game, "harbour");
    ASSERT_NE(harbour, nullptr);
    EXPECT_EQ(scenery_of(*harbour).size(), 3u);
    EXPECT_NE(station_of(*harbour, ark_radius), nullptr);
    for (const auto& s : stations)
        EXPECT_EQ(station_of(*harbour, s.radius), nullptr);
    game.run.session->screens().pop();
    for (const char* const name : {"margin", "slag", "lowwater"}) {
        auto* const other = open_cockpit(game, name);
        ASSERT_NE(other, nullptr);
        EXPECT_EQ(scenery_of(*other).size(), 2u) << name;
        game.run.session->screens().pop();
    }
}

TEST(long_ebb_cockpit, a_stations_boxes_in_units_of_sixteen_hold_its_hull_and_leave_its_bay_open) {
    SKIP_WITHOUT_LARGE_FILES();
    namespace wide = games::combat::wide;
    // A probe's places are in the station's frame (x to its right, y along its spine, z up), in
    // the fight's units.
    struct probe_places {
        const char* system;
        std::array<int, 3> chord_end, open;
    };
    const auto tug_boxes = games::supply::read_hit_box_list(
        json_of("content/hit_boxes.json").at("player").at(1), "hit_boxes.json", "the tug");
    ASSERT_TRUE(tug_boxes.has_value());
    const auto tug = wide::shape_of(std::span<const games::combat::hit_box>(*tug_boxes), 1);
    for (const auto& p :
         {probe_places{"lectern", {-1111 * 16, 168 * 16, 73 * 16}, {-809 * 16, 168 * 16, 217 * 16}},
          probe_places{
              "anvil", {-1469 * 16, -103 * 16, 368 * 16}, {-1031 * 16, -103 * 16, 427 * 16}},
          probe_places{
              "shepherd", {-1320 * 16, 219 * 16, 87 * 16}, {-1057 * 16, 219 * 16, 283 * 16}}}) {
        SCOPED_TRACE(p.system);
        const auto place = second_body_of(p.system);
        const auto hull = hull_of_the_place(place);
        // (The same boxes without the unit are a station sixteen times too small.)
        const auto boxes =
            games::supply::read_hit_box_list(place.at("hull"), "cockpit.json", "'hull'");
        ASSERT_TRUE(boxes.has_value());
        const auto small = wide::shape_of(std::span<const games::combat::hit_box>(*boxes), 1);
        EXPECT_NEAR(static_cast<double>(hull.bound), static_cast<double>(small.bound * 16), 64.0);
        EXPECT_GT(hull.bound, std::int64_t{place.at("body_radius").get<int>()} * 256 / 2);
        const auto probe = wide::shape_of({}, 2);
        const auto touched = [&](int x, int y, int z) {
            wide::pose at;
            at.at = {x * 256, y * 256, z * 256};
            return wide::touch(probe, at, hull, wide::pose{}).hit;
        };
        EXPECT_TRUE(touched(0, 0, 0)) << "its spine";
        EXPECT_TRUE(touched(p.chord_end[0], p.chord_end[1], p.chord_end[2]));
        EXPECT_FALSE(touched(p.open[0], p.open[1], p.open[2]));
        // Far from every box a probe touches nothing; at the spine's end one sixteen times as far
        // as a box of units would be is touched.
        EXPECT_FALSE(touched(0, 0, place.at("body_radius").get<int>() * 2));
        // The boom and the cradle on the station's right, the bay open, the tug at the mark clear
        // and the way out clear for 24,000 units.
        const auto& dock = place.at("dock");
        const auto mark = dock.at("at").get<std::array<int, 3>>();
        EXPECT_TRUE(touched(mark[0] / 2, mark[1], 0)) << "the boom";
        EXPECT_FALSE(touched(-mark[0] / 2, mark[1], 0));
        wide::pose docked;
        docked.at = {mark[0] * 256, mark[1] * 256, mark[2] * 256};
        const auto turn = [&](std::size_t k) {
            return static_cast<wide::angle>(
                       static_cast<std::uint16_t>(dock.at("turn").at(k).get<int>()))
                   << 16;
        };
        docked.facing = wide::from_angles(turn(0), turn(1), turn(2));
        EXPECT_FALSE(wide::touch(tug, docked, hull, wide::pose{}).hit);
        const auto moved = [&](int x, int y, int z) {
            auto at = docked;
            at.at.x += x * 256, at.at.y += y * 256, at.at.z += z * 256;
            return wide::touch(tug, at, hull, wide::pose{}).hit;
        };
        EXPECT_TRUE(moved(-1000, 0, 0)) << "the bay's back wall";
        EXPECT_TRUE(moved(0, 700, 0)) << "its forward end";
        EXPECT_TRUE(moved(0, -700, 0)) << "its after end";
        EXPECT_TRUE(moved(0, 0, 600)) << "its roof";
        EXPECT_TRUE(moved(0, 0, -600)) << "its floor";
        for (int out = 0; out <= 24000; out += 500)
            EXPECT_FALSE(moved(out, 0, 0)) << out << " units out of the mark";
    }
}

TEST(long_ebb_cockpit, flown_at_a_station_the_tug_rests_on_its_hull_and_is_never_in_a_box) {
    SKIP_WITHOUT_LARGE_FILES();
    namespace wide = games::combat::wide;
    const auto& s = stations[2]; // Shepherd's: the nearest
    cockpit_game game("starspeed_long_ebb_probe_station", bodies::space);
    ASSERT_TRUE(game.begin());
    auto* const cockpit = open_cockpit(game, s.system);
    ASSERT_NE(cockpit, nullptr);
    game.walk->run_ticks(700); // (the way in)
    auto& world = wide_world_of(*cockpit);
    const auto* const station = station_of(*cockpit, s.radius);
    ASSERT_NE(station, nullptr);
    const auto hull = hull_of_the_place(second_body_of(s.system));
    // The tug is put on the line from the station's middle to the arrival, where the boxes end
    // and 6,000 units more, still, facing the middle; and flown at it with the throttle full.
    auto& tug = world.bodies[0];
    const double reach = units_away(station->at);
    const double away = double(hull.bound) / 256.0 + 6000.0;
    tug.at = tug.previous = {
        static_cast<std::int32_t>(std::lround(station->at.x - station->at.x * away / reach)),
        static_cast<std::int32_t>(std::lround(station->at.y - station->at.y * away / reach)),
        static_cast<std::int32_t>(std::lround(station->at.z - station->at.z * away / reach))};
    aim_tug_at(world, station->at);
    ASSERT_TRUE(press(*game.walk, "key:+"));
    const wide::pose body_pose{station->at, station->facing};
    int in_a_box = 0, frames = 0;
    std::int64_t last = 0;
    int still = 0;
    for (; frames < 12000 && still < 40; ++frames) {
        game.walk->run_ticks(4);
        in_a_box += wide::touch(world.shape_of_body(0), world.pose_of(0), hull, body_pose).hit;
        const std::int64_t gap = fine_between(tug.at, station->at);
        still = last - gap < 8 ? still + 1 : 0;
        last = gap;
    }
    EXPECT_EQ(in_a_box, 0) << "the tug was never left in a box";
    EXPECT_LT(frames, 12000) << "it came to rest";
    // It is stopped by the hull, well inside the sphere of the model's radius (a sphere would keep
    // it 60,000 units off), and not far from where the boxes end.
    EXPECT_LT(fine_between(tug.at, station->at), std::int64_t{s.radius} * 256);
    game.run.session->screens().pop();
}

TEST(long_ebb_cockpit, the_radar_marks_a_station_as_a_dot_at_the_rim_and_as_a_ship_once_in_range) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_station_radar", bodies::live);
    cockpit_game plain("starspeed_long_ebb_station_radar_none", bodies::live,
                       [](json& record) { record.erase("radar"); });
    for (auto* g : {&game, &plain})
        ASSERT_TRUE(g->begin());
    for (const auto& s : stations) {
        SCOPED_TRACE(s.system);
        auto* const cockpit = open_cockpit(game, s.system);
        auto* const without = open_cockpit(plain, s.system);
        ASSERT_NE(cockpit, nullptr);
        ASSERT_NE(without, nullptr);
        auto& world = cockpit_game::world_of(*cockpit);
        const auto marks = cockpit->radar_marks(0);
        const auto ships = without->radar_marks(0);
        // The ships', then the station, the world and the sun.
        ASSERT_EQ(marks.size(), ships.size() + 3);
        const auto& mark = marks[ships.size()];
        EXPECT_TRUE(mark.dot);
        EXPECT_TRUE(mark.clamp);
        EXPECT_FALSE(cockpit->radar().sees(mark));
        auto wider = cockpit->radar();
        wider.zoom_out();
        EXPECT_FALSE(wider.sees(mark));
        int index = -1;
        for (int i = 0; i < world.count; ++i)
            if (world.bodies[static_cast<std::size_t>(i)].category == 8 &&
                world.bodies[static_cast<std::size_t>(i)].radius == s.radius)
                index = i;
        ASSERT_GE(index, 0);
        const auto from = cockpit->sim().wide()->from_eye(0, index);
        EXPECT_EQ(mark.dx, from[0]);
        EXPECT_EQ(mark.dy, from[1]);
        EXPECT_EQ(mark.dz, from[2]);
        // The tug put 3,000 units from its middle sees it as the blip of a ship, in range.
        const auto& at = world.bodies[static_cast<std::size_t>(index)].at;
        put_body(world, 0, at.x / 256, at.y / 256 - 3000, at.z / 256);
        const auto near_marks = cockpit->radar_marks(0);
        ASSERT_EQ(near_marks.size(), ships.size() + 3);
        const auto& blip = near_marks[ships.size()];
        EXPECT_EQ(blip.category, 5) << "(a blip like a ship's)";
        EXPECT_FALSE(blip.dot);
        EXPECT_NEAR(static_cast<double>(blip.dy), 3000.0 - 468.0, 4.0);
        EXPECT_TRUE(cockpit->radar().sees(blip));
        game.run.session->screens().pop();
        plain.run.session->screens().pop();
    }
}

TEST(long_ebb_cockpit, a_station_pulls_the_tug_at_arrival_as_the_ark_does_and_gently_at_its_bay) {
    SKIP_WITHOUT_LARGE_FILES();
    // The law of the pack: G m / r^2 in units a frame a frame, G the constant in thousandths,
    // inside the body's own radius it falls in proportion to the distance from its middle. In fine
    // units a frame a frame (256 to a unit) the ark pulls the tug at its arrival by 0.0020.
    const double constant = json_of("rules/fight_world.json").at("gravity_constant").get<double>();
    const auto pull = [&](double mass, double radius, double r) {
        const double outside =
            constant / 1000.0 * mass / (std::max(r, radius) * std::max(r, radius));
        return 256.0 * (r >= radius ? outside : outside * r / radius);
    };
    const double ark = pull(5650000, ark_radius, 38021);
    EXPECT_NEAR(ark, 0.0020, 0.0002);
    for (const auto& s : stations) {
        SCOPED_TRACE(s.system);
        const double at_arrival = pull(s.mass, s.radius, s.distance);
        EXPECT_NEAR(at_arrival, ark, ark * 0.1) << "the pull at the arrival is the ark's";
        const auto dock = second_body_of(s.system).at("dock").at("at").get<std::array<int, 3>>();
        const double bay = std::sqrt(double(dock[0]) * dock[0] + double(dock[1]) * dock[1] +
                                     double(dock[2]) * dock[2]);
        // At its tug bay the pull is no more than the ark's strongest at her hull (0.010), so that
        // a docked tug stays docked.
        EXPECT_LT(pull(s.mass, s.radius, bay), 0.010);
        EXPECT_LT(s.mass, 2147483647);
    }
}

TEST(long_ebb_cockpit, flown_in_from_its_right_the_tug_docks_in_the_bay_of_shepherds_station) {
    SKIP_WITHOUT_LARGE_FILES();
    namespace wide = games::combat::wide;
    const auto& s = stations[2];
    const auto place = second_body_of(s.system);
    const auto& dock = place.at("dock");
    const auto bay = json_of("content/stations.json").at(s.system).at("bay");
    struct flight {
        bool docked = false;
        std::int64_t from_mark = 0;
        std::string banner;
        int frames = 0, in_a_box = 0;
        std::array<std::int64_t, 3> rests{};
    };
    // The tug put 6,000 units to the station's right of the docking place, lying as the place
    // asks, still; flown by the throttle alone, opened, shut when what is left is what
    // the engines need to stop in, and a step of the key to creep the last of the way.
    const auto fly = [&](const char* saves, const std::function<void(json&)>& change) {
        flight out;
        cockpit_game game(saves, bodies::live, change);
        if (!game.begin())
            return out;
        auto* const cockpit = open_cockpit(game, s.system);
        if (!cockpit)
            return out;
        game.walk->run_ticks(700);
        auto& world = wide_world_of(*cockpit);
        const auto* const station = station_of(*cockpit, s.radius);
        if (!station)
            return out;
        const auto turn = [&](std::size_t k) {
            return static_cast<wide::angle>(
                       static_cast<std::uint16_t>(dock.at("turn").at(k).get<int>()))
                   << 16;
        };
        const auto mark =
            from_the_arks_frame(*station, dock.at("at").at(0).get<int>(),
                                dock.at("at").at(1).get<int>(), dock.at("at").at(2).get<int>());
        const auto aim =
            wide::multiply(station->facing, wide::from_angles(turn(0), turn(1), turn(2)));
        auto& tug = world.bodies[0];
        const auto back = wide::rotate(aim, {0, -std::int64_t{6000} * 256, 0});
        tug.at = tug.previous = {static_cast<std::int32_t>(mark.x + back.x),
                                 static_cast<std::int32_t>(mark.y + back.y),
                                 static_cast<std::int32_t>(mark.z + back.z)};
        tug.set_facing(aim);
        tug.drift = {}, tug.speed = 0, tug.spin = {};
        const auto hull = hull_of_the_place(place);
        const wide::pose body_pose{station->at, station->facing};
        if (!press(*game.walk, "key:+"))
            return out;
        const std::string says = dock.at("docked").get<std::string>();
        dock_hand hand;
        for (; out.frames < 2400; ++out.frames) {
            game.walk->run_ticks(4);
            out.in_a_box +=
                wide::touch(world.shape_of_body(0), world.pose_of(0), hull, body_pose).hit;
            out.docked = out.docked || cockpit->banner() == says;
            const auto v = world.velocity_of(tug);
            const std::int64_t pace = wide::length({v.x, v.y, v.z});
            const std::int64_t left = fine_between(tug.at, mark);
            hand.step(*game.walk, world, left, pace);
            if (hand.done(pace))
                break;
        }
        for (int rest = 0; rest < 60; ++rest) {
            game.walk->run_ticks(4);
            out.docked = out.docked || cockpit->banner() == says;
        }
        out.banner = cockpit->banner();
        out.from_mark = fine_between(tug.at, mark);
        const auto own = wide::unrotate(station->facing, {std::int64_t{tug.at.x} - station->at.x,
                                                          std::int64_t{tug.at.y} - station->at.y,
                                                          std::int64_t{tug.at.z} - station->at.z});
        out.rests = {own.x / 256, own.y / 256, own.z / 256};
        game.run.session->screens().pop();
        return out;
    };
    const auto real = fly("starspeed_long_ebb_station_dock_real", {});
    EXPECT_TRUE(real.docked) << "the console said: " << real.banner;
    EXPECT_EQ(real.banner, dock.at("docked").get<std::string>()) << "the station's own words";
    EXPECT_LE(real.from_mark, std::int64_t{40} * 256) << "within the dock's tolerance";
    EXPECT_EQ(real.in_a_box, 0) << "it flew into the bay and touched no wall";
    // It rests inside the bay, all of its 1,040 by 430 by 373 within the walls (its nose to the
    // station's left: 534 ahead of its middle, 506 behind).
    EXPECT_GT(real.rests[0] - 534, bay.at(0).at(0).get<std::int64_t>());
    EXPECT_LT(real.rests[0] + 506, bay.at(0).at(1).get<std::int64_t>());
    EXPECT_GT(real.rests[1] - 215, bay.at(1).at(0).get<std::int64_t>());
    EXPECT_LT(real.rests[1] + 215, bay.at(1).at(1).get<std::int64_t>());
    EXPECT_GT(real.rests[2] - 159, bay.at(2).at(0).get<std::int64_t>());
    EXPECT_LT(real.rests[2] + 214, bay.at(2).at(1).get<std::int64_t>());
    // With no boxes (a sphere of the model's radius) the tug is kept out and is told nothing.
    const auto sphere = fly("starspeed_long_ebb_station_dock_sphere", [&](json& record) {
        record.at("scenery").at("second").at("places").at(s.system).erase("hull");
    });
    EXPECT_FALSE(sphere.docked);
    EXPECT_GT(sphere.from_mark, std::int64_t{500} * 256);
}

namespace {

/// What a flight from far off to a dock came to.
struct long_approach {
    bool docked = false;
    std::int64_t from_mark = 0; ///< the tug's middle from the mark at the end (fine units)
    std::int64_t fastest = 0;   ///< the most the tug's velocity was (fine units a frame)
    int in_a_box = 0;           ///< frames in which its boxes were in one of the base's
    int frames = 0;
    std::string banner;
};

/// The tug put `away` units before the docking mark of the base of `system` (the ark at Harbour, a
/// station at the others), still and lying as the place asks, and flown at the game's own speed
/// by the throttle alone: full throttle, shut as late as the engines can stop it, and a step of
/// the key to creep the last of the way (`dock_hand`).
long_approach dock_from_afar(const char* saves, const std::string& system, std::int64_t away) {
    namespace wide = games::combat::wide;
    long_approach out;
    cockpit_game game(saves, bodies::live);
    if (!game.begin())
        return out;
    auto* const cockpit = open_cockpit(game, system);
    if (!cockpit)
        return out;
    game.walk->run_ticks(700); // (the way in)
    auto& world = wide_world_of(*cockpit);
    const bool ark = system == "harbour";
    const wide::body* body = ark ? ark_of(*cockpit) : nullptr;
    for (const auto& s : stations)
        if (system == s.system)
            body = station_of(*cockpit, s.radius);
    if (!body)
        return out;
    const auto place = second_body_of(system);
    const auto& dock = place.at("dock");
    const std::string says =
        ark ? std::string("Docked with the ark.") : dock.at("docked").get<std::string>();
    const auto turn = [&](std::size_t k) {
        return static_cast<wide::angle>(
                   static_cast<std::uint16_t>(dock.at("turn").at(k).get<int>()))
               << 16;
    };
    const auto mark =
        from_the_arks_frame(*body, dock.at("at").at(0).get<int>(), dock.at("at").at(1).get<int>(),
                            dock.at("at").at(2).get<int>());
    const auto aim = wide::multiply(body->facing, wide::from_angles(turn(0), turn(1), turn(2)));
    auto& tug = world.bodies[0];
    const auto back = wide::rotate(aim, {0, -away * 256, 0});
    tug.at = tug.previous = {static_cast<std::int32_t>(mark.x + back.x),
                             static_cast<std::int32_t>(mark.y + back.y),
                             static_cast<std::int32_t>(mark.z + back.z)};
    tug.set_facing(aim);
    tug.drift = {}, tug.speed = 0, tug.spin = {};
    const auto hull = ark ? hull_of_the_ark() : hull_of_the_place(place);
    const wide::pose body_pose{body->at, body->facing};
    if (!press(*game.walk, "key:+")) // (full throttle; the assist is on)
        return out;
    dock_hand hand;
    for (; out.frames < 2400; ++out.frames) {
        game.walk->run_ticks(4);
        out.in_a_box += wide::touch(world.shape_of_body(0), world.pose_of(0), hull, body_pose).hit;
        out.docked = out.docked || cockpit->banner() == says;
        const auto v = world.velocity_of(tug);
        const std::int64_t pace = wide::length({v.x, v.y, v.z});
        out.fastest = std::max(out.fastest, pace);
        hand.step(*game.walk, world, fine_between(tug.at, mark), pace);
        if (hand.done(pace))
            break;
    }
    for (int rest = 0; rest < 60; ++rest) {
        game.walk->run_ticks(4);
        out.docked = out.docked || cockpit->banner() == says;
    }
    out.banner = cockpit->banner();
    out.from_mark = fine_between(tug.at, mark);
    game.run.session->screens().pop();
    return out;
}

} // namespace

// The dock asks for 40 units and a speed of 2, and at the shipped speed the tug moves 258 units a
// frame at its top and needs 11,762 units to stop from it: a pilot flies the last of the way
// slowly, as the flights below do. They start 24,000 units out, far enough for the tug to reach
// its top speed and to brake from it, and ask nothing of the dock's own terms but what they were.
TEST(long_ebb_cockpit, flown_in_at_full_speed_from_far_off_the_tug_docks_at_the_ark) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto r = dock_from_afar("starspeed_long_ebb_dock_far_ark", "harbour", 24000);
    // (The top speed: 2,069 speed units, 66,207 fine units a frame.)
    EXPECT_GT(r.fastest, std::int64_t{66000}) << "it flew at its full speed before it braked";
    EXPECT_TRUE(r.docked) << "the console said: " << r.banner;
    EXPECT_LE(r.from_mark, std::int64_t{40} * 256) << "within the dock's tolerance";
    EXPECT_EQ(r.in_a_box, 0) << "it touched no wall";
    EXPECT_LT(r.frames, 600) << "in about forty seconds";
}

TEST(long_ebb_cockpit, flown_in_at_full_speed_from_far_off_the_tug_docks_at_a_station) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const char* const system : {"lectern", "anvil", "shepherd"}) {
        SCOPED_TRACE(system);
        const auto r = dock_from_afar(
            (std::string("starspeed_long_ebb_dock_far_") + system).c_str(), system, 24000);
        EXPECT_GT(r.fastest, std::int64_t{66000}) << "it flew at its full speed before it braked";
        EXPECT_TRUE(r.docked) << "the console said: " << r.banner;
        EXPECT_LE(r.from_mark, std::int64_t{40} * 256) << "within the dock's tolerance";
        EXPECT_EQ(r.in_a_box, 0) << "it touched no wall";
        EXPECT_LT(r.frames, 600) << "in about forty seconds";
    }
}

namespace {

/// A fight against the hammer's fleet in which the nearest ship is put 2,500 units ahead of the
/// tug, `tell` is run, and a few ticks later the picture is taken (a copy). The same fight with
/// nothing told gives the picture to set it against.
content::image picture_after(const std::function<void(games::combat::wide::wide_world&, int)>& tell,
                             const char* saves) {
    cockpit_game game(saves);
    EXPECT_TRUE(game.begin());
    auto* const screen = game.fight(3, 1, 30);
    EXPECT_NE(screen, nullptr);
    if (!screen)
        return {};
    auto& world = cockpit_game::world_of(*screen);
    int ship = -1;
    for (int i = 2; i < world.count && ship < 0; ++i)
        if (is_enemy_ship(screen->sim().at(i)))
            ship = i;
    EXPECT_GE(ship, 2);
    const auto& tug = world.bodies[0];
    put_body(world, ship, tug.at.x / fine_units, tug.at.y / fine_units + 2500,
             tug.at.z / fine_units);
    if (tell)
        tell(world, ship);
    game.walk->run_ticks(8);
    return game.walk->picture();
}

games::combat::strike blow(games::combat::strike::weapon how, games::combat::strike::result what,
                           int victim, bool ours, int damage = 40, int box = -1) {
    games::combat::strike s;
    s.how = how, s.what = what, s.victim = victim, s.ours = ours, s.damage = damage, s.box = box;
    return s;
}

} // namespace

TEST(long_ebb_cockpit, the_pack_has_the_tug_show_a_blow_where_it_struck_by_its_own_colours) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_hit_numbers");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(3, 1, 4);
    ASSERT_NE(screen, nullptr);
    const auto& n = cockpit_game::world_of(*screen).numbers();
    EXPECT_EQ(n.hit_effects, 1);
    EXPECT_GT(n.hit_shake, 0);
    EXPECT_GT(n.hit_nudge, 0);
    // Every colour the effects name is an entry of the game's palette (entries 1 to 224).
    const auto& effects = game.run.host->data().fight_effects;
    ASSERT_TRUE(effects.given);
    const auto in_palette = [](int c) { return c >= 1 && c <= 224; };
    for (const auto* side : {&effects.dealt, &effects.taken})
        for (const auto& weapon : *side)
            for (const auto& look : weapon)
                for (const int c : look.colours)
                    EXPECT_TRUE(in_palette(c)) << c;
    EXPECT_TRUE(in_palette(effects.viewport.flash_colour)) << effects.viewport.flash_colour;
    // The window gives static only: it holds no marks, and the sheet ships no art for them.
    EXPECT_GT(effects.viewport.flash_frames, 0);
    EXPECT_EQ(effects.viewport.most_marks, 0);
    EXPECT_TRUE(effects.viewport.picture.empty());
    const auto cuts = json_of("pictures/hit_effects.cuts.json");
    EXPECT_FALSE(cuts.contains("marks"));
    for (const auto& [name, box] : cuts.at("cuts").items())
        EXPECT_NE(name.rfind("mark.", 0), 0u) << name;
    // The tug's cabin is the last of its five boxes.
    const auto boxes = json_of("content/hit_boxes.json");
    EXPECT_EQ(static_cast<int>(boxes.at("player").at(1).size()), effects.viewport.cabin_box + 1);
}

TEST(long_ebb_cockpit, a_blow_is_seen_where_it_struck_in_a_look_for_each_weapon_and_for_the_tug) {
    SKIP_WITHOUT_LARGE_FILES();
    using weapon = games::combat::strike::weapon;
    using result = games::combat::strike::result;
    const places p;
    const auto before = picture_after({}, "starspeed_long_ebb_hit_base");
    shoot(before, "blow_none.png");
    struct kind {
        const char* name;
        weapon how;
        result what;
        bool ours;
        int entry; ///< the first (brightest) colour of its look
    };
    const std::vector<kind> kinds = {
        {"bolt_hull", weapon::bolt, result::hull, false, 95},
        {"bolt_shield", weapon::bolt, result::shield, false, 207},
        {"bolt_turned", weapon::bolt, result::turned, false, 16},
        {"missile_hull", weapon::missile, result::hull, false, 95},
        {"ram_hull", weapon::ram, result::hull, false, 95},
        {"on_tug_bolt_hull", weapon::bolt, result::hull, true, 223},
        {"on_tug_bolt_shield", weapon::bolt, result::shield, true, 175},
        {"on_tug_beam_hull", weapon::beam, result::hull, true, 223},
        {"on_tug_ray_hull", weapon::ray, result::hull, true, 223},
    };
    for (const auto& k : kinds) {
        const auto picture = picture_after(
            [&](games::combat::wide::wide_world& w, int ship) {
                auto s = blow(k.how, k.what, k.ours ? 0 : ship, k.ours);
                // (A blow on the tug is struck above its bow, in view of the window: lower on
                // the bow it is behind the console, and is not seen.)
                if (k.ours)
                    s.offset = {0, 700 * fine_units, 50 * fine_units};
                w.strikes.push_back(s);
            },
            "starspeed_long_ebb_hit_look");
        shoot(picture, std::string("blow_") + k.name + ".png");
        const auto colour = p.entry(k.entry);
        // (Counted in the glass and what is round it, above the console.)
        const int more =
            count_of(picture, 0, 0, 960, 352, colour) - count_of(before, 0, 0, 960, 352, colour);
        EXPECT_GT(more, 30) << k.name;
    }
    // The same blows on the tug from farther off, heavy ones too, for the shots only.
    struct far_blow {
        const char* name;
        weapon how;
        result what;
    };
    for (const auto& far : {far_blow{"on_tug_far_bolt_hull", weapon::bolt, result::hull},
                            far_blow{"on_tug_far_bolt_shield", weapon::bolt, result::shield},
                            far_blow{"on_tug_far_missile_hull", weapon::missile, result::hull},
                            far_blow{"on_tug_far_ram_hull", weapon::ram, result::hull}}) {
        const auto picture = picture_after(
            [&](games::combat::wide::wide_world& w, int) {
                auto s = blow(far.how, far.what, 0, true);
                s.offset = {0, 3000 * fine_units, 0};
                w.strikes.push_back(s);
            },
            "starspeed_long_ebb_hit_look");
        shoot(picture, std::string("blow_") + far.name + ".png");
    }
}

TEST(long_ebb_cockpit, a_blow_on_the_cabin_gives_the_window_static_and_leaves_no_mark) {
    SKIP_WITHOUT_LARGE_FILES();
    using weapon = games::combat::strike::weapon;
    using result = games::combat::strike::result;
    const places p;
    // The window shortly after a blow on the cabin, and long after it (or at the same times with
    // no blow).
    const auto flown = [&](bool struck) {
        cockpit_game game("starspeed_long_ebb_hit_window");
        EXPECT_TRUE(game.begin());
        auto* const screen = game.fight(3, 1, 30);
        EXPECT_NE(screen, nullptr);
        // (The fleet is put far off and still, in both: a fleet of the shipped speed is on the tug
        // in seconds, and a blow on the cabin would then change what the fight goes on to show.)
        for (int i = 2; i < cockpit_game::world_of(*screen).count; ++i)
            if (auto& b = cockpit_game::world_of(*screen).bodies[static_cast<std::size_t>(i)];
                b.category == 5) {
                put_body(cockpit_game::world_of(*screen), i, 900000 + 20000 * i, 900000, 0);
                b.speed = b.top_speed = b.want_speed = b.accel = b.turn_rate = 0;
            }
        if (struck)
            cockpit_game::world_of(*screen).strikes.push_back(
                blow(weapon::bolt, result::hull, 0, true, 80, 4));
        game.walk->run_ticks(8);
        const auto first = game.walk->picture();
        shoot(first, struck ? "window_first.png" : "window_first_none.png");
        game.walk->run_ticks(200);
        shoot(game.walk->picture(), struck ? "window_later.png" : "window_later_none.png");
        return std::pair{first, game.walk->picture()};
    };
    const auto [first, later] = flown(true);
    const auto [first_none, later_none] = flown(false);
    const auto grain = p.entry(223);
    EXPECT_GT(count_of(first, 0, 0, 960, 540, grain),
              count_of(first_none, 0, 0, 960, 540, grain) + 10000)
        << "the static over the window";
    EXPECT_EQ(later.pixels, later_none.pixels) << "nothing of the blow stays on the window";
}

TEST(long_ebb_cockpit, a_blow_on_the_tug_is_seen_from_a_craft_that_looks_back_at_it) {
    SKIP_WITHOUT_LARGE_FILES();
    using weapon = games::combat::strike::weapon;
    using result = games::combat::strike::result;
    const places p;
    const auto kinds = json_of("rules/fight_shape.json").at("launch_types");
    int kind = -1;
    for (std::size_t k = 0; k < kinds.size(); ++k)
        if (kinds.at(k).value("item", "") == "gnat")
            kind = static_cast<int>(k);
    ASSERT_GE(kind, 0);
    // The gnat flown, 1500 units ahead of the tug and turned about to look at it; with a blow told
    // on the tug's bow (`what`), or none.
    const auto picture = [&](int how, int what, const char* name) {
        cockpit_game game("starspeed_long_ebb_hit_craft");
        EXPECT_TRUE(game.begin());
        auto* const screen = game.fight(2, 1, 4);
        EXPECT_NE(screen, nullptr);
        auto& world = cockpit_game::world_of(*screen);
        for (int i = world.count - 1; i >= 2; --i)
            if (world.bodies[static_cast<std::size_t>(i)].category == 5) {
                put_body(world, i, 0, -200000, 0);
                world.bodies[static_cast<std::size_t>(i)].speed = 0;
            }
        const int n = world.launch_missile(kind, -1);
        EXPECT_GE(n, 2);
        auto& b = world.bodies[static_cast<std::size_t>(n)];
        b.eject = 0, b.release_left = 0, b.speed = b.top_speed = 0;
        put_body(world, 0, 0, 0, 0);
        turn_body(world, 0, 0, 0, 0);
        world.bodies[0].speed = 0;
        put_body(world, n, 0, 1500, 0);
        turn_body(world, n, 0x8000, 0, 0);
        world.viewpoint = n;
        game.walk->run_ticks(8);
        if (how >= 0) {
            auto s = blow(static_cast<weapon>(how), static_cast<result>(what), 0, true, 40, -1);
            s.offset = {120 * fine_units, 350 * fine_units, 40 * fine_units};
            world.strikes.push_back(s);
            game.walk->run_ticks(8);
        }
        shoot(game.walk->picture(), name);
        return game.walk->picture();
    };
    const auto none = picture(-1, 0, "craft_view_no_blow.png");
    const auto hull = picture(static_cast<int>(weapon::bolt), static_cast<int>(result::hull),
                              "craft_view_blow_on_tug_hull.png");
    const auto shield = picture(static_cast<int>(weapon::bolt), static_cast<int>(result::shield),
                                "craft_view_blow_on_tug_shield.png");
    EXPECT_GT(count_of(hull, 0, 0, 960, 540, p.entry(223)) -
                  count_of(none, 0, 0, 960, 540, p.entry(223)),
              20);
    EXPECT_GT(count_of(shield, 0, 0, 960, 540, p.entry(175)) -
                  count_of(none, 0, 0, 960, 540, p.entry(175)),
              20);
}

// ---- the cabin's windows ---------------------------------------------------------------------

namespace {

/// A vertical face of the tug's glass, as the mesh has it: its outward normal (x right, y up, z
/// ahead) and the middle of its corners, in the model's metres.
struct glass_face {
    std::array<double, 3> normal{}, middle{};
};

/// Every upright planar face of the glass of the tug's wheelhouse, from the glTF file itself.
std::vector<glass_face> tug_glass() {
    const auto bytes = text_of("models/tug.glb");
    const auto model =
        formats::decode_gltf({reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()});
    EXPECT_TRUE(model);
    std::vector<glass_face> out;
    if (!model)
        return out;
    const formats::gltf_mesh* glass = nullptr;
    for (const auto& mesh : model->meshes)
        if (std::abs(mesh.colour[0] - 0.149f) < 0.01f &&
            std::abs(mesh.colour[1] - 0.616f) < 0.01f && std::abs(mesh.colour[2] - 0.667f) < 0.01f)
            glass = &mesh;
    EXPECT_NE(glass, nullptr) << "the glass is the mesh of the material tug_cabin (blue)";
    if (!glass)
        return out;
    std::array<double, 3> centre{};
    for (const auto& p : glass->positions)
        for (std::size_t k = 0; k < 3; ++k)
            centre[k] += double{p[k]} / static_cast<double>(glass->positions.size());
    std::map<std::array<long, 3>, std::set<std::array<long, 3>>> corners;
    std::map<std::array<long, 3>, std::array<double, 3>> normals;
    for (std::size_t i = 0; i + 2 < glass->indices.size(); i += 3) {
        std::array<std::array<double, 3>, 3> v{};
        for (std::size_t c = 0; c < 3; ++c)
            for (std::size_t k = 0; k < 3; ++k)
                v[c][k] = double{glass->positions[glass->indices[i + c]][k]};
        const std::array<double, 3> a{v[1][0] - v[0][0], v[1][1] - v[0][1], v[1][2] - v[0][2]},
            b{v[2][0] - v[0][0], v[2][1] - v[0][1], v[2][2] - v[0][2]};
        std::array<double, 3> n{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2],
                                a[0] * b[1] - a[1] * b[0]};
        const double length = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        double outward = 0;
        for (std::size_t k = 0; k < 3; ++k) {
            n[k] /= length;
            outward += n[k] * ((v[0][k] + v[1][k] + v[2][k]) / 3 - centre[k]);
        }
        if (outward < 0)
            for (auto& x : n)
                x = -x;
        if (std::abs(n[1]) > 0.01)
            continue; // (a roof or a floor)
        const std::array<long, 3> key{std::lround(n[0] * 1000), std::lround(n[1] * 1000),
                                      std::lround(n[2] * 1000)};
        normals[key] = n;
        for (const auto& p : v)
            corners[key].insert(
                {std::lround(p[0] * 1000), std::lround(p[1] * 1000), std::lround(p[2] * 1000)});
    }
    for (const auto& [key, set] : corners) {
        glass_face face;
        face.normal = normals[key];
        for (const auto& p : set)
            for (std::size_t k = 0; k < 3; ++k)
                face.middle[k] += p[k] / 1000.0 / static_cast<double>(set.size());
        out.push_back(face);
    }
    return out;
}

/// The colour of a lamp's middle in the picture shown: the colour it is painted.
rgb lamp_colour(const content::image& picture, const json& lamp) {
    const auto& a = lamp.at("area");
    return at(picture, 2 * (a.at("x").get<int>() + a.at("w").get<int>() / 2),
              2 * (a.at("y").get<int>() + a.at("h").get<int>() / 2));
}

} // namespace

TEST(long_ebb_cockpit, the_cabins_four_windows_are_four_faces_of_the_glass_in_the_tugs_mesh) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto faces = tug_glass();
    ASSERT_EQ(faces.size(), 6u) << "the glass has six upright faces: four walls and two at the bow";
    const json windows = json_of("layouts/cockpit.json").at("windows");
    ASSERT_EQ(windows.size(), 4u);
    // Ahead, right, astern and left (clockwise seen from above), in the order V takes them.
    const std::array<std::array<double, 2>, 4> wanted{{{0, 1}, {1, 0}, {0, -1}, {-1, 0}}};
    const double scale = json_of("models/ships.json").at("meshes").at(1).at("scale").get<double>();
    EXPECT_EQ(json_of("models/ships.json").at("meshes").at(1).at("name"), "tug");
    std::set<const glass_face*> used;
    for (std::size_t i = 0; i < 4; ++i) {
        SCOPED_TRACE(i);
        const glass_face* face = &faces[0];
        for (const auto& f : faces)
            if (f.normal[0] * wanted[i][0] + f.normal[2] * wanted[i][1] >
                face->normal[0] * wanted[i][0] + face->normal[2] * wanted[i][1])
                face = &f;
        EXPECT_TRUE(used.insert(face).second) << "each window is a face of its own";
        const auto& w = windows.at(i);
        // The eye is in the middle of the face, a few units inside it (a unit is a twenty-fourth
        // of a metre: x right, y ahead, z up).
        const double inside = 0.25 * scale;
        EXPECT_NEAR(w.at("x").get<double>(), (face->middle[0] - 0.25 * face->normal[0]) * scale,
                    0.51);
        EXPECT_NEAR(w.at("y").get<double>(), (face->middle[2] - 0.25 * face->normal[2]) * scale,
                    0.51);
        EXPECT_NEAR(w.at("z").get<double>(), (face->middle[1] - 0.25 * face->normal[1]) * scale,
                    0.51);
        EXPECT_NEAR(inside, 6.0, 1e-9);
        // It looks out along the face's normal.
        const double yaw = std::atan2(face->normal[0], face->normal[2]) / (2 * std::numbers::pi);
        double turned = w.at("yaw").get<double>() / 65536.0 - yaw;
        turned -= std::round(turned);
        EXPECT_NEAR(turned * 65536, 0, 1.01);
        EXPECT_EQ(w.at("pitch").get<int>(), 0) << "an upright face looks level";
    }
    // The four look ahead, to the right, astern and to the left as their names say, and stand in
    // the cabin (x within the glass, ahead of the cabin's back wall, below its roof).
    const auto yaw = [&](std::size_t i) { return windows.at(i).at("yaw").get<int>(); };
    EXPECT_EQ(yaw(0), 0);
    EXPECT_NEAR(yaw(1), 16384, 800)
        << "right is 90 degrees round, within the 4 degrees the glass is tilted";
    EXPECT_EQ(yaw(2), 32768);
    EXPECT_NEAR(yaw(3), 49152, 800);
    for (std::size_t i = 0; i < 4; ++i) {
        const auto& w = windows.at(i);
        EXPECT_LT(std::abs(w.at("x").get<int>()), 108);
        EXPECT_GT(w.at("y").get<int>(), 17 * 24);
        EXPECT_LT(w.at("y").get<int>(), 22 * 24);
        EXPECT_GT(w.at("z").get<int>(), 4 * 24);
        EXPECT_LT(w.at("z").get<int>(), 7 * 24);
    }
}

TEST(long_ebb_cockpit, v_looks_out_of_each_window_in_turn_and_wraps_and_a_lamp_says_which) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_windows");
    ASSERT_TRUE(game.begin());
    auto* const fight = game.fight(2, 0, 4);
    ASSERT_NE(fight, nullptr);
    const places p;
    const auto& lamps = p.layout.at("indicators");
    // A lamp is round, with a shade and a glint, so it is several rectangles of the layout: as
    // many for each of the four windows.
    ASSERT_FALSE(lamps.empty());
    ASSERT_EQ(lamps.size() % 4, 0u) << "as many pieces for each window";
    int pieces[4] = {};
    for (const auto& lamp : lamps) {
        const int window = lamp.at("index").get<int>();
        ASSERT_GE(window, 0);
        ASSERT_LT(window, 4);
        ++pieces[window];
    }
    for (const int count : pieces)
        EXPECT_EQ(static_cast<std::size_t>(count), lamps.size() / 4) << "one lamp for each window";
    // The lamps are the first four of the five round ones of the centre panel: not one of the
    // part lights' places.
    for (const auto& lamp : lamps) {
        const auto& a = lamp.at("area");
        for (const auto& light : p.lights) {
            const bool apart =
                a.at("x").get<int>() + a.at("w").get<int>() <= light.at("x").get<int>() ||
                light.at("x").get<int>() + light.at("width").get<int>() <= a.at("x").get<int>() ||
                a.at("y").get<int>() + a.at("h").get<int>() <= light.at("y").get<int>() ||
                light.at("y").get<int>() + light.at("height").get<int>() <= a.at("y").get<int>();
            EXPECT_TRUE(apart) << "a lamp over a part's light";
        }
    }
    const auto lit = [&](const content::image& picture, int window) {
        for (const auto& lamp : lamps) {
            const int i = lamp.at("index").get<int>();
            const auto want = p.entry(lamp.at(i == window ? "on" : "off").get<int>());
            EXPECT_EQ(lamp_colour(picture, lamp), want) << "lamp " << i << " in window " << window;
        }
    };
    game.walk->run_ticks(6);
    lit(game.walk->picture(), -1); // (before the first press the view is from the eye, all dark)
    EXPECT_EQ(wide_world_of(*fight).window, std::nullopt);
    std::vector<content::image> frames;
    const char* const names[] = {"ahead", "right", "astern", "left"};
    // The words the cockpit says as the view goes to each window are the pack's, and it says
    // nothing before the first press.
    const auto said = json_of("content/fight_words.json").at("window_views");
    ASSERT_EQ(said.size(), 4u);
    EXPECT_EQ(json_of("words/screens.json").at("fight").at("windows"), said);
    EXPECT_EQ(said, json::array(
                        {"Looking ahead.", "Looking right.", "Looking astern.", "Looking left."}));
    EXPECT_TRUE(fight->message_line().empty());
    for (int press_number = 0; press_number < 6; ++press_number) {
        const int window = press_number % 4;
        SCOPED_TRACE(press_number);
        ASSERT_TRUE(press(*game.walk, "key:v"));
        game.walk->run_ticks(4);
        EXPECT_EQ(fight->message_line(),
                  said.at(static_cast<std::size_t>(window)).get<std::string>());
        ASSERT_TRUE(wide_world_of(*fight).window.has_value());
        const auto& turned = p.layout.at("windows").at(static_cast<std::size_t>(window));
        EXPECT_EQ(wide_world_of(*fight).window->offset[1], turned.at("y").get<int>());
        EXPECT_EQ(wide_world_of(*fight).window->yaw, turned.at("yaw").get<int>());
        lit(game.walk->picture(), window);
        if (press_number < 4) {
            frames.push_back(game.walk->picture());
            shoot(frames.back(), std::string("window_") + names[window] + ".png");
        }
    }
    // Each window shows another view.
    const auto view = cockpit_window();
    for (std::size_t a = 0; a < 4; ++a)
        for (std::size_t b = a + 1; b < 4; ++b)
            EXPECT_GT(differing_pixels(frames[a], frames[b], view), 500)
                << names[a] << " and " << names[b] << " see different things";
}

TEST(long_ebb_cockpit, v_turns_the_view_clockwise_and_a_ship_on_a_side_is_in_that_sides_window) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_windows_clockwise");
    ASSERT_TRUE(game.begin());
    auto* const fight = game.fight(2, 0, 4);
    ASSERT_NE(fight, nullptr);
    // A side of the tug in its own axes: x to its right, y ahead.
    struct side {
        const char* words;
        int x, y;
    };
    const std::array<side, 4> sides{{{"Looking ahead.", 0, 1},
                                     {"Looking right.", 1, 0},
                                     {"Looking astern.", 0, -1},
                                     {"Looking left.", -1, 0}}};
    // Where a point (the tug's axes, whole units from its centre) is seen in the view as it is.
    const auto seen = [&](int x, int y) {
        auto& world = wide_world_of(*fight);
        const auto& tug = world.bodies[0];
        const auto off = games::combat::wide::rotate(
            tug.facing, {std::int64_t{x} * fine_units, std::int64_t{y} * fine_units, 0});
        put_body(world, 2, static_cast<int>((tug.at.x + off.x) / fine_units),
                 static_cast<int>((tug.at.y + off.y) / fine_units),
                 static_cast<int>(tug.at.z / fine_units));
        const auto* const wide = fight->sim().wide();
        const auto d = wide->view_from_eye(0, 2);
        return games::flight::project_point_wide(wide->view_projection(0), d[0], d[1], d[2], 160,
                                                 100);
    };
    for (std::size_t press_number = 0; press_number < 5; ++press_number) {
        const std::size_t window = press_number % 4;
        SCOPED_TRACE(sides[window].words);
        ASSERT_TRUE(press(*game.walk, "key:v"));
        game.walk->run_ticks(4);
        EXPECT_EQ(fight->message_line(), sides[window].words);
        // A ship far off on that side is near the middle of the view, and on no other side.
        for (std::size_t other = 0; other < 4; ++other) {
            const auto at = seen(20000 * sides[other].x, 20000 * sides[other].y);
            if (other == window) {
                EXPECT_TRUE(at.in_front);
                EXPECT_NEAR(at.x, 160, 40);
            } else {
                EXPECT_TRUE(!at.in_front || std::abs(at.x - 160) > 160)
                    << "seen from " << sides[other].words;
            }
        }
        // And clockwise: what is toward the next side round is to the right in this view.
        const side& next = sides[(window + 1) % 4];
        const auto at =
            seen(20000 * sides[window].x + 5000 * next.x, 20000 * sides[window].y + 5000 * next.y);
        EXPECT_TRUE(at.in_front);
        EXPECT_GT(at.x, 170);
    }
}

TEST(long_ebb_cockpit, a_yawing_tug_at_speed_is_seen_out_of_the_aft_window_as_that_window_sees_it) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_window_motion");
    ASSERT_TRUE(game.begin());
    auto* const fight = game.fight(2, 0, 4);
    ASSERT_NE(fight, nullptr);
    ASSERT_TRUE(press(*game.walk, "key:+")); // (full throttle)
    game.walk->run_ticks(60);
    game.walk->feed(key("key:right", true));
    game.walk->run_ticks(10);
    game.walk->feed(key("key:right", false));
    game.walk->run_ticks(2);
    const auto fore = game.walk->picture();
    shoot_full(fore, "motion_fore_after_yaw.png");
    // The astern window is the third press of V.
    for (int k = 0; k < 3; ++k)
        ASSERT_TRUE(press(*game.walk, "key:v"));
    game.walk->run_ticks(4);
    const auto aft = game.walk->picture();
    shoot_full(aft, "motion_aft_after_yaw.png");
    EXPECT_GT(differing_pixels(fore, aft, cockpit_window()), 500);
    const auto& world = wide_world_of(*fight);
    EXPECT_GT(world.bodies[0].speed, 0) << "the tug is going";
    ASSERT_TRUE(world.window.has_value());
    EXPECT_EQ(world.window->yaw, 32768) << "the astern window";
}

TEST(long_ebb_cockpit, a_window_changes_only_what_is_drawn_not_the_fight_or_the_readings) {
    SKIP_WITHOUT_LARGE_FILES();
    // The same fight twice, steered the same, once with V pressed twice on the way and once not.
    struct result {
        std::uint64_t hash = 0;
        int heading = 0, pitch = 0;
        content::image picture;
    };
    const auto fly = [&](const char* saves, bool windows) {
        result out;
        cockpit_game game(saves);
        if (!game.begin())
            return out;
        auto* const fight = game.fight(2, 0, 4);
        if (!fight)
            return out;
        for (int step = 0; step < 6; ++step) {
            game.walk->feed(key("key:left", true));
            game.walk->run_ticks(3);
            game.walk->feed(key("key:left", false));
            if (step == 1 || step == 3)
                press(*game.walk,
                      windows ? "key:v" : "key:left_shift"); // (a key that does nothing here)
            game.walk->run_ticks(3);
        }
        out.hash = wide_world_of(*fight).hash();
        out.heading = wide_world_of(*fight).bodies[0].heading16();
        out.pitch = wide_world_of(*fight).bodies[0].pitch16();
        out.picture = game.walk->picture();
        return out;
    };
    const auto plain = fly("starspeed_long_ebb_window_plain", false);
    const auto windowed = fly("starspeed_long_ebb_window_looked", true);
    ASSERT_NE(plain.hash, 0u);
    EXPECT_EQ(windowed.hash, plain.hash) << "the fight does not know which way the pilot looks";
    EXPECT_EQ(windowed.heading, plain.heading);
    EXPECT_EQ(windowed.pitch, plain.pitch);
    EXPECT_NE(plain.heading, 0) << "the steering turned the tug";
    ASSERT_FALSE(windowed.picture.pixels.empty());
    const auto view = cockpit_window();
    EXPECT_GT(differing_pixels(plain.picture, windowed.picture, view), 2000)
        << "the view does look out of another place";
    // The radar and the target's display, which read the tug's own nose, are drawn as they were.
    const auto layout = json_of("layouts/cockpit.json");
    for (const char* name : {"radar", "display"}) {
        const auto& r = layout.at(name);
        const games::screens::cockpit_rect area{r.at("x").get<int>(), r.at("y").get<int>(),
                                                r.at("w").get<int>(), r.at("h").get<int>()};
        EXPECT_EQ(differing_pixels(plain.picture, windowed.picture, area), 0) << name;
    }
}

// ---- the cockpits of the craft ---------------------------------------------------------------

namespace {

/// What a flown craft's cockpit is made of: its place in the layout, the pictures it names, and the
/// palette the pictures show in.
struct craft_cockpit {
    games::screens::cockpit_layout layout;
    const games::screens::cockpit_layout::craft_place* place = nullptr;
    content::image panel, frame;

    explicit craft_cockpit(int kind) {
        const auto read = games::screens::read_cockpit_layout(text_of("layouts/cockpit.json"),
                                                              "layouts/cockpit.json");
        EXPECT_TRUE(read) << (read ? "" : read.error().message);
        if (!read)
            return;
        layout = *read;
        place = layout.craft_of(kind);
        EXPECT_NE(place, nullptr) << "kind " << kind << " has a cockpit of its own";
        if (!place)
            return;
        panel = entries_of(("pictures/" + place->panel + ".png").c_str());
        frame = entries_of(("pictures/" + place->frame + ".png").c_str());
    }
    int panel_at(int x, int y) const {
        return panel.pixels[static_cast<std::size_t>(y * panel.width + x)];
    }
    int frame_at(int x, int y) const {
        return frame.pixels[static_cast<std::size_t>(y * frame.width + x)];
    }
};

/// The craft of `kind` launched in the fight, brought to rest in empty space with its nose along +y
/// and flown, the fleet and the tug put out of its way. Returns its body's number.
int fly_craft(games::screens::combat_screen& screen, cockpit_game& game, int kind) {
    auto& world = cockpit_game::world_of(screen);
    for (int i = world.count - 1; i >= 2; --i)
        if (world.bodies[static_cast<std::size_t>(i)].category == 5) {
            put_body(world, i, 0, -200000, 0);
            world.bodies[static_cast<std::size_t>(i)].speed = 0;
        }
    const int n = world.launch_missile(kind, -1);
    EXPECT_GE(n, 2);
    auto& b = world.bodies[static_cast<std::size_t>(n)];
    b.eject = 0, b.release_left = 0, b.speed = 0;
    put_body(world, 0, 0, -3000, 0);
    turn_body(world, 0, 0, 0, 0);
    world.bodies[0].speed = 0;
    world.bodies[0].drift = {};
    put_body(world, n, 0, 0, 0);
    turn_body(world, n, 0, 0, 0);
    world.viewpoint = n;
    game.walk->run_ticks(8);
    return n;
}

/// The kind of craft the rules number `item`.
int kind_of(const char* item) {
    const auto kinds = json_of("rules/fight_shape.json").at("launch_types");
    for (std::size_t k = 0; k < kinds.size(); ++k)
        if (kinds.at(k).value("item", "") == item)
            return static_cast<int>(k);
    return -1;
}

/// How many pixels of the part of the space (x, y, w, h) are not `clear`.
int not_clear(const content::image& picture, int x, int y, int w, int h, const rgb& clear) {
    int found = 0;
    for (int j = 2 * y; j < 2 * (y + h); ++j)
        for (int i = 2 * x; i < 2 * (x + w); ++i)
            found += !(at(picture, i, j) == clear);
    return found;
}

} // namespace

TEST(long_ebb_cockpit, the_fighter_and_the_kamikaze_craft_each_have_a_cockpit_laid_out_for_them) {
    SKIP_WITHOUT_LARGE_FILES();
    const int hornet = kind_of("hornet"), maul = kind_of("maul");
    ASSERT_GE(hornet, 0);
    ASSERT_GE(maul, 0);
    const craft_cockpit fighter(hornet), shell(maul);
    ASSERT_NE(fighter.place, nullptr);
    ASSERT_NE(shell.place, nullptr);
    EXPECT_EQ(fighter.layout.craft_of(kind_of("gnat")), nullptr) << "the gnat has the plain panel";
    EXPECT_NE(fighter.place->panel, shell.place->panel);
    EXPECT_NE(fighter.place->frame, shell.place->frame);
    // The fighter's radar is wider than the tug's and larger than the radar's drawing, and the
    // pieces of its instruments are bigger than the plain panel's.
    const auto& radar = fighter.layout.radar;
    EXPECT_GT(fighter.place->place.radar_w, radar.w);
    EXPECT_GT(fighter.place->place.radar_h, 75);
    EXPECT_TRUE(fighter.place->place.show_radar);
    EXPECT_TRUE(fighter.place->place.show_charge);
    EXPECT_TRUE(fighter.place->place.show_speed);
    EXPECT_TRUE(fighter.place->place.show_hull);
    EXPECT_GT(fighter.place->place.piece_h, fighter.layout.missile.piece_h);
    EXPECT_GT(fighter.place->place.piece_w, fighter.layout.missile.piece_w);
    // The kamikaze craft shows its speed, its integrity and a radar between them, and nothing
    // else: the hull's piece at the left of the radar, the speed's at its right.
    const auto& m = shell.place->place;
    EXPECT_TRUE(m.show_speed);
    EXPECT_TRUE(m.show_hull);
    EXPECT_TRUE(m.show_radar);
    EXPECT_FALSE(m.show_charge);
    EXPECT_FALSE(m.show_bars);
    EXPECT_FALSE(m.show_name);
    EXPECT_GE(m.radar_w, radar.w);
    EXPECT_GT(m.radar_h, 75);
    EXPECT_LT(m.hull.x + m.piece_w, m.radar_x) << "the hull at the radar's left";
    EXPECT_GT(m.speed.x, m.radar_x + m.radar_w) << "the speed at the radar's right";
    EXPECT_LT(std::abs((m.radar_x + m.radar_w / 2) - 480), 4) << "the radar in the middle";
    EXPECT_EQ(m.hull.x + m.piece_w / 2 - 480, 480 - (m.speed.x + m.piece_w / 2))
        << "the two readings either side of it alike";
    // Their pictures are of the space's size and are drawn in the game's own colours; a frame lets
    // the view show where the pilot sees out, and leaves the sight's place clear.
    for (const auto* c : {&fighter, &shell}) {
        for (const auto* picture : {&c->panel, &c->frame}) {
            EXPECT_EQ(picture->width, c->layout.space.width);
            EXPECT_EQ(picture->height, c->layout.space.height);
            const std::set<int> used(picture->pixels.begin(), picture->pixels.end());
            for (int entry = 225; entry < 240; ++entry)
                EXPECT_EQ(used.count(entry), 0u) << "animated or toolkit entry " << entry;
            for (const int entry : {234, 235, 236, 237, 238})
                EXPECT_EQ(used.count(entry), 0u) << "the sky's entry " << entry;
        }
        const int view_h = c->place->place.view_h;
        EXPECT_EQ(c->frame_at(480, (view_h + 1) / 2), 0) << "the sight's place is clear";
        int solid = 0;
        for (int y = 0; y < view_h; ++y)
            for (int x = 0; x < 960; ++x)
                solid += c->frame_at(x, y) != 0;
        // (The view is 400 rows of the 540. The canopy leaves three quarters of it, 295,389 pixels,
        // where its first painting left 234,521 of a view of 330 rows; the shell's window is tall,
        // 190,509 pixels where its first slit was 60,111, and the shell still covers the larger
        // half.)
        EXPECT_EQ(view_h, 400);
        const int seen = view_h * 960 - solid;
        if (c == &fighter) {
            EXPECT_GE(seen, view_h * 960 * 3 / 4) << "the canopy leaves most of the view";
        } else {
            EXPECT_GE(seen, 180000) << "the window is wide and tall";
            EXPECT_GT(solid, view_h * 960 / 2) << "and the shell covers the larger half";
        }
        for (int y = view_h; y < 540; ++y)
            for (int x = 0; x < 960; ++x)
                ASSERT_EQ(c->frame_at(x, y), 0) << "the frame is of the view alone";
    }
    // The canopy's struts keep close to its sides: under the bow and over the glare shield, nothing
    // of the frame is further in than a ninth of the view from either side, and nothing hangs from
    // the bow (it has no mirror).
    int across_middle = 0;
    for (int y = 50; y < 345; ++y)
        for (int x = 100; x < 860; ++x)
            across_middle += fighter.frame_at(x, y) != 0;
    EXPECT_EQ(across_middle, 0) << "no strut crosses the middle of the view";
    int under_the_bow = 0;
    for (int y = 26; y < 50; ++y)
        for (int x = 400; x < 560; ++x)
            under_the_bow += fighter.frame_at(x, y) != 0;
    EXPECT_EQ(under_the_bow, 0) << "nothing hangs from the bow";
    // The canopy's window runs from the bow to the glare shield, nearly the whole width; each
    // strut is a thick tube beside its rail, with glass between the two.
    EXPECT_EQ(fighter.frame_at(300, 30), 0);
    EXPECT_EQ(fighter.frame_at(300, 362), 0);
    EXPECT_NE(fighter.frame_at(300, 372), 0) << "the glare shield";
    for (const int x : {24, 935})
        EXPECT_EQ(fighter.frame_at(x, 200), 0) << "glass between the rail and the strut, at " << x;
    for (const int from : {0, 480}) {
        int strut = 0;
        for (int x = from + 30; x < from + 450; ++x)
            strut += fighter.frame_at(x, 200) != 0;
        EXPECT_GE(strut, 20) << "a thick strut";
        EXPECT_LE(strut, 30);
    }
    // The shell's window has eight sides: its top and bottom, its upright sides, and the four
    // corners cut off.
    for (const auto& [x, y] : {std::pair{480, 74}, {480, 318}, {92, 196}, {868, 196}, {130, 76}})
        EXPECT_EQ(shell.frame_at(x, y), 0) << "the window at " << x << ", " << y;
    for (const auto& [x, y] :
         {std::pair{480, 68}, {480, 324}, {86, 196}, {874, 196}, {100, 84}, {860, 308}})
        EXPECT_NE(shell.frame_at(x, y), 0) << "the shell at " << x << ", " << y;
    // The pieces the instruments are cut from lie where the game clears (the radar's field, the
    // room of the instruments), so that nothing of them shows.
    for (const auto* c : {&fighter, &shell}) {
        const auto& p = c->place->place;
        const std::array<const games::screens::cockpit_cut*, 3> cuts{&p.charge, &p.speed, &p.hull};
        for (const auto* cut : cuts) {
            const bool in_gauges = cut->cut_x >= p.gauges.x && cut->cut_y >= p.gauges.y &&
                                   cut->cut_x + p.piece_w <= p.gauges.x + p.gauges.w &&
                                   cut->cut_y + p.piece_h <= p.gauges.y + p.gauges.h;
            const int rw = p.radar_w > 0 ? p.radar_w : 100, rh = p.radar_h > 0 ? p.radar_h : 75;
            const bool in_radar = p.show_radar && cut->cut_x >= p.radar_x &&
                                  cut->cut_y >= p.radar_y &&
                                  cut->cut_x + p.piece_w <= p.radar_x + rw &&
                                  cut->cut_y + p.piece_h <= p.radar_y + rh;
            EXPECT_TRUE(in_gauges || in_radar) << c->place->panel;
        }
    }
}

TEST(long_ebb_cockpit, the_fighter_is_flown_from_a_canopy_with_a_big_radar_and_three_instruments) {
    SKIP_WITHOUT_LARGE_FILES();
    const places p;
    cockpit_game game("starspeed_long_ebb_craft_hornet");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(2, 1, 4);
    ASSERT_NE(screen, nullptr);
    const int hornet = kind_of("hornet");
    const craft_cockpit c(hornet);
    ASSERT_NE(c.place, nullptr);
    fly_craft(*screen, game, hornet);
    // A foe off to the side of the craft, for the radar to show.
    auto& world = cockpit_game::world_of(*screen);
    for (int i = world.count - 1; i >= 2; --i)
        if (world.bodies[static_cast<std::size_t>(i)].category == 5 &&
            world.bodies[static_cast<std::size_t>(i)].owner != 1) {
            put_body(world, i, 2200, 1800, -600);
            break;
        }
    game.walk->run_ticks(12);
    const auto picture = game.walk->picture();
    shoot(picture, "hornet_cockpit.png");
    // The canopy's frame is laid over the view: its pixels are the frame's entries.
    int checked = 0, wrong = 0;
    for (int y = 0; y < c.place->place.view_h; y += 3)
        for (int x = 0; x < 960; x += 3)
            if (const int entry = c.frame_at(x, y); entry != 0) {
                ++checked;
                wrong += !(at(picture, 2 * x, 2 * y) == p.entry(entry));
            }
    EXPECT_GT(checked, 2000);
    EXPECT_LT(wrong, checked / 50) << "the frame is over the view";
    // The panel is the craft's own: outside what the game draws in, it is the picture.
    const auto& m = c.place->place;
    int panel_wrong = 0, panel_checked = 0;
    for (int y = m.view_h + 14; y < 540; y += 3)
        for (int x = 0; x < 960; x += 3) {
            const bool in_radar = x >= m.radar_x - 1 && x < m.radar_x + m.radar_w + 1 &&
                                  y >= m.radar_y - 1 && y < m.radar_y + m.radar_h + 1;
            const bool in_gauges = x >= m.gauges.x - 1 && x < m.gauges.x + m.gauges.w + 1 &&
                                   y >= m.gauges.y - 1 && y < m.gauges.y + m.gauges.h + 1;
            const bool in_name =
                x >= m.system_name.x - 1 && x < m.system_name.x + m.system_name.w + 1 &&
                y >= m.system_name.y - 1 && y < m.system_name.y + m.system_name.h + 1;
            if (in_radar || in_gauges || in_name)
                continue;
            ++panel_checked;
            panel_wrong += !(at(picture, 2 * x, 2 * y) == p.entry(c.panel_at(x, y)));
        }
    EXPECT_GT(panel_checked, 6000);
    EXPECT_EQ(panel_wrong, 0) << "the panel is the hornet's own picture";
    // The radar is wider than the tug's and has marks all over its field: the part of it beyond
    // the radar's drawing (100 x 75) is used.
    const rgb clear = at(picture, 2 * (m.radar_x + 2), 2 * (m.radar_y + 2));
    EXPECT_GT(not_clear(picture, m.radar_x + 100, m.radar_y, m.radar_w - 100, m.radar_h, clear),
              20);
    EXPECT_GT(not_clear(picture, m.radar_x, m.radar_y + 75, m.radar_w, m.radar_h - 75, clear), 20);
    EXPECT_GT(m.radar_w, p.layout.at("radar").at("w").get<int>());
    // The sight is in the middle of the view, which is the craft's own 400 rows.
    const rgb sight = p.entry(p.layout.at("sight_colour").get<int>());
    int sight_marks = 0;
    for (int y = 2 * (m.view_h / 2 - 12); y < 2 * (m.view_h / 2 + 12); ++y)
        for (int x = 2 * (480 - 12); x < 2 * (480 + 12); ++x)
            sight_marks += at(picture, x, y) == sight;
    EXPECT_GT(sight_marks, 20) << "the sight at the middle of the view";
    // The three instruments' pieces are laid at their columns (the room round them is cleared).
    const std::array<const games::screens::cockpit_cut*, 3> cuts{&m.charge, &m.speed, &m.hull};
    for (const auto* cut : cuts)
        EXPECT_GT(not_clear(picture, cut->x, m.gauges.y, m.piece_w, m.gauges.h, clear), 400)
            << "the piece at " << cut->x;
    // The hull's piece stands as high as it is whole: the picture's own piece from its top.
    EXPECT_TRUE(at(picture, 2 * (m.hull.x + 10), 2 * (m.piece_base - m.piece_rise + 20)) ==
                p.entry(c.panel_at(m.hull.cut_x + 10, m.hull.cut_y + 20)))
        << "the hull is whole: the piece is at its full height";
}

TEST(long_ebb_cockpit,
     the_kamikaze_craft_is_flown_from_a_shell_with_a_radar_between_its_speed_and_its_integrity) {
    SKIP_WITHOUT_LARGE_FILES();
    const places p;
    cockpit_game game("starspeed_long_ebb_craft_maul");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(2, 1, 4);
    ASSERT_NE(screen, nullptr);
    const int maul = kind_of("maul");
    const craft_cockpit c(maul);
    ASSERT_NE(c.place, nullptr);
    fly_craft(*screen, game, maul);
    // A foe off to the side of the craft, for the radar to show.
    auto& world = cockpit_game::world_of(*screen);
    for (int i = world.count - 1; i >= 2; --i)
        if (world.bodies[static_cast<std::size_t>(i)].category == 5 &&
            world.bodies[static_cast<std::size_t>(i)].owner != 1) {
            put_body(world, i, 2200, 1800, -600);
            break;
        }
    game.walk->run_ticks(12);
    const auto picture = game.walk->picture();
    shoot(picture, "maul_cockpit.png");
    const auto& m = c.place->place;
    int checked = 0, wrong = 0;
    for (int y = 0; y < m.view_h; y += 3)
        for (int x = 0; x < 960; x += 3)
            if (const int entry = c.frame_at(x, y); entry != 0) {
                ++checked;
                wrong += !(at(picture, 2 * x, 2 * y) == p.entry(entry));
            }
    EXPECT_GT(checked, 10000);
    EXPECT_LT(wrong, checked / 50) << "the shell is over the view";
    // Below the view the panel is its own picture except in the radar's field, the room the game
    // clears, and the two readings' columns, where their pieces are laid over the picture's wells.
    int panel_wrong = 0, panel_checked = 0;
    const auto inside = [](int x, int y, int left, int top, int w, int h) {
        return x >= left - 1 && x < left + w + 1 && y >= top - 1 && y < top + h + 1;
    };
    for (int y = m.view_h + 14; y < 540; y += 2)
        for (int x = 0; x < 960; x += 2) {
            const int rise_top = m.piece_base - m.piece_rise;
            const int rise_h = m.gauges_max_y + 1 - rise_top;
            if (inside(x, y, m.gauges.x, m.gauges.y, m.gauges.w, m.gauges.h) ||
                inside(x, y, m.radar_x, m.radar_y, m.radar_w, m.radar_h) ||
                inside(x, y, m.hull.x, rise_top, m.piece_w, rise_h) ||
                inside(x, y, m.speed.x, rise_top, m.piece_w, rise_h))
                continue;
            ++panel_checked;
            panel_wrong += !(at(picture, 2 * x, 2 * y) == p.entry(c.panel_at(x, y)));
        }
    EXPECT_GT(panel_checked, 15000);
    EXPECT_EQ(panel_wrong, 0) << "no lights, no charge, no name: the rest is the panel's picture";
    // The radar is drawn larger than its drawing (100 x 75), and the foe is among its marks.
    const rgb clear = at(picture, 2 * (m.radar_x + 2), 2 * (m.radar_y + 2));
    EXPECT_GT(not_clear(picture, m.radar_x, m.radar_y, m.radar_w, m.radar_h, clear), 200)
        << "the radar's rings and marks";
    EXPECT_GT(not_clear(picture, m.radar_x + 110, m.radar_y, m.radar_w - 110, m.radar_h, clear),
              20);
    // The speed's piece is at the rest of a craft that goes nowhere: its top rows at the base; the
    // hull's is whole, at its full height. (The wells under them are the picture's black.)
    const rgb well = at(picture, 2 * (m.hull.x - 3), 2 * (m.piece_base - m.piece_rise + 4));
    EXPECT_GT(
        not_clear(picture, m.speed.x, m.gauges.y, m.piece_w, m.gauges_max_y - m.gauges.y, well),
        100);
    EXPECT_GT(
        not_clear(picture, m.hull.x, m.gauges.y, m.piece_w, m.gauges_max_y - m.gauges.y, well),
        4000);
    EXPECT_TRUE(at(picture, 2 * (m.hull.x + 10), 2 * (m.piece_base - m.piece_rise + 20)) ==
                p.entry(c.panel_at(m.hull.cut_x + 10, m.hull.cut_y + 20)));
}

TEST(long_ebb_cockpit, a_ship_dead_ahead_of_a_craft_is_drawn_at_the_sight_in_its_own_view) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const char* item : {"hornet", "maul"}) {
        const int kind = kind_of(item);
        const craft_cockpit c(kind);
        ASSERT_NE(c.place, nullptr);
        const int view_h = c.place->place.view_h;
        const std::string saves = std::string("starspeed_long_ebb_craft_ahead_") + item;
        cockpit_game game(saves.c_str());
        ASSERT_TRUE(game.begin());
        auto* const screen = game.fight(2, 1, 4);
        ASSERT_NE(screen, nullptr);
        fly_craft(*screen, game, kind);
        auto& world = cockpit_game::world_of(*screen);
        int foe = -1;
        for (int i = world.count - 1; i >= 2; --i)
            if (world.bodies[static_cast<std::size_t>(i)].category == 5 &&
                world.bodies[static_cast<std::size_t>(i)].owner != 1) {
                foe = i;
                break;
            }
        ASSERT_GE(foe, 2);
        game.walk->run_ticks(1);
        const auto without = game.walk->picture();
        // The foe straight along the craft's nose (+y), still. (A ship put somewhere is drawn
        // there a few ticks later.)
        put_body(world, foe, 0, 2800, 0);
        world.bodies[static_cast<std::size_t>(foe)].speed = 0;
        world.bodies[static_cast<std::size_t>(foe)].drift = {};
        game.walk->run_ticks(12);
        const auto with = game.walk->picture();
        shoot(with, std::string(item) + "_ship_ahead.png");
        // What the foe changed in the view: its middle is the sight's place, the middle of the
        // craft's own view (not of the plain panel's shorter one).
        int left = 1920, right = -1, top = 1080, bottom = -1;
        for (int y = 0; y < 2 * view_h; ++y)
            for (int x = 2 * 280; x < 2 * 680; ++x)
                if (!(at(with, x, y) == at(without, x, y))) {
                    left = std::min(left, x), right = std::max(right, x);
                    top = std::min(top, y), bottom = std::max(bottom, y);
                }
        ASSERT_GE(right, left) << item << ": the foe is seen";
        EXPECT_GT(right - left, 80) << item << ": the ship itself, not the sight alone";
        EXPECT_NEAR((left + right) / 2, 960, 40) << item;
        EXPECT_NEAR((top + bottom) / 2, view_h, 40) << item << ": at the middle of the view's rows";
    }
}

TEST(long_ebb_cockpit, a_crafts_pieces_stand_on_the_floor_of_their_wells_and_reach_the_top) {
    SKIP_WITHOUT_LARGE_FILES();
    const places p;
    for (const char* item : {"hornet", "maul"}) {
        const int kind = kind_of(item);
        const craft_cockpit c(kind);
        ASSERT_NE(c.place, nullptr);
        const auto& m = c.place->place;
        // The places: a piece is as high as the rows from the top it reaches to the floor, which
        // is the last row the game lays it on, and a few of its rows show at no reading.
        const int well_top = m.piece_base - m.piece_rise, floor = m.gauges_max_y;
        EXPECT_EQ(m.piece_h, floor + 1 - well_top) << item;
        EXPECT_GT(floor + 1 - m.piece_base, 0) << item;
        EXPECT_LE(floor + 1 - m.piece_base, 6) << item;
        const int best = json_of("rules/fight_shape.json")
                             .at("launch_types")
                             .at(static_cast<std::size_t>(kind))
                             .at("speed")
                             .get<int>();
        EXPECT_EQ(m.speed_full, best) << item << ": the speed's piece is whole at its best speed";
        // (A craft flies at the ships' percent, and its speed gauge reads at the same percent: the
        // speeds set below are the file's, taken by it.)
        const int flown_best = at_the_ships_speed(best);
        // The panel's picture: the well is black from the top a piece reaches to the floor, and
        // the rows over and under it are its ring.
        const std::string saves = std::string("starspeed_long_ebb_craft_bars_") + item;
        cockpit_game game(saves.c_str());
        at_a_pace_of_100(game.run);
        ASSERT_TRUE(game.begin());
        auto* const screen = game.fight(2, 1, 4);
        ASSERT_NE(screen, nullptr);
        const int n = fly_craft(*screen, game, kind);
        auto& world = cockpit_game::world_of(*screen);
        auto& b = world.bodies[static_cast<std::size_t>(n)];
        const int whole = b.hull;
        ASSERT_GT(whole, 0);
        struct reading {
            const char* name;
            int speed, damage;
        };
        // (The hull's piece shows the hull less half the damage taken; the kamikaze craft's hull
        // is one point, whole or gone.)
        for (const reading& r :
             {reading{"empty", 0, 2 * whole}, reading{"half", flown_best / 2, whole},
              reading{"full", flown_best, 0}, reading{"over", flown_best + flown_best / 2, 0}}) {
            b.speed = b.want_speed = r.speed;
            b.damage_taken = r.damage;
            game.walk->run_ticks(1);
            const auto now = screen->sim().at(n);
            const auto picture = game.walk->picture();
            shoot(picture, std::string(item) + "_bars_" + r.name + ".png");
            const int hull_rise = std::clamp((now.hull - (now.damage_taken >> 1)) * m.piece_rise /
                                                 std::max(1, now.hull),
                                             0, m.piece_rise);
            const int speed_rise = std::clamp(now.speed, 0, flown_best) * m.piece_rise / flown_best;
            if (std::string_view(r.name) == "empty") {
                EXPECT_EQ(hull_rise, 0) << item;
                EXPECT_EQ(speed_rise, 0) << item;
            } else if (std::string_view(r.name) == "half") {
                if (whole > 1)
                    EXPECT_NEAR(hull_rise, m.piece_rise / 2, 2) << item;
                EXPECT_NEAR(speed_rise, m.piece_rise / 2, m.piece_rise / 8) << item;
            } else {
                EXPECT_EQ(hull_rise, m.piece_rise) << item;
                EXPECT_GE(speed_rise, m.piece_rise * 7 / 8) << item << " " << r.name;
            }
            const std::array<std::pair<const games::screens::cockpit_cut*, int>, 2> pieces{
                {{&m.hull, hull_rise}, {&m.speed, speed_rise}}};
            for (const auto& [cut, rise] : pieces) {
                const int top = m.piece_base - rise;
                const rgb empty = at(picture, 2 * (cut->x - 3), 2 * (well_top + 2));
                int wrong = 0, above = 0;
                for (int i = 0; i < m.piece_w; ++i) {
                    // From its top down to the floor the column is the piece, row for row.
                    for (int y = top; y <= floor; ++y)
                        wrong += !(at(picture, 2 * (cut->x + i), 2 * y) ==
                                   p.entry(c.panel_at(cut->cut_x + i, cut->cut_y + y - top)));
                    // Over it the well is empty, up to the well's top.
                    for (int y = well_top; y < top; ++y)
                        above += !(at(picture, 2 * (cut->x + i), 2 * y) == empty);
                    // The row under the floor and the row over the well's top are the panel's own
                    // (the ring round the well), whatever the reading.
                    for (const int y : {floor + 1, well_top - 1})
                        wrong += !(at(picture, 2 * (cut->x + i), 2 * y) ==
                                   p.entry(c.panel_at(cut->x + i, y)));
                }
                EXPECT_EQ(wrong, 0) << item << " " << r.name << ": the piece stands on the floor";
                EXPECT_EQ(above, 0) << item << " " << r.name << ": nothing over the piece";
                // The floor is the well's last row: the row under it is the ring, not the well.
                EXPECT_NE(c.panel_at(cut->x + m.piece_w / 2, floor + 1),
                          c.panel_at(cut->x - 3, well_top + 2))
                    << item;
                EXPECT_NE(c.panel_at(cut->x + m.piece_w / 2, well_top - 1),
                          c.panel_at(cut->x - 3, well_top + 2))
                    << item;
            }
        }
        // Each piece is in the middle of its well, or the pieces are evenly across the one well.
        if (m.show_charge) {
            const int gap = m.speed.x - m.charge.x - m.piece_w;
            EXPECT_EQ(m.hull.x - m.speed.x - m.piece_w, gap) << item;
            EXPECT_EQ(m.charge.x - m.gauges.x, m.gauges.x + m.gauges.w - m.hull.x - m.piece_w)
                << item << ": the three columns evenly across the well";
        }
    }
}

namespace {

/// How a craft flown from rest moves when `keys` are held for `ticks`: where it ends (whole units
/// from where it began, along the world's axes), its spin about its nose, the dial's reading at the
/// end of the hold and the fight's hash.
struct thrust_run {
    int dx = 0, dy = 0, dz = 0, spin = 0, dial = 0, roll = 0;
    std::uint64_t hash = 0;
};

thrust_run thrust_craft_with(const std::string& saves, int kind,
                             const std::vector<const char*>& keys, int ticks) {
    thrust_run out;
    cockpit_game game(saves.c_str());
    EXPECT_TRUE(game.begin());
    auto* const screen = game.fight(2, 1, 4);
    EXPECT_NE(screen, nullptr);
    if (!screen)
        return out;
    const int n = fly_craft(*screen, game, kind);
    auto& world = cockpit_game::world_of(*screen);
    const auto before = screen->sim().at(n);
    for (const char* k : keys)
        game.walk->feed(key(k, true));
    for (int f = 0; f < ticks / 2; ++f)
        game.walk->run_ticks(2);
    out.dial = screen->instruments().thrust_use;
    for (const char* k : keys)
        game.walk->feed(key(k, false));
    game.walk->run_ticks(2);
    const auto after = screen->sim().at(n);
    out.dx = after.x - before.x, out.dy = after.y - before.y, out.dz = after.z - before.z;
    out.spin = world.bodies[static_cast<std::size_t>(n)].spin.y;
    out.roll = world.bodies[static_cast<std::size_t>(n)].roll16();
    out.hash = world.hash();
    return out;
}

} // namespace

TEST(long_ebb_cockpit,
     the_thruster_keys_move_the_fighter_along_its_own_axes_and_the_dial_reads_them) {
    SKIP_WITHOUT_LARGE_FILES();
    const int hornet = kind_of("hornet");
    const auto rest = thrust_craft_with("starspeed_long_ebb_thr_rest", hornet, {}, 160);
    EXPECT_EQ(rest.dx, 0);
    EXPECT_EQ(rest.dy, 0);
    EXPECT_EQ(rest.dz, 0);
    EXPECT_EQ(rest.dial, 0);
    const auto right = thrust_craft_with("starspeed_long_ebb_thr_right", hornet, {"key:d"}, 160);
    EXPECT_GT(right.dx, 30) << "D sways the fighter to its right";
    EXPECT_LT(std::abs(right.dy), right.dx / 4);
    EXPECT_LT(std::abs(right.dz), right.dx / 4);
    EXPECT_GT(right.dial, 100) << "the dial reads the fighter's thrusters while it is flown";
    const auto left = thrust_craft_with("starspeed_long_ebb_thr_left", hornet, {"key:a"}, 160);
    EXPECT_LT(left.dx, -30);
    const auto up = thrust_craft_with("starspeed_long_ebb_thr_up", hornet, {"key:w"}, 160);
    EXPECT_GT(up.dz, 30) << "W heaves it up";
    const auto ahead = thrust_craft_with("starspeed_long_ebb_thr_ahead", hornet, {"key:r"}, 160);
    EXPECT_GT(ahead.dy, 30) << "R is a burst along the nose";
    const auto roll = thrust_craft_with("starspeed_long_ebb_thr_roll", hornet, {"key:e"}, 160);
    EXPECT_NE(roll.spin, 0) << "E spins it about its nose";
    EXPECT_NE(roll.roll, 0);
    // The same hold twice is the same fight.
    const auto again =
        thrust_craft_with("starspeed_long_ebb_thr_right_again", hornet, {"key:d"}, 160);
    EXPECT_EQ(again.hash, right.hash);
    EXPECT_EQ(again.dx, right.dx);
    // Momentum: let go, the fighter keeps drifting for a while and comes to rest.
    cockpit_game game("starspeed_long_ebb_thr_coast");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(2, 1, 4);
    ASSERT_NE(screen, nullptr);
    const int n = fly_craft(*screen, game, hornet);
    game.walk->feed(key("key:d", true));
    game.walk->run_ticks(90);
    game.walk->feed(key("key:d", false));
    game.walk->run_ticks(2);
    const int x0 = screen->sim().at(n).x;
    game.walk->run_ticks(20);
    const int x1 = screen->sim().at(n).x;
    EXPECT_GT(x1, x0 + 2) << "it keeps its momentum when the key is let go";
    game.walk->run_ticks(400);
    const int x2 = screen->sim().at(n).x;
    game.walk->run_ticks(40);
    EXPECT_EQ(screen->sim().at(n).x, x2) << "and comes to rest";
    EXPECT_EQ(screen->instruments().thrust_use, 0);
}

TEST(long_ebb_cockpit, the_kamikaze_craft_has_no_thrusters_and_the_tug_keeps_its_own) {
    SKIP_WITHOUT_LARGE_FILES();
    const int maul = kind_of("maul");
    for (const char* key_name : {"key:d", "key:w", "key:r", "key:e"}) {
        const auto held = thrust_craft_with(std::string("starspeed_long_ebb_thr_maul_") + key_name,
                                            maul, {key_name}, 160);
        EXPECT_EQ(held.dx, 0) << key_name;
        EXPECT_EQ(held.dz, 0) << key_name;
        EXPECT_EQ(held.dial, 0) << key_name;
        EXPECT_EQ(held.spin, 0) << key_name;
    }
    // The tug's thrusters still push the tug, with no craft out.
    cockpit_game game("starspeed_long_ebb_thr_tug");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(2, 1, 4);
    ASSERT_NE(screen, nullptr);
    const int before = screen->sim().at(0).x;
    game.walk->feed(key("key:d", true));
    game.walk->run_ticks(40);
    game.walk->feed(key("key:d", false));
    EXPECT_NE(screen->sim().at(0).x, before);
    EXPECT_GT(screen->instruments().thrust_use, 0);
}

TEST(long_ebb_cockpit, the_fighter_thrusters_are_the_packs_own_numbers_and_quicker_than_the_tugs) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto n = json_of("rules/fight_world.json");
    for (const char* k : {"craft_thruster_sway", "craft_thruster_heave", "craft_thruster_surge",
                          "craft_thruster_roll", "craft_thruster_top"})
        EXPECT_GT(n.value(k, 0), 0) << k;
    // The tug's push is a force over its mass in fine units a frame; the fighter's own number is
    // the push.
    EXPECT_GT(n.at("craft_thruster_sway").get<int>(),
              n.at("thruster_sway").get<int>() / n.at("player_mass").get<int>())
        << "smaller and quicker";
    EXPECT_GT(n.at("craft_thruster_roll").get<int>(), n.at("thruster_roll").get<int>());
    EXPECT_GT(n.at("craft_thruster_top").get<int>(), n.at("thruster_top").get<int>());
}

TEST(long_ebb_cockpit, the_lance_and_a_launched_craft_are_drawn_over_the_view_at_harbour) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto window = cockpit_window();
    for (const char* const where : {"Harbour", "Margin"}) {
        for (const char* const how : {"fire", "key:m", "key:h"}) {
            cockpit_game game("starspeed_long_ebb_lance_and_craft_drawn", bodies::live);
            ASSERT_TRUE(game.begin());
            entt::entity system = entt::null;
            for (const auto entity : game.run.game->world().view<games::star_system_info>())
                if (game.run.game->world().get<games::star_system_info>(entity).name == where)
                    system = entity;
            ASSERT_TRUE(system != entt::null) << where;
            auto screen = game.run.game->make_cockpit(system);
            auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
            ASSERT_NE(cockpit, nullptr) << where;
            cockpit->come_out_of_drive();
            game.run.session->screens().push(std::move(screen));
            game.walk->run_ticks(500);
            const auto before = game.walk->picture();
            if (std::string(how) == "fire") {
                game.walk->feed(key("key:return", true));
                game.walk->run_ticks(6);
                game.walk->feed(key("key:return", false));
            } else {
                ASSERT_TRUE(press(*game.walk, how)) << where;
                game.walk->run_ticks(6);
                EXPECT_GE(cockpit->sim().viewpoint(), 2) << where << " " << how;
            }
            EXPECT_GT(differing_pixels(before, game.walk->picture(), window), 200)
                << where << " " << how << ": drawn over the view";
        }
    }
}

TEST(long_ebb_cockpit, the_fighter_launches_at_every_system_in_the_cockpit_and_in_a_fight) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const char* const where : {"Harbour", "Margin", "Anvil"}) {
        for (const bool in_a_fight : {false, true}) {
            cockpit_game game("starspeed_long_ebb_launch_everywhere", bodies::live);
            ASSERT_TRUE(game.begin());
            entt::entity system = entt::null;
            for (const auto entity : game.run.game->world().view<games::star_system_info>())
                if (game.run.game->world().get<games::star_system_info>(entity).name == where)
                    system = entity;
            ASSERT_TRUE(system != entt::null) << where;
            auto screen = in_a_fight ? game.run.game->make_combat(3, 1, false, system)
                                     : game.run.game->make_cockpit(system);
            auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
            ASSERT_NE(cockpit, nullptr) << where;
            cockpit->come_out_of_drive();
            game.run.session->screens().push(std::move(screen));
            game.walk->run_ticks(600);
            const auto hornet = static_cast<std::size_t>(game.item("hornet"));
            ASSERT_EQ(cockpit_game::tug(*cockpit).declared()->spares[hornet], 1)
                << where << ": one hornet aboard";
            ASSERT_TRUE(press(*game.walk, "key:h")) << where;
            game.walk->run_ticks(8);
            EXPECT_GE(cockpit->sim().viewpoint(), 2)
                << where << (in_a_fight ? " in a fight" : " in the cockpit")
                << ": the hornet is flown";
            EXPECT_EQ(cockpit_game::tug(*cockpit).declared()->spares[hornet], 0) << where;
        }
    }
}

// ---- the mark on the chosen target ------------------------------------------------------------

namespace {

/// A fight whose first ships are stood at places from the tug, in units to its right, ahead and up.
struct marked_fight {
    explicit marked_fight(const char* saves) : game(saves, bodies::live) {}

    ::testing::AssertionResult begin(const std::vector<std::array<int, 3>>& places) {
        if (auto ok = game.begin(); !ok)
            return ok;
        screen = game.fight(2, 3, 120);
        if (!screen)
            return ::testing::AssertionFailure() << "no fight";
        auto& world = wide_world_of(*screen);
        for (int i = 2; i < world.count && ships.size() < places.size(); ++i) {
            const auto& o = world.bodies[static_cast<std::size_t>(i)];
            if (o.state() != 0 && o.owner == 2 && o.category >= 3 && o.category <= 6)
                ships.push_back(i);
        }
        if (ships.size() != places.size())
            return ::testing::AssertionFailure() << "the fleet has " << ships.size() << " ships";
        stand(places);
        return ::testing::AssertionSuccess();
    }

    /// Puts the ships at their places and stills them and the tug; every other ship of the fleet
    /// goes far behind.
    void stand(const std::vector<std::array<int, 3>>& places) {
        auto& world = wide_world_of(*screen);
        auto& tug = world.bodies[0];
        tug.speed = tug.want_speed = 0;
        tug.drift = {};
        tug.spin = {};
        const auto put = [&](int index, const std::array<int, 3>& at) {
            auto& o = world.bodies[static_cast<std::size_t>(index)];
            const auto d = games::combat::wide::rotate(
                tug.facing,
                {std::int64_t{at[0]} * 256, std::int64_t{at[1]} * 256, std::int64_t{at[2]} * 256});
            o.at = {static_cast<std::int32_t>(tug.at.x + d.x),
                    static_cast<std::int32_t>(tug.at.y + d.y),
                    static_cast<std::int32_t>(tug.at.z + d.z)};
            o.previous = o.at;
            o.speed = o.want_speed = 0;
            o.drift = {};
            o.spin = {};
        };
        int behind = 0;
        for (int i = 2; i < world.count; ++i) {
            const auto& o = world.bodies[static_cast<std::size_t>(i)];
            if (o.state() == 0 || o.owner != 2 || o.category < 3 || o.category > 6)
                continue;
            if (std::find(ships.begin(), ships.end(), i) == ships.end())
                put(i, {0, -400000 - 20000 * ++behind, 0});
        }
        for (std::size_t k = 0; k < ships.size() && k < places.size(); ++k)
            put(ships[k], places[k]);
    }

    /// Presses the target key until the target is `index`.
    bool choose(int index) {
        for (int i = 0; i < 40 && screen->target() != index; ++i) {
            if (!press(*game.walk, "key:t"))
                return false;
            game.walk->run_ticks(4);
        }
        return screen->target() == index;
    }

    /// The picture, once the sight's box (which blinks) is lit if `with_box`.
    content::image shot(bool with_box = false) {
        const places at_;
        content::image picture;
        for (int i = 0; i < 60; ++i) {
            game.walk->run_ticks(2);
            picture = game.walk->picture();
            // (The box's top left corner, two pixels to a unit.)
            if (!with_box ||
                at(picture, 2 * (middle_x + 1 - 11), 2 * (middle_y + 1 - 11)) == at_.entry(224))
                break;
        }
        return picture;
    }

    /// The cockpit window of the layout and its middle.
    static constexpr int left = 64, top = 12, width = 832, height = 330;
    static constexpr int middle_x = left + (width - 1) / 2, middle_y = top + (height - 1) / 2;

    /// The mark's red pixels in the view: how many, and their middle in units.
    static std::array<int, 3> red(const content::image& picture) {
        const places at_;
        const rgb colour = at_.entry(221);
        long count = 0, sx = 0, sy = 0;
        for (int y = 2 * top; y < 2 * (top + height); ++y)
            for (int x = 2 * left; x < 2 * (left + width); ++x)
                if (at(picture, x, y) == colour)
                    ++count, sx += x, sy += y;
        if (count == 0)
            return {0, 0, 0};
        return {static_cast<int>(count), static_cast<int>(sx / count / 2),
                static_cast<int>(sy / count / 2)};
    }

    /// Where the view has the ship `index`, in units, from the same sums the mark uses.
    std::array<int, 2> seen(int index) const {
        const auto& fight = *screen->sim().wide();
        const auto d = fight.view_from_eye(0, index);
        const auto v = games::flight::camera_vector(fight.view_projection(0), d[0], d[1], d[2]);
        const int focal = screen->view_focal();
        return {static_cast<int>(middle_x + v.right * focal / (2 * v.ahead)),
                static_cast<int>(middle_y - v.up * focal / (2 * v.ahead))};
    }

    cockpit_game game;
    games::screens::combat_screen* screen = nullptr;
    std::vector<int> ships;
};

} // namespace

TEST(long_ebb_cockpit, the_chosen_target_has_red_corners_at_any_range_and_the_box_stays_its_own) {
    SKIP_WITHOUT_LARGE_FILES();
    marked_fight f("starspeed_long_ebb_cockpit_mark");
    // Two ships: one far off to the right, one near, dead ahead of the eye.
    const std::vector<std::array<int, 3>> split{{14000, 26000, 3000}, {0, 2700, 152}};
    ASSERT_TRUE(f.begin(split));
    const places at_;
    ASSERT_TRUE(f.choose(f.ships[0]));
    f.stand(split);
    auto picture = f.shot(true);
    shoot_full(picture, "target_and_range_apart.png");
    auto red = marked_fight::red(picture);
    ASSERT_GT(red[0], 0);
    EXPECT_NEAR(red[1], f.seen(f.ships[0])[0], 3);
    EXPECT_NEAR(red[2], f.seen(f.ships[0])[1], 3);
    // The sight's box, in its own yellow, is at the middle where the near ship is.
    EXPECT_GT(count_of(picture, marked_fight::middle_x - 12, marked_fight::middle_y - 12, 24, 24,
                       at_.entry(224)),
              100);
    // The next target is the near ship: both on it.
    ASSERT_TRUE(f.choose(f.ships[1]));
    f.stand(split);
    picture = f.shot(true);
    shoot_full(picture, "target_and_range_on_one.png");
    red = marked_fight::red(picture);
    EXPECT_NEAR(red[1], f.seen(f.ships[1])[0], 3);
    EXPECT_NEAR(red[2], f.seen(f.ships[1])[1], 3);
    EXPECT_GT(count_of(picture, marked_fight::middle_x - 12, marked_fight::middle_y - 12, 24, 24,
                       at_.entry(224)),
              100);
}

TEST(long_ebb_cockpit, a_far_target_is_marked_and_one_out_of_the_view_has_an_arrow_toward_it) {
    SKIP_WITHOUT_LARGE_FILES();
    marked_fight f("starspeed_long_ebb_cockpit_arrow");
    ASSERT_TRUE(f.begin({{-9000, 60000, -4000}}));
    ASSERT_TRUE(f.choose(f.ships[0]));
    f.stand({{-9000, 60000, -4000}});
    auto picture = f.shot();
    shoot_full(picture, "target_far.png");
    auto red = marked_fight::red(picture);
    ASSERT_GT(red[0], 0);
    EXPECT_NEAR(red[1], f.seen(f.ships[0])[0], 3);
    EXPECT_NEAR(red[2], f.seen(f.ships[0])[1], 3);
    // Off to the right and behind: the arrow at the right edge.
    f.stand({{20000, -6000, 0}});
    picture = f.shot();
    shoot_full(picture, "target_off_screen.png");
    red = marked_fight::red(picture);
    ASSERT_GT(red[0], 100);
    EXPECT_GT(red[1], marked_fight::left + marked_fight::width - 24);
    // And to the left.
    f.stand({{-20000, 3000, 0}});
    red = marked_fight::red(f.shot());
    ASSERT_GT(red[0], 100);
    EXPECT_LT(red[1], marked_fight::left + 24);
    // The window astern has a ship behind in its middle.
    f.stand({{0, -9000, 150}});
    for (int i = 0; i < 3; ++i) { // (V: ahead, right, astern)
        ASSERT_TRUE(press(*f.game.walk, "key:v"));
        f.game.walk->run_ticks(4);
    }
    f.stand({{0, -9000, 150}});
    picture = f.shot();
    shoot_full(picture, "target_in_the_aft_window.png");
    red = marked_fight::red(picture);
    ASSERT_GT(red[0], 0);
    EXPECT_NEAR(red[1], f.seen(f.ships[0])[0], 3);
    EXPECT_NEAR(red[2], f.seen(f.ships[0])[1], 3);
}

namespace {

/// The box round the pixels of the view that are `colour`, and how many there are: left, top,
/// right and bottom in pixels of the picture.
std::array<int, 5> box_of(const content::image& picture, const rgb& colour) {
    using f = marked_fight;
    std::array<int, 5> box{1 << 20, 1 << 20, -1, -1, 0};
    for (int y = 2 * f::top; y < 2 * (f::top + f::height); ++y)
        for (int x = 2 * f::left; x < 2 * (f::left + f::width); ++x)
            if (at(picture, x, y) == colour) {
                box[0] = std::min(box[0], x), box[1] = std::min(box[1], y);
                box[2] = std::max(box[2], x), box[3] = std::max(box[3], y), ++box[4];
            }
    return box;
}

} // namespace

TEST(long_ebb_cockpit, a_near_targets_mark_is_small_and_on_the_middle_of_what_is_seen_of_it) {
    SKIP_WITHOUT_LARGE_FILES();
    // A kite side on, whose hull reaches further aft of its own middle than fore of it.
    marked_fight f("starspeed_long_ebb_cockpit_mark_near");
    ASSERT_TRUE(f.begin({{300, 2500, 0}}));
    ASSERT_TRUE(f.choose(f.ships[0]));
    const places at_;
    const int most = at_.layout.at("target_mark").value("most", 26);
    const rgb red = at_.entry(221);
    const auto stood = [&](int ahead) {
        f.stand({{300, ahead, 0}});
        turn_body(wide_world_of(*f.screen), f.ships[0], 0x4000, 0, 0);
        f.game.walk->run_ticks(12);
        return f.shot();
    };
    const auto with = stood(2500);
    shoot_full(with, "target_near_side_on.png");
    const auto mark = box_of(with, red);
    ASSERT_GT(mark[4], 0);
    // (Two pixels to a unit; the corners are two units thick.)
    EXPECT_LE(mark[2] - mark[0] + 1, 2 * (2 * most + 3));
    EXPECT_LE(mark[3] - mark[1] + 1, 2 * (2 * most + 3));
    // What is drawn of the ship: where the view differs from the same with the ship behind.
    const auto without = stood(-2500);
    int x0 = 1 << 20, y0 = 1 << 20, x1 = -1, y1 = -1;
    for (int y = 2 * marked_fight::top; y < 2 * (marked_fight::top + marked_fight::height); ++y)
        for (int x = 2 * marked_fight::left; x < 2 * (marked_fight::left + marked_fight::width);
             ++x) {
            const rgb a = at(with, x, y), b = at(without, x, y);
            if (a == b || a == red || b == red || a == at_.entry(224) || b == at_.entry(224))
                continue;
            x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
        }
    ASSERT_GT(x1 - x0, 200) << "the ship is large in the view";
    EXPECT_NEAR(mark[0] + mark[2], x0 + x1, 2 * 2 * 3);
    EXPECT_NEAR(mark[1] + mark[3], y0 + y1, 2 * 2 * 3);
}

TEST(long_ebb_cockpit, a_gnat_flies_to_the_marked_ship_and_not_to_a_nearer_one) {
    SKIP_WITHOUT_LARGE_FILES();
    marked_fight f("starspeed_long_ebb_cockpit_gnat");
    const std::vector<std::array<int, 3>> two{{2500, 9000, 400}, {-700, 3000, 0}};
    ASSERT_TRUE(f.begin(two));
    ASSERT_TRUE(f.choose(f.ships[0]));
    f.stand(two);
    auto& world = wide_world_of(*f.screen);
    ASSERT_TRUE(press(*f.game.walk, "key:g"));
    f.game.walk->run_ticks(4);
    int gnat = -1;
    for (int i = 2; i < world.count; ++i) {
        const auto& o = world.bodies[static_cast<std::size_t>(i)];
        if (o.state() != 0 && o.owner == 1 && o.launch_type == 1)
            gnat = i;
    }
    ASSERT_GE(gnat, 0) << "no gnat was launched";
    EXPECT_EQ(world.bodies[static_cast<std::size_t>(gnat)].target, f.ships[0]);
    EXPECT_EQ(f.screen->target(), f.ships[0]);
    // It closes on that ship to within a hit of it.
    std::int32_t nearest = world.distance(gnat, f.ships[0]);
    const std::int32_t first = nearest;
    for (int i = 0; i < 1200; ++i) {
        f.game.walk->run_ticks(2);
        const auto& o = world.bodies[static_cast<std::size_t>(gnat)];
        if (o.state() == 0 || o.launch_type != 1 || o.target != f.ships[0])
            break;
        nearest = std::min(nearest, world.distance(gnat, f.ships[0]));
    }
    EXPECT_GT(first, 5000);
    EXPECT_LT(nearest, 1500);
}

namespace {

/// Where two pictures differ: how many pixels, the box they are in, and the brightest of them in
/// `shown` (the sum of its red, green and blue).
struct changed {
    int count = 0, x = 1 << 20, y = 1 << 20, right = -1, bottom = -1, brightest = 0;
};
changed difference_of(const content::image& was, const content::image& shown) {
    changed out;
    for (int y = 0; y < shown.height; ++y)
        for (int x = 0; x < shown.width; ++x) {
            const auto a = at(was, x, y), b = at(shown, x, y);
            if (a == b)
                continue;
            ++out.count;
            out.x = std::min(out.x, x), out.y = std::min(out.y, y);
            out.right = std::max(out.right, x), out.bottom = std::max(out.bottom, y);
            out.brightest = std::max(out.brightest, b.r + b.g + b.b);
        }
    return out;
}

/// The picture as it is with the view label switched `on` or off (the fight does not move: the
/// picture is only drawn again).
content::image drawn_with_label(cockpit_game& game, bool on) {
    game.run.preferences->change([=](settings::settings& s) { s.video.view_label = on; });
    return game.walk->picture();
}

} // namespace

TEST(long_ebb_cockpit, the_view_is_named_at_the_windows_top_left_in_each_window_and_the_turret) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_view_label");
    ASSERT_TRUE(game.begin());
    auto* const fight = game.fight(2, 0, 4);
    ASSERT_NE(fight, nullptr);
    EXPECT_TRUE(game.run.preferences->values().video.view_label) << "it is on unless turned off";
    const places p;
    const auto& window = p.layout.at("window");
    const int left = 2 * window.at("x").get<int>(), top = 2 * window.at("y").get<int>();
    const int right = 2 * (window.at("x").get<int>() + window.at("w").get<int>());
    const int bottom = 2 * (window.at("y").get<int>() + window.at("h").get<int>());
    const char* const names[] = {"fore", "starboard", "aft", "port"};
    std::array<changed, 4> label{};
    for (int press_number = 0; press_number < 5; ++press_number) {
        const int w = press_number % 4;
        SCOPED_TRACE(names[w]);
        ASSERT_TRUE(press(*game.walk, "key:v"));
        game.walk->run_ticks(4);
        const auto with = drawn_with_label(game, true);
        const auto without = drawn_with_label(game, false);
        shoot_full(with, std::string("view_label_") + names[w] + ".png");
        const auto shown = difference_of(without, with);
        EXPECT_GT(shown.count, 40) << "a word is drawn";
        // It is in the window's top left corner, a little inside it, and no wider than a word.
        EXPECT_GE(shown.x, left + 2 * 2);
        EXPECT_LE(shown.x, left + 2 * 8);
        EXPECT_GE(shown.y, top + 2);
        EXPECT_LE(shown.y, top + 2 * 8);
        EXPECT_LT(shown.right, left + 2 * 200);
        EXPECT_LT(shown.bottom, top + 2 * 30);
        EXPECT_LT(shown.right, right);
        EXPECT_LT(shown.bottom, bottom);
        label[static_cast<std::size_t>(w)] = shown;
        drawn_with_label(game, true);
    }
    // The words are four: STARBOARD is the longest and AFT the shortest, and the forward one is
    // the dimmer.
    EXPECT_GT(label[1].right - label[1].x, label[3].right - label[3].x);
    EXPECT_GT(label[3].right - label[3].x, label[2].right - label[2].x);
    for (int w = 1; w < 4; ++w)
        EXPECT_LT(label[0].brightest, label[static_cast<std::size_t>(w)].brightest) << names[w];
    // The turret is named in its own view, as far from its corner as the window's is from its own.
    ASSERT_TRUE(press(*game.walk, "key:space"));
    game.walk->run_ticks(4);
    ASSERT_EQ(fight->sim().viewpoint(), 1);
    const auto turret_with = drawn_with_label(game, true);
    const auto turret_without = drawn_with_label(game, false);
    shoot_full(turret_with, "view_label_turret.png");
    const auto turret = difference_of(turret_without, turret_with);
    EXPECT_GT(turret.count, 40);
    EXPECT_GE(turret.x, 2 * 2);
    EXPECT_LE(turret.x, 2 * 8);
    EXPECT_GE(turret.y, 2);
    EXPECT_LE(turret.y, 2 * 8);
    EXPECT_EQ(turret.brightest, label[1].brightest) << "bright, like the side windows' words";
    drawn_with_label(game, true);
}

TEST(long_ebb_cockpit, the_forward_word_fades_after_ten_seconds_and_comes_back_with_the_view_the_others_stay) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_view_label_fade");
    ASSERT_TRUE(game.begin());
    auto* const fight = game.fight(2, 0, 4);
    ASSERT_NE(fight, nullptr);
    const places p;
    EXPECT_FALSE(p.layout.contains("view_label") && p.layout.at("view_label").contains("fore_fade_seconds"))
        << "the layout leaves the ten seconds as they are";
    const auto word = [&] {
        return difference_of(drawn_with_label(game, false), drawn_with_label(game, true)).count;
    };
    // The window ahead, first from the eye: FORE is there, dim.
    EXPECT_GT(word(), 40) << "FORE at the start";
    game.walk->run_ticks(70 * 9);
    EXPECT_GT(word(), 40) << "and at nine seconds";
    game.walk->run_ticks(70 * 2);
    EXPECT_EQ(word(), 0) << "gone after ten";
    // The key for the next window: the one ahead (the first press), FORE again, which goes after its own ten seconds.
    ASSERT_TRUE(press(*game.walk, "key:v"));
    game.walk->run_ticks(4);
    EXPECT_GT(word(), 40) << "FORE comes back with the view";
    game.walk->run_ticks(70 * 11);
    EXPECT_EQ(word(), 0);
    // The windows at the sides and astern keep their words, for as long as they are looked out of.
    for (int w = 0; w < 3; ++w) {
        ASSERT_TRUE(press(*game.walk, "key:v"));
        game.walk->run_ticks(4);
        EXPECT_GT(word(), 40) << "a side word";
        game.walk->run_ticks(70 * 25);
        EXPECT_GT(word(), 40) << "a side word is still there after twenty-five seconds";
    }
    ASSERT_TRUE(press(*game.walk, "key:v"));
    game.walk->run_ticks(4);
    EXPECT_GT(word(), 40) << "FORE again at the first window";
    drawn_with_label(game, true);
}

TEST(long_ebb_cockpit, a_craft_has_no_label_and_the_setting_off_draws_nothing_anywhere) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_view_label_craft");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(2, 1, 4);
    ASSERT_NE(screen, nullptr);
    auto& world = cockpit_game::world_of(*screen);
    // (The tug's view first: the setting changes it, and nothing else.)
    const auto tug_with = drawn_with_label(game, true);
    EXPECT_GT(difference_of(drawn_with_label(game, false), tug_with).count, 40);
    // The view out of a launched gnat, the one the fight has a body for.
    const int craft = world.launch_missile(1, -1);
    ASSERT_GE(craft, 2);
    world.bodies[static_cast<std::size_t>(craft)].eject = 0;
    world.bodies[static_cast<std::size_t>(craft)].release_left = 0;
    world.viewpoint = craft;
    world.bodies[static_cast<std::size_t>(craft)].turn_rate = 0;
    game.walk->run_ticks(12);
    ASSERT_GT(screen->sim().viewpoint(), 1);
    const auto with = drawn_with_label(game, true);
    shoot_full(with, "view_label_craft_none.png");
    const auto without = drawn_with_label(game, false);
    EXPECT_EQ(difference_of(without, with).count, 0) << "no label in a craft's view";
    drawn_with_label(game, true);
}
