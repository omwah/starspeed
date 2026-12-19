// A room's set file (see the header).
#include "games/common/room/room_set.h"

#include "core/json_fault.h"
#include "games/common/sequence/front_json.h"

#include <algorithm>
#include <nlohmann/json.hpp>
#include <set>

namespace starspeed::games::room {

namespace {

using json = nlohmann::json;

std::string in_quotes(std::string_view key) {
    return "'" + std::string(key) + "'";
}

/// How deep the objects and lists of a JSON text go inside each other (its strings left out),
/// counted without reading it as JSON; it stops counting past `most`.
int depth_of(std::string_view text, int most) {
    int depth = 0, deepest = 0;
    bool in_string = false, escaped = false;
    for (const char c : text) {
        if (in_string) {
            if (escaped)
                escaped = false;
            else if (c == '\\')
                escaped = true;
            else if (c == '"')
                in_string = false;
            continue;
        }
        if (c == '"')
            in_string = true;
        else if (c == '{' || c == '[')
            deepest = std::max(deepest, ++depth);
        else if ((c == '}' || c == ']') && depth > 0)
            --depth;
        if (deepest > most)
            break;
    }
    return deepest;
}

class object_reader {
public:
    explicit object_reader(sequence::json_reader& in) : in_(in) {}

    bool name(const json& value, std::string& out, const std::string& where,
              std::string_view what) {
        if (!value.is_string() || !room_name(value.get<std::string>()))
            return in_.fail(where, std::string(what) +
                                       " must be a name of 1 to 24 lower case letters, digits "
                                       "and '_', starting with a letter");
        out = value.get<std::string>();
        return true;
    }

    bool tag_name(const json& value, std::string& out, const std::string& where,
                  std::string_view what) {
        if (!value.is_string() || value.get<std::string>().empty() ||
            value.get<std::string>().size() > 32 || !sequence::plain_name(value.get<std::string>()))
            return in_.fail(where, std::string(what) +
                                       " must name a tag of the sprite (letters, digits, '.', "
                                       "'-' and '_', at most 32)");
        out = value.get<std::string>();
        return true;
    }

    /// Two whole numbers within a place's range.
    bool pair(const json& value, int& x, int& y, const std::string& where, std::string_view what) {
        const auto fits = [](const json& v) {
            return sequence::whole_between(v, -ceilings::place, ceilings::place);
        };
        if (!value.is_array() || value.size() != 2 || !fits(value[0]) || !fits(value[1]))
            return in_.fail(where, std::string(what) + " must be two whole numbers from " +
                                       std::to_string(-ceilings::place) + " to " +
                                       std::to_string(ceilings::place) + " (across, down)");
        x = value[0].get<int>();
        y = value[1].get<int>();
        return true;
    }

    bool area(const json& value, area_record& out, const std::string& where) {
        const std::string forms =
            "'area' must be {\"box\": [x, y, width, height]} or {\"poly\": [[x, y], ...]} (from "
            "the object's 'at')";
        if (!value.is_object() || value.size() != 1)
            return in_.fail(where, forms);
        const std::string inside = where + ".area";
        if (const auto box = value.find("box"); box != value.end()) {
            const auto fits = [](const json& v, long long low) {
                return sequence::whole_between(v, low, ceilings::place);
            };
            if (!box->is_array() || box->size() != 4 || !fits((*box)[0], -ceilings::place) ||
                !fits((*box)[1], -ceilings::place) || !fits((*box)[2], 1) || !fits((*box)[3], 1))
                return in_.fail(inside, "'box' must be four whole numbers: x and y (from " +
                                            std::to_string(-ceilings::place) + " to " +
                                            std::to_string(ceilings::place) +
                                            "), a width and a height (from 1)");
            out.what = area_record::kind::box;
            out.x = (*box)[0].get<int>();
            out.y = (*box)[1].get<int>();
            out.w = (*box)[2].get<int>();
            out.h = (*box)[3].get<int>();
            return true;
        }
        if (const auto poly = value.find("poly"); poly != value.end()) {
            if (!poly->is_array() || poly->size() < 3 ||
                poly->size() > static_cast<std::size_t>(ceilings::points))
                return in_.fail(inside, "'poly' must be a list of 3 to " +
                                            std::to_string(ceilings::points) +
                                            " corners, each [x, y] (a technical ceiling)");
            out.what = area_record::kind::poly;
            for (std::size_t i = 0; i < poly->size(); ++i) {
                int x = 0, y = 0;
                if (!pair((*poly)[i], x, y, inside + ".poly[" + std::to_string(i) + "]",
                          "a corner"))
                    return false;
                out.points.emplace_back(x, y);
            }
            return true;
        }
        return in_.fail(where, forms);
    }

