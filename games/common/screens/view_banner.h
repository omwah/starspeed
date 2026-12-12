#pragma once
// A name flashed in the top right corner of the picture when a view comes up, so that the pilot
// can tell which view (or mode) they are in: a few seconds of a few capital letters, over the
// picture, and gone. It knows nothing of what it names: the cinematic views use it for their
// labels, and a free camera or a photo mode may use it for theirs.
//
// ## Use
//
//     view_banner banner;
//     banner.set_duration(5 * 70);              // ticks it stays (the display's, see below)
//     banner.show("CHASE");                     // when the view comes up
//     ...each display tick (the game's tick, so that a pause stops it)...
//     banner.step();
//     ...each time the picture is drawn, after everything else...
//     banner.draw(renderer, font, picture_width, look);
//
// The time is counted in the calls of `step`, which the screen makes once a tick while it runs:
// where the screen is not run (a page over it, the pause) the banner stands, and goes on after.
// `show` begins it again (a banner already up is replaced by the new one, whole). It changes
// nothing of the fight: it is a drawing, and its clock is the screen's own.

#include "engine/render/renderer.h"

#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>

namespace starspeed::games::screens {

/// What the banner is drawn with: palette entries (the caller picks them in the palette the screen
/// has), the distance from the corner and the colours it dims through at the end.
struct banner_look {
    int colour = 15;  ///< the letters
    int shadow = 0;   ///< a shadow a pixel down and to the right (-1: none)
    int outline = -1; ///< an outline all round (-1: none; it is used in place of the shadow)
    int margin = 4;   ///< pixels from the top and from the right edge
    /// The entries the letters pass through, brightest first, in the last `fade_ticks` of the
    /// time (each for an equal share of it); none: they stay as they are until the end.
    std::array<int, 3> dim{};
    int dims = 0;
    int fade_ticks = 0;
};

class view_banner {
public:
    /// How many ticks a banner stays up from now on (at least 1). A banner already up keeps what it
    /// has left.
    void set_duration(int ticks) { duration_ = ticks < 1 ? 1 : ticks; }
    int duration() const { return duration_; }

    /// Puts `label` up for the duration. An empty label puts nothing up (and takes down any).
    void show(std::string_view label);
    /// Takes the banner down.
    void hide();
    /// One tick of the clock the banner counts in.
    void step();

    bool visible() const { return left_ > 0; }
    int ticks_left() const { return left_; }
    const std::string& label() const { return label_; }

    /// Draws the banner at the top right of a picture `across` pixels wide, in `font`, if it is up.
    /// A letter the font has no glyph for is drawn in capitals if it has that, and a character it
    /// has no glyph for in either case is left out. A label wider than the picture leaves room for
    /// is cut short at the end and given "..." if the font has the full stop.
    void draw(render::renderer& r, const content::font& font, int across,
              const banner_look& look) const;

private:
    std::string label_;
    int duration_ = 350, left_ = 0;
};

} // namespace starspeed::games::screens
