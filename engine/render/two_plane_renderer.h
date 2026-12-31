#pragma once

#include "render/frame.h"
#include "render/renderer.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::render {

/// A frame's two planes and which one each pixel shows, at a renderer's pixels: what a screen
/// keeps of a picture to put it back, or to dissolve another over it.
struct frame_planes {
    int width = 0, height = 0;         ///< in pixels
    std::vector<std::uint8_t> index;   ///< a palette index for each pixel
    std::vector<std::uint8_t> indexed; ///< 1 where the pixel shows its index, 0 its colour
    std::vector<std::uint8_t> rgba;    ///< four bytes for each pixel: r, g, b, a
    content::palette pal{};            ///< the palette in force when they were kept

    /// The pixels all three planes hold (fewer than `width` x `height` if they were cut short).
    std::size_t pixel_count() const;
    /// Pixel `at` (row-major) of `from` copied here: its index, its colour and which it shows. A
    /// pixel either does not hold is left.
    void copy_pixel(const frame_planes& from, std::size_t at) {
        if (at >= pixel_count() || at >= from.pixel_count())
            return;
        index[at] = from.index[at];
        indexed[at] = from.indexed[at];
        for (std::size_t c = 0; c < 4; ++c)
            rgba[at * 4 + c] = from.rgba[at * 4 + c];
    }
    /// The frame as it is shown: each pixel in its palette colour or its own, fully opaque
    /// (black where the planes hold none).
    content::image composite() const;
    /// The same, into `out`: its pixels are kept (resized, and all written), so that a frame made
    /// after another does not make its picture afresh.
    void composite_into(content::image& out) const;
};

/// The truecolour renderer: pictures of any size, `pixels_per_unit` pixels to a unit of the
/// screen's space each way, each page with two planes.
///
/// - The **index plane** takes everything drawn by palette index (pens, lines, spans, text,
///   indexed pictures). It is shown through the current palette when the frame is composited, so
///   every palette effect (cycles, fades, `set_palette`, `replace_color`) works as it does on the
///   indexed renderer.
/// - The **RGBA plane** takes RGBA pictures (and the 3D layer a mesh painter draws).
///
/// Each pixel shows the plane that drew it last: drawing by index marks it indexed, drawing an
/// RGBA picture over it clears the mark. Index 0 of an indexed picture and alpha 0 of an RGBA one
/// are transparent; an RGBA pixel partly transparent is blended with what is shown there then,
/// and so no longer follows the palette.
///
/// What is drawn in units is drawn a block of pixels to a unit, so the picture reduced by
/// `pixels_per_unit` is the indexed renderer's: at 1 the index plane is the indexed renderer's
/// picture exactly. Finer than a unit are pictures drawn stretched (sampled at the picture's
/// pixels), fonts whose `detail` is above 1, and an RGBA layer drawn stretched to its view.
class two_plane_renderer final : public renderer {
public:
    /// The most pixels to a unit, each way; more are taken as this many.
    static constexpr int max_pixels_per_unit = 16;
    /// The most a page's planes may take, in bytes (six a pixel).
    static constexpr std::size_t max_page_bytes = std::size_t{256} << 20;

    /// `pixels_per_unit` is kept to 1 to `max_pixels_per_unit`, and a size below 0 taken as 0. A
    /// space whose page would take more than `max_page_bytes` is refused (`std::length_error`),
    /// here and by `begin_frame`.
    explicit two_plane_renderer(int pixels_per_unit = 1, const core::layout_space& space = {});

    /// Whether a soft font (`content::font::soft`) is drawn with blended edges (the default) or as
    /// its bits, as any other font is.
    void set_soft_text(bool on) { soft_text_ = on; }
    bool soft_text() const { return soft_text_; }

    /// Pixels of the picture to a unit, each way (as the last frame began).
    int pixels_per_unit() const override { return k_; }

    /// Chooses the pixels to a unit for each space a frame begins in, in place of the one given at
    /// construction (kept to 1 to `max_pixels_per_unit`; none: that one stays). When a frame begins
    /// with a different answer, every page is made again, blank, at the new size.
    using unit_rule = std::function<int(const core::layout_space&)>;
    void set_unit_rule(unit_rule rule) { rule_ = std::move(rule); }
    /// The screen's size in units.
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
    void set_free_entry(int entry, const content::rgb& colour) override;