    bool object(const json& one, object_record& out, const std::string& where) {
        if (!one.is_object())
            return in_.fail(where, "an object is an object, with 'id'");
        if (!in_.keys(
                one,
                {"id", "name", "sprite", "at", "layer", "shown", "tag", "states", "state", "area"},
                where))
            return false;
        const auto id = one.find("id");
        if (id == one.end())
            return in_.fail(where, "'id' is needed");
        if (!name(*id, out.id, where, "'id'"))
            return false;
        const std::string inside = where + " (" + out.id + ")";
        if (const auto named = one.find("name"); named != one.end()) {
            if (!named->is_string() || named->get<std::string>().empty() ||
                !letters_within(named->get<std::string>(), ceilings::letters))
                return in_.fail(inside, "'name' must be words, 1 to " + text_ceiling() +
                                            " (what a pointer over it shows; a technical "
                                            "ceiling)");
            out.name = named->get<std::string>();
        }
        if (const auto sprite = one.find("sprite"); sprite != one.end()) {
            if (!sprite->is_string() || !sequence::plain_name(sprite->get<std::string>()))
                return in_.fail(inside, "'sprite' must name a sprite of sprites/ (letters, "
                                        "digits, '.', '-' and '_')");
            out.sprite = sprite->get<std::string>();
        }
        if (const auto at = one.find("at");
            at != one.end() && !pair(*at, out.x, out.y, inside, "'at'"))
            return false;
        if (!in_.number(one, "layer", -ceilings::place, ceilings::place, out.layer, inside) ||
            !in_.flag(one, "shown", out.shown, inside))
            return false;
        if (const auto area_at = one.find("area"); area_at != one.end()) {
            if (!area(*area_at, out.area, inside))
                return false;
        } else if (out.sprite.empty()) {
            return in_.fail(inside, "an object without a 'sprite' (a hotspot) needs an 'area' "
                                    "a pointer finds it by");
        }
        if (out.sprite.empty() && !out.name)
            return in_.fail(inside, "an object without a 'sprite' is a hotspot, which is only "
                                    "found by its 'name': give it one");
        const auto states = one.find("states");
        const auto tag = one.find("tag");
        if (states != one.end() && tag != one.end())
            return in_.fail(inside, "give 'states' or 'tag', not both ('tag' is the tag of an "
                                    "object with one state)");
        if ((states != one.end() || tag != one.end() || one.contains("state")) &&
            out.sprite.empty())
            return in_.fail(inside, "'states', 'state' and 'tag' are of an object with a 'sprite'");
        if (states != one.end()) {
            if (!states->is_object() || states->empty() ||
                states->size() > static_cast<std::size_t>(ceilings::states))
                return in_.fail(inside, "'states' must be an object of 1 to " +
                                            std::to_string(ceilings::states) +
                                            " states by name (a technical ceiling)");
            for (const auto& [key, value] : states->items()) {
                const std::string place = inside + ".states." + key;
                if (!room_name(key))
                    return in_.fail(inside, "'states': " + in_quotes(key) +
                                                " is no name of a state (1 to 24 lower case "
                                                "letters, digits and '_', starting with a letter)");
                state_record s;
                if (!in_.keys(value, {"tag", "next"}, place))
                    return false;
                const auto t = value.find("tag");
                if (t == value.end())
                    return in_.fail(place, "'tag' is needed: the tag its sprite plays");
                if (!tag_name(*t, s.tag, place, "'tag'"))
                    return false;
                if (const auto n = value.find("next"); n != value.end())
                    if (!name(*n, s.next, place, "'next'"))
                        return false;
                out.states.emplace(key, std::move(s));
            }
            for (const auto& [key, s] : out.states)
                if (!s.next.empty() && !out.states.contains(s.next))
                    return in_.fail(inside + ".states." + key, "'next' names the state " +
                                                                   in_quotes(s.next) +
                                                                   ", which the object has not");
            out.state = "idle";
            if (const auto first = one.find("state"); first != one.end())
                if (!name(*first, out.state, inside, "'state'"))
                    return false;
            if (!out.states.contains(out.state))
                return in_.fail(inside, "'state' names the state " + in_quotes(out.state) +
                                            ", which the object has not (give 'state': the one "
                                            "it starts in)");
        } else if (!out.sprite.empty()) {
            if (one.contains("state"))
                return in_.fail(inside, "'state' is of an object with 'states'");
            state_record s{"idle", {}};
            if (tag != one.end() && !tag_name(*tag, s.tag, inside, "'tag'"))
                return false;
            out.states.emplace("idle", std::move(s));
            out.state = "idle";
        }
        return true;
    }

private:
    sequence::json_reader& in_;
};

} // namespace

bool letters_within(std::string_view text, int most) {
    // (Bytes that begin no letter are counted too, four to a letter: no text of a few letters
    // holds megabytes.)
    if (most < 0 || text.size() > 4 * static_cast<std::size_t>(most))
        return false;
    long long count = 0;
    for (const char c : text)
        if ((static_cast<unsigned char>(c) & 0xC0) != 0x80)
            ++count;
    return count <= most;
}

std::string text_ceiling() {
    return std::to_string(ceilings::letters) + " letters (and " +
           std::to_string(ceilings::text_bytes) + " bytes)";
}

bool room_name(std::string_view name) {
    return !name.empty() && name.size() <= 24 && name.front() >= 'a' && name.front() <= 'z' &&
           std::ranges::all_of(name, [](char c) {
               return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
           });
}

std::string set_path(std::string_view name) {
    return "rooms/" + std::string(name) + ".json";
}

core::result<object_record> read_object(const json& in, const std::string& file,
                                        const std::string& where) {
    sequence::json_reader reader(file);
    object_reader r(reader);
    object_record out;
    if (!r.object(in, out, where))
        return std::unexpected(reader.error());
    return out;
}

core::result<room_set> read_set(std::string_view text, const std::string& file) {
    if (text.size() > ceilings::file_bytes)
        return core::fail(core::errc::invalid,
                          file + ": the file is larger than " +
                              std::to_string(ceilings::file_bytes >> 20) +
                              " MiB (a technical ceiling of a room's set file)");
    if (depth_of(text, ceilings::nesting) > ceilings::nesting)
        return core::fail(core::errc::invalid,
                          file + ": its objects and lists go more than " +
                              std::to_string(ceilings::nesting) +
                              " deep inside each other (a technical ceiling of a room's set file)");
    json doc;
    try {
        doc = json::parse(text.begin(), text.end());
    } catch (const json::exception&) {
        return core::fail(core::errc::invalid,
                          file + ": is not JSON" + core::json_fault_note(text));
    }
    sequence::json_reader in(file);
    const auto bad = [&]() -> core::result<room_set> { return std::unexpected(in.error()); };
    if (!in.keys(doc, {"format", "space", "shape", "backdrop", "colour", "seed", "objects"}, ""))
        return bad();
    room_set out;
    if (!doc.contains("format")) {
        in.fail("", "'format' is needed (1)");
        return bad();
    }
    if (!sequence::whole_between(doc["format"], 1, 1)) {
        in.fail("", "'format' must be 1 (a later format is read by a later version)");
        return bad();
    }
    out.space_given = doc.contains("space");
    if (!in.space(doc, out.space, ""))
        return bad();
    if (!in.words(doc, "backdrop", out.backdrop, "", false, true) ||
        !in.number(doc, "colour", 0, 255, out.colour, ""))
        return bad();
    if (const auto seed = doc.find("seed"); seed != doc.end()) {
        if (!sequence::whole_between(*seed, 0, 2147483647)) {
            in.fail("", "'seed' must be a whole number from 0 to 2147483647");
            return bad();
        }
        out.seed = seed->get<std::int64_t>();
    }
    if (const auto objects = doc.find("objects"); objects != doc.end()) {
        if (!objects->is_array()) {
            in.fail("", "'objects' must be a list of objects");
            return bad();
        }
        if (objects->size() > static_cast<std::size_t>(ceilings::objects)) {
            in.fail("", "'objects': more than " + std::to_string(ceilings::objects) +
                            " objects (a technical ceiling)");
            return bad();
        }
        object_reader r(in);
        std::set<std::string, std::less<>> ids;
        for (std::size_t i = 0; i < objects->size(); ++i) {
            object_record one;
            const std::string where = "objects[" + std::to_string(i) + "]";
            if (!r.object((*objects)[i], one, where))
                return bad();
            if (!ids.insert(one.id).second) {
                in.fail(where, "there is an object with the id " + in_quotes(one.id) + " already");
                return bad();
            }
            out.objects.push_back(std::move(one));
        }
    }
    return out;
}

} // namespace starspeed::games::room
