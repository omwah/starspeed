#pragma once
// What the pages a pack gets by default are drawn with: pictures scaled once and kept, the frame
// and the lines of ornament, and words in the colours of the game's scheme.

#include "content/content.h"
#include "core/layout.h"
#include "games/common/ui/control_schemes.h"
#include "render/renderer.h"

#include <bitset>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace starspeed::games::screens {

/// How a picture is laid in its place.
struct picture_look {
    enum class fit : std::uint8_t {
        inside,  ///< as large as fits, in proportion, in the middle
        cover,   ///< filling the place, in proportion, what is over cut off alike at both sides
        stretch, ///< filling the place
    };
    fit how = fit::inside;
    std::optional<content::rgb> tint{}; ///< every colour of it is this one (a mark's shape)
    int strength = 100;                 ///< percent
    bool mirrored = false;              ///< its left at the right
    /// Whether entry 0 of a picture with a palette is clear, as it is in a sprite.
    bool clear_first = false;
    /// For a picture made for square pixels: a page's pixels' height in hundredths of their width.
    int tall = 100;
    std::optional<render::rect> part{}; ///< the part of the picture that is drawn, in its pixels
};

/// Pictures as they are drawn, scaled to the pixels of their places. Each is made once, the first
/// time it is drawn at that size, so that a page costs no more than laying them down. The pictures
/// must outlive this.
class kept_pictures {
public:
    /// Draws `picture` (in full colour, or of a palette of its own) in `area`.
    /// (`v` cuts what is drawn, as it cuts any picture; `area` is from its origin.)
    void draw(render::renderer& r, const content::image& picture, const render::rect& area,
              const picture_look& look = {}, const render::view& v = {});
    /// Draws a night sky in `area`, with `planet` in its middle (null: none), in the colours given.
    /// `seed` says how its stars lie, `tall` what `picture_look::tall` does.
    void draw_sky(render::renderer& r, const content::image* planet, const render::rect& area,
                  unsigned seed, const content::rgb& ground, const content::rgb& star,
                  const content::rgb& dim, int tall);
    /// Forgets every one (the pictures they were of are going).
    void clear() { made_.clear(); }
    /// Forgets every one that was not made of one of `pictures`, which are still there.
    void keep_only(std::span<const content::image* const> pictures);
    std::size_t count() const { return made_.size(); }

private:
    struct one {
        content::image full;                   ///< in full colour
        std::optional<content::image> entries; ///< and in the entries of `of`
        content::palette of;
    };
    using key =
        std::tuple<const void*, int, int, int, std::uint32_t, std::uint32_t, std::uint32_t, int>;
    one& at(const key& k, const std::function<content::image()>& make);
    static void put(render::renderer& r, one& picture, const render::rect& area,
                    const render::view& v = {});
    std::map<key, one> made_;
};

/// Draws `view`, a picture in full colour, over the palette picture that is in `area`: nothing
/// where there is none, or where the renderer draws 256 colours (the palette picture is seen
/// there).
void draw_view_over(render::renderer& r, kept_pictures& kept, const content::image* view,
                    const render::rect& area, const render::view& v = {});

/// `picture` in full colour, made from its palette's colours where it has one; entry 0 is as the
/// palette has it, or (`clear_first`) clear.
content::image in_full_colour(const content::image& picture, bool clear_first = false);

/// `picture` (in full colour) in the entries of `colours` nearest to it, but for those of
/// `changing` (`changing_entries`, for one that is seen in the cockpit) and the toolkit's, from
/// 240.
content::image entries_nearest(const content::image& picture, const content::palette& colours,
                               const std::bitset<256>& changing);

/// A picture as large as `space` in entries of `colours`, for what is put together byte by byte
/// over `full`, a picture in full colour that has no palette picture: `full` in the entries
/// nearest to it, for a display of 256 colours (no entry of `changing` is taken: their colours
/// change). Where `unseen`, because the display draws full colour and `full` hides it, it is all
/// entry 0, which leaves every other entry free.
std::shared_ptr<const content::image>
palette_companion(const content::image& full, const core::layout_space& space,
                  const content::palette& colours, const std::bitset<256>& changing, bool unseen);

