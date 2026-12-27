/// The software mesh painter shares a pass among threads: its pictures are those of one thread,
/// byte for byte, however many there are. And the sharing itself (`core::share_work`).

#include "core/work_pool.h"
#include "games/wide/present/surface_looks.h"
#include "render/pattern.h"
#include "unit/mesh_scenes.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;
using test::rgba_canvas;

namespace {

/// Puts the number of threads back to the machine's when the test ends.
struct thread_count {
    explicit thread_count(int n) { core::set_work_threads(n); }
    ~thread_count() { core::set_work_threads(0); }
};

/// `triangles` triangles of many colours and depths in a slab `across` units wide, each at most
/// `size` units a side, every seventh drawn twice in one place in two colours (a tie in depth).
present::mesh_model soup(int triangles, float across, float size, unsigned seed) {
    std::mt19937 random(seed);
    const auto in = [&](float lo, float hi) {
        return std::uniform_real_distribution<float>(lo, hi)(random);
    };
    present::mesh_model m;
    for (int part = 0; part < 5; ++part) {
        std::vector<std::array<float, 3>> corners;
        std::vector<std::uint32_t> indices;
        for (int t = 0; t < triangles / 5; ++t) {
            const float x = in(-across, across), y = in(-across, across), z = in(-60, 60);
            for (int n = 0; n < 3; ++n) {
                corners.push_back({x + in(-size, size), y + in(-size, size), z + in(-size, size)});
                indices.push_back(static_cast<std::uint32_t>(corners.size() - 1));
            }
            if (t % 7 == 0)
                for (int n = 0; n < 3; ++n)
                    indices.push_back(indices[indices.size() - 3]);
        }
        m.parts.push_back(test::solid(std::move(corners), std::move(indices),
                                      {in(0, 1), in(0, 1), in(0, 1), 1}));
    }
    present::bound_mesh(m);
    return m;
}

/// A square that is a lamp.
present::mesh_model lamp(float half, std::array<float, 4> colour) {
    auto m = test::square(half, colour);
    m.parts[0].lamp = true;
    present::bound_mesh(m);
    return m;
}

/// The models of the scene, and where each is drawn, in order.
struct scene {
    struct placed {
        std::size_t model;
        std::int16_t x, y, z;
    };
    std::vector<present::mesh_model> models;
    std::vector<placed> draws;
};

/// Much to draw over itself: large soups, lamps among them that glow over one another and over
/// what was drawn before, and are covered by what is drawn after, a ball, and a triangle reaching
/// past the eye.
scene crowded() {
    scene s;
    s.models.push_back(soup(80000, 400, 10, 1)); // (more than are kept at once)
    s.models.push_back(soup(600, 150, 90, 2));
    s.models.push_back(lamp(9, {1, 0.5f, 0, 1}));
    s.models.push_back(lamp(14, {0.2f, 0.9f, 1, 1}));
    s.models.push_back(*present::make_ball_model(test::face_picture(32), 70));
    auto near_one = test::square(1, {0.7f, 0.1f, 0.9f, 1});
    near_one.parts[0].points[0].z = 500; // (behind the eye as it is placed)
    s.models.push_back(std::move(near_one));
    s.draws.push_back({0, 0, 700, 0});
    std::mt19937 random(3);
    const auto in = [&](int lo, int hi) {
        return static_cast<std::int16_t>(std::uniform_int_distribution<int>(lo, hi)(random));
    };
    for (int n = 0; n < 60; ++n)
        s.draws.push_back({static_cast<std::size_t>(2 + n % 2), in(-300, 300), in(420, 800),
                           in(-200, 200)});
    s.draws.push_back({4, 40, 500, 10});
    s.draws.push_back({1, -100, 560, 30});
    for (int n = 0; n < 60; ++n) // (more lamps, over the soup drawn after the first ones)
        s.draws.push_back({static_cast<std::size_t>(2 + n % 2), in(-120, 120), in(450, 620),
                           in(-90, 90)});
    s.draws.push_back({5, 0, 3, -1});
    return s;
}

/// The scene's picture, drawn by a fresh software painter: at once, or (`samples` of 1 or more)
/// as a pass of a layer of so many samples a pixel.
std::vector<std::uint8_t> painted(const scene& s, int samples, bool shaded) {
    auto view = test::straight_view(320, 200);
    view.shaded = shaded;
    std::size_t at = 0;
    auto painter = present::make_software_painter(
        [&](const present::model_ref&) { return &s.models[at]; },
        std::make_shared<const present::surface_detail>(present::surface_detail::on));
    rgba_canvas canvas(320, 200, 2);
    auto target = canvas.target();
    render::mesh_layer layer;
    if (samples > 0) {
        layer.start(canvas.width, canvas.height, samples);
        target.rgba = layer.pixels();
        target.layer = &layer;
    }
    painter->begin(view, target);
    for (const auto& d : s.draws) {
        at = d.model;
        painter->draw(test::object_at(d.x, d.y, d.z, test::identity_q15()));
    }
    painter->end();
    return samples > 0 ? layer.picture().pixels : canvas.rgba;
}

/// The pixels that differ, of two pictures of a size.
std::size_t differing(const std::vector<std::uint8_t>& a, const std::vector<std::uint8_t>& b) {
    std::size_t n = a.size() > b.size() ? a.size() - b.size() : b.size() - a.size();
    for (std::size_t i = 0; i < a.size() && i < b.size(); ++i)
        n += a[i] != b[i];
    return n;
}

TEST(paint_threads, any_number_of_threads_paints_the_picture_one_thread_paints) {
    const auto s = crowded();
    for (const int samples : {0, 1, 4})
        for (const bool shaded : {false, true}) {
            std::vector<std::uint8_t> one;
            {
                const thread_count threads(1);
                one = painted(s, samples, shaded);
            }
            std::size_t covered = 0;
            for (std::size_t i = 3; i < one.size(); i += 4)
                covered += one[i] != 0;
            ASSERT_GT(covered, one.size() / 4 / 4) << "the scene covers much of the picture";
            for (const int n : {2, 3, 6, 16, 33}) {
                const thread_count threads(n);
                for (int again = 0; again < 3; ++again)
                    EXPECT_EQ(differing(one, painted(s, samples, shaded)), 0u)
                        << n << " threads, " << samples << " samples, shaded " << shaded;
            }
        }
}

/// The scene with a pattern on every model but the lamps, and a marking on the last.
scene dressed(scene s) {
    std::mt19937 random(5);
    const auto pattern = [&](int faces, render::pattern::kind what) {
        content::image rgba;
        rgba.width = 32, rgba.height = 32 * faces;
        rgba.format = content::pixel_format::rgba8;
        for (int i = 0; i < rgba.width * rgba.height; ++i) {
            const auto v = static_cast<std::uint8_t>(random() % 200 + 28);
            const auto alpha = static_cast<std::uint8_t>(random() % 256);
            rgba.pixels.insert(rgba.pixels.end(), {v, v, v, alpha});
        }
        return std::make_shared<const render::pattern>(*render::make_pattern(rgba, what));
    };
    using kind = render::pattern::kind;
    const auto flat = pattern(1, kind::detail), round = pattern(6, kind::detail),
               mark = pattern(1, kind::mark);
    present::model_dress dress;
    games::supply::texture_look look;
    look.texture = "pattern", look.strength = 60;
    dress.parts.emplace(games::supply::all_parts, look);
    for (std::size_t n = 0; n < s.models.size(); ++n) {
        const bool ball = s.models[n].ball.has_value();
        dress.marks.clear();
        if (n + 1 == s.models.size())
            dress.marks.push_back({"mark", {0, 0, 0}, {0, -1, 0}, {2, 2}, 20, {}});
        present::dress_model(s.models[n], dress, 1, [&](const std::string& name) {
            return present::found_texture{name == "mark" ? mark : ball ? round : flat, 40};
        });
    }
    return s;
}

TEST(paint_threads, patterns_and_markings_are_the_same_on_any_number_of_threads) {
    const auto plain = crowded();
    const auto s = dressed(plain);
    for (const int samples : {0, 4}) {
        std::vector<std::uint8_t> one;
        {
            const thread_count threads(1);
            one = painted(s, samples, true);
            EXPECT_GT(differing(one, painted(plain, samples, true)), one.size() / 20)
                << "the patterns are drawn";
        }
        for (const int n : {2, 5, 16, 33}) {
            const thread_count threads(n);
            EXPECT_EQ(differing(one, painted(s, samples, true)), 0u)
                << n << " threads, " << samples << " samples";
        }
    }
}

TEST(paint_threads, a_small_picture_is_the_same_with_threads_too) {
    scene s;
    s.models.push_back(soup(40, 30, 20, 4));
    s.draws.push_back({0, 0, 400, 0});
    std::vector<std::uint8_t> one;
    {
        const thread_count threads(1);
        one = painted(s, 0, false);
    }
    const thread_count threads(8);
    EXPECT_EQ(differing(one, painted(s, 0, false)), 0u);
}

TEST(share_work, does_each_item_once_also_when_an_item_shares_work_out) {
    const thread_count threads(5);
    for (int again = 0; again < 200; ++again) {
        std::array<std::atomic<int>, 120> done{};
        core::share_work(12, [&](int outer) {
            core::share_work(10, [&](int inner) {
                ++done[static_cast<std::size_t>(outer * 10 + inner)];
            });
        });
        for (const auto& d : done)
            ASSERT_EQ(d.load(), 1);
    }
}

TEST(share_work, throws_what_an_item_threw_once_the_others_are_done) {
    const thread_count threads(4);
    std::atomic<int> done{0};
    EXPECT_THROW(core::share_work(50,
                                  [&](int i) {
                                      if (i == 7)
                                          throw std::runtime_error("seven");
                                      ++done;
                                  }),
                 std::runtime_error);
    EXPECT_EQ(done.load(), 49);
}

} // namespace
