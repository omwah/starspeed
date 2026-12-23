#include "games/dos16/opening/space_view.h"

#include "games/dos16/present/original_presentation.h"

#include <algorithm>
#include <array>

namespace starspeed::games::opening {

namespace {
// The order the original draws the bodies in (what is behind goes first).
constexpr std::array<int, 5> draw_order{space_scene::fifth, space_scene::first, space_scene::second,
                                        space_scene::third, space_scene::fourth};

using i16 = std::int16_t;
constexpr int xmax = space_scene::screen_width - 1, ymax = space_scene::screen_height - 1;

// A line as the original's driver draws it: stepped along the longer way with an error that
// decides when the shorter one steps too. It lies inside the screen.
void draw_whole_line(std::span<std::uint8_t> pixels, int x0, int y0, int x1, int y1,
                     std::uint8_t colour) {
    constexpr int width = space_scene::screen_width;
    if (x0 > x1) {
        std::swap(x0, x1);
        std::swap(y0, y1);
    }
    int at = y0 * width + x0;
    const auto put = [&](int i) { pixels[static_cast<std::size_t>(i)] = colour; };
    if (x0 == x1 && y0 == y1) {
        put(at);
        return;
    }
    int major = 1, minor = width;
    int dmaj = x1 - x0, dy = y1 - y0;
    if (dy < 0) {
        minor = -width;
        dy = -dy;
    }
    int dmin = dy;
    int straight = major + minor;
    if (dmaj < dmin) {
        std::swap(major, minor);
        std::swap(dmaj, dmin);
    }
    if (dmaj != dmin) {
        if (dmaj == 0)
            straight = minor;
        else if (dmin == 0)
            straight = major;
        else {
            int err = -((dmaj + 1) >> 1);
            for (int n = dmaj;;) {
                put(at);
                if (--n < 0)
                    return;
                at += major;
                err += dmin;
                if (err >= 0) {
                    err -= dmaj;
                    at += minor;
                }
            }
        }
    }
    for (int n = (dmaj | dmin) + 1; n; --n) {
        put(at);
        at += straight;
    }
}

// Which sides of the screen a point is past (8 left, 1 right, 4 above, 2 below).
int outcode(int x, int y) {
    return (x < 0 ? 8 : 0) | (x > xmax ? 1 : 0) | (y < 0 ? 4 : 0) | (y > ymax ? 2 : 0);
}

// n * m / d, rounded as the original rounds it (half away from zero, with a divide that
// overflows giving +-0x7F00).
i16 round_mul_div(i16 n, i16 m, i16 d, i16 half_d) {
    const std::int32_t product = static_cast<std::int32_t>(n) * m;
    const auto sign = static_cast<std::uint8_t>(static_cast<std::uint32_t>(product) >> 24);
    i16 q, r;
    const std::int64_t quotient = d ? static_cast<std::int64_t>(product) / d : 0;
    if (d == 0 || quotient > 0x7FFF || quotient < -0x8000) {
        q = static_cast<i16>(((static_cast<std::uint32_t>(product) >> 16) ^ static_cast<std::uint16_t>(d)) & 0x8000
                                 ? -0x7F00
                                 : 0x7F00);
        r = 0;
    } else {
        q = static_cast<i16>(quotient);
        r = static_cast<i16>(product - static_cast<std::int64_t>(q) * d);
    }
    if (static_cast<std::int8_t>(sign ^ static_cast<std::uint8_t>(static_cast<std::uint16_t>(d) >> 8)) < 0) {
        r = static_cast<i16>(-r);
        q = static_cast<i16>(q - 1);
    }
    const i16 t = static_cast<i16>(r - half_d);
    if (static_cast<std::int8_t>(static_cast<std::uint8_t>(static_cast<std::uint16_t>(t) >> 8) ^ sign) >= 0)
        q = static_cast<i16>(q + 1);
    return q;
}

// A line cut to the screen, with the original's arithmetic for where it meets an edge, and drawn.
void draw_line(std::span<std::uint8_t> pixels, int ax, int ay, int bx, int by, std::uint8_t colour) {
    i16 x0 = static_cast<i16>(ax), y0 = static_cast<i16>(ay), x1 = static_cast<i16>(bx), y1 = static_cast<i16>(by);
    i16 cx = x0, dy0 = y0, si = x1, di = y1;
    int code0 = outcode(cx, dy0), al = outcode(si, di);
    if (al == 0) {
        if (code0 == 0) {
            draw_whole_line(pixels, x0, y0, x1, y1, colour);
            return;
        }
        std::swap(cx, si);
        std::swap(dy0, di);
        std::swap(al, code0);
        x0 = cx;
        y0 = dy0;
    }
    if (code0 & al)
        return;
    i16 bp = dy0;
    // The distances along the line (both halved when either is too big for 16 bits).
    std::int32_t dx32 = static_cast<std::int32_t>(si) - cx, dy32 = static_cast<std::int32_t>(di) - bp;
    if (dx32 != static_cast<i16>(dx32) || dy32 != static_cast<i16>(dy32)) {
        dx32 >>= 1;
        dy32 >>= 1;
    }
    const i16 dx = static_cast<i16>(dx32), dy = static_cast<i16>(dy32);
    const i16 half_dx = static_cast<i16>(dx >> 1), half_dy = static_cast<i16>(dy >> 1);
    for (;;) {
        i16 x, y;
        bool via_y = true;
        if (al & 9) {
            x = si < 0 ? 0 : static_cast<i16>(xmax);
            y = static_cast<i16>(round_mul_div(static_cast<i16>(x - cx), dy, dx, half_dx) + bp);
            via_y = y < 0 || y > ymax;
            if (via_y)
                y = y < 0 ? 0 : (di > ymax ? static_cast<i16>(ymax) : 0);
        } else {
            y = di > ymax ? static_cast<i16>(ymax) : 0;
        }
        if (via_y) {
            x = static_cast<i16>(round_mul_div(static_cast<i16>(y - bp), dx, dy, half_dy) + cx);
            if (x < 0 || x > xmax)
                return;
        }
        if (code0 == 0) {
            y1 = y;
            x1 = x;
            draw_whole_line(pixels, x0, y0, x1, y1, colour);
            return;
        }
        y0 = y;
        x0 = x;
        std::swap(cx, si);
        std::swap(bp, di);
        al = code0;
        code0 = 0;
    }
}
} // namespace

content::palette space_view::movie_palette(const content::palette& logo) {
    auto p = logo;
    p.colors[5] = content::palette::from_vga6(42, 0, 42);
    return p;
}

space_view::space_view(const space3d::trig& trig, present::presentation* from)
    : trig_(&trig), from_(from), painter_(present::make_painter_or_original(from, trig)) {
    view3d_.colours =
        &present::own_colours; // (a model's colour numbers are palette numbers as they are)
    view3d_.window = {0,
                      0,
                      space_scene::screen_width - 1,
                      space_scene::screen_height - 1,
                      space_scene::centre_x,
                      space_scene::centre_y};
}

void space_view::blit(std::span<std::uint8_t> pixels, const sprite& image, int x, int y,
                      bool clear_zero) {
    constexpr int width = space_scene::screen_width, height = space_scene::screen_height;
    for (int row = 0; row < image.height; ++row) {
        const int py = y + row;
        if (py < 0 || py >= height)
            continue;
        const auto* line = image.pixels.data() + static_cast<std::size_t>(row * image.width);
        int first = 0, last = image.width - 1;
        while (first <= last && line[first] == 0)
            ++first;
        while (last >= first && line[last] == 0)
            --last;
        for (int i = first; i <= last; ++i) {
            const int px = x + i;
            if (clear_zero && line[i] == 0)
                continue;
            if (px >= 0 && px < width)
                pixels[static_cast<std::size_t>(py * width + px)] = line[i];
        }
    }
}

void space_view::draw_logo_frame(space_scene& scene, const formats::model_catalog& models,
                                 std::span<std::uint8_t> pixels, const sprite& title, int ticks,
                                 const sprite* animation) {
    // The title is cut a few pixels in from the left, and sits at these places.
    constexpr int x = 0xB, y = 0x51, comes_after_frames = 0x19, gone_at_clock = 0x1E9;
    const bool coming = scene.current_part() == space_scene::part::logo_in;
    scene.prepare();
    // Coming in it lies under the bodies; flying it goes over them.
    std::vector<layer> behind;
    if (coming && scene.logo_frames > comes_after_frames)
        behind.push_back({&title, x, y, true});
    if (coming && animation)
        behind.push_back({animation, 0, 0, true});
    draw(scene, models, pixels, behind);
    scene.advance(ticks);
    if (!coming && scene.clock < gone_at_clock) {
        blit(pixels, title, x, scene.logo_y, true);
        if (from_ && from_->draws_meshes()) {
            title_.width = title.width, title_.height = title.height;
            title_.pixels = title.pixels;
            title_x_ = x, title_y_ = scene.logo_y;
        }
    }
    scene.advance_second_call(ticks);
}

void space_view::draw(const space_scene& scene, const formats::model_catalog& models,
                      std::span<std::uint8_t> pixels, std::span<const layer> behind) {
    constexpr int width = space_scene::screen_width, height = space_scene::screen_height;
    std::fill(pixels.begin(), pixels.begin() + width * height, std::uint8_t{0});
    // The streaks of the frame before are still on the screen.
    for (const auto& line : scene.streaks)
        draw_line(pixels, line.x0 + space_scene::centre_x, line.y0 + space_scene::centre_y,
                  line.x1 + space_scene::centre_x, line.y1 + space_scene::centre_y,
                  static_cast<std::uint8_t>(line.colour));
    // The stars: each is a pixel, measured from the middle of the screen.
    for (int i = 0; i < scene.stars.size(); ++i) {
        const auto star = scene.stars.at(i);
        const int x = star.x + space_scene::centre_x, y = star.y + space_scene::centre_y;
        if (x >= 0 && x < width && y >= 0 && y < height)
            pixels[static_cast<std::size_t>(y * width + x)] = static_cast<std::uint8_t>(star.colour);
    }
    for (const auto& l : behind)
        blit(pixels, *l.image, l.x, l.y, l.clear_zero);
    const auto neg = [](std::uint16_t v) { return static_cast<std::uint16_t>(0 - v); };
    view3d_.camera = space3d::rotation_zyx(*trig_, 0, 0, 0);
    // (Kept apart too where the models are drawn by the GPU: `draw_meshes`.)
    const bool keeping = from_ && from_->draws_meshes();
    title_.pixels.clear();
    kept_.clear();
    if (keeping) {
        kept_.under(pixels.first(static_cast<std::size_t>(width * height)));
        kept_.view(view3d_);
    }
    painter_->begin(view3d_, {pixels.data(), width});
    for (const int i : draw_order) {
        const auto& o = scene.objects.objects[static_cast<std::size_t>(i)];
        if (o.state() == 0 || o.damage_taken != 0)
            continue;
        const std::size_t object = o.model & 0x7F;
        if (object >= models.objects.size() || models.objects[object].detail.empty())
            continue;
        const auto animation = scene.animation();
        const auto orientation = space3d::object_orientation(*trig_, neg(o.heading), o.pitch, o.roll);
        auto model = present::object_of(models, object);
        model.x = o.x, model.y = o.z, model.z = static_cast<std::int16_t>(-o.y);
        model.orientation = orientation;
        model.animation = animation;
        painter_->draw(model);
        if (keeping)
            kept_.model(model);
    }
    painter_->end();
}

bool space_view::draw_meshes(render::renderer& r) {
    if (!kept_.draw(r, from_, *painter_))
        return false;
    if (!title_.pixels.empty())
        r.draw_sprite({}, title_x_, title_y_, title_);
    return true;
}

} // namespace starspeed::games::opening
