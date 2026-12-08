// The flag that puts a game's fights in the wide world: its file's reading, what it refuses and the
// check of the species that fight.
#include "games/common/campaign/game_data_files.h"
#include "games/common/combat/fight_world.h"
#include "games/common/combat/species_makers.h"
#include "games/common/combat/wide/wide_fight.h"
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/species_handlers.h"
#include "games/common/pack/pack_game.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;
using combat::fight_world;
namespace fs = std::filesystem;

/// What reading the file says: the text of the refusal, or "" when it was read.
std::string read_says(hooks::game_data& data, const std::string& text) {
    const auto added = common::add_game_data(data, common::fight_world_file, text);
    return added ? std::string() : added.error().message;
}

/// The text of a file of `tests/fixtures/pack_check`.
std::string fixture(const char* name) {
    std::ifstream in(fs::path(STARSPEED_SOURCE_DIR) / "tests/fixtures/pack_check" / name,
                     std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

/// What reading a pack that has `text` for its `rules/fight_world.json` says ("" if it was read).
std::string pack_read_says(const char* name, const std::string& text, hooks::game_data& data) {
    const auto dir = starspeed::test_files::temp_root() / name;
    fs::remove_all(dir);
    fs::create_directories(dir / "rules");
    std::ofstream(dir / "game.toml") << "id = \"p\"\nname = \"P\"\napi = 1\n";
    std::ofstream(dir / "rules" / "fight_world.json") << text;
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir.string());
    EXPECT_TRUE(source);
    files.mount("pack", std::move(*source));
    const auto read = pack::read_pack_numbers(files, data);
    return read ? std::string() : read.error().message;
}

/// A species that flies the wide world: three ships coming at the player's, turning after it.
class wide_toy final : public combat::enemy_species {
public:
    int number() const override { return 2; }
    bool flies_wide() const override { return true; }
    void spawn_encounter(combat::world&, int, int) const override {}
    void think(combat::world&, int, const combat::senses&) const override {}
    void spawn_wide(combat::wide::wide_world& w, int, int) const override {
        for (int k = 0; k < 3; ++k) {
            const int n = w.allocate();
            if (n < 0)
                return;
            auto& b = w.bodies[static_cast<std::size_t>(n)];
            b.set_state(0x205);
            b.model = 0x100;
            b.at = {(k * 300 - 300) * 256, 900 * 256, k * 40 * 256};
            b.previous = b.at;
            b.hull = 100, b.radius = 40, b.speed = 20, b.top_speed = 40, b.turn_rate = 2048;
            b.set_angles(0x80000000u, 0, 0);
        }
    }
    void think_wide(combat::wide::wide_world& w, int index, const combat::senses&) const override {
        auto& b = w.bodies[static_cast<std::size_t>(index)];
        const auto a = w.aim_at(index, 0);
        b.want_yaw = a.yaw_error;
        b.want_pitch = a.pitch_error;
    }
};

/// A species with rules for the original games' world only.
class narrow_toy final : public combat::enemy_species {
public:
    int number() const override { return 2; }
    void spawn_encounter(combat::world&, int, int) const override {}
    void think(combat::world&, int, const combat::senses&) const override {}
};

/// A game with a species of number 2 whose fight is the maker `fight`, and the wide flag on.
hooks::game_data wide_game_with_species(const std::string& fight) {
    hooks::game_data data;
    EXPECT_EQ(read_says(data, R"({"world": "wide"})"), "");
    EXPECT_TRUE(common::add_game_data(data, "species.json",
                                      R"({"species": [{"number": 2, "name": "toy", "fight": ")" +
                                          fight + R"("}]})"));
    return data;
}

} // namespace

