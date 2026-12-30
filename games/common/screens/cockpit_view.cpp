#include "games/common/screens/cockpit_view.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>

namespace starspeed::games::screens {

cockpit_picture::cockpit_picture(std::shared_ptr<const content::image> of) : image(std::move(of)) {
    if (!image || image->format != content::pixel_format::rgba8)
        return;
    for (std::size_t i = 3; i < image->pixels.size() && !clear_somewhere; i += 4)
        clear_somewhere = image->pixels[i] != 255;
}

cockpit_view::cockpit_view(std::shared_ptr<cockpit_picture> view,
                           std::shared_ptr<const content::image> picture,
                           const cockpit_rect& window, std::span<const int> changing)
    : view_(std::move(view)), picture_(std::move(picture)), window_(window) {
    if (!view_ || !view_->image || view_->image->format != content::pixel_format::rgba8 ||
        !view_->image->valid() || !picture_ ||
        picture_->format != content::pixel_format::indexed8 || !picture_->valid()) {
        view_.reset();
        return;
    }
    std::array<std::uint8_t, 256> still;
    still.fill(1);
    for (const int entry : changing)
        if (entry >= 0 && entry < 256)
            still[static_cast<std::size_t>(entry)] = 0;
    through_.reserve(picture_->pixels.size());
    for (const auto entry : picture_->pixels)
        through_.push_back(still[entry]);
    // (The window holds the world, whatever the picture has there.)
    const auto& w = window_;
    for (int y = std::max(w.y, 0); y < std::min(w.y + w.h, picture_->height); ++y)
        for (int x = std::max(w.x, 0); x < std::min(w.x + w.w, picture_->width); ++x)
            through_[static_cast<std::size_t>(y) * static_cast<std::size_t>(picture_->width) +
                     static_cast<std::size_t>(x)] = 0;
}

void cockpit_view::lay_under(render::renderer& r, content::image& shown, int x, int y) {
    if (!seen_on(r) || shown.width != picture_->width || shown.height != picture_->height ||
        shown.pixels.size() != picture_->pixels.size())
        return;
    const int across = shown.width, down = shown.height;
    // Around the window, which the world fills: above it, below it, and at its sides.
    const int left = std::clamp(window_.x, 0, across), top = std::clamp(window_.y, 0, down);
    const int right = std::clamp(window_.x + window_.w, left, across),
              bottom = std::clamp(window_.y + window_.h, top, down);
    for (const auto& part : {render::rect{0, 0, across, top},
                             {0, bottom, across, down - bottom},
                             {0, top, left, bottom - top},
                             {right, top, across - right, bottom - top}}) {
        if (part.w <= 0 || part.h <= 0)
            continue;
        render::view cut;
        cut.origin_x = x + part.x, cut.origin_y = y + part.y;
        cut.max_x = part.w - 1, cut.max_y = part.h - 1;
        if (view_->clear_somewhere)
            r.draw_sprite(cut, -part.x, -part.y, *picture_);
        draw_view_over(r, view_->kept, view_->image.get(), {-part.x, -part.y, across, down}, cut);
    }
    for (int row = 0; row < down; ++row) {
        const auto first = static_cast<std::size_t>(row) * static_cast<std::size_t>(across);
        std::uint8_t* const now = shown.pixels.data() + first;
        const std::uint8_t* const was = picture_->pixels.data() + first;
        const std::uint8_t* const through = through_.data() + first;
        const bool beside = row >= top && row < bottom;
        for (int at = 0; at < across;) {
            // (0 is clear in a picture drawn, so what is live and in entry 0 is laid on in runs.)
            int end = at;
            while (end < across && now[end] == 0 && !(through[end] && was[end] == 0) &&
                   !(beside && end >= left && end < right))
                ++end;
            if (end > at) {
                r.fill_rect({}, {0, render::color_op::replace}, {x + at, y + row, end - at, 1});
                at = end;
                continue;
            }
            if (through[at] && now[at] == was[at])
                now[at] = 0;
            ++at;
        }
    }
}

} // namespace starspeed::games::screens
