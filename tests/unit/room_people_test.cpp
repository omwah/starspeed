// How the people of a room are drawn: the shadows under their feet, what is over and under them,
// who has none, and what the set file and the lighting refuse.
#include "full_colour_room.h"
#include "games/wide/room/people_look.h"
#include "render/indexed_renderer.h"
#include "render/two_plane_renderer.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;
using namespace starspeed::test_rooms;

constexpr int floor_level = 200;

using colour = std::array<std::uint8_t, 3>;

/// A costume of one frame, a white block 8 wide and 16 high over its feet; with `painted`, on a
/// soft black shadow; without, its foot as a smoothed drawing has it, half clear at the edge.
std::shared_ptr<const animation::sprite_sheet> costume(bool painted) {
    auto out = std::make_shared<animation::sprite_sheet>();
    animation::sprite_frame f;
    f.w = 24, f.h = 24, f.origin_x = 12, f.origin_y = 18, f.ticks = 1;
    f.picture.width = 24, f.picture.height = 24;
    f.picture.format = content::pixel_format::rgba8;
    f.picture.pixels.assign(24 * 24 * 4, 0);
    const auto put = [&](int x, int y, std::uint8_t c, std::uint8_t alpha) {
        auto* const p = &f.picture.pixels[static_cast<std::size_t>(y * 24 + x) * 4];
        p[0] = p[1] = p[2] = c, p[3] = alpha;
    };
    for (int y = painted ? 14 : 24; y < 23; ++y)
        for (int x = 2; x < 22; ++x)
            put(x, y, 0, 60);
    for (int y = 2; y < 19; ++y) {
        put(7, y, 20, 90), put(16, y, 20, 90);
        for (int x = 8; x < 16; ++x)
            put(x, y, 255, 255);
    }
    out->frames.push_back(std::move(f));
    for (const auto name : room::costume_needs) {
        animation::sprite_tag tag;
        tag.name = name;
        out->tags.push_back(std::move(tag));
    }
    std::ranges::sort(out->tags, {}, &animation::sprite_tag::name);
    return out;
}

/// A room of 96 by 64 on a floor of one grey, with the actors (and more keys) `keys` gives.
struct people_room {
    card_told presentation{1, false};
    std::shared_ptr<settings::lights_choice> choice =
        std::make_shared<settings::lights_choice>(settings::lights_choice::automatic);
    std::unique_ptr<room::screen> screen;
    input::bindings bound;
    input::input_state in{bound};
    content::font font;
    ui::theme colours;

    explicit people_room(const std::string& keys, bool painted = false) {
        const auto set =
            room::read_set(R"({"format": 6, "space": [96, 64], "shape": "square", )" + keys + "}",
                           "rooms/test.json");
        EXPECT_TRUE(set) << (set ? "" : set.error().message);
        room::room_setup s;
        s.space = room_space;
        s.sprite = [sheet = costume(painted)](const std::string&)
            -> core::result<std::shared_ptr<const animation::sprite_sheet>> { return sheet; };
        room::screen::assets a;
        a.room = std::make_unique<room::director>(std::move(s));
        EXPECT_TRUE(a.room->take_set(*set));
        a.script = std::make_shared<idle_script>();
        auto grey = std::make_shared<content::image>();
        grey->width = room_w, grey->height = room_h;
        grey->format = content::pixel_format::rgba8;
        for (int i = 0; i < room_w * room_h; ++i)
            grey->pixels.insert(grey->pixels.end(), {floor_level, floor_level, floor_level, 255});
        a.backdrop = grey;
        a.colours = room_palette();
        a.people.shadow = set->people_shadow.value_or(100);
        a.lights = choice;
        a.presentation = &presentation;
        screen = std::make_unique<room::screen>(std::move(a));
    }

