#include "input/input.h"

#include <algorithm>

namespace starspeed::input {

void bindings::set(const std::string& action, std::vector<input_code> codes) {
    map_[action] = std::move(codes);
}

void bindings::add(const std::string& action, input_code code) {
    auto& v = map_[action];
    if (std::ranges::find(v, code) == v.end())
        v.push_back(std::move(code));
}

void bindings::apply_overrides(const bindings& overrides) {
    for (const auto& [action, codes] : overrides.map_)
        map_[action] = codes;
}

const std::vector<input_code>& bindings::codes(const std::string& action) const {
    static const std::vector<input_code> none;
    auto it = map_.find(action);
    return it == map_.end() ? none : it->second;
}

bool is_modifier(const input_code& code) {
    return code.starts_with("key:") && (code.ends_with("_alt") || code.ends_with("_shift") ||
                                        code.ends_with("_ctrl") || code.ends_with("_gui"));
}

bool is_push(const input_code& code) {
    return code.starts_with("pad:") &&
           (code.ends_with("_trigger") || code.starts_with("pad:right_stick_"));
}

bool input_state::any_held(const std::string& action) const {
    return std::ranges::any_of(bindings_->codes(action),
                               [&](const input_code& c) { return code_down(c); });
}

void input_state::handle(const input_event& e) {
    if (e.type == input_event::kind::stick) {
        stick_x_ = e.x;
        stick_y_ = e.y;
        if (stick_step(e.x) != 0 || stick_step(e.y) != 0)
            pad_last_ = true;
        return;
    }
    if (e.type == input_event::kind::pointer) {
        // The pointer stays inside the space; its movement counts wherever it goes.
        if (seen_pointer_) {
            dx_ += e.x - raw_x_;
            dy_ += e.y - raw_y_;
        }
        seen_pointer_ = true;
        raw_x_ = e.x;
        raw_y_ = e.y;
        x_ = std::clamp(e.x, 0, space_.width * space_.per_unit - 1);
        y_ = std::clamp(e.y, 0, space_.height * space_.per_unit - 1);
        return;
    }
    if (e.repeat) {
        // Nothing goes down or up: the actions of a held key are only noted as repeated.
        if (code_down(e.code))
            for (const auto& [action, codes] : bindings_->all())
                if (std::ranges::find(codes, e.code) != codes.end())
                    repeated_.insert(action);
        return;
    }
    if (e.pressed && ignored_.contains(e.code))
        return; // (still the press from before the screen changed)
    if (e.pressed && !e.code.starts_with("mouse:") && !is_modifier(e.code) && !is_push(e.code))
        any_pressed_ = true;
    if (e.pressed && (e.code.starts_with("pad:") || e.code.starts_with("key:")))
        pad_last_ = e.code.starts_with("pad:");
    // Which actions use this code, and were they down before?
    std::vector<std::string> affected;
    std::vector<bool> was_down;
    for (const auto& [action, codes] : bindings_->all()) {
        if (std::ranges::find(codes, e.code) != codes.end()) {
            affected.push_back(action);
            was_down.push_back(any_held(action));
        }
    }
    if (e.pressed && !held_.contains(e.code))
        pressed_codes_.insert(e.code), ordered_codes_.push_back(e.code), ++press_counts_[e.code];
    if (!e.pressed && code_down(e.code))
        released_codes_.insert(e.code);
    if (e.pressed)
        held_.insert(e.code);
    else
        held_.erase(e.code), ignored_.erase(e.code);
    for (std::size_t i = 0; i < affected.size(); ++i) {
        const bool now = any_held(affected[i]);
        if (now && !was_down[i])
            pressed_.insert(affected[i]);
        if (!now && was_down[i])
            released_.insert(affected[i]);
    }
}

void input_state::ignore_held() {
    ignored_ = held_;
    // (A modifier stays held: it does nothing by itself, and the key pressed with it may be for the
    // new screen, as Alt-Q is on any.)
    std::erase_if(ignored_, is_modifier);
}

void input_state::swallow_presses() {
    pressed_.clear();
    pressed_codes_.clear();
    ordered_codes_.clear();
    press_counts_.clear();
    any_pressed_ = false;
}

void input_state::end_tick() {
    pressed_.clear();
    released_.clear();
    repeated_.clear();
    pressed_codes_.clear();
    released_codes_.clear();
    ordered_codes_.clear();
    press_counts_.clear();
    const auto rest = [](int value, int by) { return value - divided(value, by) * by; };
    steer_part_x_ =
        rest(steer_part_x_ + (dx_ - stick_dx_) * core::layout_space::default_width, steer_units());
    steer_part_y_ =
        rest(steer_part_y_ + (dy_ - stick_dy_) * core::layout_space::default_width, steer_units());
    const auto fine_rest = [this](int part, int moved) {
        const long long value = part + fine_moved(moved);
        return static_cast<int>(value - fine_divided(value, steer_units()) * steer_units());
    };
    steer_fine_x_ = fine_rest(steer_fine_x_, dx_ - stick_dx_);
    steer_fine_y_ = fine_rest(steer_fine_y_, dy_ - stick_dy_);
    dx_ = dy_ = 0;
    stick_dx_ = stick_dy_ = 0;
    stick_steer_x_ = stick_steer_y_ = 0;
    any_pressed_ = false;
    // A stick moves the pointer a step each tick (the next tick sees it as a move of the pointer).
    const int sx = stick_step(stick_x_), sy = stick_step(stick_y_);
    if (sx != 0 || sy != 0) {
        // (A step is of the default space's size, scaled to this one, and never lost altogether.)
        const auto scaled = [this](int step, int extent, int of) {
            const int s = step * extent * space_.per_unit / of;
            return s != 0 || step == 0 ? s : step < 0 ? -1 : 1;
        };
        const int nx = std::clamp(x_ + scaled(sx, space_.width, core::layout_space::default_width),
                                  0, space_.width * space_.per_unit - 1);
        const int ny =
            std::clamp(y_ + scaled(sy, space_.height, core::layout_space::default_height), 0,
                       space_.height * space_.per_unit - 1);
        stick_dx_ = dx_ = nx - x_;
        stick_dy_ = dy_ = ny - y_;
        // (A step that was not cut short steers as it does in the default space, whatever this
        // one's size.)
        const int full_x = scaled(sx, space_.width, core::layout_space::default_width);
        const int full_y = scaled(sy, space_.height, core::layout_space::default_height);
        stick_steer_x_ =
            nx - x_ == full_x ? sx : (nx - x_) * core::layout_space::default_width / steer_units();
        stick_steer_y_ =
            ny - y_ == full_y ? sy : (ny - y_) * core::layout_space::default_width / steer_units();
        x_ = raw_x_ = nx;
        y_ = raw_y_ = ny;
        seen_pointer_ = true;
    }
}

void input_state::set_space(const pointer_space& space) {
    if (space == space_)
        return;
    // (The same place of the picture, in proportion, which is where the window keeps a held
    // pointer.)
    const auto moved = [](int at, int from, int to) {
        return std::clamp(static_cast<int>(static_cast<long long>(at) * to / from), 0, to - 1);
    };
    x_ = moved(x_, space_.width * space_.per_unit, space.width * space.per_unit);
    y_ = moved(y_, space_.height * space_.per_unit, space.height * space.per_unit);
    raw_x_ = x_;
    raw_y_ = y_;
    dx_ = dy_ = stick_dx_ = stick_dy_ = 0;
    stick_steer_x_ = stick_steer_y_ = steer_part_x_ = steer_part_y_ = 0;
    steer_fine_x_ = steer_fine_y_ = 0;
    seen_pointer_ = false;
    space_ = space;
}

bool input_state::down(const std::string& action) const {
    return any_held(action);
}
bool input_state::pressed(const std::string& action) const {
    return pressed_.contains(action);
}
bool input_state::released(const std::string& action) const {
    return released_.contains(action);
}
bool input_state::repeated(const std::string& action) const {
    return repeated_.contains(action);
}

bool input_state::shares_code(const std::string& a, const std::string& b) const {
    const auto& mine = bindings_->codes(a);
    const auto& theirs = bindings_->codes(b);
    return std::any_of(mine.begin(), mine.end(), [&](const input_code& code) {
        return std::find(theirs.begin(), theirs.end(), code) != theirs.end();
    });
}

} // namespace starspeed::input
