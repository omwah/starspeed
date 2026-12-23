// A mod's species in a fight of the wide world: `fight` and its objects as the flat world has them,
// with the wide world's exact numbers and its own fields (drift, the speed chased, mass, bank),
// writes out of range refused with the field named, and a fight flown by a mod's functions that
// comes out the same every time.
#include "games/builtin_modules.h"
#include "games/common/campaign/game_data_files.h"
#include "games/common/combat/enemy_species.h"
#include "games/common/hooks/fight_rules.h"
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/mod_host.h"
#include "games/common/hooks/traits.h"
#include "games/common/script/lua_mod_loader.h"
#include "games/common/script/lua_species.h"
#include "games/dos16/combat/world.h"
#include "games/dos16/script/lua_flat_fight.h"
#include "games/originals/combat/original_species.h"
#include "games/wide/combat/wide_world.h"
#include "games/wide/script/lua_wide_fields.h"
#include "temp_root.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <map>
#include <memory>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;
namespace ext = starspeed::ext;
namespace core = starspeed::core;
namespace hooks = starspeed::games::hooks;
namespace combat = starspeed::games::combat;
namespace wide = starspeed::games::combat::wide;
using starspeed::games::script::lua_mod_loader;
using starspeed::games::script::lua_sources;

/// A module's host that keeps only what a species' mod registers.
class species_host final : public hooks::mod_host {
public:
    species_host(ext::context& context, std::shared_ptr<combat::species_makers> makers)
        : context_(context), makers_(std::move(makers)) {}
    std::string_view id() const override { return context_.current_mod(); }
    hooks::game_kind kind() const override { return hooks::game_kind::pack; }
    ext::context& context() override { return context_; }
    core::result<void> register_action(starspeed::games::ui::binding_entry) override { return {}; }
    void register_flight_layer(starspeed::games::controls::flight_layer_spec) override {}
    void register_species_maker(std::string name, combat::species_makers::maker make) override {
        makers_->add(std::move(name), std::move(make));
    }
    void register_species_from_files(std::string, combat::species_makers::file_maker) override {}
    core::result<void> register_ship_stats(std::string_view) override { return {}; }
    std::shared_ptr<const combat::species_makers> species_maker_catalog() const override {
        return makers_;
    }
    void register_aftermath(std::string, hooks::species_handlers::aftermath) override {}
    void register_spared_base(std::string, hooks::species_handlers::spared_base) override {}
    void register_story_event(std::string, hooks::species_handlers::story_event) override {}
    void register_stock_rule(std::string, hooks::species_handlers::stock_rule) override {}
    void register_fight_sheet(hooks::species_handlers::fight_sheet) override {}
    void register_talk_extras(hooks::species_handlers::talk_extras) override {}
    std::shared_ptr<const hooks::species_handlers> species_handler_catalog() const override {
        return {};
    }
    core::result<void> add_data(std::string_view, std::string_view) override { return {}; }

private:
    ext::context& context_;
    std::shared_ptr<combat::species_makers> makers_;
};

/// A species of the original games' kind: no rules for the wide world.
class narrow_enemy final : public combat::dos_enemy_species {
public:
    int number() const override { return 3; }
    void spawn_encounter(combat::world&, int, int) const override {}
    void think(combat::world&, int, const combat::senses&) const override {}
};

/// A species that flies wide: it notes what it is asked.
class wide_enemy final : public combat::wide_enemy_species {
public:
    explicit wide_enemy(std::vector<std::string>& log) : log_(log) {}
    int number() const override { return 4; }
    void spawn_wide(wide::wide_world& w, int level, int stage) const override {
        log_.push_back("spawn " + std::to_string(level) + " " + std::to_string(stage));
        const int n = w.allocate();
        w.bodies[static_cast<std::size_t>(n)].set_state(0x405);
    }
    void think_wide(wide::wide_world& w, int index, const combat::senses& s) const override {
        log_.push_back("think " + std::to_string(index) + (s.player_firing ? " firing" : ""));
        w.bodies[static_cast<std::size_t>(index)].speed = 10;
    }
    void before_remove_wide(wide::wide_world&, int index) const override {
        log_.push_back("remove " + std::to_string(index));
    }

private:
    std::vector<std::string>& log_;
};

/// The rules underneath: none for species 2, a narrow one for 3, a wide one for 4.
class some_fights final : public hooks::fight_rules {
public:
    explicit some_fights(std::vector<std::string>& log) : log_(log) {}
    std::shared_ptr<const combat::enemy_species> species(hooks::species_number number,
                                                         const hooks::fight_data&) const override {
        if (number == hooks::species_number{3})
            return std::make_shared<narrow_enemy>();
        if (number == hooks::species_number{4})
            return std::make_shared<wide_enemy>(log_);
        return nullptr;
    }

private:
    std::vector<std::string>& log_;
};

/// A box from the flat world's way of writing one.
combat::hit_box box_of(int x, int y, int z, int dx, int dy, int dz) {
    combat::hit_box b;
    b.x = static_cast<std::int16_t>(x), b.y = static_cast<std::int16_t>(y),
    b.z = static_cast<std::int16_t>(z);
    b.dx = static_cast<std::int16_t>(dx), b.dy = static_cast<std::int16_t>(dy),
    b.dz = static_cast<std::int16_t>(dz);
    return b;
}

