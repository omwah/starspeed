// The engine room shows everything the tug holds: a part in its socket, and whatever is loose in
// the one column of cells down the right (the rack): each kind held has a cell with its picture and
// how many, the spare parts first, filled from the top; when more kinds are held than there are
// cells the column scrolls. Pointing at a cell tells what is in it. The three loans the Warden asks
// for are also told of on the console, once, as the cockpit is next made. EBB_SHOTS names a folder
// the pictures of the room are written to.
#include "formats/modern/png.h"
#include "games/common/hooks/world_events.h"
#include "games/common/screens/engine_room.h"
#include "games/common/screens/screens.h"
#include "games/long_ebb/long_ebb_story.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "render/indexed_renderer.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <map>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;
namespace story = games::long_ebb::story;

const std::vector<std::string> loans{"tide_chart", "keel_weld", "wake_line"};
const std::vector<std::string> lenders{"vellid", "orrow", "sesh"};

/// Writes the picture as `name`.png into the folder EBB_SHOTS names, if it names one.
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

/// The record of the room, read from the game's file.
json room_record() {
    return json_of("layouts/engine_room.json");
}

using box = std::array<int, 4>;

/// Every kind the tug can hold, in the order the rack stands them: the nine parts and the plating
/// as the spares always stood, then everything else.
const std::vector<std::string> rack_order{
    "spin_coil",  "thrust_bell",  "lance_emitter", "lance_lens", "fore_screen", "aft_screen",
    "cell_stack", "star_compass", "range_eye",     "plating",    "gun_mind",    "wing_mind",
    "gnat",       "hornet",       "maul",          "scoop_pod",  "hail_buoy",   "seed_case",
    "fuel",       "tide_chart",   "keel_weld",     "wake_line",  "ballast_ice"};

/// The rack's cells, from the record.
std::vector<box> rack_cells() {
    return room_record().at("rack").at("cells").get<std::vector<box>>();
}

box up_arrow() {
    return room_record().at("rack").at("up").get<box>();
}

box down_arrow() {
    return room_record().at("rack").at("down").get<box>();
}

/// Everything left of the rack and over the tip's bed: the machines.
constexpr box machines{0, 0, 1783, 925};
/// The rack with its frame and arrows.
constexpr box whole_rack{1790, 90, 1915, 910};

/// Opens the engine room over what is on top and lets it draw; the pointer is put at the corner
/// of the screen, off every part.
const content::image& open_room(play& game) {
    auto room = game.run.game->make_named("engine_room", {});
    EXPECT_NE(room, nullptr);
    game.run.session->screens().push(std::move(room));
    game.walk->run_ticks(3);
    return game.walk->picture();
}

void close_room(play& game) {
    game.run.session->screens().pop();
    game.walk->run_ticks(3);
}

/// How many pixels of the box differ between two pictures.
int differing(const content::image& a, const content::image& b, box at_a, box at_b) {
    int count = 0;
    const auto bytes =
        a.pixels.size() / (static_cast<std::size_t>(a.width) * static_cast<std::size_t>(a.height));
    const auto offset = [&](const content::image& image, int x, int y) {
        return (static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width) +
                static_cast<std::size_t>(x)) *
               bytes;
    };
    for (int y = 0; y <= at_a[3] - at_a[1]; ++y)
        for (int x = 0; x <= at_a[2] - at_a[0]; ++x) {
            const auto from = offset(a, at_a[0] + x, at_a[1] + y);
            const auto to = offset(b, at_b[0] + x, at_b[1] + y);
            bool same = true;
            for (std::size_t k = 0; k < bytes; ++k)
                same = same && a.pixels[from + k] == b.pixels[to + k];
            count += same ? 0 : 1;
        }
    return count;
}

int differing(const content::image& a, const content::image& b, box at) {
    return differing(a, b, at, at);
}

/// What is inside a cell, clear of its edge (where a cell pointed at is outlined).
box inner(const box& cell) {
    return {cell[0] + 3, cell[1] + 3, cell[2] - 3, cell[3] - 3};
}

/// Holds as many of each item as `wanted` says (none of one it does not name), the fuel tank with
/// the rest.
void hold(play& game, const std::map<std::string, int>& wanted) {
    auto& cargo = game.run.game->world().get<games::trade::ship_cargo>(game.player());
    for (const auto& item : json_of("rules/items.json").at("items")) {
        const auto name = item.at("id").get<std::string>();
        const int number = game.item(name.c_str());
        const auto found = wanted.find(name);
        const int count = found == wanted.end() ? 0 : found->second;
        if (item.at("kind") == "tank")
            cargo.fuel = static_cast<decltype(cargo.fuel)>(count);
        else
            cargo.goods.add(number, count - cargo.goods.count(number));
    }
}

