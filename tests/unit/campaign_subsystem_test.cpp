// The campaign cut into subsystems: the registry, the order they register in, the owner of each
// catalogue screen, and what each subsystem keeps.
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/subsystem.h"
#include "games/common/campaign/subsystem_services.h"
#include "games/common/pack/pack_game.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <filesystem>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

using namespace starspeed;
namespace sn = starspeed::games::common::subsystem_names;
using games::common::campaign;
using games::common::campaign_subsystem;
using games::common::subsystem_registry;

namespace {

/// A subsystem that is only a name and what it needs.
class named_part final : public campaign_subsystem {
public:
    named_part(std::string_view name, std::vector<std::string_view> needs)
        : name_(name), needs_(std::move(needs)) {}
    std::string_view name() const override { return name_; }
    std::vector<std::string_view> needs() const override { return needs_; }
    bool attached() const { return host_ != nullptr; }

private:
    std::string_view name_;
    std::vector<std::string_view> needs_;
};

/// The test pack's game, started.
struct started_game {
    vfs::vfs files;
    std::unique_ptr<campaign> game;
    started_game() {
        auto source =
            vfs::directory_source::open(std::string(STARSPEED_SOURCE_DIR) + "/tests/fixtures/pack");
        if (source)
            files.mount("pack", std::move(*source));
        const auto dir = test_files::temp_root() / "campaign_subsystem_test";
        std::filesystem::remove_all(dir);
        std::filesystem::create_directories(dir);
        auto loaded = games::pack::load_pack(files, dir);
        EXPECT_TRUE(loaded) << (loaded ? "" : loaded.error().message);
        if (loaded)
            game = std::move(loaded->campaign);
    }
};

/// What a vector of views holds, as strings (for the failure's message).
std::vector<std::string> strings_of(const std::vector<std::string_view>& views) {
    return {views.begin(), views.end()};
}

} // namespace

TEST(campaign_subsystem, a_registry_keeps_its_parts_in_the_order_they_were_added) {
    subsystem_registry registry;
    registry.add(std::make_unique<named_part>("one", std::vector<std::string_view>{}));
    registry.add(std::make_unique<named_part>("two", std::vector<std::string_view>{"one"}));
    registry.add(std::make_unique<named_part>("three", std::vector<std::string_view>{}));
    EXPECT_EQ(strings_of(registry.names()), (std::vector<std::string>{"one", "two", "three"}));
    EXPECT_EQ(registry.size(), 3u);
    ASSERT_NE(registry.find("two"), nullptr);
    EXPECT_EQ(registry.find("two")->name(), "two");
    EXPECT_EQ(registry.find("four"), nullptr);
    EXPECT_TRUE(registry.unmet_needs().empty());
}

TEST(campaign_subsystem, a_need_that_is_not_registered_is_named_with_its_part) {
    subsystem_registry registry;
    registry.add(std::make_unique<named_part>("fights", std::vector<std::string_view>{"ship"}));
    registry.add(std::make_unique<named_part>("mining", std::vector<std::string_view>{"trade"}));
    registry.add(std::make_unique<named_part>("trade", std::vector<std::string_view>{}));
    EXPECT_EQ(registry.unmet_needs(), (std::vector<std::string>{"fights needs ship"}));
}

TEST(campaign_subsystem, every_catalogue_screen_has_exactly_one_owner) {
    const auto names = campaign::screen_names();
    std::map<std::string, int> counted;
    for (const auto& [screen, owner] : games::common::screen_owners()) {
        ++counted[std::string(screen)];
        const bool a_subsystem = owner == sn::campaign_core || owner == sn::chart ||
                                 owner == sn::travel || owner == sn::ship || owner == sn::fights ||
                                 owner == sn::trade || owner == sn::mining || owner == sn::talks ||
                                 owner == sn::ending;
        EXPECT_TRUE(a_subsystem) << screen << " is owned by \"" << owner << "\"";
    }
    for (const auto& name : names)
        EXPECT_EQ(counted[name], 1)
            << "the screen " << name << " is in the owners' table " << counted[name] << " times";
    for (const auto& [screen, count] : counted)
        EXPECT_NE(std::ranges::find(names, screen), names.end())
            << "the owners' table has " << screen << ", which the catalogue does not";
    EXPECT_EQ(games::common::owner_of_screen("trade"), sn::trade);
    EXPECT_EQ(games::common::owner_of_screen("main_menu"), sn::campaign_core);
    EXPECT_EQ(games::common::owner_of_screen("no_such_screen"), "");
}

TEST(campaign_subsystem, a_campaign_registers_its_subsystems_in_the_fixed_order) {
    started_game g;
    ASSERT_TRUE(g.game);
    EXPECT_EQ(strings_of(g.game->subsystems().names()),
              (std::vector<std::string>{"chart", "travel", "ship", "fights", "trade", "mining",
                                        "talks", "ending"}));
    for (const auto name : g.game->subsystems().names()) {
        const auto* part = g.game->subsystem(name);
        ASSERT_NE(part, nullptr) << name;
        EXPECT_EQ(part->name(), name);
    }
    EXPECT_EQ(g.game->subsystem("core"), nullptr);
    EXPECT_TRUE(g.game->subsystems().unmet_needs().empty());
}

TEST(campaign_subsystem, the_subsystems_own_the_screens_the_table_gives_them_and_no_others) {
    started_game g;
    ASSERT_TRUE(g.game);
    std::set<std::string> owned;
    for (const auto name : g.game->subsystems().names())
        for (const auto screen : g.game->subsystem(name)->screens()) {
            EXPECT_TRUE(owned.insert(std::string(screen)).second) << screen << " is owned twice";
            EXPECT_EQ(games::common::owner_of_screen(screen), name);
        }
    for (const auto& [screen, owner] : games::common::screen_owners())
        EXPECT_EQ(owned.contains(std::string(screen)), owner != sn::campaign_core) << screen;
}

TEST(campaign_subsystem, each_subsystem_that_gives_a_service_is_the_one_that_keeps_what_it_gives) {
    started_game g;
    ASSERT_TRUE(g.game);
    ASSERT_TRUE(g.game->begin_new_game(1));
    auto* ship = dynamic_cast<games::common::ship_access*>(g.game->subsystem("ship"));
    auto* trade = dynamic_cast<games::common::trade_access*>(g.game->subsystem("trade"));
    auto* travel = dynamic_cast<games::common::travel_access*>(g.game->subsystem("travel"));
    auto* fights = dynamic_cast<games::common::cockpit_access*>(g.game->subsystem("fights"));
    ASSERT_NE(ship, nullptr);
    ASSERT_NE(trade, nullptr);
    ASSERT_NE(travel, nullptr);
    ASSERT_NE(fights, nullptr);
    // The campaign's own view of the ship is the one the subsystem keeps.
    EXPECT_EQ(&g.game->player_ship(), &ship->player_ship());
    EXPECT_NE(&ship->player_ship(), &ship->escape_ship());
    // The prices the campaign reads are the rows the subsystem keeps (the first row is species
    // 2's).
    trade->prices().resize(1);
    trade->prices().front().sells[0] = 7;
    ASSERT_NE(g.game->price_row_of(2), nullptr);
    EXPECT_EQ(g.game->price_row_of(2)->sells[0], 7);
    EXPECT_EQ(g.game->price_row_of(3), nullptr);
    // A new game has no journey under way.
    EXPECT_FALSE(travel->journey().active);
    // The subsystems that hold no service do not give one.
    EXPECT_EQ(dynamic_cast<games::common::ship_access*>(g.game->subsystem("talks")), nullptr);
}
