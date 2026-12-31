#pragma once

#include "content/content.h"
#include "core/layout.h"

#include <bitset>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string_view>
#include <unordered_map>

namespace starspeed::render {

using page_id = int;

class mesh_layer;
struct frame;
struct world_brushes;
using color_index = std::uint8_t;

/// How a drawn colour combines with what is already there. The original's
/// pen had these four modes.
enum class color_op { replace, bit_and, bit_or, bit_xor };

/// What words, lines and boxes are drawn in: a palette entry, or a colour of its own (red, green
/// and blue, as many of them on a screen as are drawn). A pixel drawn in an entry follows the
/// palette as it changes; one drawn in a colour of its own keeps that colour. A renderer that draws
/// in palette entries alone takes the entry nearest that colour.
///
/// As a number (what a layout holds a colour in) an entry is itself, and a colour of its own is
/// its three bytes above all entries (`number`).
class ink {
public:
    constexpr ink(color_index entry = 0) : number_(entry) {}
    constexpr ink(const content::rgb& c) : number_(first_own | c.r << 16 | c.g << 8 | c.b) {}
    /// Of a layout's number. Of one that is neither an entry nor a colour, the low eight bits.
    constexpr ink(int number) : number_(is_own_number(number) ? number : number & 0xFF) {}

    /// Whether a number is a colour of its own, and no entry.
    static constexpr bool is_own_number(int number) {
        return number >= first_own && number < 2 * first_own;
    }
    constexpr bool is_own() const { return number_ >= first_own; }
    /// The palette entry (0 for a colour of its own).
    constexpr color_index entry() const {
        return is_own() ? color_index{0} : static_cast<color_index>(number_);
    }
    /// The red, green and blue of a colour of its own.
    constexpr content::rgb own() const {
        return {static_cast<std::uint8_t>(number_ >> 16 & 0xFF),
                static_cast<std::uint8_t>(number_ >> 8 & 0xFF),
                static_cast<std::uint8_t>(number_ & 0xFF)};
    }
    /// The colour as it is seen in `colours`.
    constexpr content::rgb seen_in(const content::palette& colours) const {
        return is_own() ? own() : colours.colors[entry()];
    }
    constexpr int number() const { return number_; }
    friend constexpr bool operator==(const ink&, const ink&) = default;

private:
    static constexpr int first_own = 1 << 24;
    int number_;
};

struct pen {
    ink color = 0;
    /// (Only entries are combined with what is there: a colour of its own always replaces it.)
    color_op op = color_op::replace;
};

/// The entry of `colours` nearest `wanted`, the first of them where several are as near. Entry 0,
/// which pictures have for clear, is not taken.
color_index nearest_entry(const content::palette& colours, const content::rgb& wanted);
/// The entry `colour` is drawn in by a renderer of 256 colours: its own, or the nearest.
color_index entry_for(const content::palette& colours, const ink& colour);
/// `picture` (in full colour) in the entries of `colours`, for a renderer of 256 colours: the
/// nearest to each pixel at least half opaque, the others entry 0, which is clear.
content::image in_nearest_entries(const content::image& picture, const content::palette& colours);

/// A drawing window on a page. Coordinates passed to drawing calls are
/// relative to the origin; sprites and copies are clipped to
/// `0..max_x`, `0..max_y` (relative to the origin). Points and lines are
/// clipped there only with `clip_lines`; without it only to the page.
struct view {
    /// As `max_x` or `max_y`: as far as the page is wide or high.
    static constexpr int whole_page = std::numeric_limits<int>::max();

    page_id page = 0;
    int origin_x = 0;
    int origin_y = 0;
    int max_x = whole_page;
    int max_y = whole_page;
    /// Spans of one pixel at x == 0 or x == skip_x are not filled (the
    /// original's polygon scan converter leaves them out).
    int skip_x = -1;
    /// Points and lines (`plot`, `line`) too are cut to `0..max_x`, `0..max_y`: the pixels left
    /// are the ones the uncut line has there. The original's driver did not clip them, so this is
    /// asked for by what draws into a part of the screen that must not spill over the rest.
    bool clip_lines = false;

