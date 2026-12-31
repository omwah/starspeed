// Rooms over a backdrop in full colour: every pixel shown as it is in the picture, at one and
// several pixels to a unit, with an actor, a walk-behind, half-clear pixels and particles over it;
// photo mode's picture; the nearest entries where a game is drawn in 256 colours; and a room of
// the example pack in full colour, played as the launcher plays it.
#include "formats/modern/png.h"
#include "full_colour_room.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "games/wide/pack/pack_game.h"
#include "games/wide/room/full_colour.h"
#include "render/indexed_renderer.h"
#include "render/two_plane_renderer.h"
#include "temp_root.h"
#include "vfs/vfs.h"
#include "wide/formats/png_read.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <random>
#include <span>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;
using namespace starspeed::test_rooms;
namespace fs = std::filesystem;

std::array<std::uint8_t, 3> shown(const content::image& p, int x, int y) {
    const auto* at = &p.pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(p.width) +
                                static_cast<std::size_t>(x)) *
                               4];
    return {at[0], at[1], at[2]};
}

/// How many pixels of `p`, drawn `k` pixels to a unit, are not the room's without particles.
int wrong_pixels(const content::image& p, int k) {
    EXPECT_EQ(p.width, room_w * k);
    EXPECT_EQ(p.height, room_h * k);
    EXPECT_EQ(p.format, content::pixel_format::rgba8);
    int wrong = 0;
    for (int y = 0; y < p.height; ++y)
        for (int x = 0; x < p.width; ++x)
            wrong += shown(p, x, y) != room_colour_at(x / k, y / k);
    return wrong;
}

} // namespace

TEST(room_full_colour, every_pixel_is_the_pictures_own_with_an_actor_and_a_walk_behind_over_it) {
    for (const int k : {1, 2, 3}) {
        SCOPED_TRACE(k);
        full_colour_room room(k);
        render::two_plane_renderer r(k, room_space);
        room.draw(r, 3);
        EXPECT_EQ(wrong_pixels(r.screen_image(), k), 0);
        // (A frame later the half-clear pixels are as they were, not laid on themselves again.)
        room.draw(r, 1);
        EXPECT_EQ(wrong_pixels(r.screen_image(), k), 0);
    }
}

TEST(room_full_colour, a_walk_behind_past_the_pictures_edges_is_cut_to_the_picture) {
    // Each leaves the picture by one side or more, with whole rows beside it: a run that ends left
    // of the picture must not be taken for a long one (AddressSanitizer sees what is written).
    full_colour_room room(
        1, false, false, true, full_backdrop(),
        R"(, {"poly": [[-900, 0], [-800, 0], [40, 64], [-900, 64]], "baseline": 50},
                             {"poly": [[900, 0], [1000, 0], [1000, 64], [90, 64]], "baseline": 50},
                             {"poly": [[-50, -900], [20, -900], [20, 900], [-50, 900]], "baseline": 50},
                             {"poly": [[-90, 10], [-80, 10], [-80, 30], [-90, 30]], "baseline": 50})");
    render::two_plane_renderer r(1, room_space);
    room.draw(r);
    EXPECT_EQ(wrong_pixels(r.screen_image(), 1), 0);
}

TEST(room_full_colour, without_the_games_palette_the_first_sprites_is_taken) {
    full_colour_room room(1, false, false, false);
    render::two_plane_renderer r(1, room_space);
    room.draw(r);
    EXPECT_EQ(shown(r.screen_image(), 45, 30), (std::array<std::uint8_t, 3>{200, 0, 200}));
    EXPECT_EQ(shown(r.screen_image(), 60, 30), room_colour_at(60, 30));
}

TEST(room_full_colour, the_entries_the_game_states_nothing_of_are_the_first_sprites) {
    // (A pack whose colours file names some entries, with no palette picture behind its menus.)
    full_colour_room room(1, false, false, true, full_backdrop(), {}, std::bitset<256>().set(5));
    render::two_plane_renderer r(1, room_space);
    room.draw(r);
    EXPECT_EQ(shown(r.screen_image(), 45, 30), (std::array<std::uint8_t, 3>{200, 0, 200}));
    EXPECT_EQ(shown(r.screen_image(), 60, room_h - 2), room_colour_at(60, room_h - 2))
        << "the room's colour is the game's";
}

