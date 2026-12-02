#include "games/common/world/world_save.h"

#include <gtest/gtest.h>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;

namespace {

content::cluster sample_cluster() {
    content::cluster c;
    for (int i = 0; i < 3; ++i) {
        content::star_system s;
        s.name = "SYSTEM " + std::to_string(i);
        s.x = static_cast<std::int16_t>(10 * i), s.y = -5, s.z = 40;
        s.species = static_cast<std::uint8_t>(i);
        s.trailer = {1, 0, 0, 0, 0, 2};
        s.deposits[3] = 4;
        s.state[0] = static_cast<std::uint8_t>(i);
        c.systems.push_back(s);
    }
    return c;
}

/// A component a mod might add.
struct cargo {
    int units = 0;
    std::string kind;
};

} // namespace

TEST(world, spawns_a_cluster_and_a_player) {
    entt::registry r;
    const auto systems = spawn_cluster(r, sample_cluster());
    ASSERT_EQ(systems.size(), 3u);
    EXPECT_EQ(r.get<star_system_info>(systems[1]).name, "SYSTEM 1");
    EXPECT_EQ(r.get<star_system_info>(systems[2]).x, 20);
    EXPECT_EQ(r.get<system_deposits>(systems[0]).slots[3], 4);
    EXPECT_EQ(r.get<system_state>(systems[2]).bytes[0], 2);
    const auto player = ensure_player(r, systems[0]);
    EXPECT_EQ(r.get<location>(player).system, systems[0]);
    EXPECT_EQ(ensure_player(r), player); // only one player
    r.get<variables>(player).values["standing.fel"] = 7;
    EXPECT_EQ(r.get<variables>(player).get("standing.fel"), 7);
    EXPECT_EQ(r.get<variables>(player).get("missing", -1), -1);
}

TEST(save, round_trips_the_world_including_references) {
    entt::registry r;
    const auto systems = spawn_cluster(r, sample_cluster());
    const auto player = ensure_player(r, systems[2]);
    r.get<variables>(player).values["gold"] = 1234567890123LL;
    const auto serializers = world_serializers();

    save::save_header header;
    header.game = "lightspeed-1990";
    header.tick = 4242;
    header.mods = {{"better-trade", "1.2.0"}};
    const auto doc = save::write_save(r, serializers, header);
    const auto text = save::to_text(doc);

    auto parsed = save::parse_text(text);
    ASSERT_TRUE(parsed);
    entt::registry loaded;
    auto h = save::read_save(*parsed, serializers, loaded);
    ASSERT_TRUE(h) << h.error().message;
    EXPECT_EQ(h->game, "lightspeed-1990");
    EXPECT_EQ(h->tick, 4242u);
    ASSERT_EQ(h->mods.size(), 1u);
    EXPECT_EQ(h->mods[0].id, "better-trade");

    EXPECT_EQ(loaded.view<star_system_info>().size(), 3u);
    const auto p = *loaded.view<player_tag>().begin();
    EXPECT_EQ(loaded.get<variables>(p).get("gold"), 1234567890123LL);
    // The player's location refers to the third system, whichever entity id it now has.
    EXPECT_EQ(loaded.get<star_system_info>(loaded.get<location>(p).system).name, "SYSTEM 2");
    EXPECT_EQ(loaded.get<system_deposits>(loaded.get<location>(p).system).slots[3], 4);
    // Saving the loaded world gives the same document.
    EXPECT_EQ(save::write_save(loaded, serializers, *h), doc);
}

TEST(save, extensions_can_save_their_own_components) {
    entt::registry r;
    const auto systems = spawn_cluster(r, sample_cluster());
    r.emplace<cargo>(systems[1], cargo{12, "ore"});

    auto serializers = world_serializers();
    serializers.add<cargo>(
        "cargo",
        [](const cargo& c, const save::entity_index&) {
            return save::json{{"units", c.units}, {"kind", c.kind}};
        },
        [](const save::json& j, const save::entity_index&) {
            return cargo{j.at("units").get<int>(), j.at("kind").get<std::string>()};
        });

    const auto doc = save::write_save(r, serializers, {});
    entt::registry loaded;
    ASSERT_TRUE(save::read_save(doc, serializers, loaded));
    int found = 0;
    for (auto e : loaded.view<cargo>()) {
        EXPECT_EQ(loaded.get<cargo>(e).units, 12);
        EXPECT_EQ(loaded.get<cargo>(e).kind, "ore");
        ++found;
    }
    EXPECT_EQ(found, 1);
}

TEST(save, data_of_unloaded_mods_survives_a_load_and_save) {
    entt::registry r;
    const auto systems = spawn_cluster(r, sample_cluster());
    r.emplace<cargo>(systems[0], cargo{3, "gas"});
    auto with_mod = world_serializers();
    with_mod.add<cargo>(
        "cargo",
        [](const cargo& c, const save::entity_index&) {
            return save::json{{"units", c.units}, {"kind", c.kind}};
        },
        [](const save::json& j, const save::entity_index&) {
            return cargo{j.at("units").get<int>(), j.at("kind").get<std::string>()};
        });
    const auto doc = save::write_save(r, with_mod, {});

    // Load without the mod: the cargo data is kept aside...
    const auto without_mod = world_serializers();
    entt::registry loaded;
    ASSERT_TRUE(save::read_save(doc, without_mod, loaded));
    EXPECT_EQ(loaded.view<cargo>().size(), 0u);
    EXPECT_EQ(loaded.view<save::unknown_components>().size(), 1u);
    // ...and written back when the game is saved again, so the mod's data is not lost.
    const auto resaved = save::write_save(loaded, without_mod, {});
    EXPECT_EQ(resaved, doc);
    // Loading with the mod again restores the component.
    entt::registry restored;
    ASSERT_TRUE(save::read_save(resaved, with_mod, restored));
    EXPECT_EQ(restored.view<cargo>().size(), 1u);
}

TEST(save, rejects_files_of_the_wrong_kind_or_version) {
    entt::registry r;
    const auto serializers = world_serializers();
    EXPECT_EQ(save::read_save(save::json::object(), serializers, r).error().code,
              core::errc::bad_format);
    EXPECT_FALSE(save::read_save(save::json{{"format", "other"}}, serializers, r));
    auto doc = save::write_save(r, serializers, {});
    doc["version"] = save::save_format_version + 1;
    const auto newer = save::read_save(doc, serializers, r);
    ASSERT_FALSE(newer);
    EXPECT_EQ(newer.error().code, core::errc::unsupported);
    doc["version"] = 0;
    EXPECT_FALSE(save::read_save(doc, serializers, r));
    EXPECT_FALSE(save::parse_text("{ not json"));
}

TEST(save, reports_which_component_is_damaged) {
    entt::registry r;
    spawn_cluster(r, sample_cluster());
    const auto serializers = world_serializers();
    auto doc = save::write_save(r, serializers, {});
    doc["entities"][1]["system_deposits"] =
        save::json(std::vector<int>(33, 1)); // more than a game may declare
    entt::registry loaded;
    const auto result = save::read_save(doc, serializers, loaded);
    ASSERT_FALSE(result);
    EXPECT_NE(result.error().message.find("system_deposits"), std::string::npos);
    EXPECT_NE(result.error().message.find("entity 1"), std::string::npos);
}
