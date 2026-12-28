// How the star map in three dimensions looks (content/star_map.json): what the file may say and how
// a fault is told, the pictures of its shapes, a system's automatic colour, its lines and grid, and
// the rules' warnings, dimming and tide on it.
#include "core/json_fault.h"
#include "games/common/screens/star_map_dots.h"
#include "games/wide/supply/lighting_json.h"
#include "games/wide/supply/star_map_json.h"
#include "render/indexed_renderer.h"
#include "render/two_plane_renderer.h"
#include "unit/chart_rig.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;
using content::rgb;
using screens::chart_layout;
using supply::star_map_look;
namespace star_map = screens::star_map;

namespace {

star_map_look look_of(const std::string& text) {
    auto read = supply::read_star_map_json(text, "content/star_map.json");
    EXPECT_TRUE(read) << (read ? "" : read.error().message);
    return read ? *read : star_map_look{};
}

/// The colour of a pixel of an RGBA picture.
rgb at(const content::image& image, int x, int y) {
    const auto* c = &image.pixels[static_cast<std::size_t>(y * image.width + x) * 4];
    return {c[0], c[1], c[2]};
}
int alpha(const content::image& image, int x, int y) {
    return image.pixels[static_cast<std::size_t>(y * image.width + x) * 4 + 3];
}

/// The rig's chart as a star map with a look, drawn by itself at three pixels to a unit. The page
/// is black; the palette's entry 60 is a sun's red, 61 a holder's green, 0x74 a warning's yellow.
struct looked {
    test::chart_rig rig;
    std::unique_ptr<screens::starmap_screen> chart;
    std::function<void(chart_layout&)> change;
    render::two_plane_renderer r{3, {640, 360, core::layout_space::pixel_shape::square}};
    screens::chart_overlay overlay;
    content::font font = test::chart_font();

    explicit looked(const std::string& look, const std::function<void(chart_layout&)>& edit = {}) {
        std::erase(rig.systems, rig.systems[5]); // (one very far away)
        chart_layout l;
        l.space = {640, 360, core::layout_space::pixel_shape::square};
        l.view = {0, 0, 640, 360};
        l.centre = {320, 180};
        l.bar = {120, 340}, l.bar_width = 400;
        l.course_colour = 0x41, l.track_colour = 0x42, l.ship_box = 0x43, l.start_box = 0x43,
        l.chosen_box = 0x43, l.box_half = 6;
        l.map.emplace().picture = "map";
        l.map->tide = chart_layout::map_look::tide_look{0x30, 1, {}};
        l.mode = chart_layout::mode_kind::space;
        if (edit)
            edit(l);
        chart = rig.chart(l, true);
        chart->set_turning(false);
        screens::starmap_screen::map_assets map;
        auto picture = std::make_shared<content::image>();
        picture->width = 640, picture->height = 360;
        picture->pixels.assign(640 * 360, 0x10);
        auto& pal = picture->pal.emplace();
        pal.colors[60] = {220, 40, 30}, pal.colors[61] = {30, 200, 60};
        pal.colors[0x30] = {10, 60, 200}, pal.colors[0x74] = {240, 230, 20};
        map.picture = picture;
        if (!look.empty())
            map.space.look = std::make_shared<star_map_look>(look_of(look));
        map.space.sun_colours["home"] = 60;
        map.space.holder_colours = {0, 61, 0, 61};
        map.space.picture_of =
            [](const std::string& name) -> std::shared_ptr<const content::image> {
            if (name != "suns/blue")
                return nullptr;
            auto sun = std::make_shared<content::image>();
            sun->width = sun->height = 16, sun->format = content::pixel_format::rgba8;
            for (int i = 0; i < 256; ++i)
                sun->pixels.insert(sun->pixels.end(), {20, 30, 250, 255});
            return sun;
        };
        map.space.file_key = [deep = rig.world.get<star_system_info>(rig.systems[4]).index](
                                 int number) { return number == deep ? "deep" : ""; };
        map.space.one_leg = [this](entt::entity a, entt::entity b) {
            return a == rig.systems[0] && b == rig.systems[1];
        };
        chart->set_map(std::move(map));
        chart->set_overlay([this] { return overlay; });
        // (The course would lie over the chosen system's dot.)
        chart->select(rig.systems[0]);
    }
    const content::image& drawn() {
        input::input_state in(ui::default_bindings());
        const ui::theme colours;
        ui::screen_context ctx{r, in, font, colours};
        ctx.layout = {640, 360, core::layout_space::pixel_shape::square};
        r.begin_frame({640, 360, core::layout_space::pixel_shape::square});
        chart->draw(ctx);
        return r.screen_image();
    }
    /// The colour at the middle of a system's dot (or a little off it).
    rgb dot(std::size_t system, int off_x = 0, int off_y = 0) {
        const auto& image = drawn();
        const auto place = chart->shown_at(rig.systems[system]);
        return at(image, place->x * 3 + 1 + off_x, place->y * 3 + 1 + off_y);
    }
};

double apart(const rgb& a, const rgb& b) {
    return std::hypot(a.r - b.r, a.g - b.g, a.b - b.b);
}

} // namespace

