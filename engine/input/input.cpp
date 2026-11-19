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

bool input_state::any_held(const std::string& action) const {
    return std::ranges::any_of(bindings_->codes(action),
                               [&](const input_code& c) { return held_.contains(c); });
}

void input_state::handle(const input_event& e) {
    if (e.type == input_event::kind::pointer) {
        if (seen_pointer_) {
            dx_ += e.x - x_;
            dy_ += e.y - y_;
        }
        seen_pointer_ = true;
        x_ = e.x;
        y_ = e.y;
        return;
    }
    if (e.pressed && !e.code.starts_with("mouse:"))
        any_pressed_ = true;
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
        pressed_codes_.insert(e.code);
    if (e.pressed)
        held_.insert(e.code);
    else
        held_.erase(e.code);
    for (std::size_t i = 0; i < affected.size(); ++i) {
        const bool now = any_held(affected[i]);
        if (now && !was_down[i])
            pressed_.insert(affected[i]);
        if (!now && was_down[i])
            released_.insert(affected[i]);
    }
}

void input_state::end_tick() {
    pressed_.clear();
    released_.clear();
    pressed_codes_.clear();
    dx_ = dy_ = 0;
    any_pressed_ = false;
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

} // namespace starspeed::input
