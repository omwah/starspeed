#pragma once

#include "render/renderer.h"

#include <memory>
#include <vector>

namespace starspeed::render {

/// The default renderer: pages of palette indices, 256 colours, a pixel to a unit of the screen's
/// space.
class indexed_renderer final : public renderer {
public:
    explicit indexed_renderer(const core::layout_space& space = {});

    int width() const { return width_; }
    int height() const { return height_; }

    void begin_frame(const core::layout_space& space) override;

    page_id create_page() override;
    void destroy_page(page_id page) override;
    void clear(page_id page, const ink& color) override;
    void show(page_id page) override;
    void swap_with_screen(page_id page) override;

    void set_palette(int first, std::span<const content::rgb> colors) override;
    const content::palette& palette() const override { return palette_; }
    std::bitset<256> entries_shown() const override;

    color_index get_pixel(page_id page, int x, int y) const override;
    void plot(const view& v, const pen& p, int x, int y) override;
    void line(const view& v, const pen& p, int x0, int y0, int x1, int y1) override;
    void fill_spans(const view& v, const ink& color, int y0, int y1,
                    std::span<const std::uint16_t> left,
                    std::span<const std::uint16_t> right) override;
    void fill_rect(const view& v, const pen& p, const rect& r) override;
    void replace_color(const view& v, const rect& r, const ink& from, const ink& to) override;
    void copy_rect(const view& src, int sx, int sy, int w, int h, const view& dst, int dx,
                   int dy) override;

    std::optional<rect> draw_sprite(const view& v, int x, int y,
                                    const content::image& sprite) override;
    std::optional<rect> draw_sprite_scaled(const view& v, int x, int y, int w, int h,
                                           const content::image& sprite) override;

    int draw_text(const view& v, const content::font& font, text_style& style, int x, int y,
                  std::string_view text, unsigned clipping = clip_all) override;
    int text_width(const content::font& font, std::string_view text) const override;

    const content::image& screen_image() override;
    content::image snapshot() override { return screen_image(); }

    /// Direct access to a page's pixels (row-major, the page's width to a row), for tests and the
    /// presenter.
    std::span<std::uint8_t> pixels(page_id page);
    std::span<const std::uint8_t> pixels(page_id page) const;

private:
    struct page_data {
        int width, height;
        std::vector<std::uint8_t> pixels;
    };
    page_data& page(page_id id);
    const page_data& page(page_id id) const;
    static void apply(std::uint8_t& dst, const pen& p);
    /// `p` with a colour of its own in the entry nearest it.
    pen in_entries(const pen& p) const;
    void put(page_data& pg, int x, int y, const pen& p);
    /// A new, empty page of the size in force.
    std::unique_ptr<page_data> blank() const;
    /// Copies what of `from` fits on `to`.
    static void copy_page(const page_data& from, page_data& to);
    /// `v` with its extents told in pixels of its page.
    view sized(view v) const;

    int width_, height_;

    std::vector<std::unique_ptr<page_data>> pages_; // null = destroyed; index 0 is the screen
    content::palette palette_{};
    content::image screen_image_;
};

} // namespace starspeed::render
