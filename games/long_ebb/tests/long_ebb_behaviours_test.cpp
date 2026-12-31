// How the ships of The Long Ebb's fleets behave, and small-flight's raiders: a behaviour of each
// kind of ship (`starspeed.behaviours`, scripts/behaviours/) as rules/fleet_ships.json names it.
//
// With the values the packs ship, every fight is the one the scripts flew when all of it was
// written in them: those scripts are kept in tests/fixtures/fleet_scripts, and the same fights are
// flown by them and by the pack's own and compared tick by tick, the game's random stream
// included. Then: every value at its least and its most, every behaviour on every ship that can
// have it, and what is said of one that cannot.
#include "core/rng.h"
#include "games/common/combat/built_behaviours.h"
#include "games/common/combat/fleet_ships.h"
#include "games/common/screens/screens.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <gtest/gtest.h>
#include <iterator>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;
using fleet_file = nlohmann::ordered_json;

const std::string small_flight_dir =
    std::string(STARSPEED_SOURCE_DIR) + "/packs/examples/small-flight";

std::string text_of(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::string old_script(const char* name) {
    return text_of(std::string(STARSPEED_SOURCE_DIR) + "/tests/fixtures/fleet_scripts/" + name);
}

constexpr const char* ships_file = "rules/fleet_ships.json";

/// The files of a pack's folder, but for its fleets' ships, which are the text given. (Most of
/// these tests start a game for every value tried: a copy of the folder each time, of two hundred
/// megabytes, took them longer than the fights.)
class with_ships_file final : public vfs::file_source {
public:
    with_ships_file(std::unique_ptr<vfs::file_source> pack, const std::string& ships)
        : pack_(std::move(pack)), ships_(ships.begin(), ships.end()) {}

    bool exists(const std::string& path) const override { return pack_->exists(path); }
    core::result<vfs::bytes> read(const std::string& path) const override {
        return path == ships_file ? core::result<vfs::bytes>(ships_) : pack_->read(path);
    }
    std::vector<std::string> list() const override { return pack_->list(); }

private:
    std::unique_ptr<vfs::file_source> pack_;
    vfs::bytes ships_;
};

/// A pack whose fights are flown one after another, with nothing of the game before them.
struct flown_pack {
    explicit flown_pack(const char* saves, const std::string& dir = game_dir)
        : run(fresh_dir(saves), dir), dir_of(dir), name(saves) {}

    /// Has the game read `change`d ships (`peoples` of rules/fleet_ships.json).
    void with_ships(const std::function<void(fleet_file&)>& change) {
        with_file([&](fleet_file& file) { change(file["peoples"]); });
    }
    /// The same of the whole file.
    void with_file(const std::function<void(fleet_file&)>& change) {
        auto ships = fleet_file::parse(std::ifstream(dir_of + "/" + ships_file));
        change(ships);
        auto source = vfs::directory_source::open(dir_of);
        ASSERT_TRUE(source);
        run.files = vfs::vfs{};
        run.files.mount("pack",
                        std::make_unique<with_ships_file>(std::move(*source), ships.dump()));
    }
    /// Starts the game. What it said on the way is in `said`.
    bool begin() {
        testing::internal::CaptureStderr();
        const auto started = run.start();
        said = testing::internal::GetCapturedStderr() + started.message();
        if (started)
            walk = std::make_unique<games::headless_run>(*run.session);
        return static_cast<bool>(started);
    }
    /// A fight, on top; null if none is made.
    games::screens::combat_screen* fight(int species, int level, std::uint32_t seed) {
        run.host->random().seed(seed);
        auto screen = run.game->make_combat(species, level, false);
        auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
        if (cockpit)
            run.session->screens().push(std::move(screen));
        return cockpit;
    }
    void leave(const games::screens::combat_screen* cockpit) {
        if (run.session->screens().top() == cockpit)
            run.session->screens().pop();
    }

    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;
    std::string said, dir_of, name;
};

/// What a test does to a fight as it goes.
enum class meddling {
    none,
    ram,    ///< the tug is put against one of the ships now and then
    launch, ///< craft are launched at the ships
    kill    ///< the first of the ships is lost
};

/// The fight's state and where the game's random stream is, at every tick of a fight flown with the
/// keys (the pilot reads the fight, so two fights that part are flown apart from there on).
struct flight {
    std::vector<std::uint64_t> state;
    int shots = 0, ships = 0, contacts = 0;
};

flight flown(flown_pack& game, int species, int level, std::uint32_t seed, meddling how) {
    flight out;
    auto* const cockpit = game.fight(species, level, seed);
    EXPECT_NE(cockpit, nullptr);
    if (!cockpit)
        return out;
    auto& world = wide_world_of(*cockpit);
    const auto record = fly_cockpit(*game.walk, cockpit, species, level, seed, [&](int tick) {
        out.state.push_back(world.hash());
        out.state.push_back(game.run.host->random().state());
        std::vector<int> ships;
        for (int i = 2; i < world.count; ++i)
            if (is_enemy_ship(cockpit->sim().at(i)))
                ships.push_back(i);
        if (ships.empty() || tick == 0)
            return;
        const int one = ships[static_cast<std::size_t>(tick / 4) % ships.size()];
        const auto& body = world.bodies[static_cast<std::size_t>(one)];
        if (how == meddling::ram && tick % 1200 == 400)
            put_body(world, 0, body.at.x / fine_units - body.radius / 2, body.at.y / fine_units,
                     body.at.z / fine_units);
        else if (how == meddling::launch && tick % 600 == 200)
            world.launch_missile(tick / 600 % 2, one);
        else if (how == meddling::kill && tick == 1000)
            world.remove(ships.front());
    });
    out.shots = record.enemy_shots;
    out.ships = record.ships;
    out.contacts = record.contacts;
    game.leave(cockpit);
    return out;
}

/// The first tick two flights part at (-1: they are the same).
std::ptrdiff_t parting(const flight& a, const flight& b) {
    const auto at =
        std::mismatch(a.state.begin(), a.state.end(), b.state.begin(), b.state.end()).first;
    return a.state == b.state ? -1 : (at - a.state.begin()) / 2;
}

struct meeting {
    int species, level;
    std::uint32_t seed;
    meddling how;
};

/// The same fights flown by the pack's scripts and by `old`, in place of the file `script`.
void flies_as_before(const std::string& dir, const char* script, const char* old,
                     std::optional<int> pace, const std::vector<meeting>& meetings,
                     const std::function<void(fleet_file&)>& change = {},
                     const char* mod = nullptr) {
    flown_pack now("starspeed_behaviours_now", dir), before("starspeed_behaviours_before", dir);
    before.run.other_scripts[script] = old_script(old);
    for (auto* const game : {&now, &before}) {
        game->run.own_scenes = false;
        game->run.pace = pace;
        if (mod)
            game->run.more_mods.push_back(
                script_mod(fresh_dir((game->name + "_mod").c_str()), mod));
        if (change)
            game->with_ships(change);
        ASSERT_TRUE(game->begin()) << game->said;
    }
    int shots = 0, contacts = 0;
    for (const auto& m : meetings) {
        SCOPED_TRACE("species " + std::to_string(m.species) + " level " + std::to_string(m.level) +
                     " seed " + std::to_string(m.seed) + " meddling " +
                     std::to_string(static_cast<int>(m.how)));
        testing::internal::CaptureStderr();
        const auto a = flown(now, m.species, m.level, m.seed, m.how);
        const auto b = flown(before, m.species, m.level, m.seed, m.how);
        const auto said = testing::internal::GetCapturedStderr();
        EXPECT_EQ(said.find("switched off"), std::string::npos) << said;
        EXPECT_GT(a.ships, mod ? 2 : 0);
        EXPECT_GT(a.state.size(), 400u);
        EXPECT_EQ(parting(a, b), -1) << "of " << a.state.size() / 2 << " ticks";
        shots += a.shots;
        contacts += a.contacts;
    }
    // (That there was something to compare.)
    EXPECT_GT(shots, 0);
    EXPECT_GT(contacts, 0);
}

std::vector<meeting> every_fleet(std::uint32_t seeds) {
    std::vector<meeting> out;
    for (const int species : {2, 3, 4})
        for (const int level : {0, 1})
            for (std::uint32_t seed = 1; seed <= seeds; ++seed)
                for (const auto how :
                     {meddling::none, meddling::ram, meddling::launch, meddling::kill})
                    out.push_back(
                        {species, level, seed * 7 + static_cast<std::uint32_t>(level), how});
    return out;
}

TEST(long_ebb_behaviours, the_fleets_fly_as_the_scripts_that_had_it_all_did) {
    SKIP_WITHOUT_LARGE_FILES();
    flies_as_before(game_dir, "scripts/fights.lua", "long_ebb_fights.lua", std::nullopt,
                    every_fleet(3));
}

TEST(long_ebb_behaviours, the_fleets_fly_as_before_at_another_pace) {
    SKIP_WITHOUT_LARGE_FILES();
    flies_as_before(game_dir, "scripts/fights.lua", "long_ebb_fights.lua", 130, every_fleet(1));
}

TEST(long_ebb_behaviours, the_fleets_fly_as_before_with_other_numbers_of_the_ships) {
    SKIP_WITHOUT_LARGE_FILES();
    flies_as_before(game_dir, "scripts/fights.lua", "long_ebb_fights.lua", std::nullopt,
                    every_fleet(1), [](fleet_file& peoples) {
                        for (auto& people : peoples)
                            for (auto& ship : people["ships"]) {
                                ship["top_speed"] = ship["top_speed"].get<int>() * 3 / 2;
                                if (!ship.contains("weapons"))
                                    continue;
                                for (auto& weapon : ship["weapons"]) {
                                    weapon["reach"] = 5200;
                                    weapon["cooldown"] = 11;
                                }
                            }
                        peoples["vellid"]["paced"] = true;
                    });
}

TEST(long_ebb_behaviours, small_flights_raiders_fly_as_before) {
    std::vector<meeting> meetings;
    for (const int level : {0, 1, 3})
        for (std::uint32_t seed = 1; seed <= 3; ++seed)
            for (const auto how : {meddling::none, meddling::ram, meddling::kill})
                meetings.push_back({2, level, seed * 5, how});
    flies_as_before(small_flight_dir, "scripts/raiders.lua", "small_flight_raiders.lua",
                    std::nullopt, meetings);
}

/// Puts one more ship into every fight as it is set up, as a mod may that knows nothing of the
/// pack's behaviours: a copy of the fleet's last ship, further off.
constexpr const char* one_more_ship = R"lua(
local function one_more(base)
  base()
  local last = fight.object(fight.count - 1)
  local n = fight.allocate()
  if n < 0 then return end
  local s = fight.object(n)
  for _, name in ipairs({ "category", "owner", "model", "hull", "radius", "top_speed", "turn_rate", "mass", "hold_mass",
      "accel", "thrust_flight", "bank_gain", "bank_limit", "heading", "pitch", "roll" }) do
    s[name] = last[name]
  end
  s.x, s.y, s.z = last.x + 6000, last.y + 3000, last.z
  s.previous_x, s.previous_y, s.previous_z = s.x, s.y, s.z
  s.speed, s.want_speed = s.top_speed, s.top_speed
  s.target, s.cooldown, s.mode, s.flag_36, s.light = 0, 0, 0, 0, 0
end
for species = 2, 4 do starspeed.species(species, { spawn = one_more }) end
)lua";

