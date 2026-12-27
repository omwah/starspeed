// The particles of rooms: the set file's emitters (format 5) and their refusals, where a particle
// is at a tick and what the air does to it, how many there are, and a room's picture with them:
// over and under an actor by their depth line, none where the player has them off, and nothing of
// the room changed by them. (What the pack checker says of them: pack_room_check_test.cpp.)
#include "games/wide/room/room_particles.h"
#include "games/wide/room/room_screen.h"
#include "games/wide/room/room_set.h"
#include "games/wide/supply/lighting_json.h"
#include "games/wide/supply/sprite_json.h"
#include "render/two_plane_renderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <limits>
#include <memory>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;

supply::particle_effects kinds() {
    const auto read = supply::read_particles_json(
        R"({"dust": {"shape": "dot", "colours": [[250, 250, 250]], "size": [2, 2], "life": 4,
                     "speed": [2, 6], "spread": 180, "rate": 10, "sway": 5, "fade": [30, 40]},
            "steam": {"shape": "puff", "colours": [[200, 200, 200]], "size": [2, 8], "life": 2,
                      "speed": [40, 40], "rate": 20, "fall": -30, "drag": 2},
            "drip": {"shape": "streak", "colours": [[90, 160, 250]], "size": [1, 1], "length": 8,
                     "life": 0.5, "rate": 20, "fall": 800, "fade": [0, 0]},
            "wall": {"shape": "dot", "colours": [[250, 10, 10]], "size": [30, 30], "life": 1,
                     "rate": 60, "fade": [0, 0]},
            "bang": {"shape": "dot", "colours": [[250, 250, 250]], "size": [2, 2], "life": 1,
                     "burst": 9}})",
        "content/particles.json");
    EXPECT_TRUE(read) << (read ? "" : read.error().message);
    return read ? *read : supply::particle_effects{};
}

std::string set_with(const std::string& emitters, int format = 5) {
    return R"({"format": )" + std::to_string(format) + R"(, "space": [320, 200], "emitters": )" +
           emitters + "}";
}

std::vector<room::emitter_record> emitters_of(const std::string& text) {
    const auto read = room::read_set(set_with(text), "rooms/test.json");
    EXPECT_TRUE(read) << (read ? "" : read.error().message);
    return read ? read->emitters : std::vector<room::emitter_record>{};
}

const core::layout_space space{320, 200, core::layout_space::pixel_shape::square};

/// The marks of the one emitter `text`, at `tick`, in the room's units.
std::vector<render::gpu_particle> marks(const std::string& text, std::int64_t tick,
                                        double density = 1) {
    const auto effects = kinds();
    const auto groups = room::groups_of(emitters_of("[" + text + "]"), effects, space);
    if (groups.size() != 1)
        return {};
    auto out = room::marks_of(groups[0], effects, tick, 70, density, 1);
    for (auto& m : out)
        for (auto* p : {&m.from, &m.to})
            (*p)[0] += static_cast<float>(groups[0].reach.x),
                (*p)[1] += static_cast<float>(groups[0].reach.y);
    return out;
}

/// A script that does nothing, for a room of its set file alone.
class quiet_script final : public room::room_script {
public:
    const std::string& name() const override { return name_; }
    const room::room_options& options() const override { return options_; }
    state begin(room::director&) override { return state::running; }
    state run(room::director&) override { return state::running; }
    state click(room::director&, int, bool&) override { return state::running; }
    state frame_events(room::director&, const std::vector<std::pair<int, std::string>>&) override {
        return state::running;
    }
    state traded(room::director&, int, std::string_view, int) override { return state::running; }
    state skip(room::director&) override { return state::running; }
    bool blocking() const override { return false; }
    void left(room::director&) override {}
    void drop() override {}

private:
    std::string name_ = "test";
    room::room_options options_;
};

/// The two-plane renderer at two pixels to a unit, with a card or without.
class card_or_none final : public present::presentation {
public:
    explicit card_or_none(bool card) : card_(card) {}
    std::unique_ptr<render::renderer> make_renderer() override {
        return std::make_unique<render::two_plane_renderer>(2, space);
    }
    int pixels_per_unit(const core::layout_space&) const override { return 2; }
    std::unique_ptr<present::model_painter> make_painter(const space3d::trig&) override {
        return nullptr;
    }
    bool draws_meshes() const override { return true; }
    bool meshes_on_gpu() const override { return card_; }

private:
    bool card_;
};

