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
    enum class kind { button, pointer };
    kind type = kind::button;
    input_code code;      ///< for buttons
    bool pressed = false; ///< for buttons: true = went down, false = went up
    int x = 0, y = 0;     ///< for pointers: position in the logical 320x200 space
};

/// Maps the game's named actions ("fire", "thrust", "menu.select") to inputs.
/// Games register default bindings; the settings file can rebind them, so the
/// same action can be driven from keyboard, mouse or gamepad.
class bindings {
public:
    void set(const std::string& action, std::vector<input_code> codes);
    /// Adds a code to an action's list if it is not there yet.
    void add(const std::string& action, input_code code);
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
    /// Call once at the end of each simulation tick.
    void end_tick();

    bool down(const std::string& action) const;
    bool pressed(const std::string& action) const;
    bool released(const std::string& action) const;
    /// Whether any key or pad button went down since the last `end_tick` (whatever it is
    /// bound to; the mouse's buttons do not count).
    bool any_pressed() const { return any_pressed_; }
    /// Whether the input named `code` ("key:a") went down since the last `end_tick`, whatever it is
    /// bound to (for typing).
    bool code_pressed(const input_code& code) const { return pressed_codes_.contains(code); }
    /// Whether the input named `code` is held now, whatever it is bound to.
    bool code_down(const input_code& code) const { return held_.contains(code); }
    int pointer_x() const { return x_; }
    int pointer_y() const { return y_; }
    /// How far the pointer moved since the last `end_tick` (the first position seen is not a move).
    int pointer_dx() const { return dx_; }
    int pointer_dy() const { return dy_; }

private:
    bool any_held(const std::string& action) const;

    const bindings* bindings_;
    std::set<input_code> held_;
    std::set<std::string> pressed_, released_;
    std::set<input_code> pressed_codes_;
    int x_ = 0, y_ = 0, dx_ = 0, dy_ = 0;
    bool seen_pointer_ = false;
    bool any_pressed_ = false;
};

} // namespace starspeed::input
