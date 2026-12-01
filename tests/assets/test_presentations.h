#pragma once
/// Presentations for tests of the seams: one whose picture is several pixels to a unit, and
/// painters that note what they are asked to draw.

#include "games/common/present/presentation.h"
#include "render/indexed_renderer.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::test {

/// A renderer whose picture is `per_unit` pixels to a unit: it draws a pixel to a unit and shows
/// each as a block.
class scaled_renderer final : public render::renderer {
public:
    explicit scaled_renderer(int per_unit) : per_unit_(per_unit) {}

    void begin_frame(const core::layout_space& space) override { below_.begin_frame(space); }
    render::page_id create_page() override { return below_.create_page(); }
    void destroy_page(render::page_id page) override { below_.destroy_page(page); }
    void clear(render::page_id page, render::color_index color) override {
        below_.clear(page, color);
    }
    void show(render::page_id page) override { below_.show(page); }
    void swap_with_screen(render::page_id page) override { below_.swap_with_screen(page); }
    void set_palette(int first, std::span<const content::rgb> colors) override {
        below_.set_palette(first, colors);
    }
    const content::palette& palette() const override { return below_.palette(); }
    render::color_index get_pixel(render::page_id page, int x, int y) const override {
        return below_.get_pixel(page, x, y);
    }
    void plot(const render::view& v, const render::pen& p, int x, int y) override {
        below_.plot(v, p, x, y);
    }
    void line(const render::view& v, const render::pen& p, int x0, int y0, int x1,
              int y1) override {
        below_.line(v, p, x0, y0, x1, y1);
    }
    void fill_spans(const render::view& v, render::color_index color, int y0, int y1,
                    std::span<const std::uint16_t> left,
                    std::span<const std::uint16_t> right) override {
        below_.fill_spans(v, color, y0, y1, left, right);
    }
    void fill_rect(const render::view& v, const render::pen& p, const render::rect& r) override {
        below_.fill_rect(v, p, r);
    }
    void replace_color(const render::view& v, const render::rect& r, render::color_index from,
                       render::color_index to) override {
        below_.replace_color(v, r, from, to);
    }
    void copy_rect(const render::view& src, int sx, int sy, int w, int h, const render::view& dst,
                   int dx, int dy) override {
        below_.copy_rect(src, sx, sy, w, h, dst, dx, dy);
    }
    std::optional<render::rect> draw_sprite(const render::view& v, int x, int y,
                                            const content::image& sprite) override {
        return below_.draw_sprite(v, x, y, sprite);
    }
    std::optional<render::rect> draw_sprite_scaled(const render::view& v, int x, int y, int w,
                                                   int h, const content::image& sprite) override {
        return below_.draw_sprite_scaled(v, x, y, w, h, sprite);
    }
    int draw_text(const render::view& v, const content::font& font, render::text_style& style,
                  int x, int y, std::string_view text, unsigned clipping) override {
        return below_.draw_text(v, font, style, x, y, text, clipping);
    }
    int text_width(const content::font& font, std::string_view text) const override {
        return below_.text_width(font, text);
    }
    content::image snapshot() override { return below_.snapshot(); }
    const content::image& screen_image() override {
        const auto& units = below_.screen_image();
        picture_ = units;
        picture_.width = units.width * per_unit_;
        picture_.height = units.height * per_unit_;
        picture_.pixels.resize(static_cast<std::size_t>(picture_.width) *
                               static_cast<std::size_t>(picture_.height));
        for (int y = 0; y < picture_.height; ++y)
            for (int x = 0; x < picture_.width; ++x)
                picture_
                    .pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(picture_.width) +
                            static_cast<std::size_t>(x)] =
                    units.pixels[static_cast<std::size_t>(y / per_unit_) *
                                     static_cast<std::size_t>(units.width) +
                                 static_cast<std::size_t>(x / per_unit_)];
        return picture_;
    }

private:
    int per_unit_;
    render::indexed_renderer below_;
    content::image picture_;
};

/// A painter that notes each model it is asked for, and passes it on.
class recording_painter final : public games::present::model_painter {
public:
    recording_painter(std::unique_ptr<games::present::model_painter> below,
                      std::vector<std::string>& drawn)
        : below_(std::move(below)), drawn_(drawn) {}
    void begin(const games::present::view3d& view, games::present::paint_target target) override {
        below_->begin(view, target);
    }
    void draw(const games::present::draw_object& object) override {
        std::string line = std::string(object.model.catalog) + " " +
                           std::to_string(object.model.object) + " " + std::to_string(object.x) +
                           " " + std::to_string(object.y) + " " + std::to_string(object.z) +
                           (object.lit ? " lit" : "") + (object.plain ? " plain" : "") + " turned";
        for (const auto& row : object.orientation)
            for (const auto value : row)
                line += " " + std::to_string(value);
        line += " parts";
        for (const auto value : object.animation)
            line += " " + std::to_string(value);
        drawn_.push_back(std::move(line));
        below_->draw(object);
    }
    void end() override { below_->end(); }

private:
    std::unique_ptr<games::present::model_painter> below_;
    std::vector<std::string>& drawn_;
};

/// The presentation underneath with `per_unit` pixels to a unit, noting in `drawn` the models it is
/// asked for.
class test_presentation final : public games::present::presentation {
public:
    test_presentation(std::unique_ptr<games::present::presentation> below, int per_unit,
                      std::vector<std::string>& drawn)
        : below_(std::move(below)), per_unit_(per_unit), drawn_(drawn) {}
    std::unique_ptr<render::renderer> make_renderer() override {
        if (per_unit_ == 1)
            return below_->make_renderer();
        return std::make_unique<scaled_renderer>(per_unit_);
    }
    int pixels_per_unit(const core::layout_space&) const override { return per_unit_; }
    std::unique_ptr<games::present::model_painter>
    make_painter(const games::space3d::trig& trig) override {
        return std::make_unique<recording_painter>(below_->make_painter(trig), drawn_);
    }

private:
    std::unique_ptr<games::present::presentation> below_;
    int per_unit_;
    std::vector<std::string>& drawn_;
};

} // namespace starspeed::test