// ------------------------------------------------------------------ the file

TEST(star_map_look, an_empty_file_is_the_usual_look) {
    const auto look = look_of("{}");
    EXPECT_FALSE(look.dots.form);
    EXPECT_EQ(look.lines.which, star_map_look::which_lines::none);
    EXPECT_FALSE(look.grid.show);
    EXPECT_EQ(look.turn.seconds, 40);
    EXPECT_EQ(look.turn.height_drawn, 100);
    EXPECT_TRUE(look.systems.empty());
}

TEST(star_map_look, each_key_is_read_and_systems_go_by_small_letters) {
    const auto look = look_of(R"({
        "dots": {"shape": "ring", "size": 10.5, "colours": "holder"},
        "lines": {"colour": [1, 2, 3], "width": 2, "list": [
            {"from": "Harbour", "to": "margin", "colour": [4, 5, 6], "dashed": true}]},
        "course": {"colour": [7, 8, 9], "width": 3}, "grid": {"uprights": false},
        "names": {"colour": [10, 11, 12], "chosen_colour": [13, 14, 15]},
        "turn": {"seconds": 60, "yaw": -30, "tilt": 45, "height_drawn": 250},
        "systems": {"Harbour": {"picture": "suns/harbour", "frame": "round",
                                "frame_colour": [16, 17, 18]}}})");
    EXPECT_EQ(look.dots.form, star_map_look::shape::ring);
    EXPECT_EQ(look.dots.size, 10.5);
    EXPECT_TRUE(look.dots.holder_first);
    EXPECT_EQ(look.lines.which, star_map_look::which_lines::listed) << "there is a list";
    ASSERT_EQ(look.lines.list.size(), 1u);
    EXPECT_EQ(look.lines.list[0].from, "harbour");
    EXPECT_EQ(look.lines.list[0].colour, (rgb{4, 5, 6}));
    EXPECT_EQ(look.lines.list[0].dashed, true);
    EXPECT_EQ(look.course.width, 3);
    EXPECT_TRUE(look.grid.show);
    EXPECT_FALSE(look.grid.uprights);
    EXPECT_EQ(look.names.chosen_colour, (rgb{13, 14, 15}));
    EXPECT_EQ(look.turn.yaw, -30);
    const auto* harbour = look.of("harbour");
    ASSERT_TRUE(harbour);
    EXPECT_EQ(harbour->framed, star_map_look::frame::round);
    EXPECT_EQ(harbour->frame_colour, (rgb{16, 17, 18}));
}

TEST(star_map_look, the_room_the_dust_the_depth_and_the_shape_of_the_grid_are_read) {
    const auto look = look_of(R"({"dots": {"depth": 2}, "dust": {"count": 90, "colour": [1, 2, 3]},
        "grid": {"shape": "ring", "level": "middle"},
        "turn": {"room": {"sides": 40, "above": 36, "below": 20}}})");
    EXPECT_EQ(look.dots.depth, 2);
    EXPECT_EQ(look.dust.count, 90);
    EXPECT_EQ(look.dust.colour, (rgb{1, 2, 3}));
    EXPECT_EQ(look.grid.form, star_map_look::grid_look::shape::ring);
    EXPECT_TRUE(look.grid.middle);
    ASSERT_TRUE(look.turn.room);
    EXPECT_EQ(look.turn.room->above, 36);
    const auto usual = look_of(R"({"grid": {}})");
    EXPECT_EQ(usual.dots.depth, 1);
    EXPECT_EQ(usual.dust.count, 0);
    EXPECT_EQ(usual.grid.form, star_map_look::grid_look::shape::squares);
    EXPECT_FALSE(usual.grid.middle || usual.turn.room);
    EXPECT_EQ(look_of(R"({"dust": {}})").dust.count, 150);
}

