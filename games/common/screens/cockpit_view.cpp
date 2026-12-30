#include "games/common/screens/cockpit_view.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <utility>

namespace starspeed::games::screens {

namespace {

/// A picture of one pixel that darkens what it is laid over.
std::shared_ptr<const content::image> shadow() {
    static const auto made = [] {
        auto out = std::make_shared<content::image>();
        out->width = out->height = 1;
        out->format = content::pixel_format::rgba8;
        out->pixels = {0, 0, 0, 170};
        return out;
    }();
    return made;
}

} // namespace

std::vector<int> glow_levels(const cockpit_layout& layout, const flight::palette_cycle& cycle,
                             const flight::palette_blink& blink) {
    std::vector<int> out;
    out.reserve(layout.glows.size());
    for (const auto& glow : layout.glows)
        out.push_back(glow.light == cockpit_glow::kind::run
                          ? cycle.level(glow.step)
                          : blink.level(static_cast<int>(glow.light) - 1));
    return out;
}

cockpit_picture::cockpit_picture(std::shared_ptr<const content::image> of, bool by_itself)
    : image(std::move(of)), alone(by_itself) {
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
    // (The companion of a picture that is alone has none of its own that change.)
    for (const int entry : view_->alone ? std::span<const int>() : changing)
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
    if (!r.draws_full_colour()) {
        put_in_entries(r, shown);
        return;
    }
    if (!seen_on(r) || shown.width != picture_->width || shown.height != picture_->height ||
        shown.pixels.size() != picture_->pixels.size()) {
        draw_glows(r, x, y);
        return;
    }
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
        if (view_->clear_somewhere && view_->alone)
            r.fill_rect({}, {0, render::color_op::replace},
                        {x + part.x, y + part.y, part.w, part.h});
        else if (view_->clear_somewhere)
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
    for (const auto& p : pieces_)
        if (!p.over)
            draw_piece(r, p, x, y);
    draw_glows(r, x, y);
}

void cockpit_view::lay_over(render::renderer& r, int x, int y) {
    // (Under a picture in entries nothing in full colour is seen: what goes under it is in it.)
    const bool full = r.draws_full_colour();
    if (full)
        for (const auto& p : pieces_)
            if (p.over || !seen_on(r))
                draw_piece(r, p, x, y);
    if (!full)
        draw_glows(r, x, y);
}

void cockpit_view::draw_piece(render::renderer& r, const piece& p, int x, int y) {
    if (!p.from || p.at.w <= 0 || p.at.h <= 0)
        return;
    render::view cut;
    const auto& w = p.within;
    cut.origin_x = x + w.x, cut.origin_y = y + w.y;
    if (w.w > 0 && w.h > 0)
        cut.max_x = w.w - 1, cut.max_y = w.h - 1;
    picture_look look;
    look.how = picture_look::fit::stretch;
    look.part = p.cut;
    look.strength = p.strength;
    cut_.draw(r, *p.from, {p.at.x - w.x, p.at.y - w.y, p.at.w, p.at.h}, look, cut);
}

void cockpit_view::draw_glows(render::renderer& r, int x, int y) {
    for (std::size_t i = 0; i < glows_.size() && i < levels_.size(); ++i) {
        // (In twentieths, so that each picture is made at a few strengths only.)
        auto& glow = glows_[i];
        glow.strength = (std::clamp(levels_[i], 0, 100) + 2) / 5 * 5;
        if (glow.strength > 0)
            draw_piece(r, glow, x, y);
    }
}

// Each piece in the entries nearest to it: one that goes under what is drawn in the palette's
// colours is put only where nothing is drawn.
void cockpit_view::put_in_entries(render::renderer& r, content::image& shown) {
    for (const auto& p : pieces_) {
        if (!p.from || p.at.w <= 0 || p.at.h <= 0)
            continue;
        const auto [made, fresh] = entries_.try_emplace(p.from.get());
        if (fresh)
            made->second = entries_nearest(*p.from, r.palette(), {});
        const auto& from = made->second;
        const cockpit_rect within =
            p.within.w > 0 ? p.within : cockpit_rect{0, 0, shown.width, shown.height};
        const int left = std::max({p.at.x, within.x, 0}), top = std::max({p.at.y, within.y, 0});
        const int right = std::min({p.at.x + p.at.w, within.x + within.w, shown.width}),
                  bottom = std::min({p.at.y + p.at.h, within.y + within.h, shown.height});
        for (int y = top; y < bottom; ++y)
            for (int x = left; x < right; ++x) {
                const int cut_x = p.cut.x + (x - p.at.x) * p.cut.w / p.at.w,
                          cut_y = p.cut.y + (y - p.at.y) * p.cut.h / p.at.h;
                if (cut_x < 0 || cut_y < 0 || cut_x >= from.width || cut_y >= from.height)
                    continue;
                const auto entry = p.from == shadow()
                                       ? std::uint8_t{0}
                                       : from.pixels[static_cast<std::size_t>(cut_y) *
                                                         static_cast<std::size_t>(from.width) +
                                                     static_cast<std::size_t>(cut_x)];
                const auto at =
                    static_cast<std::size_t>(y) * static_cast<std::size_t>(shown.width) +
                    static_cast<std::size_t>(x);
                if (entry == 0 && p.from != shadow())
                    continue;
                if (p.over || !picture_ || at >= picture_->pixels.size() ||
                    shown.pixels[at] == picture_->pixels[at])
                    shown.pixels[at] = entry;
            }
    }
}

void cockpit_view::lay_own_piece(const cockpit_rect& cut, int x, int y,
                                 const cockpit_rect& within) {
    if (!view_ || !view_->image || !picture_ || picture_->width <= 0 || picture_->height <= 0)
        return;
    // (The picture may have several pixels to a unit.)
    const auto& from = *view_->image;
    const auto across = [&](int n) { return n * from.width / picture_->width; };
    const auto down = [&](int n) { return n * from.height / picture_->height; };
    piece p;
    p.from = view_->image;
    p.cut = {across(cut.x), down(cut.y), across(cut.x + cut.w) - across(cut.x),
             down(cut.y + cut.h) - down(cut.y)};
    p.at = {x, y, cut.w, cut.h};
    p.within = within;
    // (What of the cut is outside the picture is not there to be drawn.)
    if (p.cut.x < 0 || p.cut.y < 0 || p.cut.x + p.cut.w > from.width ||
        p.cut.y + p.cut.h > from.height || p.cut.w <= 0 || p.cut.h <= 0)
        return;
    lay_piece(std::move(p));
}

void cockpit_view::shade(const cockpit_rect& part) {
    lay_piece({.from = shadow(), .cut = {0, 0, 1, 1}, .at = part});
}

void cockpit_view::set_glows(const cockpit_layout& layout,
                             std::vector<std::shared_ptr<const content::image>> pictures) {
    glows_.clear();
    for (std::size_t i = 0; i < layout.glows.size(); ++i) {
        const auto& glow = layout.glows[i];
        piece p;
        if (i < pictures.size() && pictures[i] && pictures[i]->valid() &&
            pictures[i]->format == content::pixel_format::rgba8) {
            p.from = std::move(pictures[i]);
            p.cut = {0, 0, p.from->width, p.from->height};
            p.at = glow.at;
            if (p.at.w <= 0 || p.at.h <= 0)
                p.at.w = p.from->width, p.at.h = p.from->height;
        }
        glows_.push_back(std::move(p));
    }
}

} // namespace starspeed::games::screens