TEST(fight_world_file, a_game_without_the_file_flies_the_original_world_and_the_file_says_wide) {
    hooks::game_data data;
    EXPECT_EQ(data.fight_world.world, fight_world::kind::narrow);
    EXPECT_EQ(data.fight_world.given, 0u);
    EXPECT_EQ(data.fight_world.given_more, 0u);
    EXPECT_EQ(read_says(data, R"({"world": "wide"})"), "");
    EXPECT_EQ(data.fight_world.world, fight_world::kind::wide);
    // (Every number left out is the default of the struct.)
    EXPECT_EQ(data.fight_world, [] {
        fight_world w;
        w.world = fight_world::kind::wide;
        return w;
    }());
    EXPECT_EQ(read_says(data, R"({"world": "narrow"})"), "");
    EXPECT_EQ(data.fight_world.world, fight_world::kind::narrow);
}

TEST(fight_world_file, the_numbers_it_gives_are_read_and_noted) {
    hooks::game_data data;
    ASSERT_EQ(read_says(data, R"({"world": "wide", "restitution": 450, "drift_decay": 12,
                                  "unpowered_drift_decay": 90, "thrust_cancel": 0, "damage_ref_mass": 600, "heavy_sound": 7})"),
              "");
    const auto& w = data.fight_world;
    EXPECT_EQ(w.restitution, 450);
    EXPECT_EQ(w.drift_decay, 12);
    EXPECT_EQ(w.unpowered_drift_decay, 90);
    EXPECT_EQ(w.thrust_cancel, 0);
    EXPECT_EQ(w.damage_ref_mass, 600);
    EXPECT_EQ(w.heavy_sound, 7);
    EXPECT_EQ(w.friction, fight_world{}.friction); // (not given: the default)
    EXPECT_NE(w.given, 0u);
    // A file that gives more is read over, not added to a file before it.
    hooks::game_data other;
    ASSERT_EQ(read_says(other, R"({"world": "wide", "friction": 0})"), "");
    EXPECT_EQ(other.fight_world.restitution, fight_world{}.restitution);
    EXPECT_EQ(other.fight_world.friction, 0);
}

