#include "platform/codes.h"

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
