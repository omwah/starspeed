// A part and goods added to the game that have no pictures of their own: the engine room shows them
// with the plain picture among the spares, in a socket and knocked out, a game saved before they
// were added loads, and one saved with the part fitted has it again. EBB_SHOTS names a folder the
// pictures of the room are written to.
#include "formats/modern/png.h"
#include "games/common/screens/engine_room.h"
#include "games/common/screens/screens.h"
#include "games/long_ebb/tests/long_ebb_play.h"

#include <array>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

/// The game's files with a part "tide_coil", which the drive's seventh socket takes after its spin
/// coil, and the goods "lamp_salt": what the studio writes for them.
/// With `outlines` there is a part "plain_<outline>" more for each outline of the plain picture,
/// which every socket takes, and the coil is of the round one.
struct with_additions final : vfs::file_source {
    explicit with_additions(bool outlines = false)
        : pack_(std::move(*vfs::directory_source::open(game_dir))) {
        add_them(outlines);
    }
    bool exists(const std::string& path) const override { return pack_->exists(path); }
    core::result<vfs::bytes> read(const std::string& path) const override {
        return added_.exists(path) ? added_.read(path) : pack_->read(path);
    }
    std::vector<std::string> list() const override { return pack_->list(); }

private:
    void add_them(bool outlines);
    std::unique_ptr<vfs::directory_source> pack_;
    vfs::memory_source added_;
};

constexpr std::array outline_names{"round", "square", "octagon", "hexagon"};

void with_additions::add_them(bool outlines) {
    auto items = json_of("rules/items.json"), ship = json_of("rules/ship.json"),
         room = json_of("layouts/engine_room.json"), trade = json_of("layouts/trade.json");
    const auto add = [&](const char* id, const char* family, const char* kind, const char* name,
                         const char* line) {
        items["items"].push_back({{"id", id},
                                  {"family", family},
                                  {"kind", kind},
                                  {"name", name},
                                  {"added_later", true}});
        trade["items"]["pictures"].push_back(trade["items"]["unpictured"]);
        trade["words"]["items"].push_back(name);
        trade["words"]["about"].push_back(line);
    };
    add("tide_coil", "ship", "fitted", "Tide coil", "Tide coil: turns the tide.");
    add("lamp_salt", "cargo", "carried", "Lamp salt", "Lamp salt: burns blue.");
    ship["bays"][0]["sockets"][6]["takes"].push_back("tide_coil");
    room["columns"].push_back({{"tiers", {{{"one", "Tide coil"}, {"many", "Tide coils"}}}},
                               {"about", "Turns the tide."}});
    room["keepsakes"]["slots"].push_back({{"item", "lamp_salt"},
                                          {"glyph", "plain"},
                                          {"name", "Lamp salt"},
                                          {"about", "Burns blue."},
                                          {"count", true}});
    if (outlines) {
        items["items"][items["items"].size() - 2]["outline"] = "round";
        items["items"].back()["outline"] = "octagon";
        for (const std::string outline : outline_names) {
            const auto id = "plain_" + outline, name = "A " + outline + " part";
            add(id.c_str(), "ship", "fitted", name.c_str(), "It is plain.");
            items["items"].back()["outline"] = outline;
            room["columns"].push_back(
                {{"tiers", {{{"one", name}, {"many", name + "s"}}}}, {"about", "It is plain."}});
            for (auto& bay : ship["bays"])
                for (auto& socket : bay["sockets"])
                    socket["takes"].push_back(id);
        }
    }
    added_.add("rules/items.json", items.dump());
    added_.add("rules/ship.json", ship.dump());
    added_.add("layouts/engine_room.json", room.dump());
    added_.add("layouts/trade.json", trade.dump());
}

void keep(const content::image& image, const std::string& name) {
    const char* const folder = std::getenv("EBB_SHOTS");
    if (!folder)
        return;
    if (const auto png = formats::encode_png(image)) {
        std::ofstream out(std::filesystem::path(folder) / (name + ".png"), std::ios::binary);
        out.write(reinterpret_cast<const char*>(png->data()),
                  static_cast<std::streamsize>(png->size()));
    }
}

using box = std::array<int, 4>;

std::array<int, 2> middle(const box& at) {
    return {(at[0] + at[2]) / 2, (at[1] + at[3]) / 2};
}

void point_at(play& game, std::array<int, 2> at) {
    game.walk->feed({input::input_event::kind::pointer, {}, false, at[0], at[1]});
    game.walk->run_ticks(3);
}

/// Whether any pixel of the box is another in the two pictures.
bool differs(const content::image& a, const content::image& b, const box& at) {
    const auto bytes =
        a.pixels.size() / (static_cast<std::size_t>(a.width) * static_cast<std::size_t>(a.height));
    for (int y = at[1]; y <= at[3]; ++y)
        for (std::size_t i = static_cast<std::size_t>(y * a.width + at[0]) * bytes;
             i < static_cast<std::size_t>(y * a.width + at[2] + 1) * bytes; ++i)
            if (a.pixels[i] != b.pixels[i])
                return true;
    return false;
}