TEST(fight_world_file, what_it_cannot_read_is_refused_naming_the_file_and_the_key) {
    const std::vector<std::pair<std::string, std::string>> refused = {
        {R"({"world": "wide", "no_such_key": 1})", "no_such_key"},
        {R"({"world": "wide", "restitution": 1001})", "restitution"},
        {R"({"world": "wide", "restitution": -1})", "restitution"},
        {R"({"world": "wide", "restitution": 1.5})", "restitution"},
        {R"({"world": "wide", "restitution": "300"})", "restitution"},
        {R"({"world": "wide", "restitution": true})", "restitution"},
        {R"({"world": "wide", "substeps_most": 0})", "substeps_most"},
        {R"({"world": "wide", "substeps_most": 257})", "substeps_most"},
        {R"({"world": "wide", "pair_steps_most": 65537})", "pair_steps_most"},
        {R"({"world": "wide", "spin_decay_frames": -1})", "spin_decay_frames"},
        {R"({"world": "wide", "spin_decay_frames": 10001})", "spin_decay_frames"},
        {R"({"world": "wide", "shots_inherit_velocity": 2})", "shots_inherit_velocity"},
        {R"({"world": "wide", "shots_inherit_velocity": -1})", "shots_inherit_velocity"},
        {R"({"world": "wide", "explosion_keeps_velocity": 2})", "explosion_keeps_velocity"},
        {R"({"world": "wide", "ship_ship": 2})", "ship_ship"},
        {R"({"world": "wide", "unpowered_drift_decay": -1})", "unpowered_drift_decay"},
        {R"({"world": "wide", "spin_scale": 1001})", "spin_scale"},
        {R"({"world": "wide", "spin_scale": -1})", "spin_scale"},
        {R"({"world": "wide", "player_mass": 0})", "player_mass"},
        {R"({"world": "wide", "damage_ref_mass": 0})", "damage_ref_mass"},
        {R"({"world": "wide", "bump_sound": -2})", "bump_sound"},
        {R"({"world": "wide", "shake_frames": 101})", "shake_frames"},
        {R"({"world": "wide", "shake_least": 9, "shake_most": 8})", "shake_least"},
        {R"({"world": "sideways"})", "world"},
        {R"({"world": 1})", "world"},
        {R"({"restitution": 300})", "world"},
        {R"({"world": "narrow", "restitution": 300})", "wide"},
        {R"({"world": "narrow", "spin_about_centre": 1})", "wide"},
        {R"({"world": "narrow", "rigid_contacts": 1})", "wide"},
        {R"({"world": "narrow", "rigid_spin_cap": 400})", "wide"},
        {R"({"world": "narrow", "hold_torque": 4})", "wide"},
        {R"({"world": "wide", "hold_torque": -1})", "hold_torque"},
        {R"({"world": "wide", "hold_mass_ref": 65536})", "hold_mass_ref"},
        {R"({"world": "wide", "hold_power_ref": 32768})", "hold_power_ref"},
        {R"({"world": "wide", "thrust_accel": -1})", "thrust_accel"},
        {R"({"world": "wide", "thrust_power_ref": 32768})", "thrust_power_ref"},
        {R"({"world": "wide", "player_speed_percent": 0})", "player_speed_percent"},
        {R"({"world": "wide", "player_speed_percent": 1001})", "player_speed_percent"},
        {R"({"world": "narrow", "player_speed_percent": 125})", "wide"},
        {R"({"world": "wide", "reverse_fraction": 1001})", "reverse_fraction"},
        {R"({"world": "wide", "scenery_bodies": 17})", "scenery_bodies"},
        {R"({"world": "wide", "scenery_bodies": -1})", "scenery_bodies"},
        {R"({"world": "narrow", "scenery_bodies": 2})", "wide"},
        {R"({"world": "wide", "sky_bodies": 9})", "sky_bodies"},
        {R"({"world": "wide", "sky_bodies": -1})", "sky_bodies"},
        {R"({"world": "narrow", "sky_bodies": 2})", "wide"},
        {R"({"world": "wide", "gyro_terms": 2})", "gyro_terms"},
        {R"({"world": "wide", "contact_points": 9})", "contact_points"},
        {R"({"world": "wide", "part_mass": 2})", "part_mass"},
        {R"({"world": "narrow", "gyro_terms": 1})", "wide"},
        {R"({"world": "narrow", "thrust_accel": 4})", "wide"},
        {R"({"world": "wide", "bolt_mass": -1})", "bolt_mass"},
        {R"({"world": "wide", "bolt_mass": 1000001})", "bolt_mass"},
        {R"({"world": "wide", "missile_mass": 1000001})", "missile_mass"},
        {R"({"world": "wide", "recoil_fraction": 1001})", "recoil_fraction"},
        {R"({"world": "wide", "recoil_fraction": 500})", "bolt_mass"},
        {R"({"world": "wide", "blast_impulse": 100001, "blast_radius": 5})", "blast_impulse"},
        {R"({"world": "wide", "blast_impulse": 100})", "blast_radius"},
        {R"({"world": "wide", "blast_radius": 32768})", "blast_radius"},
        {R"({"world": "wide", "damage_by_energy": 2})", "damage_by_energy"},
        {R"({"world": "wide", "gravity_constant": 1000001})", "gravity_constant"},
        {R"({"world": "wide", "gravity_constant": -1})", "gravity_constant"},
        {R"({"world": "wide", "gravity_feel": 8})", "gravity_feel"},
        {R"({"world": "wide", "gravity_reach": 8388608})", "gravity_reach"},
        {R"({"world": "wide", "gravity_between": 2})", "gravity_between"},
        {R"({"world": "wide", "gravity_through_thrust": 2})", "gravity_through_thrust"},
        {R"({"world": "wide", "leash_banner": 2})", "leash_banner"},
        {R"({"world": "narrow", "leash_banner": 1})", "wide"},
        {R"({"world": "wide", "recall_frames": 30001})", "recall_frames"},
        {R"({"world": "wide", "recall_speed": 0})", "recall_speed"},
        {R"({"world": "wide", "recall_speed": 256})", "recall_speed"},
        {R"({"world": "wide", "recall_close_speed": 0})", "recall_close_speed"},
        {R"({"world": "wide", "recall_speed": 5, "recall_close_speed": 6})", "recall_close_speed"},
        {R"({"world": "wide", "recall_tolerance": 0})", "recall_tolerance"},
        {R"({"world": "wide", "recall_tolerance": 2001})", "recall_tolerance"},
        {R"({"world": "wide", "recall_standoff": 4001})", "recall_standoff"},
        {R"({"world": "wide", "turret_damage": 10001})", "turret_damage"},
        {R"({"world": "wide", "turret_damage": -1})", "turret_damage"},
        {R"({"world": "narrow", "turret_damage": 25})", "wide"},
        {R"({"world": "wide", "hit_effects": 2})", "hit_effects"},
        {R"({"world": "wide", "hit_shake": 80})", "hit_effects"},
        {R"({"world": "wide", "hit_nudge": 5})", "hit_effects"},
        {R"({"world": "wide", "hit_effects": 1, "hit_shake": 80, "shake_frames": 0})",
         "shake_frames"},
        {R"({"world": "wide", "hit_effects": 1, "hit_nudge": 100001})", "hit_nudge"},
        {R"({"world": "narrow", "hit_effects": 1})", "wide"},
        {R"({"world": "narrow", "recall_frames": 100})", "wide"},
        {R"({"world": "narrow", "gravity_constant": 4})", "wide"},
        {R"({"world": "narrow", "bolt_mass": 4})", "wide"},
        {R"({"spin_about_centre": 1})", "world"},
        {R"([])", "object"},
        {R"({)", ""},
    };
    for (const auto& [text, key] : refused) {
        hooks::game_data data;
        const auto said = read_says(data, text);
        EXPECT_NE(said.find("rules/fight_world.json"), std::string::npos) << text << ": " << said;
        EXPECT_NE(said.find(key), std::string::npos) << text << ": " << said;
        EXPECT_EQ(data.fight_world.world, fight_world::kind::narrow) << text; // (nothing changed)
    }
}

