#include "platform/codes.h"

#include <algorithm>
#include <array>
#include <cctype>

namespace starspeed::platform {

input::input_code make_code(std::string_view device, std::string_view name) {
    std::string out(device);
    out += ':';
    for (char c : name) {
        out += (c == ' ' || c == '-')
                   ? '_'
                   : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

std::string_view pad_button_name(int n) {
    static constexpr std::array<std::string_view, 26> names = {
        "south",       "east",       "west",        "north",       "back",          "guide",
        "start",       "left_stick", "right_stick", "left_shoulder", "right_shoulder", "dpad_up",
        "dpad_down",   "dpad_left",  "dpad_right",  "misc1",       "paddle1",       "paddle2",
        "paddle3",     "paddle4",    "touchpad",    "misc2",       "misc3",         "misc4",
        "misc5",       "misc6"};
    return n >= 0 && static_cast<std::size_t>(n) < names.size() ? names[static_cast<std::size_t>(n)] : std::string_view();
}

bool is_code(std::string_view code) {
    const auto colon = code.find(':');
    if (colon == std::string_view::npos || colon + 1 == code.size())
        return false;
    const auto device = code.substr(0, colon), name = code.substr(colon + 1);
    if (device == "key")
        return make_code(device, name) == code;
    static constexpr std::array<std::string_view, 6> pushes = {
        "right_stick_left", "right_stick_right", "right_stick_up",
        "right_stick_down", "left_trigger",      "right_trigger"};
    static constexpr std::array<std::string_view, 6> mouse = {"left",  "right",    "middle",
                                                              "other", "wheel_up", "wheel_down"};
    if (device == "mouse")
        return std::ranges::find(mouse, name) != mouse.end();
    if (device != "pad")
        return false;
    for (int n = 0; !pad_button_name(n).empty(); ++n)
        if (pad_button_name(n) == name)
            return true;
    return std::ranges::find(pushes, name) != pushes.end();
}

void axis_events(axis_pushes& held, int axis, int value, std::vector<input::input_event>& out) {
    constexpr int pushed = 16384, back = 11000;
    const auto button = [&](bool& down, int by, const char* code) {
        const bool now = by >= (down ? back : pushed);
        if (now == down)
            return;
        down = now;
        out.push_back({input::input_event::kind::button, code, now, 0, 0});
    };
    // (The axes as SDL counts them: the left stick's two, the right one's, the two triggers.)
    switch (axis) {
    case 2:
        button(held.left, -value, "pad:right_stick_left");
        button(held.right, value, "pad:right_stick_right");
        break;
    case 3:
        button(held.up, -value, "pad:right_stick_up");
        button(held.down, value, "pad:right_stick_down");
        break;
    case 4:
        button(held.left_trigger, value, "pad:left_trigger");
        break;
    case 5:
        button(held.right_trigger, value, "pad:right_trigger");
        break;
    default:
        break;
    }
}

void wheel_events(float& rest, float steps, std::vector<input::input_event>& out) {
    if ((rest > 0 && steps < 0) || (rest < 0 && steps > 0))
        rest = 0;
    rest += steps;
    while (rest >= 1 || rest <= -1) {
        const input::input_code code = rest > 0 ? "mouse:wheel_up" : "mouse:wheel_down";
        out.push_back({input::input_event::kind::button, code, true, 0, 0});
        out.push_back({input::input_event::kind::button, code, false, 0, 0});
        rest += rest > 0 ? -1.0f : 1.0f;
    }
}

} // namespace starspeed::platform