/// A sprite of one frame, 40 by 40 in the palette's entry 7, its origin in its middle.
std::shared_ptr<const animation::sprite_sheet> block() {
    std::string tags = R"("idle": {"from": 0, "to": 0})";
    for (const auto tag : room::costume_needs)
        tags += ", \"" + std::string(tag) + R"(": {"from": 0, "to": 0})";
    auto read = supply::read_sprite(
        R"({"format": 1, "sheet": "a.png", "frames": [{"cut": [0, 0, 40, 40], "origin": [20, 20],
            "ticks": 1}], "tags": {)" +
            tags + "}}",
        "sprites/a.json",
        [](const std::string&) -> core::result<content::image> {
            content::image i;
            i.width = 40, i.height = 40;
            i.pixels.assign(1600, 7);
            i.pal.emplace();
            i.pal->colors[7] = {10, 200, 10};
            return i;
        },
        {});
    EXPECT_TRUE(read) << (read ? "" : read.error().message);
    return std::make_shared<const animation::sprite_sheet>(std::move(*read));
}

const std::string standing_block =
    R"("objects": [{"id": "block", "sprite": "a", "at": [160, 100], "baseline": 120}])";

/// A room with a block standing at (160, 100), drawn in the order of 120 (or with `things` in its
/// place), and one emitter. Its backdrop is green.
struct shown_room {
    card_or_none presentation;
    std::unique_ptr<render::renderer> renderer;
    std::unique_ptr<room::screen> screen;
    input::bindings keys;
    input::input_state in{keys};
    content::font font;
    ui::theme colours;

    shown_room(const std::string& emitter, settings::lights_choice choice, bool card,
               int strength = 100, const std::string& things = standing_block)
        : presentation(card), renderer(presentation.make_renderer()) {
        const auto set = room::read_set(
            R"({"format": 5, "space": [320, 200], "shape": "square", "emitters": [)" + emitter +
                "], " + things + "}",
            "rooms/test.json");
        EXPECT_TRUE(set) << (set ? "" : set.error().message);
        room::room_setup s;
        s.space = space;
        s.sprite = [sheet = block()](const std::string&)
            -> core::result<std::shared_ptr<const animation::sprite_sheet>> { return sheet; };
        const auto backdrop = std::make_shared<content::image>();
        backdrop->width = 320, backdrop->height = 200;
        backdrop->pixels.assign(320 * 200, 7);
        backdrop->pal.emplace();
        backdrop->pal->colors[7] = {10, 200, 10};
        room::screen::assets a;
        a.room = std::make_unique<room::director>(std::move(s));
        EXPECT_TRUE(a.room->take_set(*set));
        a.script = std::make_shared<quiet_script>();
        a.emitters = set->emitters;
        supply::pack_lighting lighting;
        lighting.effects = kinds();
        lighting.particles = strength;
        a.lighting = std::make_shared<const supply::pack_lighting>(std::move(lighting));
        a.lights = std::make_shared<const settings::lights_choice>(choice);
        a.presentation = &presentation;
        a.backdrop = backdrop;
        screen = std::make_unique<room::screen>(std::move(a));
    }
    content::image after(int ticks) {
        ui::screen_context ctx{*renderer, in, font, colours};
        for (int t = 0; t < ticks; ++t)
            static_cast<void>(screen->update(ctx));
        renderer->begin_frame(space);
        screen->draw(ctx);
        return renderer->screen_image();
    }
};

std::array<int, 3> pixel(const content::image& p, int x, int y) {
    const auto* at = p.pixels.data() + (static_cast<std::size_t>(y) * 2 * p.width + x * 2) *
                                           static_cast<std::size_t>(p.bytes_per_pixel());
    if (p.format == content::pixel_format::rgba8)
        return {at[0], at[1], at[2]};
    const auto c = p.pal->colors[at[0]];
    return {c.r, c.g, c.b};
}

} // namespace

