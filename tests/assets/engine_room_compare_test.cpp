// TEMPORARY: the engine room laid out by its record draws, hits and clicks exactly as the old code
// with its fixed places, over a sweep of every state the screen has. Removed with the old code.
#include "game_data.h"
#include "games/common/campaign/campaign.h"
#include "games/common/screens/engine_room.h"
#include "games/common/screens/engine_room_old.h"
#include "games/common/session.h"
#include "hyperspeed_pack.h"
#include "render/indexed_renderer.h"
#include "vfs/vfs.h"

#include <array>
#include <filesystem>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <vector>

using namespace starspeed;
namespace fs = std::filesystem;
namespace sc = starspeed::games::screens;

namespace {

/// How often each predicate came out true and false.
struct coverage {
    std::map<std::string, std::array<int, 2>> seen;
    void note(const std::string& name, bool value) { ++seen[name][value ? 1 : 0]; }
    void expect_both() const {
        for (const auto& [name, counts] : seen) {
            EXPECT_GT(counts[0], 0) << name << " never false";
            EXPECT_GT(counts[1], 0) << name << " never true";
        }
    }
};

std::vector<std::uint8_t> frame(const render::indexed_renderer& r) {
    const auto p = r.pixels(0);
    return {p.begin(), p.begin() + 64000};
}

void random_ship(games::combat::ship_systems& ship, std::mt19937& random) {
    for (int g = 0; g < games::combat::ship_systems::group_count; ++g)
        for (int s = 0; s < games::combat::ship_systems::group_size[static_cast<std::size_t>(g)];
             ++s) {
            ship.fitted_at(g, s) = static_cast<std::uint8_t>(random() % 5 == 0 ? 0 : random() % 4);
            ship.working_at(g, s) = static_cast<std::uint8_t>(random() % 2);
            ship.stamp_at(g, s) = static_cast<std::uint8_t>(random() % 3);
        }
    for (auto& f : ship.flash)
        f = static_cast<std::int16_t>(random() % 4 == 0 ? 1 : 0);
    for (auto& s : ship.spares)
        s = static_cast<std::int16_t>(random() % 3 == 0 ? 0 : random() % 3);
}

bool same_ship(const games::combat::ship_systems& a, const games::combat::ship_systems& b) {
    for (int g = 0; g < games::combat::ship_systems::group_count; ++g)
        for (int s = 0; s < games::combat::ship_systems::group_size[static_cast<std::size_t>(g)];
             ++s)
            if (a.fitted_at(g, s) != b.fitted_at(g, s) ||
                a.working_at(g, s) != b.working_at(g, s) || a.stamp_at(g, s) != b.stamp_at(g, s))
                return false;
    return a.spares == b.spares && a.kind_counts == b.kind_counts && a.flash == b.flash;
}

void compare(const char* marker, bool hyperspeed) {
    const auto dir = starspeed::test::find_game_dir(marker);
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with " << marker;
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir);
    ASSERT_TRUE(source);
    files.mount("game", std::move(*source));
    const auto saves =
        fs::temp_directory_path() / (std::string("starspeed_room_compare_") + (hyperspeed ? "2" : "1"));
    std::unique_ptr<starspeed::test::hyperspeed_pack> second;
    std::unique_ptr<games::common::campaign> first;
    games::common::campaign* engine = nullptr;
    const content::font* font = nullptr;
    if (hyperspeed) {
        auto game = starspeed::test::hyperspeed_pack::load(files, saves);
        ASSERT_TRUE(game) << game.error().message;
        second = std::move(*game);
        engine = second->engine();
        font = &second->font();
    } else {
        auto game = games::common::campaign::load(files, saves);
        ASSERT_TRUE(game) << game.error().message;
        first = std::move(*game);
        engine = first.get();
        font = &first->font();
    }
    ASSERT_NE(engine->engine_room_assets(), nullptr);
    ASSERT_NE(engine->old_engine_room_assets(), nullptr);
    const auto room = std::make_shared<const sc::engine_room>(*engine->engine_room_assets());
    const auto old = std::make_shared<const sc::old_engine_room>(*engine->old_engine_room_assets());
    const auto& data = room->data();
    EXPECT_EQ(room->palette().colors, old->palette().colors);