TEST(long_ebb_behaviours, a_ship_that_a_mod_puts_into_a_fight_flies_as_before) {
    SKIP_WITHOUT_LARGE_FILES();
    flies_as_before(game_dir, "scripts/fights.lua", "long_ebb_fights.lua", std::nullopt,
                    every_fleet(1), {}, one_more_ship);
}

/// What the game says as it starts with the ships as `change` makes them.
std::string said_of(const std::string& dir, const std::function<void(fleet_file&)>& change) {
    flown_pack game("starspeed_behaviours_said", dir);
    game.with_ships(change);
    game.begin();
    return game.said;
}

/// Flies a fight of each of the fleets for a while and holds that the script ran through it.
void flies_through(const std::string& dir, const std::vector<std::pair<int, int>>& fleets,
                   const std::function<void(fleet_file&)>& change) {
    flown_pack game("starspeed_behaviours_through", dir);
    game.run.own_scenes = false;
    game.with_ships(change);
    ASSERT_TRUE(game.begin()) << game.said;
    ASSERT_EQ(game.said.find("switched off"), std::string::npos) << game.said;
    for (const auto& [species, level] : fleets) {
        testing::internal::CaptureStderr();
        flown(game, species, level, 5, meddling::ram);
        const auto said = testing::internal::GetCapturedStderr();
        EXPECT_EQ(said.find("switched off"), std::string::npos) << said;
        EXPECT_EQ(said.find(".lua"), std::string::npos) << said;
    }
}

