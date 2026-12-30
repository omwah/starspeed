// The example pack small-rooms (packs/examples/small-rooms), the sprite and room layer in one
// place, played by its recordings through the game's real screens: a new game starting on the quay
// with nothing under it, the way through the chandlery's door and out again, the Pause menu on
// Escape, Maren's talk shown in the room and changing it (room_state:), the trade page over the
// room and Maren told of the deal, the workshop by an exit (the key taken, the lantern's shutter
// chosen), the tide clock wound and chiming, the save in a room and the load back into it; and the
// same pictures and state in every replay.
#include "games/common/campaign/campaign.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "games/wide/room/room_director.h"
#include "games/wide/room/room_screen.h"
#include "input/recording.h"
#include "temp_root.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;
namespace fs = std::filesystem;

const fs::path source = STARSPEED_SOURCE_DIR;
const fs::path example = source / "packs/examples/small-rooms";

std::string text_of(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

/// small-rooms played as the launcher plays it, by its recording `recording` to its tick `until` (none: its
/// end), with the seed it says.
struct example_run {
    long_ebb_tests::long_ebb_run run;
    std::optional<headless_run> walk;
    fs::path saves;
    example_run(const std::string& name, const std::string& recording,
                std::optional<std::uint64_t> until = std::nullopt, bool talks_as_menus = false)
        : run(test_files::temp_root() / ("room_example_" + name), example.string()),
          saves(test_files::temp_root() / ("room_example_" + name)) {
        const auto file = example / "recordings" / recording;
        auto played = input::parse_recording(text_of(file), file.string());
        EXPECT_TRUE(played) << played.error().message;
        if (!played)
            return;
        if (until) {
            std::erase_if(played->steps, [&](const input::recorded_step& s) { return s.tick >= *until; });
            played->end = *until;
        }
        run.request.intro = played->intro;
        EXPECT_TRUE(run.start());
        if (!run.session)
            return;
        if (talks_as_menus)
            run.preferences->change([](settings::settings& s) { s.video.talks_as_menus = true; });
        run.host->random().seed(played->seed);
        walk.emplace(*run.session, [this] { return run.game->state_hash(); });
        EXPECT_TRUE(walk->play(*played));
    }
    room::screen* room() const {
        return run.session ? dynamic_cast<room::screen*>(run.session->screens().top()) : nullptr;
    }
    std::int64_t variable(const std::string& name) const {
        auto* vars = run.game->mod_variables();
        const auto at = vars ? vars->find(name) : decltype(vars->end()){};
        return vars && at != vars->end() ? at->second : 0;
    }
    /// How brightly the lamp `id` of the room is turned up, in percent (-1: no such lamp).
    int lamp(const std::string& id) const {
        if (auto* const r = room())
            for (const auto& one : r->room().lamps())
                if (one.record.id == id)
                    return one.level;
        return -1;
    }
    std::string state_of(const std::string& id) const {
        auto* const r = room();
        return r ? r->room().at(r->room().find(id)).state : std::string();
    }
};

} // namespace

TEST(room_example, a_new_game_starts_on_the_quay_and_the_chandlerys_door_leads_in_and_out) {
    {
        // (quay.input to the tick before the first click.)
        example_run w("start", "quay.input", 55);
        ASSERT_TRUE(w.walk);
        ASSERT_EQ(w.walk->screen_name(), "room.quay");
        EXPECT_EQ(w.room()->room().entry(), "boat");
        // Nothing of the game lies under it: no chart, no page of a system.
        for (const auto& name : w.run.session->screens().names())
            EXPECT_TRUE(name != "chart" && name != "system_view" && name != "system_page") << name;
    }
    {
        // (To the tick before the click on the shop's front door.)
        example_run w("in", "quay.input", 455);
        ASSERT_TRUE(w.walk);
        ASSERT_EQ(w.walk->screen_name(), "room.chandlery");
        EXPECT_EQ(w.room()->room().entry(), "street");
        EXPECT_EQ(w.variable("room.chandlery.visits"), 1);
    }
    {
        // (To the tick after Escape: the Pause menu is over the room, which is not left.)
        example_run w("paused", "quay.input", 670);
        ASSERT_TRUE(w.walk);
        const auto names = w.run.session->screens().names();
        ASSERT_GE(names.size(), 2u);
        EXPECT_EQ(names[names.size() - 2], "room.quay");
    }
    example_run w("quay", "quay.input");
    ASSERT_TRUE(w.walk);
    ASSERT_EQ(w.walk->screen_name(), "room.quay");
    EXPECT_EQ(w.room()->room().entry(), "shop");
}

TEST(room_example, marens_talk_in_the_room_opens_the_trade_page_over_it_and_she_is_told_of_the_deal) {
    {
        // (chandlery.input to the tick after "Show me your stock.": the page is over the room, and Maren has
        // turned to her shelves.)
        example_run w("stock", "chandlery.input", 860);
        ASSERT_TRUE(w.walk);
        EXPECT_EQ(w.walk->screen_name(), "trade");
        const auto names = w.run.session->screens().names();
        ASSERT_GE(names.size(), 2u);
        EXPECT_EQ(names[names.size() - 2], "room.chandlery");
        auto* const shop = dynamic_cast<room::screen*>(w.run.session->screens().at(names.size() - 2));
        ASSERT_NE(shop, nullptr);
        EXPECT_EQ(shop->room().at(shop->room().find("maren")).state, "shelf");
        EXPECT_EQ(w.variable("room.chandlery.trade"), 0) << "read and put back as the talk ended";
        // (Her talk's first node turned the captain toward her: room_state:face:captain:e.)
        EXPECT_EQ(shop->room().at(shop->room().player()).faces, room::facing::e);
    }
    example_run w("deal", "chandlery.input");
    ASSERT_TRUE(w.walk);
    ASSERT_EQ(w.walk->screen_name(), "room.chandlery");
    EXPECT_EQ(w.variable("trade.deals"), 1);
    auto* const shop = w.room();
    ASSERT_NE(shop, nullptr);
    ASSERT_FALSE(shop->room().lines().empty());
    EXPECT_NE(w.state_of("maren"), "shelf") << "she turned back as the page closed";
}

