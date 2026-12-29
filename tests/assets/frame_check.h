#pragma once
/// A check that a frame told in its layers comes out as the picture drawn at once: a renderer that
/// draws everything on two two-plane renderers, one that keeps the layer of meshes with the frame
/// (as the game's does) and one that draws it at once, and a presentation that makes it in place
/// of the two-plane renderer of the presentation it wraps.

#include "games/common/present/presentation.h"
#include "render/frame.h"
#include "render/two_plane_renderer.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::test {

/// What the twin renderer found: how many pictures it compared, how many had a layer kept, and
/// the first few that differed (the call, and where).
struct frame_check_log {
    int pictures = 0;
    int layered = 0;     ///< pictures whose frame had a layer of meshes kept
    int with_over = 0;   ///< of those, pictures with something drawn over the layer
    int with_blends = 0; ///< of those, pictures with colours waiting on what is under them
    int carried = 0;     ///< pictures made from a frame that began in the picture before
    int worlds = 0;      ///< pictures whose frame had the world's brushes kept
    int effects = 0;     ///< pictures whose frame had effects kept over its layer
    /// Whether the renderer that keeps layers keeps the world's brushes and the effects too (as
    /// the game's does); read when the renderers are made.
    bool brushes = true;
    std::vector<std::string> differences;
    std::string where; ///< what is being drawn, for the differences
    /// Called with each frame and the software executor's picture of it, before the frame is
    /// made whole or carried on (none: nothing more is checked).
    std::function<void(const render::frame&, const content::image&)> also;

    void differ(const std::string& what) {
        if (differences.size() < 10)
            differences.push_back(where + ": " + what);
    }
};

/// The colour of a picture's pixel, for a message: its four bytes, or its index and what the
/// palette shows for it.
inline std::string colour_at(const content::image& of, std::size_t pixel) {
    const auto four = [](int r, int g, int b) {
        return std::to_string(r) + ", " + std::to_string(g) + ", " + std::to_string(b);
    };
    if (of.format == content::pixel_format::rgba8) {
        const auto* c = &of.pixels[pixel * 4];
        return "(" + four(c[0], c[1], c[2]) + ", " + std::to_string(c[3]) + ")";
    }
    const auto index = of.pixels[pixel];
    if (!of.pal)
        return "index " + std::to_string(index);
    const auto shown = of.pal->colors[index];
    return "index " + std::to_string(index) + " (" + four(shown.r, shown.g, shown.b) + ")";
}

/// Where two pictures differ: the first such pixel, how many pixels differ and the two colours
/// at the first; empty where they are the same.
inline std::string first_difference(const content::image& a, const content::image& b) {
    if (a.width != b.width || a.height != b.height || a.format != b.format)
        return "sizes " + std::to_string(a.width) + "x" + std::to_string(a.height) + " and " +
               std::to_string(b.width) + "x" + std::to_string(b.height);
    if (a.pal.has_value() != b.pal.has_value() ||
        (a.pal && b.pal && a.pal->colors != b.pal->colors))
        return "palettes";
    if (a.pixels.size() != b.pixels.size())
        return "pixel counts";
    const std::size_t bytes = a.format == content::pixel_format::rgba8 ? 4 : 1;
    std::size_t first = 0, differing = 0;
    for (std::size_t pixel = 0; pixel * bytes + bytes <= a.pixels.size(); ++pixel) {
        const auto at = static_cast<std::ptrdiff_t>(pixel * bytes);
        if (std::equal(a.pixels.begin() + at,
                       a.pixels.begin() + at + static_cast<std::ptrdiff_t>(bytes),
                       b.pixels.begin() + at))
            continue;
        if (differing++ == 0)
            first = pixel;
    }
    if (differing == 0)
        return {};
    const auto across = static_cast<std::size_t>(std::max(1, a.width));
    return "pixel (" + std::to_string(first % across) + ", " + std::to_string(first / across) +
           "), " + std::to_string(differing) + " pixels differ, " + colour_at(a, first) +
           " against " + colour_at(b, first);
}

/// Draws on two two-plane renderers alike: `kept` keeps a layer of meshes with the frame,
/// `at_once` draws it at once. Every picture asked for is compared three ways: the software
/// executor's picture of the frame `kept` tells, `at_once`'s picture, and (every other picture,
/// so that a frame is also carried into the next picture unmade) `kept`'s own.
class twin_renderer final : public render::renderer {
public:
    twin_renderer(std::unique_ptr<render::two_plane_renderer> kept,
                  std::unique_ptr<render::two_plane_renderer> at_once, frame_check_log& log)
        : kept_(std::move(kept)), at_once_(std::move(at_once)), log_(log) {
        kept_->set_layers_kept(true);
        kept_->set_brushes_kept(log.brushes);
        at_once_->set_layers_kept(false);
    }