/// The numbers a behaviour takes, with the least and the most of each: `{name, least, most}`.
struct number_taken {
    std::string name;
    int least, most;
};
std::vector<number_taken> numbers_of(const std::string& path) {
    // (A parameter's name, type and limits are on one line of the file.)
    std::vector<number_taken> out;
    std::istringstream in(text_of(path));
    for (std::string line; std::getline(in, line);) {
        const auto of = [&](const std::string& key) -> std::string {
            const auto at = line.find(key + " = ");
            return at == std::string::npos ? std::string() : line.substr(at + key.size() + 3);
        };
        if (!line.contains("type = \"number\""))
            continue;
        const auto name = of("name").substr(1);
        out.push_back({name.substr(0, name.find('"')), std::stoi(of("min"), nullptr, 0),
                       std::stoi(of("max"), nullptr, 0)});
    }
    return out;
}

TEST(long_ebb_behaviours, every_number_at_its_least_and_at_its_most_is_flown) {
    SKIP_WITHOUT_LARGE_FILES();
    struct one {
        const char *file, *people, *kind;
        int species;
    };
    for (const auto& [file, people, kind, species] :
         {one{"hold_station", "vellid", "kite", 2}, one{"charge_and_pass", "orrow", "hammer", 3},
          one{"escort", "orrow", "spark", 3}, one{"circle_and_dart", "sesh", "skiff", 4}}) {
        const auto numbers =
            numbers_of(game_dir + "/scripts/behaviours/" + std::string(file) + ".lua");
        EXPECT_FALSE(numbers.empty()) << file;
        for (const auto& number : numbers)
            for (const int value : {number.least, number.most}) {
                SCOPED_TRACE(std::string(file) + " " + number.name + " " + std::to_string(value));
                flies_through(game_dir, {{species, 1}}, [&](fleet_file& peoples) {
                    peoples[people]["ships"][kind]["behaviour"]["values"] = {{number.name, value}};
                });
            }
    }
}