/// Holds `count` of the item and nothing of any other.
void hold_only(play& game, const std::string& id, int count) {
    hold(game, {{id, count}});
}

void hold_everything(play& game, int count) {
    std::map<std::string, int> all;
    for (const auto& id : rack_order)
        all[id] = count;
    hold(game, all);
}

/// The words the record tells of an item with, and how many places of the record show it.
struct told_of {
    std::string about;
    int places = 0;
};

/// The items of the record's rack in its order: the columns of spares that have a cell, then the
/// keepsakes.
std::vector<std::pair<std::string, std::string>> record_rack() {
    const auto record = room_record();
    std::vector<std::string> fitted;
    for (const auto& item : json_of("rules/items.json").at("items"))
        if (item.at("kind") == "fitted")
            fitted.push_back(item.at("id").get<std::string>());
    std::vector<std::pair<std::string, std::string>> out;
    const auto& columns = record.at("columns");
    for (std::size_t c = 0; c < columns.size() && c < fitted.size(); ++c)
        if (columns[c].contains("cells"))
            out.emplace_back(fitted[c], columns[c].at("about").get<std::string>());
    for (const auto& slot : record.at("keepsakes").at("slots"))
        out.emplace_back(slot.at("item").get<std::string>(), slot.at("about").get<std::string>());
    return out;
}

told_of place_of(const std::string& id) {
    told_of out;
    for (const auto& [item, about] : record_rack())
        if (item == id) {
            out.about = about;
            ++out.places;
        }
    return out;
}

std::array<int, 2> middle(const box& at) {
    return {(at[0] + at[2]) / 2, (at[1] + at[3]) / 2};
}

void point_at(play& game, std::array<int, 2> at) {
    game.walk->feed({input::input_event::kind::pointer, {}, false, at[0], at[1]});
    game.walk->run_ticks(3);
}

/// Puts the pointer off every part (the first place it is seen at is no movement).
void point_away(play& game) {
    point_at(game, {700, 500});
    point_at(game, {900, 10});
}

/// A press of the left button where the pointer is put.
void click_at(play& game, std::array<int, 2> at) {
    point_at(game, {at[0] + 1, at[1]});
    point_at(game, at);
    game.walk->feed(key("mouse:left", true));
    game.walk->run_ticks(1);
    game.walk->feed(key("mouse:left", false));
    game.walk->run_ticks(3);
}

/// One notch of the wheel.
void notch(play& game, const char* code) {
    game.walk->feed(key(code, true));
    game.walk->feed(key(code, false));
    game.walk->run_ticks(2);
}

/// The room opened with the rack wound down to what stands last in it (a new tug holds nearly as
/// much as the rack has cells), the pointer then off every part.
content::image open_room_at_end(play& game) {
    open_room(game);
    point_away(game); // (the first place a pointer is seen at is no movement)
    point_at(game, middle(rack_cells()[4]));
    for (int i = 0; i < 30; ++i)
        notch(game, "mouse:wheel_down");
    point_away(game);
    return game.walk->picture();
}

games::screens::engine_room_screen* room_on_top(play& game) {
    return dynamic_cast<games::screens::engine_room_screen*>(game.run.session->screens().top());
}

/// The inside of the rack's top cell with only `count` of each item held, for every item.
std::map<std::string, content::image> cells_alone(play& game, int count) {
    std::map<std::string, content::image> out;
    for (const auto& id : rack_order) {
        hold_only(game, id, count);
        out[id] = open_room(game);
        close_room(game);
    }
    return out;
}

/// That each of the rack's cells shows what `alone` has in the top cell for the item `scroll` and
/// its place down the order.
void expect_rack(const content::image& shown, const std::map<std::string, content::image>& alone,
                 const std::vector<std::string>& order, int scroll) {
    const auto cells = rack_cells();
    for (std::size_t k = 0; k < cells.size(); ++k) {
        const auto at = static_cast<std::size_t>(scroll) + k;
        if (at >= order.size())
            continue;
        EXPECT_EQ(differing(shown, alone.at(order[at]), inner(cells[k]), inner(cells[0])), 0)
            << "cell " << k << " has " << order[at] << " (scrolled " << scroll << ")";
    }
}

