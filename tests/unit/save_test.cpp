#include "games/common/world/text_variables.h"
#include "games/common/world/world_save.h"

#include <gtest/gtest.h>
#include <map>
#include <stdexcept>
#include <string>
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

// ------------------------------------------------------------------------- variables of text

namespace {

/// The world of `sample_cluster` with a player whose variables are `numbers` and `texts`, saved.
save::json saved_with(const std::map<std::string, std::int64_t>& numbers, const text_map& texts) {
    entt::registry r;
    const auto systems = spawn_cluster(r, sample_cluster());
    const auto player = ensure_player(r, systems[0]);
    r.get<variables>(player).values = numbers;
    r.get<variables>(player).texts = texts;
    return save::write_save(r, world_serializers(), {});
}

/// The player's variables in `doc`, read back: or the error.
core::result<variables> read_variables(const save::json& doc) {
    entt::registry r;
    const auto read = save::read_save(doc, world_serializers(), r);
    if (!read)
        return std::unexpected(read.error());
    const auto players = r.view<player_tag, variables>();
    return r.get<variables>(*players.begin());
}

/// Where the player's variables are in a saved document of `saved_with`.
save::json& variables_in(save::json& doc) {
    for (auto& entity : doc["entities"])
        if (entity.contains("player_tag"))
            return entity["variables"];
    throw std::logic_error("no player");
}

} // namespace

TEST(save, keeps_a_variables_text_beside_the_numbers_and_reads_it_back) {
    const text_map texts{{"story.rival", "Corvane"},
                         {"story.empty", ""},
                         {"story.cafe", "caf\xC3\xA9 \xF0\x9F\x98\x80"},
                         {"story.quote", "\"\\\n\t\x01"}};
    auto doc = saved_with({{"gold", 12}}, texts);
    EXPECT_EQ(variables_in(doc)["story.rival"], "Corvane");
    EXPECT_EQ(variables_in(doc)["gold"], 12);
    const auto text = save::to_text(doc);
    const auto parsed = save::parse_text(text);
    ASSERT_TRUE(parsed);
    const auto back = read_variables(*parsed);
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_EQ(back->texts, texts);
    EXPECT_EQ(back->values, (std::map<std::string, std::int64_t>{{"gold", 12}}));
    // (Saved again, the same text.)
    entt::registry r;
    ASSERT_TRUE(save::read_save(*parsed, world_serializers(), r));
    EXPECT_EQ(save::to_text(save::write_save(r, world_serializers(), {})), text);
}

TEST(save, writes_a_variables_number_where_code_left_a_number_beside_its_text) {
    // (Code that writes numbers alone may put a number on a name that held text: the number is
    // what the name holds, and what is saved.)
    auto doc = saved_with({{"story.rival", 3}}, {{"story.rival", "Corvane"}});
    EXPECT_EQ(variables_in(doc)["story.rival"], 3);
    const auto back = read_variables(doc);
    ASSERT_TRUE(back);
    EXPECT_TRUE(back->texts.empty());
}

TEST(save, a_game_without_text_writes_its_variables_as_before) {
    const auto doc = saved_with({{"gold", 12}, {"species.2.met", 1}}, {});
    EXPECT_EQ(doc["version"], 2);
    // (The variables are an object of numbers alone, as every saved game had them.)
    auto copy = doc;
    EXPECT_EQ(variables_in(copy), (save::json{{"gold", 12}, {"species.2.met", 1}}));
}

TEST(save, refuses_a_saved_variable_that_is_neither_a_whole_number_nor_utf8_text) {
    const auto refused = [](const save::json& value) {
        auto doc = saved_with({}, {});
        variables_in(doc)["story.x"] = value;
        const auto back = read_variables(doc);
        return back ? std::string() : back.error().message;
    };
    for (const auto& bad : {save::json(2.5), save::json(true), save::json(nullptr),
                            save::json::array({1}), save::json{{"a", 1}}}) {
        const auto why = refused(bad);
        EXPECT_NE(why.find("'story.x' must be a whole number or a text"), std::string::npos)
            << bad.dump() << ": " << why;
        EXPECT_NE(why.find("component 'variables'"), std::string::npos) << why;
    }
    EXPECT_EQ(refused(save::json(std::string(4000, 'a'))), "");
    EXPECT_NE(refused(save::json(std::string(4001, 'a'))).find("at most 4000 letters"),
              std::string::npos);
    // (Text that is not UTF-8 cannot come out of the parser of a saved game's text: a document
    // made in hand, as a damaged reader might, is refused by the variables.)
    EXPECT_NE(refused(save::json(std::string("a\xFF"))).find("must be UTF-8"), std::string::npos);
    EXPECT_NE(refused(save::json(std::string("\xED\xA0\x80"))).find("must be UTF-8"),
              std::string::npos);
    EXPECT_FALSE(save::parse_text(R"({"format":"starspeed-save","x":")"
                                  "\xFF"
                                  R"("})"));
    // (Outside the macro: MSVC reads the escape in a raw string it is handed as a name.)
    const std::string lone_surrogate = R"({"format":"starspeed-save","x":"\ud800"})";
    EXPECT_FALSE(save::parse_text(lone_surrogate));
    // The variables must be an object.
    auto doc = saved_with({}, {});
    variables_in(doc) = save::json::array();
    EXPECT_FALSE(read_variables(doc));
}

