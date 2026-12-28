// The Long Ebb's engine room with a kind of part for every socket (rules/ship.json): the sockets
// and the new tug's fitting, what the lance, the power and the eyes give by their parts, the
// turret's barrels, a game saved when sockets took either of two kinds, the practice stock, and the
// tug at its best speed against a ship in its way.
#include "games/common/combat/ship_model.h"
#include "games/common/combat/ship_shape.h"
#include "games/common/screens/screens.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <sstream>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;
using games::combat::declared_ship;
using nlohmann::json;

constexpr std::size_t drive = 0, lance = 1, screens_bay = 2, power = 3, eyes = 4;

using bay_ids = std::vector<std::string>;

/// The id fitted in each socket of a bay ("" for none).
bay_ids fitted(const declared_ship& ship, std::size_t bay) {
    bay_ids out;
    for (const auto& socket : ship.bays[bay])
        out.push_back(socket.part < 0
                          ? std::string()
                          : ship.layout->item_ids[static_cast<std::size_t>(socket.part)]);
    return out;
}

TEST(long_ebb_sockets, every_socket_takes_one_kind_of_part_in_the_agreed_places) {
    SKIP_WITHOUT_LARGE_FILES();
    long_ebb_run run(fresh_dir("starspeed_long_ebb_sockets_places"));
    ASSERT_TRUE(run.start());
    const auto& data = run.host->data();
    const auto& layout = *data.ship_layout;
    const std::vector<bay_ids> expected{
        {"spin_coil", "thrust_bell", "spin_coil", "thrust_bell", "spin_coil", "thrust_bell",
         "spin_coil", "thrust_bell"},
        {"lance_emitter", "lance_emitter", "lance_emitter", "lance_lens", "lance_lens",
         "lance_lens"},
        {"fore_screen", "aft_screen", "fore_screen", "aft_screen", "fore_screen", "aft_screen"},
        {"cell_stack", "cell_stack", "cell_stack", "cell_stack"},
        // (A diamond: the top, the right, the bottom, the left.)
        {"range_eye", "gun_mind", "star_compass", "wing_mind"}};
    ASSERT_EQ(layout.bays.size(), expected.size());
    for (std::size_t b = 0; b < expected.size(); ++b) {
        ASSERT_EQ(layout.bays[b].sockets.size(), expected[b].size()) << b;
        for (std::size_t s = 0; s < expected[b].size(); ++s) {
            const auto& takes = layout.bays[b].sockets[s].takes;
            ASSERT_FALSE(takes.empty()) << b << " " << s;
            EXPECT_EQ(layout.item_ids[static_cast<std::size_t>(takes[0])], expected[b][s]);
            // (Only a part added since may go there too, never one of another socket.)
            for (std::size_t k = 1; k < takes.size(); ++k) {
                const auto& other = layout.item_ids[static_cast<std::size_t>(takes[k])];
                EXPECT_TRUE(data.items->at(data.items->find(other)).added_later) << other;
                for (const auto& bay : expected)
                    EXPECT_EQ(std::ranges::find(bay, other), bay.end()) << other;
            }
        }
    }
    EXPECT_EQ(data.items->at(data.items->find("gun_mind")).name, "Gunner");
    EXPECT_EQ(data.items->at(data.items->find("wing_mind")).name, "Wingman");
}

TEST(long_ebb_sockets, a_new_tug_has_its_parts_and_a_second_clock_and_eye_loose) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_sockets_new");
    ASSERT_TRUE(game.begin());
    const auto& ship = *game.view().player_model().declared();
    EXPECT_EQ(fitted(ship, drive), (bay_ids{"spin_coil", "thrust_bell", "spin_coil", "thrust_bell",
                                            "spin_coil", "thrust_bell", "", ""}));
    EXPECT_EQ(fitted(ship, lance),
              (bay_ids{"lance_emitter", "lance_emitter", "", "lance_lens", "lance_lens", ""}));
    EXPECT_EQ(fitted(ship, screens_bay),
              (bay_ids{"fore_screen", "aft_screen", "fore_screen", "aft_screen", "", ""}));
    EXPECT_EQ(fitted(ship, power), (bay_ids{"cell_stack", "cell_stack", "", ""}));
    EXPECT_EQ(fitted(ship, eyes), (bay_ids{"range_eye", "", "star_compass", ""}));
    EXPECT_EQ(game.held("star_compass"), 1);
    EXPECT_EQ(game.held("range_eye"), 1);
    EXPECT_EQ(game.held("lance_emitter"), 0);
    EXPECT_EQ(game.held("cell_stack"), 0);
    EXPECT_EQ(game.held("wing_mind"), 0);
    // The turret has its four barrels, the first two sockets of each kind of the lance's.
    const auto barrels = game.view().player_model().turret();
    for (const auto& barrel : barrels.barrels)
        EXPECT_TRUE(barrel.present);
}

