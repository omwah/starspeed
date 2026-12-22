// The player's ship behind the ship model: the original games' ship answers through the interface
// exactly as its own routines do, and a ship of a game's own shape (`rules/ship.json`) fights, is
// hit, pays a demand and is saved and read back, with the arithmetic of the game's ship rules.
#include "cockpit_test_assets.h"
#include "core/rng.h"
#include "ext/context.h"
#include "ext/event_bus.h"
#include "ext/registry.h"
#include "games/builtin_modules.h"
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/default_rules.h"
#include "games/common/campaign/game_data_files.h"
#include "games/common/campaign/ship_mirror.h"
#include "games/common/campaign/subsystem_services.h"
#include "games/common/campaign/travel.h"
#include "games/common/combat/ship_model.h"
#include "games/common/combat/ship_shape.h"
#include "games/common/combat/ship_systems.h"
#include "games/common/hooks/combat_rules.h"
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/ship_rules.h"
#include "games/common/pack/pack_game.h"
#include "games/common/screens/cockpit_instruments.h"
#include "games/common/screens/cockpit_layout_json.h"
#include "games/common/screens/cockpit_panel.h"
#include "games/common/ui/ui.h"
#include "render/indexed_renderer.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <gtest/gtest.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;
using combat::declared_ship;
using combat::ship_systems;

const std::array<std::uint8_t, 16> hit_table{0, 1, 2, 3, 4, 0, 1, 2, 3, 4, 0, 1, 2, 3, 4, 0};

// ---------------------------------------------------------------------------------------------
// The original games' ship through the interface.

/// What a ship holds, as bytes and numbers, to compare two of them.
struct snapshot {
    std::array<std::uint8_t, ship_systems::length> raw;
    std::array<std::uint8_t, ship_systems::kinds> kinds;
    std::array<std::int16_t, ship_systems::spare_cells> spares;
    std::array<std::int16_t, 8> flash;
    int last_hit, panels_broken;
    bool operator==(const snapshot&) const = default;
};
snapshot snap(const ship_systems& s) {
    return {s.raw, s.kind_counts, s.spares, s.flash, s.last_hit, s.panels_broken};
}

/// One step of a recorded run: what happens to the ship, by number.
struct step {
    enum kind {
        hit,
        upset,
        jettison,
        strip,
        surrender,
        take,
        strip_group,
        restore,
        add_spare,
        break_panel,
        mend
    } what;
    int a = 0, b = 0;
};

/// A run of hits, demands and talks, as a long fight and its aftermath would deal them.
std::vector<step> recorded_run() {
    std::vector<step> run;
    for (int i = 0; i < 40; ++i) {
        run.push_back({step::hit, 1 + (i * 7) % 23, 0});
        if (i % 5 == 0)
            run.push_back({step::upset, 1 + i % 4, 0});
        if (i % 6 == 1)
            run.push_back({step::jettison, 1 + (i * 3) % 9, 0});
        if (i % 7 == 2)
            run.push_back({step::break_panel, 0, 0});
        if (i % 9 == 3)
            run.push_back({step::add_spare, i % 17, 1 + i % 3});
        if (i % 11 == 4)
            run.push_back({step::take, i % 5, i % 7});
        if (i % 13 == 5)
            run.push_back({step::restore, i % 5, 0});
        if (i % 17 == 6)
            run.push_back({step::strip_group, i % 5, 0});
        if (i % 19 == 7)
            run.push_back({step::surrender, 0, 0});
    }
    run.push_back({step::strip, 0, 0});
    run.push_back({step::mend, 0, 0});
    return run;
}

TEST(ship_model, the_original_ship_answers_through_the_interface_as_its_own_routines_do) {
    for (const std::uint32_t seed : {1u, 7u, 1234u, 99999u}) {
        ship_systems direct = ship_systems::gifted(hit_table);
        combat::ship_holder held{ship_systems(direct)};
        ASSERT_NE(held.systems(), nullptr);
        core::msc_lcg rng_direct(seed), rng_held(seed);
        int number = 0;
        for (const auto& s : recorded_run()) {
            ++number;
            const auto at = "seed " + std::to_string(seed) + " step " + std::to_string(number);
            int left_direct = 0, left_held = 0;
            switch (s.what) {
            case step::hit:
                left_direct = direct.hit(combat::hit_effect::breaks, s.a, rng_direct);
                left_held = held->hit(combat::hit_effect::breaks, s.a, rng_held);
                break;
            case step::upset:
                left_direct = direct.hit(combat::hit_effect::upsets, s.a, rng_direct);
                left_held = held->hit(combat::hit_effect::upsets, s.a, rng_held);
                break;
            case step::jettison:
                left_direct = direct.jettison(s.a, rng_direct);
                left_held = held->jettison(s.a, rng_held);
                break;
            case step::strip:
                direct.strip(rng_direct);
                held->strip(rng_held);
                break;
            case step::surrender:
                direct.surrender_set();
                held->surrender();
                break;
            case step::take:
                direct.take(s.a, s.b);
                held->take(s.a, s.b);
                break;
            case step::strip_group:
                direct.strip_group(s.a);
                held->strip_bay(s.a);
                break;
            case step::restore:
                direct.restore(s.a);
                held->restore(s.a);
                break;
            case step::add_spare:
                direct.add_spare(s.a, s.b);
                held->add_spare(s.a, s.b);
                break;
            case step::break_panel:
                left_direct = direct.break_panel(rng_direct);
                left_held = held->break_panel(rng_held);
                break;
            case step::mend:
                direct.mend_panels();
                held->mend_panels();
                break;
            }
            ASSERT_EQ(left_direct, left_held) << at;
            ASSERT_TRUE(snap(direct) == snap(*held.systems())) << at;
            // (The draws are the same in number and order: the generators stay in step.)
            ASSERT_EQ(rng_direct.state(), rng_held.state()) << at;
            // (And what the fittings give is what the routines say.)
            ASSERT_EQ(held->main_gun_delay(), direct.main_gun_delay()) << at;
            ASSERT_EQ(held->main_gun_damage(), direct.main_gun_damage()) << at;
            ASSERT_EQ(held->power_capacity(), direct.power_capacity()) << at;
            ASSERT_EQ(held->shield_front(), direct.shield_front()) << at;
            ASSERT_EQ(held->shield_back(), direct.shield_back()) << at;
            ASSERT_EQ(held->drive_working(), direct.working_in_fourth_group()) << at;
            ASSERT_EQ(held->fitted_count(), direct.fitted_count()) << at;
            ASSERT_EQ(held->last_hit(), direct.last_hit) << at;
            ASSERT_EQ(held->plating(), direct.armour()) << at;
            ASSERT_EQ(held->panels_broken(), direct.panels_broken) << at;
        }
    }
}

TEST(ship_model, the_original_ship_has_its_five_groups_and_every_slot_of_them) {
    combat::ship_holder held{ship_systems::gifted(hit_table)};
    ASSERT_EQ(held->bay_count(), 5);
    int slots = 0;
    for (int bay = 0; bay < held->bay_count(); ++bay) {
        EXPECT_EQ(held->socket_count(bay), ship_systems::group_size[static_cast<std::size_t>(bay)]);
        slots += held->socket_count(bay);
    }
    EXPECT_EQ(slots, 55);
    EXPECT_EQ(held->socket_count(5), 0);
    EXPECT_FALSE(held->is_fitted(0, 10));
    EXPECT_TRUE(held->is_fitted(0, 9));
    EXPECT_TRUE(held->is_working(4, 6));
    EXPECT_FALSE(held->was_hit(4, 6));
    EXPECT_EQ(held->declared(), nullptr);
    EXPECT_FALSE(held->fuel_for(50).has_value()); // (the travel rules say, from the working pairs)
}

TEST(ship_model, a_copy_of_the_holder_is_a_copy_of_the_ship) {
    combat::ship_holder first{ship_systems::gifted(hit_table)};
    combat::ship_holder second = first;
    core::msc_lcg rng(3);
    first->hit(combat::hit_effect::breaks, 12, rng);
    EXPECT_FALSE(snap(*first.systems()) == snap(*second.systems()));
    second = first;
    EXPECT_TRUE(snap(*first.systems()) == snap(*second.systems()));
    // (And the gifted ship is the one the species give, whole.)
    const auto gift = first->gifted();
    ASSERT_NE(gift->systems(), nullptr);
    EXPECT_TRUE(snap(*gift->systems()) == snap(ship_systems::gifted(first.systems()->picks)));
}

TEST(ship_model, the_combat_rules_hit_the_original_ship_as_they_always_have) {
    const auto services = common::default_rules();
    const auto& rules = *ext::service_ref<hooks::combat_rules>(*services);
    ship_systems direct = ship_systems::gifted(hit_table);
    combat::ship_holder held{ship_systems(direct)};
    core::msc_lcg a(5), b(5);
    for (int i = 0; i < 10; ++i) {
        const int one = rules.systems_hit(direct, 3, combat::hit_effect::breaks, 9 + i, a);
        const int other = rules.ship_hit(*held, 3, combat::hit_effect::breaks, 9 + i, b);
        EXPECT_EQ(one, other);
        EXPECT_TRUE(snap(direct) == snap(*held.systems()));
    }
}

// ---------------------------------------------------------------------------------------------
// A ship of a game's own shape.

/// Items: six parts a ship fits (two kinds of plating-free part per bay), the tank's contents and
/// one carried good.
const char* const items_text = R"({"items": [
  {"id": "coil", "family": "parts", "kind": "fitted"},
  {"id": "bell", "family": "parts", "kind": "fitted"},
  {"id": "lens", "family": "parts", "kind": "fitted"},
  {"id": "cell", "family": "parts", "kind": "fitted"},
  {"id": "eye", "family": "parts", "kind": "fitted"},
  {"id": "vane", "family": "parts", "kind": "fitted"},
  {"id": "fuel", "family": "parts", "kind": "tank"},
  {"id": "ice", "family": "goods", "kind": "carried"}]})";

/// Three bays of 4, 3 and 2 sockets, and a ship fitted in all but one socket.
const char* const ship_text = R"({
  "bays": [
    {"name": "drive", "sockets": [{"takes": ["coil", "bell"], "repeat": 4}]},
    {"name": "lance", "sockets": [{"takes": ["lens"], "repeat": 2}, {"takes": ["lens", "eye"]}]},
    {"name": "power", "sockets": [{"takes": ["cell"]}, {"takes": ["cell", "vane"]}]}
  ],
  "new_ship": {
    "fitted": {"drive": ["coil", "bell", "coil", "bell"], "lance": ["lens", "lens"], "power": ["cell", "vane"]},
    "spares": {"coil": 2, "lens": 1},
    "plating": 3
  },
  "hit_table": ["drive", "drive", "lance", "power"]
})";

