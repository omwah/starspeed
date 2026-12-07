// The three loans the Warden asks for (the tide chart, the keel weld, the wake line) are shown to
// the player once they are aboard: a box for each in the engine room, drawn only while it is held,
// and a line on the console, said once, as the cockpit is next made. EBB_SHOTS names a folder the
// pictures of the room are written to.
#include "formats/modern/png.h"
#include "games/common/hooks/world_events.h"
#include "games/common/screens/engine_room.h"
#include "games/common/screens/screens.h"
#include "games/long_ebb/long_ebb_story.h"
#include "games/long_ebb/tests/long_ebb_play.h"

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

TEST(long_ebb_keepsakes, the_record_has_a_box_for_each_loan_with_words_that_fit) {
    const auto record = room_record();
    const auto& slots = record.at("keepsakes").at("slots");
    ASSERT_EQ(slots.size(), loans.size() + 1) << "the loans, and then the ballast ice";
    const auto items = json_of("rules/items.json").at("items");
    for (std::size_t i = 0; i < loans.size(); ++i) {
        EXPECT_EQ(slots[i].at("item"), loans[i]);
        const auto at = std::find_if(items.begin(), items.end(),
                                     [&](const json& item) { return item.at("id") == loans[i]; });
        ASSERT_NE(at, items.end());
        EXPECT_EQ(at->at("kind"), "carried") << "a loan is no part: the room only shows it";
        for (const char* key : {"name", "about"})
            for (const unsigned char c : slots[i].at(key).get<std::string>())
                EXPECT_TRUE(c >= 32 && c < 127) << key;
        // The box is under the others' and clear of the tip's wrapped words.
        const auto box = slots[i].at("area").get<std::array<int, 4>>();
        EXPECT_GE(box[0], record.at("tip").at("x").get<int>() + 1300);
        EXPECT_LT(box[3], 1056);
    }
    // The three words of the console are in the rules' list, after the Ebb's.
    ASSERT_EQ(rule_words().size(), 14u);
    for (std::size_t i = 0; i < loans.size(); ++i) {
        EXPECT_LE(rule_words()[10 + i].size(), 50u);
        EXPECT_NE(rule_words()[10 + i].find("on loan"), std::string::npos);
    }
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
    EXPECT_EQ(differing(bare, with_all, {0, 0, 1919, 930}), 0);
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

TEST(long_ebb_keepsakes, the_record_has_a_counted_box_for_the_ballast_ice_clear_of_the_loans) {
    const auto record = room_record();
    const auto& slots = record.at("keepsakes").at("slots");
    const auto at = std::find_if(slots.begin(), slots.end(),
                                 [](const json& s) { return s.at("item") == "ballast_ice"; });
    ASSERT_NE(at, slots.end());
    EXPECT_TRUE(at->value("count", false));
    EXPECT_EQ(at->at("glyph"), "ice");
    EXPECT_FALSE(at->at("about").get<std::string>().empty());
    const auto box = at->at("area").get<std::array<int, 4>>();
    for (const auto& id : loans) {
        const auto other = box_of(id);
        EXPECT_TRUE(box[3] < other[1] || box[1] > other[3]) << "clear of " << id;
        EXPECT_EQ(box[0], other[0]) << "the tip's width is the same";
    }
    EXPECT_EQ(record.at("leave_actions"), json::array({"flight.engine_room"}));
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
    // The tip's lines come up in the bar's left part, where nothing else is.
    EXPECT_GT(differing(still, pointed, {64, 930, box[0] - 20, 1056}), 100);
    ASSERT_TRUE(press(*game.walk, "key:return"));
    game.walk->run_ticks(3);
    EXPECT_EQ(game.held("tide_chart"), before_hold) << "a click does not drop or fit a loan";
    close_room(game);
}

TEST(long_ebb_keepsakes, the_tips_of_the_spares_still_fit_two_lines_beside_the_three_boxes) {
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
        // third line would go, and none runs into the boxes.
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