TEST(long_ebb_sockets, the_lance_the_power_and_the_eyes_give_by_their_parts) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_sockets_numbers");
    ASSERT_TRUE(game.begin());
    auto& model = game.view().player_model();
    auto& ship = *model.declared();
    const auto fresh = ship;
    /// The bay with the first `count` of the sockets that take `id` filled, its others empty.
    const auto with = [&](std::size_t bay, const char* id, int count) {
        ship = fresh;
        const int item = game.item(id);
        for (std::size_t s = 0; s < ship.bays[bay].size(); ++s) {
            const auto& takes = ship.layout->bays[bay].sockets[s].takes;
            if (takes[0] == item)
                ship.bays[bay][s].part = count-- > 0 ? item : -1;
        }
        ship.refresh();
    };
    const std::array<int, 4> waits{60, 42, 24, 20};
    for (int n = 0; n <= 3; ++n) {
        with(lance, "lance_emitter", n);
        EXPECT_EQ(model.main_gun_delay(), waits[static_cast<std::size_t>(n)]) << n << " emitters";
    }
    for (int n = 0; n <= 4; ++n) {
        with(power, "cell_stack", n);
        EXPECT_EQ(model.power_capacity(), 36 * n) << n << " stacks";
        EXPECT_EQ(model.power_capacity() * 125 / 100, 45 * n) << n << " stacks: top speed";
    }
    with(eyes, "range_eye", 0);
    EXPECT_EQ(model.radar_reach(), 100);
    with(eyes, "range_eye", 1);
    EXPECT_EQ(model.radar_reach(), 150);
    // A barrel is a socket: the lance's first, second, fourth and fifth.
    for (std::size_t s = 0; s < 6; ++s) {
        ship = fresh;
        for (std::size_t other = 0; other < 6; ++other) {
            const int part = ship.layout->bays[lance].sockets[other].takes[0];
            ship.bays[lance][other].part = other == s ? -1 : part;
        }
        ship.refresh();
        const auto turret = model.turret();
        int barrels = 0;
        for (const auto& barrel : turret.barrels)
            barrels += barrel.present;
        EXPECT_EQ(barrels, s == 2 || s == 5 ? 4 : 3) << "socket " << s << " empty";
    }
    ship = fresh;
}

/// A saved game's text, changed by `change`, written back and loaded.
template <class Change>
core::result<void> load_changed(play& game, const std::filesystem::path& file, Change&& change) {
    std::ostringstream text;
    text << std::ifstream(file).rdbuf();
    auto doc = json::parse(text.str());
    change(doc);
    std::ofstream(file) << doc.dump(1);
    const auto loaded = game.run.game->load_from(file);
    if (!loaded)
        return std::unexpected(loaded.error());
    return {};
}

/// The parts of the game that hold the tug's loose things.
json& cargo_of(json& doc) {
    for (auto& entity : doc.at("entities"))
        for (auto& [key, value] : entity.items()) {
            if (key == "ship_cargo")
                return value;
            if (value.is_object() && value.contains("ship_cargo"))
                return value.at("ship_cargo");
        }
    throw std::runtime_error("the save has no cargo");
}

/// A save as it was while a socket took either of two kinds and the list had no minds, with the
/// ship fitted as given and nothing of the new items anywhere.
void as_it_was(json& doc, const std::vector<std::vector<json>>& old_fitting) {
    const std::map<std::string, std::vector<std::string>> takes{
        {"drive", {"spin_coil", "thrust_bell"}},
        {"lance", {"lance_emitter", "lance_lens"}},
        {"screens", {"fore_screen", "aft_screen"}},
        {"power", {"cell_stack"}},
        {"eyes", {"star_compass", "range_eye"}}};
    for (auto& [bay, sockets] : doc.at("description").at("ship").at("bays").items())
        for (auto& socket : sockets)
            socket = takes.at(bay);
    for (const char* mind : {"gun_mind", "wing_mind"}) {
        doc.at("description").at("items").erase(mind);
        cargo_of(doc).at("components").erase(mind);
        if (doc.contains("prices"))
            for (auto& row : doc.at("prices"))
                for (const char* side : {"sells", "buys"})
                    row.at(side).erase(mind);
    }
    doc.at("ship").at("declared").at("fitted") = old_fitting;
    for (const char* loose : {"star_compass", "range_eye"})
        cargo_of(doc).at("components")[loose] = 0;
    doc.at("ship").at("declared").at("spares").erase("star_compass");
    doc.at("ship").at("declared").at("spares").erase("range_eye");
}

