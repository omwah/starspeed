#pragma once
// Where the ending puts what it shows, and in which colours: its layout record.

#include "core/error.h"
#include "core/layout.h"
#include "games/common/ui/colour_places.h"

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::common {

/// One of the colour fades of the outcome: the colours `first..last` become a gradient, and the
/// last of them goes from `from` to `to` (VGA 6-bit values) over the fade.
struct ending_fade {
    std::array<int, 3> from{}, to{};
    int first = 0, last = 0;

    friend bool operator==(const ending_fade&, const ending_fade&) = default;
};

/// One way the game can end, as the layout declares it. The fades are what every outcome has; the
/// rest is optional: a name to ask for it by, the words of its page and the scene it plays. An
/// outcome with no words has the page the game's rules make for it (the original games'
/// sentence plan), and one with no scene plays the ending's own.
struct ending_outcome_record {
    std::string name; ///< what a rule or a talk names it by (may be empty)
    std::array<std::vector<int>, 2>
        passes; ///< the fades its two passes run (by their place in `fades`)
    std::vector<std::string> paragraphs; ///< its page, a paragraph to each (none: the game's rules)
    std::string prompt;                  ///< the line that asks for a key, with the page
    std::string scene;                   ///< the animation it plays (empty: the ending's own)
    /// Its own part of the ending's picture to rise instead of the planet's `cut` (x, y, width and
    /// height; none: the planet's).
    std::optional<std::array<int, 4>> cut;

    friend bool operator==(const ending_outcome_record&, const ending_outcome_record&) = default;
};

/// Everything the ending places, in the units of its own space. A game's content gives it (the
/// original games' is their own values); nothing of where the ending draws is fixed in its code.
struct ending_layout {
    /// A place in the space's units.
    struct place {
        int x = 0, y = 0;
        friend bool operator==(const place&, const place&) = default;
    };
    /// Words set from `at` down, broken into lines no wider than `width` units.
    struct text_block {
        place at;
        int width = 0;
        friend bool operator==(const text_block&, const text_block&) = default;
    };
    /// The stars drifting behind the scene and the planet.
    struct star_field {
        place centre;              ///< where the middle of the field is drawn
        int width = 0, height = 0; ///< the field they wrap in (at most 512 either way)
        int spread = 1; ///< each star's place from the middle is drawn that many times as far
        friend bool operator==(const star_field&, const star_field&) = default;
    };
    /// The colony's planet: cut from the ending's picture, it rises from `start_y` to `stop_y`, and
    /// is carried off until it is at `gone_y`.
    struct planet_path {
        int cut_x = 0, cut_y = 0, width = 0, height = 0; ///< its part of the ending's picture
        int x = 0, start_y = 0, stop_y = 0, gone_y = 0;
        friend bool operator==(const planet_path&, const planet_path&) = default;
    };

    /// A ground painted under the page's words for them to be read on: `colour` fills it, and a
    /// frame `edge` units wide (0 for none) is drawn inside it in the words' colour, fading with
    /// them. With a `foot` (0 or more; -1 for none) it ends that many units under the page's last
    /// line, where that is above its own bottom: a short page has a short ground.
    struct ground {
        int x = 0, y = 0, width = 0, height = 0;
        int colour = 0;
        int edge = 0;
        int foot = -1;
        friend bool operator==(const ground&, const ground&) = default;
    };

    core::layout_space space;
    /// The colour of the words: a palette entry, which takes the colour `text_shade` (VGA 6-bit
    /// values) as they fade in, or another colour (ui/colour_places.h), which is what they are
    /// then.
    int text_colour = 0;
    std::array<int, 3> text_shade{};
    std::string fonts;                 ///< the name of the fonts the words are in
    int text_font = 0, title_font = 0; ///< which of them: the words', and the closing title's
    star_field stars;
    place scene;                ///< where the corner of the scenes' pictures goes
    text_block page, narration; ///< the page of the outcome; the words over the scene
    place closing_title, closing_line;
    /// Where the outcome's title heads its page, in the title's font (none: the page has no
    /// heading), and the ground under the page (none: the words lie on the scene).
    std::optional<place> page_heading;
    std::optional<ground> page_panel;
    planet_path planet;
    int glow_first = 0, glow_last = 0; ///< the colours that start black as the planet comes in
    std::vector<ending_fade> fades;    ///< the colour fades
    /// The outcomes the game can end in, in the order a rule numbers them (the original games'
    /// three, "foothold", "safe haven" and "supremacy", have two passes each).
    std::vector<ending_outcome_record> outcomes;
    /// The most outcomes a record may declare.
    static constexpr std::size_t most_outcomes = 16;

    /// The place in `outcomes` of the outcome called `name`, or, for no name, of number `variant`
    /// (kept within the list); -1 if there is none.
    int outcome_index(std::string_view name, int variant) const;

    friend bool operator==(const ending_layout&, const ending_layout&) = default;
};

/// The colours of `layout` that are no part of a run of entries.
inline std::vector<int*> ending_colours(ending_layout& layout) {
    std::vector<int*> out{&layout.text_colour};
    if (layout.page_panel)
        out.push_back(&layout.page_panel->colour);
    return out;
}

/// Reads a layout record from its JSON (`file` names it in what is said of a mistake). Every key
/// is needed but `shape`, `text_shade` (where `text_colour` is no palette entry), `stars.spread`,
/// `page_heading` and `page_panel`; an outcome is two lists of fades, or an object with `passes`
/// and, if it has them, `name`, `paragraphs`, `prompt`, `scene` and `cut`; a key it does not know,
/// a value of the wrong kind or out of range is refused, naming the file and the place. `names` are
/// the colours the pack names (null: any name is taken for one, unseen).
core::result<ending_layout> read_ending_layout(std::string_view text, const std::string& file,
                                               const ui::colour_names* names = nullptr);

} // namespace starspeed::games::common
