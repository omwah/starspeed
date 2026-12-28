// How the flight of The Long Ebb is lit: the views of a fight have the system's sun and the lamps
// of the tug, of shots, blasts and blows, an enemy in shade stays easy to see, and none of it
// changes anything of the fight. What the painters are given is looked at, so that no graphics
// card is needed.
#include "games/common/present/presentation.h"
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "games/wide/combat/wide_fight.h"
#include "games/wide/screens/view_lights.h"
#include "games/wide/screens/wide_combat_screen.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;
namespace present = starspeed::games::present;
namespace screens = starspeed::games::screens;
namespace wide = starspeed::games::combat::wide;
using choice = settings::lights_choice;

/// What one painter was given for a picture.
struct painted {
    present::view3d view;
    struct object {
        std::string catalog;
        int model = 0;
        bool sunlit = false, own_mesh = false, unlit = false;
        float share = 1;
    };
    std::vector<object> objects;
};

class noting_painter final : public present::model_painter {
public:
    noting_painter(std::unique_ptr<present::model_painter> below, std::vector<painted>& noted)
        : below_(std::move(below)), noted_(noted) {}
    void begin(const present::view3d& view, present::paint_target target) override {
        noted_.push_back({view, {}});
        below_->begin(view, target);
    }
    void draw(const present::draw_object& o) override {
        const bool unlit = o.light && *o.light == games::space3d::vec3{0, 0, 0};
        noted_.back().objects.push_back({std::string(o.model.catalog), o.model.object, o.sunlit,
                                         o.mesh != nullptr, unlit, o.sun_share});
        below_->draw(o);
    }
    void end() override { below_->end(); }
    bool has_model(const present::model_ref& ref) const override { return below_->has_model(ref); }
    std::optional<present::seen_extent> extent_of(const present::view3d& view,
                                                  const present::draw_object& o) const override {
        return below_->extent_of(view, o);
    }

private:
    std::unique_ptr<present::model_painter> below_;
    std::vector<painted>& noted_;
};

class noting_presentation final : public present::presentation {
public:
    noting_presentation(std::unique_ptr<present::presentation> below, std::vector<painted>& noted)
        : below_(std::move(below)), noted_(noted) {}
    std::unique_ptr<render::renderer> make_renderer() override { return below_->make_renderer(); }
    int pixels_per_unit(const core::layout_space& space) const override {
        return below_->pixels_per_unit(space);
    }
    std::unique_ptr<present::model_painter>
    make_painter(const games::space3d::trig& trig) override {
        return std::make_unique<noting_painter>(below_->make_painter(trig), noted_);
    }
    bool draws_meshes() const override { return below_->draws_meshes(); }

private:
    std::unique_ptr<present::presentation> below_;
    std::vector<painted>& noted_;
};

/// A fight in the first system with the lights at `level`, one ship of the fleet 400 units ahead
/// of the tug and the rest far off.
struct lit_fight {
    lit_fight(const char* saves, choice level) : run(fresh_dir(saves)), level_(level) {}

    ::testing::AssertionResult open() {
        run.change_services = [this](ext::registry& services) {
            services.decorate<present::presentation>(
                "test.noting", [this](std::unique_ptr<present::presentation> below) {
                    return std::unique_ptr<present::presentation>(
                        std::make_unique<noting_presentation>(std::move(below), noted));
                });
        };
        if (auto ok = run.start(); !ok)
            return ok;
        run.preferences->change([this](settings::settings& s) { s.video.lights = level_; });
        walk = std::make_unique<games::headless_run>(*run.session);
        static_cast<void>(run.game->start_new_game(1));
        run.host->requests()->drop_openings();
        // (At the system the game begins in, whose map has the sun.)
        entt::entity here = entt::null;
        for (const auto e : run.game->world().view<games::player_tag, games::location>())
            here = run.game->world().get<games::location>(e).system;
        auto made = run.game->make_combat(2, 1, false, here);
        cockpit = dynamic_cast<screens::wide_combat_screen*>(made.get());
        if (!cockpit)
            return ::testing::AssertionFailure() << "no fight";
        auto& stack = run.session->screens();
        while (!stack.empty())
            stack.pop();
        stack.push(std::move(made));
        walk->run_ticks(4);
        auto& w = world();
        int apart = 0;
        for (int i = 2; i < w.count; ++i)
            if (w.bodies[static_cast<std::size_t>(i)].category == 5) {
                if (enemy < 0)
                    put_body(w, enemy = i, 0, 1500, 0);
                else
                    put_body(w, i, 900000 + 3000 * apart++, 900000, 0);
            }
        if (enemy < 0)
            return ::testing::AssertionFailure() << "no ship of the fleet";
        put_body(w, 0, 0, 0, 0);
        turn_body(w, 0, 0, 0, 0);
        return ::testing::AssertionSuccess();
    }

    wide::wide_world& world() { return wide_world_of(*cockpit); }
    /// The world's view of the picture drawn now.
    painted draw() {
        noted.clear();
        run.session->draw();
        // (The panel's picture of the target has a painter of its own and is not of the world.)
        const auto most = std::ranges::max_element(
            noted, {}, [](const painted& p) { return p.objects.size() + (p.view.sun ? 1000 : 0); });
        return most == noted.end() ? painted{} : *most;
    }