TEST(star_map_look, a_ring_a_disc_and_dust_are_drawn_and_only_where_asked) {
    const auto lit = [](const std::string& text) {
        looked s(text);
        const auto& image = s.drawn();
        int n = 0;
        for (int y = 0; y < image.height; ++y)
            for (int x = 0; x < image.width; ++x) {
                const auto c = at(image, x, y);
                n += c.g > 40 && c.r < c.g / 2 && c.b > c.g * 3 / 4;
            }
        return n;
    };
    const int none = lit("{}");
    const int ring = lit(R"({"grid": {"shape": "ring", "colour": [0, 250, 250]}})"),
              disc = lit(R"({"grid": {"shape": "disc", "colour": [0, 250, 250]}})");
    EXPECT_GT(ring, none + 200);
    EXPECT_GT(disc, ring);
    EXPECT_GT(lit(R"({"dust": {"count": 200, "colour": [0, 250, 250]}})"), none + 100);
}

TEST(star_map_look, a_fault_is_told_with_its_place_and_what_is_accepted) {
    const auto told = [](const std::string& text, const std::string& part) {
        const auto read = supply::read_star_map_json(text, "content/star_map.json");
        ASSERT_FALSE(read) << text;
        EXPECT_NE(read.error().message.find("content/star_map.json: " + part), std::string::npos)
            << read.error().message;
    };
    told("[", "The file is not JSON");
    told("[]", "The file must hold an object");
    told(R"({"dot": {}})", "The key 'dot' is not known here. The keys are 'dots', 'lines'");
    told(R"({"dots": {"shape": "blob"}})", "'dots.shape': The value \"blob\" is not accepted.");
    told(R"({"dots": {"shape": "picture"}})", "'dots': The shape \"picture\" needs");
    told(R"({"dots": {"size": 0}})", "'dots.size': The value 0 is not accepted. Give how wide the "
                                     "dot is, in the chart's units, a number from 1 to 128, for "
                                     "example 10.");
    told(R"({"grid": {"colour": [1, 2, 256]}})", "'grid.colour': The value [1,2,256]");
    told(R"({"grid": {"colour": [1, 2]}})", "'grid.colour'");
    told(R"({"lines": {"list": [{"from": "a"}]}})", "'lines.list[0]': A line needs 'from'");
    told(R"({"lines": {"list": [{"from": "a", "to": "A"}]}})",
         "'lines.list[0]': The line begins and ends at the same system, 'a'.");
    told(R"({"lines": {"width": 0.1}})", "'lines.width': The value 0.1 is not accepted. Give how "
                                         "wide the line is, in the chart's units, a number from "
                                         "0.25 to 32");
    told(R"({"turn": {"tilt": 95}})", "'turn.tilt'");
    told(R"({"turn": {"room": {"sides": -1}}})", "'turn.room.sides': The value -1");
    told(R"({"grid": {"shape": "net"}})", "'grid.shape': The value \"net\" is not accepted.");
    told(R"({"grid": {"level": 3}})", "'grid.level'");
    told(R"({"dots": {"depth": 0.5}})", "'dots.depth'");
    told(R"({"dust": {"count": 5000}})", "'dust.count'");
    told(R"({"dust": {"count": 2.5}})",
         "'dust.count': The value 2.5 is not accepted. Give about how many small lights are seen "
         "behind the map, a whole number from 0 to 1000, for example 150.");
    told(R"({"systems": {"a": {"picture": "../x"}}})", "'systems.a.picture'");
    told(R"({"systems": {"a": {"frame": "round"}}})", "'systems.a': 'frame' and 'frame_colour'");
    told(R"({"systems": {"a": {}, "A": {}}})", "'systems.a': The system is given twice.");
}

