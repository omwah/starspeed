// The instruments of The Long Ebb's fight cockpit, flown through the game as a player has it: the
// panel's lights show each socket of the tug and its bars the tug's power, drive, screens, plating
// and craft as they change; the target's display and the view of a craft that has been launched are
// drawn with the meshes of the ships they show. Set EBB_COCKPIT_SHOTS to a folder to have the
// pictures the tests look at written there (960 x 540).
#include "content/content.h"
#include "formats/modern/png.h"
#include "games/common/campaign/campaign.h"
#include "games/common/combat/ship_model.h"
#include "games/common/flight/projection.h"
#include "games/common/replay.h"
#include "games/common/screens/cockpit_compositor.h"
#include "games/common/screens/cockpit_instruments.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "games/wide/combat/contact.h"
#include "games/wide/combat/wide_math.h"
#include "games/wide/present/mesh_painter.h"
#include "games/wide/screens/cockpit_layout_json.h"
#include "games/wide/screens/fight_view_wide.h"
#include "games/wide/screens/scenery_sun.h"
#include "games/wide/screens/wide_combat_screen.h"
#include "games/wide/supply/hit_boxes_json.h"
#include "games/wide/supply/mesh_content.h"
#include "wide/formats/gltf_read.h"
#include "wide/formats/png_read.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <gtest/gtest.h>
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