TEST(long_ebb_behaviours, small_flights_numbers_at_their_least_and_most_are_flown) {
    const auto numbers = numbers_of(small_flight_dir + "/scripts/behaviours/close_and_hold.lua");
    EXPECT_EQ(numbers.size(), 2u);
    for (const auto& number : numbers)
        for (const int value : {number.least, number.most}) {
            SCOPED_TRACE(number.name + " " + std::to_string(value));
            flies_through(small_flight_dir, {{2, 1}}, [&](fleet_file& peoples) {
                peoples["raiders"]["ships"]["raider"]["behaviour"]["values"] = {
                    {number.name, value}};
            });
        }
}

TEST(long_ebb_behaviours, every_ship_flies_by_every_behaviour_it_can_have) {
    SKIP_WITHOUT_LARGE_FILES();
    struct one {
        const char *people, *kind;
        int species;
    };
    int flown = 0;
    for (const auto& [people, kind, species] : {one{"vellid", "kite", 2}, one{"orrow", "hammer", 3},
                                                one{"orrow", "spark", 3}, one{"sesh", "skiff", 4}})
        for (const std::string name :
             {"ebb.hold_station", "ebb.charge_and_pass", "ebb.escort", "ebb.circle_and_dart"}) {
            const auto change = [&](fleet_file& peoples) {
                peoples[people]["ships"][kind]["behaviour"] = {{"name", name}};
                // (Two sparks cannot be followed by the hammer that they follow.)
                if (std::string(kind) == "hammer" && name == "ebb.escort") {
                    peoples["orrow"]["ships"]["spark"]["behaviour"] = {
                        {"name", "ebb.circle_and_dart"}};
                }
            };
            const auto said = said_of(game_dir, change);
            if (said.contains("rules/fleet_ships.json: ")) {
                // (It is one that has not what the behaviour needs, and that is said.)
                EXPECT_TRUE(std::string(kind) == "kite" || name == "ebb.escort") << said;
                EXPECT_TRUE(said.contains(" needs ")) << said;
                continue;
            }
            SCOPED_TRACE(std::string(kind) + " " + name);
            flies_through(game_dir, {{species, 0}, {species, 1}}, change);
            ++flown;
        }
    EXPECT_EQ(flown, 12);
}