hooks::game_data game_with(std::string_view ship, const char* items = items_text) {
    hooks::game_data data;
    EXPECT_TRUE(common::add_game_data(data, common::items_file, items));
    const auto added = common::add_game_data(data, common::ship_file, ship);
    EXPECT_TRUE(added) << (added ? "" : added.error().message);
    return data;
}

/// The refusal text of a ship file (empty: it was read).
std::string refusal(std::string_view ship) {
    hooks::game_data data;
    EXPECT_TRUE(common::add_game_data(data, common::items_file, items_text));
    const auto before = data.ship;
    const auto added = common::add_game_data(data, common::ship_file, ship);
    if (added) {
        return {};
    }
    EXPECT_TRUE(data.ship == before);
    EXPECT_EQ(data.ship_layout, nullptr);
    return added.error().message;
}

/// Rules that give the arithmetic a game of its own would: standard's, counted by the test.
struct counting_rules final : combat::ship_rules {
    mutable int hits = 0, demands = 0;
    int gun_delay(const declared_ship& s) const override { return 1000 - 100 * s.working_in(0); }
    int gun_damage(const declared_ship& s) const override { return 7 + s.working_in(1); }
    int power_capacity(const declared_ship& s) const override { return 20 * s.working_in(2); }
    int shield_front(const declared_ship&) const override { return 1; }
    int shield_back(const declared_ship&) const override { return 2; }
    int drive_working(const declared_ship& s) const override { return s.working_in(0); }
    int fuel_for(const declared_ship& s, int length) const override {
        return s.working_in(0) == 0 ? 9999 : length * 4 / s.working_in(0);
    }
    int hit(declared_ship& s, combat::hit_effect e, int amount, core::rng& rng) const override {
        ++hits;
        return combat::standard_ship::hit(s, e, amount, rng);
    }
    int demand(declared_ship& s, int count, core::rng& rng) const override {
        ++demands;
        return combat::standard_ship::demand(s, count, rng);
    }
    void strip(declared_ship& s, core::rng& rng) const override {
        combat::standard_ship::strip(s, rng);
    }
    void surrender(declared_ship& s) const override { combat::standard_ship::surrender(s); }
    void restore(declared_ship& s, int bay) const override {
        combat::standard_ship::restore(s, bay);
    }
};

TEST(ship_shape, is_the_original_games_unless_the_game_gives_another) {
    const hooks::game_data data;
    EXPECT_FALSE(data.ship.declared);
    EXPECT_FALSE(data.ship.complete());
    EXPECT_EQ(data.ship_layout, nullptr);
    // (The original games' ship is the model of the original's routines.)
    EXPECT_EQ(combat::ship_holder().systems()->raw[0], 0);
    EXPECT_EQ(combat::ship_holder()->bay_count(), 5);
}

TEST(ship_shape, a_file_gives_bays_sockets_what_they_take_and_a_new_ships_stores) {
    const auto data = game_with(ship_text);
    ASSERT_TRUE(data.ship.complete());
    ASSERT_NE(data.ship_layout, nullptr);
    const auto& layout = *data.ship_layout;
    ASSERT_EQ(layout.bays.size(), 3u);
    EXPECT_EQ(layout.socket_count(0), 4);
    EXPECT_EQ(layout.socket_count(1), 3);
    EXPECT_EQ(layout.socket_count(2), 2);
    EXPECT_EQ(layout.total_sockets(), 9);
    EXPECT_EQ(layout.bays[0].name, "drive");
    // (A socket takes the items of the ids it names, by their numbers in the game's list.)
    EXPECT_EQ(layout.bays[0].sockets[3].takes, (std::vector<int>{0, 1}));
    EXPECT_EQ(layout.bays[1].sockets[2].takes, (std::vector<int>{2, 4}));
    EXPECT_EQ(layout.new_fitted[0], (std::vector<int>{0, 1, 0, 1}));
    EXPECT_EQ(layout.new_fitted[1], (std::vector<int>{2, 2, -1}));
    EXPECT_EQ(layout.new_spares[0], 2);
    EXPECT_EQ(layout.new_spares[2], 1);
    EXPECT_EQ(layout.plating, 3);
    EXPECT_EQ(layout.hit_table, (std::vector<int>{0, 0, 1, 2}));
    // (The parts a ship fits are the game's fitted items, not the tank's or the carried good's.)
    EXPECT_EQ(layout.parts, (std::vector<int>{0, 1, 2, 3, 4, 5}));
}

TEST(ship_shape, a_bad_file_is_refused_naming_the_file_and_the_place_and_changes_nothing) {
    using nlohmann::json;
    const auto base = json::parse(ship_text);
    const auto with = [&](const std::function<void(json&)>& change) {
        auto copy = base;
        change(copy);
        return refusal(copy.dump());
    };
    EXPECT_EQ(refusal(ship_text), "");
    EXPECT_NE(refusal("[]").find("the file"), std::string::npos);
    EXPECT_NE(refusal("{}").find("bays"), std::string::npos);
    EXPECT_NE(with([](json& j) { j["extra"] = 1; }).find("extra"), std::string::npos);
    EXPECT_NE(with([](json& j) { j["bays"] = json::array(); }).find("bays"), std::string::npos);
    EXPECT_NE(with([](json& j) { j["bays"][1]["name"] = "drive"; }).find("twice"),
              std::string::npos);
    EXPECT_NE(with([](json& j) { j["bays"][1]["name"] = "Bad Name"; }).find("name"),
              std::string::npos);
    EXPECT_NE(with([](json& j) { j["bays"][0]["sockets"] = json::array(); }).find("sockets"),
              std::string::npos);
    EXPECT_NE(with([](json& j) { j["bays"][0]["sockets"][0]["repeat"] = 0; }).find("repeat"),
              std::string::npos);
    EXPECT_NE(with([](json& j) { j["bays"][0]["sockets"][0]["repeat"] = 65; }).find("repeat"),
              std::string::npos);
    EXPECT_NE(
        with([](json& j) { j["bays"][0]["sockets"][0]["takes"] = json::array(); }).find("takes"),
        std::string::npos);
    EXPECT_NE(
        with([](json& j) { j["bays"][0]["sockets"][0]["takes"] = {"coil", "coil"}; }).find("twice"),
        std::string::npos);
    EXPECT_NE(
        with([](json& j) { j["bays"][0]["sockets"][0]["takes"] = {"nothing"}; }).find("nothing"),
        std::string::npos);
    // (The tank's contents and the carried good are no parts of a ship.)
    EXPECT_NE(with([](json& j) { j["bays"][0]["sockets"][0]["takes"] = {"fuel"}; }).find("fuel"),
              std::string::npos);
    EXPECT_NE(with([](json& j) { j["bays"][0]["sockets"][0]["takes"] = {"ice"}; }).find("ice"),
              std::string::npos);
    EXPECT_NE(
        with([](json& j) { j["new_ship"]["fitted"]["nowhere"] = json::array(); }).find("nowhere"),
        std::string::npos);
    EXPECT_NE(with([](json& j) {
                  j["new_ship"]["fitted"]["power"] = {"cell", "cell", "cell"};
              }).find("power"),
              std::string::npos);
    // (A part fitted where the socket does not take it.)
    EXPECT_NE(
        with([](json& j) { j["new_ship"]["fitted"]["power"] = {"lens", "cell"}; }).find("lens"),
        std::string::npos);
    EXPECT_NE(with([](json& j) { j["new_ship"]["spares"]["ice"] = 1; }).find("ice"),
              std::string::npos);
    EXPECT_NE(with([](json& j) { j["new_ship"]["spares"]["coil"] = 32768; }).find("coil"),
              std::string::npos);
    EXPECT_NE(with([](json& j) { j["new_ship"]["plating"] = -1; }).find("plating"),
              std::string::npos);
    EXPECT_NE(with([](json& j) { j["hit_table"] = {"nowhere"}; }).find("nowhere"),
              std::string::npos);
    EXPECT_NE(with([](json& j) { j["hit_table"] = json::array(); }).find("hit_table"),
              std::string::npos);
    // The practice stores.
    EXPECT_EQ(with([](json& j) { j["practice"] = {{"craft", 20}, {"stores", {{"coil", 5}}}}; }),
              "");
    EXPECT_NE(with([](json& j) { j["practice"] = 1; }).find("practice"), std::string::npos);
    EXPECT_NE(with([](json& j) { j["practice"]["stores"]["ice"] = 1; }).find("ice"),
              std::string::npos);
    EXPECT_NE(with([](json& j) { j["practice"]["extra"] = 1; }).find("extra"), std::string::npos);
    EXPECT_NE(with([](json& j) { j["practice"]["craft"] = -1; }).find("craft"), std::string::npos);
    EXPECT_NE(with([](json& j) { j["practice"]["craft"] = 32768; }).find("craft"),
              std::string::npos);
    EXPECT_NE(with([](json& j) { j["practice"]["stores"]["nothing"] = 1; }).find("nothing"),
              std::string::npos);
    EXPECT_NE(with([](json& j) { j["practice"]["stores"]["coil"] = 32768; }).find("coil"),
              std::string::npos);
    // (Every refusal names the file.)
    EXPECT_NE(refusal("{}").find("rules/ship.json"), std::string::npos);
}

TEST(ship_shape, the_counts_are_bounded_where_the_file_is_read) {
    using nlohmann::json;
    json many = json::object();
    many["bays"] = json::array();
    for (int i = 0; i <= combat::ship_shape::most_bays; ++i)
        many["bays"].push_back(
            {{"name", "b" + std::to_string(i)}, {"sockets", {{{"takes", {"coil"}}}}}});
    EXPECT_NE(refusal(many.dump()).find("bays"), std::string::npos);
    // (A bay of more sockets than a bay holds, made by runs.)
    json long_bay = {
        {"bays",
         {{{"name", "a"},
           {"sockets", {{{"takes", {"coil"}}, {"repeat", 64}}, {{"takes", {"coil"}}}}}}}}};
    EXPECT_NE(refusal(long_bay.dump()).find("sockets"), std::string::npos);
    // (More sockets in all than a ship holds.)
    json wide = json::object();
    wide["bays"] = json::array();
    for (int i = 0; i < 5; ++i)
        wide["bays"].push_back({{"name", "b" + std::to_string(i)},
                                {"sockets", {{{"takes", {"coil"}}, {"repeat", 64}}}}});
    EXPECT_NE(refusal(wide.dump()).find("sockets"), std::string::npos);
    // (A file too long to be a ship is refused before it is parsed.)
    EXPECT_NE(refusal(std::string(70000, ' ')).find("too long"), std::string::npos);
    // (And the ship's items must be known before the ship: a file with none is refused.)
    hooks::game_data bare;
    EXPECT_FALSE(common::add_game_data(bare, common::ship_file, ship_text));
}