TEST(fight_world_file, a_mod_cannot_give_it_and_a_long_file_is_refused) {
    hooks::game_data data;
    const auto said = common::add_mod_data(data, common::fight_world_file, R"({"world": "wide"})");
    ASSERT_FALSE(said);
    EXPECT_NE(said.error().message.find("rules/fight_world.json"), std::string::npos);
    EXPECT_EQ(data.fight_world.world, fight_world::kind::narrow);
    EXPECT_NE(read_says(data, std::string(5000, ' ') + R"({"world": "wide"})"), "");
}

TEST(fight_world_file, every_number_of_the_struct_can_be_given_and_every_default_is_in_range) {
    // The schema's defaults are the struct's: a file that gives each default reads back the same.
    const fight_world d;
    const std::string text =
        R"({"world": "wide", "substeps_most": 32, "pair_steps_most": 4096, "restitution": 300,
            "friction": 100, "scrape_speed": 90, "spin_scale": 250, "spin_cap": 160,
            "spin_decay_frames": 17, "thrust_cancel": 800, "drift_decay": 0,
            "unpowered_drift_decay": 0, "damage_ref_speed": 740, "damage_ref": 80, "damage_cap": 120,
            "damage_floor_speed": 220, "damage_ref_mass": 441, "bump_rest_frames": 30,
            "player_mass": 512, "ship_ship": 1, "debris_most": 0, "debris_life": 15,
            "debris_speed": 300, "debris_model": 5, "bump_sound": 10, "heavy_sound": -1,
            "scrape_sound": -1, "heavy_impulse": 0, "shake_least": 4, "shake_most": 24,
            "shake_frames": 8, "shots_inherit_velocity": 0,
            "explosion_keeps_velocity": 0, "rigid_contacts": 0, "spin_about_centre": 0,
            "rigid_spin_cap": 0, "hold_torque": 0, "hold_mass_ref": 0, "hold_power_ref": 0,
            "thrust_accel": 0, "thrust_power_ref": 0, "reverse_fraction": 0,
            "scenery_bodies": 0, "gyro_terms": 0, "contact_points": 0, "part_mass": 0, "bolt_mass": 0,
            "missile_mass": 0, "recoil_fraction": 0, "blast_impulse": 0, "blast_radius": 0, "damage_by_energy": 0,
            "gravity_constant": 0, "gravity_feel": 3, "gravity_reach": 0, "gravity_between": 0,
            "gravity_through_thrust": 0, "leash_banner": 0, "recall_frames": 0,
            "recall_speed": 200, "recall_close_speed": 8, "recall_tolerance": 40,
            "recall_standoff": 600, "sky_bodies": 0, "turret_damage": 0})";
    hooks::game_data data;
    ASSERT_EQ(read_says(data, text), "");
    auto expected = d;
    expected.world = fight_world::kind::wide;
    expected.given = data.fight_world.given;
    expected.given_more = data.fight_world.given_more;
    EXPECT_EQ(data.fight_world, expected);
    EXPECT_EQ(data.fight_world.given, ~0ull);   // (the first 64 numbers, each noted where it was)
    EXPECT_EQ(data.fight_world.given_more, 0u); // (the mask's second word: no number beyond 64 yet)
}

