// Temporary: the cockpit's drawing as it was against the drawing through the compositor, frame by
// frame over scripted fights, drives, passings, arrivals and drive hits in both games.
#include "game_data.h"
#include "games/common/campaign/campaign.h"
#include "games/common/session.h"
#include "games/common/ui/ui.h"
#include "render/indexed_renderer.h"
#include "vfs/vfs.h"

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <string>
#include <utility>

namespace fs = std::filesystem;
namespace games = starspeed::games;
namespace controls = starspeed::games::controls;
namespace render = starspeed::render;

namespace {

/// The orders of the tick, set by the test.
struct script {
    controls::flight_orders now;
    bool fire = false;
    controls::throttle_orders throttle;
    starspeed::games::flight::asked_turn turn;
};

class scripted_controls final : public controls::flight_controls {
public:
    explicit scripted_controls(std::shared_ptr<script> s) : script_(std::move(s)) {}
    controls::flight_orders orders(const starspeed::input::input_state&,
                                   const controls::flight_situation&) override {
        auto o = std::exchange(script_->now, {});
        o.fire = script_->fire;
        return o;
    }
    controls::throttle_orders fly(const starspeed::input::input_state&,
                                  const controls::flight_situation&) override {
        return std::exchange(script_->throttle, {});
    }
    starspeed::games::flight::asked_turn take_turn(const controls::flight_situation&) override {
        return script_->turn;
    }
    int turn_limit(int craft, const controls::flight_situation&) const override { return craft; }

private:
    std::shared_ptr<script> script_;
};

using state = games::screens::combat_screen::compare_state;

/// Each predicate's outcomes seen over the whole sweep.
std::map<std::string, std::pair<bool, bool>>& seen() {
    static std::map<std::string, std::pair<bool, bool>> outcomes;
    return outcomes;
}

void note(const state& s) {
    const std::pair<const char*, bool> all[] = {{"cockpit", s.cockpit},
                                                {"missile_scene", s.missile_scene},
                                                {"turret", s.turret},
                                                {"flash", s.flash},
                                                {"pod", s.pod},
                                                {"passing", s.passing},
                                                {"driving", s.driving},
                                                {"coming_in", s.coming_in},
                                                {"doors", s.doors},
                                                {"leaving_bay", s.leaving_bay},
                                                {"shake", s.shake},
                                                {"banner", s.banner},
                                                {"target", s.target},
                                                {"detail_low", s.detail_low},
                                                {"many_missiles", s.many_missiles},
                                                {"no_missiles", s.no_missiles},
                                                {"gun_waits", s.gun_waits},
                                                {"system_name", s.system_name},
                                                {"glare", s.glare},
                                                {"ray", s.ray},
                                                {"beams", s.beams}};
    for (const auto& [name, value] : all)
        (value ? seen()[name].first : seen()[name].second) = true;
}

/// Draws the cockpit both ways and compares the frames and palettes.
class comparer {
public:
    explicit comparer(const starspeed::content::font& font) : font_(font) {
        games::ui::install_ui_palette(old_r_);
        games::ui::install_ui_palette(new_r_);
    }
    /// Returns whether the frames were the same.
    bool compare(games::screens::combat_screen& cockpit, const char* where, int tick) {
        games::ui::screen_context old_ctx{old_r_, in, font_, theme_};
        games::ui::screen_context new_ctx{new_r_, in, font_, theme_};
        note(cockpit.compare_now());
        cockpit.compare_draw_both(old_ctx, new_ctx);
        ++frames_;
        const auto& a = old_r_.screen_image();
        const auto& b = new_r_.screen_image();
        if (a.pixels != b.pixels) {
            ADD_FAILURE() << where << ": the frames differ at tick " << tick;
            return false;
        }
        for (int i = 0; i < 256; ++i) {
            const auto& p = old_r_.palette().colors[static_cast<std::size_t>(i)];
            const auto& q = new_r_.palette().colors[static_cast<std::size_t>(i)];
            if (p.r != q.r || p.g != q.g || p.b != q.b) {
                ADD_FAILURE() << where << ": colour " << i << " differs at tick " << tick;
                return false;
            }
        }
        return true;
    }
    int frames() const { return frames_; }

private:
    const starspeed::content::font& font_;
    games::ui::theme theme_;
    starspeed::input::bindings bindings_ = games::ui::default_bindings();
    starspeed::input::input_state in{bindings_};
    render::indexed_renderer old_r_, new_r_;
    int frames_ = 0;
};

struct game_under_test {
    std::unique_ptr<games::common::campaign> game;
    std::shared_ptr<script> orders = std::make_shared<script>();
};

game_under_test open_game(const char* marker, const char* save) {
    game_under_test out;
    const auto dir = starspeed::test::find_game_dir(marker);
    if (dir.empty())
        return out;
    static std::map<std::string, std::unique_ptr<starspeed::vfs::vfs>> mounted;
    auto& files = mounted[marker];
    files = std::make_unique<starspeed::vfs::vfs>();
    auto src = starspeed::vfs::directory_source::open(dir);
    if (!src)
        return out;
    files->mount("game", std::move(*src));
    auto game = games::common::campaign::load(*files, fs::temp_directory_path() / save);
    if (!game)
        return out;
    out.game = std::move(game.value());
    auto wanted = out.orders;
    out.game->set_flight_controls([wanted] { return std::make_unique<scripted_controls>(wanted); });
    return out;
}

games::screens::combat_screen* top_cockpit(games::session& session) {
    return dynamic_cast<games::screens::combat_screen*>(session.screens().top());
}

/// Turns what is flown toward the chosen target (or the nearest live enemy).
starspeed::games::flight::asked_turn toward_target(const games::screens::combat_screen& cockpit) {
    const auto& w = cockpit.world();
    int best = cockpit.target();
    if (best < 0)
        for (int i = 2; i < w.count; ++i)
            if (w.objects[static_cast<std::size_t>(i)].state() != 0 &&
                w.objects[static_cast<std::size_t>(i)].category >= 3 &&
                w.objects[static_cast<std::size_t>(i)].category <= 6)
                best = i;
    starspeed::games::flight::asked_turn turn;
    if (best < 0)
        return turn;
    const auto a = games::combat::aim_at(w.objects[static_cast<std::size_t>(w.viewpoint)],
                                         w.objects[static_cast<std::size_t>(best)]);
    const int yaw = static_cast<std::int16_t>(a.yaw_error),
              pitch = static_cast<std::int16_t>(a.pitch_error);
    if (std::abs(yaw) > 0x200)
        turn.yaw = yaw > 0 ? 0x2000 : -0x2000;
    if (std::abs(pitch) > 0x200)
        turn.pitch = pitch > 0 ? 0x2000 : -0x2000;
    return turn;
}

/// Fights flown by the script against each species: fire, targets, detail, the radar, the turret,
/// each craft flown, every missile launched, and once the pod.
void fight(game_under_test& g, const char* where) {
    comparer c(g.game->font());
    auto& o = *g.orders;
    for (int species = 2; species < 32; ++species) {
        games::session session(g.game->font(), games::ui::default_bindings());
        session.screens().push(g.game->make_plain_title_screen());
        (void)g.game->start_new_game(1);
        auto made = g.game->make_combat(species, 2);
        if (!made)
            continue;
        session.screens().push(std::move(made));
        for (int t = 0; t < 2600; ++t) {
            auto* cockpit = top_cockpit(session);
            if (!cockpit)
                break;
            o.fire = (t / 40) % 4 != 0;
            o.turn = toward_target(*cockpit);
            if (t == 10 || t == 30)
                o.throttle.faster = controls::throttle_move::step;
            if (t == 100)
                o.now.next_target = true;
            if (t == 150 || t == 200 || t == 250)
                o.now.lower_detail = true;
            if (t == 160)
                o.now.radar_out = true;
            if (t == 180)
                o.now.radar_in = true;
            if (t == 300 || t == 450)
                o.now.next_view = true; // the turret, then on
            if (t == 500 || t == 800)
                o.now.kamikaze = true;
            if (t >= 1000 && t < 1700 && t % 50 == 0)
                o.now.guided_missile = true;
            if (t == 1750)
                o.now.fighter = true;
            if (t == 2000 || t == 2100 || t == 2200)
                o.now.next_view = true;
            if (t == 2250)
                o.now.show_frame_rate = true;
            if (species == 2 && t == 2300)
                o.now.escape_pod = true;
            session.tick();
            if (auto* now = top_cockpit(session))
                if (!c.compare(*now, where, t))
                    return;
        }
    }
    EXPECT_GT(c.frames(), 100) << where;
}

/// The spindrive's rush, the way in out of it, a passing fleet and the emergency drive's hits.
void drives(game_under_test& g, const char* where) {
    games::session session(g.game->font(), games::ui::default_bindings());
    session.screens().push(g.game->make_plain_title_screen());
    (void)g.game->start_new_game(1);
    auto after = g.game->make_combat(2, 2);
    if (auto* cockpit = dynamic_cast<games::screens::combat_screen*>(after.get()))
        cockpit->come_out_of_drive();
    session.screens().push(g.game->drive_view(std::move(after), 30));
    comparer c(g.game->font());
    for (int tick = 0; tick < 600; ++tick) {
        session.tick();
        if (auto* now = top_cockpit(session))
            if (!c.compare(*now, where, tick))
                return;
    }
    auto passing = g.game->make_combat(2, 2);
    auto* by = dynamic_cast<games::screens::combat_screen*>(passing.get());
    ASSERT_NE(by, nullptr);
    by->pass_by("A FLEET GOES BY", {}, {});
    session.screens().push(std::move(passing));
    for (int tick = 0; tick < 400 && top_cockpit(session) == by; ++tick) {
        session.tick();
        if (top_cockpit(session) == by && !c.compare(*by, where, tick))
            return;
    }
    auto hit = g.game->make_combat(2, 2);
    auto* hurt = dynamic_cast<games::screens::combat_screen*>(hit.get());
    ASSERT_NE(hurt, nullptr);
    std::vector<games::screens::combat_screen::drive_hit> hits;
    for (int i = 0; i < 3; ++i) {
        games::screens::combat_screen::drive_hit h;
        h.line = "HIT " + std::to_string(i);
        h.broke = i == 1;
        h.ship = hurt->ship();
        hits.push_back(std::move(h));
    }
    hurt->show_drive_hits(std::move(hits), {});
    session.screens().push(std::move(hit));
    for (int tick = 0; tick < 400 && top_cockpit(session) == hurt; ++tick) {
        session.tick();
        if (top_cockpit(session) == hurt && !c.compare(*hurt, where, tick))
            return;
    }
    EXPECT_GT(c.frames(), 100) << where;
}

/// Leaving the bay: the doors, their colours and the surge.
void arrival(game_under_test& g, const char* where) {
    games::session session(g.game->font(), games::ui::default_bindings());
    session.screens().push(g.game->make_plain_title_screen());
    (void)g.game->start_new_game(1);
    entt::entity home = entt::null;
    for (const auto e : g.game->world().view<games::star_system_info>())
        if (g.game->world().get<games::star_system_info>(e).species == 1)
            home = e;
    ASSERT_TRUE(home != entt::null);
    session.screens().push(g.game->make_arrival(home));
    comparer c(g.game->font());
    int shown = 0;
    for (int tick = 0; tick < 30000 && shown < 1500; ++tick) {
        session.tick();
        if (auto* now = top_cockpit(session)) {
            ++shown;
            if (!c.compare(*now, where, tick))
                return;
        }
    }
    EXPECT_GT(c.frames(), 100) << where;
}

void every_scene(const char* marker, const char* name) {
    auto g = open_game(marker, (std::string("starspeed_cockpit_compare_") + name).c_str());
    if (!g.game)
        return;
    fight(g, name);
    drives(g, name);
    arrival(g, name);
}

} // namespace

TEST(cockpit_compare, both_games_draw_as_before_and_every_predicate_came_out_both_ways) {
    every_scene("lightspd.exe", "lightspeed");
    every_scene("hyper.exe", "hyperspeed");
    if (seen().empty())
        GTEST_SKIP() << "no game";
    for (const auto& [name, outcomes] : seen()) {
        if (name == "cockpit")
            continue; // (the plain view without a picture is compared in the unit test)
        EXPECT_TRUE(outcomes.first) << name << " never true";
        EXPECT_TRUE(outcomes.second) << name << " never false";
    }
}
