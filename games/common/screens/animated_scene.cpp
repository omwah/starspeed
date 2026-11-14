#include "games/common/screens/animated_scene.h"

#include <algorithm>

namespace starspeed::games::screens {

animated_scene::animated_scene(content::image picture, std::shared_ptr<const formats::pan_file> pan)
    : picture_(std::move(picture)), pan_(std::move(pan)), system_(pan_->control) {
    if (pan_->palette && picture_.pal) {
        for (int i = pan_->palette->first; i <= pan_->palette->last && i < 256; ++i)
            picture_.pal->colors[static_cast<std::size_t>(i)] =
                pan_->palette->colors.colors[static_cast<std::size_t>(i)];
        picture_.pal_first = std::min(picture_.pal_first, pan_->palette->first);
        picture_.pal_last = std::max(picture_.pal_last, pan_->palette->last);
    }
    step();
}

void animated_scene::step() {
    auto status = system_.run_control();
    if (status && *status == animation::control_status::finished) {
        system_ = animation::animation_system(pan_->control);
        status = system_.run_control();
    }
    if (status)
        (void)system_.advance_actors();
    redraw();
}

void animated_scene::redraw() {
    frame_ = picture_;
    for (const auto& cel : system_.visible()) {
        // The cel number indexes the file's table; the sprites are stored in table order.
        if (cel.cel >= pan_->cel_table.size() || pan_->cel_table[cel.cel] == 0)
            continue;
        std::size_t sprite = 0;
        for (int i = 0; i < cel.cel; ++i)
            sprite += pan_->cel_table[static_cast<std::size_t>(i)] != 0;
        if (sprite >= pan_->sprites.size())
            continue;
        const auto& s = pan_->sprites[sprite];
        for (int y = 0; y < s.height; ++y)
            for (int x = 0; x < s.width; ++x) {
                const int px = cel.x + x, py = cel.y + y;
                const auto v = s.pixels[static_cast<std::size_t>(y * s.width + x)];
                if (px < 0 || py < 0 || px >= frame_.width || py >= frame_.height || v == 0)
                    continue;
                frame_.pixels[static_cast<std::size_t>(py * frame_.width + px)] = v;
            }
    }
}

} // namespace starspeed::games::screens
