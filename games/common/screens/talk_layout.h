#pragma once
// Where the translator display of a conversation puts its parts: the record the screen is drawn and
// hit-tested from. A game's content gives it (the original games' own values, or a pack's
// `layouts/talk.json`); every position is in the units of its space.

#include "core/layout.h"
#include "core/words.h"
#include "render/renderer.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::games::screens {

struct talk_layout {
    /// The panel of the original games: 1 and 2 scroll the words up and down, 3 to 8 are the
    /// choices of the left-hand list (two columns), 9 and 10 the right-hand buttons. A layout
    /// gives its own number of choices and buttons (`choice_count`, `button_count`); these are
    /// what it has when it gives none.
    static constexpr int scroll_count = 2;
    static constexpr int original_choices = 6;
    static constexpr int original_buttons = 2;
    static constexpr int place_count = scroll_count + original_choices + original_buttons;
    /// The most choices and buttons a layout may give. A node of the dialogue file has three slots
    /// for the buttons, and six for the left-hand list; a state whose list a script fills may have
    /// more there. (A place's number is less than 99, which stands for none.)
    static constexpr int most_choices = 90;
    static constexpr int most_buttons = 3;
    /// The ways a key moves the pointer, in the order of a place's moves.
    enum direction { up, down, right, left };

    struct point {
        int x = 0, y = 0;
        friend constexpr bool operator==(const point&, const point&) = default;
    };
    /// A rectangle filled with one palette entry.
    struct fill {
        render::rect area;
        int colour = 0;
        friend constexpr bool operator==(const fill&, const fill&) = default;
    };
    /// A rectangle in which one palette entry is drawn as another (a light that flashes).
    struct swap {
        render::rect area;
        int from = 0, to = 0;
        friend constexpr bool operator==(const swap&, const swap&) = default;
    };
    /// A place of the panel: the pointer is in it when it is strictly inside the bounds; its
    /// button's sprite is drawn at `corner`.
    struct place {
        int left = 0, right = 0, top = 0, bottom = 0;
        point corner;
        friend constexpr bool operator==(const place&, const place&) = default;
    };
    /// A run of palette entries that turn one place a step (`way` 1 or -1).
    struct colour_turn {
        int first = 0, count = 1, way = 1;
        friend constexpr bool operator==(const colour_turn&, const colour_turn&) = default;
    };
    /// The colours of a kind of terrain that turn: at every step, or (`flickers`) in bursts that
    /// start at random.
    struct terrain_colours {
        int terrain = 0;
        bool flickers = false;
        std::vector<colour_turn> turns;
        friend bool operator==(const terrain_colours&, const terrain_colours&) = default;
    };
    /// Where each key leads from each place, for one arrangement of the panel: the place's number
    /// (1 to 10), or 0 for nowhere.
    using moves_of_arrangement = std::vector<std::array<int, 4>>;

    core::layout_space space;

    // The scene: the terrain picture with the species' animation over it, which draws the panel.
    point scene;
    int clear_colour = 0;
    /// How many of the palette's first entries the animation's own colours may take.
    int scene_colours = 256;
    std::vector<terrain_colours> terrains;

    // The panel's places and the keys' moves between them. The places are numbered from 1: the
    // two scrolls, then the choices, then the buttons.
    int choice_count = original_choices; ///< the places of the left-hand list
    int button_count = original_buttons; ///< the places of the right-hand buttons
    std::vector<place> places = std::vector<place>(place_count);
    /// Where in a place a key's move looks for the place it lands in (from the place's corner).
    point probe;
    /// The arrangement of a node's choices, by left-hand count times (the buttons plus one) plus
    /// right-hand count.
    std::vector<int> arrangements;
    /// The keys' moves, by arrangement.
    std::vector<moves_of_arrangement> moves;

    // The sprites, cut from the buttons' picture (the picture of this name).
    std::string buttons_picture = "talk.buttons";
    render::rect scroll_up_cut, scroll_down_cut, scroll_up_lit_cut, scroll_down_lit_cut, button_cut,
        button_lit_cut;

    /// The right-hand buttons' own sprites (the left-hand ones' when not given).
    std::optional<render::rect> right_button_cut, right_button_lit_cut;

    // The bar under the window, drawn afresh with each node's choices.
    fill bar, button_area;
    point scroll_up_at, scroll_down_at;

    // The window the alien's words are in.
    render::rect window;
    int window_colour = 0;
    int text_x = 0;        ///< where a line starts
    int text_depth = 0;    ///< a line that starts below this (from the window's top) is not drawn
    int centred_width = 0; ///< the width lines are centred in, from `text_x`
    int text_colour = 0;

    // The choices' labels.
    point left_label;       ///< from the corner of its place
    int right_label_x = 0;  ///< across the screen
    int right_label_dy = 0; ///< from the corner of its place
    /// Where each right-hand label starts, from the corner of its place; when not given, every
    /// label starts at `right_label_x` (the buttons are under each other).
    std::optional<int> right_label_dx;
    point shadow; ///< from the label
    int label_colour = 0, label_shadow = 0;
    /// Which of the game's `body` fonts sets the labels: 0, the first (the default), or 1, the
    /// second (the one made for screens drawn a pixel to a unit).
    int label_font = 0;
    /// Whether the lit place's label is drawn again over its lit picture (for a lit picture that
    /// covers the whole button; false: the label stays under it, as in the original games).
    bool label_over_lit = false;

    // The lit place's flash, and the scroll arrows' lights.
    point lit_inset; ///< the flash's area within a place, from its left and top
    int choice_colour = 0, choice_flash = 0, arrow_colour = 0, arrow_flash = 0;
    swap more_above, more_below;