/// How the far-off bodies of the cockpit's window are given in a game of these tests: `plain`
/// keeps the pack's directions and sun but takes its models and bodies out, so that the systems
/// have their places (the compass reads them) and show no body; `none` has no scenery at all.
/// `space` puts them in the fight's own space (the staged models of `tools/scenery_next.json` and
/// `scenery.bodies`; the pack's rules allow four); `forbidden` asks for that and the rules are made
/// to allow none. `live` is the pack's own record as it ships: its worlds and suns in the fight's
/// sky, at their true size and distance; `flat` is the same with the sky taken out, the worlds and
/// suns then bodies of the fight's space at the distances they look from (and with the pack's
/// masses).
enum class bodies { plain, none, space, forbidden, live, flat };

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
    else if (how != bodies::plain) {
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

/// The pack's ports, but for those of the bodies `record` does not give (a record may have no
/// second bodies, or staged ones): a port that no body has is refused.
std::string ports_for(const json& record) {
    auto file = json_of("rules/ports.json");
    const auto places = record.value(json::json_pointer("/scenery/second/places"), json::object());
    auto& ports = file.at("ports");
    for (auto port = ports.begin(); port != ports.end();) {
        const auto system = port.key().substr(0, port.key().find('.'));
        const bool there = places.contains(system) && places.at(system).contains("dock");
        port = there ? std::next(port) : ports.erase(port);
    }
    return file.dump();
}

/// The game started to a new game on its chart, and fights opened from it.
struct cockpit_game {
    /// A game whose cockpit record has its bodies as `how` and is then changed by `change`.
    explicit cockpit_game(const char* saves, bodies how = bodies::plain,
                          const std::function<void(json&)>& change = {})
        : run(fresh_dir(saves)) {
        {
            auto record = std::make_unique<vfs::memory_source>();
            const auto cockpit = cockpit_record(how, change);
            record->add("content/cockpit.json", cockpit);
            record->add("rules/ports.json", ports_for(json::parse(cockpit)));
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
        if (!new_game(*walk) || walk->screen_name() != "room.bridge" ||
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
    for (const auto whole = json_of("tools/palette.json"); const auto& c : whole.at("colours"))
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
        if (f.species != 2) {
            EXPECT_TRUE(out.won) << name;
        }
        if (f.species == 3 && f.level == 1) {
            EXPECT_GT(out.parts_lost, 0) << "the hammer's fight costs the tug parts";
        }
        game.walk->run_ticks(240);
        if (!watching.expired())
            game.run.session->screens().pop();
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

namespace {} // namespace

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

} // namespace

TEST(long_ebb_cockpit, a_ship_in_the_view_is_drawn_over_the_bodies_models) {
    SKIP_WITHOUT_LARGE_FILES();
    // One ship put straight in front of the world (its direction at Lectern is the pack's first;
    // the world is a body of the pack's sky) covers it where it stands, with the ship's own
    // pixels as they are without a body.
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
    const auto with_body = pictures(bodies::live);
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

TEST(long_ebb_cockpit, the_packs_bodies_load_through_the_games_glTF_reader) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto list = json_of("models/bodies.json").at("meshes");
    std::set<std::string> meshes_named;
    for (const auto& entry : list) {
        const std::string file = entry.at("file").get<std::string>();
        const auto bytes = text_of("models/" + file);
        const auto model = formats::decode_gltf(
            {reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()});
        ASSERT_TRUE(model) << file << ": " << (model ? "" : model.error().message);
        double farthest = 0;
        for (const auto& mesh : model->meshes) {
            ASSERT_EQ(mesh.normals.size(), mesh.positions.size()) << file;
            for (const auto& p : mesh.positions)
                farthest = std::max(farthest, std::sqrt(double{p[0]} * p[0] + double{p[1]} * p[1] +
                                                        double{p[2]} * p[2]));
        }
        meshes_named.insert(entry.at("name").get<std::string>());
        // Every material has a colour run (a face has a colour of its own by night), of one
        // entry or of five, and Harbour's world, whose colours are its own, of eight; a lamp, which
        // glows, is of one.
        const std::size_t tones = file == "harbour_world.glb" ? 8 : 5;
        for (const auto& mesh : model->meshes) {
            EXPECT_TRUE(mesh.run.size() == 1 || mesh.run.size() == tones)
                << file << " " << mesh.name;
            if (mesh.emissive != std::array<float, 3>{}) {
                EXPECT_EQ(mesh.run.size(), 1u) << file << " " << mesh.name;
            }
        }
        // (The wake line runs out ahead of the ark's bow, half as far again: with it she stays at
        // her own scale, so that she is the same ship.)
        const double ahead = file.ends_with("_line.glb") ? 1.51 : 1.001;
        EXPECT_LE(farthest * entry.at("scale").get<double>(), entry.at("radius").get<int>() * ahead)
            << file;
        EXPECT_EQ(entry.at("radius").get<int>(), 100) << file;
        // (A mesh is made from it as the game makes one.)
        const auto mesh = games::present::make_mesh_model(*model, entry.at("scale").get<float>());
        EXPECT_EQ(mesh.parts.size(), model->meshes.size()) << file;
    }
    // The game's own reading of the set (the pack's content source) and the staged keys: each
    // place names a system and a mesh the set has.
    cockpit_game game("starspeed_long_ebb_bodies_load", bodies::live);
    ASSERT_TRUE(game.begin());
    const auto set = game.run.game->content_of_game().meshes("bodies");
    ASSERT_TRUE(set) << set.error().message;
    ASSERT_TRUE(*set);
    EXPECT_EQ((*set)->models.size(), list.size());
    const auto names = game.run.game->content_of_game().mesh_names("bodies");
    ASSERT_EQ(names.size(), list.size());
    const auto places = json_of("tools/scenery_next.json").at("scenery").at("models").at("places");
    std::set<std::string> systems;
    for (const auto entity : game.run.game->world().view<games::star_system_info>()) {
        std::string lower = game.run.game->world().get<games::star_system_info>(entity).name;
        std::ranges::transform(lower, lower.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        systems.insert(lower);
    }
    for (const auto& [system, place] : places.items()) {
        EXPECT_TRUE(systems.count(system)) << system;
        for (const char* key : {"model", "still", "sun"}) {
            if (!place.contains(key))
                continue;
            const auto name = place.at(key).get<std::string>();
            ASSERT_TRUE(meshes_named.count(name)) << system << " " << key << " " << name;
        }
    }
    // A place's second body (the ark at Harbour, a station at each of Lectern, Anvil and
    // Shepherd) names a system and a mesh the set has.
    const auto second = json_of("tools/scenery_next.json").at("scenery").at("second");
    EXPECT_EQ(second.at("places").size(), 4u);
    for (const auto& [system, body] : second.at("places").items()) {
        EXPECT_TRUE(systems.count(system)) << system;
        EXPECT_TRUE(meshes_named.count(body.at("model").get<std::string>())) << system;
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
games::screens::wide_combat_screen* open_cockpit(cockpit_game& game, const std::string& name) {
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
    auto* const cockpit = dynamic_cast<games::screens::wide_combat_screen*>(screen.get());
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

double units_away(const games::combat::wide::vec& at) {
    return std::sqrt(double(at.x) * at.x + double(at.y) * at.y + double(at.z) * at.z) / 256.0;
}

} // namespace

namespace {

/// A presentation that draws what another does but never meshes: the bodies of the fight's space
/// are then not shown, and must be where they are all the same.
class no_meshes final : public games::present::presentation {
public:
    explicit no_meshes(std::unique_ptr<games::present::presentation> inner)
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
        "test.no_meshes", [](std::unique_ptr<games::present::presentation> inner) {
            return std::make_unique<no_meshes>(std::move(inner));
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
        // The tug's own top speed carried it: well under the world's radius a frame.
        EXPECT_LT(fastest, std::int64_t{5000} * 256 / 100);
        // The sun is a thousand thousand units off, 68,000 across: at the pack's pace of 200 the
        // engines of this tug at its best speed need more than 39 minutes of frames to reach its
        // surface.
        const auto sun_gap =
            games::combat::wide::length({std::int64_t{sun_at.x} - world.bodies[0].at.x,
                                         std::int64_t{sun_at.y} - world.bodies[0].at.y,
                                         std::int64_t{sun_at.z} - world.bodies[0].at.z});
        const std::int64_t frames_of_39_minutes = 39 * 60 * 17;
        EXPECT_GT((sun_gap - std::int64_t{68000} * 256) / std::max<std::int64_t>(1, fastest),
                  frames_of_39_minutes);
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
    // (A ship the test has put her over is on its way out of her; from then on it counts.)
    std::set<int> covered;
    const auto in_her = [&](int i) {
        return games::combat::wide::touch(world.shape_of_body(i), world.pose_of(i), *hull,
                                          {sphere.at, sphere.facing});
    };
    for (int i = 2; hull && i < world.count; ++i)
        if (const auto& b = world.bodies[static_cast<std::size_t>(i)];
            b.state() != 0 && b.category == 5 && b.owner >= 2 && in_her(i).hit)
            covered.insert(i);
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
                const auto hit = in_her(i);
                if (!hit.hit)
                    covered.erase(i);
                else if (covered.contains(i))
                    EXPECT_LT(frame, 60) << "a ship she was put over is still in her";
                else {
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
    // No tunnelling: the tug's pace is a small part of her thinnest box a frame (her spokes are
    // 398 units through, a frame at the top speed 9).
    EXPECT_LT(fastest, std::int64_t{100} * 256);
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
/// engines stop it at the mark. At the fast regime's speed a frame of the tug at its top is 258
/// units and the dock asks for 40, so the stop from full speed cannot be as exact as the frames it
/// is asked in: the last of the way is a crawl, as a pilot flies it (`tools/speed_report.md`).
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
        {"where the tug lies at the airlock", 2529, 496, -16},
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
    EXPECT_EQ(dock.at("at"), (json{2529, 496, -16}));
    EXPECT_EQ(dock.at("turn"), (json{0, 0, 0}));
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
    // (Its nose is to her bow, its up is hers, and so its left side, with the crew door, is to
    // her.)
    EXPECT_GT(docked.facing[4], wide::one - 1024);
    EXPECT_GT(docked.facing[8], wide::one - 1024);
    EXPECT_GT(docked.facing[0], wide::one - 1024);
    // The tug is 1,040 long, 430 wide and 373 high. It lies alongside her right flank, which is
    // 2,100 units from her axis: its left side, 215 from its middle, is 170 units off the face
    // of the airlock's collar (x 2,144; the collar is 1,326 long and high about y 818, z 0, and
    // the middle of the tug's crew door, 322 units before its middle and 16 above it, is at the
    // airlock's). Moved toward her by less than that it is clear, and by more it is in the collar.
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
                    static_cast<wide::angle>(static_cast<std::uint16_t>(yaw)) << 16,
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
    // pieces (a box rolled the wrong way would not hold it), `open` between two hoops; at Anvil,
    // which has no hoop, they are in the horn and in the open under it, and at Shepherd in one of
    // its uppermost domes and between two of its passageways. Shepherd's bay is at its foot
    // (`foot`), open downward, and not in its right side.
    struct station {
        const char* system;
        const char* model;
        int longest;
        std::size_t boxes;
        std::array<int, 3> chord_end, open;
        bool foot = false;
        // The bay: how deep, how long (along the spine) and how high it is, how the tug lies in it,
        // and its room there to the back wall, forward, aft, up and down.
        std::array<int, 3> bay{2000, 912, 800};
        int yaw = 0;
        std::array<int, 5> room{480, 241, 241, 213, 213};
    };
    for (const auto& s :
         {station{"lectern",
                  "lectern_station",
                  71000,
                  163,
                  {1121, 893, 0},
                  {1193, 1193, 0},
                  false,
                  {2576, 4304, 1856},
                  0,
                  {161, 1946, 1318, 1319, 169}},
          station{"anvil",
                  "anvil_station",
                  112690,
                  59,
                  {295, -3319, 258},
                  {0, -3429, -184},
                  false,
                  {3984, 8832, 7072},
                  0,
                  {161, 4194, 3582, 6519, 169}},
          station{
              "shepherd", "shepherd_station", 56116, 112, {325, -795, 1125}, {0, 900, 0}, true}}) {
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
        EXPECT_LE(boxes->size(), games::combat::wide::scenery_spec::most_hull_boxes) << s.system;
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
        // The bay is open to the right (the tug is 1,040 long, 430 wide and 373 high), or at a foot
        // downward. It is let into the station's side, and the tug lies along its back wall, low
        // over the floor.
        const auto bay = body.at("bay").get<std::array<std::array<int, 2>, 3>>();
        const auto deep = bay[s.foot ? 2 : 0], wide_of = bay[s.foot ? 0 : 1],
                   high = bay[s.foot ? 1 : 2];
        EXPECT_EQ(deep[1] - deep[0], s.bay[0]) << s.system;
        EXPECT_EQ(wide_of[1] - wide_of[0], s.bay[1]) << s.system;
        EXPECT_EQ(high[1] - high[0], s.bay[2]) << s.system;
        const auto& dock = body.at("dock");
        const auto mark = dock.at("at").get<std::array<int, 3>>();
        for (std::size_t k = 0; k < 3; ++k) {
            EXPECT_GT(mark[k], bay[k][0]) << s.system;
            EXPECT_LT(mark[k], bay[k][1]) << s.system;
            EXPECT_LE(std::abs(mark[k]), 1 << 20) << s.system << ": a dock's mark is within this";
        }
        EXPECT_EQ(dock.at("turn"), s.foot ? (json{0, 16384, 0}) : (json{s.yaw, 0, 0})) << s.system;
        // Half way from the middle to the mark Anvil's foundation is solid, and Lectern is open
        // (between its middle ring and its inner one); the bay at a foot is on the line the station
        // turns about.
        if (s.foot) {
            EXPECT_LE(std::max(std::abs(mark[0]), std::abs(mark[1])), 40) << s.system;
        } else {
            for (const int side : {1, -1})
                EXPECT_EQ(touched(side * mark[0] / 32, mark[1] / 16, 0),
                          std::string(s.system) == "anvil")
                    << s.system << " " << side;
        }
        // The tug as it lies at the mark, as one box of its own size in hit box units (rounded
        // outward: 448 wide, 1,056 long and 384 high), touches none of the station's boxes; moved
        // by more than the room it has it is in a wall; and the way out of the mouth, to the
        // station's right, is clear all along.
        const std::array<games::combat::hit_box, 1> tug_box{
            games::combat::hit_box{-14, -32, -10, 28, 66, 24}};
        const auto tug = wide::shape_of(tug_box, 1);
        wide::pose docked;
        docked.at = {mark[0] * 16, mark[1] * 16, mark[2] * 16};
        const auto quarter = static_cast<wide::angle>(16384) << 16;
        docked.facing =
            s.foot ? wide::from_angles(0, quarter, 0)
                   : wide::from_angles(
                         static_cast<wide::angle>(static_cast<std::uint16_t>(s.yaw)) << 16, 0, 0);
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
        const std::array<shift, 5> to_the_right{shift{"the back wall", -1, 0, 0, s.room[0]},
                                                shift{"the forward end", 0, 1, 0, s.room[1]},
                                                shift{"the after end", 0, -1, 0, s.room[2]},
                                                shift{"the roof", 0, 0, 1, s.room[3]},
                                                shift{"the floor", 0, 0, -1, s.room[4]}};
        const std::array<shift, 5> at_a_foot{shift{"the back wall", 0, 0, 1, s.room[0]},
                                             shift{"the right wall", 1, 0, 0, s.room[1]},
                                             shift{"the left wall", -1, 0, 0, s.room[2]},
                                             shift{"the wall behind", 0, -1, 0, s.room[3]},
                                             shift{"the wall before", 0, 1, 0, s.room[4]}};
        for (const auto& m : s.foot ? at_a_foot : to_the_right) {
            EXPECT_FALSE(moved(m.x * (m.room - 60), m.y * (m.room - 60), m.z * (m.room - 60)))
                << s.system << " " << m.what;
            EXPECT_TRUE(moved(m.x * (m.room + 40), m.y * (m.room + 40), m.z * (m.room + 40)))
                << s.system << " " << m.what;
        }
        for (int out = 0; out <= 24000; out += 500)
            EXPECT_FALSE(s.foot ? moved(0, 0, -out) : moved(out, 0, 0))
                << s.system << " " << out << " units out of the mark";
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
        int swayed = 0;                      ///< frames in which the thruster to its left was held
        int in_a_box = 0;                    ///< frames in which its boxes were in one of hers
        std::array<std::int64_t, 3> rests{}; ///< where its middle rests in her frame (units)
    };
    // The pack as it ships, or changed, with the tug put off her right side: 1,000 units farther
    // out to her right than the docking place and 6,000 units behind it (toward her stern), lying
    // as the place asks (its nose to her bow, its left side to her), still. Then flown as a
    // pilot flies it. Up her side by the throttle alone: opened, shut when what is left is what
    // the engines need to stop in, and a step of the key to creep the last of the way, to where
    // the airlock is abeam. Then in from her right by the thruster to its left (the A key): held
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
            if (cockpit->banner() == "Docked with the ark. U undocks. B goes aboard.") {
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
                // Up her side, to where the airlock is abeam.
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
                game.walk->feed(key("key:a", want));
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
            game.walk->feed(key("key:a", false));
        for (int rest = 0; rest < 60; ++rest) {
            game.walk->run_ticks(4);
            const bool told = cockpit->banner() == "Docked with the ark. U undocks. B goes aboard.";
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
    EXPECT_EQ(real.in_a_box, 0) << "it flew up her side and in to the airlock and touched nothing";
    // It rests alongside her right flank at the airlock. Its left side, 215 units from its
    // middle, is off the face of the airlock's collar (x 2,144) by the 170 units the mark gives
    // it, give or take the tolerance; it lies along her, nose to her bow, and the middle of its
    // crew door (322 units before its middle and 16 above it) is at the airlock's middle (y 818,
    // at the height of her axis).
    EXPECT_GE(real.rests[0] - 215, 2144 + 170 - 40);
    EXPECT_LE(real.rests[0] - 215, 2144 + 170 + 40);
    EXPECT_NEAR(real.rests[1] + 322, 818, 41);
    EXPECT_NEAR(real.rests[2] + 16, 0, 41);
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
    // five of them are nearly twelve seconds at 15 frames a second.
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
                sky ? "sky" : "flat", law, gained / frames, gained * 15 / (frames / 15.0));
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
        EXPECT_GT(dot->colour, 0) << "(the colour the pack gives it)";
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

TEST(long_ebb_cockpit, a_world_and_sun_in_the_fights_space_take_the_colours_their_place_gives) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_flat_colours", bodies::flat, [](json& record) {
        auto& harbour = record.at("scenery").at("models").at("places").at("harbour");
        harbour["world_radar_colour"] = 5;
        harbour["sun_radar_colour"] = 6;
    });
    ASSERT_TRUE(game.begin());
    auto* const cockpit = open_cockpit(game, "harbour");
    ASSERT_NE(cockpit, nullptr);
    // (The world, the ark and the sun, in the order they are placed.)
    std::vector<int> dots;
    for (const auto& mark : cockpit->radar_marks(0))
        if (mark.dot)
            dots.push_back(mark.colour);
    ASSERT_GE(dots.size(), 2u);
    EXPECT_EQ(dots.front(), 5);
    EXPECT_EQ(dots.back(), 6);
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
    {"lectern", "lectern_station", 36000, 92000, -20.0, 7.0, 33080000},
    {"anvil", "anvil_station", 59000, 82337, 32.1, 5.9, 26500000},
    {"shepherd", "shepherd_station", 30000, 84000, 25.5, -1.5, 27580000},
};

/// The station among a fight's bodies of scenery (the one of its radius), or null.
const games::combat::wide::body* station_of(const games::screens::combat_screen& cockpit,
                                            int radius) {
    for (const auto* body : scenery_of(cockpit))
        if (body->radius == radius)
            return body;
    return nullptr;
}

} // namespace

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

TEST(long_ebb_cockpit, a_stations_boxes_in_units_of_sixteen_hold_its_hull_and_leave_its_bay_open) {
    SKIP_WITHOUT_LARGE_FILES();
    namespace wide = games::combat::wide;
    // A probe's places are in the station's frame (x to its right, y along its spine, z up), in
    // the fight's units.
    struct probe_places {
        const char* system;
        std::array<int, 3> chord_end, open;
        int along = 700, up = 600; ///< so far off its mark the tug is in the bay's end, its roof
        bool foot = false;         ///< its bay is at its foot, open downward
    };
    const auto tug_boxes = games::supply::read_hit_box_list(
        json_of("content/hit_boxes.json").at("player").at(1), "hit_boxes.json", "the tug");
    ASSERT_TRUE(tug_boxes.has_value());
    const auto tug = wide::shape_of(std::span<const games::combat::hit_box>(*tug_boxes), 1);
    for (const auto& p :
         {probe_places{"lectern", {1121 * 16, 893 * 16, 0}, {1193 * 16, 1193 * 16, 0}, 2400, 1700},
          probe_places{
              "anvil", {295 * 16, -3319 * 16, 258 * 16}, {0, -3429 * 16, -184 * 16}, 4600, 7000},
          probe_places{
              "shepherd", {325 * 16, -795 * 16, 1125 * 16}, {0, 900 * 16, 0}, 700, 600, true}}) {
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
        // Half way to the mark the foundation at Anvil and the open between two rings at Lectern,
        // the bay open, the tug at the mark clear and the way out clear for 24,000 units.
        const auto& dock = place.at("dock");
        const auto mark = dock.at("at").get<std::array<int, 3>>();
        if (!p.foot) {
            EXPECT_EQ(touched(mark[0] / 2, mark[1], 0), std::string(p.system) == "anvil");
            EXPECT_EQ(touched(-mark[0] / 2, mark[1], 0), std::string(p.system) == "anvil");
        }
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
        EXPECT_TRUE(p.foot ? moved(0, 0, 1000) : moved(-1000, 0, 0)) << "the bay's back wall";
        EXPECT_TRUE(moved(0, p.along, 0)) << "its forward end";
        EXPECT_TRUE(moved(0, -p.along, 0)) << "its after end";
        EXPECT_TRUE(p.foot ? moved(p.up, 0, 0) : moved(0, 0, p.up)) << "its roof";
        EXPECT_TRUE(p.foot ? moved(-600, 0, 0) : moved(0, 0, -600)) << "its floor";
        for (int out = 0; out <= 24000; out += 500)
            EXPECT_FALSE(p.foot ? moved(0, 0, -out) : moved(out, 0, 0))
                << out << " units out of the mark";
    }
}

TEST(long_ebb_cockpit, the_tugs_nose_is_stopped_at_the_glass_of_lecterns_dome) {
    SKIP_WITHOUT_LARGE_FILES();
    namespace wide = games::combat::wide;
    const auto tug_boxes = games::supply::read_hit_box_list(
        json_of("content/hit_boxes.json").at("player").at(1), "hit_boxes.json", "the tug");
    ASSERT_TRUE(tug_boxes.has_value());
    const auto tug_shape = wide::shape_of(std::span<const games::combat::hit_box>(*tug_boxes), 1);
    const auto hull = hull_of_the_place(second_body_of("lectern"));
    // tools/lectern_station.py: the dome is 7,416 units in radius, 0.8 of a ball high, its foot
    // 1,440 over the middle. The tug comes straight at the glass, nose first, level with it and
    // rolled a quarter turn, from every height and side.
    constexpr double radius = 7416, high = 0.8 * radius, foot = 1440, nose = 520;
    double deepest = 0;
    for (int up = 20; up <= 90; up += 2)
        for (int side = 0; side < 45; side += 5)
            for (const int roll : {0, 16384}) {
                const double e = up * std::numbers::pi / 180, a = side * std::numbers::pi / 180;
                const std::array<double, 3> at{radius * std::cos(e) * std::cos(a),
                                               radius * std::cos(e) * std::sin(a),
                                               foot + high * std::sin(e)};
                std::array<double, 3> n{at[0] / (radius * radius), at[1] / (radius * radius),
                                        (at[2] - foot) / (high * high)};
                const double size = std::hypot(n[0], n[1], n[2]);
                for (auto& part : n)
                    part /= size;
                const auto from = [&](double away) {
                    return wide::vec{static_cast<std::int32_t>((at[0] + n[0] * away) * 256),
                                     static_cast<std::int32_t>((at[1] + n[1] * away) * 256),
                                     static_cast<std::int32_t>((at[2] + n[2] * away) * 256)};
                };
                wide::pose tug;
                tug.facing = wide::wide_world::aimed_eye(0, from(4000), from(0),
                                                         static_cast<wide::angle>(roll) << 16)
                                 .facing;
                double in = -600;
                for (; in < 1000; in += 20) {
                    tug.at = from(nose - in);
                    if (wide::touch(tug_shape, tug, hull, wide::pose{}).hit)
                        break;
                }
                if (in > deepest)
                    deepest = in;
                EXPECT_LE(in, 200)
                    << up << " degrees up the dome, " << side << " round it, rolled " << roll;
            }
    EXPECT_GT(deepest, -200) << "the hull is met at the glass and not far off it";
}

TEST(long_ebb_cockpit, flown_at_a_station_the_tug_rests_on_its_hull_and_is_never_in_a_box) {
    SKIP_WITHOUT_LARGE_FILES();
    namespace wide = games::combat::wide;
    const auto& s = stations[2]; // Shepherd's, which turns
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
    int in_a_box = 0, frames = 0;
    std::int64_t last = 0;
    int still = 0;
    for (; frames < 12000 && still < 40; ++frames) {
        game.walk->run_ticks(4);
        // (The station turns: its boxes are where it is in this frame.)
        in_a_box += wide::touch(world.shape_of_body(0), world.pose_of(0), hull,
                                wide::pose{station->at, station->facing})
                        .hit;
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

TEST(long_ebb_cockpit, flown_up_from_below_the_tug_docks_at_the_foot_of_shepherds_turning_station) {
    SKIP_WITHOUT_LARGE_FILES();
    namespace wide = games::combat::wide;
    cockpit_game game("starspeed_long_ebb_shepherd_dock", bodies::live);
    ASSERT_TRUE(game.begin());
    auto* const cockpit = open_cockpit(game, "shepherd");
    ASSERT_NE(cockpit, nullptr);
    game.walk->run_ticks(700); // (the way in)
    auto& world = wide_world_of(*cockpit);
    const auto* const station = station_of(*cockpit, stations[2].radius);
    ASSERT_NE(station, nullptr);
    const auto place = second_body_of("shepherd");
    const auto hull = hull_of_the_place(place);
    const auto at = place.at("dock").at("at").get<std::array<int, 3>>();
    const auto mark = [&] { return from_the_arks_frame(*station, at[0], at[1], at[2]); };
    // The tug is put 3,000 units under the bay on the line the station turns about, still, its nose
    // to it, and lined up as the bay asks now; then it is flown in by the throttle alone, while the
    // station goes on turning.
    const auto quarter = static_cast<wide::angle>(16384) << 16;
    auto& tug = world.bodies[0];
    tug.at = tug.previous = from_the_arks_frame(*station, at[0], at[1], at[2] - 3000);
    tug.set_facing(wide::multiply(station->facing, wide::from_angles(0, quarter, 0)));
    tug.drift = {}, tug.speed = 0, tug.spin = {};
    const auto first_mark = mark();
    const auto first_facing = station->facing;
    ASSERT_TRUE(press(*game.walk, "key:+"));
    dock_hand hand;
    hand.slack = 200;
    int in_a_box = 0, frames = 0;
    for (; frames < 2400 && !world.clamped_to(); ++frames) {
        game.walk->run_ticks(4);
        in_a_box += wide::touch(world.shape_of_body(0), world.pose_of(0), hull,
                                wide::pose{station->at, station->facing})
                        .hit;
        const auto v = world.velocity_of(tug);
        hand.step(*game.walk, world, fine_between(tug.at, mark()), wide::length({v.x, v.y, v.z}));
    }
    EXPECT_TRUE(world.clamped_to()) << cockpit->banner();
    EXPECT_EQ(in_a_box, 0) << "it touched nothing on the way in";
    EXPECT_EQ(cockpit->banner(), "Docked at Shepherd station. U undocks.");
    EXPECT_NE(station->facing, first_facing) << "the station turned meanwhile";
    EXPECT_LT(fine_between(first_mark, mark()), std::int64_t{40} * 256)
        << "the mark stays where it is as the station turns";
    // Held, it turns with the station.
    const auto held = tug.facing;
    game.walk->run_ticks(600);
    EXPECT_NE(tug.facing, held);
    EXPECT_LT(fine_between(tug.at, mark()), std::int64_t{2} * 256);
    // Let go, it is pushed out of the foot, and touches nothing.
    ASSERT_TRUE(press(*game.walk, "key:u"));
    for (int f = 0; f < 200; ++f) {
        game.walk->run_ticks(4);
        in_a_box += wide::touch(world.shape_of_body(0), world.pose_of(0), hull,
                                wide::pose{station->at, station->facing})
                        .hit;
    }
    EXPECT_FALSE(world.clamped_to());
    EXPECT_EQ(in_a_box, 0);
    const auto own = wide::unrotate(station->facing, {std::int64_t{tug.at.x} - station->at.x,
                                                      std::int64_t{tug.at.y} - station->at.y,
                                                      std::int64_t{tug.at.z} - station->at.z});
    EXPECT_LT(own.z / 256, at[2]) << "out of the bay";
    game.run.session->screens().pop();
}

TEST(long_ebb_cockpit, no_way_leads_through_shepherds_domes_or_passageways) {
    SKIP_WITHOUT_LARGE_FILES();
    namespace wide = games::combat::wide;
    const auto hull = hull_of_the_place(second_body_of("shepherd"));
    const auto solid = [&](double x, double y, double z) {
        wide::pose at;
        at.at = {static_cast<std::int32_t>(x * 256), static_cast<std::int32_t>(y * 256),
                 static_cast<std::int32_t>(z * 256)};
        return wide::touch(wide::shape_of({}, 2), at, hull, wide::pose{}).hit;
    };
    // tools/stations.py: twelve domes of 7,500 units round one middle, their feet 18,900 from it,
    // each facing straight out: six ways, and the six against them.
    constexpr double radius = 7500, out = 18900;
    constexpr std::array<std::array<double, 3>, 6> ways{{{0.2298, -0.5619, 0.7947},
                                                         {-0.6015, 0.0820, 0.7947},
                                                         {0.3717, 0.4799, 0.7947},
                                                         {0.9732, -0.1326, 0.1876},
                                                         {-0.6015, -0.7765, 0.1876},
                                                         {-0.3717, 0.9092, 0.1876}}};
    int inside = 0, tried = 0, beyond = 0;
    for (const double sign : {1.0, -1.0})
        for (std::size_t n = 0; n < ways.size(); ++n) {
            const std::array<double, 3> up{sign * ways[n][0], sign * ways[n][1], sign * ways[n][2]};
            const double level = std::hypot(up[0], up[1]);
            const std::array<double, 3> side{-up[1] / level, up[0] / level, 0};
            const std::array<double, 3> other{-up[2] * side[1], up[2] * side[0], level};
            for (int k = 0; k < 24; ++k)
                for (int h = 0; h <= 8; ++h) {
                    const double t = 2 * std::numbers::pi * k / 24,
                                 rise = std::numbers::pi / 2 * h / 8;
                    const auto point = [&](double r) {
                        std::array<double, 3> p{};
                        for (std::size_t c = 0; c < 3; ++c)
                            p[c] = up[c] * (out + r * std::sin(rise)) +
                                   r * std::cos(rise) *
                                       (std::cos(t) * side[c] + std::sin(t) * other[c]);
                        return solid(p[0], p[1], p[2]);
                    };
                    ++tried, inside += point(radius * 0.85);
                    beyond += point(radius * 1.25);
                }
            // The passageway, from the stalk to the socket under the dome's foot.
            for (int k = 1; k <= 9; ++k) {
                const double r = 16000 * k / 9.0;
                EXPECT_TRUE(solid(up[0] * r, up[1] * r, up[2] * r))
                    << "passageway " << n << " (" << sign << ") at " << r;
            }
        }
    EXPECT_EQ(inside, tried) << "the whole of every dome is solid within its glass";
    EXPECT_EQ(beyond, 0) << "and nothing is a quarter of its radius outside the glass";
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

TEST(long_ebb_cockpit, a_docked_tug_is_held_until_u_and_stays_held_across_the_pages) {
    SKIP_WITHOUT_LARGE_FILES();
    namespace wide = games::combat::wide;
    cockpit_game game("starspeed_long_ebb_docked_hold", bodies::live);
    ASSERT_TRUE(game.begin());
    auto* cockpit = open_cockpit(game, "lectern");
    ASSERT_NE(cockpit, nullptr);
    game.walk->run_ticks(700); // (the way in)
    { // (The player is there too, as after a journey: the probe's page leads back to them.)
        auto& entities = game.run.game->world();
        for (const auto system : entities.view<games::star_system_info>())
            if (entities.get<games::star_system_info>(system).name == "Lectern")
                for (const auto player : entities.view<games::player_tag, games::location>())
                    entities.get<games::location>(player).system = system;
    }
    const auto record = second_body_of("lectern").at("dock");
    const auto turn = [&](std::size_t k) {
        const auto t = record.value("turn", json{0, 0, 0});
        return static_cast<wide::angle>(static_cast<std::uint16_t>(t.at(k).get<int>())) << 16;
    };
    {
        auto& world = wide_world_of(*cockpit);
        const auto* const station = station_of(*cockpit, stations[0].radius);
        ASSERT_NE(station, nullptr);
        auto& tug = world.bodies[0];
        tug.at = tug.previous =
            from_the_arks_frame(*station, record.at("at").at(0).get<int>(),
                                record.at("at").at(1).get<int>(), record.at("at").at(2).get<int>());
        tug.set_facing(
            wide::multiply(station->facing, wide::from_angles(turn(0), turn(1), turn(2))));
        tug.drift = {}, tug.speed = 0, tug.spin = {};
    }
    game.walk->run_ticks(300); // (held for its second, and drawn to the mark)
    ASSERT_TRUE(wide_world_of(*cockpit).clamped_to()) << cockpit->banner();
    // The docking line says how to leave, on one line of the console.
    const auto said = record.at("docked").get<std::string>() + " U undocks.";
    EXPECT_EQ(cockpit->banner(), said);
    // The shot of the docking is shown, and ends by itself while the ship stays held: then the
    // line is up.
    EXPECT_GE(cockpit->cinematic_shown(), 0);
    for (int t = 0; t < 600 && cockpit->cinematic_shown() >= 0; t += 4)
        game.walk->run_ticks(4);
    EXPECT_LT(cockpit->cinematic_shown(), 0);
    EXPECT_TRUE(wide_world_of(*cockpit).clamped_to());
    game.walk->run_ticks(8);
    EXPECT_EQ(cockpit->banner(), said);
    shoot(game.walk->picture(), "docked_line_after_the_shot.png");
    const auto held_at = wide_world_of(*cockpit).bodies[0].at;
    const auto still_there = [&](const games::screens::wide_combat_screen& c) {
        const auto& at = wide_world_of(c).bodies[0].at;
        return at.x == held_at.x && at.y == held_at.y && at.z == held_at.z;
    };

    // Neither the throttle nor the drive moves it, and the drive says why.
    ASSERT_TRUE(press(*game.walk, "key:+"));
    game.walk->run_ticks(60);
    EXPECT_TRUE(still_there(*cockpit));
    ASSERT_TRUE(press(*game.walk, "key:j"));
    game.walk->run_ticks(8);
    EXPECT_EQ(cockpit->banner(), "Undock first. U undocks.");
    ASSERT_EQ(game.walk->screen_name(), "cockpit");

    // The engine room and the chart are over the same fight.
    ASSERT_TRUE(press(*game.walk, "key:tab"));
    game.walk->run_ticks(8);
    ASSERT_EQ(game.walk->screen_name(), "engine_room");
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    game.walk->run_ticks(8);
    ASSERT_EQ(game.walk->screen_name(), "cockpit");
    ASSERT_TRUE(press(*game.walk, "key:n"));
    game.walk->run_ticks(8);
    ASSERT_EQ(game.walk->screen_name(), "chart");
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    game.walk->run_ticks(8);
    ASSERT_EQ(game.walk->screen_name(), "cockpit");
    EXPECT_TRUE(wide_world_of(*cockpit).clamped_to());

    // The probe's page takes the cockpit's place: the cockpit that follows it is held still.
    ASSERT_TRUE(press(*game.walk, "key:p"));
    for (int i = 0; i < 100 && game.walk->screen_name() == "cockpit"; ++i)
        game.walk->run_ticks(8);
    ASSERT_NE(game.walk->screen_name(), "cockpit");
    for (int i = 0; i < 40 && game.walk->screen_name() != "cockpit"; ++i) {
        ASSERT_TRUE(press(*game.walk, "key:escape")) << game.walk->screen_name();
        game.walk->run_ticks(30);
    }
    ASSERT_EQ(game.walk->screen_name(), "cockpit");
    cockpit = dynamic_cast<games::screens::wide_combat_screen*>(game.run.session->screens().top());
    ASSERT_NE(cockpit, nullptr);
    game.walk->run_ticks(8);
    ASSERT_TRUE(wide_world_of(*cockpit).clamped_to());
    EXPECT_TRUE(still_there(*cockpit));

    // U lets it go: it is pushed away, its throttle at zero.
    ASSERT_TRUE(press(*game.walk, "key:u"));
    game.walk->run_ticks(200);
    EXPECT_FALSE(wide_world_of(*cockpit).clamped_to());
    EXPECT_FALSE(still_there(*cockpit));
    EXPECT_EQ(wide_world_of(*cockpit).bodies[0].speed, 0);
    EXPECT_NE(cockpit->banner(), said) << "nothing says to undock once it has";

    // With a pad used last, the line names the pad's control.
    ASSERT_TRUE(press(*game.walk, "pad:left_shoulder"));
    {
        auto& world = wide_world_of(*cockpit);
        const auto* const station = station_of(*cockpit, stations[0].radius);
        ASSERT_NE(station, nullptr);
        auto& tug = world.bodies[0];
        const auto put = [&](int out) {
            tug.at = tug.previous = from_the_arks_frame(
                *station, record.at("at").at(0).get<int>() + out, record.at("at").at(1).get<int>(),
                record.at("at").at(2).get<int>());
            tug.set_facing(
                wide::multiply(station->facing, wide::from_angles(turn(0), turn(1), turn(2))));
            tug.drift = {}, tug.speed = 0, tug.spin = {};
        };
        put(2000);
        game.walk->run_ticks(20);
        put(0);
    }
    const auto with_pad = record.at("docked").get<std::string>() + " Pad right stick undocks.";
    for (int i = 0; i < 100 && cockpit->banner() != with_pad; ++i)
        game.walk->run_ticks(4);
    EXPECT_EQ(cockpit->banner(), with_pad);
    // A view of the pilot's own choosing stays as long as the pilot likes.
    cockpit->end_cinematic();
    cockpit->next_cinematic();
    const int chosen = cockpit->cinematic_shown();
    EXPECT_GE(chosen, 0);
    game.walk->run_ticks(600);
    EXPECT_EQ(cockpit->cinematic_shown(), chosen);
    cockpit->end_cinematic();
    game.walk->run_ticks(2);
    shoot(game.walk->picture(), "docked_line_with_a_pad.png");
}

TEST(long_ebb_cockpit, the_gaps_between_lecterns_rings_are_open_to_the_tug_and_its_parts_are_not) {
    SKIP_WITHOUT_LARGE_FILES();
    namespace wide = games::combat::wide;
    const auto hull = hull_of_the_place(second_body_of("lectern"));
    const auto tug_boxes = games::supply::read_hit_box_list(
        json_of("content/hit_boxes.json").at("player").at(1), "hit_boxes.json", "the tug");
    ASSERT_TRUE(tug_boxes.has_value());
    const auto tug = wide::shape_of(std::span<const games::combat::hit_box>(*tug_boxes), 1);
    const auto touches = [&](const wide::shape& what, double out, double degrees, double up,
                             bool nose_up = false) {
        const double t = degrees * std::numbers::pi / 180;
        wide::pose at;
        at.at = {static_cast<std::int32_t>(out * std::cos(t) * 256),
                 static_cast<std::int32_t>(out * std::sin(t) * 256),
                 static_cast<std::int32_t>(up * 256)};
        at.facing = wide::from_angles(
            static_cast<wide::angle>(static_cast<std::uint16_t>(std::lround(degrees * 65536 / 360)))
                << 16,
            nose_up ? static_cast<wide::angle>(16384) << 16 : 0, 0);
        return wide::touch(what, at, hull, wide::pose{}).hit;
    };
    const auto point = wide::shape_of({}, 2);
    // tools/lectern_station.py: the corridors go out half way between each two docks, which are
    // 45 degrees apart; the middles of the three rings and of the three gaps, in units.
    for (int sector = 0; sector < 8; ++sector) {
        const double dock = 45.0 * sector, corridor = dock + 22.5;
        for (const double gap : {27100.0, 18450.0, 11000.0}) {
            // Level, and nose up as it would be flown through: from far under to far over.
            for (int up = -9000; up <= 9000; up += 300)
                for (const bool nose_up : {false, true})
                    EXPECT_FALSE(touches(tug, gap, dock, up, nose_up))
                        << "the gap at " << gap << ", " << dock << " degrees, " << up << " up";
            EXPECT_TRUE(touches(point, gap, corridor, 200)) << "the corridor at " << corridor;
        }
        for (const double ring : {30500.0, 22900.0, 14900.0})
            for (int part = 0; part < 45; ++part)
                EXPECT_TRUE(touches(point, ring, dock + part, 0))
                    << "the ring at " << ring << ", " << dock + part << " degrees";
        // The dome is solid within its glass (7,416 units round, 5,933 high), and open air is
        // round it.
        for (int rise = 0; rise <= 80; rise += 10) {
            const double r = std::cos(rise * std::numbers::pi / 180) * 7416,
                         z = std::sin(rise * std::numbers::pi / 180) * 5933;
            EXPECT_TRUE(touches(point, r * 0.8, dock + 11, 1440 + z * 0.8)) << rise;
            EXPECT_FALSE(touches(point, r * 1.3, dock + 11, 1440 + z * 1.3)) << rise;
        }
    }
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
/// station at the others), still and lying as the place asks, and flown at the fast regime's speed
/// (`fast_ship_speed`) by the throttle alone: full throttle, shut as late as the engines can stop
/// it, and a step of the key to creep the last of the way (`dock_hand`).
long_approach dock_from_afar(const char* saves, const std::string& system, std::int64_t away) {
    namespace wide = games::combat::wide;
    long_approach out;
    cockpit_game game(saves, bodies::live);
    at_the_fast_ship_speed(game.run); // (the game ships with the ships' percent at 100)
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
        (ark ? std::string("Docked with the ark.") : dock.at("docked").get<std::string>()) +
        (ark ? " U undocks. B goes aboard." : " U undocks.");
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
    // (At the ark the level way in from astern runs through her drive block and the ring's spoke
    // to her right: the tug starts farther out and lower, and comes in on a slant, its nose on
    // the mark, 2.4 degrees out and 3.6 degrees up of the dock's line.)
    const std::int64_t out_by = ark ? 1000 : 0, under = ark ? 1500 : 0;
    const auto back = wide::rotate(aim, {out_by * 256, -away * 256, -under * 256});
    tug.at = tug.previous = {static_cast<std::int32_t>(mark.x + back.x),
                             static_cast<std::int32_t>(mark.y + back.y),
                             static_cast<std::int32_t>(mark.z + back.z)};
    const auto slant = static_cast<wide::angle>(static_cast<std::uint16_t>(ark ? -434 : 0)) << 16;
    const auto rise = static_cast<wide::angle>(static_cast<std::uint16_t>(ark ? 652 : 0)) << 16;
    tug.set_facing(wide::multiply(aim, wide::from_angles(slant, rise, 0)));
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

// The dock asks for 40 units and a speed of 2, and at the fast regime's speed the tug moves 258
// units a frame at its top and needs 11,762 units to stop from it: a pilot flies the last of the
// way slowly, as the flights below do. They start 24,000 units out, far enough for the tug to reach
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

// (Shepherd's is the one station whose bay is entered nose first; at the others the tug goes in
// sideways, below.)
TEST(long_ebb_cockpit, flown_in_at_full_speed_from_far_off_the_tug_docks_at_a_station) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto r = dock_from_afar("starspeed_long_ebb_dock_far_shepherd", "shepherd", 24000);
    EXPECT_GT(r.fastest, std::int64_t{66000}) << "it flew at its full speed before it braked";
    EXPECT_TRUE(r.docked) << "the console said: " << r.banner;
    EXPECT_LE(r.from_mark, std::int64_t{40} * 256) << "within the dock's tolerance";
    EXPECT_EQ(r.in_a_box, 0) << "it touched no wall";
    EXPECT_LT(r.frames, 600) << "in about forty seconds";
}

namespace {

/// What a flight along a station's side and sideways into its bay came to.
struct sideways_flight {
    bool flown = false, docked = false;
    std::int64_t from_mark = 0; ///< the tug's middle from the mark at the end (fine units)
    int in_a_box = 0;           ///< frames in which its boxes were in one of the station's
    int swayed = 0;             ///< frames in which the thruster to its left was held
    int in_a_box_leaving = 0;   ///< as `in_a_box`, once let go
    std::int64_t out = 0;       ///< how far to the station's right it went, let go (fine units)
    std::string banner, says;   ///< what the console said at the end, and what it should say
};

/// The dock of Lectern's station, as of Anvil's, is at the back wall of a bay let into the
/// station's side, and the tug lies along that wall: it flies along the station's side to where the
/// hatch is abeam, 5,000 units off the mark and so clear of the hull, and goes in sideways by the
/// thruster to its left. (EBB_COCKPIT_SHOTS: pictures.)
sideways_flight dock_sideways(const char* saves, const station_look& s,
                              const std::function<void(json&)>& change = {}) {
    namespace wide = games::combat::wide;
    sideways_flight r;
    const auto place = second_body_of(s.system);
    const auto& dock = place.at("dock");
    r.says = dock.at("docked").get<std::string>() + " U undocks.";
    cockpit_game game(saves, bodies::live, change);
    if (!game.begin())
        return r;
    auto* const cockpit = open_cockpit(game, s.system);
    if (!cockpit)
        return r;
    game.walk->run_ticks(700); // (the way in)
    auto& world = wide_world_of(*cockpit);
    const auto* const station = station_of(*cockpit, s.radius);
    if (!station)
        return r;
    const auto at = dock.at("at").get<std::array<int, 3>>();
    constexpr int out = 5000;
    const auto mark = from_the_arks_frame(*station, at[0], at[1], at[2]);
    const auto abeam = from_the_arks_frame(*station, at[0] + out, at[1], at[2]);
    auto& tug = world.bodies[0];
    tug.at = tug.previous = from_the_arks_frame(*station, at[0] + out, at[1] - 6000, at[2]);
    tug.set_facing(station->facing); // (as the dock asks: its nose along the station's spine)
    tug.drift = {}, tug.speed = 0, tug.spin = {};
    const auto hull = hull_of_the_place(place);
    const wide::pose body_pose{station->at, station->facing};
    const auto to_its_right = [&] {
        const auto own = wide::unrotate(station->facing, {std::int64_t{tug.at.x} - station->at.x,
                                                          std::int64_t{tug.at.y} - station->at.y,
                                                          std::int64_t{tug.at.z} - station->at.z});
        return own.x - std::int64_t{at[0]} * 256;
    };
    if (!press(*game.walk, "key:+"))
        return r;
    r.flown = true;
    dock_hand hand;
    bool swaying = false, held = false;
    std::int64_t before = 0;
    for (int frames = 0; frames < 4000; ++frames) {
        game.walk->run_ticks(4);
        r.in_a_box += wide::touch(world.shape_of_body(0), world.pose_of(0), hull, body_pose).hit;
        r.docked = r.docked || cockpit->banner() == r.says;
        const auto v = world.velocity_of(tug);
        const std::int64_t pace = wide::length({v.x, v.y, v.z});
        if (!swaying) {
            hand.step(*game.walk, world, fine_between(tug.at, abeam), pace);
            if (hand.done(pace)) {
                swaying = true;
                before = to_its_right();
                shoot(game.walk->picture(), std::string(s.system) + "_dock_abeam.png");
            }
            continue;
        }
        // (As at the ark's airlock: held until what is left is what the speed given fades in.)
        const std::int64_t left = to_its_right();
        const bool want = left > 12 * std::max<std::int64_t>(before - left, 0) + 3 * 256;
        if (want != held) {
            game.walk->feed(key("key:a", want));
            held = want;
        }
        r.swayed += held;
        before = left;
        if (!held && pace == 0)
            break;
    }
    if (held)
        game.walk->feed(key("key:a", false));
    for (int rest = 0; rest < 60; ++rest) {
        game.walk->run_ticks(4);
        r.docked = r.docked || cockpit->banner() == r.says;
    }
    shoot(game.walk->picture(), std::string(s.system) + "_dock_docked.png");
    r.banner = cockpit->banner();
    r.from_mark = fine_between(tug.at, mark);
    if (r.docked && press(*game.walk, "key:u"))
        for (int frame = 0; frame < 200; ++frame) {
            game.walk->run_ticks(4);
            r.in_a_box_leaving +=
                wide::touch(world.shape_of_body(0), world.pose_of(0), hull, body_pose).hit;
        }
    r.out = to_its_right();
    game.run.session->screens().pop();
    return r;
}

void expect_docked_sideways(const sideways_flight& r) {
    ASSERT_TRUE(r.flown);
    EXPECT_TRUE(r.docked) << "the console said: " << r.banner;
    EXPECT_EQ(r.banner, r.says) << "the station's own words, then how to leave";
    EXPECT_LE(r.from_mark, std::int64_t{40} * 256) << "within the dock's tolerance";
    EXPECT_EQ(r.in_a_box, 0) << "it touched no wall";
    EXPECT_LT(r.swayed, 1200) << "the way in sideways takes under eighty seconds";
}

} // namespace

TEST(long_ebb_cockpit, flown_along_its_side_and_in_sideways_the_tug_docks_at_anvils_back_wall) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto r = dock_sideways("starspeed_long_ebb_anvil_dock", stations[1]);
    expect_docked_sideways(r);
    // Let go, it is pushed gently off the wall and out towards the mouth (the dock's `out`).
    EXPECT_EQ(r.in_a_box_leaving, 0);
    EXPECT_GT(r.out, std::int64_t{40} * 256);
}

TEST(long_ebb_cockpit, flown_along_the_outer_ring_and_in_sideways_the_tug_docks_at_lectern) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto real = dock_sideways("starspeed_long_ebb_lectern_dock", stations[0]);
    expect_docked_sideways(real);
    // Let go, it is pushed gently out towards the mouth (the dock's `out`: some fifty units before
    // its thrusters hold it) and touches no wall.
    EXPECT_EQ(real.in_a_box_leaving, 0);
    EXPECT_GT(real.out, std::int64_t{40} * 256);
    // With no boxes (a sphere of the model's radius) the tug is kept out and is told nothing.
    const auto sphere =
        dock_sideways("starspeed_long_ebb_lectern_dock_sphere", stations[0], [](json& record) {
            record.at("scenery").at("second").at("places").at("lectern").erase("hull");
        });
    ASSERT_TRUE(sphere.flown);
    EXPECT_FALSE(sphere.docked);
    EXPECT_GT(sphere.from_mark, std::int64_t{500} * 256);
}

namespace {

games::combat::strike blow(games::combat::strike::weapon how, games::combat::strike::result what,
                           int victim, bool ours, int damage = 40, int box = -1) {
    games::combat::strike s;
    s.how = how, s.what = what, s.victim = victim, s.ours = ours, s.damage = damage, s.box = box;
    return s;
}

} // namespace

TEST(long_ebb_cockpit, a_blow_on_the_tug_is_seen_from_a_craft_that_looks_back_at_it) {
    SKIP_WITHOUT_LARGE_FILES();
    using weapon = games::combat::strike::weapon;
    using result = games::combat::strike::result;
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
    EXPECT_NE(hull.pixels, none.pixels) << "a blow on the tug's hull is seen";
    EXPECT_NE(shield.pixels, none.pixels) << "a blow on the tug's shield is seen";
}

// ---- the cabin's windows ---------------------------------------------------------------------

namespace {

/// The colour of a lamp's middle in the picture shown: the colour it is painted.
rgb lamp_colour(const content::image& picture, const json& lamp) {
    const auto& a = lamp.at("area");
    return at(picture, 2 * (a.at("x").get<int>() + a.at("w").get<int>() / 2),
              2 * (a.at("y").get<int>() + a.at("h").get<int>() / 2));
}

} // namespace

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

} // namespace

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
    for (const std::string key_name : {"key:d", "key:w", "key:r", "key:e"}) {
        // (The folder is named for the key without its colon, which no Windows file name may have.)
        const auto held = thrust_craft_with("starspeed_long_ebb_thr_maul_" + key_name.substr(4),
                                            maul, {key_name.c_str()}, 160);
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

TEST(long_ebb_cockpit, with_no_key_to_undock_a_held_ship_is_not_told_one) {
    using games::screens::undock_first_line;
    EXPECT_EQ(undock_first_line("Undock first. %s undocks.", "U"), "Undock first. U undocks.");
    EXPECT_EQ(undock_first_line("Undock first. %s undocks.", ""), "Undock first.");
    EXPECT_EQ(undock_first_line("%s undocks. Not while held.", ""), "Not while held.");
    EXPECT_EQ(undock_first_line("Press %s to undock.", ""), "Undock first.");
    EXPECT_EQ(undock_first_line("Held fast.", ""), "Held fast.");
}

} // namespace

TEST(long_ebb_cockpit,
     the_forward_word_fades_after_ten_seconds_and_comes_back_with_the_view_the_others_stay) {
    SKIP_WITHOUT_LARGE_FILES();
    cockpit_game game("starspeed_long_ebb_view_label_fade");
    ASSERT_TRUE(game.begin());
    auto* const fight = game.fight(2, 0, 4);
    ASSERT_NE(fight, nullptr);
    const places p;
    EXPECT_FALSE(p.layout.contains("view_label") &&
                 p.layout.at("view_label").contains("fore_fade_seconds"))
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
    // The key for the next window: the one ahead (the first press), FORE again, which goes after
    // its own ten seconds.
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

TEST(long_ebb_cockpit, nearing_the_arks_airlock_the_readout_and_its_lamps_guide_the_tug_in) {
    SKIP_WITHOUT_LARGE_FILES();
    namespace wide = games::combat::wide;
    cockpit_game game("starspeed_long_ebb_dock_readout", bodies::live);
    ASSERT_TRUE(game.begin());
    auto* const cockpit =
        dynamic_cast<games::screens::wide_combat_screen*>(open_cockpit(game, "harbour"));
    ASSERT_NE(cockpit, nullptr);
    game.walk->run_ticks(700); // (the way in)
    auto& world = wide_world_of(*cockpit);
    int ark = -1;
    for (int i = 0; i < world.count && ark < 0; ++i)
        if (world.dock_place_of(i))
            ark = i;
    ASSERT_GE(ark, 0);
    // The tug `back` units short of the airlock's mark, `left` of it and `low` under it, turned
    // `turned` away from the way it asks, and still.
    const auto put = [&](int back, int left, int low, int turned) {
        const auto place = *world.dock_place_of(ark);
        auto& tug = world.bodies[0];
        const auto along = [&](std::size_t column, int units) {
            return std::int64_t{place.facing[column]} * units * 256 >> 30;
        };
        const auto at = [&](std::int64_t mark, std::size_t row) {
            return static_cast<std::int32_t>(mark - along(row + 1, back) - along(row, left) -
                                             along(row + 2, low));
        };
        tug.at = tug.previous = {at(place.at.x, 0), at(place.at.y, 3), at(place.at.z, 6)};
        tug.set_facing(wide::multiply(
            place.facing, wide::from_angles(static_cast<wide::angle>(turned) << 16, 0, 0)));
        tug.drift = {}, tug.speed = 0, tug.spin = {};
    };
    // (The lit lamp's colour, about the foot of the window where the layout puts the readout.)
    const auto lamps = [&] {
        const places p;
        return count_of(game.walk->picture(), 300, 262, 360, 76, p.entry(212));
    };
    put(3000, 0, 0, 0); // (past the guide)
    game.walk->run_ticks(4);
    EXPECT_FALSE(world.read_port());
    const int without = lamps();

    // Coming within the guide changes no view: the pilot picks the approach's by the key.
    put(2200, 300, 90, 3000);
    game.walk->run_ticks(60);
    EXPECT_LT(cockpit->cinematic_shown(), 0) << "the cockpit stays";
    ASSERT_TRUE(press(*game.walk, "key:f2"));
    game.walk->run_ticks(60);
    const int approach = cockpit->cinematic_shown();
    ASSERT_GE(approach, 0);
    put(2200, 300, 90, 3000);
    game.walk->run_ticks(4);
    shoot_full(game.walk->picture(), "approach_far.png");
    put(600, 80, 30, 1000);
    game.walk->run_ticks(60);
    put(600, 80, 30, 1000);
    game.walk->run_ticks(4);
    EXPECT_EQ(cockpit->cinematic_shown(), approach);
    shoot_full(game.walk->picture(), "approach_near.png");
    cockpit->end_cinematic(); // (the readout in the cockpit, from here)

    put(1200, 200, 60, 5000);
    game.walk->run_ticks(4);
    ASSERT_TRUE(world.read_port());
    EXPECT_FALSE(world.read_port()->lined_up);
    shoot_full(game.walk->picture(), "readout_far.png");

    put(300, 40, 20, 1000);
    game.walk->run_ticks(4);
    ASSERT_TRUE(world.read_port());
    EXPECT_TRUE(world.read_port()->lined_up);
    EXPECT_FALSE(world.read_port()->in_position);
    EXPECT_GT(lamps(), without) << "the angle's and the speed's lamps are lit";
    shoot_full(game.walk->picture(), "readout_near.png");

    ASSERT_TRUE(press(*game.walk, "key:f2"));
    game.walk->run_ticks(40);
    put(300, 40, 20, 1000);
    game.walk->run_ticks(4);
    ASSERT_GE(cockpit->cinematic_shown(), 0);
    shoot_full(game.walk->picture(), "readout_cinematic.png");
    cockpit->end_cinematic();

    put(30, 10, 5, 0); // (within every term: held after its second)
    game.walk->run_ticks(4);
    ASSERT_TRUE(world.read_port());
    EXPECT_TRUE(world.read_port()->in_position && world.read_port()->lined_up &&
                world.read_port()->slow_enough);
    shoot_full(game.walk->picture(), "readout_all_lit.png");
    game.walk->run_ticks(300);
    ASSERT_TRUE(world.clamped_to());
    EXPECT_FALSE(world.read_port());
    shoot_full(game.walk->picture(), "readout_gone_docked.png");

    // Let go, off and in again: the picked view goes on into the docking's, and ends.
    ASSERT_TRUE(press(*game.walk, "key:u"));
    game.walk->run_ticks(200);
    put(4000, 0, 0, 0);
    game.walk->run_ticks(20);
    put(600, 40, 20, 500);
    game.walk->run_ticks(60);
    ASSERT_LT(cockpit->cinematic_shown(), 0);
    ASSERT_TRUE(press(*game.walk, "key:f2"));
    game.walk->run_ticks(10);
    ASSERT_EQ(cockpit->cinematic_shown(), approach);
    put(20, 5, 3, 0);
    for (int tick = 0; tick < 300 && !world.clamped_to(); ++tick)
        game.walk->run_ticks(1);
    ASSERT_TRUE(world.clamped_to());
    game.walk->run_ticks(30);
    EXPECT_EQ(cockpit->cinematic_shot_event(), games::screens::cinematic_event::docked);
    shoot_full(game.walk->picture(), "approach_docked.png");
    game.walk->run_ticks(400);
    EXPECT_LT(cockpit->cinematic_shown(), 0) << "the console is back";
    shoot_full(game.walk->picture(), "approach_console_back.png");
}