TEST(star_map_look, a_refused_value_is_told_in_a_few_words_however_deep_or_long) {
    const std::string deep = std::string(200000, '[') + std::string(200000, ']');
    for (const auto& text :
         {"{\"dots\": {\"size\": " + deep + "}}", "{\"dots\": " + deep + "}",
          "{\"dots\": {\"picture\": " + deep + "}}", "{\"systems\": {\"a\": " + deep + "}}"}) {
        const auto read = supply::read_star_map_json(text, "content/star_map.json");
        ASSERT_FALSE(read);
        EXPECT_NE(read.error().message.find("The value (a list of 1 value) is not accepted."),
                  std::string::npos);
        EXPECT_LT(read.error().message.size(), 400u);
    }
    const auto lighting =
        supply::read_lighting_json("{\"sun\": " + deep + "}", "content/lighting.json");
    ASSERT_FALSE(lighting);
    EXPECT_LT(lighting.error().message.size(), 400u);
    using nlohmann::json;
    EXPECT_EQ(core::json_told(json(std::string(39, 'a') + "\xC3\xA9 and more")),
              "\"" + std::string(39, 'a') + "...\"");
    EXPECT_EQ(core::json_told(json{{"a", 1}, {"b", 2}}), "(an object of 2 keys)");
    EXPECT_EQ(core::json_told(json{1, "b", nullptr}), "[1,\"b\",null]");
    EXPECT_EQ(core::json_told(json(-2.5)), "-2.5");
}

// ------------------------------------------------------------------ the pictures

TEST(star_map_dots, a_dot_is_made_once_for_all_that_look_alike_and_dimmed_when_asked) {
    using shape = star_map_look::shape;
    star_map::dot_store store;
    content::palette pal;
    int asked = 0;
    const star_map::dot_store::picture_source source = [&](const std::string& name) {
        ++asked;
        auto image = std::make_shared<content::image>();
        image->width = image->height = 4;
        image->pixels.assign(16, 7);
        return name == "sun" ? image : nullptr;
    };
    const auto sun = store.of({shape::picture, {}, "sun", true, {}}, pal, source);
    ASSERT_TRUE(sun);
    EXPECT_EQ(store.of({shape::picture, {}, "sun", true, {}}, pal, source), sun);
    EXPECT_EQ(asked, 1);
    EXPECT_NE(store.of({shape::picture, {}, "sun", false, {}}, pal, source), sun);
    EXPECT_FALSE(store.of({shape::picture, {}, "none", false, {}}, pal, source));
    EXPECT_FALSE(store.of({shape::picture, {}, "none", false, {}}, pal, source));
    EXPECT_EQ(asked, 3) << "a picture that is not there is looked for once";
    const auto ball = store.of({shape::ball, {200, 100, 50}, {}, false, {}}, pal, source);
    EXPECT_NE(store.of({shape::ball, {200, 100, 51}, {}, false, {}}, pal, source), ball);
    EXPECT_EQ(ball->dim(), ball->dim());
    EXPECT_NE(ball->dim(), ball->shown());
    pal.colors[7] = {9, 9, 9};
    EXPECT_NE(store.of({shape::picture, {}, "sun", true, {}}, pal, source), sun);
}

TEST(star_map_dots, a_ball_is_light_above_on_the_left_dark_below_and_clear_about_it) {
    const auto ball = star_map::dot_picture(star_map_look::shape::ball, {200, 120, 40});
    ASSERT_TRUE(ball.valid());
    const int m = ball.width / 2, q = ball.width / 4;
    const auto lit = at(ball, m - q, m - q), shade = at(ball, m + q, m + q);
    EXPECT_GT(lit.r + lit.g + lit.b, 2 * (shade.r + shade.g + shade.b));
    EXPECT_EQ(alpha(ball, 0, 0), 0);
    EXPECT_EQ(alpha(ball, m, m), 255);
    const auto ring = star_map::dot_picture(star_map_look::shape::ring, {200, 120, 40});
    EXPECT_EQ(alpha(ring, m, m), 0);
    EXPECT_EQ(alpha(ring, 4, m), 255);
    const auto star = star_map::dot_picture(star_map_look::shape::star, {200, 120, 40});
    EXPECT_GT(alpha(star, 6, m), 0);
    EXPECT_EQ(alpha(star, q, q), 0);
}