TEST(ship_shape, a_mod_cannot_change_the_ship) {
    hooks::game_data data;
    ASSERT_TRUE(common::add_game_data(data, common::items_file, items_text));
    EXPECT_FALSE(common::add_mod_data(data, common::ship_file, ship_text));
}

TEST(ship_shape, the_schema_names_the_keys_and_bounds_the_reader_has) {
    std::ifstream in(std::string(STARSPEED_SOURCE_DIR) + "/docs/modding/schemas/ship.schema.json");
    ASSERT_TRUE(in);
    const auto schema = nlohmann::json::parse(in);
    EXPECT_EQ(schema.at("additionalProperties"), false);
    EXPECT_EQ(schema.at("required"), nlohmann::json::array({"bays"}));
    const auto& props = schema.at("properties");
    EXPECT_EQ(props.at("bays").at("maxItems"), combat::ship_shape::most_bays);
    const auto& bay = props.at("bays").at("items").at("properties");
    EXPECT_EQ(bay.at("sockets").at("maxItems"), combat::ship_shape::most_sockets_in_bay);
    const auto& socket = bay.at("sockets").at("items").at("properties");
    EXPECT_EQ(socket.at("takes").at("maxItems"), combat::ship_shape::most_takes);
    EXPECT_EQ(socket.at("repeat").at("maximum"), combat::ship_shape::most_sockets_in_bay);
    EXPECT_EQ(props.at("hit_table").at("maxItems"), combat::ship_shape::most_hit_table);
    const auto& roles = props.at("roles").at("properties");
    EXPECT_EQ(roles.at("gauges").at("maxItems"), combat::ship_shape::most_gauges);
    EXPECT_EQ(roles.at("lights").at("maxItems"), combat::ship_shape::most_lights);
    EXPECT_EQ(roles.at("turret").at("properties").at("heavy").at("maxItems"),
              combat::ship_shape::most_heavy);
    EXPECT_EQ(roles.at("refit").at("properties").at("spares").at("maxItems"),
              combat::ship_shape::most_refit_spares);
    EXPECT_EQ(roles.size(), 7u);
    EXPECT_EQ(props.at("new_ship").at("properties").at("plating").at("maximum"),
              combat::ship_shape::most_count);
}

TEST(ship_model, a_ship_of_the_games_own_shape_is_fitted_as_a_new_ship_is) {
    const auto data = game_with(ship_text);
    const counting_rules rules;
    combat::declared_ship_model ship(data.ship_layout, rules);
    ASSERT_NE(ship.declared(), nullptr);
    EXPECT_EQ(ship.systems(), nullptr);
    EXPECT_EQ(ship.bay_count(), 3);
    EXPECT_EQ(ship.socket_count(0), 4);
    EXPECT_EQ(ship.socket_count(3), 0);
    EXPECT_EQ(ship.fitted_count(), 8);
    EXPECT_TRUE(ship.is_fitted(1, 1));
    EXPECT_FALSE(ship.is_fitted(1, 2));
    EXPECT_TRUE(ship.is_working(0, 3));
    EXPECT_FALSE(ship.was_hit(0, 3));
    EXPECT_EQ(ship.plating(), 3);
    // What the fittings give is what the game's rules say of them.
    EXPECT_EQ(ship.main_gun_delay(), 600);
    EXPECT_EQ(ship.main_gun_damage(), 9);
    EXPECT_EQ(ship.power_capacity(), 40);
    EXPECT_EQ(ship.shield_front(), 1);
    EXPECT_EQ(ship.shield_back(), 2);
    EXPECT_EQ(ship.drive_working(), 4);
    EXPECT_EQ(ship.fuel_for(100), std::optional<int>(100));
    // (The ship has no places on its panels for a ram to break.)
    core::msc_lcg rng(1);
    EXPECT_EQ(ship.break_panel(rng), -1);
    EXPECT_EQ(ship.panels_broken(), 0);
}

TEST(ship_model, a_hit_knocks_parts_out_of_a_bay_then_the_plating_then_the_spares) {
    const auto data = game_with(ship_text);
    const counting_rules rules;
    combat::declared_ship_model ship(data.ship_layout, rules);
    core::msc_lcg rng(11);
    int broken = 0;
    // Hits of one point each break one part, until the bay picked has none.
    for (int i = 0; i < 40 && ship.plating() == 3; ++i) {
        const int before = ship.fitted_count();
        const int left = ship.hit(combat::hit_effect::breaks, 1, rng);
        EXPECT_EQ(left, 0);
        if (ship.plating() == 3) {
            EXPECT_EQ(ship.fitted_count(), before - 1);
            ++broken;
            const int bay = ship.last_hit();
            ASSERT_LT(bay, 3);
            // (What was knocked out is marked, and does not work.)
            bool marked = false;
            for (int s = 0; s < ship.socket_count(bay); ++s)
                if (ship.was_hit(bay, s)) {
                    marked = true;
                    EXPECT_FALSE(ship.is_fitted(bay, s));
                    EXPECT_FALSE(ship.is_working(bay, s));
                }
            EXPECT_TRUE(marked);
        }
    }
    EXPECT_GT(broken, 0);
    EXPECT_GT(rules.hits, 0);
    // One big hit breaks all there is to break, and the plating and spares, and says what is left
    // over.
    const int total = ship.fitted_count() + ship.plating() + 3;
    const int left = ship.hit(combat::hit_effect::breaks, total + 5, rng);
    EXPECT_GE(left, 5);
    EXPECT_EQ(ship.plating(), 0);
    // (Only the bay picked gave its parts: others may remain.)
    EXPECT_LE(ship.declared()->reserves(), 0);
}

TEST(ship_model, a_hit_that_upsets_turns_parts_over_and_back) {
    const auto data = game_with(ship_text);
    const counting_rules rules;
    combat::declared_ship_model ship(data.ship_layout, rules);
    core::msc_lcg rng(2);
    const int fitted = ship.fitted_count();
    EXPECT_EQ(ship.hit(combat::hit_effect::upsets, 2, rng), 2);
    EXPECT_LT(ship.fitted_count(), fitted);
    // Every part put back is a part taken before: upsets never change the number of parts for good.
    for (int i = 0; i < 200; ++i)
        ship.hit(combat::hit_effect::upsets, 1, rng);
    EXPECT_LE(ship.fitted_count(), fitted + 1);
}

TEST(ship_model, a_demand_takes_the_plating_and_spares_first_then_parts_it_does_not_mark_as_hit) {
    const auto data = game_with(ship_text);
    const counting_rules rules;
    combat::declared_ship_model ship(data.ship_layout, rules);
    core::msc_lcg rng(4);
    // Three plating and three spares are six: a demand for five is met from them alone.
    EXPECT_EQ(ship.jettison(5, rng), 0);
    EXPECT_EQ(ship.fitted_count(), 8);
    EXPECT_EQ(ship.plating(), 0);
    EXPECT_EQ(ship.declared()->reserves(), 1);
    // The rest comes from the parts, and a part that is asked for is not marked as hit.
    EXPECT_EQ(ship.jettison(1, rng), 0);
    EXPECT_EQ(ship.jettison(1, rng), 0);
    EXPECT_EQ(ship.fitted_count(), 7);
    for (int bay = 0; bay < 3; ++bay)
        for (int s = 0; s < ship.socket_count(bay); ++s)
            EXPECT_FALSE(ship.was_hit(bay, s));
    EXPECT_EQ(rules.demands, 3);
    // A demand for more than there is says how many could not be found (the bay picked is drained).
    EXPECT_GT(ship.jettison(100, rng), 0);
}

TEST(ship_model, a_talk_takes_and_restores_what_the_games_rules_say) {
    const auto data = game_with(ship_text);
    const counting_rules rules;
    combat::declared_ship_model ship(data.ship_layout, rules);
    ship.take(0, 1);
    EXPECT_FALSE(ship.is_fitted(0, 1));
    EXPECT_FALSE(ship.is_working(0, 1));
    ship.take(0, 99); // (no such place: nothing happens)
    ship.strip_bay(1);
    EXPECT_FALSE(ship.is_fitted(1, 0));
    EXPECT_FALSE(ship.is_fitted(1, 1));
    ship.restore(1);
    EXPECT_TRUE(ship.is_fitted(1, 2)); // (every socket fitted, with the first part it takes)
    EXPECT_EQ(ship.declared()->bays[1][2].part, 2);
    ship.surrender();
    EXPECT_FALSE(ship.is_fitted(2, 0));
    EXPECT_TRUE(ship.was_hit(2, 0));
    core::msc_lcg rng(6);
    ship.strip(rng);
    EXPECT_EQ(ship.fitted_count(), 0);
    EXPECT_EQ(ship.declared()->reserves(), 0);
    // A part picked up joins the spares; an item the ship does not fit is ignored.
    ship.add_spare(3, 2);
    ship.add_spare(7, 5);
    ship.add_spare(99, 1);
    EXPECT_EQ(ship.declared()->spares[3], 2);
    EXPECT_EQ(ship.declared()->reserves(), 2);
    ship.set_plating(4);
    EXPECT_EQ(ship.plating(), 4);
    // The ship a species gives is fitted all through.
    const auto gift = ship.gifted();
    EXPECT_EQ(gift->fitted_count(), 9);
}