    void begin_frame(const core::layout_space& space) override {
        kept_->begin_frame(space);
        at_once_->begin_frame(space);
    }
    render::page_id create_page() override {
        const auto page = kept_->create_page();
        if (at_once_->create_page() != page)
            log_.differ("create_page");
        return page;
    }
    void destroy_page(render::page_id page) override {
        kept_->destroy_page(page);
        at_once_->destroy_page(page);
    }
    void clear(render::page_id page, render::color_index color) override {
        kept_->clear(page, color);
        at_once_->clear(page, color);
    }
    void show(render::page_id page) override {
        kept_->show(page);
        at_once_->show(page);
    }
    void swap_with_screen(render::page_id page) override {
        kept_->swap_with_screen(page);
        at_once_->swap_with_screen(page);
    }
    void set_palette(int first, std::span<const content::rgb> colors) override {
        kept_->set_palette(first, colors);
        at_once_->set_palette(first, colors);
    }
    const content::palette& palette() const override { return kept_->palette(); }
    render::color_index get_pixel(render::page_id page, int x, int y) const override {
        const auto got = kept_->get_pixel(page, x, y);
        if (at_once_->get_pixel(page, x, y) != got)
            log_.differ("get_pixel");
        return got;
    }
    void plot(const render::view& v, const render::pen& p, int x, int y) override {
        kept_->plot(v, p, x, y);
        at_once_->plot(v, p, x, y);
    }
    void line(const render::view& v, const render::pen& p, int x0, int y0, int x1,
              int y1) override {
        kept_->line(v, p, x0, y0, x1, y1);
        at_once_->line(v, p, x0, y0, x1, y1);
    }
    void fill_spans(const render::view& v, render::color_index color, int y0, int y1,
                    std::span<const std::uint16_t> left,
                    std::span<const std::uint16_t> right) override {
        kept_->fill_spans(v, color, y0, y1, left, right);
        at_once_->fill_spans(v, color, y0, y1, left, right);
    }
    void fill_rect(const render::view& v, const render::pen& p, const render::rect& r) override {
        kept_->fill_rect(v, p, r);
        at_once_->fill_rect(v, p, r);
    }
    void replace_color(const render::view& v, const render::rect& r, render::color_index from,
                       render::color_index to) override {
        kept_->replace_color(v, r, from, to);
        at_once_->replace_color(v, r, from, to);
    }
    void copy_rect(const render::view& src, int sx, int sy, int w, int h, const render::view& dst,
                   int dx, int dy) override {
        kept_->copy_rect(src, sx, sy, w, h, dst, dx, dy);
        at_once_->copy_rect(src, sx, sy, w, h, dst, dx, dy);
    }
    std::optional<render::rect> draw_sprite(const render::view& v, int x, int y,
                                            const content::image& sprite) override {
        const auto drawn = kept_->draw_sprite(v, x, y, sprite);
        if (at_once_->draw_sprite(v, x, y, sprite) != drawn)
            log_.differ("draw_sprite's answer");
        return drawn;
    }
    std::optional<render::rect> draw_sprite_scaled(const render::view& v, int x, int y, int w,
                                                   int h, const content::image& sprite) override {
        const auto drawn = kept_->draw_sprite_scaled(v, x, y, w, h, sprite);
        if (at_once_->draw_sprite_scaled(v, x, y, w, h, sprite) != drawn)
            log_.differ("draw_sprite_scaled's answer");
        return drawn;
    }
    int draw_text(const render::view& v, const content::font& font, render::text_style& style,
                  int x, int y, std::string_view text, unsigned clipping) override {
        auto other = style;
        const int to = kept_->draw_text(v, font, style, x, y, text, clipping);
        if (at_once_->draw_text(v, font, other, x, y, text, clipping) != to)
            log_.differ("draw_text's answer");
        return to;
    }
    int text_width(const content::font& font, std::string_view text) const override {
        return kept_->text_width(font, text);
    }
    void place_layer(const render::view& v, int x, int y, int w, int h,
                     render::mesh_layer& layer) override {
        // (Its passes are drawn on a copy for the one that draws it at once.)
        auto copy = layer;
        at_once_->place_layer(v, x, y, w, h, copy);
        kept_->place_layer(v, x, y, w, h, layer);
    }
    render::frame describe_frame() override { return kept_->describe_frame(); }
    bool draws_full_colour() const override { return kept_->draws_full_colour(); }
    int pixels_per_unit() const override { return kept_->pixels_per_unit(); }
    bool keeps_brushes() const override { return kept_->keeps_brushes(); }
    void keep_world(render::world_brushes& w) override {
        // (The one that draws at once is given a copy: the kept one may exchange it.)
        auto copy = w;
        at_once_->keep_world(copy);
        kept_->keep_world(w);
    }
    bool keep_effect(const render::view& v, const render::pen& p, int x0, int y0, int x1, int y1,
                     bool line, int shift_x, int shift_y) override {
        if (!kept_->keep_effect(v, p, x0, y0, x1, y1, line, shift_x, shift_y))
            return false;
        if (line)
            at_once_->line(v, p, x0, y0, x1, y1);
        else
            at_once_->plot(v, p, x0, y0);
        return true;
    }
    content::image snapshot() override {
        auto shot = kept_->snapshot();
        if (const auto d = first_difference(shot, at_once_->snapshot()); !d.empty())
            log_.differ("snapshot: " + d);
        return shot;
    }
    const content::image& screen_image() override {
        ++log_.pictures;
        const auto frame = kept_->describe_frame();
        if (frame.world)
            ++log_.worlds;
        if (frame.effects)
            ++log_.effects;
        if (frame.meshes) {
            ++log_.layered;
            if (frame.over_top < frame.over_bottom)
                ++log_.with_over;
            if (!frame.blends.empty())
                ++log_.with_blends;
            if (carrying_)
                ++log_.carried;
        }
        // (The layer as it was told, for drawing it again should the pictures differ: `also`
        // may draw its passes on the layer itself.)
        std::optional<render::mesh_layer> told;
        if (frame.meshes)
            told = *frame.meshes;
        render::execute_software(frame, picture_);
        if (log_.also)
            log_.also(frame, picture_);
        const auto& drawn = at_once_->screen_image();
        if (const auto d = first_difference(picture_, drawn); !d.empty())
            log_.differ("picture " + std::to_string(log_.pictures) + ": the frame executed: " + d +
                        "; " + drawn_again(frame, told, drawn));
        // (Every other picture the kept renderer makes its own; the others leave its frame to be
        // drawn on in the next.)
        carrying_ = !carrying_;
        if (!carrying_) {
            if (const auto d = first_difference(kept_->screen_image(), drawn); !d.empty())
                log_.differ("the kept renderer's picture: " + d);
        }
        return picture_;
    }

private:
    /// What executing `frame` once more gives, its layer drawn again from `told`: which of the
    /// two pictures that differed it agrees with.
    std::string drawn_again(render::frame frame, std::optional<render::mesh_layer>& told,
                            const content::image& drawn) const {
        if (!told)
            return "no layer of meshes to draw again";
        frame.meshes = &*told;
        content::image again;
        render::execute_software(frame, again);
        const auto as_first = first_difference(again, picture_);
        if (as_first.empty())
            return "drawn again, the layer agrees with the frame executed first";
        if (first_difference(again, drawn).empty())
            return "drawn again, the layer agrees with the picture drawn at once";
        return "drawn again, the layer agrees with neither (against the first: " + as_first + ")";
    }