TEST(star_map_dots, a_picture_is_cut_round_framed_and_made_no_larger_than_need_be) {
    content::image wide;
    wide.width = 800, wide.height = 400;
    wide.pixels.assign(800 * 400, 7); // (a palette picture)
    content::palette pal;
    pal.colors[7] = {90, 80, 70};
    const auto whole = star_map::framed_picture(wide, pal, false, std::nullopt);
    EXPECT_LE(whole.width, 192);
    EXPECT_EQ(whole.width, 2 * whole.height);
    EXPECT_EQ(at(whole, 0, 0), (rgb{90, 80, 70}));
    const auto round = star_map::framed_picture(wide, pal, true, rgb{1, 2, 3});
    EXPECT_EQ(round.width, round.height);
    EXPECT_EQ(alpha(round, 0, 0), 0);
    EXPECT_EQ(at(round, 3, round.height / 2), (rgb{1, 2, 3}));
    EXPECT_EQ(at(round, round.width / 2, round.height / 2), (rgb{90, 80, 70}));
    EXPECT_TRUE(star_map::framed_picture({}, pal, true, {}).pixels.empty());
}

TEST(smooth_picture, it_moves_by_parts_of_a_pixel_and_keeps_to_the_view) {
    const core::layout_space space{40, 40, core::layout_space::pixel_shape::square};
    render::two_plane_renderer r(2, space);
    content::image white;
    white.width = white.height = 8, white.format = content::pixel_format::rgba8;
    white.pixels.assign(8 * 8 * 4, 255);
    const auto ink = [&](double x) {
        r.clear(0, 0);
        r.smooth_picture({}, white, x, 20, 10, 10);
        double sum = 0, across = 0;
        const auto& image = r.screen_image();
        for (int y = 0; y < 80; ++y)
            for (int col = 0; col < 80; ++col)
                sum += at(image, col, y).r / 255.0, across += col * at(image, col, y).r / 255.0;
        EXPECT_NEAR(sum, 400, 12);
        return across / sum;
    };
    const double first = ink(20);
    EXPECT_NEAR(first, 40.5, .1) << "the middle of unit 20, at two pixels to a unit";
    EXPECT_NEAR(ink(20.25) - first, .5, .1);
    r.clear(0, 0);
    render::view v;
    v.origin_x = 10, v.origin_y = 10, v.max_x = 9, v.max_y = 9;
    r.smooth_picture(v, white, 9, 9, 30, 30);
    const auto& image = r.screen_image();
    for (int y = 0; y < 80; ++y)
        for (int x = 0; x < 80; ++x)
            ASSERT_EQ(at(image, x, y).r != 0, x >= 20 && x < 40 && y >= 20 && y < 40)
                << x << "," << y;
}

TEST(smooth_picture, in_palette_entries_the_nearest_is_drawn_and_never_the_clear_one) {
    render::indexed_renderer r;
    r.begin_frame({64, 40, core::layout_space::pixel_shape::square});
    std::vector<rgb> colours(256, rgb{255, 255, 255});
    colours[0] = {200, 0, 0}, colours[5] = {190, 10, 10};
    r.set_palette(0, colours);
    content::image red;
    red.width = red.height = 4, red.format = content::pixel_format::rgba8;
    for (int i = 0; i < 16; ++i)
        red.pixels.insert(red.pixels.end(), {200, 0, 0, 255});
    r.smooth_picture({}, red, 20, 20, 6, 6);
    EXPECT_EQ(std::ranges::count(r.screen_image().pixels, std::uint8_t{5}), 36);
    // The entries found are kept for the palette they are of.
    colours[5] = {255, 255, 255}, colours[9] = {190, 10, 10};
    r.set_palette(0, colours);
    r.smooth_picture({}, red, 20, 20, 6, 6);
    EXPECT_EQ(std::ranges::count(r.screen_image().pixels, std::uint8_t{9}), 36);
}

// ------------------------------------------------------------------ on the chart