    /// Whether a point or a pixel of a line at (x, y), relative to the origin, is cut away.
    constexpr bool cuts(int x, int y) const {
        return clip_lines && (x < 0 || y < 0 || x > max_x || y > max_y);
    }
};

struct rect {
    int x = 0, y = 0, w = 0, h = 0;
    friend constexpr bool operator==(const rect&, const rect&) = default;
};

/// What hides a thing drawn over a picture that has depths: the depths of the picture's pixels
/// inside `area` (row by row, `area.w` of them to a row; the larger is the nearer) and the thing's
/// own. Without depths nothing is hidden.
struct hidden_by {
    rect area{};                   ///< in the page's pixels
    int per_unit = 1;              ///< of those pixels to a unit, each way
    const float* depths = nullptr; ///< (not owned)
    float own = 0;

    /// Whether the thing is hidden on the page's pixel (`x`, `y`).
    bool hides(int x, int y) const {
        x -= area.x, y -= area.y;
        return depths && x >= 0 && y >= 0 && x < area.w && y < area.h &&
               depths[static_cast<std::size_t>(y) * static_cast<std::size_t>(area.w) +
                      static_cast<std::size_t>(x)] > own;
    }
};

/// How text is drawn. Characters with the high bit set in the string change
/// the colour (to the low seven bits) for the rest of the string.
struct text_style {
    ink fg = 15;
    ink background = 0;
    bool opaque = false;         ///< fill each cell with `background`
    bool descender_rows = false; ///< also draw the font's descender rows
};

/// Which edges of the view text is clipped against (the original had a
/// separate entry point for each combination).
enum text_clip : unsigned {
    clip_none = 0,
    clip_right = 1,    ///< fixed-width fonts: drop what would cross the right edge
    clip_left = 2,     ///< fixed-width fonts: skip what lies left of the view
    clip_vertical = 4, ///< drop rows above or below the view
    clip_all = 7,
};

/// What the game draws with. The default implementation is an indexed
/// framebuffer, 320x200 with a 256-colour palette; a mod may substitute
/// another (higher resolution, true colour) as long as it honours this
/// interface.
///
/// Out-of-bounds writes are clipped to the page. (The original wrote past
/// the end of a row onto the next one; no correct drawing depends on that.)
class renderer {
public:
    virtual ~renderer() = default;

    /// What is drawn from here on lies in `space`. The screen (page 0) and pages made from now on
    /// are of its size (a screen of another size starts empty); a page made before keeps its own
    /// size and what is on it.
    virtual void begin_frame(const core::layout_space& space) { (void)space; }

    // --- pages: page 0 is the screen ---
    virtual page_id create_page() = 0;
    virtual void destroy_page(page_id page) = 0;
    virtual void clear(page_id page, const ink& color) = 0;
    /// Copies a page onto the screen (page 0).
    virtual void show(page_id page) = 0;
    virtual void swap_with_screen(page_id page) = 0;

    // --- palette ---
    virtual void set_palette(int first, std::span<const content::rgb> colors) = 0;
    virtual const content::palette& palette() const = 0;
    /// The entries the screen as it stands may be showing: every one it shows, and maybe others. A
    /// frame kept in parts is not made whole for it. (The default knows none to be free.)
    virtual std::bitset<256> entries_shown() const { return std::bitset<256>().set(); }
    /// Gives `entry`, which nothing drawn so far shows (`entries_shown`), the colour `colour`: as
    /// `set_palette`, but colours that wait to be laid on what is under them go on waiting.
    virtual void set_free_entry(int entry, const content::rgb& colour) {
        set_palette(entry, std::span<const content::rgb>(&colour, 1));
    }