TEST(long_ebb_behaviours, a_ship_that_cannot_behave_so_is_refused_in_a_sentence) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto with = [](const char* people, const char* kind, fleet_file behaviour) {
        return
            [=](fleet_file& peoples) { peoples[people]["ships"][kind]["behaviour"] = behaviour; };
    };
    const auto refused = [](const std::function<void(fleet_file&)>& change, const char* words) {
        const auto said = said_of(game_dir, change);
        EXPECT_NE(said.find("rules/fleet_ships.json: " + std::string(words)), std::string::npos)
            << said;
    };
    refused(with("vellid", "kite", {{"name", "ebb.circle_and_dart"}}),
            "The behaviour \"Circle, then dart in\" (ebb.circle_and_dart) needs engines, and the "
            "ship \"kite\" of \"vellid\" has none: its top_speed is 0. Give it a top_speed above "
            "0, or choose another behaviour for it.");
    refused(with("sesh", "skiff", {{"name", "ebb.escort"}}),
            "The behaviour \"Escort another ship\" (ebb.escort) needs another kind of ship to go "
            "with, and \"sesh\" has no other than the skiff.");
    refused(with("orrow", "hammer", {{"name", "ebb.escort"}}),
            "In \"orrow\" the ships follow each other in a ring, so none of them leads: hammer "
            "follows spark follows hammer.");
    refused(with("sesh", "skiff", {{"name", "ebb.circle"}}),
            "The ship \"skiff\" of \"sesh\" has the behaviour ebb.circle of version 1, which the "
            "pack's scripts do not register. The behaviours are: ebb.charge_and_pass (version 1), "
            "ebb.circle_and_dart (version 1), ebb.escort (version 1), ebb.hold_station (version "
            "1).");
    refused(with("sesh", "skiff",
                 {{"name", "ebb.circle_and_dart"}, {"values", {{"circle_gap", 90000}}}}),
            "The value \"circle_gap\" of the behaviour of the ship \"skiff\" of \"sesh\" is "
            "90000, and it must be a whole number from 0 to 20000, for example 2600.");
    refused(with("sesh", "skiff", {{"name", "ebb.circle_and_dart"}, {"values", {{"gap", 900}}}}),
            "The behaviour \"Circle, then dart in\" (ebb.circle_and_dart) has no value named "
            "\"gap\", which the ship \"skiff\" of \"sesh\" gives. Its values are: ");
    refused([](fleet_file& peoples) { peoples["sesh"]["ships"]["skiff"].erase("behaviour"); },
            "The ship \"skiff\" of \"sesh\" has no behaviour, and the pack's script flies it by "
            "one.");
}

TEST(long_ebb_behaviours, a_changed_value_changes_the_fight) {
    SKIP_WITHOUT_LARGE_FILES();
    // (The skiffs circle further out: they start at more than either gap.)
    const auto closest = [](int gap) {
        flown_pack game("starspeed_behaviours_gap");
        game.run.own_scenes = false;
        game.with_ships([&](fleet_file& peoples) {
            peoples["sesh"]["ships"]["skiff"]["behaviour"]["values"] = {{"circle_gap", gap},
                                                                        {"first_dart", 10000}};
        });
        EXPECT_TRUE(game.begin()) << game.said;
        auto* const cockpit = game.fight(4, 0, 3);
        int least = 1 << 30;
        if (cockpit)
            for (int frame = 0; frame < 900; ++frame) {
                game.walk->run_ticks(4);
                if (game.run.session->screens().top() != cockpit)
                    break;
                for (int i = 2; i < cockpit->sim().count(); ++i)
                    if (is_enemy_ship(cockpit->sim().at(i)))
                        least = std::min(least, static_cast<int>(cockpit->sim().aim(0, i).gap));
            }
        return least;
    };
    const int usual = closest(2600), wide = closest(4600);
    EXPECT_GT(wide, usual + 1000);
}