TEST(ship_model, a_ship_is_written_and_read_back_whole_and_a_bad_text_is_refused) {
    const auto data = game_with(ship_text);
    const counting_rules rules;
    combat::declared_ship_model ship(data.ship_layout, rules);
    core::msc_lcg rng(9);
    ship.hit(combat::hit_effect::breaks, 3, rng);
    ship.jettison(4, rng);
    ship.add_spare(4, 2);
    const auto text = combat::write_ship(*ship.declared());
    auto back = combat::read_ship(data.ship_layout, text);
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_EQ(combat::write_ship(*back), text);
    for (int bay = 0; bay < 3; ++bay)
        for (int s = 0; s < ship.socket_count(bay); ++s) {
            EXPECT_EQ(back->bays[static_cast<std::size_t>(bay)][static_cast<std::size_t>(s)].part,
                      ship.declared()
                          ->bays[static_cast<std::size_t>(bay)][static_cast<std::size_t>(s)]
                          .part);
            EXPECT_EQ(back->bays[static_cast<std::size_t>(bay)][static_cast<std::size_t>(s)].hit,
                      ship.was_hit(bay, s));
        }
    EXPECT_EQ(back->spares, ship.declared()->spares);
    EXPECT_EQ(back->plating, ship.plating());
    EXPECT_EQ(back->last_hit, ship.last_hit());
    // (A ship read back is a ship that can be played on, and a copy of it is a copy.)
    combat::declared_ship_model again(*back, rules);
    EXPECT_EQ(again.fitted_count(), ship.fitted_count());
    // Texts that do not fit the layout are refused, naming what is wrong.
    using nlohmann::json;
    const auto base = json::parse(text);
    const auto refused = [&](const std::function<void(json&)>& change) {
        auto copy = base;
        change(copy);
        const auto read = combat::read_ship(data.ship_layout, copy.dump());
        EXPECT_FALSE(read);
        return read ? std::string() : read.error().message;
    };
    EXPECT_NE(refused([](json& j) { j["fitted"].push_back(json::array()); }).find("bays"),
              std::string::npos);
    EXPECT_NE(refused([](json& j) { j["fitted"][0].push_back(nullptr); }).find("sockets"),
              std::string::npos);
    EXPECT_NE(refused([](json& j) { j["fitted"][2][0] = "lens"; }).find("does not take"),
              std::string::npos);
    EXPECT_NE(refused([](json& j) { j["fitted"][2][0] = "nothing"; }).find("does not take"),
              std::string::npos);
    EXPECT_NE(refused([](json& j) { j["fitted"][2][0] = 4; }).find("id"), std::string::npos);
    EXPECT_NE(refused([](json& j) { j["hit"][0][0] = 2; }).find("mark"), std::string::npos);
    EXPECT_NE(refused([](json& j) { j["spares"]["ice"] = 1; }).find("ice"), std::string::npos);
    EXPECT_NE(refused([](json& j) { j["spares"]["coil"] = -1; }).find("coil"), std::string::npos);
    EXPECT_NE(refused([](json& j) { j["plating"] = 40000; }).find("plating"), std::string::npos);
    EXPECT_NE(refused([](json& j) { j["last_hit"] = 4; }).find("last hit"), std::string::npos);
    EXPECT_NE(refused([](json& j) { j["extra"] = 1; }).find("must hold"), std::string::npos);
    // What a hit socket lost may be told, by the id of a part the socket takes; of a socket that
    // was not hit, or of a part it does not take, it is refused.
    json none = json::array();
    for (const auto& bay : base.at("hit"))
        none.push_back(json::array_t(bay.size(), json(nullptr)));
    std::size_t hit_bay = 0, hit_socket = 0, whole_bay = 0, whole_socket = 0;
    for (std::size_t b = 0; b < base.at("hit").size(); ++b)
        for (std::size_t s = 0; s < base.at("hit")[b].size(); ++s)
            if (base.at("hit")[b][s] == 1)
                hit_bay = b, hit_socket = s;
            else
                whole_bay = b, whole_socket = s;
    ASSERT_EQ(base.at("hit")[hit_bay][hit_socket], 1);
    const auto& takes = data.ship_layout->bays[hit_bay].sockets[hit_socket].takes;
    const auto taken = data.ship_layout->item_ids[static_cast<std::size_t>(takes.back())];
    auto told = base;
    told["lost"] = none;
    told["lost"][hit_bay][hit_socket] = taken;
    const auto with_lost = combat::read_ship(data.ship_layout, told.dump());
    ASSERT_TRUE(with_lost) << with_lost.error().message;
    EXPECT_EQ(with_lost->bays[hit_bay][hit_socket].lost, takes.back());
    EXPECT_NE(refused([&](json& j) {
                  j["lost"] = none;
                  j["lost"][whole_bay][whole_socket] = taken;
              }).find("lost"),
              std::string::npos);
    EXPECT_NE(refused([&](json& j) {
                  j["lost"] = none;
                  j["lost"][hit_bay][hit_socket] = "nothing";
              }).find("lost"),
              std::string::npos);
    EXPECT_NE(refused([&](json& j) { j["lost"] = json::array(); }).find("bays"), std::string::npos);
    EXPECT_FALSE(combat::read_ship(data.ship_layout, "not json"));
}

TEST(ship_model, a_ship_held_by_value_is_copied_and_set_as_the_kind_it_is) {
    const auto data = game_with(ship_text);
    const counting_rules rules;
    combat::ship_holder mine(
        std::make_unique<combat::declared_ship_model>(data.ship_layout, rules));
    combat::ship_holder copy = mine;
    core::msc_lcg rng(8);
    mine->jettison(9, rng);
    EXPECT_LT(mine->fitted_count(), copy->fitted_count());
    copy = mine;
    EXPECT_EQ(mine->fitted_count(), copy->fitted_count());
    // Setting a ship by one of another kind makes it a copy of that kind.
    combat::ship_holder original;
    EXPECT_EQ(original->bay_count(), 5);
    original = mine;
    EXPECT_EQ(original->bay_count(), 3);
    EXPECT_EQ(original.systems(), nullptr);
    mine = combat::ship_holder();
    EXPECT_EQ(mine->bay_count(), 5);
    // (A ship of another layout is not assigned over: it is replaced.)
    auto other_data =
        game_with(R"({"bays": [{"name": "only", "sockets": [{"takes": ["coil"]}]}]})");
    combat::ship_holder other(
        std::make_unique<combat::declared_ship_model>(other_data.ship_layout, rules));
    copy = other;
    EXPECT_EQ(copy->bay_count(), 1);
}

TEST(ship_rules, the_programs_own_answer_is_the_standard_arithmetic_and_is_marked_original) {
    const auto data = game_with(ship_text);
    const auto services = common::default_rules();
    const auto& rules = *ext::service_ref<hooks::ship_rules>(*services);
    combat::declared_ship_model ship(data.ship_layout, rules);
    // The drive is read from the fourth bay or the last (the third, here), the gun's delay from the
    // last.
    EXPECT_EQ(ship.drive_working(), 2);
    EXPECT_EQ(ship.main_gun_delay(), 780 - 120 * 2);
    EXPECT_EQ(ship.main_gun_damage(), 150 + 50 * 2);
    EXPECT_EQ(ship.power_capacity(), 5 * 8);
    EXPECT_EQ(ship.shield_front(), 1); // (sockets 0 and 2 of the second bay: one fitted)
    EXPECT_EQ(ship.shield_back(), 1);
    // The fuel of a leg is the original drive's, by the working parts.
    EXPECT_EQ(ship.fuel_for(40), std::optional<int>(common::spindrive_fuel(40, 2)));
    // The program's answer is listed as the originals', and stops the program in a game with its
    // own rules.
    const auto listed = common::inherited_rules(*services);
    EXPECT_NE(std::find(listed.begin(), listed.end(), "ship_rules"), listed.end());
    const auto before = common::set_inherited_rule_stop(
        [](std::string_view service) { throw std::runtime_error(std::string(service)); });
    const auto own = common::default_rules(nullptr, nullptr, nullptr, true);
    combat::declared_ship_model strict(data.ship_layout,
                                       *ext::service_ref<hooks::ship_rules>(*own));
    std::string reached;
    try {
        (void)strict.main_gun_delay();
    } catch (const std::runtime_error& e) {
        reached = e.what();
    }
    common::set_inherited_rule_stop(before);
    EXPECT_EQ(reached, "ship_rules");
}

TEST(ship_rules, a_game_that_replaces_them_is_not_listed_as_having_the_originals) {
    const auto services = common::default_rules(
        [](ext::context& context) {
            context.decorate<hooks::ship_rules>(
                [](std::unique_ptr<hooks::ship_rules>) -> std::unique_ptr<hooks::ship_rules> {
                    return std::make_unique<counting_rules>();
                });
        },
        nullptr, nullptr, true);
    const auto names = common::inherited_rules(*services);
    EXPECT_EQ(std::find(names.begin(), names.end(), "ship_rules"), names.end());
}

// A game with its own rules that gives no ship is listed as still having the originals'.
TEST(ship_shape, a_game_with_own_rules_is_listed_as_having_the_originals_until_it_gives_its_ship) {
    vfs::vfs files;
    auto source =
        vfs::directory_source::open(std::string(STARSPEED_SOURCE_DIR) + "/tests/fixtures/pack");
    ASSERT_TRUE(source);
    files.mount("pack", std::move(*source));
    const auto dir = starspeed::test_files::temp_root() / "starspeed_ship_listed_test";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    auto loaded = games::pack::load_pack(files, dir);
    ASSERT_TRUE(loaded) << loaded.error().message;
    const auto listed = [&](const hooks::game_data& data) {
        loaded->campaign->use_game_data(data);
        const auto names = loaded->campaign->inherited_rules();
        return std::find(names.begin(), names.end(), "ship_shape") != names.end();
    };
    hooks::game_data own;
    own.program.own_rules = true;
    EXPECT_TRUE(listed(own));
    auto given = game_with(ship_text);
    EXPECT_FALSE(listed(given)); // (a game without the switch is not told)
    given.program.own_rules = true;
    EXPECT_FALSE(listed(given));
    // A game without the switch has the originals' as ever.
    hooks::game_data plain;
    EXPECT_FALSE(listed(plain));
}

TEST(ship_shape, a_pack_gives_its_ship_after_its_items) {
    const auto dir = starspeed::test_files::temp_root() / "starspeed_ship_pack_test";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir / "rules");
    std::ofstream(dir / "game.toml") << "id = \"p\"\nname = \"P\"\napi = 1\n";
    std::ofstream(dir / "rules" / "items.json") << items_text;
    std::ofstream(dir / "rules" / "ship.json") << ship_text;
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir.string());
    ASSERT_TRUE(source);
    files.mount("pack", std::move(*source));
    hooks::game_data data;
    const auto read = games::pack::read_pack_numbers(files, data);
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_TRUE(data.ship.complete());
    ASSERT_NE(data.ship_layout, nullptr);
    EXPECT_EQ(data.ship_layout->total_sockets(), 9);
    // A file that names an item the list does not have is refused, naming the file.
    std::ofstream(dir / "rules" / "ship.json")
        << R"({"bays": [{"name": "a", "sockets": [{"takes": ["gone"]}]}]})";
    vfs::vfs files2;
    auto source2 = vfs::directory_source::open(dir.string());
    ASSERT_TRUE(source2);
    files2.mount("pack", std::move(*source2));
    hooks::game_data bad;
    const auto refused = games::pack::read_pack_numbers(files2, bad);
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("rules/ship.json"), std::string::npos);
    EXPECT_NE(refused.error().message.find("gone"), std::string::npos);
}

/// Reads a pack directory that has the given files (name under `rules/` to text) and tells what
/// reading it said ("" if it was read).
std::string pack_read_says(const char* name,
                           const std::vector<std::pair<std::string, std::string>>& rules) {
    const auto dir = starspeed::test_files::temp_root() / name;
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir / "rules");
    std::ofstream(dir / "game.toml") << "id = \"p\"\nname = \"P\"\napi = 1\n";
    for (const auto& [file, text] : rules) {
        // (A name that starts with "models/" is under the pack's own directory, not `rules/`.)
        const auto path = file.starts_with("models/") ? dir / file : dir / "rules" / file;
        std::filesystem::create_directories(path.parent_path());
        std::ofstream(path) << text;
    }
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir.string());
    EXPECT_TRUE(source);
    files.mount("pack", std::move(*source));
    hooks::game_data data;
    const auto read = games::pack::read_pack_numbers(files, data);
    return read ? std::string() : read.error().message;
}