    // Every point of the screen is the same target.
    for (int y = -2; y < 202; ++y)
        for (int x = -2; x < 322; ++x) {
            const auto a = room->at(x, y);
            const auto b = old->at(x, y);
            ASSERT_EQ(static_cast<int>(a.what), static_cast<int>(b.what)) << x << "," << y;
            ASSERT_EQ(a.group, b.group);
            ASSERT_EQ(a.slot, b.slot);
            ASSERT_EQ(a.column, b.column);
        }
    for (int f = -1; f < 9; ++f)
        EXPECT_EQ(room->flash_slot(f), sc::old_engine_room::flash_slot(f));

    // Points worth the pointer's while: each pick, column and zone, and the rest at random.
    std::vector<std::pair<int, int>> spots;
    for (const auto& group : data.picks)
        for (const auto& p : group)
            spots.emplace_back((p.area.x0 + p.area.x1) / 2, (p.area.y0 + p.area.y1) / 2);
    for (const auto& c : data.columns)
        if (c.area)
            spots.emplace_back((c.area->x0 + c.area->x1) / 2, (c.area->y0 + c.area->y1) / 2);
    for (const auto& z : data.zones)
        spots.emplace_back((z.area.x0 + z.area.x1) / 2, (z.area.y0 + z.area.y1) / 2);

    coverage seen;
    int frames = 0;
    for (std::uint32_t seed = 1; seed <= 60; ++seed) {
        std::mt19937 random(seed);
        games::combat::ship_systems ship_a, ship_b;
        random_ship(ship_a, random);
        ship_b = ship_a;
        auto an = room->start();
        auto bn = old->start();
        for (std::size_t i = 0; i < an.flash.size(); ++i)
            an.flash[i] = bn.flash[i] = ship_a.flash[i];
        sc::engine_room::sources from_a{};
        sc::old_engine_room::sources from_b{};
        room->turn_spares(ship_a, an);
        old->turn_spares(ship_b, bn);
        for (int t = 0; t < 45; ++t) {
            const auto [x, y] = random() % 2 ? spots[random() % spots.size()]
                                             : std::pair{static_cast<int>(random() % 330) - 5,
                                                         static_cast<int>(random() % 210) - 5};
            // What the frame's predicates are.
            for (const auto& s : data.board) {
                const int kind = ship_a.fitted_at(s.group, s.slot);
                const bool present = s.only_one ? kind == 1 : kind != 0;
                seen.note("present", present);
                if (!present && s.flash >= 0) {
                    seen.note("flash lit", an.flash[static_cast<std::size_t>(s.flash)] != 0);
                    if (an.flash[static_cast<std::size_t>(s.flash)] == 0)
                        seen.note("flash hit", ship_a.stamp_at(s.group, s.slot) != 0);
                }
                if (!present && s.flash < 0)
                    seen.note("ghost",
                              ship_a.stamp_at(s.group, s.slot) != 0 &&
                                  (s.how != games::screens::engine_room_layout::style::kinds ||
                                   kind == 0));
                if (present) {
                    seen.note("fixed", s.how == games::screens::engine_room_layout::style::fixed);
                    seen.note("animated",
                              s.how == games::screens::engine_room_layout::style::animated);
                    seen.note("standing", s.checked && ship_a.working_at(s.group, s.slot) == 0);
                    if (s.how == games::screens::engine_room_layout::style::kinds)
                        seen.note("kind 3", kind == 3);
                }
                seen.note("ruled", s.rule.has_value());
            }
            seen.note("a light lit", an.lights < static_cast<int>(data.lights.lit.size()));
            for (int c = 0; c < sc::engine_room::spare_columns; ++c)
                seen.note("spare shown", ship_a.spares[static_cast<std::size_t>(
                                             c + an.row[static_cast<std::size_t>(c)] * 11)] != 0);
            const auto target = room->at(x, y);
            seen.note("on a slot", target.what == sc::engine_room::target::kind::slot);
            seen.note("on spares", target.what == sc::engine_room::target::kind::spares);
            if (target.what == sc::engine_room::target::kind::spares) {
                const auto& column = data.columns[static_cast<std::size_t>(target.column)];
                seen.note("follows its row", column.follows_row);
                seen.note("tiers", column.tiers.size() > 1);
                seen.note("one of them",
                          ship_a.spares[static_cast<std::size_t>(target.column)] == 1);
            }
            if (target.what == sc::engine_room::target::kind::none) {
                bool named = false;
                for (const auto& z : data.zones)
                    named = named ||
                            (x >= z.area.x0 && y >= z.area.y0 && x <= z.area.x1 && y <= z.area.y1);
                seen.note("named", named);
            }
            render::indexed_renderer ra, rb;
            ra.set_palette(0, room->palette().colors);
            rb.set_palette(0, old->palette().colors);
            room->draw(ra, ship_a, an, x, y);
            old->draw(rb, ship_b, bn, x, y);
            ASSERT_EQ(frame(ra), frame(rb))
                << "seed " << seed << " frame " << t << " at " << x << "," << y;
            ++frames;
            ASSERT_EQ(an.lights, bn.lights);
            for (std::size_t i = 0; i < an.position.size(); ++i)
                ASSERT_EQ(an.position[i] + 3, bn.position[i]) << i;
            if (random() % 3 == 0) {
                room->turn_spares(ship_a, an);
                old->turn_spares(ship_b, bn);
                const auto rows = an.row;
                const auto ship_before = ship_a;
                const auto sound_a = room->click(ship_a, an, from_a, x, y);
                const auto sound_b = old->click(ship_b, bn, from_b, x, y);
                ASSERT_EQ(sound_a, sound_b);
                ASSERT_TRUE(same_ship(ship_a, ship_b));
                ASSERT_EQ(an.row, bn.row);
                ASSERT_EQ(from_a, from_b);
                if (target.what == sc::engine_room::target::kind::slot) {
                    seen.note("taken off", ship_before.fitted_at(target.group, target.slot) != 0);
                    seen.note("refused", sound_a == games::cues::refused);
                    seen.note("fitted", sound_a == games::cues::confirm &&
                                            ship_before.fitted_at(target.group, target.slot) == 0);
                    seen.note("silent", sound_a.empty());
                }
                if (target.what == sc::engine_room::target::kind::spares)
                    seen.note("turned", rows != an.row);
                room->turn_spares(ship_a, an);
                old->turn_spares(ship_b, bn);
            }
        }
    }
    EXPECT_GT(frames, 2000);
    seen.expect_both();