TEST(save, refuses_more_variables_of_text_than_the_ceilings_allow) {
    auto doc = saved_with({}, {});
    auto& held = variables_in(doc);
    for (std::size_t i = 0; i < text_ceilings::count; ++i)
        held["t" + std::to_string(i)] = "";
    ASSERT_TRUE(read_variables(doc));
    held["one more"] = "";
    const auto many = read_variables(doc);
    ASSERT_FALSE(many);
    EXPECT_NE(many.error().message.find("4096 variables of text at the most"), std::string::npos)
        << many.error().message;
    held = save::json::object();
    // (4000 letters of four bytes: 16000 bytes each, 65 of them under 1 MiB, 66 past it.)
    std::string wide;
    for (int i = 0; i < 4000; ++i)
        wide += "\xF0\x9F\x98\x80";
    for (int i = 0; i < 65; ++i)
        held["w" + std::to_string(i)] = wide;
    ASSERT_TRUE(read_variables(doc));
    held["w65"] = wide;
    const auto big = read_variables(doc);
    ASSERT_FALSE(big);
    EXPECT_NE(big.error().message.find("1 MiB at the most"), std::string::npos)
        << big.error().message;
}

TEST(save, refuses_a_huge_or_deeply_nested_saved_text_without_running_out) {
    // A text of a megabyte of one variable, and objects nested past the ceiling inside the
    // variables: each refused, naming why, without a crash.
    auto doc = saved_with({}, {});
    variables_in(doc)["huge"] = std::string(4u << 20, 'a');
    const auto huge = read_variables(*save::parse_text(save::to_text(doc)));
    ASSERT_FALSE(huge);
    EXPECT_NE(huge.error().message.find("at most 4000 letters"), std::string::npos);
    std::string deep = save::to_text(saved_with({}, {}));
    const auto at = deep.find("\"variables\": {");
    ASSERT_NE(at, std::string::npos);
    std::string nest;
    for (int i = 0; i < 100000; ++i)
        nest += "{\"a\":";
    deep.insert(at + std::string("\"variables\": {").size(),
                "\"n\": " + nest + "1" + std::string(100000, '}') + ",");
    const auto nested = save::parse_text(deep);
    ASSERT_FALSE(nested);
    EXPECT_NE(nested.error().message.find("technical ceiling"), std::string::npos);
}

TEST(save, takes_random_damage_to_the_variables_without_a_crash) {
    // A few thousand saved games whose variables are made of random values of every kind: each is
    // read or refused, and what is read holds only whole numbers and UTF-8 within the ceilings.
    std::uint64_t seed = 0x9E3779B97F4A7C15ull;
    const auto next = [&] {
        seed ^= seed << 13, seed ^= seed >> 7, seed ^= seed << 17;
        return seed;
    };
    for (int round = 0; round < 3000; ++round) {
        auto doc = saved_with({}, {});
        auto& held = variables_in(doc);
        for (int k = static_cast<int>(next() % 6); k > 0; --k) {
            std::string name = "v" + std::to_string(next() % 8);
            switch (next() % 6) {
            case 0:
                held[name] = static_cast<std::int64_t>(next());
                break;
            case 1:
                held[name] = static_cast<double>(next() % 1000) / 7.0;
                break;
            case 2: {
                std::string bytes(next() % 24, '\0');
                for (auto& b : bytes)
                    b = static_cast<char>(next());
                held[name] = bytes;
                break;
            }
            case 3:
                held[name] = std::string(next() % 20000, 'z');
                break;
            case 4:
                held[name] = save::json::array({"x"});
                break;
            default:
                held[name] = nullptr;
            }
        }
        const auto back = read_variables(doc);
        if (!back)
            continue;
        for (const auto& [name, text] : back->texts) {
            EXPECT_TRUE(core::utf8_text(text));
            EXPECT_LE(text.size(), text_ceilings::bytes);
        }
    }
}

TEST(save, judges_the_texts_of_every_entity_together) {
    // Each entity within the ceilings, the world's texts together past them.
    entt::registry r;
    const auto systems = spawn_cluster(r, sample_cluster());
    for (const auto e : systems)
        for (int i = 0; i < 1500; ++i)
            r.get_or_emplace<variables>(e).texts["t" + std::to_string(i)] = "x";
    EXPECT_NE(world_texts_fault(r).find("4500 texts"), std::string::npos) << world_texts_fault(r);
    // (Through a saved game, each entity's variables are read; the world's are then refused.)
    const auto doc = save::write_save(r, world_serializers(), {});
    entt::registry loaded;
    ASSERT_TRUE(save::read_save(doc, world_serializers(), loaded));
    EXPECT_NE(world_texts_fault(loaded), "");
    // The bytes: names and texts counted; a text hidden by a number of its name is not.
    entt::registry bytes;
    const auto three = spawn_cluster(bytes, sample_cluster());
    for (const auto e : three)
        for (int i = 0; i < 25; ++i)
            bytes.get_or_emplace<variables>(e).texts["t" + std::to_string(i)] =
                std::string(16000 - 4, 'b');
    EXPECT_NE(world_texts_fault(bytes).find("1 MiB at the most"), std::string::npos);
    for (int i = 0; i < 10; ++i)
        bytes.get<variables>(three[0]).values["t" + std::to_string(i)] = 1;
    EXPECT_EQ(world_texts_fault(bytes), "");
}

TEST(save, refuses_a_saved_text_on_a_variable_the_program_keeps) {
    auto doc = saved_with({}, {});
    variables_in(doc)["species.2.met"] = "yes";
    const auto back = read_variables(doc);
    ASSERT_FALSE(back);
    EXPECT_NE(back.error().message.find("the program keeps as a whole number"), std::string::npos)
        << back.error().message;
}