    std::unique_ptr<render::two_plane_renderer> kept_, at_once_;
    frame_check_log& log_;
    content::image picture_;
    bool carrying_ = false;
};

/// The presentation `below`, whose two-plane renderers are twins (see `twin_renderer`).
class frame_check_presentation final : public games::present::presentation {
public:
    frame_check_presentation(std::unique_ptr<games::present::presentation> below,
                             frame_check_log& log)
        : below_(std::move(below)), log_(log) {}

    std::unique_ptr<render::renderer> make_renderer() override {
        auto one = below_->make_renderer();
        auto* kept = dynamic_cast<render::two_plane_renderer*>(one.get());
        if (!kept)
            return one;
        auto two = below_->make_renderer();
        auto* at_once = dynamic_cast<render::two_plane_renderer*>(two.get());
        if (!at_once)
            return one;
        (void)one.release();
        (void)two.release();
        return std::make_unique<twin_renderer>(std::unique_ptr<render::two_plane_renderer>(kept),
                                               std::unique_ptr<render::two_plane_renderer>(at_once),
                                               log_);
    }
    int pixels_per_unit(const core::layout_space& space) const override {
        return below_->pixels_per_unit(space);
    }
    std::unique_ptr<games::present::model_painter>
    make_painter(const games::space3d::trig& trig) override {
        return below_->make_painter(trig);
    }
    bool wants_gpu() const override { return below_->wants_gpu(); }
    bool draws_meshes() const override { return below_->draws_meshes(); }
    void show_surface_detail(std::optional<bool> shown) override {
        below_->show_surface_detail(shown);
    }
    void show_glass(std::optional<bool> shown) override { below_->show_glass(shown); }
    void use_gpu(std::shared_ptr<render::gpu_surface> gpu) override {
        below_->use_gpu(std::move(gpu));
    }

private:
    std::unique_ptr<games::present::presentation> below_;
    frame_check_log& log_;
};

} // namespace starspeed::test