games::screens::engine_room_screen* open_room(play& game) {
    game.run.session->screens().push(game.run.game->make_named("engine_room", {}));
    point_at(game, {700, 500});
    point_at(game, {900, 10});
    return dynamic_cast<games::screens::engine_room_screen*>(game.run.session->screens().top());
}

TEST(long_ebb_added_part, a_part_and_goods_without_pictures_are_shown_and_old_games_load) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto saved = fresh_dir("starspeed_long_ebb_added_part_saves") / "before.json";
    std::filesystem::create_directories(saved.parent_path());
    {
        play before("starspeed_long_ebb_added_part_before");
        ASSERT_TRUE(before.begin());
        ASSERT_TRUE(before.run.game->save_to(saved));
    }
    play game("starspeed_long_ebb_added_part");
    game.run.files = {};
    game.run.files.mount("pack", std::make_unique<with_additions>());
    // (Another directory's name has the run read the pack's data from the files mounted.)
    game.run.dir_ += "/.";
    ASSERT_TRUE(game.begin());
    { // (The screen it goes on at is not kept: a cockpit would have the ship in hand.)
        const auto old_game = game.run.game->load_from(saved);
        ASSERT_TRUE(old_game) << "a game from before the part: " << old_game.error().message;
    }
    const int coil = game.item("tide_coil"), salt = game.item("lamp_salt");
    ASSERT_GE(coil, 0);
    EXPECT_EQ(game.held("tide_coil"), 0);
    auto& goods = game.run.game->world().get<games::trade::ship_cargo>(game.player()).goods;
    for (int i = 0; i < static_cast<int>(game.run.host->data().items->size());
         ++i) // (alone in the hold, so that the socket is given it)
        if (const int held = goods.count(i); held > 0)
            goods.add(i, -held);
    auto* screen = open_room(game);
    ASSERT_NE(screen, nullptr);
    const auto bare = game.walk->picture();
    game.run.session->screens().pop();
    goods.add(coil, 2);
    goods.add(salt, 3);

    screen = open_room(game);
    ASSERT_NE(screen, nullptr);
    const auto record = json_of("layouts/engine_room.json");
    const auto cells = record.at("rack").at("cells").get<std::vector<box>>();
    const auto socket = record.at("picks").at(0).at(6).at("area").get<box>();
    const auto spares = game.walk->picture();
    EXPECT_TRUE(differs(bare, spares, cells[0]));
    EXPECT_TRUE(differs(bare, spares, cells[1]));
    // (The fuel, which stood alone, is moved down between them; under the three is nothing.)
    EXPECT_TRUE(differs(bare, spares, cells[2]));
    EXPECT_FALSE(differs(bare, spares, cells[3]));
    EXPECT_FALSE(differs(bare, spares, socket));
    point_at(game, middle(cells[0]));
    keep(game.walk->picture(), "added_part_spare");
    point_at(game, middle(socket));
    keep(game.walk->picture(), "added_part_empty_socket");
    // A click in the empty socket fits it.
    game.walk->feed(key("mouse:left", true));
    game.walk->run_ticks(1);
    game.walk->feed(key("mouse:left", false));
    game.walk->run_ticks(3);
    auto* const ship = game.view().player_model().declared();
    ASSERT_NE(ship, nullptr);
    ASSERT_EQ(ship->bays[0][6].part, coil);
    keep(game.walk->picture(), "added_part_fitted_pointed_at");
    point_at(game, {900, 10});
    const auto fitted = game.walk->picture();
    keep(fitted, "added_part_fitted");
    EXPECT_TRUE(differs(spares, fitted, socket));
    // Saved and loaded, it is there still.
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    game.walk->run_ticks(3);
    const auto after = saved.parent_path() / "after.json";
    ASSERT_TRUE(game.run.game->save_to(after));
    ASSERT_TRUE(game.run.game->load_from(after));
    screen = open_room(game);
    ASSERT_NE(screen, nullptr);
    EXPECT_FALSE(differs(fitted, game.walk->picture(), socket));
    // Knocked out, its wreck is neither the part nor the empty socket.
    auto& hit = game.view().player_model().declared()->bays[0][6];
    EXPECT_EQ(hit.part, coil);
    hit.part = -1, hit.hit = true, hit.lost = static_cast<std::int8_t>(coil);
    game.walk->run_ticks(3);
    const auto broken = game.walk->picture();
    keep(broken, "added_part_knocked_out");
    EXPECT_TRUE(differs(fitted, broken, socket));
    EXPECT_TRUE(differs(spares, broken, socket));
}

