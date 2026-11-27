#pragma once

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
    int x = 0, y = 0;     ///< for pointers: position in the logical 320x200 space; for sticks: how far the stick is pushed, as a signed byte each way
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
    /// What is held now counts as not held, and its repeats are not seen, until it has been let go and pressed
    /// again (for when the screen changes under a held key).
    void ignore_held();
    /// Call once at the end of each simulation tick.
    void end_tick();

    bool down(const std::string& action) const;
    bool pressed(const std::string& action) const;
    bool released(const std::string& action) const;
    /// Whether a held key of `action` repeated (as the system repeats keys) since the last `end_tick`.
    bool repeated(const std::string& action) const;
    /// Whether any key or pad button went down since the last `end_tick` (whatever it is
    /// bound to; the mouse's buttons do not count).
    bool any_pressed() const { return any_pressed_; }
    /// Whether the input named `code` ("key:a") went down since the last `end_tick`, whatever it is
    /// bound to (for typing).
    bool code_pressed(const input_code& code) const { return pressed_codes_.contains(code); }
    /// Every input that went down since the last `end_tick`.
    const std::set<input_code>& codes_pressed() const { return pressed_codes_; }
    /// Whether the input named `code` is held now, whatever it is bound to.
    bool code_down(const input_code& code) const { return held_.contains(code) && !ignored_.contains(code); }
    int pointer_x() const { return x_; }
    int pointer_y() const { return y_; }
    /// How far the pointer moved since the last `end_tick` (the first position seen is not a move).
    int pointer_dx() const { return dx_; }
    int pointer_dy() const { return dy_; }
    /// How far a joystick is pushed (a signed byte each way), and how much of the pointer's movement it made.
    int stick_x() const { return stick_x_; }
    int stick_y() const { return stick_y_; }
    int stick_pointer_dx() const { return stick_dx_; }
    int stick_pointer_dy() const { return stick_dy_; }
    // (A stick pushed over moves the pointer by `stick_step` at the end of each tick, inside the 320 by 200 screen.)

private:
    bool any_held(const std::string& action) const;

    const bindings* bindings_;
    std::set<input_code> held_;
    std::set<input_code> ignored_; ///< held, but not since the screen changed (see `ignore_held`)
    std::set<std::string> pressed_, released_, repeated_;
    std::set<input_code> pressed_codes_;
    int x_ = 0, y_ = 0, dx_ = 0, dy_ = 0;
    int raw_x_ = 0, raw_y_ = 0; ///< where the device last said the pointer is
    int stick_x_ = 0, stick_y_ = 0;
    int stick_dx_ = 0, stick_dy_ = 0; ///< the part of this tick's pointer movement that a stick made
    bool seen_pointer_ = false;
    bool any_pressed_ = false;
};

} // namespace starspeed::input