// ---- behaviours made of phases -----------------------------------------------------------------

/// The skiffs, the hammers and the sparks, and small-flight's raiders, with `phases`.
struct built_on {
    const char *people, *kind;
    int species;
    const std::string& dir;
};
const built_on skiffs{"sesh", "skiff", 4, game_dir}, sparks{"orrow", "spark", 3, game_dir},
    raiders{"raiders", "raider", 2, small_flight_dir};

std::function<void(fleet_file&)> built(const built_on& on, fleet_file phases,
                                       fleet_file always = fleet_file::array()) {
    return [=](fleet_file& file) {
        file["behaviours"]["tried"] = {{"title", "Tried"}, {"phases", phases}, {"always", always}};
        file["peoples"][on.people]["ships"][on.kind]["behaviour"] = {{"name", "built.tried"}};
    };
}

fleet_file from(const char* text) {
    return fleet_file::parse(text);
}

const fleet_file jab = from(R"([
    {"name": "close_in", "do": "approach", "ends": [{"when": "nearer_than", "value": 1500}]},
    {"name": "hold", "do": "hold_off", "ends": [{"when": "after", "value": 60}]},
    {"name": "away", "do": "break_away", "ends": [{"when": "after", "value": 45}]}])");

/// The first phase the ships are in at each frame, of a fight nobody else flies.
struct watched {
    std::vector<std::vector<int>> modes; ///< of each ship, by frame (-1: gone)
    std::vector<std::uint64_t> state;
    std::vector<int> gaps, sides; ///< of the first ship
    std::string said;
    int shots = 0;
    bool ran = false; ///< a people has run
};
watched watch(const built_on& on, const std::function<void(fleet_file&)>& change, int frames,
              int level = 1,
              const std::function<void(games::combat::wide::wide_world&, int)>& meddle = {}) {
    watched out;
    flown_pack game("starspeed_behaviours_watched", on.dir);
    game.run.own_scenes = false;
    game.with_file(change);
    EXPECT_TRUE(game.begin()) << game.said;
    testing::internal::CaptureStderr();
    auto* const cockpit = game.fight(on.species, level, 3);
    if (cockpit) {
        auto& world = wide_world_of(*cockpit);
        const int first = 2, count = world.count;
        for (int frame = 0; frame < frames; ++frame) {
            game.walk->run_ticks(4);
            if (game.run.session->screens().top() != cockpit)
                break;
            if (meddle)
                meddle(world, frame);
            out.state.push_back(world.hash());
            std::vector<int> modes;
            for (int i = first; i < count; ++i)
                modes.push_back(i < world.count && is_enemy_ship(cockpit->sim().at(i))
                                    ? int{world.bodies[static_cast<std::size_t>(i)].mode}
                                    : -1);
            out.modes.push_back(std::move(modes));
            out.gaps.push_back(static_cast<int>(cockpit->sim().aim(0, first).gap));
            // (Where the player's ship is from the nose of the ship: right is above 0.)
            out.sides.push_back(static_cast<int>(cockpit->sim().aim(first, 0).yaw_error));
            for (int i = first; i < world.count; ++i)
                out.shots += cockpit->sim().at(i).category == 1 ? 1 : 0;
            out.ran = out.ran || world.phase == 3 || !world.ran.empty();
        }
        game.leave(cockpit);
    }
    out.said = testing::internal::GetCapturedStderr();
    EXPECT_EQ(out.said.find("switched off"), std::string::npos) << out.said;
    EXPECT_EQ(out.said.find(".lua"), std::string::npos) << out.said;
    return out;
}

TEST(built_behaviours, the_same_fight_is_flown_the_same_again) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const auto* const on : {&skiffs, &sparks, &raiders})
        for (const bool phases : {true, false}) {
            SCOPED_TRACE(std::string(on->kind) + (phases ? " phases" : " as released"));
            const auto change = phases ? built(*on, jab, from(R"([{"when": "hull_under",
                                                   "value": 40, "go": "away"}])"))
                                       : [](fleet_file&) {};
            // (Fights before it in the same game leave the player's ship as they left it, so the
            // one that is compared is the third of three, in two games.)
            std::vector<std::vector<flight>> flights(2);
            for (auto& of : flights) {
                flown_pack game("starspeed_behaviours_again", on->dir);
                game.run.own_scenes = false;
                game.with_file(change);
                ASSERT_TRUE(game.begin()) << game.said;
                for (const auto how : {meddling::ram, meddling::kill, meddling::ram})
                    of.push_back(flown(game, on->species, 1, 11, how));
            }
            for (std::size_t n = 0; n < 3; ++n) {
                EXPECT_GT(flights[0][n].state.size(), 400u);
                EXPECT_EQ(parting(flights[0][n], flights[1][n]), -1) << n;
            }
            EXPECT_GT(flights[0][0].shots, 0);
        }
}