TEST(room_particles, a_set_of_format_5_gives_emitters) {
    const auto got = emitters_of(
        R"([{"id": "valve", "effect": "steam", "at": [40, 50], "facing": [1, -3], "baseline": 70},
            {"id": "beam", "effect": "dust", "at": [100, 20],
             "area": {"poly": [[0, 0], [40, 0], [80, 90]]}}])");
    ASSERT_EQ(got.size(), 2u);
    EXPECT_EQ(got[0].effect, "steam");
    EXPECT_EQ(got[0].x, 40);
    EXPECT_EQ(got[0].facing, (std::array<int, 2>{1, -3}));
    EXPECT_EQ(got[0].baseline, 70);
    EXPECT_FALSE(got[0].area);
    EXPECT_EQ(got[1].facing, (std::array<int, 2>{0, -1})) << "up";
    EXPECT_FALSE(got[1].baseline);
    ASSERT_TRUE(got[1].area);
    EXPECT_EQ(got[1].area->points.size(), 3u);
}

TEST(room_particles, what_is_wrong_with_emitters_is_refused_naming_the_place) {
    const auto says = [](const std::string& text, const std::string& words) {
        const auto read = room::read_set(text, "rooms/test.json");
        ASSERT_FALSE(read) << text;
        EXPECT_NE(read.error().message.find(words), std::string::npos) << text << "\n"
                                                                       << read.error().message;
    };
    const auto one = [](const std::string& more) {
        return set_with(R"([{"id": "a", "effect": "dust", "at": [1, 2])" + more + "}]");
    };
    says(set_with("[]", 4), "'emitters' came with the set file's format 5: say \"format\": 5");
    says(set_with("{}"), "'emitters' must be a list of at most 64 emitters");
    says(set_with(R"([{"effect": "dust", "at": [1, 2]}])"), "'id' is needed");
    says(set_with(R"([{"id": "a", "at": [1, 2]}])"), "'effect' is needed");
    says(set_with(R"([{"id": "a", "effect": "dust"}])"), "'at' is needed");
    says(one(R"(, "facing": [0, 0])"), "which is no way to leave");
    says(one(R"(, "area": {"poly": [[1, 1]]})"), "'poly' must be a list of 3 to 256 corners");
    says(one(R"(, "area": [1, 2])"), "(from the emitter's 'at')");
    says(one(R"(, "baseline": "low")"), "Leave it out to have them in front of everything");
    says(one(R"(, "rate": 3)"), "rate");
    says(set_with(R"([{"id": "a", "effect": "dust", "at": [1, 2]},
                      {"id": "a", "effect": "dust", "at": [1, 2]}])"),
         "there is an emitter with the id 'a' already");
}

TEST(room_particles, the_keys_of_the_air_and_the_fade_are_read_and_refused) {
    const auto read = kinds();
    EXPECT_EQ(read.at("dust").fade, (std::array<int, 2>{30, 40}));
    EXPECT_TRUE(read.at("dust").in_air());
    EXPECT_FALSE(read.at("wall").in_air());
    EXPECT_EQ(read.at("bang").fade, (std::array<int, 2>{0, 50})) << "as it was before the key";
    const auto refusal = [](const std::string& more) {
        const auto got = supply::read_particles_json(
            R"({"a": {"shape": "dot", "colours": [[1, 1, 1]], "size": [1, 1], "life": 1, "rate": 1, )" +
                more + "}}",
            "content/particles.json");
        return got ? std::string() : got.error().message;
    };
    EXPECT_NE(refusal(R"("fade": [70, 40])").find("that come to 100 at most"), std::string::npos);
    EXPECT_NE(refusal(R"("fall": 20000)").find("from -10000 to 10000"), std::string::npos);
    EXPECT_NE(refusal(R"("drag": -1)").find("from 0 (not at all) to 20"), std::string::npos);
    EXPECT_NE(refusal(R"("sway": -1)").find("from 0 to 1000"), std::string::npos);
    EXPECT_NE(refusal(R"("wind": 1)").find("and for rooms 'fall', 'drag' and 'sway'"),
              std::string::npos);
}

