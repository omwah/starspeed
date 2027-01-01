#include "games/common/screens/sprite_draw.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <span>

namespace starspeed::games::screens {

namespace {

/// `a` divided by `b` (above 0), rounded down.
int floor_div(long long a, long long b) {
    return static_cast<int>(a >= 0 ? a / b : -((-a + b - 1) / b));
}

/// Where the frame's top left corner lies from the place its origin is put, unscaled.
std::pair<int, int> corner_of(const animation::sprite_frame& f, bool flipped) {
    return {flipped ? -(f.w - 1 - f.origin_x) : -f.origin_x, -f.origin_y};
}

/// Draws `picture`, in full colour, its corner at (`left`, `top`) of the scene, in `light`, and at
/// another size with smooth edges. (A renderer of 256 colours is given the nearest of them.)
std::optional<render::rect> draw_placed(render::renderer& r, const render::view& v, int x, int y,
                                        int left, int top, const content::image& picture,
                                        bool flipped, sprite_scale scale, sprite_pictures& kept,
                                        const sprite_light* light) {
    // (The light last: it changes as a figure walks, and what it is laid on need not be made
    // again.)
    const auto as_drawn = [&](const content::image& plain) -> const content::image& {
        const auto& made = light ? kept.lit_of(plain, *light, r.palette()) : plain;
        return r.draws_full_colour() ? made : kept.entries_of(made, r.palette());
    };
    if (scale.num == scale.den || scale.num <= 0 || scale.den <= 0) {
        if (!flipped)
            return r.draw_sprite(v, x + left, y + top, as_drawn(picture));
        return r.draw_sprite_scaled(v, x + left, y + top, -picture.width, picture.height,
                                    as_drawn(picture));
    }
    const int k = r.pixels_per_unit();
    const auto& sized = kept.sized_of(picture, left, top, scale.num, scale.den, flipped, k);
    if (sized.picture.width <= 0 || sized.picture.height <= 0)
        return std::nullopt;
    return r.draw_sprite_scaled(v, x + sized.x, y + sized.y, sized.picture.width / k,
                                sized.picture.height / k, as_drawn(sized.picture));
}

/// Draws the frame `f` of `sheet`, in full colour, dyed by its mask.
std::optional<render::rect> draw_full(render::renderer& r, const render::view& v, int x, int y,
                                      int left, int top, const animation::sprite_sheet& sheet,
                                      const animation::sprite_frame& f, bool flipped,
                                      const sprite_dye* dye, sprite_scale scale,
                                      sprite_pictures& kept, const sprite_light* light) {
    const auto* picture = &f.picture;
    if (picture->width <= 0 || picture->height <= 0)
        return std::nullopt;
    // (Entries say nothing of a mask that has none.)
    if (dye && (sheet.palette || !dye->cloths.empty()))
        picture = &kept.dyed_of(f, *dye, mask_colours(sheet));
    left += flipped ? f.w - f.part_x - picture->width : f.part_x;
    return draw_placed(r, v, x, y, left, top + f.part_y, *picture, flipped, scale, kept, light);
}

/// Draws frame `frame` with its top left corner at (`left`, `top`) of the scene, unscaled, the
/// scene's corner at (`x`, `y`) of `v`, scaled.
std::optional<render::rect> draw_at(render::renderer& r, const render::view& v, int x, int y,
                                    int left, int top, const animation::sprite_sheet& sheet,
                                    int frame, bool flipped, const sprite_dye* dye,
                                    sprite_scale scale, sprite_pictures& kept,
                                    const sprite_light* light) {
    if (frame < 0 || static_cast<std::size_t>(frame) >= sheet.frames.size())
        return std::nullopt;
    const auto& f = sheet.drawn(frame);
    if (f.picture.format == content::pixel_format::rgba8)
        return draw_full(r, v, x, y, left, top, sheet, f, flipped, dye, scale, kept, light);
    const int x0 = x + scale.of(left), y0 = y + scale.of(top);
    const int w = scale.of(left + f.w) - scale.of(left);
    const int h = scale.of(top + f.h) - scale.of(top);
    if (w <= 0 || h <= 0)
        return std::nullopt;
    if (light) {
        const auto* made = &kept.lit_of(f.picture, *light, r.palette(), dye);
        if (!r.draws_full_colour())
            made = &kept.entries_of(*made, r.palette());
        return r.draw_sprite_scaled(v, x0, y0, flipped ? -w : w, h, *made);
    }
    if (dye)
        return r.draw_sprite_remapped(v, x0, y0, flipped ? -w : w, h, f.picture,
                                      std::span<const render::color_index, 256>(dye->table));
    if (!flipped && w == f.w && h == f.h)
        return r.draw_sprite(v, x0, y0, f.picture);
    return r.draw_sprite_scaled(v, x0, y0, flipped ? -w : w, h, f.picture);
}

} // namespace

std::optional<render::rect> draw_full_picture(render::renderer& r, const render::view& v, int x,
                                              int y, int left, int top,
                                              const content::image& picture, sprite_scale scale,
                                              sprite_pictures& kept) {
    return draw_placed(r, v, x, y, left, top, picture, false, scale, kept, nullptr);
}

int sprite_scale::of(int v) const {
    if (num == den || den <= 0)
        return v;
    return floor_div(static_cast<long long>(v) * num, den);
}

std::optional<render::rect> draw_sprite_frame(render::renderer& r, const render::view& v, int x,
                                              int y, const animation::sprite_sheet& sheet,
                                              int frame, bool flipped, const sprite_dye* dye,
                                              sprite_scale scale, sprite_pictures* kept) {
    if (frame < 0 || static_cast<std::size_t>(frame) >= sheet.frames.size())
        return std::nullopt;
    const auto [left, top] = corner_of(sheet.frames[static_cast<std::size_t>(frame)], flipped);
    sprite_pictures once;
    return draw_at(r, v, x, y, left, top, sheet, frame, flipped, dye, scale, kept ? *kept : once,
                   nullptr);
}

sprite_figure::sprite_figure(std::shared_ptr<const animation::sprite_sheet> sheet)
    : sheet_(std::move(sheet)), body_(sheet_), kept_(1 + sheet_->layers.size()) {
    for (const auto& l : sheet_->layers)
        layers_.emplace_back(l.sheet);
}

bool sprite_figure::show(std::string_view tag) {
    if (sheet_->tag_index(tag) < 0)
        return false;
    follow(std::string(tag));
    return true;
}

void sprite_figure::follow(const std::string& tag) {
    body_.play(tag);
    const auto& layers = sheet_->layers;
    for (std::size_t i = 0; i < layers.size(); ++i) {
        const auto named = layers[i].tags.find(tag);
        if (!layers_[i].play(named != layers[i].tags.end() ? named->second : tag))
            layers_[i] = animation::sprite_player(layers[i].sheet); // (its first frame, still)
    }
}

void sprite_figure::step() {
    // (A tag the body ends in, by `next`, is followed by its layers.)
    const int before = body_.tag();
    body_.step();
    ended_ = body_.ended();
    if (body_.tag() != before && body_.tag() >= 0) {
        follow(sheet_->tags[static_cast<std::size_t>(body_.tag())].name);
        return;
    }
    for (auto& l : layers_)
        l.step();
}

void sprite_figure::draw(render::renderer& r, const render::view& v, int x, int y, int origin_x,
                         int origin_y, sprite_scale scale, const sprite_dye* dye,
                         const sprite_light* light) const {
    if (light && light->none())
        light = nullptr;
    const auto& sheet = *sheet_;
    const int frame = body_.frame();
    if (static_cast<std::size_t>(frame) >= sheet.frames.size())
        return;
    const auto& f = sheet.frames[static_cast<std::size_t>(frame)];
    const bool flipped = body_.flipped();
    const auto [dx, dy] = corner_of(f, flipped);
    const int left = origin_x + dx, top = origin_y + dy;
    draw_at(r, v, x, y, left, top, sheet, frame, flipped, dye, scale, kept_, light);
    for (std::size_t i = 0; i < layers_.size(); ++i) {
        const auto& layer = sheet.layers[i];
        const auto at = sheet.point(layer.at_point, frame);
        if (!at || !layer.sheet)
            continue;
        const int px = flipped ? f.w - 1 - at->first : at->first;
        const auto& player = layers_[i];
        const int lf = player.frame();
        if (static_cast<std::size_t>(lf) >= layer.sheet->frames.size())
            continue;
        const bool lflip = flipped != player.flipped();
        const auto [ldx, ldy] = corner_of(layer.sheet->frames[static_cast<std::size_t>(lf)], lflip);
        draw_at(r, v, x, y, left + px + ldx, top + at->second + ldy, *layer.sheet, lf, lflip, dye,
                scale, kept_, light);
    }
}

std::optional<render::rect> sprite_figure::bounds(int origin_x, int origin_y) const {
    const int frame = body_.frame();
    if (frame < 0 || static_cast<std::size_t>(frame) >= sheet_->frames.size())
        return std::nullopt;
    const auto& f = sheet_->frames[static_cast<std::size_t>(frame)];
    const auto [dx, dy] = corner_of(f, body_.flipped());
    return render::rect{origin_x + dx, origin_y + dy, f.w, f.h};
}

bool sprite_figure::hits(int x, int y) const {
    return animation::sprite_hits(*sheet_, body_.frame(), body_.flipped(), x, y);
}

std::optional<std::pair<int, int>> sprite_figure::point(std::string_view name, int origin_x,
                                                        int origin_y) const {
    const int frame = body_.frame();
    if (frame < 0 || static_cast<std::size_t>(frame) >= sheet_->frames.size())
        return std::nullopt;
    const auto at = sheet_->point(name, frame);
    if (!at)
        return std::nullopt;
    const auto& f = sheet_->frames[static_cast<std::size_t>(frame)];
    const bool flipped = body_.flipped();
    const auto [dx, dy] = corner_of(f, flipped);
    const int px = flipped ? f.w - 1 - at->first : at->first;
    return std::pair{origin_x + dx + px, origin_y + dy + at->second};
}

std::string_view sprite_figure::tag() const {
    const int tag = body_.tag();
    return tag < 0 || static_cast<std::size_t>(tag) >= sheet_->tags.size()
               ? std::string_view()
               : std::string_view(sheet_->tags[static_cast<std::size_t>(tag)].name);
}

sprite_speaker_view::sprite_speaker_view(std::shared_ptr<const animation::sprite_speaker> speaker)
    : speaker_(std::move(speaker)), figure_(speaker_->sheet) {
    if (speaker_->live)
        live_ = speaker_->live();
    show(speaker_->idle);
}

void sprite_speaker_view::show(const std::string& tag) {
    if (!live_) {
        figure_.show(tag);
        return;
    }
    if (figure_.tag() == tag && !figure_.body().finished())
        return;
    const int gone = figure_.body().ticks_in_tag();
    if (figure_.show(tag))
        live_->play(figure_.body().tag(), gone);
}

void sprite_speaker_view::speak(int letters) {
    talk_left_ = speaker_->talk_ticks(letters);
    // (Words that take no time to say, with a 'least' of 0, are not talked: it rests.)
    show(talk_left_ > 0 ? speaker_->talk : speaker_->idle);
}

void sprite_speaker_view::speak(std::string_view words) {
    speak(spoken_letters(words));
    if (live_)
        live_->say(words, talk_left_);
}

void sprite_speaker_view::step() {
    if (talk_left_ > 0 && --talk_left_ == 0)
        show(speaker_->idle);
    figure_.step();
    if (live_)
        live_->step();
}

void sprite_speaker_view::draw(render::renderer& r, const render::view& v, int x, int y,
                               sprite_scale scale, const speaker_stage* stage) const {
    if (!live_) {
        figure_.draw(r, v, x, y, speaker_->at_x, speaker_->at_y, scale);
        return;
    }
    speaker_stage own;
    if (!stage) {
        const auto [w, h] = space();
        own.area = {x, y, scale.of(w), scale.of(h)};
        own.across = w;
        stage = &own;
    }
    live_->draw(r, v, *stage, figure_.body().ticks_in_tag());
}

std::pair<int, int> sprite_speaker_view::space() const {
    if (speaker_->space_w > 0 && speaker_->space_h > 0)
        return {speaker_->space_w, speaker_->space_h};
    const auto& f = speaker_->sheet->frames.front();
    return {std::max(1, speaker_->at_x - f.origin_x + f.w),
            std::max(1, speaker_->at_y - f.origin_y + f.h)};
}

int spoken_letters(std::string_view words) {
    return static_cast<int>(std::ranges::count_if(
        words, [](char c) { return !std::isspace(static_cast<unsigned char>(c)); }));
}

} // namespace starspeed::games::screens