TEST(ship_shape, a_pack_that_names_an_item_for_a_craft_or_probe_needs_its_items_and_ship) {
    const std::string craft =
        R"({"launch_types": [{"damage": 5, "parts": 1, "guidance": 0, "speed": 3, "item": "coil"}]})";
    const std::string probe = R"({"probe_item": "coil"})";
    const std::string ice = R"({"probe_item": "ice"})";
    const std::string gone = R"({"probe_item": "gone"})";
    // With the items and the ship given, an item the ship fits is accepted.
    EXPECT_EQ(pack_read_says("starspeed_ship_craft_ok", {{"items.json", items_text},
                                                         {"ship.json", ship_text},
                                                         {"fight_shape.json", craft}}),
              "");
    EXPECT_EQ(pack_read_says("starspeed_ship_probe_ok", {{"items.json", items_text},
                                                         {"ship.json", ship_text},
                                                         {"fight_shape.json", probe}}),
              "");
    // No list of items: refused, naming the file and the missing list.
    for (const auto& text : {craft, probe}) {
        const auto said =
            pack_read_says("starspeed_ship_craft_no_items", {{"fight_shape.json", text}});
        EXPECT_NE(said.find("rules/fight_shape.json"), std::string::npos) << said;
        EXPECT_NE(said.find("list of items"), std::string::npos) << said;
    }
    // Items but no ship: refused, naming the ship's file.
    for (const auto& text : {craft, probe}) {
        const auto said = pack_read_says("starspeed_ship_craft_no_ship",
                                         {{"items.json", items_text}, {"fight_shape.json", text}});
        EXPECT_NE(said.find("rules/fight_shape.json"), std::string::npos) << said;
        EXPECT_NE(said.find("rules/ship.json"), std::string::npos) << said;
    }
    // An id the list does not have, or one that is not an item the ship fits, is refused.
    for (const auto& text : {gone, ice}) {
        const auto said = pack_read_says(
            "starspeed_ship_craft_bad_id",
            {{"items.json", items_text}, {"ship.json", ship_text}, {"fight_shape.json", text}});
        EXPECT_NE(said.find("is not an item the ship fits"), std::string::npos) << said;
    }
}

TEST(ship_shape, a_craft_that_names_a_model_names_one_of_the_packs_own_meshes) {
    const auto craft = [](int model) {
        return R"({"launch_types": [{"damage": 5, "parts": 1, "guidance": 0, "speed": 3, "item": "coil", "model": )" +
               std::to_string(model) + "}]}";
    };
    const std::string meshes =
        R"({"meshes": [{"name": "a", "file": "a.glb", "scale": 1, "radius": 5}, {"name": "b", "file": "b.glb", "scale": 1, "radius": 5}]})";
    const auto read = [&](int model, bool list) {
        std::vector<std::pair<std::string, std::string>> given = {
            {"items.json", items_text},
            {"ship.json", ship_text},
            {"fight_shape.json", craft(model)}};
        if (list)
            given.emplace_back("models/ships.json", meshes);
        return pack_read_says("starspeed_ship_craft_model", given);
    };
    EXPECT_EQ(read(1, true), "") << "the last mesh of the list";
    const auto said = read(2, true);
    EXPECT_NE(said.find("rules/fight_shape.json"), std::string::npos) << said;
    EXPECT_NE(said.find("models/ships.json"), std::string::npos) << said;
    EXPECT_EQ(read(2, false), "") << "a pack with no list of its own has nothing to check against";
}

/// The fixture game, started, with a ship of its own shape given by its data.
struct own_ship_game {
    vfs::vfs files;
    std::unique_ptr<games::common::campaign> game;
    hooks::game_data data;
    explicit own_ship_game(const char* name, const char* items = items_text)
        : data(game_with(ship_text, items)) {
        auto source =
            vfs::directory_source::open(std::string(STARSPEED_SOURCE_DIR) + "/tests/fixtures/pack");
        EXPECT_TRUE(source);
        files.mount("pack", std::move(*source));
        const auto dir = starspeed::test_files::temp_root() / name;
        std::filesystem::remove_all(dir);
        std::filesystem::create_directories(dir);
        auto loaded = games::pack::load_pack(files, dir);
        EXPECT_TRUE(loaded) << (loaded ? "" : loaded.error().message);
        if (loaded)
            game = std::move(loaded->campaign);
        game->use_game_data(data);
    }
    games::common::ship_access& ships() {
        return *dynamic_cast<games::common::ship_access*>(game->subsystem("ship"));
    }
};

TEST(ship_model, a_campaign_of_a_game_with_its_own_ship_flies_it) {
    own_ship_game g("starspeed_own_ship_campaign_test");
    ASSERT_NE(g.game, nullptr);
    auto& ships = g.ships();
    ASSERT_NE(ships.player_model().declared(), nullptr);
    ASSERT_NE(ships.escape_model().declared(), nullptr);
    EXPECT_EQ(ships.player_model().systems(), nullptr);
    EXPECT_THROW(ships.player_ship(), std::logic_error);
    EXPECT_EQ(g.game->player_model().bay_count(), 3);
    EXPECT_EQ(ships.player_model()->fitted_count(), 8);
    // (The player's ship and the escape pod's new one are two ships.)
    EXPECT_NE(ships.player_model().declared(), ships.escape_model().declared());
    // A hit goes by the game's combat rules to the ship's own, with the arithmetic of its ship
    // rules.
    auto& rules = *ext::service_ref<hooks::combat_rules>(g.game->services());
    core::msc_lcg rng(21);
    const int before = ships.player_model()->fitted_count();
    EXPECT_EQ(rules.ship_hit(*ships.player_model(), 3, combat::hit_effect::breaks, 2, rng), 0);
    EXPECT_EQ(ships.player_model()->fitted_count(), before - 2);
    EXPECT_EQ(ships.escape_model()->fitted_count(), before);
    // The drive's working parts are the ship rules' to count.
    EXPECT_EQ(ships.player_model()->drive_working(),
              ships.player_model().declared()->working_in(2));
}

/// The items with money, a fitted item that is the currency, after the parts.
const char* const items_with_money = R"({"items": [
  {"id": "coil", "family": "parts", "kind": "fitted"},
  {"id": "bell", "family": "parts", "kind": "fitted"},
  {"id": "lens", "family": "parts", "kind": "fitted"},
  {"id": "cell", "family": "parts", "kind": "fitted"},
  {"id": "eye", "family": "parts", "kind": "fitted"},
  {"id": "vane", "family": "parts", "kind": "fitted"},
  {"id": "gold", "family": "parts", "kind": "fitted", "currency": true},
  {"id": "fuel", "family": "parts", "kind": "tank"},
  {"id": "ice", "family": "goods", "kind": "carried"}]})";

TEST(ship_model, money_above_what_a_count_holds_is_no_spare_and_the_game_is_saved_and_read_back) {
    own_ship_game g("starspeed_own_ship_money_test", items_with_money);
    ASSERT_NE(g.game, nullptr);
    auto* trade = dynamic_cast<games::common::trade_access*>(g.game->subsystem("trade"));
    ASSERT_NE(trade, nullptr);
    const auto gold = static_cast<std::size_t>(g.data.items->slot_of(g.data.items->find("gold")));
    trade->starting_goods().add(static_cast<int>(gold), 50000);
    g.game->start_new_game(1);
    auto& ships = g.ships();
    // (The money is in the hold, not in the spares.)
    const auto money = static_cast<std::size_t>(g.data.items->find("gold"));
    EXPECT_EQ(ships.player_model().declared()->spares[money], 0);
    const auto file =
        starspeed::test_files::temp_root() / "starspeed_own_ship_money_test" / "saved.json";
    const auto saved = g.game->save_to(file);
    ASSERT_TRUE(saved) << saved.error().message;
    std::ifstream in(file);
    const auto doc = nlohmann::json::parse(in);
    EXPECT_FALSE(doc.at("ship").at("declared").at("spares").contains("gold"));
    const auto loaded = g.game->load_from(file);
    ASSERT_TRUE(loaded) << loaded.error().message;
}

TEST(ship_model, the_ship_of_a_game_with_its_own_ship_is_saved_by_item_and_read_back) {
    own_ship_game g("starspeed_own_ship_save_test");
    ASSERT_NE(g.game, nullptr);
    auto& ships = g.ships();
    core::msc_lcg rng(5);
    ships.player_model()->hit(combat::hit_effect::breaks, 3, rng);
    ships.player_model()->add_spare(3, 4);
    const auto written = combat::write_ship(*ships.player_model().declared());
    const auto file =
        starspeed::test_files::temp_root() / "starspeed_own_ship_save_test" / "saved.json";
    const auto saved = g.game->save_to(file);
    ASSERT_TRUE(saved) << saved.error().message;
    // The saved ship is a list of the ids of items, and no block of bytes.
    std::ifstream in(file);
    const auto doc = nlohmann::json::parse(in);
    ASSERT_TRUE(doc.contains("ship"));
    EXPECT_TRUE(doc.at("ship").contains("declared"));
    EXPECT_FALSE(doc.at("ship").contains("raw"));
    EXPECT_EQ(doc.at("ship").at("declared").at("fitted").size(), 3u);
    // Change the ship, then read the game back: it is the ship as it was saved.
    ships.player_model() = ships.escape_model();
    EXPECT_NE(combat::write_ship(*ships.player_model().declared()), written);
    const auto loaded = g.game->load_from(file);
    ASSERT_TRUE(loaded) << loaded.error().message;
    EXPECT_EQ(combat::write_ship(*ships.player_model().declared()), written);
    // A saved game with a part where the socket does not take it is refused.
    auto bad = doc;
    bad["ship"]["declared"]["fitted"][2][0] = "lens";
    const auto bad_file = file.parent_path() / "bad.json";
    std::ofstream(bad_file) << bad.dump();
    EXPECT_FALSE(g.game->load_from(bad_file));
    // (And the saved game of an original cannot be made of this ship.)
    EXPECT_FALSE(g.game->export_original_save(file.parent_path() / "ship.sav"));
}

// ---------------------------------------------------------------------------------------------
// Bounds and steps of a ship of a game's own shape.

