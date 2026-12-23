#pragma once
// The mark of a list that holds more than it shows, the same on every page: an arrow's head at
// either end of an upright bar, bright while there is more that way and dim while there is not, and
// between them a thumb as long, in proportion, as the part of the list shown, where that part is.

#include "input/input.h"
#include "render/renderer.h"

namespace starspeed::games::ui {

/// Which way the mouse's wheel turned this tick, however many notches: -1 up, 1 down, 0 not at
/// all (for what moves a step at a time).
inline int wheel_way(const input::input_state& in) {
    return static_cast<int>(in.code_pressed("mouse:wheel_down")) -
           static_cast<int>(in.code_pressed("mouse:wheel_up"));
}

/// How many notches the wheel turned this tick, those down less those up, for a list to scroll by.
/// None in a tick that also takes a line, by a click or by the choosing key: what is taken is what
/// the page last drawn shows, not what the notch would have brought in its place.
inline int list_notches(const input::input_state& in) {
    if (in.code_pressed("mouse:left") || in.pressed("ui.select"))
        return 0;
    return in.times_pressed("mouse:wheel_down") - in.times_pressed("mouse:wheel_up");
}

/// The colours of a scroll bar.
struct scroll_bar_look {
    int bright = 250; ///< the thumb, and an arrow while there is more its way
    /// An arrow while there is no more its way, and the line the thumb runs on (-1: not drawn).
    int dim = 247;
};

/// Which lines of a list are shown, and the bar that says so.
struct scroll_bar {
    render::rect area{}; ///< the bar, its arrows' boxes (as high as it is wide) at its ends
    int first = 0;       ///< the first line shown
    int shown = 1;       ///< how many are shown at once
    int count = 0;       ///< how many there are
    int reach = 0;       ///< how far beside the bar and round its arrows a click still takes them

    /// Whether there is more than is shown: only then is there a bar.
    bool needed() const { return count > shown; }
    bool above() const { return first > 0; }
    bool below() const { return first + shown < count; }

    /// The box of the arrow up, of the arrow down, and what is between them.
    render::rect up() const { return {area.x, area.y, area.w, head()}; }
    render::rect down() const { return {area.x, area.y + area.h - head(), area.w, head()}; }
    render::rect track() const;
    /// The thumb: inside the track, at its top only with the first line shown and at its bottom
    /// only with the last (empty where there is no room for one).
    render::rect thumb() const;

    /// Whether (x, y) is on the bar (never while there is none).
    bool on(int x, int y) const;
    /// What a click at (x, y) asks for: -1 and 1 the arrows (a notch of the wheel), -2 and 2 the
    /// track above and below the thumb (a page), 0 nothing.
    int press(int x, int y) const;

    /// Draws the bar, if there is one.
    void draw(render::renderer& r, const scroll_bar_look& look) const;

private:
    int head() const { return area.w < area.h / 2 ? area.w : area.h / 2; }
};

/// The thumb of a bar on `track` for `shown` of `count` lines from `first`.
render::rect scroll_thumb(const render::rect& track, int first, int shown, int count);

/// Draws the line a thumb runs on and the thumb, on `track`.
void draw_scroll_track(render::renderer& r, const render::rect& track, int first, int shown,
                       int count, const scroll_bar_look& look);

/// How wide a bar is beside lines `step` apart, where there are `room` units for it: an odd number,
/// two thirds of the step (at most 15), or less where there is less room, but at least 5.
int scroll_bar_width(int step, int room);

/// The bar's place at the right of a list whose lines end at `text_right`, in a window that ends at
/// `window_right`: in the middle of the room between them, or at the window's edge where there is
/// too little.
render::rect scroll_bar_beside(int text_right, int window_right, int y, int h, int step);

} // namespace starspeed::games::ui
