// A headless "boot": assemble the engine pieces the way the launcher will
// (virtual file system, mod discovery, load order, static modules, services,
// events, ECS, simulation) around a tiny stub game, and run it for a while.
// Needs no game files and no display.
#include "ext/mod_loader.h"
#include "sim/simulation.h"

#include <chrono>
#include <gtest/gtest.h>

using namespace starspeed;
using namespace std::chrono_literals;

namespace {

// --- a stub "game": ships that move, with an overridable speed policy ---
struct position {
    int x = 0;
};
struct speed_policy {
    virtual ~speed_policy() = default;
    virtual int speed() const = 0;
};
struct normal_speed final : speed_policy {
    int speed() const override { return 1; }
};
struct boosted final : speed_policy {
    explicit boosted(std::unique_ptr<speed_policy> in) : in_(std::move(in)) {}
    int speed() const override { return in_->speed() * 3; }
    std::unique_ptr<speed_policy> in_;
};
struct ship_moved {
    int x;
};

void install_stub_game(ext::context& ctx, sim::schedule& sched) {
    ctx.provide<speed_policy>(std::make_unique<normal_speed>());
    auto& services = ctx.services();
    auto& events = ctx.events();
    sched.add("move", [&services, &events](sim::world& w) {
        const int s = ext::service_ref<speed_policy>(services)->speed();
        for (auto e : w.ecs.view<position>()) {
            auto& p = w.ecs.get<position>(e);
            p.x += s;
            events.publish(ship_moved{p.x});
        }
    });
}

std::vector<ext::mod_manifest> make_mods(bool with_boost_mod) {
    std::vector<std::string> texts{"id='base'\nversion='1.0'\nkind='static'\n"};
    if (with_boost_mod)
        texts.push_back("id='boost'\nversion='1.0'\nkind='static'\ndepends=['base']\n");
    std::vector<ext::mod_manifest> mods;
    for (const auto& text : texts) {
        auto manifest = ext::parse_manifest(text);
        EXPECT_TRUE(manifest);
        if (manifest)
            mods.push_back(*manifest);
    }
    return mods;
}

int run_for_one_second(bool with_boost_mod, int& moves_seen) {
    auto mods = make_mods(with_boost_mod);

    ext::registry services;
    ext::event_bus events;
    ext::context ctx(services, events);
    sim::schedule sched;
    ext::module_loader loader;
    loader.register_static("base", [&](ext::context& c) { install_stub_game(c, sched); });
    loader.register_static("boost", [](ext::context& c) {
        c.decorate<speed_policy>(
            [](auto base) { return std::make_unique<boosted>(std::move(base)); });
    });
    auto loaded = loader.load(mods, ctx);
    EXPECT_TRUE(loaded) << (loaded ? "" : loaded.error().message);

    events.subscribe<ship_moved>([&](ship_moved&) { ++moves_seen; });
    sim::world world;
    const auto ship = world.ecs.create();
    world.ecs.emplace<position>(ship);

    sim::simulation sim(world, sched, events);
    sim.advance(1s, 1000);
    return world.ecs.get<position>(ship).x;
}

} // namespace

TEST(boot_smoke, base_game_runs_one_second) {
    int moves = 0;
    EXPECT_EQ(run_for_one_second(false, moves), 70); // 70 ticks at speed 1
    EXPECT_EQ(moves, 70);
}

TEST(boot_smoke, a_mod_changes_behaviour_without_touching_the_game) {
    int moves = 0;
    EXPECT_EQ(run_for_one_second(true, moves), 210); // 70 ticks at speed 1 * 3
}

TEST(mod_loader, loads_the_builtins_first_in_the_order_named) {
    ext::registry services;
    ext::event_bus events;
    ext::context ctx(services, events);
    ext::module_loader loader;
    std::vector<std::string> ran;
    const auto note = [&](ext::context& c) { ran.emplace_back(c.current_mod()); };
    loader.register_builtin("starspeed.second", note);
    loader.register_builtin("starspeed.first", note);
    loader.register_static("mine", note);
    ext::mod_manifest mine;
    mine.id = "mine";
    mine.kind = ext::mod_kind::static_module;
    mine.api = ext::api_version;
    ASSERT_TRUE(loader.load({"starspeed.first", "starspeed.second"}, {mine}, ctx));
    const std::vector<std::string> order{"starspeed.first", "starspeed.second", "mine"};
    EXPECT_EQ(ran, order);
    EXPECT_EQ(loader.loaded(), order);
    EXPECT_EQ(loader.player_loaded(), std::vector<std::string>{"mine"});
    EXPECT_TRUE(loader.skipped().empty());
    EXPECT_EQ(loader.load({"starspeed.absent"}, {}, ctx).error().code, core::errc::not_found);
}

TEST(mod_loader, reports_problems) {
    ext::registry services;
    ext::event_bus events;
    ext::context ctx(services, events);
    ext::module_loader loader;

    // What cannot be run yet is loaded for its files, and noted.
    ext::mod_manifest m;
    m.id = "x";
    m.kind = ext::mod_kind::static_module; // (not compiled in)
    m.api = ext::api_version;
    ext::mod_manifest scripted;
    scripted.id = "y";
    scripted.kind = ext::mod_kind::lua;
    scripted.api = ext::api_version;
    ASSERT_TRUE(loader.load({m, scripted}, ctx));
    EXPECT_EQ(loader.skipped(), (std::vector<std::string>{"x", "y"}));
    EXPECT_EQ(loader.player_loaded(), (std::vector<std::string>{"x", "y"}));

    ext::mod_manifest needy;
    needy.id = "z";
    needy.depends.push_back({"absent", {}});
    EXPECT_FALSE(loader.load({needy}, ctx));
}