/// Every item but the last parts, added since without a picture of a spare: the room has no column
/// for them and does not show them.
std::vector<std::string> all_items() {
    std::vector<std::string> out;
    std::size_t parts = 0;
    const auto columns = room_record().at("columns").size();
    for (const auto& item : json_of("rules/items.json").at("items"))
        if (item.at("kind") != "fitted" || parts++ < columns || !item.value("added_later", false))
            out.push_back(item.at("id").get<std::string>());
    return out;
}

/// A loan comes aboard as a talk's gift puts it there (and notes it).
void lend(play& game, const std::string& id) {
    auto view = game.view();
    view.cargo().add(game.item(id.c_str()), 1);
    story::note_loan(view, id);
}

/// A cockpit made now, and what its console says first.
std::string first_words(play& game) {
    auto cockpit = game.run.game->make_named("cockpit", {});
    auto* const screen = dynamic_cast<games::screens::combat_screen*>(cockpit.get());
    return screen ? screen->banner() : std::string("no cockpit");
}

const std::vector<std::string>& rule_words() {
    static const auto words = [] {
        std::vector<std::string> out;
        for (const auto& word : json_of("content/screen_words.json").at("rules"))
            out.push_back(word.get<std::string>());
        return out;
    }();
    return words;
}

} // namespace

TEST(long_ebb_keepsakes, every_item_has_one_place_in_the_rack_with_the_words_of_the_screens) {
    const auto about = json_of("words/screens.json").at("names").at("about");
    std::vector<std::string> order;
    for (const auto& [id, words] : record_rack())
        order.push_back(id);
    // (Goods added since come after these, told of in the trade page's words.)
    ASSERT_GE(order.size(), rack_order.size());
    order.resize(rack_order.size());
    EXPECT_EQ(order, rack_order);
    for (const auto& id : all_items()) {
        const auto told = place_of(id);
        EXPECT_EQ(told.places, 1) << id;
        if (std::ranges::find(rack_order, id) == rack_order.end() && !about.contains(id))
            continue;
        ASSERT_TRUE(about.contains(id)) << id;
        EXPECT_EQ(told.about, about.at(id).get<std::string>()) << id;
        for (const unsigned char c : told.about)
            EXPECT_TRUE(c >= 32 && c < 127) << id;
    }
    EXPECT_NE(about.at("seed_case").get<std::string>().find("seed"), std::string::npos);
    // One column of ten cells down the right, an arrow over it and one under it, and nothing of
    // its own anywhere else.
    const auto record = room_record();
    const auto cells = rack_cells();
    ASSERT_EQ(cells.size(), 10u);
    for (std::size_t i = 0; i < cells.size(); ++i) {
        EXPECT_EQ(cells[i][0], cells[0][0]);
        EXPECT_EQ(cells[i][2], cells[0][2]);
        EXPECT_GT(cells[i][0], whole_rack[0]);
        if (i > 0) {
            EXPECT_GT(cells[i][1], cells[i - 1][3]);
        }
    }
    EXPECT_LT(up_arrow()[3], cells.front()[1]);
    EXPECT_GT(down_arrow()[1], cells.back()[3]);
    EXPECT_GE(up_arrow()[1], whole_rack[1]);
    EXPECT_LE(down_arrow()[3], whole_rack[3]);
    for (const auto& slot : record.at("keepsakes").at("slots")) {
        EXPECT_FALSE(slot.contains("area")) << slot.at("item");
        EXPECT_FALSE(slot.contains("tile")) << slot.at("item");
        EXPECT_TRUE(slot.value("count", false)) << slot.at("item");
    }
    for (const auto& column : record.at("columns"))
        EXPECT_FALSE(column.contains("area"));
    EXPECT_TRUE(record.contains("spare_count"));
    // The three words of the console are in the rules' list, after the Ebb's.
    ASSERT_EQ(rule_words().size(), 18u);
    for (std::size_t i = 0; i < loans.size(); ++i) {
        EXPECT_LE(rule_words()[10 + i].size(), 50u);
        EXPECT_NE(rule_words()[10 + i].find("on loan"), std::string::npos);
    }
}