    color_index get_pixel(page_id page, int x, int y) const override;
    void plot(const view& v, const pen& p, int x, int y) override;
    void line(const view& v, const pen& p, int x0, int y0, int x1, int y1) override;
    void smooth_line(const view& v, const ink& colour, double x0, double y0, double x1, double y1,
                     double width, double strength = 1) override;
    void smooth_dot(const view& v, const ink& colour, double x, double y, double radius,
                    double strength = 1) override;
    void smooth_picture(const view& v, const content::image& picture, double x, double y, double w,
                        double h, double strength = 1) override;
    void fill_spans(const view& v, const ink& color, int y0, int y1,
                    std::span<const std::uint16_t> left,
                    std::span<const std::uint16_t> right) override;
    void fill_rect(const view& v, const pen& p, const rect& r) override;
    void replace_color(const view& v, const rect& r, const ink& from, const ink& to) override;
    void copy_rect(const view& src, int sx, int sy, int w, int h, const view& dst, int dx,
                   int dy) override;
    /// Moves the planes' rows where they are; of a frame kept in layers, each layer, its brushes
    /// included, so that none of them is read back or drawn early.
    void shift_screen(int width, int height, int dx, int dy) override;

    std::optional<rect> draw_sprite(const view& v, int x, int y,
                                    const content::image& sprite) override;
    std::optional<rect> draw_sprite_scaled(const view& v, int x, int y, int w, int h,
                                           const content::image& sprite) override;
    void draw_sprite_behind(const view& v, int x, int y, int w, int h, const content::image& sprite,
                            const hidden_by& by) override;
    void plot_behind(const view& v, const pen& p, int x, int y, const hidden_by& by) override;

    int draw_text(const view& v, const content::font& font, text_style& style, int x, int y,
                  std::string_view text, unsigned clipping = clip_all) override;
    int text_width(const content::font& font, std::string_view text) const override;

    /// Whether a layer put in with `place_layer` is kept to be drawn with the frame, or drawn at
    /// once (as `draw_sprite_scaled` draws it; the default). The picture is the same either way,
    /// but keeping costs a clear of the cover notes and a merge on every frame with a layer, so a
    /// renderer is asked to keep layers only where something is to read the frame's description.
    void set_layers_kept(bool kept);
    bool layers_kept() const { return keep_layers_; }

    /// Keeps the layer (exchanging it for the one it kept before) when it is of the screen's
    /// pixels where it goes, else draws it at once.
    void place_layer(const view& v, int x, int y, int w, int h, mesh_layer& layer) override;
    /// The screen's planes, and when a layer is kept, the layer, its place and the over planes;
    /// the world's brushes and the effects where they are kept.
    frame describe_frame() override;

    /// Whether, while layers are kept, the world's brushes and the effects are kept too (the
    /// default) or drawn at once; a frame made either way is the same picture in software.
    void set_brushes_kept(bool kept);
    bool keeps_brushes() const override { return keep_layers_ && keep_brushes_; }
    /// Keeps the world's brushes where brushes are kept and no layer is kept yet: each pixel of
    /// an open unit that shows its index with its colour clear is left open (`open_pixel`), to be
    /// painted when the frame is made whole or by its executor; otherwise drawn at once.
    void keep_world(world_brushes& w) override;
    /// Keeps a dot or a line where brushes are kept, a layer is kept and nothing has been drawn
    /// over it yet but other effects (so that it lies under all that is drawn after it).
    bool keep_effect(const view& v, const pen& p, int x0, int y0, int x1, int y1, bool line,
                     int shift_x = 0, int shift_y = 0) override;

    bool draws_full_colour() const override { return true; }
    bool draws_own_colours() const override { return own_colours_; }
    /// Told false for a game of 256 colours that has pictures in full colour: its words and shapes
    /// keep to the palette.
    void set_draws_own_colours(bool on) { own_colours_ = on; }

    /// The screen composited: an RGBA picture of the space times `pixels_per_unit`.
    const content::image& screen_image() override;
    /// The screen a pixel to a unit (each unit's top-left pixel): an indexed picture with the
    /// palette while every pixel shows its index, else the composite as RGBA.
    content::image snapshot() override;

    /// Both planes of a page and its marks, at the picture's pixels.
    frame_planes planes(page_id page = 0) const;
    /// Puts `planes` back on a page of their size (its palette is not loaded).
    void restore(const frame_planes& planes, page_id page = 0);

    /// A page's index plane, a byte a pixel, row-major (the page's width in pixels to a row).
    std::span<const std::uint8_t> indices(page_id page) const;
    /// A page's marks: 1 where a pixel shows its index.
    std::span<const std::uint8_t> marks(page_id page) const;
    /// A page's RGBA plane, four bytes a pixel.
    std::span<const std::uint8_t> colours(page_id page) const;

private:
    struct page_data {
        int units_w = 0, units_h = 0; ///< in units
        int width = 0, height = 0;    ///< in pixels
        std::vector<std::uint8_t> index, indexed, rgba;
        /// The over planes' note of each pixel (empty on any other page), and the rows that may
        /// hold anything (`cover_top` to `cover_bottom - 1`).
        std::vector<cover> covers;
        int cover_top = 0, cover_bottom = 0;
    };
    page_data& page(page_id id);
    const page_data& page(page_id id) const;
    std::unique_ptr<page_data> blank() const;
    static void copy_page(const page_data& from, page_data& to);
    view sized(view v) const;
    /// Takes the space's size (none below 0), refusing one too large.
    void take_size(const core::layout_space& space);

