#pragma once
// The cockpit's picture in full colour, seen wherever the cockpit put together in the palette's
// colours has nothing live to show.

#include "content/content.h"
#include "games/common/flight/palette_cycle.h"
#include "games/common/screens/cockpit_layout.h"
#include "games/common/screens/page_draw.h"
#include "render/renderer.h"

#include <bitset>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <span>
#include <utility>
#include <vector>

namespace starspeed::games::screens {

/// A game's cockpit in full colour, for every screen that shows the cockpit: what was made of it at
/// the size it is drawn is kept from one of them to the next, as making it takes a while.
struct cockpit_picture {
    /// `alone`: the pack has no palette picture of the cockpit. What the instruments are put
    /// together over is then made from this one (`palette_companion`), and what the original
    /// games' cockpit does by changing colour numbers in its picture is done without them.
    explicit cockpit_picture(std::shared_ptr<const content::image> of, bool alone = false);
    std::shared_ptr<const content::image> image;
    bool clear_somewhere = false; ///< the palette picture is seen through it there
    bool alone = false;
    kept_pictures kept;
};

/// How bright each of the layout's glows is now, in per cent: by the colours that run along the
/// panels of a palette cockpit (`cycle`) and blink on it (`blink`).
std::vector<int> glow_levels(const cockpit_layout& layout, const flight::palette_cycle& cycle,
                             const flight::palette_blink& blink);

/// Shows a full-colour picture of the cockpit around its window. A cockpit is put together byte by
/// byte over its palette picture: where a byte is still the picture's, the full-colour one is seen;
/// where it is not (a lamp that is lit, a needle, a bar) it is drawn over it. What the picture has
/// in an entry whose colour changes as the game goes on (its glow, its blinking lamps) is drawn
/// too. One made without a picture shows nothing.
///
/// It also holds what of the instruments is cut from pictures in full colour (a dial's frames, a
/// gauge's piece) and the glows: `begin` as the cockpit is put together again, then a `lay_piece`
/// for each. On a display of 256 colours each is drawn in the entries nearest to it.
class cockpit_view {
public:
    cockpit_view() = default;
    /// `view` is drawn as large as `picture`, the palette one, but for `window`; `changing` are
    /// the entries whose colours change.
    cockpit_view(std::shared_ptr<cockpit_picture> view,
                 std::shared_ptr<const content::image> picture, const cockpit_rect& window,
                 std::span<const int> changing);

    /// Whether it is seen on `r` (which may draw only the palette's colours).
    bool seen_on(const render::renderer& r) const { return view_ && r.draws_full_colour(); }
    /// Draws the picture at (`x`, `y`), what `shown` (the cockpit as put together, as large as its
    /// palette picture) is to be drawn over, and clears in `shown` what is not to hide it.
    void lay_under(render::renderer& r, content::image& shown, int x = 0, int y = 0);
    /// Draws what goes over `shown` once that is drawn.
    void lay_over(render::renderer& r, int x = 0, int y = 0);

    /// Whether the cockpit has no palette picture of its own, so that its instruments are pieces of
    /// the one in full colour.
    bool alone() const { return view_ && view_->alone; }
    /// The picture in full colour (null: none).
    const content::image* full() const { return view_ ? view_->image.get() : nullptr; }

    /// Something cut from a picture in full colour and laid on the cockpit.
    struct piece {
        std::shared_ptr<const content::image> from;
        render::rect cut{};   ///< in the picture's pixels
        cockpit_rect at{};    ///< where it goes, in units
        cockpit_rect units{}; ///< what is cut of the cockpit's own picture, in units (else no size)
        cockpit_rect within{}; ///< the part of the cockpit it is seen in (no size: all of it)
        bool over = false;     ///< over what is drawn in the palette's colours, not under it
        int strength = 100;    ///< in per cent
    };
    /// Whether nothing of the cockpit is in full colour.
    bool plain() const { return !view_ && pieces_.empty() && glows_.empty(); }
    /// Forgets the pieces laid, for the cockpit put together anew.
    void begin() { pieces_.clear(); }
    void lay_piece(piece p) { pieces_.push_back(std::move(p)); }
    /// A piece of the cockpit's own picture, its place in it in units of the cockpit's space.
    void lay_own_piece(const cockpit_rect& cut, int x, int y, const cockpit_rect& within);
    /// Darkens a part of the cockpit's own picture.
    void shade(const cockpit_rect& part);
    const std::vector<piece>& pieces() const { return pieces_; }
    /// Entries that no piece takes on a display of 256 colours, as their colours change.
    void keep_from(const std::bitset<256>& changing);

    /// The glows' pictures, one for each of `layout.glows` (a missing one is not drawn), and how
    /// bright each is (`glow_levels`; one not told is dark).
    void set_glows(const cockpit_layout& layout,
                   std::vector<std::shared_ptr<const content::image>> pictures);
    void set_glow_levels(std::vector<int> levels) { levels_ = std::move(levels); }

private:
    /// A glow: its picture and place (its strength is its level's), and it at each strength as
    /// drawn, apart from the others', so that any number of them come and go without being made
    /// again.
    struct glow {
        piece laid;
        kept_pictures kept;
    };
    void draw_piece(render::renderer& r, kept_pictures& kept, const piece& p, int x, int y);
    void put_in_entries(render::renderer& r, content::image& shown);
    void put_in_entries(render::renderer& r, const piece& p, content::image& shown);
    int glow_strength(std::size_t glow) const;
    void draw_glows(render::renderer& r, int x, int y);

    std::shared_ptr<cockpit_picture> view_;
    std::shared_ptr<const content::image> picture_;
    cockpit_rect window_{};
    /// Of each byte of the picture: whether it may be seen through.
    std::vector<std::uint8_t> through_;
    std::vector<piece> pieces_;
    std::vector<glow> glows_;
    std::vector<int> levels_;
    std::bitset<256> changing_; ///< no piece takes these
    kept_pictures cut_;         ///< the pieces as drawn
    /// The pictures pieces are cut from in palette entries, for a display of 256 colours.
    std::map<const content::image*, content::image> entries_;
};

} // namespace starspeed::games::screens