TEST(long_ebb_keepsakes, every_item_held_alone_stands_in_the_top_cell_and_goes_when_none_is_held) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_keepsakes_every");
    ASSERT_TRUE(game.begin());
    hold_only(game, "", 0);
    const auto nothing = open_room(game);
    close_room(game);
    const auto cells = rack_cells();
    for (const auto& id : all_items()) {
        hold_only(game, id, 1);
        const auto one = open_room(game);
        EXPECT_GT(differing(nothing, one, inner(cells[0])), 100) << id << " has a picture";
        EXPECT_EQ(differing(nothing, one, inner(cells[1])), 0) << id << " takes one cell";
        EXPECT_EQ(differing(nothing, one, machines), 0) << id << " is only in the rack";
        EXPECT_EQ(differing(nothing, one, up_arrow()), 0) << id;
        EXPECT_EQ(differing(nothing, one, down_arrow()), 0) << id;
        close_room(game);
        hold_only(game, id, 3);
        const auto three = open_room(game);
        EXPECT_GT(differing(one, three, inner(cells[0])), 0) << id << " shows how many";
        close_room(game);
        hold_only(game, id, 0);
        const auto none = open_room(game);
        EXPECT_EQ(differing(nothing, none, whole_rack), 0) << id << " goes";
        close_room(game);
    }
}

TEST(long_ebb_keepsakes, pointing_at_any_item_held_tells_what_it_is_in_the_tips_two_lines) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_keepsakes_every_tip");
    ASSERT_TRUE(game.begin());
    for (const auto& id : all_items()) {
        const auto told = place_of(id);
        ASSERT_EQ(told.places, 1) << id;
        hold_only(game, id, 2);
        open_room(game);
        auto* const screen = room_on_top(game);
        ASSERT_NE(screen, nullptr);
        const auto& room = screen->room();
        render::indexed_renderer measure;
        const auto lines = room.wrap(measure, told.about, room.data().tip.width);
        EXPECT_LE(static_cast<int>(lines.size()), room.data().tip.lines) << id;
        point_away(game);
        const auto rest = game.walk->picture();
        point_at(game, middle(rack_cells()[0]));
        const auto& pointed = game.walk->picture();
        keep(pointed, "engine_room_tip_" + id);
        // Both lines of words are written (the second, if the words take two).
        EXPECT_GT(differing(rest, pointed, {64, 976, 1783, 1012}), 100) << id;
        if (lines.size() > 1) {
            EXPECT_GT(differing(rest, pointed, {64, 1016, 1783, 1052}), 100) << id;
        }
        close_room(game);
    }
}

TEST(long_ebb_keepsakes, everything_held_stands_in_one_column_in_order_and_scrolls) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_keepsakes_whole");
    ASSERT_TRUE(game.begin());
    keep(open_room(game), "engine_room_start");
    close_room(game);
    const auto alone = cells_alone(game, 2);
    hold_only(game, "", 0);
    const auto nothing = open_room(game);
    close_room(game);
    const auto cells = rack_cells();
    const int most = static_cast<int>(rack_order.size() - cells.size());
    hold_everything(game, 2);
    open_room(game);
    auto* const screen = room_on_top(game);
    ASSERT_NE(screen, nullptr);
    point_away(game);
    const auto top = game.walk->picture();
    keep(top, "engine_room_everything_top");
    EXPECT_EQ(screen->rack_scroll(), 0);
    expect_rack(top, alone, rack_order, 0);
    EXPECT_GT(differing(nothing, top, up_arrow()), 50) << "the arrows are shown";
    EXPECT_GT(differing(nothing, top, down_arrow()), 50);
    // The wheel scrolls it a cell a notch while the pointer is on it, and not elsewhere.
    notch(game, "mouse:wheel_down");
    EXPECT_EQ(screen->rack_scroll(), 0);
    point_at(game, middle(cells[4]));
    notch(game, "mouse:wheel_down");
    EXPECT_EQ(screen->rack_scroll(), 1);
    point_away(game);
    expect_rack(game.walk->picture(), alone, rack_order, 1);
    point_at(game, middle(cells[4]));
    for (int i = 0; i < 30; ++i)
        notch(game, "mouse:wheel_down");
    EXPECT_EQ(screen->rack_scroll(), most);
    point_away(game);
    const auto bottom = game.walk->picture();
    keep(bottom, "engine_room_everything_bottom");
    expect_rack(bottom, alone, rack_order, most);
    EXPECT_GT(differing(top, bottom, up_arrow()), 0) << "an arrow that cannot go on is dim";
    EXPECT_GT(differing(top, bottom, down_arrow()), 0);
    point_at(game, middle(cells[4]));
    notch(game, "mouse:wheel_up");
    EXPECT_EQ(screen->rack_scroll(), most - 1);
    // A click on an arrow scrolls a cell its way.
    click_at(game, middle(up_arrow()));
    EXPECT_EQ(screen->rack_scroll(), most - 2);
    click_at(game, middle(down_arrow()));
    EXPECT_EQ(screen->rack_scroll(), most - 1);
    close_room(game);
    // It opens at the top again.
    open_room(game);
    ASSERT_NE(room_on_top(game), nullptr);
    EXPECT_EQ(room_on_top(game)->rack_scroll(), 0);
    close_room(game);
}

