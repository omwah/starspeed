#pragma once

#include "core/layout.h"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace starspeed::input {

/// A physical input, identified by a platform-independent name such as
/// "key:space", "key:left", "pad:south", "pad:dpad_up" or "mouse:left".
/// Names are lower case. The platform layer is the only code that knows how
/// to produce them; everything else just compares strings.
using input_code = std::string;

/// A raw input transition coming from the platform layer.
struct input_event {
    enum class kind { button, pointer, stick };
    kind type = kind::button;
    input_code code;      ///< for buttons
    bool pressed = false; ///< for buttons: true = went down, false = went up
    int x = 0, y = 0; ///< for pointers: position in the pixels of the picture; for sticks: how far
                      ///< the stick is pushed, as a signed byte each way
    bool repeat = false;  ///< for buttons: a held key's automatic repeat, not a new press
};

/// How many pixels a pointer driven by a stick moves in a step for a deflection of -128..127 (as a signed byte): none
/// inside a dead zone of 16, then 1, 4, 8 and 32 as the stick goes further, either way. (The original's table.)
constexpr int stick_step(int deflection) {
    const int a = deflection < 0 ? -deflection : deflection;
    const int s = a < 16 ? 0 : a < 40 ? 1 : a < 70 ? 4 : a < 100 ? 8 : 32;
    return deflection < 0 ? -s : s;
}

/// Maps the game's named actions ("fire", "thrust", "menu.select") to inputs.
/// Games register default bindings; the settings file can rebind them, so the
/// same action can be driven from keyboard, mouse or gamepad.
class bindings {
public:
    void set(const std::string& action, std::vector<input_code> codes);
    /// Adds a code to an action's list if it is not there yet.
    void add(const std::string& action, input_code code);
    /// Forgets an action's list.
    void erase(const std::string& action) { map_.erase(action); }
    /// Replaces the bindings of every action present in `overrides`, keeps the rest.
    void apply_overrides(const bindings& overrides);

    const std::vector<input_code>& codes(const std::string& action) const;
    const std::map<std::string, std::vector<input_code>>& all() const { return map_; }

private:
    std::map<std::string, std::vector<input_code>> map_;
};

/// Where the pointer lives: the space the screen on display lays itself out in, and the pixels of
/// the picture to a unit of it.
struct pointer_space {
    int width = core::layout_space::default_width;
    int height = core::layout_space::default_height;
    int per_unit = 1;
    friend constexpr bool operator==(const pointer_space&, const pointer_space&) = default;
};

/// Whether `code` is a stick or a trigger of a gamepad pushed far enough to count as a button
/// ("pad:right_stick_left", "pad:left_trigger").
bool is_push(const input_code& code);

/// Whether `code` is a key that only changes what another does: Alt, Shift, Ctrl or the GUI key.
bool is_modifier(const input_code& code);

/// The current state of every action, built from input events.
///
/// `down` is level-triggered. `pressed` and `released` are edge-triggered:
/// true only from the event until `end_tick`, so a simulation tick sees each
/// press exactly once however many frames drew in between.
class input_state {
public:
    explicit input_state(const bindings& b) : bindings_(&b) {}

    void handle(const input_event& e);
    /// The next position of the pointer is not counted as a movement from the last.
    void forget_pointer() { seen_pointer_ = false; }
    /// What is held now counts as not held, and its repeats are not seen, until it has been let go
    /// and pressed again (for when the screen changes under a held key). Modifier keys go on being
    /// held.
    void ignore_held();
    /// Call once at the end of each simulation tick.
    void end_tick();
    /// Forgets what went down since the last `end_tick`, so that nothing after it sees those
    /// presses (a key the game took for itself goes no further).
    void swallow_presses();