/// Boxes for the player's tug and three models of the enemy's.
combat::hit_boxes::lists some_boxes() {
    combat::hit_boxes::lists lists;
    lists.player = {{}, {box_of(-60, -120, -40, 120, 240, 80)}};
    lists.species.assign(3, {});
    lists.species[2] = {
        {box_of(-150, -800, -150, 300, 1600, 300), box_of(-500, 500, -150, 1000, 300, 300)},
        {box_of(-20, -100, -20, 40, 200, 40), box_of(-350, -50, -12, 700, 100, 24)},
        {box_of(-50, -50, -50, 100, 100, 100)}};
    return lists;
}

/// What a wide fight is made of (the environment points into it, so it stays where it is made).
struct rig {
    combat::hit_boxes boxes{some_boxes()};
    core::msc_lcg rng{1};
    combat::environment env;
    rig() {
        env.boxes = &boxes;
        env.rng = &rng;
        env.species = 2;
        env.shape.objects = 40;
    }
    rig(const rig&) = delete;
    rig& operator=(const rig&) = delete;
};

/// Mods on disk, loaded as the program loads them, over the rules of `some_fights`.
class lua_wide : public ::testing::Test {
protected:
    void SetUp() override {
        root_ = starspeed::test_files::temp_root() /
                ("starspeed_lua_wide_" +
                 std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()));
        fs::remove_all(root_);
        services_.provide<hooks::fight_rules>("game", std::make_unique<some_fights>(asked_));
    }
    void TearDown() override { fs::remove_all(root_); }

    core::result<void> load_one(const std::string& source) {
        fs::create_directories(root_ / "m");
        std::ofstream(root_ / "m" / "main.lua", std::ios::binary) << source;
        ext::found_mod mod;
        mod.manifest.id = "m";
        mod.manifest.kind = ext::mod_kind::lua;
        mod.dir = root_ / "m";
        lua_sources sources;
        sources.stream = stream_;
        sources.make_host = [this](ext::context& c) -> std::unique_ptr<hooks::mod_host> {
            return std::make_unique<species_host>(c, makers_);
        };
        sources.data = &data_;
        sources.game_module = "starspeed.some-game";
        sources.log = [this](std::string_view, std::string_view line) { log_.emplace_back(line); };
        sources.parts.assign(starspeed::games::builtin_script_parts().begin(),
                             starspeed::games::builtin_script_parts().end());
        sources.worlds.assign(starspeed::games::builtin_script_worlds().begin(),
                              starspeed::games::builtin_script_worlds().end());
        loader_ =
            std::make_shared<lua_mod_loader>(std::move(sources), std::vector<ext::found_mod>{mod});
        modules_.register_kind(loader_);
        return modules_.load({mod.manifest}, context_);
    }
    std::shared_ptr<const combat::enemy_species> species(int number) {
        const hooks::fight_data data{
            combat::original_stats_book(), from_game_,
            [](hooks::species_number) -> const hooks::species_traits* { return nullptr; }};
        return ext::service_ref<hooks::fight_rules>(services_)->species(
            hooks::species_number{static_cast<std::uint8_t>(number)}, data);
    }
    bool switched_off() const {
        return std::any_of(log_.begin(), log_.end(), [](const std::string& line) {
            return line.find("switched off") != std::string::npos;
        });
    }
    /// A wide world with the player's two bodies and a ship of the enemy's at index 2.
    std::unique_ptr<wide::wide_world> world_with_a_ship() {
        auto w = std::make_unique<wide::wide_world>(rig_.env, combat::fight_world{});
        wide::spawn_player(*w);
        const int n = w->allocate();
        auto& o = w->bodies[static_cast<std::size_t>(n)];
        o.set_state(0x205);
        o.model = 0x102;
        o.at = o.previous = {0, 3000 * 256, 0};
        o.hull = 500;
        o.radius = 60;
        return w;
    }

    fs::path root_;
    core::shared_rng stream_{5};
    ext::registry services_;
    ext::event_bus events_;
    ext::context context_{services_, events_};
    ext::module_loader modules_;
    std::shared_ptr<lua_mod_loader> loader_;
    hooks::game_data data_;
    std::shared_ptr<combat::species_makers> makers_ = std::make_shared<combat::species_makers>();
    std::map<std::string, core::byte_vector> from_game_;
    std::vector<std::string> asked_, log_;
    rig rig_;
};

/// The mod of the fight flown for a thousand frames: three ships that chase the player's ship
/// with the wide world's inertia, ease off when struck, and fire when near and closing.
const char* const chasing_mod = R"(starspeed.species(2, {
    spawn = function(base, level)
        for k = 0, 2 do
            local n = fight.allocate()
            local s = fight.object(n)
            s.category, s.owner, s.model = 5, 2, 0x100 + k
            s.x, s.y, s.z = k * 700 - 700, 4000, k * 100
            s.hull, s.radius, s.target = 20000, 300, 0
            s.speed, s.top_speed, s.turn_rate = 120, 200, 3000
            s.mass, s.want_speed, s.accel = 1000 + 700 * k, 160, 4
            s.bank_gain, s.bank_limit = 4, 4000
        end
    end,
    think = function(base, i, senses)
        local s = fight.object(i)
        if s.category ~= 5 then return end
        local a = fight.aim_at(i, 0)
        s.want_yaw, s.want_pitch = a.yaw_error, a.pitch_error
        local hit = fight.impact(i)
        if hit and hit.frames < 10 then
            s.want_speed = 40
            s.vx = s.vx + hit.nx // 4096
        else
            s.want_speed = 160
        end
        if fight.distance(i, 0) < 3000 and fight.closing(i, 0) > 0 and s.cooldown <= 0 then
            fight.fire_bolt(i, i % 4, 2000, 20, 40)
            s.cooldown = 12
        end
        s.cooldown = s.cooldown - 1
        if fight.paths_cross(i, 0) then s.timer = s.timer + 1 end
    end,
}))";