    // --- pixels and shapes ---
    /// The entry a unit shows (0 where it is drawn in a colour of its own).
    virtual color_index get_pixel(page_id page, int x, int y) const = 0;
    virtual void plot(const view& v, const pen& p, int x, int y) = 0;
    virtual void line(const view& v, const pen& p, int x0, int y0, int x1, int y1) = 0;
    /// A line `width` units wide between two places told in parts of a unit (a whole number is the
    /// middle of that unit), cut to the view, in `colour` laid over what is there by `strength`
    /// (0 to 1). A renderer that draws in more than palette entries smooths its edges and draws it
    /// at the picture's own pixels, so that a line that moves slowly moves evenly. The default:
    /// `line` between the nearest units, whatever the strength.
    virtual void smooth_line(const view& v, const ink& colour, double x0, double y0, double x1,
                             double y1, double width, double strength = 1);
    /// A filled dot of `radius` units about a place told in the same way, smoothed likewise. The
    /// default: the units within the radius of the nearest one.
    virtual void smooth_dot(const view& v, const ink& colour, double x, double y, double radius,
                            double strength = 1);
    /// An RGBA picture `w` by `h` units with its middle at a place told in the same way, laid over
    /// what is there by `strength`, and cut to the view. A renderer that draws in more than palette
    /// entries samples it smoothly at the picture's own pixels. The default: each unit the
    /// picture covers at least half of, in the entry nearest its colour, whatever the strength.
    virtual void smooth_picture(const view& v, const content::image& picture, double x, double y,
                                double w, double h, double strength = 1);
    /// Fills horizontal spans for rows y0..y1 (`left[y]..right[y]` inclusive)
    /// with the pen colour (always replacing).
    virtual void fill_spans(const view& v, const ink& color, int y0, int y1,
                            std::span<const std::uint16_t> left,
                            std::span<const std::uint16_t> right) = 0;
    virtual void fill_rect(const view& v, const pen& p, const rect& r) = 0;
    /// Draws the pixels of `r` that are drawn in `from` in `to`.
    virtual void replace_color(const view& v, const rect& r, const ink& from, const ink& to) = 0;
    virtual void copy_rect(const view& src, int sx, int sy, int w, int h, const view& dst, int dx,
                           int dy) = 0;

    // --- the whole screen ---
    /// Moves what is on the screen, `width` x `height` units, by (`dx`, `dy`) units, as a blow
    /// shakes a view: what comes in at an edge is colour 0. What is drawn after is not moved. The
    /// default copies the screen to a page and back.
    virtual void shift_screen(int width, int height, int dx, int dy);

    // --- sprites: palette index 0 is transparent ---
    /// Draws an indexed image at (x, y) relative to the view origin, clipped to
    /// the view. Returns the part that was drawn (window-relative), if any.
    virtual std::optional<rect> draw_sprite(const view& v, int x, int y,
                                            const content::image& sprite) = 0;
    /// Draws a sprite stretched to |w| x |h|; a negative width or height flips it.
    virtual std::optional<rect> draw_sprite_scaled(const view& v, int x, int y, int w, int h,
                                                   const content::image& sprite) = 0;
    /// Draws an indexed sprite as `draw_sprite_scaled` does, each of its colours put through
    /// `remap` first (a colour remapped to 0 is clear; 0 stays clear): a shadow, a tint, a colour
    /// swapped for another. A picture that is not indexed is drawn as it is. The default draws a
    /// remapped copy.
    virtual std::optional<rect> draw_sprite_remapped(const view& v, int x, int y, int w, int h,
                                                     const content::image& sprite,
                                                     std::span<const color_index, 256> remap);

    /// Draws a sprite as `draw_sprite_scaled` does, and a dot as `plot` does, but for the page's
    /// pixels where `by` hides it. The defaults hide nothing: they are for a renderer whose pages
    /// have no pixels finer than units, on which no picture with depths is laid.
    virtual void draw_sprite_behind(const view& v, int x, int y, int w, int h,
                                    const content::image& sprite, const hidden_by& by) {
        (void)by;
        draw_sprite_scaled(v, x, y, w, h, sprite);
    }
    virtual void plot_behind(const view& v, const pen& p, int x, int y, const hidden_by& by) {
        (void)by;
        plot(v, p, x, y);
    }