TEST(ship_model, plating_and_spares_stay_within_what_a_saved_ship_can_hold) {
    const auto data = game_with(ship_text);
    const counting_rules rules;
    combat::declared_ship_model ship(data.ship_layout, rules);
    ship.set_plating(-4);
    EXPECT_EQ(ship.plating(), 0);
    ship.set_plating(1 << 20);
    EXPECT_EQ(ship.plating(), combat::ship_shape::most_count);
    ship.add_spare(0, combat::ship_shape::most_count);
    ship.add_spare(0, 2000000000);
    EXPECT_EQ(ship.declared()->spares[0], combat::ship_shape::most_count);
    // A ship written with more than that is written clamped, and read back.
    ship.declared()->spares[1] = 1 << 20;
    const auto text = combat::write_ship(*ship.declared());
    EXPECT_TRUE(combat::read_ship(data.ship_layout, text));
    // A ship a species gives carries nothing in the hold.
    const auto given = ship.gifted();
    EXPECT_EQ(given->plating(), 0);
    EXPECT_EQ(std::count_if(given->declared()->spares.begin(), given->declared()->spares.end(),
                            [](int n) { return n != 0; }),
              0);
}

TEST(ship_model, a_saved_ship_with_a_part_that_is_marked_as_hit_or_a_huge_mark_is_refused) {
    const auto data = game_with(ship_text);
    const counting_rules rules;
    combat::declared_ship_model ship(data.ship_layout, rules);
    auto doc = nlohmann::json::parse(combat::write_ship(*ship.declared()));
    auto both = doc;
    both["hit"][0][0] = 1; // (socket 0 of the drive is fitted)
    EXPECT_FALSE(combat::read_ship(data.ship_layout, both.dump()));
    auto huge = doc;
    huge["hit"][0][0] = 4294967297ull; // (1 as a 32-bit number)
    EXPECT_FALSE(combat::read_ship(data.ship_layout, huge.dump()));
}

TEST(ship_shape, the_currency_is_not_a_part_a_ship_fits_or_carries) {
    const char* const money = R"({"items": [
      {"id": "coil", "family": "parts", "kind": "fitted"},
      {"id": "gold", "family": "parts", "kind": "fitted", "currency": true}]})";
    hooks::game_data data;
    ASSERT_TRUE(common::add_game_data(data, common::items_file, money));
    const auto refused = common::add_game_data(
        data, common::ship_file,
        R"({"bays": [{"name": "a", "sockets": [{"takes": ["coil"]}]}], "new_ship": {"spares": {"gold": 3}}})");
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("currency"), std::string::npos);
    EXPECT_FALSE(common::add_game_data(
        data, common::ship_file, R"({"bays": [{"name": "a", "sockets": [{"takes": ["gold"]}]}]})"));
    const auto fine = common::add_game_data(
        data, common::ship_file, R"({"bays": [{"name": "a", "sockets": [{"takes": ["coil"]}]}]})");
    ASSERT_TRUE(fine);
    EXPECT_EQ(data.ship_layout->parts, std::vector<int>{0});
}

/// A rules layer that changes only the original ship's hits, counting them.
int layered_hits = 0;
struct systems_layer final : hooks::combat_rules_forward {
    using combat_rules_forward::combat_rules_forward;
    int systems_hit(ship_systems& ship, hooks::species_number species, combat::hit_effect effect,
                    int amount, core::rng& rng) const override {
        ++layered_hits;
        return base().systems_hit(ship, species, effect, amount, rng);
    }
};

TEST(ship_model, a_layer_that_changes_only_the_original_ships_hits_is_asked_for_them) {
    const auto services = common::default_rules(
        [](ext::context& context) {
            context.decorate<hooks::combat_rules>([](std::unique_ptr<hooks::combat_rules> next)
                                                      -> std::unique_ptr<hooks::combat_rules> {
                return std::make_unique<systems_layer>(std::move(next));
            });
        },
        nullptr, nullptr, false);
    const auto& rules = *ext::service_ref<hooks::combat_rules>(*services);
    combat::ship_holder held{ship_systems::gifted(hit_table)};
    core::msc_lcg rng(3);
    layered_hits = 0;
    rules.ship_hit(*held, 3, combat::hit_effect::breaks, 4, rng);
    EXPECT_EQ(layered_hits, 1);
}

/// A rules layer that changes only how a ship held through the model is hit, counting them.
int layered_ship_hits = 0;
struct ship_layer final : hooks::combat_rules_forward {
    using combat_rules_forward::combat_rules_forward;
    int ship_hit(combat::ship_model& ship, hooks::species_number species, combat::hit_effect effect,
                 int amount, core::rng& rng) const override {
        ++layered_ship_hits;
        return base().ship_hit(ship, species, effect, amount, rng);
    }
};

TEST(ship_model, stacked_layers_that_change_the_ships_hits_each_are_asked_whichever_is_above) {
    for (const bool ship_layer_above : {false, true}) {
        const auto services = common::default_rules(
            [ship_layer_above](ext::context& context) {
                const auto add_ship = [&context] {
                    context.decorate<hooks::combat_rules>(
                        [](std::unique_ptr<hooks::combat_rules> next)
                            -> std::unique_ptr<hooks::combat_rules> {
                            return std::make_unique<ship_layer>(std::move(next));
                        });
                };
                const auto add_systems = [&context] {
                    context.decorate<hooks::combat_rules>(
                        [](std::unique_ptr<hooks::combat_rules> next)
                            -> std::unique_ptr<hooks::combat_rules> {
                            return std::make_unique<systems_layer>(std::move(next));
                        });
                };
                if (ship_layer_above) {
                    add_systems();
                    add_ship();
                } else {
                    add_ship();
                    add_systems();
                }
            },
            nullptr, nullptr, false);
        const auto& rules = *ext::service_ref<hooks::combat_rules>(*services);
        combat::ship_holder held{ship_systems::gifted(hit_table)};
        core::msc_lcg rng(3);
        layered_hits = layered_ship_hits = 0;
        rules.ship_hit(*held, 3, combat::hit_effect::breaks, 4, rng);
        EXPECT_EQ(layered_hits, 1) << ship_layer_above;
        EXPECT_EQ(layered_ship_hits, 1) << ship_layer_above;
        // (A ship's hit by a layer asked for it is not left asking later hits to the wrong layer.)
        rules.ship_hit(*held, 3, combat::hit_effect::breaks, 4, rng);
        EXPECT_EQ(layered_hits, 2) << ship_layer_above;
        EXPECT_EQ(layered_ship_hits, 2) << ship_layer_above;
    }
}

TEST(ship_model, a_new_game_carries_the_starting_goods_with_the_new_ships_spares_as_one_store) {
    own_ship_game g("starspeed_own_ship_goods_test");
    ASSERT_NE(g.game, nullptr);
    auto* trade = dynamic_cast<games::common::trade_access*>(g.game->subsystem("trade"));
    ASSERT_NE(trade, nullptr);
    trade->starting_goods().add(0, 5); // (the game's starting goods: five coils)
    EXPECT_EQ(g.ships().player_model().declared()->spares[0], 2);
    g.game->start_new_game(1);
    EXPECT_EQ(g.ships().player_model().declared()->spares[0], 7);
    g.game->start_new_game(1);
    EXPECT_EQ(g.ships().player_model().declared()->spares[0], 7);
}

// ---------------------------------------------------------------------------------------------
// What the cockpit and the talks read of the ship that depends on which place does what.

/// The reads as the program made them from the original ship's bytes before the ship model
/// answered them (old, to be compared with the new).
namespace old_reads {

std::array<int, 2> light(const ship_systems& s, int i) {
    struct group {
        int count;
        std::uint16_t fitted, stamp, working;
    };
    static constexpr group groups[5] = {{13, 106, 132, 119},
                                        {13, 66, 92, 79},
                                        {10, 0, 20, 10},
                                        {7, 146, 160, 153},
                                        {12, 30, 54, 42}};
    int light = 0;
    for (const auto& g : groups)
        for (int k = 0; k < g.count; ++k, ++light)
            if (light == i) {
                const auto at = [&](std::uint16_t base) {
                    return s.at(static_cast<std::uint16_t>(base + k));
                };
                return {(at(g.fitted) != 0) + static_cast<std::int8_t>(at(g.stamp)) * 2,
                        static_cast<std::int8_t>(at(g.working))};
            }
    return {};
}

int gauge(const ship_systems& s, int bar) {
    static constexpr std::uint16_t groups[5][2] = {
        {79, 13}, {153, 7}, {42, 12}, {119, 13}, {10, 10}};
    int total = 0;
    for (int c = 0; c < groups[bar][1]; ++c)
        total += static_cast<std::int8_t>(s.at(static_cast<std::uint16_t>(groups[bar][0] + c)));
    return total;
}

std::int64_t parts(const ship_systems& s) {
    std::int64_t count = 0;
    for (std::size_t i = 0; i < 12; ++i)
        if (s.raw[66 + i] != 0 && s.raw[66 + 26 + i] == 0)
            ++count;
    for (std::size_t i = 0; i < 13; ++i) {
        const auto present = 146 + i < s.raw.size() ? s.raw[146 + i] : 0;
        const auto fitted = 160 + i < s.raw.size() ? s.raw[160 + i] : 0;
        if (present != 0 && fitted == 0)
            ++count;
    }
    return count;
}

std::int64_t kept(const ship_systems& s, bool want_cleared) {
    struct table {
        std::size_t at, fitted_at, count;
        bool cleared;
    };
    constexpr table tables[] = {{0, 20, 10, false},
                                {30, 24, 12, false},
                                {66, 26, 13, true},
                                {106, 26, 13, false},
                                {146, 14, 7, true}};
    std::int64_t count = 0;
    for (const auto& t : tables)
        if (t.cleared == want_cleared)
            for (std::size_t i = 0; i < t.count; ++i)
                if (s.raw[t.at + i] != 0 && s.raw[t.at + t.fitted_at + i] == 0)
                    ++count;
    for (std::size_t k = 0; k < s.spares.size(); ++k)
        if ((k == 3 || k == 8 || k == 14 || k == 25) == want_cleared)
            count += s.spares[k];
    return count;
}

} // namespace old_reads