/// Flies the chasing mod's fight for `frames` frames; the hash of every frame.
std::vector<std::uint64_t> fly(const combat::enemy_species& species, int frames) {
    rig r;
    wide::wide_world w(r.env, combat::fight_world{});
    w.begin(combat::fight_setup{}, &species);
    std::vector<std::uint64_t> hashes;
    for (int f = 0; f < frames; ++f) {
        w.bodies[0].speed = f % 200 < 100 ? 60 : 0;
        w.step(combat::frame_input{}, &species);
        hashes.push_back(w.hash());
    }
    return hashes;
}

} // namespace

TEST_F(lua_wide, a_species_flies_a_wide_fight_for_a_thousand_frames_the_same_way_every_time) {
    ASSERT_TRUE(load_one(chasing_mod));
    const auto made = species(2);
    ASSERT_TRUE(made);
    EXPECT_TRUE(made->flies_wide());
    const auto first = fly(*made, 1000);
    const auto second = fly(*made, 1000);
    ASSERT_EQ(first, second);
    EXPECT_FALSE(switched_off()) << (log_.empty() ? "" : log_.back());
    // If a change moves this on purpose, copy the printed value here and say why in the commit.
    // It must be the same on every compiler: it is not if the binding or the world takes a number
    // that is not whole.
    EXPECT_EQ(first.back(), 0x69b418ba6295b0bau) << std::hex << first.back();

    // The fight was a fight: the ships came, struck and fired.
    rig r;
    wide::wide_world w(r.env, combat::fight_world{});
    w.begin(combat::fight_setup{}, made.get());
    ASSERT_EQ(w.count, 5);
    EXPECT_EQ(w.bodies[3].mass, 1700);
    EXPECT_EQ(w.bodies[4].bank_limit, 4000);
    int bolts = 0;
    for (int f = 0; f < 1000; ++f) {
        w.bodies[0].speed = f % 200 < 100 ? 60 : 0;
        w.events.clear();
        w.step(combat::frame_input{}, made.get());
        for (const auto& e : w.events)
            bolts += e.what == combat::event::kind::sound && e.value == 3; // (a bolt's sound)
    }
    EXPECT_GT(w.bumps, 0);
    EXPECT_GT(bolts, 0);
}

TEST_F(lua_wide, read_and_write_every_field_of_a_wide_object) {
    ASSERT_TRUE(load_one(R"(starspeed.species(2, {think = function(base, i)
        local s = fight.object(i)
        print(s.x, s.y, s.z, s.y_fine, s.heading, s.hull, s.radius, s.category, s.owner, s.target)
        s.x, s.y, s.z = -5, 4000, 7
        s.z_fine = 7 * 256 + 3
        s.previous_x = 12
        s.heading, s.pitch, s.roll = 0x4000, -0x1000, 0x10000 + 0x200
        s.vx, s.vy, s.vz = -300, 200, 100
        s.speed, s.top_speed, s.want_speed, s.accel = 70, 300, 250, 6
        s.mass, s.bank_gain, s.bank_limit, s.bank = 1234, 3, 5000, -20
        s.hold_mass = 77
        s.want_yaw, s.want_pitch, s.turn_rate = -32768, 32767, 2000
        s.timer, s.cooldown, s.step = 2000000000, -5, 9
        s.damage_taken, s.damage_dealt, s.hull, s.radius = 100000, 7, 16000000, 70000
        s.target, s.category, s.owner, s.model = 0, 5, 2, 0x101
        s.flag_36, s.mode, s.light, s.flash, s.weapons, s.kind = 1, 2, 3, 4, 5, 6
        s.part_offset = {-100000, 0, 3}
        local seen = {}
        for _, name in ipairs{"x", "z", "z_fine", "previous_x", "heading", "pitch", "roll", "vx", "want_speed",
                              "accel", "mass", "bank_gain", "bank_limit", "bank", "want_yaw", "timer", "hull",
                              "radius", "model", "kind"} do
            seen[#seen + 1] = s[name]
        end
        print(table.concat(seen, " "))
        local p = s.part_offset
        print(p[1], p[2], p[3])
    end}))"));
    auto w = world_with_a_ship();
    w->bodies[2].spin = {5, 6, 7};
    const auto made = species(2);
    made->wide()->think_wide(*w, 2, {});
    ASSERT_FALSE(switched_off()) << log_.back();
    ASSERT_EQ(log_.size(), 3u);
    EXPECT_EQ(log_[0], "0\t3000\t0\t768000\t0\t500\t60\t5\t2\t-1");
    EXPECT_EQ(log_[1], "-5 7 1795 12 16384 61440 512 -300 250 6 1234 3 5000 -20 -32768 2000000000 "
                       "16000000 70000 257 6");
    EXPECT_EQ(log_[2], "-100000\t0\t3");
    const auto& o = w->bodies[2];
    EXPECT_EQ(o.at.x, -5 * 256);
    EXPECT_EQ(o.at.y, 4000 * 256);
    EXPECT_EQ(o.at.z, 7 * 256 + 3);
    EXPECT_EQ(o.previous.x, 12 * 256);
    EXPECT_EQ(o.drift, (wide::vec{-300, 200, 100}));
    EXPECT_EQ(o.mass, 1234);
    EXPECT_EQ(o.hold_mass, 77);
    // The angles set the attitude, and a set attitude stops the spin.
    EXPECT_EQ(o.heading, 0x40000000u);
    EXPECT_EQ(o.pitch, 0xF0000000u);
    EXPECT_EQ(o.roll, 0x02000000u);
    EXPECT_EQ(o.facing, wide::from_angles(0x40000000u, 0xF0000000u, 0x02000000u));
    EXPECT_EQ(o.spin, (wide::vec{}));
    EXPECT_EQ(o.step, 9);
    EXPECT_EQ(o.cooldown, -5);
    EXPECT_EQ(o.target, 0);
    EXPECT_EQ(o.flag_36, 1);
    EXPECT_EQ(o.weapons, 5);
}

