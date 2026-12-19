// A conversation's action `room_state:` (see the header).
#include "games/common/room/room_state.h"

#include "games/common/room/room_director.h"

#include <charconv>

namespace starspeed::games::room {

namespace {

core::result<room_state_action> bad(std::string_view arg, const std::string& why) {
    return core::fail(core::errc::invalid,
                      "room_state:" + std::string(arg.substr(0, 64)) + ": " + why);
}

/// A whole number of all of `text`.
std::optional<std::int64_t> whole(std::string_view text, std::int64_t low, std::int64_t high) {
    std::int64_t value = 0;
    if (text.empty())
        return std::nullopt;
    const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (ec != std::errc{} || end != text.data() + text.size() || value < low || value > high)
        return std::nullopt;
    return value;
}

/// `<x>,<y>`, each within a place's range.
bool place_of(std::string_view text, int& x, int& y) {
    const auto comma = text.find(',');
    if (comma == std::string_view::npos)
        return false;
    const auto a = whole(text.substr(0, comma), -ceilings::place, ceilings::place);
    const auto b = whole(text.substr(comma + 1), -ceilings::place, ceilings::place);
    if (!a || !b)
        return false;
    x = static_cast<int>(*a);
    y = static_cast<int>(*b);
    return true;
}

} // namespace

bool reserved_room_variable(std::string_view name) {
    return name == "entered";
}

std::string room_variable(std::string_view room, std::string_view name) {
    return "room." + std::string(room) + "." + std::string(name);
}

core::result<room_state_action> read_room_state(std::string_view arg) {
    room_state_action out;
    const std::string forms =
        "it must be <variable>=<number>, state:<object>:<state>, show:<object>, hide:<object>, "
        "place:<object>:<x>,<y>, walk:<actor>:<x>,<y>, walk:<actor>:<object> or "
        "face:<actor>:<way>";
    if (const auto equals = arg.find('='); equals != std::string_view::npos) {
        out.what = room_state_action::kind::set;
        out.name = std::string(arg.substr(0, equals));
        if (!room_name(out.name))
            return bad(arg, "a room's variable is named by 1 to 24 lower case letters, digits "
                            "and '_', starting with a letter");
        if (reserved_room_variable(out.name))
            return bad(arg, "'" + out.name +
                                "' is a variable the program keeps for the room (how many times "
                                "it has been entered): it is read, not set");
        const auto n = whole(arg.substr(equals + 1), -room_variable_most, room_variable_most);
        if (!n)
            return bad(arg, "the value must be a whole number from " +
                                std::to_string(-room_variable_most) + " to " +
                                std::to_string(room_variable_most));
        out.number = *n;
        return out;
    }
    const auto colon = arg.find(':');
    if (colon == std::string_view::npos)
        return bad(arg, forms);
    const std::string_view verb = arg.substr(0, colon);
    std::string_view rest = arg.substr(colon + 1);
    const auto second = rest.find(':');
    out.name = std::string(rest.substr(0, second));
    const std::string_view tail =
        second == std::string_view::npos ? std::string_view() : rest.substr(second + 1);
    if (!room_name(out.name))
        return bad(arg, "'" + out.name.substr(0, 32) + "' is not the id of an object");
    const bool has_tail = second != std::string_view::npos;
    if (verb == "show" || verb == "hide") {
        out.what = verb == "show" ? room_state_action::kind::show : room_state_action::kind::hide;
        if (has_tail)
            return bad(arg, forms);
        return out;
    }
    if (!has_tail)
        return bad(arg, forms);
    if (verb == "state") {
        out.what = room_state_action::kind::state;
        out.value = std::string(tail);
        if (!room_name(out.value))
            return bad(arg, "'" + out.value.substr(0, 32) + "' is not the name of a state");
        return out;
    }
    if (verb == "place") {
        out.what = room_state_action::kind::place;
        if (!place_of(tail, out.x, out.y))
            return bad(arg, "the place must be <x>,<y>, whole numbers from " +
                                std::to_string(-ceilings::place) + " to " +
                                std::to_string(ceilings::place));
        return out;
    }
    if (verb == "walk") {
        out.what = room_state_action::kind::walk;
        if (place_of(tail, out.x, out.y))
            return out;
        out.value = std::string(tail);
        if (!room_name(out.value))
            return bad(arg, "it walks to <x>,<y> or to an object, by its id");
        return out;
    }
    if (verb == "face") {
        out.what = room_state_action::kind::face;
        const auto way = facing_of(tail);
        if (!way)
            return bad(arg, "the way must be s, sw, w, nw, n, ne, e or se");
        out.way = *way;
        return out;
    }
    return bad(arg, forms);
}

core::result<void> apply_room_state(const room_state_action& action, director& d,
                                    std::string_view room,
                                    std::map<std::string, std::int64_t>* vars) {
    using kind = room_state_action::kind;
    const auto fail = [](const std::string& why) -> core::result<void> {
        return core::fail(core::errc::invalid, why);
    };
    if (action.what == kind::set) {
        if (reserved_room_variable(action.name))
            return fail("'" + action.name + "' is a variable the program keeps for the room");
        if (!vars)
            return fail("no game is being played, whose variables it would set");
        (*vars)[room_variable(room, action.name)] = action.number;
        return {};
    }
    const int index = d.find(action.name);
    if (index < 0)
        return fail("the room '" + std::string(room) + "' has no object '" + action.name + "'");
    switch (action.what) {
    case kind::set:
        break;
    case kind::state:
        return d.set_state(index, action.value);
    case kind::show:
    case kind::hide:
        d.show(index, action.what == kind::show);
        return {};
    case kind::place:
        d.place(index, action.x, action.y);
        return {};
    case kind::walk: {
        int x = action.x, y = action.y;
        if (!action.value.empty()) {
            const int to = d.find(action.value);
            if (to < 0)
                return fail("the room '" + std::string(room) + "' has no object '" + action.value +
                            "' to walk to");
            const auto& record = d.at(to).record;
            x = record.walk_to ? record.walk_to->first : record.x;
            y = record.walk_to ? record.walk_to->second : record.y;
        }
        if (auto walked = d.walk(index, x, y, false); !walked)
            return std::unexpected(walked.error());
        return {};
    }
    case kind::face:
        if (!d.is_actor(index))
            return fail("the object '" + action.name + "' is no actor: it does not turn");
        d.face(index, action.way);
        return {};
    }
    return {};
}

} // namespace starspeed::games::room