TEST(room_particles, are_there_from_the_first_tick_and_the_same_at_a_tick_every_time) {
    const std::string dust = R"({"id": "a", "effect": "dust", "at": [60, 40],
                                 "area": {"box": [0, 0, 100, 80]}})";
    // (Ten a second for four seconds.)
    EXPECT_NEAR(static_cast<double>(marks(dust, 0).size()), 40, 14);
    const auto once = marks(dust, 500), again = marks(dust, 500);
    ASSERT_EQ(once.size(), again.size());
    for (std::size_t i = 0; i < once.size(); ++i) {
        EXPECT_EQ(once[i].from, again[i].from);
        EXPECT_EQ(once[i].rgba, again[i].rgba);
        // (From the box, and a little way from it.)
        EXPECT_GT(once[i].from[0], 60 - 35);
        EXPECT_LT(once[i].from[0], 160 + 35);
    }
    EXPECT_GT(marks(dust, 500, 2).size(), once.size() * 3 / 2);
    // Two emitters do not go in step.
    EXPECT_NE(marks(R"({"id": "b", "effect": "dust", "at": [60, 40]})", 500).size() * 1000 +
                  static_cast<std::size_t>(
                      marks(R"({"id": "b", "effect": "dust", "at": [60, 40]})", 500)[0].from[0]),
              marks(R"({"id": "c", "effect": "dust", "at": [60, 40]})", 500).size() * 1000 +
                  static_cast<std::size_t>(
                      marks(R"({"id": "c", "effect": "dust", "at": [60, 40]})", 500)[0].from[0]));
}

TEST(room_particles, a_polygon_gives_them_off_from_inside_it_alone) {
    auto effects = kinds();
    auto& still = effects.at("dust");
    still.speed = {0, 0}, still.sway = 0;
    const auto groups =
        room::groups_of(emitters_of(R"([{"id": "a", "effect": "dust", "at": [100, 50],
                         "area": {"poly": [[0, 0], [80, 0], [0, 80]]}}])"),
                        effects, space);
    ASSERT_EQ(groups.size(), 1u);
    std::size_t seen = 0;
    for (std::int64_t tick = 0; tick < 5000; tick += 280)
        for (const auto& m : room::marks_of(groups[0], effects, tick, 70, 1, 1)) {
            const double x = m.from[0] + groups[0].reach.x - 100,
                         y = m.from[1] + groups[0].reach.y - 50;
            EXPECT_GE(x, 0);
            EXPECT_GE(y, 0);
            EXPECT_LE(x + y, 80.001);
            ++seen;
        }
    EXPECT_GT(seen, 400u);
}

TEST(room_particles, the_air_slows_steam_and_lifts_it_and_a_drip_falls_faster_and_faster) {
    double highest = 200, farthest = 0;
    for (const auto& m : marks(R"({"id": "a", "effect": "steam", "at": [100, 150],
                                   "facing": [1, 0]})",
                               900)) {
        highest = std::min<double>(highest, m.from[1]);
        farthest = std::max<double>(farthest, m.from[0]);
        EXPECT_LE(m.from[1], 150.001) << "it rises";
    }
    // (40 units a second slowed by 2 a second come to less than 20 units; and it rises, 30 a second
    // for each second, slowed as much: by the end some 22 units.)
    EXPECT_LT(farthest, 120);
    EXPECT_GT(farthest, 112);
    EXPECT_NEAR(highest, 150 - 30.0 * (2 - (1 - std::exp(-4.0)) / 2) / 2, 5);
    bool long_one = false;
    for (const auto& m : marks(R"({"id": "a", "effect": "drip", "at": [100, 10],
                                   "facing": [0, 1]})",
                               900)) {
        EXPECT_NEAR(m.from[0], 100, 0.01);
        EXPECT_GE(m.from[1], m.to[1]) << "its tail is above it";
        EXPECT_GE(m.to[1], 9.99) << "and not above where it left";
        EXPECT_LE(m.from[1], 110.01) << "half of 800 by a quarter";
        EXPECT_EQ(m.rgba[3], 255) << "it does not thin out";
        long_one = long_one || m.from[1] - m.to[1] > 7.9;
    }
    EXPECT_TRUE(long_one);
}

