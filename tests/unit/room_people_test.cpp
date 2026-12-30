// How the people of a room are drawn: the shadows under their feet, what is over and under them,
// who has none, the light of the lamps on them, and what the set file and the lighting refuse.
#include "full_colour_room.h"
#include "games/wide/room/people_look.h"
#include "render/indexed_renderer.h"
#include "render/light_seen.h"
#include "render/two_plane_renderer.h"

#include <algorithm>
#include <cstdlib>
#include <functional>
#include <gtest/gtest.h>
#include <limits>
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
        a.people = {set->people_shadow.value_or(100), set->people_light.value_or(100)};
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
    room::figure_shape plain{4, 16, false, false}, painted{4, 16, false, true};
    EXPECT_EQ(room::shadow_strength(std::nullopt, plain, 70), 70);
    EXPECT_EQ(room::shadow_strength(std::nullopt, painted, 70), 0);
    EXPECT_EQ(room::shadow_strength(40, painted, 70), 40);
    EXPECT_EQ(room::shadow_strength(0, plain, 70), 0);
}

TEST(room_people, what_hangs_over_the_floor_has_no_shadow_unless_it_asks) {
    auto carried = *costume(false);
    auto& f = carried.frames[0];
    f.origin_y = 60; // (a part held up by someone else, its origin on the floor at their feet)
    const auto shape = room::figure_shape_of(carried);
    EXPECT_TRUE(shape.hangs);
    EXPECT_EQ(shape.half, 2);
    EXPECT_EQ(shape.tall, 58);
    EXPECT_EQ(room::shadow_strength(std::nullopt, shape, 100), 0);
    EXPECT_EQ(room::shadow_strength(60, shape, 100), 60);
    f.origin_y = 20; // (feet drawn a little over it stand)
    EXPECT_FALSE(room::figure_shape_of(carried).hangs);
}

TEST(room_people, a_shadow_of_any_size_is_a_picture_of_a_bounded_size) {
    const auto size = room::shadow_of({2048, 100, false, false}, room::ceilings::percent);
    const auto made = room::shadow_picture(size, 200, 8);
    EXPECT_TRUE(made.valid());
    EXPECT_LE(made.width, room::shadow_side);
    EXPECT_LE(made.height, room::shadow_side);
}