TEST(star_map_look, an_automatic_colour_is_the_suns_then_the_holders_then_one_by_the_name) {
    // (HOME has a sun of a colour of its own and a holder, FAR a holder, DEEP nobody.)
    constexpr std::size_t home = 0, far = 3, deep = 4;
    const std::string flat = R"("shape": "dot", "size": 16)";
    looked sun("{\"dots\": {" + flat + "}}");
    // (The far ones are drawn fainter, over a black page: the hue tells.)
    const auto hue = [](const rgb& c, const rgb& wanted) {
        const double most = std::max({c.r, c.g, c.b, std::uint8_t{1}}),
                     of = std::max({wanted.r, wanted.g, wanted.b});
        return apart({static_cast<std::uint8_t>(c.r * of / most),
                      static_cast<std::uint8_t>(c.g * of / most),
                      static_cast<std::uint8_t>(c.b * of / most)},
                     wanted);
    };
    EXPECT_LT(hue(sun.dot(home, 8, 8), {220, 40, 30}), 12);
    EXPECT_LT(hue(sun.dot(far), {30, 200, 60}), 12);
    EXPECT_LT(hue(sun.dot(deep), star_map::colour_picked_for("deep")), 12);
    looked holder("{\"dots\": {\"colours\": \"holder\", " + flat + "}}");
    EXPECT_LT(hue(holder.dot(home, 8, 8), {30, 200, 60}), 12);
    looked by_hand("{\"dots\": {" + flat + R"(}, "systems": {"home": {"colour": [9, 9, 240]}}})");
    EXPECT_LT(hue(by_hand.dot(home, 8, 8), {9, 9, 240}), 12);
    // A system that changes hands changes its colour as the map stands open.
    auto& taken = sun.rig.world.get<star_system_info>(sun.rig.systems[far]);
    taken.species = 0;
    EXPECT_LT(hue(sun.dot(far), star_map::colour_picked_for("far")), 12);
}

TEST(star_map_look, a_suns_colour_is_that_of_its_dot_on_the_radar) {
    supply::cockpit_content cockpit;
    auto& scenery = cockpit.scenery;
    scenery.models.places["harbour"].sun_radar_colour = 7;
    scenery.models.places["margin"].sun_radar_colour = 8;
    scenery.models.places["slag"];
    scenery.sky.places["harbour"].sun.radar_colour = 75;
    scenery.sky.places["harbour"].has_sun = true;
    scenery.sky.places["lectern"].sun.radar_colour = 55; // (it has no sun)
    const std::map<std::string, int, std::less<>> wanted{{"harbour", 75}, {"margin", 8}};
    EXPECT_EQ(star_map::sun_colours_of(cockpit), wanted);
}

TEST(star_map_look, a_picture_is_shown_and_one_that_is_not_there_is_a_ball) {
    looked s(R"({"dots": {"size": 20}, "systems": {"far": {"picture": "suns/blue"},
                 "deep": {"picture": "suns/none", "colour": [200, 200, 0]}}})");
    const auto far = s.dot(3), deep = s.dot(4);
    EXPECT_GT(far.b, 3 * far.r);
    EXPECT_GT(deep.r, 3 * deep.b);
}

TEST(star_map_look, lines_are_drawn_as_the_list_says_and_near_ones_by_the_legs) {
    // (Counts the pixels of nearly the line's colour.)
    const auto count = [](looked& s, const rgb& colour) {
        const auto& image = s.drawn();
        int n = 0;
        for (int y = 0; y < image.height; ++y)
            for (int x = 0; x < image.width; ++x)
                n += apart(at(image, x, y), colour) < 25;
        return n;
    };
    const rgb pink{250, 0, 250}, plain{0, 250, 250};
    const std::string list = R"("list": [{"from": "north", "to": "DEEP", "colour": [250, 0, 250]},
                                         {"from": "north", "to": "gone"}])";
    const auto look = [&](const std::string& lines) {
        return R"({"dots": {"size": 2}, "lines": {"colour": [0, 250, 250], "width": 2, )" + lines +
               "}}";
    };
    looked listed(look(list)), none(look(R"("which": "none", )" + list)),
        near(look(R"("which": "near", )" + list)), dashed(look(R"("dashed": true, )" + list));
    const int whole = count(listed, pink);
    EXPECT_GT(whole, 500);
    EXPECT_EQ(count(listed, plain), 0);
    EXPECT_EQ(count(none, pink), 0);
    EXPECT_EQ(count(near, pink), whole);
    EXPECT_GT(count(near, plain), 100);
    EXPECT_NEAR(count(dashed, pink), whole / 2.0, whole * .12);
}