/// How many of the item the tug has, fitted and loose.
long long owned(play& game, const char* id) {
    const auto& ship = *game.view().player_model().declared();
    long long n = game.held(id);
    for (std::size_t b = 0; b < ship.bays.size(); ++b)
        for (const auto& part : fitted(ship, b))
            n += part == id;
    return n;
}

TEST(long_ebb_sockets, a_game_saved_with_the_old_sockets_loads_with_its_parts_where_they_go_now) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_sockets_old_save");
    ASSERT_TRUE(game.begin());
    const auto file = game.run.game->save_file_named("old_sockets");
    ASSERT_TRUE(game.run.game->save_to(file));
    const json none = nullptr;
    // The new tug of the old program.
    const auto loaded = load_changed(game, file, [&](json& doc) {
        as_it_was(doc, {{"spin_coil", "thrust_bell", "spin_coil", "thrust_bell", "spin_coil",
                         "thrust_bell", none, none},
                        {"lance_emitter", "lance_emitter", "lance_emitter", "lance_lens",
                         "lance_lens", none},
                        {"fore_screen", "aft_screen", "fore_screen", "aft_screen", none, none},
                        {"cell_stack", "cell_stack", "cell_stack", none},
                        {"star_compass", "range_eye", "star_compass", "range_eye"}});
    });
    ASSERT_TRUE(loaded) << loaded.error().message;
    const auto& ship = *game.view().player_model().declared();
    EXPECT_EQ(fitted(ship, eyes), (bay_ids{"range_eye", "", "star_compass", ""}));
    EXPECT_EQ(game.held("star_compass"), 1);
    EXPECT_EQ(game.held("range_eye"), 1);
    // (Three emitters and three stacks are in right sockets and stay.)
    EXPECT_EQ(fitted(ship, lance), (bay_ids{"lance_emitter", "lance_emitter", "lance_emitter",
                                            "lance_lens", "lance_lens", ""}));
    EXPECT_EQ(fitted(ship, power), (bay_ids{"cell_stack", "cell_stack", "cell_stack", ""}));
    // (The tug is at Harbour, which sends a Gunner to one with none aboard.)
    EXPECT_EQ(game.held("gun_mind"), 1);
    std::filesystem::remove(file);
}

TEST(long_ebb_sockets, a_part_in_a_wrong_socket_moves_to_a_right_one_or_is_held_and_none_is_lost) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_sockets_moved");
    ASSERT_TRUE(game.begin());
    const auto file = game.run.game->save_file_named("mixed");
    ASSERT_TRUE(game.run.game->save_to(file));
    const json none = nullptr;
    const auto loaded = load_changed(game, file, [&](json& doc) {
        as_it_was(
            doc, {// every coil and bell the wrong way round
                  {"thrust_bell", "spin_coil", "thrust_bell", "spin_coil", "thrust_bell",
                   "spin_coil", none, none},
                  // four lenses and two emitters: one lens more than the lance now takes
                  {"lance_lens", "lance_lens", "lance_lens", "lance_lens", "lance_emitter",
                   "lance_emitter"},
                  // five fore screens: two more than the room takes
                  {"fore_screen", "fore_screen", "fore_screen", "fore_screen", "fore_screen", none},
                  {"cell_stack", "cell_stack", "cell_stack", "cell_stack"},
                  {"range_eye", none, none, none}});
        // A broken range eye in a socket that is now the Gunner's.
        auto& saved = doc.at("ship").at("declared");
        saved.at("hit")[4][1] = 1;
        saved["lost"] = std::vector<std::vector<json>>{std::vector<json>(8, none),
                                                       std::vector<json>(6, none),
                                                       std::vector<json>(6, none),
                                                       std::vector<json>(4, none),
                                                       {none, "range_eye", none, none}};
    });
    ASSERT_TRUE(loaded) << loaded.error().message;
    const auto& ship = *game.view().player_model().declared();
    EXPECT_EQ(fitted(ship, drive), (bay_ids{"spin_coil", "thrust_bell", "spin_coil", "thrust_bell",
                                            "spin_coil", "thrust_bell", "", ""}));
    EXPECT_EQ(fitted(ship, lance), (bay_ids{"lance_emitter", "lance_emitter", "", "lance_lens",
                                            "lance_lens", "lance_lens"}));
    EXPECT_EQ(fitted(ship, screens_bay),
              (bay_ids{"fore_screen", "", "fore_screen", "", "fore_screen", ""}));
    EXPECT_EQ(game.held("lance_lens"), 1);
    EXPECT_EQ(game.held("fore_screen"), 2);
    EXPECT_EQ(owned(game, "lance_lens"), 4);
    EXPECT_EQ(owned(game, "lance_emitter"), 2);
    EXPECT_EQ(owned(game, "fore_screen"), 5);
    EXPECT_EQ(owned(game, "spin_coil"), 3);
    EXPECT_EQ(owned(game, "thrust_bell"), 3);
    EXPECT_EQ(owned(game, "range_eye"), 1);
    EXPECT_EQ(fitted(ship, eyes), (bay_ids{"range_eye", "", "", ""}));
    EXPECT_FALSE(ship.bays[eyes][1].hit) << "a broken eye's mark means nothing on the Gunner's";
    // What the room holds is the hold's: opened and left, nothing is made or lost.
    auto room = game.run.game->make_named("engine_room", {});
    ASSERT_TRUE(room);
    game.run.session->screens().push(std::move(room));
    game.walk->run_ticks(4);
    press(*game.walk, "key:escape");
    game.walk->run_ticks(6);
    EXPECT_EQ(owned(game, "lance_lens"), 4);
    EXPECT_EQ(owned(game, "fore_screen"), 5);
    // And it saves and loads again as it now is.
    ASSERT_TRUE(game.run.game->save_to(file));
    const auto again = game.run.game->load_from(file);
    ASSERT_TRUE(again) << again.error().message;
    EXPECT_EQ(owned(game, "lance_lens"), 4);
    std::filesystem::remove(file);
}