    bool down(const std::string& action) const;
    bool pressed(const std::string& action) const;
    bool released(const std::string& action) const;
    /// Whether a held key of `action` repeated (as the system repeats keys) since the last `end_tick`.
    bool repeated(const std::string& action) const;
    /// Whether two actions have a code in common (a game may put one key to two, told apart by a
    /// modifier).
    bool shares_code(const std::string& a, const std::string& b) const;
    /// Whether any key or pad button went down since the last `end_tick` (whatever it is
    /// bound to). The mouse's buttons do not count, and nor does a modifier key by itself, or a
    /// stick or a trigger pushed.
    bool any_pressed() const { return any_pressed_; }
    /// Whether the last key or pad input was the pad's (a button pressed, or a stick pushed
    /// out of its dead zone), so that a line of the game may name the pad's control.
    bool pad_last() const { return pad_last_; }
    /// What the actions are bound to.
    const bindings& bound() const { return *bindings_; }
    /// Whether the input named `code` ("key:a") went down since the last `end_tick`, whatever it is
    /// bound to (for typing).
    bool code_pressed(const input_code& code) const { return pressed_codes_.contains(code); }
    /// How many times the input named `code` went down since the last `end_tick` (the mouse's wheel
    /// may give several notches in one tick).
    int times_pressed(const input_code& code) const {
        const auto it = press_counts_.find(code);
        return it == press_counts_.end() ? 0 : it->second;
    }
    /// Whether the input named `code` was let go since the last `end_tick`. One let go after
    /// `ignore_held` set it aside is not.
    bool code_released(const input_code& code) const { return released_codes_.contains(code); }
    /// Every input that went down since the last `end_tick`.
    const std::set<input_code>& codes_pressed() const { return pressed_codes_; }
    /// The same in the order they went down (one let go and pressed again within the tick is there
    /// twice): what is typed.
    const std::vector<input_code>& codes_in_order() const { return ordered_codes_; }
    /// Whether the input named `code` is held now, whatever it is bound to.
    bool code_down(const input_code& code) const { return held_.contains(code) && !ignored_.contains(code); }
    /// The space the pointer is told in. When it changes the pointer stays at the same place of the
    /// picture, in proportion, and movement not yet counted is dropped.
    void set_space(const pointer_space& space);
    /// Where the pointer is, in units of the space.
    int pointer_x() const { return x_ / space_.per_unit; }
    int pointer_y() const { return y_ / space_.per_unit; }
    /// How many units the pointer moved since the last `end_tick` (the first position seen is not a
    /// move): the units it passed from one to the next, so parts of a unit count once they make up
    /// the step to the next.
    int pointer_dx() const {
        return divided(raw_x_, space_.per_unit) - divided(raw_x_ - dx_, space_.per_unit);
    }
    int pointer_dy() const {
        return divided(raw_y_, space_.per_unit) - divided(raw_y_ - dy_, space_.per_unit);
    }
    /// The same movement as steering counts it: as if the space were the default one's width, so
    /// that crossing the picture steers alike in any space.
    int steer_dx() const { return mouse_steer_dx() + stick_steer_dx(); }
    int steer_dy() const { return mouse_steer_dy() + stick_steer_dy(); }
    /// The part of it a stick did not make.
    int mouse_steer_dx() const { return steered(steer_part_x_, dx_ - stick_dx_); }
    int mouse_steer_dy() const { return steered(steer_part_y_, dy_ - stick_dy_); }
    /// The mouse's steering finer: in `fine_steps` of a unit of steering, with the part of a step
    /// not yet told kept for the next tick as `mouse_steer_dx`'s part of a unit is, so that a pixel
    /// of movement is never lost (the quick layer of a fight in the wide world steers by it).
    static constexpr int fine_steps = 256;
    int mouse_steer_fine_dx() const { return steered_fine(steer_fine_x_, dx_ - stick_dx_); }
    int mouse_steer_fine_dy() const { return steered_fine(steer_fine_y_, dy_ - stick_dy_); }
    /// How far a joystick is pushed (a signed byte each way), and how much of the pointer's movement it made.
    int stick_x() const { return stick_x_; }
    int stick_y() const { return stick_y_; }
    int stick_pointer_dx() const { return stick_dx_ / space_.per_unit; }
    int stick_pointer_dy() const { return stick_dy_ / space_.per_unit; }
    int stick_steer_dx() const { return stick_steer_x_; }
    int stick_steer_dy() const { return stick_steer_y_; }
    // (A stick pushed over moves the pointer by `stick_step` at the end of each tick, scaled to the
    // space and kept inside it.)

private:
    bool any_held(const std::string& action) const;
    /// `value` / `by`, rounded down.
    static constexpr int divided(int value, int by) {
        return value / by - (value % by != 0 && value < 0 ? 1 : 0);
    }
    int steer_units() const { return space_.width * space_.per_unit; }
    int steered(int part, int moved) const {
        return divided(part + moved * core::layout_space::default_width, steer_units());
    }
    int steered_fine(int part, int moved) const {
        return static_cast<int>(fine_divided(part + fine_moved(moved), steer_units()));
    }
    static constexpr long long fine_moved(int moved) {
        return static_cast<long long>(moved) * core::layout_space::default_width * fine_steps;
    }
    static constexpr long long fine_divided(long long value, long long by) {
        return value / by - (value % by != 0 && value < 0 ? 1 : 0);
    }

    const bindings* bindings_;
    std::set<input_code> held_;
    std::set<input_code> ignored_; ///< held, but not since the screen changed (see `ignore_held`)
    std::set<std::string> pressed_, released_, repeated_;
    std::set<input_code> pressed_codes_, released_codes_;
    std::vector<input_code> ordered_codes_;
    std::map<input_code, int> press_counts_; ///< how many times each of them went down
    pointer_space space_;
    // (Positions and movements are kept in pixels of the picture.)
    int x_ = 0, y_ = 0, dx_ = 0, dy_ = 0;
    int steer_part_x_ = 0,
        steer_part_y_ = 0;      ///< the mouse's steering of less than a step, not yet told
    int steer_fine_x_ = 0, steer_fine_y_ = 0; ///< and of less than a fine step
    int raw_x_ = 0, raw_y_ = 0; ///< where the device last said the pointer is
    int stick_x_ = 0, stick_y_ = 0;
    int stick_dx_ = 0, stick_dy_ = 0; ///< the part of this tick's pointer movement that a stick made
    int stick_steer_x_ = 0, stick_steer_y_ = 0; ///< and as steering counts it
    bool seen_pointer_ = false;
    bool pad_last_ = false;
    bool any_pressed_ = false;
};

} // namespace starspeed::input