TEST_F(lua_wide, refuse_a_value_out_of_range_and_name_the_field) {
    ASSERT_TRUE(load_one(R"(starspeed.species(2, {think = function(base, i)
        local s = fight.object(i)
        for _, case in ipairs{{"x", 4194304}, {"y_fine", -1073741825}, {"vx", 16777217}, {"speed", -1048577},
                              {"accel", -1}, {"mass", 65536}, {"bank_gain", 32768}, {"want_yaw", -32769},
                              {"target", 40}, {"target", -2}, {"category", 256}, {"hull", 16777217},
                              {"radius", 262145}, {"model", -1}, {"step", 2147483648}} do
            local ok, why = pcall(function() s[case[1]] = case[2] end)
            print(ok, why)
        end
        print(pcall(function() s.part_offset = {0, 4194304, 0} end))
        print(pcall(function() s.nothing = 1 end))
        print(pcall(function() return s.nothing end))
        print(pcall(function() s.x = 1.5 end))
    end}))"));
    auto w = world_with_a_ship();
    const auto before = w->bodies[2];
    species(2)->wide()->think_wide(*w, 2, {});
    ASSERT_FALSE(switched_off());
    const std::vector<std::pair<std::string, std::string>> named = {
        {"x", "-4194304 to 4194303"},
        {"y_fine", "-1073741824 to 1073741823"},
        {"vx", "-16777216 to 16777216"},
        {"speed", "-1048576 to 1048576"},
        {"accel", "0 to 1048576"},
        {"mass", "0 to 65535"},
        {"bank_gain", "-32768 to 32767"},
        {"want_yaw", "-32768 to 32767"},
        {"target", "-1 to 39"},
        {"target", "-1 to 39"},
        {"category", "0 to 255"},
        {"hull", "-16777216 to 16777216"},
        {"radius", "-262144 to 262144"},
        {"model", "0 to 65535"},
        {"step", "-2147483648 to 2147483647"}};
    ASSERT_EQ(log_.size(), named.size() + 4);
    for (std::size_t k = 0; k < named.size(); ++k) {
        EXPECT_EQ(log_[k].rfind("false\t", 0), 0u) << log_[k];
        EXPECT_NE(log_[k].find(named[k].first + " is not " + named[k].second), std::string::npos)
            << log_[k];
    }
    EXPECT_NE(log_[named.size()].find("part_offset is not -4194304 to 4194303"), std::string::npos)
        << log_[named.size()];
    EXPECT_NE(log_[named.size() + 1].find("an object has no field 'nothing'"), std::string::npos);
    EXPECT_NE(log_[named.size() + 2].find("an object has no field 'nothing'"), std::string::npos);
    EXPECT_NE(log_[named.size() + 3].find("integer representation"), std::string::npos)
        << log_[named.size() + 3];
    // Nothing that was refused was written.
    const auto& o = w->bodies[2];
    EXPECT_EQ(o.at, before.at);
    EXPECT_EQ(o.drift, before.drift);
    EXPECT_EQ(o.mass, before.mass);
    EXPECT_EQ(o.target, before.target);
    EXPECT_EQ(o.part_offset, before.part_offset);
}

TEST_F(lua_wide, answer_how_far_how_fast_and_what_struck_with_the_wide_worlds_numbers) {
    ASSERT_TRUE(load_one(R"(starspeed.species(2, {think = function(base, i)
        local a = fight.aim_at(i, 0)
        print(a.dx, a.dy, a.dz, a.yaw_error, a.pitch_error, a.gap, fight.gap_to_player(i))
        print(fight.distance(i, 0), fight.distance(0, i), fight.closing(i, 0), fight.closing(0, i))
        print(fight.impact(0), fight.paths_cross(i, 0), fight.paths_cross(i, i))
        local hit = fight.impact(i)
        print(hit.strength, hit.frames, hit.scrape, hit.damaging, hit.other, hit.nx, hit.ny, hit.nz)
        print(fight.count, fight.size, fight.phase, fight.level, fight.bumped(i))
    end}))"));
    auto w = world_with_a_ship();
    auto& o = w->bodies[2];
    o.set_angles(0x80000000u, 0, 0); // (facing the player's ship)
    o.speed = 100;
    o.last_bump.strength = 77;
    o.last_bump.frames = 3;
    o.last_bump.scrape = true;
    o.last_bump.other = 0;
    o.last_bump.normal = {0, wide::one, -(wide::one / 2)};
    species(2)->wide()->think_wide(*w, 2, {});
    ASSERT_FALSE(switched_off()) << log_.back();
    ASSERT_EQ(log_.size(), 5u);
    const auto a = w->aim_at(2, 0);
    EXPECT_EQ(log_[0], std::to_string(a.dx) + "\t" + std::to_string(a.dy) + "\t" +
                           std::to_string(a.dz) + "\t" + std::to_string(a.yaw_error) + "\t" +
                           std::to_string(a.pitch_error) + "\t" + std::to_string(a.gap) + "\t" +
                           std::to_string(a.gap));
    EXPECT_EQ(a.dy, -3000);
    // 100 speed units a frame straight at the ship: closing at 100 from either side.
    EXPECT_EQ(log_[1], "3000\t3000\t100\t100");
    EXPECT_EQ(log_[2], "nil\tfalse\ttrue");
    EXPECT_EQ(log_[3], "77\t3\ttrue\tfalse\t0\t0\t65536\t-32768");
    EXPECT_EQ(log_[4], "3\t40\t2\t2\tfalse");
}