/// The game with the additions and an empty hold.
std::unique_ptr<play> play_with_additions(const char* name, bool outlines) {
    auto game = std::make_unique<play>(name);
    game->run.files = {};
    game->run.files.mount("pack", std::make_unique<with_additions>(outlines));
    game->run.dir_ += "/.";
    if (!game->begin())
        return nullptr;
    auto& goods = game->run.game->world().get<games::trade::ship_cargo>(game->player()).goods;
    for (int i = 0; i < static_cast<int>(game->run.host->data().items->size()); ++i)
        if (const int held = goods.count(i); held > 0)
            goods.add(i, -held);
    return game;
}

void click_at(play& game, std::array<int, 2> at) {
    point_at(game, at);
    game.walk->feed(key("mouse:left", true));
    game.walk->run_ticks(1);
    game.walk->feed(key("mouse:left", false));
    game.walk->run_ticks(3);
}

TEST(long_ebb_added_part, it_is_fitted_with_a_spare_of_the_sockets_own_part_aboard) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto game = play_with_additions("starspeed_long_ebb_added_part_choice", false);
    ASSERT_TRUE(game);
    const int coil = game->item("tide_coil"), spin = game->item("spin_coil");
    auto& goods = game->run.game->world().get<games::trade::ship_cargo>(game->player()).goods;
    goods.add(coil, 1);
    goods.add(spin, 1);
    ASSERT_NE(open_room(*game), nullptr);
    const auto record = json_of("layouts/engine_room.json");
    const auto cells = record.at("rack").at("cells").get<std::vector<box>>();
    const auto socket = middle(record.at("picks").at(0).at(6).at("area").get<box>());
    auto* const ship = game->view().player_model().declared();
    ASSERT_NE(ship, nullptr);
    auto& holds = ship->bays[0][6];
    ASSERT_EQ(holds.part, -1);
    // Picked in the rack, where it stands after the spin coil, it goes in the socket.
    click_at(*game, middle(cells[1]));
    keep(game->walk->picture(), "chosen_in_the_rack");
    click_at(*game, socket);
    EXPECT_EQ(holds.part, coil);
    // Clicks alone go through what fits: out, the spin coil in, out, and the new one again.
    click_at(*game, socket);
    EXPECT_EQ(holds.part, -1);
    click_at(*game, socket);
    EXPECT_EQ(holds.part, spin);
    click_at(*game, socket);
    click_at(*game, socket);
    EXPECT_EQ(holds.part, coil);
}

TEST(long_ebb_added_part, every_outline_leaves_every_kind_of_socket_to_be_seen) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto game = play_with_additions("starspeed_long_ebb_added_part_outlines", true);
    ASSERT_TRUE(game);
    auto& goods = game->run.game->world().get<games::trade::ship_cargo>(game->player()).goods;
    for (const std::string outline : outline_names)
        goods.add(game->item(("plain_" + outline).c_str()), 1);
    ASSERT_NE(open_room(*game), nullptr);
    auto* const ship = game->view().player_model().declared();
    ASSERT_NE(ship, nullptr);
    for (auto& bay : ship->bays)
        for (auto& socket : bay)
            socket.part = -1, socket.hit = false, socket.lost = -1;
    game->walk->run_ticks(3);
    const auto empty = game->walk->picture();
    keep(empty, "outlines_empty");
    const auto each_socket = [&](auto&& change) {
        for (auto& bay : ship->bays)
            for (std::size_t s = 0; s < bay.size(); ++s)
                change(bay[s], game->item((std::string("plain_") + outline_names[s % 4]).c_str()));
        game->walk->run_ticks(3);
        return game->walk->picture();
    };
    const auto fitted = each_socket([](auto& socket, int part) { socket.part = part; });
    keep(fitted, "outlines_fitted");
    const auto broken = each_socket([](auto& socket, int part) {
        socket.part = -1, socket.hit = true, socket.lost = static_cast<std::int8_t>(part);
    });
    keep(broken, "outlines_knocked_out");
    // The well is 80 across and round in the drive: its corners are the socket's own.
    for (const auto& place : json_of("layouts/engine_room.json").at("board")) {
        const auto at = place.at("at").get<std::array<int, 2>>();
        const auto where = place.at("group").dump() + " " + place.at("slot").dump();
        const box whole{at[0], at[1], at[0] + 79, at[1] + 79};
        EXPECT_TRUE(differs(empty, fitted, whole)) << where;
        EXPECT_TRUE(differs(fitted, broken, whole)) << where;
        for (const int x : {0, 72})
            for (const int y : {0, 72}) {
                const box corner{at[0] + x, at[1] + y, at[0] + x + 7, at[1] + y + 7};
                EXPECT_FALSE(differs(empty, fitted, corner)) << where;
                EXPECT_FALSE(differs(empty, broken, corner)) << where;
            }
    }
}

} // namespace