TEST(room_full_colour, particles_are_blended_over_it) {
    for (const bool card : {false, true}) {
        SCOPED_TRACE(card);
        full_colour_room room(2, card, true);
        render::two_plane_renderer r(2, room_space);
        r.set_layers_kept(card);
        room.draw(r, 60);
        EXPECT_GT(room.screen->particles_drawn(), 3u);
        const auto picture = r.screen_image();
        const int changed = wrong_pixels(picture, 2);
        EXPECT_GT(changed, 50);
        EXPECT_LT(changed, picture.width * picture.height / 2) << "the rest is the room's";
    }
}

TEST(room_full_colour, a_game_of_256_colours_shows_the_nearest_ones) {
    auto backdrop = full_backdrop();
    full_colour_room room(1, false, false, true, backdrop);
    render::indexed_renderer r(room_space);
    room.draw(r);
    const auto& picture = r.screen_image();
    ASSERT_EQ(picture.format, content::pixel_format::indexed8);
    const auto entry = [&](int x, int y) {
        return picture.pixels[static_cast<std::size_t>(y * room_w + x)];
    };
    EXPECT_EQ(entry(45, 30), 7);
    EXPECT_EQ(entry(60, room_h - 1), 5) << "clear";
    EXPECT_EQ(entry(2, 2), 5) << "less than half opaque";
    for (const auto& [x, y] : {std::pair{60, 30}, {90, 10}, {20, 50}}) {
        const auto c = backdrop_at(x, y);
        EXPECT_EQ(entry(x, y), render::nearest_entry(*picture.pal, {c[0], c[1], c[2]}));
    }
}

TEST(room_full_colour, renderers_of_both_kinds_draw_the_room_in_turn) {
    // (As photo mode does in a game of 256 colours, whichever comes first.)
    for (const bool full_first : {true, false}) {
        SCOPED_TRACE(full_first);
        full_colour_room alone(1), room(1);
        render::indexed_renderer only(room_space), entries(room_space);
        alone.draw(only);
        render::two_plane_renderer full(1, room_space);
        if (full_first)
            room.draw(full);
        for (int turn = 0; turn < 2; ++turn) {
            room.draw(entries);
            EXPECT_EQ(entries.screen_image().pixels, only.screen_image().pixels) << turn;
            room.draw(full);
            EXPECT_EQ(wrong_pixels(full.screen_image(), 1), 0) << turn;
        }
    }
}

TEST(room_full_colour, photo_mode_shows_the_room_in_a_game_of_256_colours) {
    full_colour_room room(1);
    render::indexed_renderer r(room_space);
    room.keys.set("flight.cinematic_next", {"key:f2"});
    room.draw(r, 2);
    const auto before = r.screen_image().pixels;
    input::input_event f2;
    f2.code = "key:f2", f2.pressed = true;
    room.in.handle(f2);
    room.draw(r, 1);
    ASSERT_TRUE(room.screen->photo_mode());
    const auto& after = r.screen_image();
    // (The banner with the mode's name lies over a part of it.)
    std::size_t same = 0;
    for (std::size_t i = 0; i < before.size(); ++i)
        same += after.pixels[i] == before[i];
    EXPECT_GT(same, before.size() / 2);
}

TEST(room_full_colour, the_nearest_entries_found_quickly_are_the_ones_found_one_by_one) {
    std::mt19937 rng(3);
    const auto any = [&] { return static_cast<std::uint8_t>(rng() & 0xFF); };
    for (int round = 0; round < 6; ++round) {
        content::palette pal{};
        // (Spread out, gathered in a corner, and with colours given twice.)
        for (std::size_t i = 0; i < 256; ++i)
            pal.colors[i] = round % 3 == 0   ? content::rgb{any(), any(), any()}
                            : round % 3 == 1 ? content::rgb{static_cast<std::uint8_t>(any() / 8),
                                                            static_cast<std::uint8_t>(any() / 8), 9}
                                             : pal.colors[i / 2];
        if (round % 3 == 2)
            pal.colors[200] = pal.colors[7] = {any(), any(), any()};
        room::nearest_entries near(pal);
        for (int n = 0; n < 20000; ++n) {
            const content::rgb c{any(), any(), any()};
            ASSERT_EQ(near.of(c.r, c.g, c.b), render::nearest_entry(pal, c))
                << round << ": " << int{c.r} << " " << int{c.g} << " " << int{c.b};
        }
    }
}

TEST(room_full_colour, half_clear_pixels_are_laid_on_the_rooms_colour_and_clear_ones_stay) {
    content::image p{3, 1, content::pixel_format::rgba8, {}, {}};
    p.pixels = {100, 200, 0, 0, 100, 200, 0, 128, 100, 200, 0, 255};
    room::lay_on(p, {0, 0, 100});
    EXPECT_EQ(p.pixels,
              (std::vector<std::uint8_t>{100, 200, 0, 0, 50, 100, 50, 255, 100, 200, 0, 255}));
}