TEST_F(lua_wide, answer_a_ships_velocity_and_how_it_sees_a_place_and_set_it_to_fly_by_thrust) {
    ASSERT_TRUE(load_one(R"(starspeed.species(2, {think = function(base, i)
        local v = fight.velocity(i)
        print(v.x, v.y, v.z)
        local s = fight.object(i)
        local there = fight.object(0)
        local a, b = fight.aim_point(i, there.x, there.y, there.z), fight.aim_at(i, 0)
        print(a.yaw_error == b.yaw_error, a.pitch_error == b.pitch_error, a.distance, fight.distance(i, 0))
        print(pcall(fight.aim_point, i, 4194304, 0, 0))
        print(s.thrust_flight)
        s.thrust_flight = 1
        print(s.thrust_flight, pcall(function() s.thrust_flight = 2 end))
    end}))"));
    auto w = world_with_a_ship();
    auto& o = w->bodies[2];
    o.set_angles(0x80000000u, 0, 0); // (facing the player's ship)
    o.speed = 100;
    o.drift = {7 * 32, 0, -3 * 32};
    species(2)->wide()->think_wide(*w, 2, {});
    ASSERT_FALSE(switched_off()) << log_.back();
    ASSERT_EQ(log_.size(), 5u);
    EXPECT_EQ(log_[0], "7\t-100\t-3");
    EXPECT_EQ(log_[1], "true\ttrue\t3000\t3000");
    EXPECT_NE(log_[2].find("a place"), std::string::npos) << log_[2];
    EXPECT_EQ(log_[3], "0");
    EXPECT_EQ(log_[4].find("1\tfalse"), 0u) << log_[4];
    EXPECT_EQ(o.thrust_flight, 1);
}

TEST_F(lua_wide, give_the_wide_fights_functions_their_own_ranges_and_a_full_table_minus_one) {
    ASSERT_TRUE(load_one(R"(starspeed.species(2, {think = function(base, i)
        print(pcall(fight.remove, 1))
        print(pcall(fight.distance, 0, 40))
        print(pcall(fight.object, -1))
        local n, last = 0, nil
        repeat
            last = fight.allocate()
            if last >= 0 then fight.object(last).category, fight.object(last).owner = 7, 2 end
            n = n + 1
        until last == -1 or n > 100
        print(last, fight.count)
        print(fight.fire_bolt(i, 0, 1000, 5, 9))
        fight.sound(13)
        fight.flee(i, 100000)
        print(fight.phase)
    end}))"));
    auto w = world_with_a_ship();
    w->env().numbers.flee_distance = 50000;
    species(2)->wide()->think_wide(*w, 2, {});
    ASSERT_FALSE(switched_off()) << log_.back();
    ASSERT_EQ(log_.size(), 6u);
    EXPECT_NE(log_[0].find("an object's number is not 2 to 39"), std::string::npos) << log_[0];
    EXPECT_NE(log_[1].find("an object's number is not 0 to 39"), std::string::npos) << log_[1];
    EXPECT_NE(log_[2].find("an object's number is not 0 to 39"), std::string::npos) << log_[2];
    EXPECT_EQ(log_[3], "-1\t40");
    EXPECT_EQ(log_[4], "-1");
    EXPECT_EQ(log_[5], "3");
    EXPECT_EQ(w->bodies[2].state(), 0) << "a ship that flees farther than the flee distance";
    ASSERT_FALSE(w->events.empty());
    EXPECT_EQ(w->events.front().what, combat::event::kind::sound);
    EXPECT_EQ(w->events.front().value, 13);
}

TEST_F(lua_wide, keep_the_flat_worlds_fight_as_it_was) {
    ASSERT_TRUE(load_one(R"(starspeed.species(2, {think = function(base, i)
        print(pcall(function() return fight.impact end))
        print(pcall(function() return fight.object(i).vx end))
        print(pcall(function() fight.object(i).x = 40000 end))
        print(fight.object(i).x)
    end}))"));
    combat::world w{combat::environment{}};
    for (int k = 0; k < 3; ++k)
        w.objects[static_cast<std::size_t>(w.allocate())].set_state(k < 2 ? 0x103 : 0x205);
    w.objects[2].x = -7;
    species(2)->dos()->think(w, 2, {});
    ASSERT_EQ(log_.size(), 4u);
    EXPECT_NE(log_[0].find("'fight' has no 'impact'"), std::string::npos) << log_[0];
    EXPECT_NE(log_[1].find("an object has no field 'vx'"), std::string::npos) << log_[1];
    EXPECT_NE(log_[2].find("x is not -32768 to 32767"), std::string::npos) << log_[2];
    EXPECT_EQ(log_[3], "-7");
}

