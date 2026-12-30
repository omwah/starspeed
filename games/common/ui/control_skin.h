#pragma once
// The looks of the controls (controls.h): for each kind of control, and each variant of a kind,
// what it is drawn with at rest, with the focus, held down and greyed. A look is colours (entries
// of the page's palette) and, if wanted, a picture stretched from its corners, which has a palette
// or is in full colour (and clear where it is).

#include "content/content.h"
#include "games/common/ui/controls.h"
#include "render/renderer.h"

#include <array>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace starspeed::games::ui {

enum class control_state { normal, focused, held, greyed };
inline constexpr std::size_t control_states = 4;

/// A picture cut in nine at `border` pixels from each edge: the corners keep their size, the edges
/// and the middle are stretched, so that one small picture makes a box of any size.
struct stretched_picture {
    std::array<content::image, 9> parts; ///< all with a palette's entries, or all in full colour
    int border = 0;
    /// The parts of one in full colour in the entries of the palette they were last drawn in, where
    /// 256 colours are drawn (null: not drawn there yet).
    struct in_entries {
        content::palette colours;
        std::array<content::image, 9> parts;
    };
    mutable std::shared_ptr<const in_entries> entries{};
};
/// Cuts `cut` of `sheet` (of a palette or in full colour) in nine. Null if the cut is not inside
/// the sheet or the border does not fit in it.
std::shared_ptr<const stretched_picture> cut_stretched(const content::image& sheet,
                                                       const render::rect& cut, int border);
void draw_stretched(render::renderer& r, const stretched_picture& picture,
                    const render::rect& area);

/// What one state of a look says; what it leaves out is what is under it. A colour of -1 is not
/// drawn.
struct state_look {
    std::optional<int> text, fill, frame, mark;
    std::shared_ptr<const stretched_picture> picture;
};

struct control_skin {
    int row = 18;                               ///< how tall a control of one line is
    int pad = 6;                                ///< the room inside a control or a panel
    int gap = 4;                                ///< between controls
    /// Kept clear between a row's words and what is beside them: a control's value, or the next
    /// cell of a line.
    int gutter = 0;
    int line_gap = 1;                           ///< between the lines of a scrolling area
    toggle_style toggles = toggle_style::check; ///< how on and off are drawn
    /// By name: "default", a part of a control (`look_parts`), or a kind and a variant
    /// ("button.danger").
    std::map<std::string, std::array<state_look, control_states>, std::less<>> looks;

    /// The look of `part` (with `variant`, if not empty) in `state`: the default's, the kind's and
    /// the variant's at rest, and then theirs in that state, each over what is before it.
    state_look look(std::string_view part, std::string_view variant, control_state state) const;
};

/// The style a file or a script writes as `name` ("check", "switch" or "pair"), if it is one.
std::optional<toggle_style> toggle_style_of(std::string_view name);
/// What is wrong with asking for `name`, which is no style: full sentences that name the three.
std::string no_such_toggle_style(std::string_view name);

/// The name of every look there is to give, "default" first and "button.danger" among them.
std::span<const std::string_view> look_parts();

/// The colours of a skin by what they colour ("button", "button_edge", "switch_on"): entries of
/// the page's palette, -1 for one that is not drawn.
using control_theme = std::map<std::string, int, std::less<>>;

/// Whether the colour `name` of a theme must be one: words, the page's ground and the scroll bar
/// cannot be left out, as -1 leaves out others.
bool always_drawn(std::string_view name);

/// Every colour there is a name for, at its default.
const control_theme& default_theme();

/// The skin of colours alone, in the colours of `theme` (the default's where it names none).
control_skin themed_skin(const control_theme& theme);

} // namespace starspeed::games::ui