TEST(long_ebb_keepsakes, the_keys_move_down_the_rack_a_cell_at_a_time_and_it_follows) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_keepsakes_keys");
    ASSERT_TRUE(game.begin());
    const auto alone = cells_alone(game, 2);
    const auto cells = rack_cells();
    const int most = static_cast<int>(rack_order.size() - cells.size());
    hold_everything(game, 2);
    open_room(game);
    auto* const screen = room_on_top(game);
    ASSERT_NE(screen, nullptr);
    point_away(game);
    point_at(game, middle(cells[0]));
    // Nine steps reach the last cell with nothing scrolled; each more scrolls a cell.
    for (int i = 0; i < 9; ++i) {
        ASSERT_TRUE(press(*game.walk, "key:down"));
        game.walk->run_ticks(1);
    }
    EXPECT_EQ(screen->rack_scroll(), 0);
    for (int i = 1; i <= most; ++i) {
        ASSERT_TRUE(press(*game.walk, "key:down"));
        game.walk->run_ticks(1);
        EXPECT_EQ(screen->rack_scroll(), i);
    }
    keep(game.walk->picture(), "engine_room_everything_keys_at_the_end");
    // (The pointer is on the last cell: the others show what is left, in order.)
    for (std::size_t k = 0; k + 1 < cells.size(); ++k)
        EXPECT_EQ(differing(game.walk->picture(),
                            alone.at(rack_order[static_cast<std::size_t>(most) + k]),
                            inner(cells[k]), inner(cells[0])),
                  0)
            << k;
    for (int i = 0; i < 9 + most; ++i) {
        ASSERT_TRUE(press(*game.walk, "key:up"));
        game.walk->run_ticks(1);
    }
    EXPECT_EQ(screen->rack_scroll(), 0);
    close_room(game);
}

TEST(long_ebb_keepsakes, parts_move_between_the_sockets_and_the_rack_and_nothing_else_does) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_keepsakes_moving");
    ASSERT_TRUE(game.begin());
    const auto alone = cells_alone(game, 1);
    const auto cells = rack_cells();
    const auto picks = room_record().at("picks");
    // The drive's first socket holds a spin coil, and its seventh is empty at the start.
    const auto socket = middle(picks[0][0].at("area").get<box>());
    const auto empty = middle(picks[0][6].at("area").get<box>());
    hold_only(game, "gnat", 1);
    open_room(game);
    point_away(game);
    expect_rack(game.walk->picture(), alone, {"gnat"}, 0);
    // With only a gnat in the rack an empty socket takes nothing.
    click_at(game, empty);
    point_away(game);
    expect_rack(game.walk->picture(), alone, {"gnat"}, 0);
    // The coil comes out to the top of the rack, and the gnat moves down a cell.
    click_at(game, socket);
    point_away(game);
    expect_rack(game.walk->picture(), alone, {"spin_coil", "gnat"}, 0);
    // A click on what stands in the rack moves nothing (a part is thereby chosen, the thing no
    // socket takes is not).
    click_at(game, middle(cells[0]));
    click_at(game, middle(cells[1]));
    point_away(game);
    expect_rack(game.walk->picture(), alone, {"spin_coil", "gnat"}, 0);
    // The empty socket takes the coil from the rack, which closes up; taking it out again puts
    // it back, and the keys' select does as the click does.
    click_at(game, empty);
    point_away(game);
    expect_rack(game.walk->picture(), alone, {"gnat"}, 0);
    EXPECT_EQ(differing(game.walk->picture(), alone.at("gnat"), inner(cells[1])), 0)
        << "the cell the gnat was in is empty again";
    point_at(game, empty);
    ASSERT_TRUE(press(*game.walk, "key:return"));
    game.walk->run_ticks(2);
    point_away(game);
    expect_rack(game.walk->picture(), alone, {"spin_coil", "gnat"}, 0);
    // (Escape leaves the room, which puts what is loose in the hold.)
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    game.walk->run_ticks(3);
    EXPECT_EQ(game.run.game->hold_count_of("spin_coil"), std::optional<long long>(1));
    EXPECT_EQ(game.held("gnat"), 1);
    // With the rack scrolled to the bottom a part taken out still goes to its place at the top,
    // and the rack stays where it was. (The drive's third socket holds a spin coil too.)
    const auto second = middle(picks[0][2].at("area").get<box>());
    hold(game, [&] {
        std::map<std::string, int> all;
        for (const auto& id : rack_order)
            all[id] = id == "spin_coil" ? 0 : 1;
        return all;
    }());
    open_room(game);
    auto* const screen = room_on_top(game);
    ASSERT_NE(screen, nullptr);
    point_away(game);
    point_at(game, middle(cells[4]));
    for (int i = 0; i < 30; ++i)
        notch(game, "mouse:wheel_down");
    const int most = screen->rack_scroll();
    EXPECT_EQ(most, 12);
    click_at(game, second);
    EXPECT_EQ(screen->rack_scroll(), most);
    point_at(game, middle(cells[4]));
    for (int i = 0; i < 30; ++i)
        notch(game, "mouse:wheel_up");
    point_away(game);
    expect_rack(game.walk->picture(), alone, rack_order, 0);
    close_room(game);
}