    long_ebb_run run;
    std::vector<painted> noted;
    std::unique_ptr<games::headless_run> walk;
    screens::wide_combat_screen* cockpit = nullptr;
    int enemy = -1;

private:
    choice level_;
};

bool has_lamp(const painted& p, std::array<float, 3> colour, float reach) {
    return std::ranges::any_of(p.view.lamps, [&](const render::lamp& l) {
        return l.reach == reach && std::abs(l.colour[0] * 255 - colour[0]) < 0.5f &&
               std::abs(l.colour[1] * 255 - colour[1]) < 0.5f &&
               std::abs(l.colour[2] * 255 - colour[2]) < 0.5f;
    });
}

} // namespace

TEST(long_ebb_flight_lights, the_sun_and_the_tugs_lamps_light_a_fight_where_the_player_has_them) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const auto level : {choice::off, choice::medium, choice::high}) {
        SCOPED_TRACE(settings::lights_word(level));
        lit_fight f("starspeed_flight_lights", level);
        ASSERT_TRUE(f.open());
        for (const char* view : {"cockpit", "outside"}) {
            SCOPED_TRACE(view);
            if (view == std::string("outside")) {
                f.walk->feed(key("key:f2", true));
                f.walk->feed(key("key:f2", false));
                f.walk->run_ticks(8);
            }
            const auto seen = f.draw();
            ASSERT_FALSE(seen.objects.empty());
            const auto lit = std::ranges::count_if(seen.objects, &painted::object::sunlit);
            if (level == choice::off) {
                EXPECT_FALSE(seen.view.sun);
                EXPECT_TRUE(seen.view.lamps.empty());
                EXPECT_EQ(lit, 0);
                continue;
            }
            ASSERT_TRUE(seen.view.sun);
            EXPECT_GE(lit, 1) << "the enemy is lit by the sun";
            EXPECT_EQ(seen.view.sun->map_size, level == choice::high ? 2048 : 1024);
            EXPECT_EQ(seen.view.lamps_a_body, level == choice::high ? 8 : 6);
            EXPECT_EQ(seen.view.lamp_shadows > 0, level == choice::high);
            EXPECT_FALSE(seen.view.lamps.empty()) << "the tug's own";
        }
    }
}

TEST(long_ebb_flight_lights, a_shot_and_a_blast_give_light_and_take_none) {
    SKIP_WITHOUT_LARGE_FILES();
    lit_fight f("starspeed_flight_lights_shots", choice::medium);
    ASSERT_TRUE(f.open());
    const auto before = f.draw();
    EXPECT_FALSE(has_lamp(before, {255, 170, 80}, 600));
    const auto lit = std::ranges::count_if(before.objects, &painted::object::sunlit);
    auto& enemy = f.world().bodies[static_cast<std::size_t>(f.enemy)];
    enemy.set_state(0x201); // (another's shot)
    const auto shot = f.draw();
    EXPECT_TRUE(has_lamp(shot, {255, 110, 80}, 500));
    EXPECT_LT(std::ranges::count_if(shot.objects, &painted::object::sunlit), lit);
    enemy.set_state(0x8000);
    enemy.timer = 8;
    enemy.radius = 10;
    const auto blast = f.draw();
    EXPECT_TRUE(has_lamp(blast, {255, 170, 80}, 600));
    EXPECT_FALSE(has_lamp(blast, {255, 110, 80}, 500));
}

TEST(long_ebb_flight_lights, the_fight_is_the_same_at_every_choice) {
    SKIP_WITHOUT_LARGE_FILES();
    std::vector<std::vector<std::uint64_t>> states;
    for (const auto level : {choice::off, choice::medium, choice::high}) {
        lit_fight f("starspeed_flight_lights_states", level);
        ASSERT_TRUE(f.open());
        auto& told = states.emplace_back();
        for (int n = 0; n < 60; ++n) {
            f.walk->feed(key("key:return", n % 2 == 0));
            f.walk->run_ticks(7);
            f.run.session->draw();
            told.push_back(
                games::check_hash(*f.run.session, [&f] { return f.run.game->state_hash(); }));
            // (Each body's place, turn and hull besides, in case no hash told of one.)
            for (int i = 0; i < f.world().count; ++i) {
                const auto& b = f.world().bodies[static_cast<std::size_t>(i)];
                for (const auto value : {b.at.x, b.at.y, b.at.z, b.hull, b.timer})
                    told.push_back(static_cast<std::uint64_t>(value));
            }
        }
    }
    EXPECT_EQ(states[1], states[0]);
    EXPECT_EQ(states[2], states[0]);
}

TEST(long_ebb_flight_lights,
     shade_in_flight_is_lighter_than_a_scenes_and_goes_by_its_own_strength) {
    render::sun_light usual, light, dark;
    screens::shade_flight(usual, 100);
    screens::shade_flight(light, 0);
    screens::shade_flight(dark, 200);
    // (A 3D scene's shade at 100 is 0.235 of the full light, with none from the eye.)
    EXPECT_GT(usual.ambient, 0.235f);
    EXPECT_GT(usual.from_eye, 0.1f);
    EXPECT_GT(light.ambient, usual.ambient);
    EXPECT_GT(light.from_eye, usual.from_eye);
    EXPECT_LT(dark.ambient, usual.ambient);
    EXPECT_LT(dark.from_eye, usual.from_eye);
    EXPECT_GT(dark.ambient + dark.from_eye, 0.235f) << "at its darkest too, from the eye";
}
