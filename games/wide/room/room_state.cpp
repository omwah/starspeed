// A conversation's action `room_state:` (see the header).
#include "games/wide/room/room_state.h"

#include "core/words.h"
#include "games/wide/room/room_director.h"

#include <charconv>

namespace starspeed::games::room {

namespace {

core::result<room_state_action> bad(std::string_view arg, const std::string& why) {
    return core::fail(core::errc::invalid,
                      core::tr("room_state.room_state", {std::string(arg.substr(0, 64)), why}));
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
    const std::string forms = core::tr("room_state.must_variable_number_state_object");
    if (const auto equals = arg.find('='); equals != std::string_view::npos) {
        out.what = room_state_action::kind::set;
        out.name = std::string(arg.substr(0, equals));
        if (!room_name(out.name))
            return bad(arg, core::tr("room_state.rooms_variable_named_1_24"));
        if (reserved_room_variable(out.name))
            return bad(arg, core::tr("room_state.variable_program_keeps_room_how", {out.name}));
        const auto n = whole(arg.substr(equals + 1), -room_variable_most, room_variable_most);
        if (!n)
            return bad(arg, core::tr("room_state.value_must_whole_number_from",
                                     {std::to_string(-room_variable_most),
                                      std::to_string(room_variable_most)}));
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
        return bad(arg, core::tr("room_state.not_id_object", {out.name.substr(0, 32)}));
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
            return bad(arg, core::tr("room_state.not_name_state", {out.value.substr(0, 32)}));
        return out;
    }
    if (verb == "place") {
        out.what = room_state_action::kind::place;
        if (!place_of(tail, out.x, out.y))
            return bad(
                arg, core::tr("room_state.place_must_x_y_whole",
                              {std::to_string(-ceilings::place), std::to_string(ceilings::place)}));
        return out;
    }
    if (verb == "walk") {
        out.what = room_state_action::kind::walk;
        if (place_of(tail, out.x, out.y))
            return out;
        out.value = std::string(tail);
        if (!room_name(out.value))
            return bad(arg, core::tr("room_state.walks_x_y_object_id"));
        return out;
    }
    if (verb == "face") {
        out.what = room_state_action::kind::face;
        const auto way = facing_of(tail);
        if (!way)
            return bad(arg, core::tr("room_state.way_must_s_sw_w"));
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
            return fail(core::tr("room_state.variable_program_keeps_room", {action.name}));
        if (!vars)
            return fail(core::tr("room_state.no_game_being_played_whose"));
        (*vars)[room_variable(room, action.name)] = action.number;
        return {};
    }
    const int index = d.find(action.name);
    if (index < 0)
        return fail(core::tr("room_state.room_has_no_object", {std::string(room), action.name}));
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
                return fail(core::tr("room_state.room_has_no_object_walk",
                                     {std::string(room), action.value}));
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
            return fail(core::tr("room_state.object_no_actor_does_not", {action.name}));
        d.face(index, action.way);
        return {};
    }
    return {};
}

} // namespace starspeed::games::room