    // The screens: keys, the pointer and clicks through a session, frame by frame.
    for (std::uint32_t seed = 1; seed <= 4; ++seed) {
        std::mt19937 random(seed);
        games::combat::ship_systems ship_a;
        random_ship(ship_a, random);
        auto ship_b = ship_a;
        games::session sa(*font, games::ui::default_bindings());
        games::session sb(*font, games::ui::default_bindings());
        bool left_a = false, left_b = false;
        sa.screens().push(
            std::make_unique<sc::engine_room_screen>(room, ship_a, [&] { left_a = true; }));
        sb.screens().push(
            std::make_unique<sc::old_engine_room_screen>(old, ship_b, [&] { left_b = true; }));
        static const std::array<const char*, 5> keys{"key:left", "key:right", "key:up", "key:down",
                                                     "key:return"};
        for (int t = 0; t < 400; ++t) {
            const auto both = [&](const input::input_event& e) {
                sa.feed(e);
                sb.feed(e);
            };
            const auto roll = random() % 10;
            if (roll < 6) {
                const char* key = keys[random() % keys.size()];
                both({input::input_event::kind::button, key, true, 0, 0});
                ASSERT_TRUE(sa.tick());
                ASSERT_TRUE(sb.tick());
                both({input::input_event::kind::button, key, false, 0, 0});
            } else if (roll < 8) {
                both({input::input_event::kind::pointer, "", false,
                      static_cast<int>(random() % 320), static_cast<int>(random() % 200)});
                ASSERT_TRUE(sa.tick());
                ASSERT_TRUE(sb.tick());
            } else {
                both({input::input_event::kind::button, "mouse:left", true, 0, 0});
                ASSERT_TRUE(sa.tick());
                ASSERT_TRUE(sb.tick());
                both({input::input_event::kind::button, "mouse:left", false, 0, 0});
            }
            const auto& fa = sa.draw();
            const auto& fb = sb.draw();
            ASSERT_EQ(fa.pixels, fb.pixels) << "screen seed " << seed << " tick " << t;
            ASSERT_TRUE(same_ship(ship_a, ship_b));
        }
        const input::input_event back{input::input_event::kind::button, "key:escape", true, 0, 0};
        sa.feed(back);
        sb.feed(back);
        sa.tick();
        sb.tick();
        EXPECT_TRUE(left_a);
        EXPECT_EQ(left_a, left_b);
    }
}

} // namespace

TEST(engine_room_compare, the_first_games_room_is_drawn_and_hit_as_before) {
    compare("lightspd.exe", false);
}
TEST(engine_room_compare, the_second_games_room_is_drawn_and_hit_as_before) {
    compare("HYPER.EXE", true);
}