TEST(ship_model, the_original_ships_reads_are_what_the_programs_own_code_read_from_its_bytes) {
    core::msc_lcg rng(77);
    for (int round = 0; round < 40; ++round) {
        ship_systems s = ship_systems::gifted(hit_table);
        for (int i = 0; i < round % 9; ++i)
            s.hit(round % 3 == 0 ? combat::hit_effect::upsets : combat::hit_effect::breaks, 1 + i,
                  rng);
        if (round % 5 == 0)
            s.jettison(7, rng);
        if (round % 4 == 1)
            s.surrender_set();
        s.spares[9] = static_cast<std::int16_t>(round % 2);
        s.raw[0x76] = static_cast<std::uint8_t>(round % 3);
        const combat::original_ship_model model(s);
        EXPECT_EQ(model.light_count(55), 55);
        EXPECT_EQ(model.light_count(54), 0);
        for (int i = 0; i < 55; ++i) {
            const auto now = model.light_at(i);
            const auto then = old_reads::light(s, i);
            EXPECT_EQ(now.state, then[0]) << round << " light " << i;
            EXPECT_EQ(now.item, then[1]) << round << " light " << i;
        }
        for (int bar = 0; bar < 5; ++bar)
            EXPECT_EQ(model.gauge_total(bar), std::optional<int>(old_reads::gauge(s, bar)));
        EXPECT_EQ(model.weapon_lock(), s.fitted_at(4, 2));
        const auto turret = model.turret();
        EXPECT_EQ(turret.mode, s.at(0x4E));
        for (int k = 0; k < 4; ++k) {
            const auto& barrel = turret.barrels[static_cast<std::size_t>(k)];
            EXPECT_EQ(barrel.present, s.at(static_cast<std::uint16_t>(79 + k)) != 0);
            EXPECT_EQ(barrel.cooled, s.at(static_cast<std::uint16_t>(74 + k)) != 0);
            EXPECT_EQ(barrel.heavy, s.at(static_cast<std::uint16_t>(66 + k)) >= 2);
        }
        const auto navigator = model.navigator();
        if (s.at(0x76) != 0) {
            EXPECT_EQ(navigator, combat::navigator_state::ready);
        } else {
            const bool none = s.spares[9] == 0 && s.spares[20] == 0 && s.spares[31] == 0;
            EXPECT_EQ(navigator, none ? combat::navigator_state::none_spare
                                      : combat::navigator_state::missing);
        }
        EXPECT_EQ(model.unfitted(combat::unfitted_count::parts), old_reads::parts(s));
        EXPECT_EQ(model.unfitted(combat::unfitted_count::kept), old_reads::kept(s, false));
        EXPECT_EQ(model.unfitted(combat::unfitted_count::cleared), old_reads::kept(s, true));
    }
}

/// The three-bay ship of the tests with roles that put everything somewhere other than where the
/// original has it.
std::string ship_with_roles(const std::string& roles) {
    auto doc = nlohmann::json::parse(ship_text);
    doc["roles"] = nlohmann::json::parse(roles);
    return doc.dump();
}

const char* const roles_text = R"({
  "navigator": {"bay": "power", "socket": 1},
  "gauges": ["power", null, "drive"],
  "lights": [{"bay": "power", "socket": 0}, {"bay": "drive", "socket": 3}],
  "turret": {"bay": "lance", "volley": 2, "cooled": true, "heavy": ["eye"]},
  "weapon_jam": {"bay": "lance", "socket": 2, "part": "eye"},
  "refit": {"bays": ["power"], "spares": ["coil"]}
})";

TEST(ship_model, a_ship_of_the_games_own_shape_answers_the_cockpits_reads_by_its_roles) {
    const auto data = game_with(ship_with_roles(roles_text));
    const counting_rules rules;
    combat::declared_ship_model ship(data.ship_layout, rules);
    auto& d = *ship.declared();
    // The lights: two of the panel's, the sockets the roles name.
    EXPECT_EQ(ship.light_count(55), 2);
    EXPECT_EQ(ship.light_count(1), 1);
    EXPECT_EQ(ship.light_at(0).state, 1);
    EXPECT_EQ(ship.light_at(0).item, 1);
    d.bays[2][0].part = -1;
    d.bays[2][0].hit = true;
    d.refresh();
    EXPECT_EQ(ship.light_at(0).state, 2);
    // The gauges: bar 0 shows the power bay, bar 1 none, bar 2 the drive.
    EXPECT_EQ(ship.gauge_total(0), std::optional<int>(1));
    EXPECT_EQ(ship.gauge_total(1), std::nullopt);
    EXPECT_EQ(ship.gauge_total(2), std::optional<int>(4));
    EXPECT_EQ(ship.gauge_total(3), std::nullopt);
    // The turret: the lance bay's first sockets, two at a time, cooled; a socket without a part
    // has no barrel, and the part named heavy makes a heavy one.
    auto turret = ship.turret();
    EXPECT_EQ(turret.mode, 2);
    EXPECT_TRUE(turret.barrels[0].present);
    EXPECT_TRUE(turret.barrels[1].present);
    EXPECT_FALSE(turret.barrels[2].present);
    EXPECT_FALSE(turret.barrels[3].present);
    EXPECT_TRUE(turret.barrels[0].cooled);
    EXPECT_FALSE(turret.barrels[0].heavy);
    EXPECT_EQ(ship.weapon_lock(), 0);
    d.bays[1][2].part = 4; // an eye
    d.refresh();
    turret = ship.turret();
    EXPECT_TRUE(turret.barrels[2].present);
    EXPECT_TRUE(turret.barrels[2].heavy);
    EXPECT_EQ(ship.weapon_lock(), 2);
    d.bays[1][2].part = 2; // a lens
    EXPECT_EQ(ship.weapon_lock(), 1);
    // The navigator: ready while the socket works; missing with a spare for it or none.
    EXPECT_EQ(ship.navigator(), combat::navigator_state::ready);
    d.bays[2][1].part = -1;
    d.refresh();
    EXPECT_EQ(ship.navigator(), combat::navigator_state::none_spare);
    d.spares[3] = 1; // a cell
    EXPECT_EQ(ship.navigator(), combat::navigator_state::missing);
    // What a conversation counts: parts of the refit's bay that are fitted and do not work.
    d.bays[2][0].part = 3;
    d.bays[2][0].working = false;
    EXPECT_EQ(ship.unfitted(combat::unfitted_count::parts), 1);
    EXPECT_EQ(ship.unfitted(combat::unfitted_count::cleared), 1 + 2);  // (and two coils)
    EXPECT_EQ(ship.unfitted(combat::unfitted_count::kept), 1 + 1 + 3); // (a cell, a lens, plating)
}

TEST(ship_model, a_ship_that_gives_no_roles_has_the_defaults) {
    const auto data = game_with(ship_text);
    const counting_rules rules;
    combat::declared_ship_model ship(data.ship_layout, rules);
    // The lights are the sockets in order, bay by bay, and bar `i` shows bay `i`.
    EXPECT_EQ(ship.light_count(55), 9);
    EXPECT_EQ(ship.light_count(5), 5);
    EXPECT_EQ(ship.light_at(4).state, 1); // the lance bay's first socket
    EXPECT_EQ(ship.light_at(6).state, 0); // its third, empty
    EXPECT_EQ(ship.gauge_total(1), std::optional<int>(2));
    EXPECT_EQ(ship.gauge_total(3), std::nullopt);
    EXPECT_EQ(ship.turret().mode, 0);
    EXPECT_EQ(ship.weapon_lock(), 0);
    EXPECT_EQ(ship.navigator(), combat::navigator_state::ready);
    EXPECT_EQ(ship.unfitted(combat::unfitted_count::cleared), 0);
    EXPECT_EQ(ship.unfitted(combat::unfitted_count::kept), 1 + 2 + 3); // (spares and plating)
}

TEST(ship_shape, the_roles_are_read_strictly_and_bounded) {
    EXPECT_EQ(refusal(ship_with_roles(roles_text)), "");
    const auto bad = [](const char* roles) { return refusal(ship_with_roles(roles)); };
    EXPECT_NE(bad(R"({"navigator": {"bay": "gone", "socket": 0}})").find("gone"),
              std::string::npos);
    EXPECT_NE(bad(R"({"navigator": {"bay": "power", "socket": 2}})").find("socket"),
              std::string::npos);
    EXPECT_NE(bad(R"({"navigator": {"bay": "power"}})"), "");
    EXPECT_NE(bad(R"({"turret": {"bay": "lance", "volley": 4}})").find("volley"),
              std::string::npos);
    EXPECT_NE(bad(R"({"turret": {"bay": "lance", "heavy": ["gone"]}})").find("gone"),
              std::string::npos);
    EXPECT_NE(bad(R"({"turret": {"bay": "lance", "cooled": 1}})"), "");
    EXPECT_NE(bad(R"({"weapon_jam": {"bay": "lance", "socket": 0, "part": "fuel"}})"), "");
    // A part a socket does not take cannot jam, and one no barrel takes cannot make a heavy bolt.
    const auto jam = bad(R"({"weapon_jam": {"bay": "lance", "socket": 0, "part": "eye"}})");
    EXPECT_NE(jam.find("\"eye\""), std::string::npos);
    EXPECT_NE(jam.find("socket 0 of bay \"lance\""), std::string::npos);
    const auto heavy = bad(R"({"turret": {"bay": "lance", "heavy": ["vane"]}})");
    EXPECT_NE(heavy.find("\"vane\""), std::string::npos);
    EXPECT_NE(heavy.find("bay \"lance\""), std::string::npos);
    EXPECT_NE(bad(R"({"gauges": ["gone"]})"), "");
    EXPECT_NE(bad(R"({"gauges": [3]})"), "");
    EXPECT_NE(bad(R"({"lights": [{"bay": "drive", "socket": 4}]})"), "");
    EXPECT_NE(bad(R"({"refit": {"bays": ["gone"]}})"), "");
    EXPECT_NE(bad(R"({"refit": {"spares": ["ice"]}})"), "");
    // A list names each place or part once.
    EXPECT_NE(bad(R"({"lights": [{"bay": "drive", "socket": 1}, {"bay": "drive", "socket": 1}]})")
                  .find("given twice"),
              std::string::npos);
    EXPECT_NE(bad(R"({"turret": {"bay": "lance", "heavy": ["eye", "eye"]}})").find("given twice"),
              std::string::npos);
    EXPECT_NE(bad(R"({"refit": {"bays": ["power", "power"]}})").find("given twice"),
              std::string::npos);
    EXPECT_NE(bad(R"({"refit": {"spares": ["coil", "coil"]}})").find("given twice"),
              std::string::npos);
    EXPECT_NE(bad(R"({"colour": 1})"), "");
    // Counts are bounded.
    std::string gauges = R"({"gauges": [)";
    for (int i = 0; i <= combat::ship_shape::most_gauges; ++i)
        gauges += std::string(i ? "," : "") + "null";
    EXPECT_NE(bad((gauges + "]}").c_str()), "");
    std::string lights = R"({"lights": [)";
    for (int i = 0; i <= combat::ship_shape::most_lights; ++i)
        lights += std::string(i ? "," : "") + R"({"bay": "drive", "socket": 0})";
    EXPECT_NE(bad((lights + "]}").c_str()), "");
}