TEST(room_particles, no_more_are_drawn_than_the_picture_may_have) {
    const auto effects = kinds();
    std::string many = "[";
    for (int i = 0; i < 64; ++i)
        many += std::string(i ? ", " : "") + R"({"id": "e)" + std::to_string(i) +
                R"(", "effect": "dust", "at": [100, 100]})";
    const auto groups = room::groups_of(emitters_of(many + "]"), effects, space);
    ASSERT_EQ(groups.size(), 1u);
    const double held = room::density_held(groups, effects, space, {1, 300, 1});
    EXPECT_NEAR(static_cast<double>(room::marks_of(groups[0], effects, 700, 70, held, 1).size()),
                300, 60);
    // Large ones are held by how much of the room they cover.
    const auto large = room::groups_of(
        emitters_of(R"([{"id": "a", "effect": "wall", "at": [100, 100]}])"), effects, space);
    EXPECT_LT(60 * 3600 * room::density_held(large, effects, space, {1, 1000, 1}),
              0.76 * 320 * 200);
    // (And few are left as they are.)
    const auto few = room::groups_of(
        emitters_of(R"([{"id": "a", "effect": "dust", "at": [100, 100]}])"), effects, space);
    EXPECT_EQ(room::density_held(few, effects, space, {1, 300, 1}), 1);
}

TEST(room_particles, groups_go_by_their_depth_lines_and_leave_out_what_gives_nothing) {
    const auto groups =
        room::groups_of(emitters_of(R"([{"id": "front", "effect": "dust", "at": [100, 100]},
                        {"id": "near", "effect": "dust", "at": [100, 100], "baseline": 150},
                        {"id": "far", "effect": "dust", "at": [100, 100], "baseline": 50},
                        {"id": "too", "effect": "steam", "at": [200, 100], "baseline": 150},
                        {"id": "burst", "effect": "bang", "at": [100, 100]},
                        {"id": "none", "effect": "fog", "at": [100, 100]},
                        {"id": "off", "effect": "dust", "at": [900, 100]}])"),
                        kinds(), space);
    ASSERT_EQ(groups.size(), 3u);
    EXPECT_EQ(groups[0].baseline, 50);
    EXPECT_EQ(groups[1].baseline, 150);
    EXPECT_EQ(groups[1].emitters.size(), 2u);
    EXPECT_FALSE(groups[2].baseline);
    for (const auto& g : groups) {
        EXPECT_GE(g.reach.x, 0);
        EXPECT_LE(g.reach.x + g.reach.w, 320);
        EXPECT_LE(g.reach.y + g.reach.h, 200);
    }
}

TEST(room_particles, are_drawn_over_and_under_an_object_by_their_depth_line) {
    using choice = settings::lights_choice;
    // A red wall of particles over the block and over the floor beside it; the block's line is 120.
    const auto wall = [](const std::string& line) {
        return R"({"id": "a", "effect": "wall", "at": [165, 100])" + line + "}";
    };
    const auto red = [](const std::array<int, 3>& c) { return c[0] > 200 && c[1] < 60; };
    const auto green = [](const std::array<int, 3>& c) { return c[1] > 150 && c[0] < 60; };
    for (const bool card : {false, true}) {
        SCOPED_TRACE(card ? "with a card" : "without one");
        for (const auto& [line, over] : {std::pair<std::string, bool>{"", true},
                                         {R"(, "baseline": 121)", true},
                                         {R"(, "baseline": 120)", true},
                                         {R"(, "baseline": 119)", false}}) {
            SCOPED_TRACE(line);
            shown_room r(wall(line), choice::medium, card);
            const auto picture = r.after(30);
            EXPECT_GT(r.screen->particles_drawn(), 3u);
            EXPECT_EQ(red(pixel(picture, 170, 100)), over);
            EXPECT_EQ(green(pixel(picture, 170, 100)), !over);
            EXPECT_TRUE(red(pixel(picture, 185, 100))) << "beside the block";
        }
    }
}