TEST(room_example, with_talks_as_menus_marens_talk_is_on_its_own_page_her_sprite_its_speaker) {
    // (chandlery.input to the tick her talk is up, with Talks as menus on in the Settings.)
    example_run w("menus", "chandlery.input", 700, true);
    ASSERT_TRUE(w.walk);
    EXPECT_EQ(w.walk->screen_name(), "talk");
    const auto names = w.run.session->screens().names();
    ASSERT_GE(names.size(), 2u);
    EXPECT_EQ(names[names.size() - 2], "room.chandlery");
}

TEST(room_example, the_key_from_the_workshop_winds_the_clock_and_marens_talk_moves_the_room_on) {
    {
        // (clock.input to the tick before the doorway is clicked: the workshop, the key taken, green chosen.)
        example_run w("workshop", "clock.input", 1060);
        ASSERT_TRUE(w.walk);
        ASSERT_EQ(w.walk->screen_name(), "room.workshop");
        auto* const shop = w.room();
        ASSERT_NE(shop, nullptr);
        EXPECT_EQ(shop->room().entry(), "shop");
        EXPECT_EQ(w.variable("mod.small-rooms.key"), 1);
        EXPECT_FALSE(shop->room().at(shop->room().find("key")).record.shown);
        EXPECT_EQ(w.state_of("lantern"), "green");
        EXPECT_EQ(w.variable("room.workshop.shutter"), 2);
        // The light on the people follows the shutter: the green lamp alone burns.
        EXPECT_EQ(w.lamp("signal_green"), 100);
        EXPECT_EQ(w.lamp("signal_red"), 0);
        EXPECT_EQ(w.lamp("signal_white"), 0);
    }
    example_run w("clock", "clock.input");
    ASSERT_TRUE(w.walk);
    ASSERT_EQ(w.walk->screen_name(), "room.chandlery");
    auto* const shop = w.room();
    ASSERT_NE(shop, nullptr);
    EXPECT_EQ(shop->room().entry(), "workshop");
    EXPECT_EQ(w.variable("mod.small-rooms.wound"), 1);
    // Maren's talk opened at its "thanks" state (its start reads the room's variable) and set it; its last line
    // put the clock in its state "chime", which goes back to "running" as its tag ends.
    EXPECT_EQ(w.variable("room.chandlery.thanked"), 1);
    EXPECT_EQ(w.state_of("clock"), "chime");
    for (int t = 0; t < 400 && w.state_of("clock") == "chime"; ++t)
        ASSERT_TRUE(w.walk->run_ticks(1));
    EXPECT_EQ(w.state_of("clock"), "running");
}

TEST(room_example, the_game_is_saved_in_the_workshop_and_loads_back_into_it_as_it_stood) {
    example_run w("save", "save.input");
    ASSERT_TRUE(w.walk);
    ASSERT_EQ(w.walk->screen_name(), "room.workshop");
    const auto saved = nlohmann::json::parse(text_of(w.saves / "rooms.json"), nullptr, false);
    ASSERT_FALSE(saved.is_discarded());
    EXPECT_EQ(saved["resume"]["screen"], "room");
    EXPECT_EQ(saved["resume"]["room"]["name"], "workshop");
    const auto& kept = saved["resume"]["room"]["state"];
    EXPECT_EQ(kept["entry"], "shop");
    EXPECT_EQ(kept["objects"]["key"]["shown"], false);
    // Loaded, the workshop stands as it was saved, with nothing under it; its function ran again.
    EXPECT_EQ(w.run.session->screens().names().size(), 1u);
    auto* const room = w.room();
    ASSERT_NE(room, nullptr);
    EXPECT_TRUE(room->room().restored());
    EXPECT_FALSE(room->room().at(room->room().find("key")).record.shown);
    EXPECT_EQ(w.variable("mod.small-rooms.key"), 1);
    // (How lamps burn is not saved: the function put the signal lantern's out again, its shutter
    // being closed.)
    for (const char* id : {"signal_red", "signal_green", "signal_white"})
        EXPECT_EQ(w.lamp(id), 0) << id;
    // Its handlers were given again: the lantern's choice is up.
    ASSERT_TRUE(room->room().choice());
    EXPECT_EQ(room->room().choice()->answers,
              (std::vector<std::string>{"Red.", "Green.", "White.", "Close it."}));
}

TEST(room_example, every_replay_of_the_rooms_draws_the_same_pictures_and_ends_in_the_same_state) {
    std::vector<std::uint64_t> states;
    std::vector<std::vector<std::uint8_t>> pictures;
    for (int run = 0; run < 2; ++run) {
        example_run w("again_" + std::to_string(run), "clock.input");
        ASSERT_TRUE(w.walk);
        ASSERT_NE(w.room(), nullptr);
        states.push_back(w.walk->state_hash());
        pictures.push_back(w.run.session->draw().pixels);
    }
    EXPECT_EQ(states[0], states[1]);
    EXPECT_EQ(pictures[0], pictures[1]);
}