    /// The room drawn, `k` pixels to a unit: the colour at the middle of a unit.
    std::function<colour(int, int)> drawn(int k = 1) {
        render::two_plane_renderer r(k, room_space);
        ui::screen_context ctx{r, in, font, colours};
        r.begin_frame(room_space);
        screen->draw(ctx);
        return [picture = r.screen_image(), k](int x, int y) {
            const auto* const p =
                &picture.pixels[static_cast<std::size_t>((y * k + k / 2) * picture.width + x * k +
                                                         k / 2) *
                                4];
            return colour{p[0], p[1], p[2]};
        };
    }
};

const colour bare{floor_level, floor_level, floor_level}, white{255, 255, 255};

} // namespace

TEST(room_people, a_figures_painted_shadow_is_told_from_the_smoothed_edge_of_its_feet) {
    const auto without = room::figure_shape_of(*costume(false)),
               with = room::figure_shape_of(*costume(true));
    EXPECT_FALSE(without.shadowed);
    EXPECT_TRUE(with.shadowed);
    // (Neither the edge nor the shadow is counted as feet.)
    for (const auto& shape : {without, with}) {
        EXPECT_EQ(shape.half, 4);
        EXPECT_EQ(shape.tall, 16);
    }
    EXPECT_EQ(room::figure_shape_of(animation::sprite_sheet{}).half, 0);
}

TEST(room_people, what_a_person_says_of_its_shadow_is_before_a_painted_one_and_the_rooms) {
    room::figure_shape plain{4, 16, false}, painted{4, 16, true};
    EXPECT_EQ(room::shadow_strength(std::nullopt, plain, 70), 70);
    EXPECT_EQ(room::shadow_strength(std::nullopt, painted, 70), 0);
    EXPECT_EQ(room::shadow_strength(40, painted, 70), 40);
    EXPECT_EQ(room::shadow_strength(0, plain, 70), 0);
}

TEST(room_people, a_shadow_is_drawn_before_those_who_stand_where_it_falls) {
    using thing = room::floor_thing;
    const auto places = [](std::vector<thing> things) { return room::shadow_places(things); };
    using list = std::vector<std::size_t>;
    // A person a little behind; one farther off; a rug between, which the shadow lies on.
    EXPECT_EQ(places({{0, 90, true, 5}, {0, 97, true, 5}, {0, 100, true, 5}}), (list{0, 1, 1}));
    EXPECT_EQ(places({{0, 97, true, 0}, {0, 98, false, 0}, {0, 100, true, 5}}), (list{0, 1, 0}));
    EXPECT_EQ(places({{0, 98, false, 0}, {0, 100, true, 5}}), (list{0, 1}));
    // (Another layer is over or under all of this one's, and one who rides has a reach of 0.)
    EXPECT_EQ(places({{-1, 99, true, 0}, {0, 100, true, 5}}), (list{0, 1}));
    EXPECT_EQ(places({{0, 100, true, 0}, {0, 100, true, 0}}), (list{0, 1}));
}

TEST(room_people, a_shadow_follows_its_actor_at_its_scale_under_what_is_nearer) {
    people_room room(R"("scale": {"far": [20, 50], "near": [60, 100]},
        "actors": [{"id": "one", "costume": "a", "at": [20, 60]}],
        "walk_behinds": [{"poly": [[0, 0], [16, 0], [16, 64], [0, 64]], "baseline": 63}])");
    for (const int k : {1, 2}) {
        SCOPED_TRACE(k);
        auto at = room.drawn(k);
        EXPECT_LT(at(25, 60)[0], floor_level); // (beside the foot)
        EXPECT_EQ(at(15, 60), bare);           // (the walk-behind over it)
        EXPECT_EQ(at(20, 55), white);          // (its own actor over it)
        EXPECT_EQ(at(40, 60), bare);
    }
    auto& d = room.screen->room();
    d.place(0, 60, 60);
    auto at = room.drawn();
    EXPECT_EQ(at(25, 60), bare);
    EXPECT_LT(at(65, 60)[0], floor_level);
    d.place(0, 60, 20); // (half as large)
    at = room.drawn();
    EXPECT_LT(at(62, 20)[0], floor_level);
    EXPECT_EQ(at(65, 20), bare);
    d.show(0, false);
    EXPECT_EQ(room.drawn()(62, 20), bare);
}