TEST_F(lua_wide, fly_wide_only_over_a_species_that_does_and_pass_the_rest_down) {
    ASSERT_TRUE(load_one(R"(
        for _, n in ipairs{2, 3, 4} do
            starspeed.species(n, {
                spawn = function(base, level, stage) base(level, 9) print("spawn", fight.count) end,
                think = function(base, i, senses) base(i, {player_firing = true}) end,
            })
        end)"));
    EXPECT_TRUE(species(2)->flies_wide()) << "a mod's own species with nothing underneath";
    EXPECT_FALSE(species(3)->flies_wide()) << "over a species with no wide rules";
    EXPECT_TRUE(species(4)->flies_wide());
    auto w = world_with_a_ship();
    const auto made = species(4);
    made->wide()->spawn_wide(*w, 1, 2);
    made->wide()->think_wide(*w, 2, {});
    made->wide()->before_remove_wide(*w, 2);
    EXPECT_EQ(asked_, (std::vector<std::string>{"spawn 1 9", "think 2 firing", "remove 2"}));
    EXPECT_EQ(w->bodies[2].speed, 10);
    ASSERT_EQ(log_.size(), 1u);
    EXPECT_EQ(log_[0], "spawn\t4");
    // Over the narrow species, its wide rules are asked for and refused, as for the species
    // itself.
    EXPECT_THROW(species(3)->wide()->think_wide(*w, 2, {}), std::logic_error);
}

TEST_F(lua_wide, keep_fight_for_the_call_and_put_back_the_flat_world_after_a_wide_one) {
    ASSERT_TRUE(load_one(R"(
        local kept
        starspeed.species(2, {think = function(base, i)
            kept = fight
            print(fight.size)
        end})
        starspeed.species(3, {think = function(base, i) print(pcall(function() return kept.size end)) end}))"));
    auto w = world_with_a_ship();
    combat::world flat{combat::environment{}};
    species(2)->wide()->think_wide(*w, 2, {});
    species(2)->dos()->think(flat, 2, {});
    species(3)->dos()->think(flat, 2, {});
    ASSERT_EQ(log_.size(), 3u);
    EXPECT_EQ(log_[0], "40");
    EXPECT_EQ(log_[1], "30");
    EXPECT_EQ(log_[2].rfind("false\t", 0), 0u) << log_[2];
    EXPECT_NE(log_[2].find("'fight' is for the call it was given to"), std::string::npos)
        << log_[2];
}

TEST_F(lua_wide, a_fight_kept_from_a_wide_call_is_no_fight_in_the_next_call_of_another_species) {
    ASSERT_TRUE(load_one(R"(
        local kept
        starspeed.species(2, {think = function(base, i) kept = fight end})
        starspeed.species(3, {think = function(base, i)
            print(pcall(function() return kept.size end))
            print(pcall(function() return kept.count end))
            print(pcall(function() return kept.object(0).x end))
        end}))"));
    auto w = world_with_a_ship();
    combat::world flat{combat::environment{}};
    species(2)->wide()->think_wide(*w, 2, {});
    // (The wide fight is still there: a binding that did not put its fight back would read it.)
    species(3)->dos()->think(flat, 2, {});
    ASSERT_EQ(log_.size(), 3u);
    for (const auto& line : log_) {
        EXPECT_EQ(line.rfind("false\t", 0), 0u) << line;
        EXPECT_NE(line.find("'fight' is for the call it was given to"), std::string::npos) << line;
    }
    // The same in a wide call of the other species.
    log_.clear();
    species(3)->wide()->think_wide(*w, 2, {});
    ASSERT_EQ(log_.size(), 3u);
    for (const auto& line : log_)
        EXPECT_EQ(line.rfind("false\t", 0), 0u) << line;
}

TEST_F(lua_wide,
       two_paths_cross_when_the_bodies_come_near_in_the_frame_and_not_when_they_stay_far) {
    auto w = world_with_a_ship(); // (body 2, 3000 units ahead of the tug, shape of model 0x102)
    const auto put = [&](int index, wide::vec from, wide::vec to) {
        auto& o = w->bodies[static_cast<std::size_t>(index)];
        o.previous = from, o.at = to;
    };
    const auto units = [](int x, int y, int z) { return wide::vec{x * 256, y * 256, z * 256}; };
    const auto crossing = [&] { return starspeed::games::script::wide_paths_cross(*w, 0, 2); };
    // Near: a hundred units apart, still.
    put(0, units(0, 0, 0), units(0, 0, 0));
    put(2, units(100, 0, 0), units(100, 0, 0));
    EXPECT_TRUE(crossing());
    EXPECT_TRUE(starspeed::games::script::wide_paths_cross(*w, 2, 0)) << "the same either way";
    // Far: a hundred thousand units apart, still, on each axis in turn.
    for (int axis = 0; axis < 3; ++axis) {
        wide::vec far = {};
        (axis == 0 ? far.x : axis == 1 ? far.y : far.z) = 100000 * 256;
        put(2, far, far);
        EXPECT_FALSE(crossing()) << axis;
    }
    // A thin pass: the one that moves a whole sky in a frame, starting and ending far from the
    // other, goes through it.
    put(0, units(-30000, 0, 0), units(30000, 0, 0));
    put(2, units(0, 0, 0), units(0, 0, 0));
    EXPECT_TRUE(crossing());
    // ... and the same pass a long way to the side does not.
    put(2, units(0, 20000, 0), units(0, 20000, 0));
    EXPECT_FALSE(crossing());
    // Near at the start of the frame only (the other has moved off) still counts as crossing: it
    // is the boxes of the whole path.
    put(0, units(0, 0, 0), units(0, 0, 0));
    put(2, units(50, 0, 0), units(50000, 0, 0));
    EXPECT_TRUE(crossing());
}

TEST_F(lua_wide, tell_a_script_which_world_it_is_in_by_a_name_only_the_wide_fight_has) {
    ASSERT_TRUE(load_one(R"(starspeed.species(2, {think = function(base, i)
        print(pcall(function() return fight.wide end))
    end}))"));
    auto w = world_with_a_ship();
    combat::world flat{combat::environment{}};
    species(2)->wide()->think_wide(*w, 2, {});
    species(2)->dos()->think(flat, 2, {});
    ASSERT_EQ(log_.size(), 2u);
    EXPECT_EQ(log_[0], "true\ttrue");
    EXPECT_EQ(log_[1].rfind("false\t", 0), 0u) << log_[1];
    EXPECT_NE(log_[1].find("'fight' has no 'wide'"), std::string::npos) << log_[1];
}

TEST_F(lua_wide, say_so_when_a_wide_only_function_kept_from_a_wide_call_is_used_in_a_flat_one) {
    ASSERT_TRUE(load_one(R"(
        local kept
        starspeed.species(2, {think = function(base, i)
            if not kept then kept = fight.distance end
            print(pcall(kept, 0, 1))
        end}))"));
    auto w = world_with_a_ship();
    combat::world flat{combat::environment{}};
    species(2)->wide()->think_wide(*w, 2, {});
    species(2)->dos()->think(flat, 2, {});
    ASSERT_EQ(log_.size(), 2u);
    EXPECT_EQ(log_[0].rfind("true\t", 0), 0u) << log_[0];
    EXPECT_EQ(log_[1].rfind("false\t", 0), 0u) << log_[1];
    EXPECT_NE(log_[1].find("only in a wide fight"), std::string::npos) << log_[1];
}

TEST_F(lua_wide, a_script_runs_a_turret_in_a_wide_fight_and_a_pack_without_the_number_refuses) {
    // The turret is part 3 of the enemy side; the missile (the player's, category 2) 4.
    ASSERT_TRUE(load_one(R"(starspeed.species(2, {think = function(base, i)
        local s = fight.object(i)
        if s.category == 7 then print("turret", fight.turret(i), s.target) end
    end}))"));
    const auto made = species(2);
    ASSERT_TRUE(made);
    auto build = [&](int damage, wide::wide_world& w) {
        wide::spawn_player(w);
        const int t = w.allocate();
        auto& part = w.bodies[static_cast<std::size_t>(t)];
        part.set_state(0x207);
        part.at = part.previous = {0, 0, 0};
        part.hull = 1, part.radius = 24, part.top_speed = 125, part.turn_rate = 0, part.target = -1;
        const int m = w.allocate();
        auto& missile = w.bodies[static_cast<std::size_t>(m)];
        missile.set_state(0x102);
        missile.at = missile.previous = {0, 600 * 256, 0};
        missile.hull = 100000, missile.radius = 10;
        (void)damage;
        return t;
    };
    combat::fight_world on;
    on.turret_damage = 25;
    wide::wide_world w(rig_.env, on);
    const int t = build(25, w);
    w.beat = 0;
    made->wide()->think_wide(w, t, {});
    ASSERT_EQ(log_.size(), 1u);
    EXPECT_EQ(log_[0], "turret\ttrue\t3") << log_[0];

    log_.clear();
    wide::wide_world off(rig_.env, combat::fight_world{});
    const int u = build(0, off);
    off.beat = 0;
    made->wide()->think_wide(off, u, {});
    EXPECT_TRUE(switched_off()) << (log_.empty() ? "" : log_.back());
    EXPECT_NE(log_.back().find("no turret_damage"), std::string::npos) << log_.back();
}

namespace {
/// The mod of the two bodies written past vertical: ship 2 only has its attitude written and is
/// never asked to turn; ship 3 is written the same and turns toward a heading it is asked for.
const char* const past_vertical_mod = R"(starspeed.species(2, {
    spawn = function(base, level)
        for k = 0, 1 do
            local n = fight.allocate()
            local s = fight.object(n)
            s.category, s.owner, s.model = 5, 2, 0x100
            s.x, s.y, s.z = k * 4000, 9000, 0
            s.hull, s.radius, s.turn_rate = 20000, 50, 4000
            s.heading, s.pitch, s.roll = 0x1000, 0x5000, 0x0200
        end
    end,
    think = function(base, i)
        local s = fight.object(i)
        if s.category ~= 5 then return end
        if i == 3 then s.want_yaw = 100 end
        print(i, s.heading, s.pitch, s.roll)
    end,
}))";
} // namespace

