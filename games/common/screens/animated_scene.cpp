#include "games/common/screens/animated_scene.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace starspeed::games::screens {

namespace {

/// Lays the pixel `over` (red, green, blue, alpha) on `under`, which may be partly clear itself.
void lay_pixel(std::uint8_t* under, const std::uint8_t* over) {
    if (over[3] == 0)
        return;
    if (over[3] == 255 || under[3] == 0) {
        std::copy_n(over, 4, under);
        return;
    }
    // (in 255ths of 255ths: what the pixel over it leaves of the one under it)
    const int own = over[3] * 255, left = under[3] * (255 - over[3]), all = own + left;
    for (std::size_t c = 0; c < 3; ++c)
        under[c] = static_cast<std::uint8_t>((over[c] * own + under[c] * left + all / 2) / all);
    under[3] = static_cast<std::uint8_t>((all + 127) / 255);
}

} // namespace

animated_scene::animated_scene(content::image picture, std::shared_ptr<const formats::pan_file> pan)
    : animated_scene(std::move(picture), std::move(pan), 0) {}

animated_scene::animated_scene(content::image picture, std::shared_ptr<const formats::pan_file> pan,
                               std::int16_t first_variable)
    : picture_(std::move(picture)), pan_(std::move(pan)), system_(pan_->control) {
    system_.set_variable(0, first_variable);
    if (pan_->palette && !picture_.pal) { // (a picture without colours of its own: the animation's are all there are)
        picture_.pal = pan_->palette->colors;
        picture_.pal_first = pan_->palette->first;
        picture_.pal_last = pan_->palette->last;
    } else if (pan_->palette) {
        for (int i = pan_->palette->first; i <= pan_->palette->last && i < 256; ++i)
            picture_.pal->colors[static_cast<std::size_t>(i)] =
                pan_->palette->colors.colors[static_cast<std::size_t>(i)];
        picture_.pal_first = std::min(picture_.pal_first, pan_->palette->first);
        picture_.pal_last = std::max(picture_.pal_last, pan_->palette->last);
    }
    step();
}

void animated_scene::step() {
    // (A tick of the original: what was hidden is shown again, the control script runs, the actors
    // move, and what the script has just hidden is drawn into the background for good.)
    if (finished_)
        return;
    system_.unhide_all();
    auto status = system_.run_control();
    if (status && *status == animation::control_status::finished) {
        if (!looping_) {
            finished_ = true;
            return;
        }
        system_ = animation::animation_system(pan_->control);
        status = system_.run_control();
    }
    if (status)
        (void)system_.advance_actors();
    if (bake_) {
        for (const auto& cel : system_.hidden())
            draw_cel(picture_, cel);
        redraw();
        return;
    }
    // (Not for good: they are on the picture for this tick, under what is shown.)
    frame_ = picture_;
    for (const auto& cel : system_.hidden())
        draw_cel(frame_, cel);
    for (const auto& cel : system_.visible())
        draw_cel(frame_, cel);
}

const content::image* animated_scene::sprite_of(const animation::placed_cel& cel) const {
    // The cel number indexes the file's table; the sprites are stored in table order.
    if (cel.cel >= pan_->cel_table.size() || pan_->cel_table[cel.cel] == 0)
        return nullptr;
    std::size_t sprite = 0;
    for (int i = 0; i < cel.cel; ++i)
        sprite += pan_->cel_table[static_cast<std::size_t>(i)] != 0;
    return sprite < pan_->sprites.size() ? &pan_->sprites[sprite] : nullptr;
}

std::vector<animated_scene::placed_sprite> animated_scene::full_colour_shown() const {
    std::vector<placed_sprite> out;
    for (const auto& cel : system_.visible())
        if (const auto* const s = sprite_of(cel); s && s->format == content::pixel_format::rgba8)
            out.push_back({s, origin_x_ + cel.x, origin_y_ + cel.y});
    return out;
}

void animated_scene::draw_cel(content::image& target, const animation::placed_cel& cel) const {
    const auto* const sprite = sprite_of(cel);
    if (!sprite || sprite->format != target.format)
        return;
    const auto& s = *sprite;
    const bool full = s.format == content::pixel_format::rgba8;
    for (int y = 0; y < s.height; ++y)
        for (int x = 0; x < s.width; ++x) {
            const int px = origin_x_ + cel.x + x, py = origin_y_ + cel.y + y;
            if (full) {
                if (px >= 0 && py >= 0 && px < target.width && py < target.height)
                    lay_pixel(&target.pixels[static_cast<std::size_t>(py * target.width + px) * 4],
                              &s.pixels[static_cast<std::size_t>(y * s.width + x) * 4]);
                continue;
            }
            const auto v = s.pixels[static_cast<std::size_t>(y * s.width + x)];
            if (px < 0 || py < 0 || px >= target.width || py >= target.height || v == 0)
                continue;
            target.pixels[static_cast<std::size_t>(py * target.width + px)] = v;
        }
}

void animated_scene::redraw() {
    frame_ = picture_;
    for (const auto& cel : system_.visible())
        draw_cel(frame_, cel);
}

} // namespace starspeed::games::screens