TEST(ship_model, the_panels_lights_and_gauges_show_the_sockets_a_ship_of_its_own_shape_names) {
    const auto data = game_with(ship_with_roles(roles_text));
    const counting_rules rules;
    combat::declared_ship_model ship(data.ship_layout, rules);
    // A panel of the original's size with two lights in the colour of an empty one.
    auto picture = std::make_shared<content::image>();
    picture->width = 320, picture->height = 200;
    picture->pixels.assign(320 * 200, 0x55);
    const auto paint = [&](int x) {
        for (int j = 0; j < 3; ++j)
            for (int i = 0; i < 3; ++i)
                picture->pixels[static_cast<std::size_t>((150 + j) * 320 + x + i)] = 73;
    };
    paint(4);
    paint(12);
    screens::cockpit_panel::assets a;
    a.picture = picture;
    a.lights = {{4, 150, 3, 3}, {12, 150, 3, 3}};
    content::palette colours{};
    screens::cockpit_panel panel(a, colours);
    panel.refresh_lights(ship);
    const auto lit = [&](int x) {
        return panel.compose({})[static_cast<std::size_t>(151 * 320 + x + 1)];
    };
    // Both sockets hold a working part: the bright colour.
    EXPECT_EQ(lit(4), 174);
    EXPECT_EQ(lit(12), 174);
    // The power bay's first socket is knocked out by a hit: the colour of a light that was hit.
    ship.declared()->bays[2][0].part = -1;
    ship.declared()->bays[2][0].hit = true;
    ship.declared()->refresh();
    panel.refresh_lights(ship);
    EXPECT_EQ(lit(4), 13);
    EXPECT_EQ(lit(12), 174);
    // The gauges: bar 0 shows the power bay, whose working share has fallen to a half.
    std::array<std::uint8_t, 29> table{};
    table[0] = 10, table[6] = 20, table[12] = 4, table[18] = 8, table[24] = 2;
    const auto bars = screens::dark_bars(table, ship);
    ASSERT_EQ(bars.size(), 1u);
    EXPECT_EQ(bars[0].h, 4); // half of the bar's height of 8
    EXPECT_EQ(bars[0].w, 4);
}

TEST(ship_model, a_cockpit_flies_and_draws_with_a_ship_of_the_games_own_shape) {
    const auto data = game_with(ship_with_roles(roles_text));
    const counting_rules rules;
    auto a = test::cockpit_assets(screens::original_cockpit_layout());
    a.ship =
        combat::ship_holder(std::make_unique<combat::declared_ship_model>(data.ship_layout, rules));
    a.lights = {{4, 150, 3, 3}, {12, 150, 3, 3}};
    a.options.heavy_cannon_from_fitting = true;
    auto screen_made = games::make_cockpit_maker()->make(std::move(a), core::shared_rng(5));
    auto& screen = *screen_made;
    // (The original ship's block is not there to read: asking for it is refused, not undefined.)
    EXPECT_THROW((void)screen.ship(), std::logic_error);
    EXPECT_NE(screen.ship_model().declared(), nullptr);
    const auto font = test::block_font();
    ui::theme theme;
    input::bindings bindings = ui::default_bindings();
    input::input_state input{bindings};
    render::indexed_renderer r(screens::original_cockpit_layout().space);
    ui::screen_context ctx{r, input, font, theme};
    for (int i = 0; i < 40; ++i) {
        (void)screen.update(ctx);
        screen.draw(ctx);
    }
    EXPECT_EQ(screen.ship_model().turret().mode, 2);
}

TEST(ship_mirror, a_ship_with_more_parts_than_the_originals_is_mirrored_in_every_cell) {
    trade::ship_cargo cargo;
    survey::mining_hold hold;
    // Sixty parts, where the originals' ship has thirty-three cells and eighteen components.
    std::vector<std::int16_t> cells(60);
    cells[50] = 7;
    std::array<std::size_t, trade::component_count> places{};
    for (std::size_t i = 0; i < places.size(); ++i)
        places[i] = i;
    common::ship_mirror mirror;
    const common::ship_stores stores{cargo, hold, cells, places};
    common::ship_mirror::variables vars;
    mirror.load(vars, stores);
    // (Two bytes to a cell, in rows of eleven: cell 50 is the second byte of the tenth row.)
    ASSERT_EQ(vars.count("hs_spare.9.1"), 1u);
    EXPECT_EQ(vars.at("hs_spare.9.1"), 7);
    vars.at("hs_spare.9.1") += 2;
    mirror.store(vars, stores);
    EXPECT_EQ(cells[50], 9);
    EXPECT_EQ(cells[49], 0);
}

} // namespace

TEST(ship_model, the_panels_filled_lights_and_bars_follow_the_ship_as_it_changes) {
    const auto data = game_with(ship_text);
    const counting_rules rules;
    combat::declared_ship_model ship(data.ship_layout, rules);
    // A layout that fills the nine sockets' lights (3 x 3 each, 4 apart) and has bars for the
    // drive's working share, the coils in the hold, the power the ship gives and the tank.
    const auto layout = screens::read_cockpit_layout(R"({
      "lights": {"fill": true, "colours": [10, 11, 12, 13]},
      "bars": [
        {"area": {"x": 10, "y": 100, "w": 22, "h": 6}, "source": "gauge", "index": 0, "full": 4,
         "colour": 100, "back": 101, "frame": 102},
        {"area": {"x": 10, "y": 110, "w": 20, "h": 4}, "source": "item", "item": "coil",
         "full": 8, "colour": 103, "back": 101},
        {"area": {"x": 40, "y": 100, "w": 20, "h": 4}, "source": "power", "full": 80,
         "colour": 104, "back": 101},
        {"area": {"x": 40, "y": 110, "w": 20, "h": 4}, "source": "fuel", "colour": 105,
         "back": 101}]})",
                                                     "layouts/cockpit.json");
    ASSERT_TRUE(layout) << layout.error().message;
    auto picture = std::make_shared<content::image>();
    picture->width = 320, picture->height = 200;
    picture->pixels.assign(320 * 200, 0x55); // (no cells of any colour: the lights are filled)
    screens::cockpit_panel::assets a;
    a.picture = picture;
    a.layout = *layout;
    for (int i = 0; i < 9; ++i)
        a.lights.push_back({4 + 4 * i, 150, 3, 3});
    content::palette colours{};
    screens::cockpit_panel panel(a, colours);
    panel.refresh_lights(ship);
    screens::instrument_readings readings;
    readings.model = &ship;
    readings.fuel = 500;
    const auto shown = [&](int light) {
        return panel.compose(readings)[static_cast<std::size_t>(151 * 320 + 5 + 4 * light)];
    };
    const auto lit = [&](int x, int y, int w, int h, std::uint8_t colour) {
        int found = 0;
        const auto& picture_now = panel.compose(readings);
        for (int j = y; j < y + h; ++j)
            for (int i = x; i < x + w; ++i)
                found += picture_now[static_cast<std::size_t>(j * 320 + i)] == colour;
        return found;
    };
    // Every socket but the lance bay's third holds a working part, and the whole 3 x 3 of a light
    // is its colour.
    for (int light = 0; light < 9; ++light)
        EXPECT_EQ(shown(light), light == 6 ? 10 : 12) << light;
    EXPECT_EQ(lit(4, 150, 36, 3, 12), 8 * 9);
    EXPECT_EQ(lit(4, 150, 36, 3, 10), 9);
    EXPECT_EQ(lit(11, 101, 20, 4, 100), 20 * 4) << "the drive's four coils and bells all work";
    EXPECT_EQ(lit(10, 110, 20, 4, 103), 20 * 2 / 8 * 4) << "two coils of eight in the hold";
    EXPECT_EQ(lit(40, 100, 20, 4, 104), 10 * 4) << "the power bay gives a half of 80";
    EXPECT_EQ(lit(40, 110, 20, 4, 105), 20 * 4) << "the tank is full";
    // The first coil is hit out of its socket: that light is the colour of a hit, the drive's bar
    // falls to three quarters, and the others are as they were.
    ship.declared()->bays[0][0].part = -1;
    ship.declared()->bays[0][0].hit = true;
    ship.declared()->refresh();
    panel.refresh_lights(ship);
    EXPECT_EQ(shown(0), 13);
    EXPECT_EQ(shown(1), 12);
    EXPECT_EQ(lit(11, 101, 20, 4, 100), 15 * 4);
    // A part fitted that does not work: the dim colour. An empty socket: the colour of nothing.
    ship.declared()->bays[0][1].working = false;
    ship.declared()->bays[0][2].part = -1;
    ship.declared()->bays[0][2].hit = false;
    panel.refresh_lights(ship);
    EXPECT_EQ(shown(1), 11);
    EXPECT_EQ(shown(2), 10);
    // The hold's coils and the tank move their bars.
    ship.add_spare(0, 4);
    readings.fuel = 125;
    EXPECT_EQ(lit(10, 110, 20, 4, 103), 15 * 4) << "six coils of eight";
    EXPECT_EQ(lit(40, 110, 20, 4, 105), 5 * 4) << "a quarter of a tank";
    // The power bay loses its cell: the bar of power empties.
    ship.declared()->bays[2][0].part = -1;
    ship.declared()->bays[2][1].part = -1;
    ship.declared()->refresh();
    EXPECT_EQ(lit(40, 100, 20, 4, 104), 0);
}

TEST(ship_model, a_bar_that_names_an_item_the_ship_lacks_reads_nothing) {
    const auto data = game_with(ship_text);
    const counting_rules rules;
    combat::declared_ship_model ship(data.ship_layout, rules);
    const auto layout = screens::read_cockpit_layout(
        R"({"bars": [{"area": {"x": 0, "y": 0, "w": 10, "h": 4}, "source": "item", "item": "lance",
            "full": 3, "colour": 1, "back": 2},
           {"area": {"x": 0, "y": 8, "w": 10, "h": 4}, "source": "item", "item": "coil",
            "full": 3, "colour": 1, "back": 2},
           {"area": {"x": 0, "y": 16, "w": 10, "h": 4}, "source": "plating", "full": 6,
            "colour": 1, "back": 2},
           {"area": {"x": 0, "y": 24, "w": 10, "h": 4}, "source": "shield_back", "full": 6,
            "colour": 1, "back": 2},
           {"area": {"x": 0, "y": 32, "w": 10, "h": 4}, "source": "shield_front", "full": 6,
            "colour": 1, "back": 2}]})",
        "c.json");
    ASSERT_TRUE(layout) << layout.error().message;
    // (The ship holds two coils and three plates; the rules say shields of 1 and 2.)
    EXPECT_EQ(screens::bar_readings(*layout, ship, 500), (std::vector<int>{0, 2, 3, 2, 1}));
    // The original games' ship has no items: nothing is read of one.
    combat::original_ship_model original;
    EXPECT_EQ(screens::bar_readings(*layout, original, 500).at(1), 0);
}