TEST(built_behaviours, the_phases_follow_each_other_as_their_ends_say) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const auto* const on : {&skiffs, &raiders}) {
        SCOPED_TRACE(on->kind);
        const auto seen = watch(*on, built(*on, jab), 1500, 0);
        std::vector<int> order;
        for (const auto& modes : seen.modes)
            if (modes[0] >= 0 && (order.empty() || order.back() != modes[0]))
                order.push_back(modes[0]);
        ASSERT_GE(order.size(), 4u);
        for (std::size_t i = 0; i < order.size(); ++i)
            EXPECT_EQ(order[i], static_cast<int>(i % 3)) << i;
        EXPECT_GT(seen.shots, 0);
    }
}

TEST(built_behaviours, every_phase_is_flown_at_the_least_and_most_of_its_values) {
    SKIP_WITHOUT_LARGE_FILES();
    int flown_ones = 0;
    for (const auto& kind : games::combat::phase_kinds()) {
        std::vector<fleet_file> tried{fleet_file::object()};
        for (const auto& value : kind.values) {
            const std::string name(value.name);
            if (value.kind == games::combat::phase_value::type::number) {
                tried.push_back({{name, value.least}});
                tried.push_back({{name, value.most}});
            } else if (value.kind == games::combat::phase_value::type::flag) {
                tried.push_back({{name, false}});
                tried.push_back({{name, true}});
            } else {
                tried.push_back({{name, "left"}});
                tried.push_back({{name, "right"}});
            }
        }
        for (const auto& values : tried)
            for (const auto* const on : {&skiffs, &sparks, &raiders}) {
                const std::string does(kind.name);
                if (does == "keep_formation" && on != &sparks)
                    continue;
                SCOPED_TRACE(does + " " + values.dump() + " " + on->kind);
                fleet_file phase{{"name", "tried"}, {"do", does}};
                if (!values.empty())
                    phase["values"] = values;
                const auto seen = watch(*on, built(*on, fleet_file::array({phase})), 260, 1,
                                        [](games::combat::wide::wide_world& world, int frame) {
                                            if (frame == 200)
                                                world.remove(2);
                                        });
                EXPECT_GT(seen.state.size(), does == "run" ? 0u : 100u);
                ++flown_ones;
            }
    }
    EXPECT_GT(flown_ones, 60);
}

TEST(built_behaviours, data_that_goes_round_and_round_does_not_stop_the_game) {
    SKIP_WITHOUT_LARGE_FILES();
    // Every end true at once, each to itself or to the other; and twelve phases with six ends each.
    fleet_file round = from(R"([
        {"name": "a", "do": "approach", "ends": [{"when": "farther_than", "value": 0, "go": "b"}]},
        {"name": "b", "do": "dart", "ends": [{"when": "farther_than", "value": 0, "go": "a"},
                                             {"when": "farther_than", "value": 0, "go": "b"}]}])");
    const fleet_file always = from(R"([{"when": "farther_than", "value": 0, "go": "a"},
        {"when": "farther_than", "value": 0, "go": "b"}, {"when": "hull_under", "value": 100, "go": "a"},
        {"when": "ships_lost", "value": 1, "go": "b"}, {"when": "rammed", "go": "a"},
        {"when": "after", "value": 1, "go": "b"}])");
    fleet_file most = fleet_file::array();
    for (int n = 0; n < 12; ++n) {
        const auto name = [](int of) { return std::string(1, static_cast<char>('a' + of % 12)); };
        fleet_file ends = fleet_file::array();
        for (int e = 0; e < 6; ++e)
            ends.push_back({{"when", "farther_than"}, {"value", 0}, {"go", name(n + e)}});
        most.push_back({{"name", name(n)},
                        {"do", n % 3 == 0   ? "dart"
                               : n % 3 == 1 ? "circle"
                                            : "hold_off"},
                        {"ends", ends}});
    }
    for (const auto* const on : {&skiffs, &raiders})
        for (const auto& phases : {round, most})
            EXPECT_GT(watch(*on, built(*on, phases, always), 600).state.size(), 100u) << on->kind;
}

