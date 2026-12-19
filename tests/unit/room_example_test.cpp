// The example pack small-rooms (packs/examples/small-rooms), the sprite and room layer in one place, played by its
// recordings through the game's real screens: Tamsin's talk on the page of Hollin leading into the chandlery by a
// script's request, the captain walking round the barrels' foot to stand behind them, Maren's talk shown in the
// room and changing it (room_state:), the trade page over the room and Maren told of the deal, the workshop by an
// exit (the key taken, the lantern's shutter chosen), the tide clock wound and chiming, the save in a room and the
// load back into it; and the same pictures and state in every replay.
#include "games/common/campaign/campaign.h"
#include "games/common/room/room_director.h"
#include "games/common/room/room_screen.h"
#include "games/long_ebb/tests/long_ebb_run.h"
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
    std::string state_of(const std::string& id) const {
        auto* const r = room();
        return r ? r->room().at(r->room().find(id)).state : std::string();
    }
};

} // namespace

TEST(room_example, the_harbour_masters_talk_leads_into_the_chandlery_and_the_captain_walks_behind_the_barrels) {
    // (harbour.input to the tick the talk is up: Tamsin's speaker, an Aseprite sprite.)
    {
        example_run w("talk", "harbour.input", 120);
        ASSERT_TRUE(w.walk);
        EXPECT_EQ(w.walk->screen_name(), "talk");
    }
    example_run w("harbour", "harbour.input");
    ASSERT_TRUE(w.walk);
    ASSERT_EQ(w.walk->screen_name(), "room.chandlery");
    // The script's request put the room over the page of Hollin, by its entry "street".
    const auto names = w.run.session->screens().names();
    ASSERT_GE(names.size(), 2u);
    EXPECT_EQ(names[names.size() - 2], "system_view");
    auto* const shop = w.room();
    ASSERT_NE(shop, nullptr);
    EXPECT_EQ(shop->room().entry(), "street");
    EXPECT_EQ(w.variable("mod.small-rooms.go_in"), 0) << "taken as the talk closed";
    EXPECT_EQ(w.variable("room.chandlery.visits"), 1);
    // The captain went round the barrels' foot (a hole of the floor) and stands behind the stack: above the
    // baseline of its walk-behind (322), within its width, where the backdrop's barrels are drawn over the legs.
    const auto& captain = shop->room().at(shop->room().player());
    EXPECT_EQ(captain.record.x, 200);
    EXPECT_EQ(captain.record.y, 294);
    EXPECT_LT(captain.record.y, 322);
    EXPECT_FALSE(shop->room().moving(shop->room().player()));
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
    EXPECT_EQ(shop->room().lines().back().text, "Good doing business. Mind the step.");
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
    EXPECT_EQ(saved["resume"]["screen"], "system_view");
    EXPECT_EQ(saved["resume"]["room"]["name"], "workshop");
    const auto& kept = saved["resume"]["room"]["state"];
    EXPECT_EQ(kept["entry"], "shop");
    EXPECT_EQ(kept["objects"]["key"]["shown"], false);
    // Loaded, the workshop stands as it was saved over the page of Hollin; its function ran again.
    const auto names = w.run.session->screens().names();
    ASSERT_EQ(names.size(), 2u);
    EXPECT_EQ(names[0], "system_view");
    auto* const room = w.room();
    ASSERT_NE(room, nullptr);
    EXPECT_TRUE(room->room().restored());
    EXPECT_FALSE(room->room().at(room->room().find("key")).record.shown);
    EXPECT_EQ(w.variable("mod.small-rooms.key"), 1);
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