    // --- text ---
    /// Draws `text` with its top-left at (x, y) relative to the view origin and
    /// returns the x position after the text, relative to the origin. The
    /// style's colour is updated if the text contains colour codes.
    virtual int draw_text(const view& v, const content::font& font, text_style& style, int x, int y,
                          std::string_view text, unsigned clipping = clip_all) = 0;
    /// Width in pixels `text` would occupy (colour codes take no space).
    virtual int text_width(const content::font& font, std::string_view text) const = 0;

    // --- layers ---
    /// Puts the frame's meshes over what is on the screen so far, as
    /// `draw_sprite_scaled(v, x, y, w, h, layer.picture())` draws them (the default does that):
    /// what is drawn after goes over them. A renderer may keep the layer's passes to be drawn
    /// with the frame (see `describe_frame`); it may then exchange the layer for another, which
    /// the caller starts again before it draws on it.
    virtual void place_layer(const view& v, int x, int y, int w, int h, mesh_layer& layer);
    /// The frame drawn so far, told in its layers (`render::frame`, in render/frame.h): good until
    /// the renderer draws again. The default tells the screen's picture alone.
    virtual frame describe_frame();

    // --- brushes a GPU may draw ---
    /// Whether the world's brushes and the effects are better kept for the frame (`keep_world`,
    /// `keep_effect`) than drawn: only where a GPU makes the frame's picture. The default: no.
    virtual bool keeps_brushes() const { return false; }
    /// The world's brushes of a picture just drawn on the screen with its open units shown as they
    /// were before the brushes (`world_brushes`, in render/frame.h): kept with the frame, or drawn
    /// at once (the default: each open unit in its colour, where that is not 0), which is the
    /// picture the brushes drawn with it make. The renderer may exchange `w` for another, which the
    /// caller clears before it uses it again.
    virtual void keep_world(world_brushes& w);
    /// A dot (`line` false: at (`x0`, `y0`)) or a line drawn with `p` into `v`, as `plot` or
    /// `line` draws it, offered to be kept with the frame: true where it was (it is drawn over the
    /// layer of meshes and under all drawn after it, a GPU drawing it moved by `shift_x`,
    /// `shift_y` 256ths of a unit), false where the caller is to draw it (the default).
    virtual bool keep_effect(const view& v, const pen& p, int x0, int y0, int x1, int y1, bool line,
                             int shift_x = 0, int shift_y = 0) {
        (void)v, (void)p, (void)x0, (void)y0, (void)x1, (void)y1, (void)line, (void)shift_x,
            (void)shift_y;
        return false;
    }

    /// Whether a full-colour (RGBA) picture is drawn in its own colours. The default: no, only
    /// palette entries are drawn, and `draw_sprite` leaves such a picture out.
    virtual bool draws_full_colour() const { return false; }
    /// Whether an `ink` with a colour of its own is to be drawn in it, so that nobody need find an
    /// entry for one first: where a game is in true colour. The default: no. (Such an ink drawn all
    /// the same takes the nearest entry where only entries are drawn.)
    virtual bool draws_own_colours() const { return false; }
    /// How many pixels each way a unit is drawn as: a full-colour picture made at that density and
    /// drawn as `draw_sprite_scaled` in units is drawn pixel for pixel. The default: one.
    virtual int pixels_per_unit() const { return 1; }

    // --- output ---
    /// The screen as an indexed image with the current palette attached: the picture to be shown,
    /// of as many pixels to a unit as the renderer draws.
    virtual const content::image& screen_image() = 0;
    /// The screen as a picture of a pixel to a unit, for a screen that draws it again.
    virtual content::image snapshot() = 0;

private:
    /// The palette entries nearest to the colours of the smoothed pictures drawn so far, by red,
    /// green and blue in one number, and the palette they are of: each is looked for once.
    std::unordered_map<std::uint32_t, color_index> picture_entries_;
    content::palette picture_palette_;
};

} // namespace starspeed::render