TEST(room_people, the_shadow_of_one_person_does_not_darken_the_one_behind) {
    // (Four times as large, so that the shadow is wider than the one it belongs to.)
    people_room room(R"("scale": {"far": [0, 400], "near": [1, 400]},
        "actors": [{"id": "behind", "costume": "a", "at": [18, 57]},
                   {"id": "nearer", "costume": "a", "at": [54, 60], "shadow": 200}])");
    const auto at = room.drawn();
    EXPECT_LT(at(35, 60)[0], floor_level);
    for (int x = 28; x < 34; ++x)
        EXPECT_EQ(at(x, 57), white) << x;
}

TEST(room_people, an_object_has_a_shadow_only_where_it_asks_and_a_painted_costume_none_drawn) {
    const std::string at = R"("sprite": "a", "at": [20, 60], "tag": "stand_s")";
    EXPECT_EQ(people_room(R"("objects": [{"id": "o", )" + at + "}]").drawn()(25, 60), bare);
    EXPECT_LT(
        people_room(R"("objects": [{"id": "o", "shadow": 100, )" + at + "}]").drawn()(25, 60)[0],
        floor_level);
    const std::string actor = R"("actors": [{"id": "one", "costume": "a", "at": [20, 60])";
    const auto painted = people_room(actor + "}]", true).drawn()(25, 60);
    EXPECT_EQ(painted, people_room(actor + R"(, "shadow": 0}])", true).drawn()(25, 60));
    EXPECT_LT(people_room(actor + R"(, "shadow": 100}])", true).drawn()(25, 60)[0], painted[0]);
    EXPECT_EQ(people_room(actor + R"(}], "people": {"shadow": 0})").drawn()(25, 60), bare);
}

TEST(room_people, a_player_who_wants_no_lights_and_a_picture_of_256_colours_have_none) {
    people_room room(R"("actors": [{"id": "one", "costume": "a", "at": [20, 60]}])");
    *room.choice = settings::lights_choice::off;
    EXPECT_EQ(room.drawn()(25, 60), bare);
    *room.choice = settings::lights_choice::automatic;
    render::indexed_renderer r;
    ui::screen_context ctx{r, room.in, room.font, room.colours};
    r.begin_frame(room_space);
    room.screen->draw(ctx); // (it draws the rest)
    EXPECT_EQ(r.get_pixel(0, 25, 60), r.get_pixel(0, 40, 60));
}

TEST(room_people, the_set_file_holds_the_looks_to_their_format_and_range) {
    const auto read = [](const std::string& format, const std::string& keys) {
        return room::read_set(R"({"format": )" + format + ", " + keys + "}", "rooms/test.json");
    };
    const std::string actor = R"("actors": [{"id": "one", "costume": "a", "shadow": )";
    const auto good = read("6", actor + R"(40}], "people": {"shadow": 0})");
    ASSERT_TRUE(good) << good.error().message;
    EXPECT_EQ(good->actors[0].shadow, 40);
    EXPECT_EQ(good->people_shadow, 0);
    for (const auto* wrong : {"201", "-1", "1.5", "true", "null"})
        EXPECT_FALSE(read("6", actor + wrong + "}]")) << wrong;
    EXPECT_FALSE(read("5", actor + "40}]"));
    EXPECT_FALSE(read("5", R"("people": {})"));
    EXPECT_FALSE(read("6", R"("people": [])"));
    EXPECT_FALSE(read("6", R"("people": {"shade": 1})"));
    const auto lighting = supply::read_lighting_json(R"({"people_shadow": 30})", "l.json");
    ASSERT_TRUE(lighting);
    EXPECT_EQ(lighting->people_shadow, 30);
}