TEST(star_map_look, the_grid_lies_under_the_lowest_and_the_heights_are_drawn_as_the_look_says) {
    const auto lit = [](looked& s) {
        const auto& image = s.drawn();
        int n = 0;
        for (int y = 0; y < image.height; ++y)
            for (int x = 0; x < image.width; ++x) {
                const auto c = at(image, x, y);
                n += c.g > 60 && c.r < 20 && c.b < 20;
            }
        return n;
    };
    const std::string green = R"("colour": [0, 200, 0])";
    looked hidden("{\"grid\": {\"show\": false, " + green + "}}"),
        bare("{\"grid\": {\"uprights\": false, " + green + "}}"),
        whole("{\"grid\": {" + green + "}}");
    EXPECT_LT(lit(hidden), 50) << "(a green ball's own)";
    EXPECT_GT(lit(bare), 2000);
    EXPECT_GT(lit(whole), lit(bare) + 100);

    looked flat(R"({"turn": {"tilt": 10, "height_drawn": 0}})"),
        steep(R"({"turn": {"tilt": 10, "height_drawn": 300}})");
    const auto spread = [](looked& s) {
        // (HOME and MID, 80 apart in height.)
        return std::abs(s.chart->shown_at(s.rig.systems[0])->y -
                        s.chart->shown_at(s.rig.systems[6])->y);
    };
    EXPECT_GT(spread(steep), 3 * spread(flat));
    EXPECT_EQ(steep.chart->space_motion()->eye().tilt, 10);
}

TEST(star_map_look, a_dim_system_is_dark_and_a_warned_one_has_a_box_about_its_dot) {
    looked s(R"({"dots": {"shape": "dot", "size": 40}, "systems": {
                 "deep": {"colour": [250, 120, 20]}}})");
    const auto lit = s.dot(4);
    screens::chart_mark mark;
    mark.system = s.rig.systems[4], mark.dim = true;
    s.overlay.marks = {mark};
    const auto dim = s.dot(4);
    EXPECT_LT(dim.r + dim.g + dim.b, (lit.r + lit.g + lit.b) / 2);
    EXPECT_GT(dim.r, 0);
    // The ring is smaller than the dot: its box goes about the dot all the same.
    const auto yellow = [&] {
        const auto& image = s.drawn();
        const auto place = s.chart->shown_at(s.rig.systems[4]);
        int n = 0;
        for (int x = 0; x < image.width; ++x)
            n += apart(at(image, x, place->y * 3 + 1), {240, 230, 20}) < 60 &&
                 std::abs(x - place->x * 3) > 30;
        return n;
    };
    EXPECT_EQ(yellow(), 0);
    mark.dim = false, mark.ring = 4, mark.colour = 0x74;
    s.overlay.marks = {mark};
    EXPECT_GE(yellow(), 2);
}

TEST(star_map_signs, a_warning_is_written_whatever_lies_near_and_only_its_name_may_give_way) {
    // (Each name and each warning in a palette entry of its own: its pixels tell whether it is
    // there, and as many as when it is alone, that nothing lies over it.)
    constexpr int name_ink = 100, note_ink = 200;
    const auto font = test::chart_font();
    const auto pixels = [&](int height, int from, int to) {
        render::indexed_renderer r;
        r.begin_frame({320, 200, core::layout_space::pixel_shape::square});
        const star_map::window in{0, 0, 320, height, 160, height / 2.0, 1};
        star_map::picture p;
        p.names = true, p.name_y = -14;
        static const std::vector<std::string> names{"MARGIN", "HARBOUR", "SLAG", "ANVIL", "REACH"};
        for (int i = from; i < to; ++i) {
            star_map::system s;
            s.at = {i * .5, 0, 0};
            s.name = names[static_cast<std::size_t>(i)];
            s.name_colour = static_cast<render::color_index>(name_ink + i);
            s.note = "WARNING " + std::to_string(i);
            s.note_colour = static_cast<render::color_index>(note_ink + i);
            p.systems.push_back(std::move(s));
        }
        star_map::draw_signs(r, font, star_map::view(in, {{0, 0, 0}, 0, 30, 100}), p);
        std::array<int, 256> count{};
        for (const auto pixel : r.screen_image().pixels)
            ++count[pixel];
        return count;
    };
    const auto whole = [&](const std::array<int, 256>& all, int i, int ink) {
        const auto alone = pixels(200, i, i + 1)[static_cast<std::size_t>(ink + i)];
        EXPECT_GT(alone, 0);
        return all[static_cast<std::size_t>(ink + i)] == alone;
    };
    const auto two = pixels(200, 0, 2);
    for (int i = 0; i < 2; ++i)
        EXPECT_TRUE(whole(two, i, name_ink) && whole(two, i, note_ink)) << i;
    const auto five = pixels(200, 0, 5);
    for (int i = 0; i < 5; ++i)
        EXPECT_TRUE(whole(five, i, note_ink)) << i;
    // In a window with room for hardly any, every warning is written all the same.
    for (const int height : {40, 14}) {
        const auto crowd = pixels(height, 0, 5);
        for (int i = 0; i < 5; ++i)
            EXPECT_GT(crowd[static_cast<std::size_t>(note_ink + i)], 0) << height << " " << i;
    }
}

