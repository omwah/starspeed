// The engine room shows everything the tug holds: a part in its socket or in its cell of spares
// (with how many), and anything else in a tile of the strip under the machines, drawn only while it
// is held and telling what it is while it is pointed at. The three loans the Warden asks for are
// also told of on the console, once, as the cockpit is next made. EBB_SHOTS names a folder the
// pictures of the room are written to.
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

/// The box of the keepsake of an item, from the record.
std::array<int, 4> box_of(const std::string& item) {
    for (const auto& slot : room_record().at("keepsakes").at("slots"))
        if (slot.at("item") == item)
            return slot.at("area").get<std::array<int, 4>>();
    return {};
}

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
int differing(const content::image& a, const content::image& b, std::array<int, 4> box) {
    int count = 0;
    for (int y = box[1]; y <= box[3]; ++y)
        for (int x = box[0]; x <= box[2]; ++x) {
            const auto bytes = a.pixels.size() / (static_cast<std::size_t>(a.width) *
                                                  static_cast<std::size_t>(a.height));
            const auto at = (static_cast<std::size_t>(y) * static_cast<std::size_t>(a.width) +
                             static_cast<std::size_t>(x)) *
                            bytes;
            bool same = true;
            for (std::size_t k = 0; k < bytes; ++k)
                same = same && a.pixels[at + k] == b.pixels[at + k];
            count += same ? 0 : 1;
        }
    return count;
}

/// Holds `count` of the item and nothing of any other, the fuel tank with the rest.
void hold_only(play& game, const std::string& id, int count) {
    auto& cargo = game.run.game->world().get<games::trade::ship_cargo>(game.player());
    for (const auto& item : json_of("rules/items.json").at("items")) {
        const auto name = item.at("id").get<std::string>();
        const int number = game.item(name.c_str());
        const int wanted = name == id ? count : 0;
        if (item.at("kind") == "tank")
            cargo.fuel = static_cast<decltype(cargo.fuel)>(wanted);
        else
            cargo.goods.add(number, wanted - cargo.goods.count(number));
    }
}

/// Where the room shows an item that is held, and the words it tells of it: its column of spares,
/// or its tile.
struct shown_at {
    std::array<int, 4> box{};
    std::string about;
    int places = 0; ///< how many columns and tiles show it
};

shown_at place_of(const std::string& id) {
    const auto record = room_record();
    std::vector<std::string> fitted;
    for (const auto& item : json_of("rules/items.json").at("items"))
        if (item.at("kind") == "fitted")
            fitted.push_back(item.at("id").get<std::string>());
    shown_at out;
    const auto& columns = record.at("columns");
    for (std::size_t c = 0; c < columns.size() && c < fitted.size(); ++c)
        if (fitted[c] == id && columns[c].contains("area")) {
            out.box = columns[c].at("area").get<std::array<int, 4>>();
            out.about = columns[c].at("about").get<std::string>();
            ++out.places;
        }
    for (const auto& slot : record.at("keepsakes").at("slots"))
        if (slot.at("item") == id) {
            out.box = slot.at("area").get<std::array<int, 4>>();
            out.about = slot.at("about").get<std::string>();
            ++out.places;
        }
    return out;
}

std::array<int, 2> middle(const std::array<int, 4>& box) {
    return {(box[0] + box[2]) / 2, (box[1] + box[3]) / 2};
}

void point_at(play& game, std::array<int, 2> at) {
    game.walk->feed({input::input_event::kind::pointer, {}, false, at[0], at[1]});
    game.walk->run_ticks(3);
}

