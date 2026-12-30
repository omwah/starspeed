#pragma once
/// The sprites of a blow: the strips and marks a pack cuts from one picture
/// (`pictures/<sheet>.png`, with `pictures/<sheet>.cuts.json` saying where everything is), which
/// the looks of `rules/fight_effects.json` name. The picture has a palette, colour 0 being clear,
/// or is in full colour, clear and half clear where it is. Only whole numbers.
#include "engine/content/content.h"
#include "engine/render/renderer.h"

#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::combat {
struct fight_effects;
}

namespace starspeed::games::screens {

struct blow_art {
    using frame = std::shared_ptr<const content::image>;
    /// A strip: its frames in order, the place of the blow at `centre` of each.
    struct strip {
        std::vector<frame> frames;
        int centre_x = 0, centre_y = 0;
        bool loops = false;
    };
    std::map<std::string, strip, std::less<>> strips;
    /// The window's marks: soot and cracks, one of each kind laid for a mark by its place.
    std::vector<frame> scorch, crack;
    int mark_centre_x = 0, mark_centre_y = 0;

    /// Cuts the strips and marks out of `sheet` as `cuts_json` says (the file's `cuts`, `strips`
    /// and `marks`); returns what is wrong with either, or nothing.
    static std::string read(std::string_view cuts_json, const content::image& sheet, blow_art& out);
    /// What the effects name that this art lacks (empty: nothing), as words for the log.
    std::vector<std::string> lacks(const combat::fight_effects& effects) const;

    /// `of`, a frame of this art, as `r` can draw it: one in full colour in the nearest entries of
    /// the palette of a renderer of 256 colours, else the frame itself.
    const content::image& shown(const frame& of, const render::renderer& r) const;
    /// Makes the pixel (`x`, `y`) of a frame clear.
    static void clear_pixel(content::image& picture, int x, int y);

private:
    /// Frames in full colour in the entries of a palette, by the frame: made as they are drawn.
    mutable std::map<const content::image*, content::image> entries_;
};

} // namespace starspeed::games::screens