TEST(room_particles, are_as_the_player_chose_and_change_nothing_of_the_room) {
    using choice = settings::lights_choice;
    const std::string dust = R"({"id": "a", "effect": "dust", "at": [60, 40],
                                 "area": {"box": [0, 0, 100, 80]}})";
    const auto bare = shown_room(dust, choice::off, true).after(100);
    std::size_t drawn[2]{};
    for (const auto level : {choice::medium, choice::high}) {
        shown_room off(dust, choice::off, true), on(dust, level, true);
        const auto without = off.after(100), with = on.after(100);
        EXPECT_EQ(without.pixels, bare.pixels);
        EXPECT_EQ(off.screen->particles_drawn(), 0u);
        drawn[level == choice::high] = on.screen->particles_drawn();
        EXPECT_NE(with.pixels, bare.pixels);
        EXPECT_EQ(off.screen->kept(), on.screen->kept());
    }
    EXPECT_GT(drawn[1], drawn[0] * 3 / 2);
    // A player who never chose has them with a card, and not without one.
    shown_room card(dust, choice::automatic, true), none(dust, choice::automatic, false);
    static_cast<void>(card.after(100)), static_cast<void>(none.after(100));
    EXPECT_EQ(card.screen->particles_drawn(), drawn[0]);
    EXPECT_EQ(none.screen->particles_drawn(), 0u);
    // And the pack's strength turns them down to nothing.
    shown_room still(dust, choice::medium, true, 0);
    EXPECT_EQ(still.after(100).pixels, bare.pixels);
}

TEST(room_particles, are_drawn_among_the_actors_and_walk_behinds_by_their_depth_line) {
    using choice = settings::lights_choice;
    const auto red = [](const std::array<int, 3>& c) { return c[0] > 200 && c[1] < 60; };
    // An actor who stands at 110, and a cut of the backdrop whose line is 110, each about
    // (160, 100); the wall of particles is wider than either.
    for (const std::string things :
         {R"("walkable": [{"outline": [[10, 90], [310, 90], [310, 190], [10, 190]]}],
             "actors": [{"id": "captain", "costume": "a", "at": [160, 110], "player": true}])",
          R"("walk_behinds": [{"poly": [[140, 80], [180, 80], [180, 120], [140, 120]],
                               "baseline": 110}])"})
        for (const bool card : {false, true})
            for (const auto& [line, over] : {std::pair<std::string, bool>{"", true},
                                             {R"(, "baseline": 111)", true},
                                             {R"(, "baseline": 110)", true},
                                             {R"(, "baseline": 109)", false}}) {
                SCOPED_TRACE(things + line + (card ? " with a card" : ""));
                shown_room r(R"({"id": "a", "effect": "wall", "at": [165, 100])" + line + "}",
                             choice::medium, card, 100, things);
                const auto picture = r.after(30);
                EXPECT_EQ(red(pixel(picture, 170, 100)), over);
                EXPECT_TRUE(red(pixel(picture, 188, 100))) << "beside it";
            }
}

TEST(room_particles, words_are_over_the_particles) {
    using choice = settings::lights_choice;
    const std::string wall = R"({"id": "a", "effect": "wall", "at": [160, 60]})";
    for (const bool card : {false, true}) {
        SCOPED_TRACE(card ? "with a card" : "without one");
        const auto spoken = [&](choice level) {
            shown_room r(wall, level, card);
            static_cast<void>(r.after(20));
            room::line said;
            said.at = std::pair{160, 70};
            said.text = "Mind the steam.";
            EXPECT_TRUE(r.screen->room().say(said));
            return r.after(1);
        };
        const auto with = spoken(choice::medium), without = spoken(choice::off);
        shown_room silent(wall, choice::medium, card);
        const auto bare = silent.after(21);
        // (Where the words' box is over the particles, it shows the same as over none.)
        std::size_t of_the_box = 0, other = 0;
        for (int y = 45; y < 70; ++y)
            for (int x = 140; x < 180; ++x) {
                const auto c = pixel(with, x, y), under = pixel(bare, x, y);
                if (under[0] < 200 || c == under)
                    continue;
                ++of_the_box;
                other += c != pixel(without, x, y);
            }
        EXPECT_GT(of_the_box, 50u);
        EXPECT_EQ(other, 0u);
    }
}