TEST(star_map_look, the_tide_dulls_the_systems_and_covers_neither_the_course_nor_the_boxes) {
    looked s(R"({"dots": {"shape": "dot", "size": 30, "colours": "sun"}})");
    const auto dry = s.dot(4);
    s.overlay.tide = 100;
    const rgb water{10, 60, 200};
    const auto wet = s.dot(4);
    EXPECT_GT(apart(wet, water), 20) << "the system shows through";
    EXPECT_LT(apart(wet, water), apart(dry, water) * .6) << "but dully";
    screens::chart_mark mark;
    mark.system = s.rig.systems[4], mark.ring = 30, mark.colour = 0x74;
    s.overlay.marks = {mark};
    const auto& image = s.drawn();
    int yellow = 0;
    for (int y = 0; y < image.height; ++y)
        for (int x = 0; x < image.width; ++x)
            yellow += apart(at(image, x, y), {240, 230, 20}) < 30;
    EXPECT_GT(yellow, 300);
    // The course to another system is drawn over the tide as strongly as without it.
    s.overlay.marks.clear();
    s.chart->select(s.rig.systems[1]);
    const auto course = [&] {
        const auto& now = s.drawn();
        const auto from = s.chart->shown_at(s.rig.systems[0]),
                   to = s.chart->shown_at(s.rig.systems[1]);
        return at(now, (from->x + to->x) * 3 / 2 + 1, (from->y + to->y) * 3 / 2 + 1);
    };
    const auto under = course();
    s.overlay.tide = 0;
    EXPECT_LT(apart(under, course()), 40);
    EXPECT_GT(apart(under, water), 60);
}

TEST(star_map_look, a_drowned_system_at_the_back_is_still_seen_through_the_tide) {
    looked s(R"({"dots": {"shape": "dot", "size": 40, "depth": 3},
                 "systems": {"deep": {"colour": [250, 250, 250]}}})");
    screens::chart_mark drowned;
    drowned.system = s.rig.systems[4], drowned.dim = true;
    s.overlay.marks = {drowned};
    const auto dry = s.dot(4);
    s.overlay.tide = 100;
    const rgb water{10, 60, 200};
    // (Its own dull colour, eight tenths as strong over the water's.)
    const auto wet = s.dot(4), own = star_map::dimmed({250, 250, 250});
    EXPECT_NEAR(wet.r, water.r + (own.r - water.r) * .8, 6);
    EXPECT_NEAR(wet.b, water.b + (own.b - water.b) * .8, 6);
    EXPECT_GT(apart(dry, water), 20);
}

TEST(star_map_look, a_system_that_lost_its_name_keeps_the_look_of_the_one_in_its_file) {
    looked s(R"({"dots": {"shape": "dot", "size": 40},
                 "systems": {"deep": {"colour": [250, 120, 20]}}})");
    const auto before = s.dot(4);
    s.rig.world.get<star_system_info>(s.rig.systems[4]).call("Gone");
    EXPECT_EQ(s.dot(4), before);
    EXPECT_LT(apart(before, {250, 120, 20}), 130);
}
