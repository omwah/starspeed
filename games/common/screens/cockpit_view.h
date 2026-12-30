#pragma once
// The cockpit's picture in full colour, seen wherever the cockpit put together in the palette's
// colours has nothing live to show.

#include "content/content.h"
#include "games/common/screens/cockpit_layout.h"
#include "games/common/screens/page_draw.h"
#include "render/renderer.h"

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace starspeed::games::screens {

/// A game's cockpit in full colour, for every screen that shows the cockpit: what was made of it at
/// the size it is drawn is kept from one of them to the next, as making it takes a while.
struct cockpit_picture {
    explicit cockpit_picture(std::shared_ptr<const content::image> of);
    std::shared_ptr<const content::image> image;
    bool clear_somewhere = false; ///< the palette picture is seen through it there
    kept_pictures kept;
};

/// Shows a full-colour picture of the cockpit around its window. A cockpit is put together byte by
/// byte over its palette picture: where a byte is still the picture's, the full-colour one is seen;
/// where it is not (a lamp that is lit, a needle, a bar) it is drawn over it. What the picture has
/// in an entry whose colour changes as the game goes on (its glow, its blinking lamps) is drawn
/// too. One made without a picture shows nothing.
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

private:
    std::shared_ptr<cockpit_picture> view_;
    std::shared_ptr<const content::image> picture_;
    cockpit_rect window_{};
    /// Of each byte of the picture: whether it may be seen through.
    std::vector<std::uint8_t> through_;
};

} // namespace starspeed::games::screens