TEST(room_people, the_lit_pictures_of_a_figure_with_many_layers_are_all_kept) {
    constexpr std::size_t parts = 9; // (a body and the most layers)
    std::vector<content::image> pictures(parts);
    for (auto& p : pictures)
        p.width = p.height = 1, p.pixels = {1};
    screens::sprite_light light;
    light.keep = {256, 128, 256};
    screens::sprite_pictures kept(parts);
    std::vector<const content::image*> first;
    for (const auto& p : pictures)
        first.push_back(&kept.lit_of(p, light, {}));
    for (std::size_t i = 0; i < parts; ++i)
        EXPECT_EQ(first[i], &kept.lit_of(pictures[i], light, {})) << i;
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

TEST(room_people, the_light_of_lamps_thins_out_to_nothing_at_their_reach_and_mixes_between_them) {
    const std::vector<room::lamp> lamps{{{"red", 0, 0, {255, 0, 0}, 100}},
                                        {{"blue", 150, 0, {0, 0, 255}, 100}}};
    const auto at = [&](int x, int strength = 100) {
        return room::light_on(lamps, 0, x, 40, 40, strength);
    };
    EXPECT_TRUE(at(-100).none());
    EXPECT_TRUE(at(400).none());
    EXPECT_TRUE(at(0, 0).none());
    EXPECT_EQ(at(0).keep[0], 256);
    EXPECT_LT(at(0).keep[2], 256);
    EXPECT_GT(at(150).keep[2], at(150).keep[0]);
    // (Between them both colours come and go by small steps.)
    for (int x = -120; x < 280; ++x)
        for (std::size_t c = 0; c < 3; ++c) {
            EXPECT_LE(std::abs(at(x).keep[c] - at(x + 1).keep[c]), 12) << x;
            EXPECT_LE(std::abs(at(x).lift[c] - at(x + 1).lift[c]), 12) << x;
        }
    // A lamp overhead lights the one under it by the height of the head.
    const std::vector<room::lamp> high{{{"high", 0, -50, {255, 0, 0}, 100}}};
    EXPECT_TRUE(room::light_on(high, 0, 0, 60, 0, 100).none());
    EXPECT_FALSE(room::light_on(high, 0, 0, 60, 50, 100).none());
}

TEST(room_people, a_coloured_light_acts_by_how_bright_it_looks_and_never_as_one_pure_colour) {
    using render::light_seen;
    const auto white_light = light_seen({1, 1, 1});
    EXPECT_EQ(white_light.colour, (std::array<float, 3>{1, 1, 1}));
    EXPECT_NEAR(white_light.strength, 1, 1e-5);
    const auto red = light_seen({1, 0, 0}), green = light_seen({0, 1, 0}),
               blue = light_seen({0, 0, 1});
    EXPECT_GT(white_light.strength, green.strength);
    EXPECT_GT(green.strength, red.strength);
    EXPECT_GT(red.strength, blue.strength);
    // (Its own colour stays the most of it, and a weak lamp has the hue of a strong one.)
    EXPECT_EQ(red.colour[0], 1);
    EXPECT_GT(red.colour[1], 0);
    EXPECT_LT(red.colour[1], 0.5f);
    const auto dim = light_seen({0.5f, 0, 0});
    EXPECT_NEAR(dim.colour[1], red.colour[1] / 2, 1e-5);
    EXPECT_NEAR(dim.strength, red.strength, 1e-5);
    // Any light stays within its own bounds, and none at all does nothing.
    for (int c = 0; c < 9 * 9 * 9; ++c) {
        const std::array<float, 3> colour{static_cast<float>(c / 81) / 8.0f,
                                          static_cast<float>(c / 9 % 9) / 8.0f,
                                          static_cast<float>(c % 9) / 8.0f};
        const auto seen = light_seen(colour);
        for (std::size_t k = 0; k < 3; ++k) {
            EXPECT_GE(seen.colour[k], colour[k]);
            EXPECT_LE(seen.colour[k], std::ranges::max(colour));
        }
        EXPECT_GE(seen.strength, 0);
        EXPECT_LE(seen.strength, 1.0001f);
    }
    EXPECT_EQ(light_seen({0, 0, 0}).strength, 0);
}

TEST(room_people, however_many_lamps_shine_a_person_is_neither_black_nor_white) {
    std::vector<room::lamp> lamps;
    for (int i = 0; i < 500; ++i)
        lamps.push_back({{"l" + std::to_string(i), 0, 0, {255, 0, 0}, 100, 200}});
    const auto light = room::light_on(lamps, 0, 0, 0, 0, 200);
    content::image picture;
    picture.format = content::pixel_format::rgba8;
    picture.width = 4, picture.height = 1;
    picture.pixels = {0, 0, 0, 255, 128, 128, 128, 255, 255, 255, 255, 255, 9, 9, 9, 0};
    const auto made = screens::lit(picture, light, {});
    const auto* const p = made.pixels.data();
    EXPECT_LT(p[0], 64);
    EXPECT_GE(p[4 + 1], 32);
    EXPECT_LT(p[4], 224);
    EXPECT_GT(p[8], p[4]);
    EXPECT_GT(p[8 + 1], p[4 + 1]);
    EXPECT_EQ(p[12 + 3], 0);
}

TEST(room_people, a_lamp_flickers_within_its_light_and_a_script_turns_it_off) {
    room::lamp lamp{{"fire", 0, 0, {255, 255, 255}, 100, 100, 40}};
    int least = 256, most = 0;
    for (int tick = 0; tick < 2000; ++tick) {
        const int now = room::brightness(lamp, tick);
        least = std::min(least, now), most = std::max(most, now);
        EXPECT_LE(std::abs(now - room::brightness(lamp, tick + 1)), 24);
    }
    EXPECT_GE(least, 256 * 60 / 100);
    EXPECT_LT(least, 200);
    EXPECT_GT(most, 230);
    EXPECT_LE(most, 256);
    EXPECT_GE(room::brightness(lamp, std::numeric_limits<std::int64_t>::max() - 5), 150);
    lamp.level = 0;
    EXPECT_EQ(room::brightness(lamp, 7), 0);
    lamp.level = 50, lamp.record.flicker = 0;
    EXPECT_EQ(room::brightness(lamp, 7), 128);
}

TEST(room_people, those_near_a_lamp_are_drawn_in_its_light_and_as_they_were_when_it_is_out) {
    const std::string lamps =
        R"(, "lamps": [{"id": "red", "at": [20, 50], "colour": [255, 0, 0], "reach": 40}])";
    people_room room(R"("actors": [{"id": "near", "costume": "a", "at": [20, 60]},
                                   {"id": "far", "costume": "a", "at": [80, 60]},
                                   {"id": "never", "costume": "a", "at": [36, 60], "light": 0}])" +
                     lamps);
    for (const int k : {1, 2}) {
        const auto at = room.drawn(k);
        EXPECT_EQ(at(20, 55)[0], 255);
        EXPECT_LT(at(20, 55)[2], 200);
        EXPECT_EQ(at(80, 55), white);
        EXPECT_EQ(at(36, 55), white);
        EXPECT_EQ(at(20, 40), bare); // (the room is not lit, its people are)
    }
    auto& d = room.screen->room();
    EXPECT_FALSE(d.turn_lamp("blue", 0));
    EXPECT_TRUE(d.turn_lamp("red", 0));
    EXPECT_EQ(room.drawn()(20, 55), white);
    EXPECT_TRUE(d.turn_lamp("red", 100));
    *room.choice = settings::lights_choice::off;
    EXPECT_EQ(room.drawn()(20, 55), white);
}