TEST(long_ebb_keepsakes, everything_held_is_in_the_rack_again_after_a_save_is_loaded) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_keepsakes_saved_rack");
    ASSERT_TRUE(game.begin());
    // (Six or more: at Harbour fewer hail buoys than that would be made up on loading.)
    hold_everything(game, 7);
    const auto shot = [&](bool bottom) {
        open_room(game);
        point_away(game);
        point_at(game, middle(rack_cells()[4]));
        for (int i = 0; bottom && i < 30; ++i)
            notch(game, "mouse:wheel_down");
        point_away(game);
        const auto out = game.walk->picture();
        close_room(game);
        return out;
    };
    const auto top = shot(false), bottom = shot(true);
    const auto file = game.run.game->save_file_named("a_full_rack");
    ASSERT_TRUE(game.run.game->save_to(file));
    hold_only(game, "gnat", 1);
    EXPECT_GT(differing(top, shot(false), whole_rack), 1000);
    ASSERT_TRUE(game.run.game->load_from(file));
    EXPECT_EQ(differing(top, shot(false), whole_rack), 0);
    EXPECT_EQ(differing(bottom, shot(true), whole_rack), 0);
    std::filesystem::remove(file);
}

TEST(long_ebb_keepsakes, the_room_shows_a_loan_in_the_rack_only_once_it_is_aboard) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_keepsakes_room");
    ASSERT_TRUE(game.begin());
    const auto bare = open_room_at_end(game);
    keep(bare, "engine_room_no_loans");
    close_room(game);
    content::image before = bare;
    for (const auto& id : loans) {
        lend(game, id);
        const auto shown = open_room_at_end(game);
        keep(shown, "engine_room_" + id);
        EXPECT_GT(differing(before, shown, whole_rack), 200) << id;
        EXPECT_EQ(differing(bare, shown, machines), 0) << id;
        before = shown;
        close_room(game);
    }
    // Handing a loan over (the ending takes them) takes it out of the rack again.
    {
        auto view = game.view();
        for (const auto& id : loans)
            view.cargo().add(game.item(id.c_str()), -1);
    }
    const auto gone = open_room_at_end(game);
    EXPECT_EQ(differing(bare, gone, {0, 0, 1919, 1079}), 0);
    close_room(game);
}

TEST(long_ebb_keepsakes, tab_leaves_the_room_as_it_opens_it) {
    EXPECT_EQ(room_record().at("leave_actions"), json::array({"flight.engine_room"}));
}

TEST(long_ebb_keepsakes, mined_ice_is_shown_in_the_room_with_its_count_and_a_save_has_it_again) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_keepsakes_ice");
    ASSERT_TRUE(game.begin());
    const auto bare = open_room_at_end(game);
    keep(bare, "engine_room_no_ice");
    close_room(game);
    const auto before = game.held("ballast_ice");
    // One scoop pod and a deposit make one ballast ice, as the mining rule has it.
    {
        auto view = game.view();
        view.cargo().add(game.item("ballast_ice"), 1);
    }
    EXPECT_EQ(game.held("ballast_ice"), before + 1);
    const auto one = open_room_at_end(game);
    keep(one, "engine_room_one_ice");
    EXPECT_GT(differing(bare, one, whole_rack), 200);
    EXPECT_EQ(differing(bare, one, machines), 0);
    close_room(game);
    {
        auto view = game.view();
        view.cargo().add(game.item("ballast_ice"), 2);
    }
    const auto three = open_room_at_end(game);
    keep(three, "engine_room_three_ice");
    EXPECT_GT(differing(one, three, whole_rack), 0) << "the count changes the cell";
    close_room(game);
    const auto file = game.run.game->save_file_named("with_ice");
    ASSERT_TRUE(game.run.game->save_to(file));
    {
        auto view = game.view();
        view.cargo().add(game.item("ballast_ice"), -3);
    }
    ASSERT_TRUE(game.run.game->load_from(file));
    EXPECT_EQ(game.held("ballast_ice"), before + 3);
    const auto loaded = open_room_at_end(game);
    EXPECT_EQ(differing(three, loaded, {0, 0, 1919, 1079}), 0);
    close_room(game);
    std::filesystem::remove(file);
}