    /// The talk shown as a call with captions, in place of the panel: the whole screen in a thin
    /// bezel with the speaker's name and a signal light, the scene, what is said in two lines at a
    /// time over a soft shade, and after the last of them the choices under it. A button and keys
    /// open a list of what the talk has said and been answered. The panel's places, window and
    /// sprites are then not drawn. A layout that gives none (the original games') has the panel.
    struct captions_look {
        int bezel_top = 40; ///< the bezel's strip along the top, with the name and the light
        int bezel_edge = 8; ///< its width at the other three edges
        int bezel_colour = 0, bezel_line = 0;
        int name_colour = 0, light_colour = 0;
        point scene{0, 40};                      ///< where the scene's corner is
        int width = 1200;                        ///< the widest a caption's line may be
        int bottom = 708;                        ///< the foot of the second line's room
        int line = 48;                           ///< from one line to the next
        int colour = 0, marks_colour = 0;        ///< the words; the page's figure
        int shade_top = 580, shade_bottom = 720; ///< the soft shade behind the words
        int shade_alpha = 200;                   ///< how dark it is at its foot, 0 to 255
        /// The replies' area runs from `choices_top` to the bezel; the replies stand as a block in
        /// its middle, a line `choice_step` below the one before.
        int choices_top = 736, choice_step = 46;
        /// The most replies under each other: more go on in a column beside (0: one column).
        int choice_rows = 0;
        int choice_colour = 0, chosen_colour = 0;
        std::string review_label = "Review"; ///< the button that opens the list
        render::rect review_button{};
        std::vector<std::string> review_keys;  ///< the input codes that open and close it
        render::rect review_area{};            ///< where the list is
        int review_panel = 0, review_line = 0; ///< the list's fill and frame
        friend bool operator==(const captions_look&, const captions_look&) = default;
    };
    std::optional<captions_look> captions;

    /// A talk held over a live cockpit (see `live_call`), in place of one that takes the cockpit's
    /// place: it needs `captions`, which the full screen shows it by. The places here are in the
    /// cockpit's space. A layout that gives none (the original games') has the talk on its own
    /// page.
    struct live_call_look {
        int captions_bottom = 340;   ///< where a caption's lower line ends on the view screen
        int letters_per_second = 15; ///< how fast their pages turn
        int connect_ticks = 35;      ///< the picture opening
        int grow_ticks = 35;         ///< going to full screen
        int hold_ticks = 35;         ///< how long Escape is held to hang up
        std::string answer_words = core::tr("live_call.answer_words");
        std::string seat_words = core::tr("live_call.seat_words");
        std::string hang_up_words = core::tr("live_call.hang_up_words");
        std::string pause_words = core::tr("live_call.pause_words");
        std::string tap_words = core::tr("live_call.tap_words");
        std::string holding_words = core::tr("live_call.holding_words");
        /// How long a caller waits for an answer on the view screen before the call drops, in
        /// ticks (0: for ever). A dropped call counts as one hung up.
        int wait_ticks = 2100;
        int live_ticks = 280;       ///< how often a call that goes on is heard (0: never)
        int ring_every_ticks = 210; ///< how often a call that is offered rings
        /// The console's line as an answer is wanted and again ten seconds before the call drops,
        /// and as a call is offered; `%s` is the caller's name.
        std::string waiting_words = core::tr("live_call.waiting_words");
        std::string ringing_words = core::tr("live_call.ringing_words");
        std::string ringing_light =
            core::tr("live_call.ringing_light"); ///< the light over the window as it rings
        /// The strip over the call in a fight; `%d` is what the hull has left.
        std::string hull_words = core::tr("live_call.hull_words");
        std::string hit_words = core::tr("live_call.hit_words");
        std::string fight_words = core::tr("live_call.fight_words");
        std::string collision_words = core::tr("live_call.collision_words");
        /// Said after a choice to trade that a fight takes away.
        std::string no_trade_words = core::tr("live_call.no_trade_words");
        friend bool operator==(const live_call_look&, const live_call_look&) = default;
    };
    std::optional<live_call_look> call;

    /// How many places the panel has.
    int total_places() const { return scroll_count + choice_count + button_count; }
    /// The number of the first choice's place, and of the first button's.
    int first_choice() const { return scroll_count + 1; }
    int first_button() const { return scroll_count + choice_count + 1; }
    /// The arrangement's index in `arrangements` for a node of `left` choices and `right` buttons.
    /// A node with more buttons than the panel has places for (the originals' files have some) is
    /// arranged as one with all of them, so that it never takes another node's arrangement.
    std::size_t arrangement_index(int left, int right) const {
        return static_cast<std::size_t>(std::min(right, button_count) + left * (button_count + 1));
    }

    friend bool operator==(const talk_layout&, const talk_layout&) = default;
};

/// Every colour of `layout`, the page's ground first.
inline std::vector<int*> talk_colours(talk_layout& layout) {
    auto& l = layout;
    std::vector<int*> out{&l.clear_colour,  &l.bar.colour,      &l.button_area.colour,
                          &l.window_colour, &l.text_colour,     &l.label_colour,
                          &l.label_shadow,  &l.choice_colour,   &l.choice_flash,
                          &l.arrow_colour,  &l.arrow_flash,     &l.more_above.from,
                          &l.more_above.to, &l.more_below.from, &l.more_below.to};
    if (l.captions) {
        auto& c = *l.captions;
        out.insert(out.end(), {&c.bezel_colour, &c.bezel_line, &c.name_colour, &c.light_colour,
                               &c.colour, &c.marks_colour, &c.choice_colour, &c.chosen_colour,
                               &c.review_panel, &c.review_line});
    }
    return out;
}

} // namespace starspeed::games::screens