TEST(room_people, a_palette_costume_is_dyed_and_then_lit) {
    content::image picture;
    picture.width = 3, picture.height = 1;
    picture.pixels = {0, 1, 2};
    content::palette colours{};
    colours.colors[1] = {200, 200, 200}, colours.colors[2] = {10, 200, 10};
    auto dye = screens::sprite_dye::none();
    dye.table[1] = 2;
    screens::sprite_light light;
    light.keep = {256, 128, 256};
    const auto made = screens::lit(picture, light, colours, &dye);
    EXPECT_EQ(made.pixels[3], 0);
    EXPECT_EQ((std::vector<std::uint8_t>(made.pixels.begin() + 4, made.pixels.end())),
              (std::vector<std::uint8_t>{10, 100, 10, 255, 10, 100, 10, 255}));
    // (Kept from one drawing to the next, and made again in other light.)
    screens::sprite_pictures kept;
    const auto* const first = &kept.lit_of(picture, light, colours, &dye);
    EXPECT_EQ(first, &kept.lit_of(picture, light, colours, &dye));
    EXPECT_NE(first->pixels, kept.lit_of(picture, light, colours).pixels);
    light.keep[1] = 64;
    EXPECT_EQ(kept.lit_of(picture, light, colours, &dye).pixels[5], 50);
}

TEST(room_people, the_set_file_reads_lamps_and_refuses_what_is_wrong_with_them) {
    const auto read = [](const std::string& lamps, int format = 6) {
        return room::read_set(R"({"format": )" + std::to_string(format) + R"(, "lamps": )" + lamps +
                                  "}",
                              "rooms/test.json");
    };
    const auto good = read(R"([{"id": "red", "at": [3, 4], "colour": [255, 60, 40], "reach": 90,
                               "strength": 80, "flicker": 20}])");
    ASSERT_TRUE(good) << good.error().message;
    const auto& lamp = good->lamps.at(0);
    EXPECT_EQ(lamp.colour, (std::array<std::uint8_t, 3>{255, 60, 40}));
    EXPECT_EQ((std::array{lamp.x, lamp.y, lamp.reach, lamp.strength, lamp.flicker}),
              (std::array{3, 4, 90, 80, 20}));
    const std::string whole = R"({"id": "a", "at": [0, 0], "colour": [1, 2, 3], "reach": 9)";
    EXPECT_TRUE(read("[" + whole + "}]"));
    EXPECT_FALSE(read("[" + whole + "}]", 5));
    for (const std::string& wrong :
         {std::string("{}"), std::string("[3]"), "[" + whole + "}, " + whole + "}]",
          "[" + whole + R"(, "strength": 201}])", "[" + whole + R"(, "flicker": 101}])",
          "[" + whole + R"(, "glow": 1}])",
          std::string(R"([{"at": [0, 0], "colour": [1, 2, 3], "reach": 9}])"),
          std::string(R"([{"id": "a", "colour": [1, 2, 3], "reach": 9}])"),
          std::string(R"([{"id": "a", "at": [0, 0], "colour": [1, 2, 256], "reach": 9}])"),
          std::string(R"([{"id": "a", "at": [0, 0], "colour": "red", "reach": 9}])"),
          std::string(R"([{"id": "a", "at": [0, 0], "colour": [1, 2, 3], "reach": 0}])")})
        EXPECT_FALSE(read(wrong)) << wrong;
}
