#include "games/wide/screens/hit_effects.h"

#include "games/common/flight/projection.h"
#include "games/wide/screens/effect_brush.h"

#include <algorithm>
#include <cstddef>
#include <limits>

namespace starspeed::games::screens {

namespace {

/// Sixteen ways round, 64 to the unit (x, y: y down the screen).
constexpr std::array<std::array<int, 2>, 16> ways{{{64, 0},
                                                   {59, 24},
                                                   {45, 45},
                                                   {24, 59},
                                                   {0, 64},
                                                   {-24, 59},
                                                   {-45, 45},
                                                   {-59, 24},
                                                   {-64, 0},
                                                   {-59, -24},
                                                   {-45, -45},
                                                   {-24, -59},
                                                   {0, -64},
                                                   {24, -59},
                                                   {45, -45},
                                                   {59, -24}}};

using effect::brush;
using effect::pixels_of;
using effect::scatter;

/// How far before the place struck a flash reaches at least, in units: the hull's own plates stand
/// out from the boxes blows are reckoned on by less.
constexpr int least_flash = 100;

} // namespace

void hit_effects::clear() {
    items_.clear();
    marks_.clear();
    flash_left_ = flash_total_ = 0;
}

void hit_effects::add(const combat::strike& blow, const std::array<std::int32_t, 3>& victim_at) {
    if (!has_effects())
        return;
    const auto& look =
        effects_->look(static_cast<int>(blow.how), static_cast<int>(blow.what), blow.ours);
    if (!look.shown())
        return;
    item it;
    it.weapon = static_cast<int>(blow.how), it.result = static_cast<int>(blow.what);
    it.ours = blow.ours, it.victim = blow.victim, it.offset = blow.offset;
    for (std::size_t k = 0; k < 3; ++k)
        it.where[k] = victim_at[k] + blow.offset[k];
    it.seed = scatter(++made_, static_cast<unsigned>(blow.victim));
    if (items_.size() >= 64)
        items_.erase(items_.begin());
    items_.push_back(it);
}

void hit_effects::step() {
    for (auto& it : items_)
        ++it.age;
    std::erase_if(items_, [&](const item& it) {
        return it.age >= effects_->look(it.weapon, it.result, it.ours).life;
    });
    for (auto& m : marks_)
        ++m.age;
    if (effects_ && effects_->given) {
        const auto& v = effects_->viewport;
        std::erase_if(marks_,
                      [&](const mark& m) { return m.age >= v.life_frames + v.fade_frames; });
    }
    if (flash_left_ > 0)
        --flash_left_;
}

int hit_effects::mark_window(const combat::strike& blow) {
    if (!has_effects() || !effects_->viewport.shown() || !blow.ours || blow.victim != 0 ||
        blow.what != combat::strike::result::hull || blow.damage <= 0)
        return 0;
    const auto& v = effects_->viewport;
    const int counted = blow.box >= 0 && blow.box == v.cabin_box
                            ? blow.damage
                            : static_cast<int>(std::clamp<long long>(
                                  static_cast<long long>(blow.damage) * v.other_per_mille / 1000, 0,
                                  std::numeric_limits<int>::max())); // (in 64 bits)
    if (counted <= 0)
        return 0;
    // (A blow of two marks' damage or more flashes the window for the whole of the pack's time.)
    const int heaviest = v.damage_per_mark * 2;
    if (v.flash_frames > 0) {
        const int frames = std::max(1, v.flash_frames * std::min(counted, heaviest) / heaviest);
        if (frames > flash_left_)
            flash_left_ = flash_total_ = frames;
    }
    const int pieces =
        v.holds_marks() ? std::clamp(counted / v.damage_per_mark, 1, v.most_marks) : 0;
    for (int k = 0; k < pieces; ++k) {
        mark m;
        m.seed = scatter(++made_, static_cast<unsigned>(counted));
        // The side it came to: a blow from the right marks the right of the window. (The
        // direction is in fine units from the ship's middle; the ship is some hundreds of units
        // across.)
        const auto jitter = [&](unsigned bits, int spread) {
            return static_cast<int>(bits % static_cast<unsigned>(2 * spread + 1)) - spread;
        };
        m.fx = std::clamp(
            500 + std::clamp(blow.direction[0] / 64, -380, 380) + jitter(m.seed >> 4, 70), 60, 940);
        m.fy = std::clamp(500 - std::clamp(blow.direction[2] / 64, -300, 300) +
                              jitter(m.seed >> 12, 70),
                          60, 940);
        m.size = static_cast<int>(
            std::min<long long>(22, 5 + 3LL * counted / v.damage_per_mark)); // (in 64 bits)
        if (static_cast<int>(marks_.size()) >= v.most_marks)
            marks_.erase(marks_.begin());
        marks_.push_back(m);
    }
    return counted;
}

void hit_effects::draw_flash(render::renderer& r, const std::array<std::int32_t, 3>& eye_at,
                             const flight::matrix& camera, const space3d::view_window& window,
                             bool square_pixels, bool in_particles, hull_cover* hulls) const {
    if (!has_effects() || items_.empty())
        return;
    effect::behind(r, window, hulls, [&](brush& draw) {
        paint_flash(draw, eye_at, camera, window, square_pixels, in_particles);
    });
}

void hit_effects::paint_flash(brush& draw, const std::array<std::int32_t, 3>& eye_at,
                              const flight::matrix& camera, const space3d::view_window& window,
                              bool square_pixels, bool in_particles) const {
    for (const auto& it : items_) {
        const auto& look = effects_->look(it.weapon, it.result, it.ours);
        if (!look.shown())
            continue;
        std::array<std::int32_t, 3> d{};
        for (std::size_t k = 0; k < 3; ++k)
            d[k] = static_cast<std::int32_t>((static_cast<std::int64_t>(it.where[k]) - eye_at[k]) >>
                                             8);
        const auto p = flight::project_point_wide(camera, d[0], d[1], d[2], window.centre_x,
                                                  window.centre_y, window.focal, square_pixels);
        if (!p.in_front)
            continue;
        // (For a GPU, all of it where the blow is finer than a unit.)
        const auto fine = flight::project_point_fine(
            camera, static_cast<std::int64_t>(it.where[0]) - eye_at[0],
            static_cast<std::int64_t>(it.where[1]) - eye_at[1],
            static_cast<std::int64_t>(it.where[2]) - eye_at[2], window.focal, square_pixels);
        if (fine.in_front)
            draw.shift_to(fine.x, fine.y, p.x, p.y, window.centre_x, window.centre_y);
        else
            draw.shift_x = draw.shift_y = 0;
        const std::int64_t ahead =
            std::max<std::int64_t>(1, flight::camera_vector(camera, d[0], d[1], d[2]).ahead >> 16);
        // (A flash is a ball about the place struck, on the hull it is on: only what is nearer than
        // all of it hides it.)
        draw.at_depth(ahead - std::max(look.size, least_flash));
        const int left = look.life - it.age;
        // (A blow very near the eye would fill the window: the flash and sparks stay within a
        // sixth of its width.)
        const int most = std::max(2, (window.right - window.left + 1) / 6);
        const int n = static_cast<int>(look.colours.size());
        // The look's sprites, where the pack has them.
        const blow_art::strip* strip = nullptr;
        if (art_ && !look.picture.empty())
            if (const auto found = art_->strips.find(look.picture); found != art_->strips.end())
                strip = &found->second;
        // The flash: discs of the colours, the brightest in the middle, shrinking as it dies (none
        // under the sprites of a look that asks for none).
        if (look.size > 0 && (look.disc || !strip)) {
            const int whole =
                std::min(most, pixels_of(look.size, window.focal, ahead)) * left / look.life;
            const int radius = std::max(1, whole);
            for (int c = n - 1; c >= 0; --c)
                draw.disc(p.x, p.y, std::max(1, radius * (c + 1) / n),
                          look.colours[static_cast<std::size_t>(c)]);
        }
        // The sparks: each goes its own way, farther every frame, in colours that dim.
        const int colour =
            look.colours[static_cast<std::size_t>(std::min(n - 1, it.age * n / look.life))];
        const int sparks = in_particles && !look.particles.empty() ? 0 : look.sparks;
        for (int s = 0; s < sparks; ++s) {
            const auto& way = ways[(it.seed + static_cast<unsigned>(s) * 5u +
                                    scatter(it.seed, static_cast<unsigned>(s)) % 3u) %
                                   16u];
            const int reach = std::min(most, pixels_of(look.reach, window.focal, ahead));
            const int far = std::max(2, reach) * (it.age + 1) / look.life;
            const int near = far * 6 / 10;
            draw.line(p.x + way[0] * near / 64, p.y + way[1] * near / 64, p.x + way[0] * far / 64,
                      p.y + way[1] * far / 64, colour);
        }
        // The sprites over them: the frame of the age, the centre of it on the blow.
        if (strip) {
            const int frames = static_cast<int>(strip->frames.size());
            const int which =
                strip->loops ? it.age % frames : std::min(frames - 1, it.age * frames / look.life);
            const auto& frame = art_->shown(strip->frames[static_cast<std::size_t>(which)], draw.r);
            // (With a size the frame is as wide as the flash is across: smaller far away.)
            int w = frame.width, h = frame.height;
            if (look.size > 0) {
                w = std::max(4, 2 * std::min(most, pixels_of(look.size, window.focal, ahead)));
                h = std::max(1, frame.height * w / frame.width);
            }
            draw.sprite(p.x - strip->centre_x * w / frame.width,
                        p.y - strip->centre_y * h / frame.height, w, h, frame);
        }
    }
}

void hit_effects::draw_window(render::renderer& r, const space3d::view_window& window) const {
    if (!has_effects() || !effects_->viewport.shown())
        return;
    const auto& v = effects_->viewport;
    brush draw(r, window);
    const int w = window.right - window.left + 1, h = window.bottom - window.top + 1;
    // The flash: a pattern of dots over the whole window that thins as it goes.
    if (flash_left_ > 0 && v.flash_frames > 0) {
        // (Eight in every eight dots at first, and fewer each frame.)
        const int thick = std::min(8, 2 * (1 + 3 * flash_left_ / std::max(1, flash_total_)));
        for (int y = window.top; y <= window.bottom; ++y)
            for (int x = window.left; x <= window.right; ++x)
                if (static_cast<int>(
                        scatter(static_cast<unsigned>(x) * 4099u + static_cast<unsigned>(y),
                                7u + flash_left_) &
                        7) < thick)
                    draw.dot(x, y, v.flash_colour);
    }
    for (const auto& m : marks_) {
        // Fading: a share of the mark's pixels (chosen by place) drop out as it goes.
        const int over = m.age - v.life_frames;
        const int gone = over <= 0 ? 0
                                   : 256 * std::min(over, std::max(1, v.fade_frames)) /
                                         std::max(1, v.fade_frames);
        const auto keeps = [&](int x, int y) {
            return static_cast<int>(
                       scatter(static_cast<unsigned>(x) * 4099u + static_cast<unsigned>(y),
                               m.seed) &
                       255) >= gone;
        };
        const int cx = window.left + w * m.fx / 1000, cy = window.top + h * m.fy / 1000;
        // The soot: a ragged disc, thinning to its edge.
        for (int dy = -m.size; dy <= m.size; ++dy)
            for (int dx = -m.size; dx <= m.size; ++dx) {
                const int d2 = dx * dx + dy * dy;
                if (d2 > m.size * m.size)
                    continue;
                const int x = cx + dx, y = cy + dy;
                if (x < window.left || x > window.right || y < window.top || y > window.bottom)
                    continue;
                const bool dense = d2 * 3 < m.size * m.size;
                if ((dense || ((x + y) & 1) == 0) && keeps(x, y))
                    draw.dot(x, y, v.scorch_colour);
            }
        // The cracks: lines from the middle, each broken where it forks.
        const int cracks = 3 + m.size / 4;
        for (int c = 0; c < cracks; ++c) {
            const auto& way = ways[(m.seed + static_cast<unsigned>(c) * 16u / cracks) % 16u];
            const int length =
                m.size * 2 + static_cast<int>(scatter(m.seed, static_cast<unsigned>(c)) % 6u);
            int x = cx, y = cy;
            for (int step = 0; step < length; ++step) {
                const int nx = cx + way[0] * (step + 1) / 64 + (step % 3 == 1 ? 1 : 0);
                const int ny = cy + way[1] * (step + 1) / 64 + (step % 4 == 2 ? 1 : 0);
                if (nx >= window.left && nx <= window.right && ny >= window.top &&
                    ny <= window.bottom && keeps(nx, ny))
                    draw.line(x, y, nx, ny, v.crack_colour);
                x = nx, y = ny;
            }
        }
        // The sprites of the pack's marks over them, one soot and one crack picked by the place.
        if (art_ && !v.picture.empty() && !art_->scorch.empty() && !art_->crack.empty()) {
            const int side = (m.size + 8) * 4;
            const auto lay = [&](const std::vector<blow_art::frame>& list, unsigned pick) {
                const auto& base = art_->shown(list[pick % list.size()], r);
                content::image faded;
                const content::image* image = &base;
                if (gone > 0) {
                    faded = base;
                    for (int y = 0; y < base.height; ++y)
                        for (int x = 0; x < base.width; ++x)
                            if (!keeps(x * 7 + static_cast<int>(pick), y * 5))
                                blow_art::clear_pixel(faded, x, y);
                    image = &faded;
                }
                const int h = std::max(1, base.height * side / base.width);
                draw.sprite(cx - art_->mark_centre_x * side / base.width,
                            cy - art_->mark_centre_y * h / base.height, side, h, *image);
            };
            lay(art_->scorch, m.seed >> 3);
            lay(art_->crack, m.seed >> 9);
        }
    }
}

} // namespace starspeed::games::screens