TEST(long_ebb_sockets, the_practice_tug_has_spares_for_every_socket) {
    SKIP_WITHOUT_LARGE_FILES();
    long_ebb_run run(fresh_dir("starspeed_long_ebb_sockets_practice"));
    ASSERT_TRUE(run.start());
    const auto& data = run.host->data();
    auto ship = declared_ship::fresh(data.ship_layout);
    games::combat::stock_for_practice(ship, {});
    const auto spares = [&](const char* id) {
        return ship.spares[static_cast<std::size_t>(data.items->find(id))];
    };
    EXPECT_EQ(spares("spin_coil"), 4);
    EXPECT_EQ(spares("thrust_bell"), 4);
    EXPECT_EQ(spares("lance_emitter"), 3);
    EXPECT_EQ(spares("lance_lens"), 3);
    EXPECT_EQ(spares("fore_screen"), 3);
    EXPECT_EQ(spares("aft_screen"), 3);
    EXPECT_EQ(spares("cell_stack"), 4);
    EXPECT_EQ(spares("star_compass"), 1);
    EXPECT_EQ(spares("range_eye"), 1);
    EXPECT_EQ(spares("gun_mind"), 1);
    EXPECT_EQ(spares("wing_mind"), 1);
}

TEST(long_ebb_sockets, the_tug_at_its_best_speed_strikes_a_ship_in_its_way_and_does_not_pass_it) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_sockets_fast");
    at_a_pace_of_100(game.run);
    ASSERT_TRUE(game.begin());
    auto screen = game.run.game->make_combat(3, 0, false);
    auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
    ASSERT_NE(cockpit, nullptr);
    game.run.session->screens().push(std::move(screen));
    game.walk->run_ticks(4);
    // Four cell stacks and the fourth bell: 207.
    auto& tug = *const_cast<games::combat::ship_model&>(cockpit->ship_model()).declared();
    tug.bays[power][2].part = game.item("cell_stack");
    tug.bays[power][3].part = game.item("cell_stack");
    tug.bays[drive][7].part = game.item("thrust_bell");
    tug.refresh();
    auto& w = wide_world_of(*cockpit);
    std::vector<int> ships;
    for (int i = 2; i < w.count; ++i)
        if (w.bodies[static_cast<std::size_t>(i)].category == 5)
            ships.push_back(i);
    ASSERT_GE(ships.size(), 2u);
    for (std::size_t k = 0; k < ships.size(); ++k) {
        auto& b = w.bodies[static_cast<std::size_t>(ships[k])];
        put_body(w, ships[k], 900000 + 1000 * static_cast<int>(k), 900000, 0);
        b.speed = b.top_speed = b.want_speed = b.accel = b.turn_rate = 0;
    }
    game.walk->run_ticks(12);
    ASSERT_EQ(w.bodies[0].top_speed, 207);
    // Dead ahead of the tug, already at its best speed, and standing still.
    const int ahead = ships.front();
    put_body(w, 0, 0, 0, 0);
    turn_body(w, 0, 0, 0, 0);
    w.bodies[0].speed = w.bodies[0].want_speed = 207;
    put_body(w, ahead, 0, 4000, 0);
    ASSERT_TRUE(press(*game.walk, "key:+"));
    const auto before = w.bumps;
    int frames = 0;
    for (; frames < 600 && w.bumps == before; ++frames) {
        game.walk->run_ticks(4);
        ASSERT_LT(w.bodies[0].at.y, w.bodies[static_cast<std::size_t>(ahead)].at.y)
            << "the tug went past the ship's middle without meeting it";
    }
    EXPECT_GT(w.bumps, before);
    EXPECT_EQ(w.bumped_by, ahead);
}

} // namespace