TEST(fight_world_pack, the_players_speed_percent_is_read_and_is_a_hundred_when_not_given) {
    hooks::game_data data;
    ASSERT_EQ(read_says(data, R"({"world": "wide"})"), "");
    EXPECT_EQ(data.fight_world.player_speed_percent, 100);
    ASSERT_EQ(read_says(data, R"({"world": "wide", "player_speed_percent": 125})"), "");
    EXPECT_EQ(data.fight_world.player_speed_percent, 125);
}

TEST(fight_world_pack, the_hit_numbers_are_read_and_land_in_the_masks_second_word) {
    hooks::game_data data;
    ASSERT_EQ(
        read_says(data,
                  R"({"world": "wide", "hit_effects": 1, "hit_shake": 120, "hit_nudge": 25})"),
        "");
    EXPECT_EQ(data.fight_world.hit_effects, 1);
    EXPECT_EQ(data.fight_world.hit_shake, 120);
    EXPECT_EQ(data.fight_world.hit_nudge, 25);
    EXPECT_NE(data.fight_world.given_more, 0u);
    EXPECT_EQ(data.fight_world.given, 0u);
}

TEST(fight_world_pack,
     the_craft_thruster_numbers_are_read_bounded_and_land_in_the_masks_second_word) {
    hooks::game_data data;
    ASSERT_EQ(
        read_says(data, R"({"world": "wide", "craft_thruster_sway": 36, "craft_thruster_heave": 30,
                                 "craft_thruster_surge": 48, "craft_thruster_roll": 240,
                                 "craft_thruster_top": 24})"),
        "");
    EXPECT_EQ(data.fight_world.craft_thruster_sway, 36);
    EXPECT_EQ(data.fight_world.craft_thruster_heave, 30);
    EXPECT_EQ(data.fight_world.craft_thruster_surge, 48);
    EXPECT_EQ(data.fight_world.craft_thruster_roll, 240);
    EXPECT_EQ(data.fight_world.craft_thruster_top, 24);
    EXPECT_EQ(data.fight_world.given, 0u);
    EXPECT_NE(data.fight_world.given_more, 0u);
    hooks::game_data bad;
    EXPECT_NE(read_says(bad, R"({"world": "wide", "craft_thruster_sway": 100001})"), "");
    EXPECT_NE(read_says(bad, R"({"world": "wide", "craft_thruster_top": 32768})"), "");
    EXPECT_NE(read_says(bad, R"({"world": "wide", "craft_thruster_roll": -1})"), "");
}