TEST(room_full_colour, a_picture_in_full_colour_is_drawn_as_it_is_blended_pixel_by_pixel) {
    // (The fast way of whole pictures against each pixel drawn as a picture of its own, over a
    // drawn page and a kept layer, cut by the page and by a view.)
    std::mt19937 rng(7);
    const auto in = [&](int low, int high) {
        return std::uniform_int_distribution<int>(low, high)(rng);
    };
    for (int round = 0; round < 60; ++round) {
        SCOPED_TRACE(round);
        const int k = in(1, 3);
        core::layout_space space;
        space.width = 40, space.height = 30;
        render::two_plane_renderer a(k, space), b(k, space);
        content::image picture{in(1, 50), in(1, 40), content::pixel_format::rgba8, {}, {}};
        for (int n = 0; n < picture.width * picture.height; ++n)
            for (const int c :
                 {in(0, 255), in(0, 255), in(0, 255),
                  std::array{0, 255, 255, in(1, 254)}[static_cast<std::size_t>(in(0, 3))]})
                picture.pixels.push_back(static_cast<std::uint8_t>(c));
        render::view v;
        v.origin_x = in(-5, 10), v.origin_y = in(-5, 10);
        if (in(0, 1))
            v.max_x = in(5, 30), v.max_y = in(5, 30);
        const int x = in(-10, 20), y = in(-10, 20);
        for (auto* r : {&a, &b}) {
            r->set_palette(0, room_palette().colors);
            r->clear(0, 5);
            r->fill_rect({}, {7}, {3, 3, 20, 10});
            if (round % 2 == 0)
                continue;
            r->set_layers_kept(true);
            render::mesh_layer layer;
            layer.start(40 * k, 30 * k);
            r->place_layer({}, 0, 0, 40, 30, layer);
        }
        a.draw_sprite(v, x, y, picture);
        for (int py = 0; py < picture.height; ++py)
            for (int px = 0; px < picture.width; ++px) {
                content::image one{1, 1, content::pixel_format::rgba8, {}, {}};
                const auto from = picture.pixels.begin() + (py * picture.width + px) * 4;
                one.pixels.assign(from, from + 4);
                b.draw_sprite(v, x + px, y + py, one);
            }
        EXPECT_EQ(a.screen_image().pixels, b.screen_image().pixels);
    }
}

namespace {

/// The example pack small-trade in a folder of its own; with `full`, the store room's backdrop put
/// in full colour (`painted`), in colours on no palette of the pack's.
fs::path rooms_pack(const std::string& name, bool full, bool truecolour, content::image& painted) {
    const fs::path source = STARSPEED_SOURCE_DIR;
    const fs::path pack = test_files::temp_root() / name;
    fs::remove_all(pack);
    fs::copy(source / "packs/examples/small-trade", pack, fs::copy_options::recursive);
    const auto file = pack / "pictures/store_room.png";
    const auto text_of = [](const fs::path& path) {
        std::ifstream in(path, std::ios::binary);
        return std::string{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    };
    const auto bytes = text_of(file);
    const auto read = formats::decode_png(std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()));
    EXPECT_TRUE(read && read->pal);
    painted = {read->width, read->height, content::pixel_format::rgba8, {}, {}};
    for (std::size_t i = 0; i < read->pixels.size(); ++i) {
        const auto c = read->pal->colors[read->pixels[i]];
        painted.pixels.insert(painted.pixels.end(),
                              {c.r, c.g, static_cast<std::uint8_t>(c.b ^ (i & 7)), 255});
    }
    if (full) {
        const auto made = formats::encode_png(painted);
        EXPECT_TRUE(made);
        std::ofstream(file, std::ios::binary)
            .write(reinterpret_cast<const char*>(made->data()),
                   static_cast<std::streamsize>(made->size()));
    }
    if (!truecolour) {
        auto toml = text_of(pack / "game.toml");
        const std::string says = "truecolour = true";
        const auto at = toml.find(says);
        EXPECT_NE(at, std::string::npos);
        toml.replace(at, says.size(), "truecolour = false");
        std::ofstream(pack / "game.toml", std::ios::binary) << toml;
    }
    return pack;
}

/// The picture of the pack's room `room`, entered (none: of the page the game begins on), in red,
/// green, blue and alpha.
content::image played(const fs::path& pack, const std::string& room) {
    long_ebb_tests::long_ebb_run run(test_files::temp_root() / "room_full_colour", pack.string());
    EXPECT_TRUE(run.start());
    if (!room.empty()) {
        std::string why;
        auto made = run.game->make_room(room, "{}", why);
        EXPECT_NE(made, nullptr) << why;
        run.session->screens().push(std::move(made));
    }
    games::headless_run walk(*run.session, [&run] { return run.game->state_hash(); });
    walk.run_ticks(5);
    auto picture = run.session->draw(0);
    if (picture.format == content::pixel_format::rgba8)
        return picture;
    content::image out{picture.width, picture.height, content::pixel_format::rgba8, {}, {}};
    for (const auto entry : picture.pixels) {
        const auto c = picture.pal->colors[entry];
        out.pixels.insert(out.pixels.end(), {c.r, c.g, c.b, 255});
    }
    return out;
}

} // namespace