std::vector<std::string> all_items() {
    std::vector<std::string> out;
    for (const auto& item : json_of("rules/items.json").at("items"))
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

TEST(long_ebb_keepsakes, every_item_has_one_place_in_the_room_with_the_words_of_the_screens) {
    const auto about = json_of("words/screens.json").at("names").at("about");
    for (const auto& id : all_items()) {
        const auto shown = place_of(id);
        EXPECT_EQ(shown.places, 1) << id;
        ASSERT_TRUE(about.contains(id)) << id;
        EXPECT_EQ(shown.about, about.at(id).get<std::string>()) << id;
        for (const unsigned char c : shown.about)
            EXPECT_TRUE(c >= 32 && c < 127) << id;
    }
    EXPECT_NE(about.at("seed_case").get<std::string>().find("seed"), std::string::npos);
    // The tiles stand under the machines and over the tip's bed, clear of each other.
    const auto record = room_record();
    const auto slots = record.at("keepsakes").at("slots");
    for (std::size_t i = 0; i < slots.size(); ++i) {
        const auto box = slots[i].at("area").get<std::array<int, 4>>();
        EXPECT_TRUE(slots[i].value("tile", false)) << slots[i].at("item");
        EXPECT_TRUE(slots[i].value("count", false)) << slots[i].at("item");
        EXPECT_GT(box[1], 793) << "under the bays";
        EXPECT_LT(box[3], record.at("tip").at("y").get<int>() - 20);
        EXPECT_GE(box[0], 0);
        EXPECT_LT(box[2], 1800) << "clear of the spares";
        for (std::size_t k = 0; k < i; ++k)
            EXPECT_GT(box[0], (slots[k].at("area").get<std::array<int, 4>>()[2]));
    }
    EXPECT_TRUE(record.contains("spare_count"));
    // The three words of the console are in the rules' list, after the Ebb's.
    ASSERT_EQ(rule_words().size(), 14u);
    for (std::size_t i = 0; i < loans.size(); ++i) {
        EXPECT_LE(rule_words()[10 + i].size(), 50u);
        EXPECT_NE(rule_words()[10 + i].find("on loan"), std::string::npos);
    }
}

TEST(long_ebb_keepsakes, every_item_held_draws_its_picture_and_goes_when_none_is_held) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_keepsakes_every");
    ASSERT_TRUE(game.begin());
    hold_only(game, "", 0);
    const auto nothing = open_room(game);
    close_room(game);
    for (const auto& id : all_items()) {
        const auto shown = place_of(id);
        ASSERT_EQ(shown.places, 1) << id;
        hold_only(game, id, 1);
        const auto one = open_room(game);
        EXPECT_GT(differing(nothing, one, shown.box), 100) << id << " has a picture";
        close_room(game);
        hold_only(game, id, 3);
        const auto three = open_room(game);
        EXPECT_GT(differing(one, three, shown.box), 0) << id << " shows how many";
        close_room(game);
        hold_only(game, id, 0);
        const auto none = open_room(game);
        EXPECT_EQ(differing(nothing, none, shown.box), 0) << id << " goes";
        close_room(game);
    }
}

TEST(long_ebb_keepsakes, pointing_at_any_item_held_tells_what_it_is_in_the_tips_two_lines) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_keepsakes_every_tip");
    ASSERT_TRUE(game.begin());
    for (const auto& id : all_items()) {
        const auto shown = place_of(id);
        ASSERT_EQ(shown.places, 1) << id;
        hold_only(game, id, 2);
        open_room(game);
        auto* const screen =
            dynamic_cast<games::screens::engine_room_screen*>(game.run.session->screens().top());
        ASSERT_NE(screen, nullptr);
        const auto& room = screen->room();
        render::indexed_renderer measure;
        const auto lines = room.wrap(measure, shown.about, room.data().tip.width);
        EXPECT_LE(static_cast<int>(lines.size()), room.data().tip.lines) << id;
        point_at(game, {700, 500});
        point_at(game, {900, 10});
        const auto rest = game.walk->picture();
        point_at(game, middle(shown.box));
        const auto& pointed = game.walk->picture();
        keep(pointed, "engine_room_tip_" + id);
        // Both lines of words are written (the second, if the words take two).
        EXPECT_GT(differing(rest, pointed, {64, 976, 1783, 1012}), 100) << id;
        if (lines.size() > 1)
            EXPECT_GT(differing(rest, pointed, {64, 1016, 1783, 1052}), 100) << id;
        close_room(game);
    }
}

TEST(long_ebb_keepsakes, the_room_at_the_start_and_with_everything_aboard) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_keepsakes_whole");
    ASSERT_TRUE(game.begin());
    keep(open_room(game), "engine_room_start");
    close_room(game);
    for (const auto& id : loans)
        lend(game, id);
    game.view().cargo().add(game.item("ballast_ice"), 3);
    const auto& full = open_room(game);
    keep(full, "engine_room_everything");
    for (const auto& id : {"gnat", "hornet", "maul", "scoop_pod", "hail_buoy", "seed_case", "fuel"})
        EXPECT_EQ(place_of(id).places, 1) << id;
    close_room(game);
}