TEST_F(lua_wide,
       a_written_attitude_is_read_back_while_the_body_does_not_turn_and_re_derived_when_it_does) {
    ASSERT_TRUE(load_one(past_vertical_mod));
    const auto made = species(2);
    ASSERT_TRUE(made);
    wide::wide_world w(rig_.env, combat::fight_world{});
    w.begin(combat::fight_setup{}, made.get());
    for (int f = 0; f < 3; ++f)
        w.step(combat::frame_input{}, made.get());
    // (Each frame's think of ship 2, then of ship 3.)
    ASSERT_GE(log_.size(), 6u);
    // Ship 2 turned never: the triple written is the triple read, frame after frame, past 0x4000.
    for (std::size_t f = 0; f < 3; ++f)
        EXPECT_EQ(log_[f * 2], "2\t4096\t20480\t512") << f;
    // Ship 3 was asked to turn: its attitude is given again as the world reports an attitude, with
    // the pitch within a quarter turn of level and the heading and roll half a turn on.
    const auto triple = [&](std::size_t at) {
        std::vector<int> v;
        std::istringstream in(log_[at]);
        for (int n; in >> n;)
            v.push_back(n);
        return v;
    };
    const auto first = triple(1), last = triple(5);
    ASSERT_EQ(first.size(), 4u);
    ASSERT_EQ(last.size(), 4u);
    const auto away = [](int a, int b) { return std::min((a - b) & 0xFFFF, (b - a) & 0xFFFF); };
    EXPECT_EQ(first, (std::vector<int>{3, 0x1000, 0x5000, 0x0200})) << "read where it was written";
    EXPECT_TRUE(last[2] <= 0x4000 || last[2] >= 0xC000)
        << "pitch reads within a quarter turn of level";
    EXPECT_LT(away(last[1], 0x1000 + 0x8000), 400) << "the heading is half a turn on";
    EXPECT_LT(away(last[3], 0x0200 + 0x8000), 400) << "so is the roll";
}