TEST(long_ebb_keepsakes, tab_in_the_engine_room_goes_back_to_the_cockpit_as_it_was) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_keepsakes_tab");
    ASSERT_TRUE(game.begin());
    auto screen = game.run.game->make_combat(2, 0, false);
    ASSERT_NE(screen, nullptr);
    game.run.session->screens().push(std::move(screen));
    game.walk->run_ticks(4);
    const auto fight = game.walk->screen_name();
    const auto hornets = game.held("hornet");
    ASSERT_TRUE(press(*game.walk, "key:tab"));
    game.walk->run_ticks(3);
    ASSERT_EQ(game.walk->screen_name(), "engine_room");
    ASSERT_TRUE(press(*game.walk, "key:tab"));
    game.walk->run_ticks(3);
    EXPECT_EQ(game.walk->screen_name(), fight);
    EXPECT_EQ(game.held("hornet"), hornets);
    // Escape still leaves it, and Alt with Tab is the window system's.
    ASSERT_TRUE(press(*game.walk, "key:tab"));
    game.walk->run_ticks(3);
    ASSERT_EQ(game.walk->screen_name(), "engine_room");
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    game.walk->run_ticks(3);
    EXPECT_EQ(game.walk->screen_name(), fight);
}

TEST(long_ebb_keepsakes, pointing_at_a_loan_names_it_and_a_click_changes_nothing) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_keepsakes_tip");
    ASSERT_TRUE(game.begin());
    hold_only(game, "tide_chart", 1);
    const auto before_hold = game.held("tide_chart");
    auto room = game.run.game->make_named("engine_room", {});
    ASSERT_NE(room, nullptr);
    game.run.session->screens().push(std::move(room));
    game.walk->run_ticks(3);
    const auto still = game.walk->picture();
    // Point at its cell with the pointer (a move, then a frame), and click.
    // (The first position the pointer is seen at is no movement: it is put somewhere first.)
    game.walk->feed({input::input_event::kind::pointer, {}, false, 700, 500});
    game.walk->run_ticks(2);
    point_at(game, middle(rack_cells()[0]));
    const auto& pointed = game.walk->picture();
    keep(pointed, "engine_room_tide_chart_pointed");
    // The tip's lines come up in the bar, where nothing else is.
    EXPECT_GT(differing(still, pointed, {64, 930, 1783, 1056}), 100);
    ASSERT_TRUE(press(*game.walk, "key:return"));
    game.walk->run_ticks(3);
    EXPECT_EQ(game.held("tide_chart"), before_hold) << "a click does not drop or fit a loan";
    close_room(game);
}

TEST(long_ebb_keepsakes, the_tips_of_the_spares_still_fit_two_lines_with_everything_aboard) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_keepsakes_fit");
    ASSERT_TRUE(game.begin());
    hold_everything(game, 2);
    open_room(game);
    point_away(game);
    const auto rest = game.walk->picture();
    for (const auto& cell : rack_cells()) {
        point_at(game, middle(cell));
        // The tip has its name line and two lines of words: nothing is written under them, where a
        // third line would go.
        EXPECT_EQ(differing(rest, game.walk->picture(), {64, 1060, 1783, 1079}), 0);
    }
    close_room(game);
}

TEST(long_ebb_keepsakes, the_console_says_a_loan_is_aboard_once_whichever_way_it_came) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_keepsakes_console");
    ASSERT_TRUE(game.begin());
    // Before any loan the cockpit says nothing of them.
    for (const auto& word : rule_words())
        EXPECT_NE(first_words(game), word) << "no loan is aboard";
    for (std::size_t i = 0; i < loans.size(); ++i) {
        const auto line = rule_words()[10 + i];
        EXPECT_EQ(game.var("mod.long-ebb.loan_told_" + lenders[i]), 0);
        // A loan that came by a deal (the script notes it) is told as the gift of a talk is.
        if (i == 1) {
            auto view = game.view();
            view.cargo().add(game.item(loans[i].c_str()), 1);
            game.vars()["mod.long-ebb.loan_" + lenders[i]] = 1;
        } else {
            lend(game, loans[i]);
        }
        EXPECT_EQ(first_words(game), line);
        EXPECT_EQ(game.var("mod.long-ebb.loan_told_" + lenders[i]), 1);
        EXPECT_NE(first_words(game), line) << "said once";
        EXPECT_NE(first_words(game), line) << "and not again";
    }
}