    /// Applies `p` to every pixel of unit (ux, uy) of `pg` (page coordinates), marking them.
    void put_unit(page_data& pg, int ux, int uy, const pen& p);
    /// Applies `p` to pixel (x, y) of `pg`, marking it.
    static void put_pixel(page_data& pg, int x, int y, const pen& p);
    /// `sprite` stretched over `pg` as `raster::scaled` tells it, all told in pixels: the source
    /// of each column and row worked out once, then the page written row by row, but for the pixels
    /// where `by`, if given, hides it.
    void stretch(page_data& pg, const view& v, int x, int y, int w, int h,
                 const content::image& sprite, const hidden_by* by = nullptr);
    /// Lays colour `c` (r, g, b, a) over pixel (x, y) of `pg`: a clear one leaves it, an opaque
    /// one replaces it, one between blends with what the pixel shows now.
    void blend_pixel(page_data& pg, int x, int y, const std::uint8_t* c);
    /// Lays `colour` over pixel (x, y) of `pg` as far as `cover` (0 to 1) says: by its index where
    /// it covers the pixel, else as a partly clear colour.
    void cover_pixel(page_data& pg, int x, int y, const ink& colour, double cover);
    /// The same for pixel `i` (row-major) of row `y`, inside the page; `c` not clear.
    void blend_at(page_data& pg, std::size_t i, int y, const std::uint8_t* c);
    /// Notes on over planes that pixel `i` of row `y` took its index and mark, or all of itself.
    static void took_index(page_data& pg, std::size_t i, int y);
    static void took_whole(page_data& pg, std::size_t i, int y);
    static void note_row(page_data& pg, int y);

    /// Makes the frame whole: the world's brushes painted where they are kept; and where a layer is
    /// kept, the layer drawn and laid on the under planes, the effects drawn on them, the over
    /// planes laid on them, and they the screen again.
    void settle();
    /// The same where a layer is kept; nothing otherwise (the world's brushes stay kept).
    void settle_layer();
    /// What `describe_frame` tells, for this renderer's own use.
    frame told();
    /// Paints the world's brushes where they are kept, on the planes that hold them.
    void resolve_world_now();
    /// Drops a kept layer and what was drawn over it: the screen is the under planes again. The
    /// world's brushes and the effects kept are dropped too.
    void discard();
    /// Whether a layer is kept and the screen is `page`.
    bool keeping(page_id page) const { return kept_ && page == 0; }
    /// Whether a layer or the world's brushes are kept and the screen is `page`: what is read of
    /// it, or drawn on it by what reads it, waits for the frame to be made whole.
    bool holding(page_id page) const { return (kept_ || world_) && page == 0; }
    /// The planes of `pg` to be written.
    static plane_refs refs(page_data& pg) {
        return {pg.index.data(), pg.indexed.data(), pg.rgba.data(), pg.width, pg.height};
    }
    /// A view told in pixels: its origin and extents times `k_`.
    view fine(const view& units) const;

    int k_ = 1;
    unit_rule rule_;
    bool soft_text_ = true;
    bool own_colours_ = true;
    int width_, height_;
    std::vector<std::unique_ptr<page_data>> pages_; // null = destroyed; index 0 is the screen
    content::palette palette_{};
    content::image screen_image_;

    bool keep_layers_ = false;
    /// While a layer is kept: the screen's planes as they were when it was put in (the screen is
    /// then the over planes), the layer, where it goes, the palette then, and the colours waiting.
    bool kept_ = false;
    std::unique_ptr<page_data> under_;
    std::unique_ptr<page_data> spare_; ///< the over planes, kept between frames
    mesh_layer layer_;
    layer_place layer_at_{};
    content::palette layer_palette_{};
    std::vector<pending_blend> blends_;
    /// Whether the frame with the layer put in has been told to a caller (it has been shown, as a
    /// rule, and the next is about to be drawn).
    bool told_ = false;
    /// The first `held_` of the colours waiting were laid in `held_palette_`: the palette was
    /// changed after the frame was told, and the frame not made whole for it.
    std::size_t held_ = 0;
    content::palette held_palette_{};

    bool keep_brushes_ = true;
    /// The world's brushes kept: their open pixels are in the screen's planes (the under planes
    /// while a layer is kept).
    bool world_ = false;
    world_brushes world_brushes_;
    /// The effects kept over the layer (only while a layer is kept), and whether more may be:
    /// not once anything else has been drawn over it.
    effect_brushes effects_;
};

} // namespace starspeed::render