/// A picture that a page is drawn over, as its two kinds: `entries` in a palette's, which the page
/// is put together on, and `full` in full colour, seen in its place (null: none).
struct laid_picture {
    std::shared_ptr<const content::image> entries, full;
};
/// `picture` as a page of `space` takes it: a palette picture as it is, and one in full colour with
/// its `palette_companion`.
laid_picture lay_picture(std::shared_ptr<const content::image> picture,
                         const core::layout_space& space, const content::palette& colours,
                         bool unseen, const std::bitset<256>& changing = {});

/// `part` of `picture` (in full colour) laid in a picture of `w` by `h` pixels, smoothed; `tall` is
/// how many hundredths of its height a pixel of the page stands for (120 on the original games'
/// tall pixels, for a picture made for square ones).
content::image scaled_picture(const content::image& picture, const render::rect& part, int w, int h,
                              picture_look::fit how, int tall = 100);

/// Words and shapes in the colours of a theme, by their names in it.
struct page_pen {
    render::renderer& r;
    const content::font& font;
    const ui::control_theme& theme;

    int entry(std::string_view name) const;
    content::rgb colour(std::string_view name) const;
    int width(std::string_view words) const { return r.text_width(font, words); }
    void fill(const render::rect& a, std::string_view name) const;
    void frame(const render::rect& a, std::string_view name) const;
    /// `words` from (x, y), cut short with "..." where they are wider than `room` (0: no limit).
    void text(int x, int y, std::string_view words, int colour, int room = 0) const;
    void text(int x, int y, std::string_view words, std::string_view name, int room = 0) const {
        text(x, y, words, entry(name), room);
    }
    /// The same, ending at `x`.
    void right(int x, int y, std::string_view words, int colour) const {
        text(x - width(words), y, words, colour);
    }
    void right(int x, int y, std::string_view words, std::string_view name) const {
        right(x, y, words, entry(name));
    }
    /// The same, in the middle of `w` units from `x`.
    void centre(int x, int w, int y, std::string_view words, int colour) const;
    void centre(int x, int w, int y, std::string_view words, std::string_view name) const {
        centre(x, w, y, words, entry(name));
    }
    /// An arrow's head, `size` units long, its middle row at `y`.
    void arrow(int x, int y, int size, bool rightward, int colour) const;
};

/// `words`, or as much of them as fits in `room` with "..." after it.
std::string cut_words(const render::renderer& r, const content::font& font, std::string words,
                      int room);

/// `words` in lines of `room` units, at most `most` of them (one or more): the last is cut short
/// with
/// "..." where there is more.
std::vector<std::string> wrap_to(const render::renderer& r, const content::font& font,
                                 const std::string& words, int room, std::size_t most);

/// Draws the built-in frame round `area` in one colour, its corners `corner` units; its middle is
/// left as it is.
void draw_page_frame(render::renderer& r, kept_pictures& kept, const render::rect& area,
                     const content::rgb& colour, int corner);

/// Draws the ornament at both sides of a title `wide` units long whose middle is at `middle`, in a
/// page `room` units across (nothing where there is no room for it).
void draw_title_marks(render::renderer& r, kept_pictures& kept, int middle, int y, int wide,
                      int high, int room, const content::rgb& colour);

/// Sets the palette of a page that has the whole display: the colours of the game's scheme, as they
/// are, a spread of others for pictures where the renderer draws in 256 colours, and the toolkit's
/// from 240. Returns the colours of the page's parts in it.
ui::control_theme install_page_palette(render::renderer& r, const ui::page_scheme& scheme);
/// The entry `install_page_palette` keeps for the ground of a trading table.
inline constexpr int table_ground_entry = 213;

} // namespace starspeed::games::screens