TEST(lua_wide_guide, lists_every_name_only_a_wide_fight_has) {
    std::ifstream in(fs::path(STARSPEED_SOURCE_DIR) / "docs/modding/README.md", std::ios::binary);
    const std::string page(std::istreambuf_iterator<char>(in), {});
    const auto from = page.find("#### Experimental: ships in a wide fight");
    ASSERT_NE(from, std::string::npos);
    const auto to = page.find("\n### ", from);
    const std::string part = page.substr(from, to - from);
    std::set<std::string> named;
    static const std::regex code("`([a-z][a-z0-9_.]*)[^`]*`");
    for (std::sregex_iterator it(part.begin(), part.end(), code), none; it != none; ++it)
        named.insert((*it)[1].str());
    for (const auto name : starspeed::games::script::wide_fight_names())
        EXPECT_TRUE(named.contains("fight." + std::string(name))) << name;
    const auto narrow = starspeed::games::script::object_field_names();
    for (const auto name : starspeed::games::script::wide_field_names())
        if (std::find(narrow.begin(), narrow.end(), name) == narrow.end()) {
            EXPECT_TRUE(named.contains(std::string(name))) << name;
        }
    // Every field of the flat world's object is there in a wide fight.
    const auto all = starspeed::games::script::wide_field_names();
    for (const auto name : narrow)
        EXPECT_NE(std::find(all.begin(), all.end(), name), all.end()) << name;
}

namespace {

/// A game of the wide world with a species whose fight is the maker `fight`.
hooks::game_data wide_game_of(const std::string& fight) {
    hooks::game_data data;
    data.fight_world.world = combat::fight_world::kind::wide;
    EXPECT_TRUE(starspeed::games::common::add_game_data(
        data, "species.json",
        R"({"species": [{"number": 2, "name": "toy", "fight": ")" + fight + R"("}]})"));
    return data;
}

} // namespace

TEST_F(lua_wide, a_wide_game_starts_with_a_species_a_mods_maker_makes_and_not_over_a_narrow_one) {
    // The maker a mod's Lua gives is a stand-in until its functions run; the pack's check leaves
    // it to the fight (whose last guard asks the species that is then made), so it is not refused.
    ASSERT_TRUE(load_one(R"(starspeed.species_maker("lua_made", {
        spawn = function(base, level, stage) end,
        think = function(base, i, senses) end,
    }))"));
    ASSERT_TRUE(makers_->has("lua_made"));
    const hooks::species_handlers handlers;
    const combat::stats_book stats;
    EXPECT_TRUE(starspeed::games::common::check_game_data(wide_game_of("lua_made"), *makers_, stats,
                                                          handlers));
    // A native species with no wide rules stays refused, and one of the program's wide rules is
    // not (a mod's species(number, ...) over either is judged by what is underneath).
    makers_->add("native_narrow",
                 [](const combat::stats_book&) { return std::make_shared<narrow_enemy>(); });
    makers_->add("native_wide", [this](const combat::stats_book&) {
        return std::make_shared<wide_enemy>(asked_);
    });
    const auto refused = starspeed::games::common::check_game_data(wide_game_of("native_narrow"),
                                                                   *makers_, stats, handlers);
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("no rules for a wide fight"), std::string::npos);
    EXPECT_TRUE(starspeed::games::common::check_game_data(wide_game_of("native_wide"), *makers_,
                                                          stats, handlers));
    // A name no maker has is refused for that, as in a game of the flat world.
    EXPECT_FALSE(starspeed::games::common::check_game_data(wide_game_of("nobody"), *makers_, stats,
                                                           handlers));
}