TEST(long_ebb_keepsakes, a_saved_game_keeps_the_loan_and_that_it_was_told) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_keepsakes_saving");
    ASSERT_TRUE(game.begin());
    lend(game, "tide_chart");
    EXPECT_EQ(first_words(game), rule_words()[10]);
    const auto file = game.run.game->save_file_named("with_a_loan");
    ASSERT_TRUE(game.run.game->save_to(file));
    {
        auto view = game.view();
        view.cargo().add(game.item("tide_chart"), -1);
    }
    game.vars()["mod.long-ebb.loan_told_vellid"] = 0;
    ASSERT_EQ(game.held("tide_chart"), 0);
    ASSERT_TRUE(game.run.game->load_from(file));
    EXPECT_EQ(game.held("tide_chart"), 1);
    EXPECT_EQ(game.var("mod.long-ebb.loan_told_vellid"), 1);
    EXPECT_NE(first_words(game), rule_words()[10]) << "a loaded game does not tell it again";
    std::filesystem::remove(file);
}

namespace {

/// Takes the variables of the names out of a saved game's text, as a save from before they were
/// kept has it.
void strip_variables(nlohmann::json& j, const std::vector<std::string>& names) {
    if (j.is_object()) {
        for (const auto& name : names)
            j.erase(name);
        for (auto& [key, value] : j.items())
            strip_variables(value, names);
    } else if (j.is_array()) {
        for (auto& value : j)
            strip_variables(value, names);
    }
}

} // namespace

TEST(long_ebb_keepsakes,
     a_save_from_before_the_marks_were_kept_tells_no_loan_again_and_knows_the_ebb) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_keepsakes_old_save");
    ASSERT_TRUE(game.begin());
    lend(game, "tide_chart");
    lend(game, "wake_line");
    EXPECT_EQ(first_words(game), rule_words()[10]);
    const auto file = game.run.game->save_file_named("old_loans");
    ASSERT_TRUE(game.run.game->save_to(file));
    std::ifstream in(file);
    auto doc = nlohmann::json::parse(in);
    in.close();
    strip_variables(doc, {"mod.long-ebb.loan_told_vellid", "mod.long-ebb.loan_told_orrow",
                          "mod.long-ebb.loan_told_sesh", "ebb.stage_here", "ebb.days_here"});
    std::ofstream(file) << doc.dump();
    game.vars().erase("mod.long-ebb.loan_told_vellid");
    game.vars().erase("mod.long-ebb.loan_told_sesh");
    game.vars().erase("ebb.stage_here");
    game.vars().erase("ebb.days_here");
    ASSERT_TRUE(game.run.game->load_from(file));
    // The loans held are marked as told: no line runs again for them.
    EXPECT_EQ(game.var("mod.long-ebb.loan_told_vellid"), 1);
    EXPECT_EQ(game.var("mod.long-ebb.loan_told_sesh"), 1);
    EXPECT_EQ(game.vars().count("mod.long-ebb.loan_told_orrow"), 0u)
        << "one not held is not marked";
    for (const auto& word : rule_words())
        EXPECT_NE(first_words(game), word);
    // The tug stands in the clear, which a save keeps as nothing noted, so the save read and
    // written again is the same save.
    EXPECT_EQ(game.vars().count("ebb.stage_here"), 0u);
    EXPECT_EQ(game.vars().count("ebb.days_here"), 0u);
    std::filesystem::remove(file);
}

TEST(long_ebb_keepsakes, the_room_is_drawn_alike_in_two_runs) {
    SKIP_WITHOUT_LARGE_FILES();
    std::uint64_t hashes[2]{};
    for (int run = 0; run < 2; ++run) {
        play game(run == 0 ? "starspeed_long_ebb_keepsakes_det_a"
                           : "starspeed_long_ebb_keepsakes_det_b");
        ASSERT_TRUE(game.begin());
        for (const auto& id : loans)
            lend(game, id);
        auto room = game.run.game->make_named("engine_room", {});
        ASSERT_NE(room, nullptr);
        game.run.session->screens().push(std::move(room));
        game.walk->run_ticks(5);
        hashes[run] = game.walk->picture_hash();
    }
    EXPECT_EQ(hashes[0], hashes[1]);
}