TEST(fight_world_pack, the_craft_recoil_centre_is_read_and_bounded_and_off_by_default) {
    hooks::game_data data;
    ASSERT_EQ(read_says(data, R"({"world": "wide", "craft_recoil_centre": 1})"), "");
    EXPECT_EQ(data.fight_world.craft_recoil_centre, 1);
    EXPECT_NE(data.fight_world.given_more, 0u);
    hooks::game_data plain;
    ASSERT_EQ(read_says(plain, R"({"world": "wide"})"), "");
    EXPECT_EQ(plain.fight_world.craft_recoil_centre, 0);
    hooks::game_data bad;
    EXPECT_NE(read_says(bad, R"({"world": "wide", "craft_recoil_centre": 2})"), "");
    EXPECT_NE(read_says(bad, R"({"world": "wide", "craft_recoil_centre": -1})"), "");
}

TEST(fight_world_pack, the_craft_bolts_mass_is_read_and_bounded_and_off_by_default) {
    hooks::game_data data;
    ASSERT_EQ(read_says(data, R"({"world": "wide", "blaster_bolt_mass": 70})"), "");
    EXPECT_EQ(data.fight_world.blaster_bolt_mass, 70);
    hooks::game_data plain;
    ASSERT_EQ(read_says(plain, R"({"world": "wide"})"), "");
    EXPECT_EQ(plain.fight_world.blaster_bolt_mass, 0);
    hooks::game_data bad;
    EXPECT_NE(read_says(bad, R"({"world": "wide", "blaster_bolt_mass": -1})"), "");
    EXPECT_NE(read_says(bad, R"({"world": "wide", "blaster_bolt_mass": 1000001})"), "");
}

TEST(fight_world_pack, the_fixtures_one_good_and_two_refused) {
    hooks::game_data good;
    EXPECT_EQ(pack_read_says("starspeed_fight_world_ok", fixture("fight_world_ok.json"), good), "");
    EXPECT_EQ(good.fight_world.world, fight_world::kind::wide);
    EXPECT_EQ(good.fight_world.drift_decay, 0);
    for (const char* name : {"fight_world_bad_key.json", "fight_world_bad_range.json"}) {
        hooks::game_data data;
        const auto said = pack_read_says("starspeed_fight_world_bad", fixture(name), data);
        EXPECT_NE(said.find("rules/fight_world.json"), std::string::npos) << name << ": " << said;
        EXPECT_EQ(data.fight_world.world, fight_world::kind::narrow) << name;
    }
}

TEST(fight_world_pack, a_table_of_more_than_64_objects_is_refused_whatever_the_world) {
    hooks::game_data data;
    ASSERT_EQ(read_says(data, R"({"world": "wide"})"), "");
    const auto said = common::add_game_data(data, common::fight_shape_file, R"({"objects": 65})");
    ASSERT_FALSE(said);
    EXPECT_NE(said.error().message.find("objects"), std::string::npos);
}

TEST(fight_world_species, a_wide_game_is_refused_when_a_species_that_fights_has_no_wide_rules) {
    combat::species_makers makers;
    makers.add("wide_one", [](const combat::stats_book&) { return std::make_shared<wide_toy>(); });
    makers.add("narrow_one",
               [](const combat::stats_book&) { return std::make_shared<narrow_toy>(); });
    const hooks::species_handlers handlers;
    const combat::stats_book stats;
    EXPECT_TRUE(
        common::check_game_data(wide_game_with_species("wide_one"), makers, stats, handlers));
    const auto refused =
        common::check_game_data(wide_game_with_species("narrow_one"), makers, stats, handlers);
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("rules/fight_world.json"), std::string::npos);
    EXPECT_NE(refused.error().message.find("toy"), std::string::npos);
    // The same species in a game that does not ask for the wide world is not judged.
    hooks::game_data narrow;
    ASSERT_TRUE(common::add_game_data(
        narrow, "species.json",
        R"({"species": [{"number": 2, "name": "toy", "fight": "narrow_one"}]})"));
    EXPECT_TRUE(common::check_game_data(narrow, makers, stats, handlers));
}