TEST(built_behaviours, one_ship_darts_at_a_time_where_it_is_said) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto most_at_once = [](bool turns) {
        auto phases = from(R"([
            {"name": "round", "do": "circle", "ends": [{"when": "after", "value": 60}]},
            {"name": "in", "do": "dart", "ends": [{"when": "after", "value": 60}]}])");
        phases[1]["values"] = {{"takes_turns", turns}};
        std::size_t most = 0, darts = 0;
        for (const auto& modes : watch(skiffs, built(skiffs, phases), 1200).modes) {
            const auto now = static_cast<std::size_t>(std::ranges::count(modes, 1));
            most = std::max(most, now);
            darts += now;
        }
        EXPECT_GT(darts, 0u);
        return most;
    };
    EXPECT_EQ(most_at_once(true), 1u);
    EXPECT_GT(most_at_once(false), 1u);
}

TEST(built_behaviours, a_ship_breaks_away_to_the_side_that_is_said) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const auto* const on : {&skiffs, &raiders})
        for (const char* const side : {"left", "right"}) {
            SCOPED_TRACE(std::string(on->kind) + " " + side);
            const fleet_file phases = fleet_file::array(
                {{{"name", "away"}, {"do", "break_away"}, {"values", {{"side", side}}}}});
            const auto seen = watch(*on, built(*on, phases), 100, 0,
                                    [](games::combat::wide::wide_world& world, int frame) {
                                        // (Alone, so that it has nobody to steer clear of.)
                                        if (frame == 0)
                                            world.remove(3);
                                    });
            // (They start with the player's ship before them. Of a ship that turns to its right, it
            // goes to the left. What is counted is all the way round, not where it ends.)
            ASSERT_GT(seen.sides.size(), 60u);
            int turned = 0;
            for (std::size_t n = 1; n < seen.sides.size(); ++n)
                turned += static_cast<std::int16_t>(seen.sides[n] - seen.sides[n - 1]);
            EXPECT_GT(std::string(side) == "right" ? -turned : turned, 3000);
        }
}

TEST(built_behaviours, ships_run_when_one_does_and_the_leaders_loss_ends_a_formation) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto ran = watch(raiders, built(raiders, from(R"([
                               {"name": "near", "do": "hold_off",
                                "ends": [{"when": "after", "value": 40, "go": "gone"}]},
                               {"name": "gone", "do": "run"}])")),
                           200);
    EXPECT_TRUE(ran.ran);

    const auto change = built(sparks, from(R"([
        {"name": "beside", "do": "keep_formation"},
        {"name": "alone", "do": "hold_off"}])"));
    int hammer = -1;
    const auto seen =
        watch(sparks, change, 300, 1, [&](games::combat::wide::wide_world& world, int frame) {
            if (frame != 150)
                return;
            // (The hammer is the one with the most hull.)
            for (int i = 2; i < world.count; ++i)
                if (hammer < 0 || world.bodies[static_cast<std::size_t>(i)].mass >
                                      world.bodies[static_cast<std::size_t>(hammer)].mass)
                    hammer = i;
            world.remove(hammer);
        });
    ASSERT_GT(seen.modes.size(), 200u);
    EXPECT_GT(std::ranges::count(seen.modes[100], 0), 0);
    EXPECT_EQ(std::ranges::count(seen.modes[100], 1), 0);
    EXPECT_GT(std::ranges::count(seen.modes[200], 1), 0);
}

TEST(built_behaviours, packs_without_them_are_told_of_none_and_a_script_cannot_take_their_names) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto said = said_of(game_dir, [](fleet_file& peoples) {
        peoples["sesh"]["ships"]["skiff"]["behaviour"] = {{"name", "built.none"}};
    });
    EXPECT_NE(said.find("built.none"), std::string::npos) << said;
}

} // namespace