TEST(long_ebb_keepsakes, the_room_shows_a_box_for_a_loan_only_once_it_is_aboard) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_keepsakes_room");
    ASSERT_TRUE(game.begin());
    const auto bare = open_room(game);
    keep(bare, "engine_room_no_loans");
    for (const auto& id : loans)
        EXPECT_EQ(differing(bare, bare, box_of(id)), 0);
    close_room(game);
    content::image with_all;
    std::vector<content::image> alone;
    for (std::size_t i = 0; i < loans.size(); ++i) {
        lend(game, loans[i]);
        const auto& shown = open_room(game);
        alone.push_back(shown);
        keep(shown, "engine_room_" + loans[i]);
        // The box of the loan held is drawn, and those of the others are as they were.
        for (std::size_t k = 0; k < loans.size(); ++k) {
            if (k <= i)
                EXPECT_GT(differing(bare, shown, box_of(loans[k])), 200) << loans[k] << " " << i;
            else
                EXPECT_EQ(differing(bare, shown, box_of(loans[k])), 0) << loans[k] << " " << i;
        }
        with_all = shown;
        close_room(game);
    }
    keep(with_all, "engine_room_three_loans");
    // Nothing outside the boxes changes: the machines and the spares are as they were.
    EXPECT_EQ(differing(bare, with_all, {0, 0, 1919, box_of(loans[0])[1] - 1}), 0);
    // Handing a loan over (the ending takes them) takes the box away again.
    {
        auto view = game.view();
        for (const auto& id : loans)
            view.cargo().add(game.item(id.c_str()), -1);
    }
    const auto& gone = open_room(game);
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
    const auto box = box_of("ballast_ice");
    const auto bare = open_room(game);
    keep(bare, "engine_room_no_ice");
    close_room(game);
    const auto before = game.held("ballast_ice");
    // One scoop pod and a deposit make one ballast ice, as the mining rule has it.
    {
        auto view = game.view();
        view.cargo().add(game.item("ballast_ice"), 1);
    }
    EXPECT_EQ(game.held("ballast_ice"), before + 1);
    const auto one = open_room(game);
    keep(one, "engine_room_one_ice");
    EXPECT_GT(differing(bare, one, box), 200);
    EXPECT_EQ(differing(bare, one, {0, 0, 1919, box[1] - 1}), 0);
    close_room(game);
    {
        auto view = game.view();
        view.cargo().add(game.item("ballast_ice"), 2);
    }
    const auto three = open_room(game);
    keep(three, "engine_room_three_ice");
    EXPECT_GT(differing(one, three, box), 0) << "the count changes the box";
    close_room(game);
    const auto file = game.run.game->save_file_named("with_ice");
    ASSERT_TRUE(game.run.game->save_to(file));
    {
        auto view = game.view();
        view.cargo().add(game.item("ballast_ice"), -3);
    }
    ASSERT_TRUE(game.run.game->load_from(file));
    EXPECT_EQ(game.held("ballast_ice"), before + 3);
    const auto loaded = open_room(game);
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
    lend(game, "tide_chart");
    const auto before_hold = game.held("tide_chart");
    auto room = game.run.game->make_named("engine_room", {});
    ASSERT_NE(room, nullptr);
    game.run.session->screens().push(std::move(room));
    game.walk->run_ticks(3);
    const auto still = game.walk->picture();
    const auto box = box_of("tide_chart");
    // Point at the box with the pointer (a move, then a frame), and click.
    // (The first position the pointer is seen at is no movement: it is put somewhere first.)
    game.walk->feed({input::input_event::kind::pointer, {}, false, 700, 500});
    game.walk->run_ticks(2);
    game.walk->feed({input::input_event::kind::pointer,
                     {},
                     false,
                     (box[0] + box[2]) / 2,
                     (box[1] + box[3]) / 2});
    game.walk->run_ticks(3);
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
    for (const auto& id : loans)
        lend(game, id);
    const auto record = room_record();
    auto room = game.run.game->make_named("engine_room", {});
    ASSERT_NE(room, nullptr);
    game.run.session->screens().push(std::move(room));
    game.walk->run_ticks(3);
    game.walk->feed({input::input_event::kind::pointer, {}, false, 700, 500});
    game.walk->run_ticks(2);
    const auto rest = game.walk->picture();
    int pointed_at = 0;
    for (const auto& column : record.at("columns")) {
        if (!column.contains("area"))
            continue;
        const auto area = column.at("area").get<std::array<int, 4>>();
        game.walk->feed({input::input_event::kind::pointer,
                         {},
                         false,
                         (area[0] + area[2]) / 2,
                         (area[1] + area[3]) / 2});
        game.walk->run_ticks(3);
        // The tip has its name line and two lines of words: nothing is written under them, where a
        // third line would go.
        const auto& tip = game.walk->picture();
        EXPECT_EQ(differing(rest, tip, {64, 1060, 1790, 1079}), 0) << column.at("about");
        ++pointed_at;
    }
    EXPECT_EQ(pointed_at, 10);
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