TEST(room_particles, a_fifth_depth_line_is_refused) {
    const auto lines = [](int count) {
        std::string out = "[";
        for (int i = 0; i < 2 * count; ++i) // (two emitters to a line)
            out += std::string(i ? ", " : "") + R"({"id": "e)" + std::to_string(i) +
                   R"(", "effect": "dust", "at": [1, 2], "baseline": )" +
                   std::to_string(50 + i / 2) + "}";
        return room::read_set(set_with(out + "]"), "rooms/test.json");
    };
    EXPECT_TRUE(lines(4));
    const auto read = lines(5);
    ASSERT_FALSE(read);
    EXPECT_NE(read.error().message.find(
                  "this 'baseline' is one depth line too many: the emitters of a room may have 4 "
                  "different ones"),
              std::string::npos)
        << read.error().message;
}

TEST(room_particles, any_tick_a_saved_room_may_have_is_drawn) {
    const std::string dust = R"({"id": "a", "effect": "dust", "at": [60, 40],
                                 "area": {"box": [0, 0, 100, 80]}})";
    for (const auto tick : {std::numeric_limits<std::int64_t>::max(),
                            std::numeric_limits<std::int64_t>::min(), std::int64_t{-1}}) {
        const auto there = marks(dust, tick);
        EXPECT_NEAR(static_cast<double>(there.size()), 40, 20) << tick;
        for (const auto& m : there)
            EXPECT_LT(m.from[0], 160 + 35);
    }
}

TEST(room_particles, a_thin_polygon_gives_as_many_as_a_wide_one) {
    // A sliver across the room: hardly any place of the box about it is inside.
    std::size_t seen = 0, wide = 0;
    for (std::int64_t tick = 0; tick < 5600; tick += 280) {
        for (const auto& m : marks(R"({"id": "a", "effect": "wall", "at": [0, 0],
                                       "area": {"poly": [[0, 0], [300, 199], [299, 199]]}})",
                                   tick)) {
            EXPECT_NEAR(m.from[1], m.from[0] * 199 / 300, 1.5);
            ++seen;
        }
        wide += marks(R"({"id": "a", "effect": "wall", "at": [0, 0],
                          "area": {"box": [0, 0, 300, 199]}})",
                      tick)
                    .size();
    }
    EXPECT_EQ(seen, wide);
    // One with no inside gives none.
    EXPECT_TRUE(room::groups_of(emitters_of(R"([{"id": "a", "effect": "dust", "at": [9, 9],
                                                "area": {"poly": [[0, 0], [9, 0], [4, 0]]}}])"),
                                kinds(), space)
                    .empty());
}

TEST(room_particles, the_processor_draws_no_more_than_they_are_on) {
    const auto effects = kinds();
    const auto groups = room::groups_of(
        emitters_of(R"([{"id": "a", "effect": "drip", "at": [100, 10], "facing": [0, 1]},
                        {"id": "b", "effect": "dust", "at": [300, 180]}])"),
        effects, space);
    ASSERT_EQ(groups.size(), 1u);
    const auto whole = room::marks_of(groups[0], effects, 900, 70, 1, 2);
    auto cut = whole;
    const auto on = room::trimmed(groups[0].reach, 2, cut);
    ASSERT_EQ(cut.size(), whole.size());
    EXPECT_LT(on.w * on.h, groups[0].reach.w * groups[0].reach.h);
    const auto drawn = [&](const render::rect& at, std::vector<render::gpu_particle> marks) {
        render::two_plane_renderer r(2, space);
        r.begin_frame(space);
        render::mesh_layer layer;
        room::put_marks(layer, at, 2, std::move(marks));
        r.place_layer({}, at.x, at.y, at.w, at.h, layer);
        return r.screen_image();
    };
    EXPECT_EQ(drawn(on, cut).pixels, drawn(groups[0].reach, whole).pixels);
    std::vector<render::gpu_particle> none;
    EXPECT_EQ(room::trimmed(groups[0].reach, 2, none).w, 0);
}
