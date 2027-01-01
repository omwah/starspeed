#pragma once
// A talk's speaker that is a 3D model (games/common/animation/sprite.h, `sprite_speaker::live`), as
// a talk's page has it: it plays the tags a speaker that is a sprite has, and has beside them a
// face that changes and a mouth that speaks. What draws it is the wide side's (games/wide/room/
// live_speaker.h): a page asks for no more than this.

#include "render/renderer.h"

#include <bitset>
#include <optional>
#include <string_view>

namespace starspeed::games::screens {

/// What a speaker is drawn on.
struct speaker_stage {
    /// Where the scene is, in the units of the view it is drawn on.
    render::rect area;
    /// How many units of the speaker's own space the scene is across.
    int across = 0;
    /// Whether what is behind it is drawn in entries of the palette.
    bool in_entries = false;
    /// The entries whose colours change as the scene is shown: none of it is drawn in those.
    std::bitset<256> turning;
};

class live_speaker {
public:
    virtual ~live_speaker() = default;
    /// The tag at `tag` of its sheet begins, `gone` ticks into the one before it.
    virtual void play(int tag, int gone) = 0;
    /// Its mouth says `words`, for `ticks` ticks at the most (0: it is still).
    virtual void say(std::string_view words, int ticks) = 0;
    /// Its face comes to the expression `look` of its model (empty: to the one it has of itself).
    /// False, and it comes to its own, where the model has none of that name.
    virtual bool express(std::string_view look) = 0;
    /// One tick of the game's clock.
    virtual void step() = 0;
    /// Draws it on `stage`, `gone` ticks into the tag it plays, cut off at the scene's edges.
    virtual void draw(render::renderer& r, const render::view& v, const speaker_stage& stage,
                      int gone) = 0;
};

} // namespace starspeed::games::screens