TEST(room_full_colour, a_game_of_256_colours_shows_it_and_all_else_as_before) {
    content::image painted;
    const auto before = rooms_pack("full_colour_before", false, false, painted);
    const auto after = rooms_pack("full_colour_after", true, false, painted);
    const auto room = played(after, "store_room");
    ASSERT_EQ(room.width, painted.width) << "a pixel to a unit, as the game's other pictures";
    ASSERT_EQ(room.height, painted.height);
    std::size_t same = 0;
    for (int y = 0; y < room.height; ++y)
        for (int x = 0; x < room.width; ++x)
            same += shown(room, x, y) == shown(painted, x, y);
    EXPECT_GT(same, room.pixels.size() / 4 * 9 / 10);
    // (The other room, on the palette, and the page the game begins on.)
    for (const std::string other : {"lamp_wheel", ""}) {
        const auto was = played(before, other), is = played(after, other);
        EXPECT_EQ(was.width, is.width) << other;
        EXPECT_EQ(was.pixels, is.pixels) << other;
    }
}

TEST(room_full_colour, only_a_backdrop_in_full_colour_changes_what_a_game_is_drawn_with) {
    content::image painted;
    const auto has = [&](const fs::path& pack) {
        vfs::vfs files;
        files.mount("pack", std::move(*vfs::directory_source::open(pack.string())));
        return pack::has_full_colour_room(files);
    };
    const auto plain = rooms_pack("full_colour_none", false, false, painted);
    // (A picture in full colour that no room is over is not one.)
    fs::create_directories(plain / "pictures/other");
    const auto file = formats::encode_png(painted);
    ASSERT_TRUE(file);
    const auto put = [&](const fs::path& path) {
        std::ofstream(path, std::ios::binary)
            .write(reinterpret_cast<const char*>(file->data()),
                   static_cast<std::streamsize>(file->size()));
    };
    put(plain / "pictures/unused.png");
    EXPECT_FALSE(has(plain));
    // (One that may stand in for a room's backdrop is.)
    fs::create_directories(plain / "content");
    std::ofstream(plain / "content/stand_ins.json")
        << R"({"pictures": {"store_room": {"var": "late", "of": ["store_room", "unused"]}}})";
    EXPECT_TRUE(has(plain));
    EXPECT_TRUE(has(rooms_pack("full_colour_one", true, false, painted)));
}

TEST(room_full_colour, the_example_packs_room_shows_it_as_the_launcher_plays_it) {
    // The chandlery of small-rooms, whose backdrop the room import drew in full colour.
    const fs::path pack = fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-rooms";
    std::ifstream in(pack / "pictures/chandlery.png", std::ios::binary);
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(in),
                                          std::istreambuf_iterator<char>()};
    const auto read = formats::decode_png(bytes);
    ASSERT_TRUE(read) << read.error().message;
    ASSERT_EQ(read->format, content::pixel_format::rgba8);
    const content::image& full = *read;
    const auto picture = played(pack, "chandlery");
    ASSERT_EQ(picture.format, content::pixel_format::rgba8);
    const int k = picture.width / full.width;
    ASSERT_EQ(picture.height, full.height * k);
    // (The people, the things with sprites and the line at the foot lie over the rest.)
    std::size_t same = 0;
    for (int y = 0; y < picture.height; ++y)
        for (int x = 0; x < picture.width; ++x)
            same += shown(picture, x, y) == shown(full, x / k, y / k);
    const auto all = picture.pixels.size() / 4;
    EXPECT_GT(same, all * 9 / 10) << same << " of " << all;
    // (And a strip of the bare floor, which nothing stands on, is the picture's own.)
    for (int x = 960; x < 1040; ++x)
        EXPECT_EQ(shown(picture, x * k, 640 * k), shown(full, x, 640)) << x;
}
