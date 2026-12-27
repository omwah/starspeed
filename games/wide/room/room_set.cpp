// A room's set file (see the header).
#include "games/wide/room/room_set.h"

#include "core/json_fault.h"
#include "core/utf8.h"
#include "games/common/sequence/front_json.h"
#include "games/wide/room/window_glass.h"

#include <algorithm>
#include <array>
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

/// The latest format of a set file this program reads (a script's objects are read as of it).
constexpr int latest_format = 5;

/// The keys of an object that came with the set file's format 2 (walking).
constexpr std::string_view walking_keys[] = {"baseline", "walk_to", "facing"};

class object_reader {
public:
    /// Reads the objects of a set file of format `format` (a script's: the latest).
    explicit object_reader(sequence::json_reader& in, int format = latest_format)
        : in_(in), format_(format) {}

    /// A list of 3 to `most` corners, each [x, y].
    bool corners(const json& value, std::vector<std::pair<int, int>>& out, const std::string& where,
                 int most) {
        if (!value.is_array() || value.size() < 3 || value.size() > static_cast<std::size_t>(most))
            return in_.fail(where, "must be a list of 3 to " + std::to_string(most) +
                                       " corners, each [x, y] (a technical ceiling)");
        for (std::size_t i = 0; i < value.size(); ++i) {
            int x = 0, y = 0;
            if (!pair(value[i], x, y, where + "[" + std::to_string(i) + "]", "a corner"))
                return false;
            out.emplace_back(x, y);
        }
        return true;
    }

    bool face(const json& value, facing& out, const std::string& where) {
        const auto f = value.is_string() ? facing_of(value.get<std::string>()) : std::nullopt;
        if (!f)
            return in_.fail(where, "'facing' must be one of \"s\", \"sw\", \"w\", \"nw\", "
                                   "\"n\", \"ne\", \"e\" and \"se\" (south is down the "
                                   "picture)");
        out = *f;
        return true;
    }

    /// The keys an object and an actor share: `baseline`, `walk_to` and `facing` (of format 2).
    bool walking(const json& one, object_record& out, const std::string& inside) {
        for (const auto key : walking_keys)
            if (one.contains(key) && format_ < 2)
                return in_.fail(inside, "'" + std::string(key) +
                                            "' came with the set file's format 2: say "
                                            "\"format\": 2");
        if (const auto b = one.find("baseline"); b != one.end()) {
            if (!sequence::whole_between(*b, -ceilings::place, ceilings::place))
                return in_.fail(inside, "'baseline' must be a whole number from " +
                                            std::to_string(-ceilings::place) + " to " +
                                            std::to_string(ceilings::place) +
                                            " (the y it is drawn in the order of)");
            out.baseline = b->get<int>();
        }
        if (const auto w = one.find("walk_to"); w != one.end()) {
            int x = 0, y = 0;
            if (!pair(*w, x, y, inside, "'walk_to'"))
                return false;
            out.walk_to = std::pair{x, y};
        }
        if (const auto f = one.find("facing"); f != one.end()) {
            facing way = facing::s;
            if (!face(*f, way, inside))
                return false;
            out.walk_facing = way;
        }
        return true;
    }

    bool actor(const json& one, object_record& out, const std::string& where) {
        if (!one.is_object())
            return in_.fail(where, "an actor is an object, with 'id' and 'costume'");
        if (!in_.keys(one,
                      {"id", "name", "costume", "at", "facing", "speed", "player", "pilot", "layer",
                       "shown", "scaled", "scale_speed"},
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
        const auto costume = one.find("costume");
        if (costume == one.end() || !costume->is_string() ||
            !sequence::plain_name(costume->get<std::string>()))
            return in_.fail(inside, "'costume' is needed: a sprite of sprites/ (letters, digits, "
                                    "'.', '-' and '_') with the tags stand_s, stand_n, stand_e, "
                                    "stand_w, walk_s, walk_n, walk_e and walk_w");
        out.sprite = costume->get<std::string>();
        if (const auto at = one.find("at");
            at != one.end() && !pair(*at, out.x, out.y, inside, "'at'"))
            return false;
        actor_record a;
        if (const auto f = one.find("facing"); f != one.end() && !face(*f, a.faces, inside))
            return false;
        if (!in_.number(one, "speed", 1, ceilings::speed, a.speed, inside) ||
            !in_.number(one, "layer", -ceilings::place, ceilings::place, out.layer, inside) ||
            !in_.flag(one, "shown", out.shown, inside) ||
            !in_.flag(one, "player", a.player, inside) ||
            !in_.flag(one, "pilot", a.pilot, inside) ||
            !in_.flag(one, "scaled", a.scaled, inside) ||
            !in_.flag(one, "scale_speed", a.scale_speed, inside))
            return false;
        out.actor = a;
        return true;
    }

    /// An object's `exit`: "leave", or {"room": name, "entry": name}.
    bool exit(const json& value, object_record& out, const std::string& inside) {
        const std::string forms = "'exit' must be \"leave\" (back to what the room was entered "
                                  "from) or {\"room\": name, \"entry\": name} (another room, "
                                  "at one of its entries; 'entry' may be left out)";
        exit_record e;
        if (value.is_string()) {
            if (value.get<std::string>() != "leave")
                return in_.fail(inside, forms);
            e.leave = true;
        } else if (value.is_object()) {
            if (!in_.keys(value, {"room", "entry"}, inside + ".exit"))
                return false;
            const auto room = value.find("room");
            if (room == value.end())
                return in_.fail(inside, forms);
            if (!name(*room, e.room, inside + ".exit", "'room'"))
                return false;
            if (const auto entry = value.find("entry"); entry != value.end())
                if (!name(*entry, e.entry, inside + ".exit", "'entry'"))
                    return false;
        } else {
            return in_.fail(inside, forms);
        }
        out.exit = std::move(e);
        return true;
    }

    /// An entry of the set file's `entries`.
    bool entry(const json& one, entry_record& out, const std::string& where) {
        if (!one.is_object())
            return in_.fail(where, "an entry is an object: {\"id\": name, \"at\": [x, y], "
                                   "\"facing\": way}");
        if (!in_.keys(one, {"id", "at", "facing"}, where))
            return false;
        const auto id = one.find("id");
        if (id == one.end())
            return in_.fail(where, "'id' is needed");
        if (!name(*id, out.id, where, "'id'"))
            return false;
        const std::string inside = where + " (" + out.id + ")";
        const auto at = one.find("at");
        if (at == one.end())
            return in_.fail(inside, "'at' is needed: where the player's actor is put, [x, y]");
        if (!pair(*at, out.x, out.y, inside, "'at'"))
            return false;
        if (const auto f = one.find("facing"); f != one.end()) {
            facing way = facing::s;
            if (!face(*f, way, inside))
                return false;
            out.faces = way;
        }
        return true;
    }

    /// An emitter of the set file's `emitters`.
    bool emitter(const json& one, emitter_record& out, const std::string& where) {
        if (!one.is_object())
            return in_.fail(where, "an emitter is an object, for example {\"id\": \"valve\", "
                                   "\"effect\": \"steam\", \"at\": [440, 570]}");
        if (!in_.keys(one, {"id", "effect", "at", "area", "facing", "baseline"}, where))
            return false;
        const auto id = one.find("id");
        if (id == one.end())
            return in_.fail(where, "'id' is needed: the emitter's name, for example \"valve\"");
        if (!name(*id, out.id, where, "'id'"))
            return false;
        const std::string inside = where + " (" + out.id + ")";
        const auto effect = one.find("effect");
        if (effect == one.end() || !effect->is_string() || effect->get<std::string>().empty())
            return in_.fail(inside, "'effect' is needed: the name of a kind of particles of "
                                    "content/particles.json, for example \"steam\"");
        out.effect = effect->get<std::string>();
        const auto at = one.find("at");
        if (at == one.end())
            return in_.fail(inside, "'at' is needed: where the particles leave, [x, y] in the "
                                    "room's units, for example [440, 570]");
        if (!pair(*at, out.x, out.y, inside, "'at'"))
            return false;
        if (const auto from = one.find("area"); from != one.end())
            if (!area(*from, out.area.emplace(), inside, "the emitter's"))
                return false;
        if (const auto way = one.find("facing"); way != one.end()) {
            if (!pair(*way, out.facing[0], out.facing[1], inside, "'facing'"))
                return false;
            if (out.facing[0] == 0 && out.facing[1] == 0)
                return in_.fail(inside,
                                "'facing' is [0, 0], which is no way to leave. Give the way "
                                "across and down, for example [0, -1] for up or [1, 0] "
                                "for to the right");
        }
        if (const auto b = one.find("baseline"); b != one.end()) {
            if (!sequence::whole_between(*b, -ceilings::place, ceilings::place))
                return in_.fail(inside, "'baseline' must be a whole number from " +
                                            std::to_string(-ceilings::place) + " to " +
                                            std::to_string(ceilings::place) +
                                            ", the y its particles are drawn in the order of among "
                                            "the objects. Leave it out to have them in front of "
                                            "everything");
            out.baseline = b->get<int>();
        }
        return true;
    }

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

    bool area(const json& value, area_record& out, const std::string& where,
              const char* whose = "the object's") {
        const std::string forms =
            std::string("'area' must be {\"box\": [x, y, width, height]} or {\"poly\": [[x, y], "
                        "...]} (from ") +
            whose + " 'at')";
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
        if (!in_.keys(one,
                      {"id", "name", "sprite", "at", "layer", "shown", "tag", "states", "state",
                       "area", "baseline", "walk_to", "facing", "exit"},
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
            !in_.flag(one, "shown", out.shown, inside) || !walking(one, out, inside))
            return false;
        if (const auto e = one.find("exit"); e != one.end()) {
            if (format_ < 3)
                return in_.fail(inside, "'exit' came with the set file's format 3: say "
                                        "\"format\": 3");
            if (!exit(*e, out, inside))
                return false;
        }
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
    int format_ = latest_format;
};

} // namespace

namespace {
constexpr std::string_view facing_names[] = {"s", "sw", "w", "nw", "n", "ne", "e", "se"};
} // namespace

std::string_view facing_name(facing f) {
    return facing_names[static_cast<std::size_t>(f)];
}

std::optional<facing> facing_of(std::string_view name) {
    for (std::size_t i = 0; i < std::size(facing_names); ++i)
        if (facing_names[i] == name)
            return static_cast<facing>(i);
    return std::nullopt;
}

int scale_line::at(int y) const {
    if (y <= far_y)
        return far;
    if (y >= near_y)
        return near;
    // (Rounded down, as a whole number: the same on every machine.)
    const long long num = static_cast<long long>(near - far) * (y - far_y);
    const long long den = near_y - far_y;
    const long long step = num >= 0 ? num / den : -((-num + den - 1) / den);
    return far + static_cast<int>(step);
}

bool letters_within(std::string_view text, int most) {
    return core::letters_within(text, most);
}

bool utf8_text(std::string_view text) {
    return core::utf8_text(text);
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

bool silent_name(std::string_view name) {
    // (The zero-width space, non-joiner and joiner, the word joiner, the byte-order mark, the
    // soft hyphen, and the spaces that draw as blank: no-break, U+2000 to U+200A, the narrow
    // no-break space and the ideographic space.)
    static constexpr std::string_view invisible[] = {
        "\xE2\x80\x8B", "\xE2\x80\x8C", "\xE2\x80\x8D", "\xE2\x81\xA0", "\xEF\xBB\xBF",
        "\xC2\xAD",     "\xC2\xA0",     "\xE2\x80\x80", "\xE2\x80\x81", "\xE2\x80\x82",
        "\xE2\x80\x83", "\xE2\x80\x84", "\xE2\x80\x85", "\xE2\x80\x86", "\xE2\x80\x87",
        "\xE2\x80\x88", "\xE2\x80\x89", "\xE2\x80\x8A", "\xE2\x80\xAF", "\xE3\x80\x80"};
    while (!name.empty()) {
        if (name.front() == ' ' || name.front() == '\t' || name.front() == '\n' ||
            name.front() == '\r') {
            name.remove_prefix(1);
            continue;
        }
        const auto at = std::ranges::find_if(
            invisible, [&](std::string_view c) { return name.substr(0, c.size()) == c; });
        if (at == std::end(invisible))
            return false;
        name.remove_prefix(at->size());
    }
    return true;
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

namespace {

/// The keys of walking (format 2): `walkable`, `walk_behinds`, `scale` and `actors`.
bool read_walking(const json& doc, sequence::json_reader& in, room_set& out) {
    object_reader r(in, out.format);
    if (const auto walkable = doc.find("walkable"); walkable != doc.end()) {
        if (!walkable->is_array() || walkable->empty())
            return in.fail("", "'walkable' must be a list of one or more areas, each "
                               "{\"outline\": [[x, y], ...], \"holes\": [[[x, y], ...], ...]}");
        std::vector<walk_area> areas;
        for (std::size_t k = 0; k < walkable->size(); ++k) {
            const auto& one = (*walkable)[k];
            const std::string where = "walkable[" + std::to_string(k) + "]";
            if (!in.keys(one, {"outline", "holes"}, where))
                return false;
            walk_area area;
            const auto outline = one.find("outline");
            if (outline == one.end())
                return in.fail(where, "'outline' is needed: the area's corners, in order");
            if (!r.corners(*outline, area.outline, where + ".outline", walk_ceilings::corners))
                return false;
            if (const auto holes = one.find("holes"); holes != one.end()) {
                if (!holes->is_array() ||
                    holes->size() > static_cast<std::size_t>(walk_ceilings::holes))
                    return in.fail(where, "'holes' must be a list of at most " +
                                              std::to_string(walk_ceilings::holes) +
                                              " holes, each a list of corners (a technical "
                                              "ceiling)");
                for (std::size_t h = 0; h < holes->size(); ++h) {
                    area.holes.emplace_back();
                    if (!r.corners((*holes)[h], area.holes.back(),
                                   where + ".holes[" + std::to_string(h) + "]",
                                   walk_ceilings::corners))
                        return false;
                }
            }
            areas.push_back(std::move(area));
        }
        auto made = walk_map::make(std::move(areas));
        if (!made)
            return in.fail("", made.error().message);
        out.walks = std::make_shared<const walk_map>(std::move(*made));
    }
    if (const auto behinds = doc.find("walk_behinds"); behinds != doc.end()) {
        if (!behinds->is_array() ||
            behinds->size() > static_cast<std::size_t>(ceilings::walk_behinds))
            return in.fail("", "'walk_behinds' must be a list of at most " +
                                   std::to_string(ceilings::walk_behinds) +
                                   " walk-behinds, each {\"poly\": [[x, y], ...], "
                                   "\"baseline\": y} (a technical ceiling)");
        long long area = 0;
        for (std::size_t k = 0; k < behinds->size(); ++k) {
            const auto& one = (*behinds)[k];
            const std::string where = "walk_behinds[" + std::to_string(k) + "]";
            if (!in.keys(one, {"poly", "baseline"}, where))
                return false;
            walk_behind_record wb;
            const auto poly = one.find("poly");
            if (poly == one.end())
                return in.fail(where, "'poly' is needed: the part of the backdrop it is");
            if (!r.corners(*poly, wb.points, where + ".poly", ceilings::points))
                return false;
            if (auto why = polygon_fault(wb.points); !why.empty())
                return in.fail(where + ".poly", why);
            int left = ceilings::place, top = left, right = -left, bottom = -left;
            for (const auto& [x, y] : wb.points) {
                left = std::min(left, x), right = std::max(right, x);
                top = std::min(top, y), bottom = std::max(bottom, y);
            }
            area += static_cast<long long>(right - left + 1) * (bottom - top + 1);
            if (area > ceilings::walk_behind_area)
                return in.fail(where + ".poly",
                               "the boxes about the walk-behinds come to more than " +
                                   std::to_string(ceilings::walk_behind_area) +
                                   " units all told (a technical ceiling)");
            if (!in.number(one, "baseline", -ceilings::place, ceilings::place, wb.baseline, where,
                           true))
                return false;
            out.walk_behinds.push_back(std::move(wb));
        }
    }
    if (const auto scale = doc.find("scale"); scale != doc.end()) {
        const std::string forms = "'scale' must be {\"far\": [y, percent], \"near\": [y, "
                                  "percent]}: the far y above the near, each percent from 1 to " +
                                  std::to_string(ceilings::percent);
        if (!in.keys(*scale, {"far", "near"}, "scale") || !scale->contains("far") ||
            !scale->contains("near"))
            return in.fail("", forms);
        scale_line line;
        const auto one = [&](const json& v, int& y, int& p) {
            if (!v.is_array() || v.size() != 2 ||
                !sequence::whole_between(v[0], -ceilings::place, ceilings::place) ||
                !sequence::whole_between(v[1], 1, ceilings::percent))
                return false;
            y = v[0].get<int>();
            p = v[1].get<int>();
            return true;
        };
        if (!one((*scale)["far"], line.far_y, line.far) ||
            !one((*scale)["near"], line.near_y, line.near) || line.far_y >= line.near_y)
            return in.fail("", forms);
        out.scale = line;
    }
    if (const auto actors = doc.find("actors"); actors != doc.end()) {
        if (!actors->is_array() ||
            actors->size() + out.objects.size() > static_cast<std::size_t>(ceilings::objects))
            return in.fail("", "'actors' must be a list of actors (" +
                                   std::to_string(ceilings::objects) +
                                   " objects and actors at the most: a technical ceiling)");
        std::set<std::string, std::less<>> ids;
        for (const auto& o : out.objects)
            ids.insert(o.id);
        bool player = false;
        for (std::size_t i = 0; i < actors->size(); ++i) {
            object_record one;
            const std::string where = "actors[" + std::to_string(i) + "]";
            if (!r.actor((*actors)[i], one, where))
                return false;
            if (!ids.insert(one.id).second)
                return in.fail(where, "there is an object or an actor with the id '" + one.id +
                                          "' already");
            if (one.actor->player && std::exchange(player, true))
                return in.fail(where + " (" + one.id + ")",
                               "a room has one player's actor at the most");
            out.actors.push_back(std::move(one));
        }
    }
    return true;
}

/// What a window may be on: the player's ship, or a body of the system by its scripts' name.
bool window_host(const std::string& on) {
    return on == "ship" || (on.starts_with("sys.") && on.size() <= 28 && room_name(on.substr(4)));
}

/// The windows (format 4).
bool read_windows(const json& doc, sequence::json_reader& in, room_set& out) {
    const auto windows = doc.find("windows");
    if (windows == doc.end())
        return true;
    if (out.format < 4)
        return in.fail("", "'windows' came with the set file's format 4: say \"format\": 4");
    if (!windows->is_array() || windows->size() > static_cast<std::size_t>(ceilings::windows))
        return in.fail("", "'windows' must be a list of at most " +
                               std::to_string(ceilings::windows) +
                               " windows, each {\"id\": \"ahead\", \"corners\": [[x, y], ...], "
                               "\"wide\": 60, ...} (a technical ceiling)");
    // Two or three whole numbers of a list, each within `most` either way.
    const auto numbers = [&in](const json& one, const char* key, int count, int most, int* to,
                               const std::string& where, const std::string& what) {
        const auto value = one.find(key);
        if (value == one.end())
            return true;
        bool good = value->is_array() && value->size() == static_cast<std::size_t>(count);
        for (int i = 0; good && i < count; ++i)
            good = sequence::whole_between((*value)[static_cast<std::size_t>(i)], -most, most);
        if (!good)
            return in.fail(where, what);
        for (int i = 0; i < count; ++i)
            to[i] = (*value)[static_cast<std::size_t>(i)].get<int>();
        return true;
    };
    long long area = 0;
    for (std::size_t k = 0; k < windows->size(); ++k) {
        const auto& one = (*windows)[k];
        const std::string where = "windows[" + std::to_string(k) + "]";
        if (!in.keys(one,
                     {"id", "corners", "glass", "on", "system", "eye", "faces", "wide", "high"},
                     where))
            return false;
        window_record w;
        const auto id = one.find("id");
        if (id == one.end() || !id->is_string() || !room_name(id->get<std::string>()))
            return in.fail(where, "'id' is needed: the window's name, 1 to 24 lower case letters, "
                                  "digits and '_', starting with a letter, for example \"ahead\"");
        w.id = id->get<std::string>();
        for (const auto& other : out.windows)
            if (other.id == w.id)
                return in.fail(where,
                               "there is a window with the id " + in_quotes(w.id) + " already");
        const auto corners = one.find("corners");
        bool four = corners != one.end() && corners->is_array() && corners->size() == 4;
        for (std::size_t i = 0; four && i < 4; ++i) {
            const auto& c = (*corners)[i];
            four = c.is_array() && c.size() == 2 &&
                   sequence::whole_between(c[0], -ceilings::place, ceilings::place) &&
                   sequence::whole_between(c[1], -ceilings::place, ceilings::place);
            if (four)
                w.corners[i] = {c[0].get<int>(), c[1].get<int>()};
        }
        if (!four)
            return in.fail(where, "'corners' is needed: the pane's four corners in the room's "
                                  "picture, each [x, y], for example [[450, 283], [1469, 283], "
                                  "[1469, 415], [450, 415]]");
        if (auto why = corners_fault(w.corners); !why.empty())
            return in.fail(where, why);
        const auto box = box_of(w.corners);
        const auto too_large = [&in, &where] {
            return in.fail(where, "the box about the corners, or the view drawn for the window, is "
                                  "more than " +
                                      std::to_string(ceilings::window_side) +
                                      " units either way, or those of the windows come to more "
                                      "than " +
                                      std::to_string(ceilings::window_area) +
                                      " units all told (a technical ceiling); a smaller pane or a "
                                      "smaller 'high' is accepted");
        };
        if (box.w > ceilings::window_side || box.h > ceilings::window_side)
            return too_large();
        if (!in.words(one, "glass", w.glass, where, false, true) ||
            !in.words(one, "on", w.on, where) || !in.words(one, "system", w.system, where))
            return false;
        if (!window_host(w.on))
            return in.fail(where, "'on' must be \"ship\" (the player's ship) or a body of the "
                                  "system as scripts name it, for example \"sys.second\" (the "
                                  "station or the ship that lies there)");
        std::array<int, 2> faces{};
        if (!numbers(one, "eye", 3, ceilings::window_eye, w.eye.data(), where,
                     "'eye' must be three whole numbers, [right, ahead, up], from -" +
                         std::to_string(ceilings::window_eye) + " to " +
                         std::to_string(ceilings::window_eye) +
                         ": how many units from the middle of what the room is on the one who "
                         "looks out stands, for example [0, 458, 151]") ||
            !numbers(one, "faces", 2, 180, faces.data(), where,
                     "'faces' must be two whole numbers of degrees, [right, up]: the way the "
                     "window looks from the nose, right from -180 to 180 and up from -90 to 90, "
                     "for example [-90, 0] for a window in the left side"))
            return false;
        if (faces[1] < -90 || faces[1] > 90)
            return in.fail(where, "'faces' looks up by " + std::to_string(faces[1]) +
                                      " degrees; the second number is from -90 to 90");
        w.right = faces[0], w.up = faces[1];
        int high = 0;
        if (!in.number(one, "wide", 1, 160, w.wide, where, true) ||
            !in.number(one, "high", 1, 160, high, where))
            return false;
        if (one.contains("high"))
            w.high = high;
        // (The view is drawn at its own size, which `high` can make far larger than the pane.)
        const auto [across, down] = view_size(w);
        area +=
            std::max(static_cast<long long>(box.w) * box.h, static_cast<long long>(across) * down);
        if (across > ceilings::window_side || down > ceilings::window_side ||
            area > ceilings::window_area)
            return too_large();
        out.windows.push_back(std::move(w));
    }
    return true;
}

/// The emitters (format 5).
bool read_emitters(const json& doc, sequence::json_reader& in, room_set& out) {
    const auto emitters = doc.find("emitters");
    if (emitters == doc.end())
        return true;
    if (out.format < 5)
        return in.fail("", "'emitters' came with the set file's format 5: say \"format\": 5");
    if (!emitters->is_array() || emitters->size() > static_cast<std::size_t>(ceilings::emitters))
        return in.fail("", "'emitters' must be a list of at most " +
                               std::to_string(ceilings::emitters) +
                               " emitters, each {\"id\": \"valve\", \"effect\": \"steam\", "
                               "\"at\": [440, 570], ...} (a technical ceiling)");
    object_reader r(in, out.format);
    for (std::size_t i = 0; i < emitters->size(); ++i) {
        emitter_record one;
        const std::string where = "emitters[" + std::to_string(i) + "]";
        if (!r.emitter((*emitters)[i], one, where))
            return false;
        if (std::ranges::find(out.emitters, one.id, &emitter_record::id) != out.emitters.end())
            return in.fail(where,
                           "there is an emitter with the id " + in_quotes(one.id) + " already");
        out.emitters.push_back(std::move(one));
        std::set<int> lines;
        for (const auto& e : out.emitters)
            if (e.baseline)
                lines.insert(*e.baseline);
        if (lines.size() > static_cast<std::size_t>(ceilings::emitter_lines))
            return in.fail(where, "this 'baseline' is one depth line too many: the emitters of a "
                                  "room may have " +
                                      std::to_string(ceilings::emitter_lines) +
                                      " different ones, because each is a picture of its own to "
                                      "draw. Give it the 'baseline' of another emitter, for "
                                      "example " +
                                      std::to_string(*lines.begin()) +
                                      ", or leave it out to have its particles in front of "
                                      "everything");
    }
    return true;
}

} // namespace

core::result<object_record> read_actor(const json& in, const std::string& file,
                                       const std::string& where) {
    sequence::json_reader reader(file);
    object_reader r(reader);
    object_record out;
    if (!r.actor(in, out, where))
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
    if (!in.keys(doc,
                 {"format", "space", "shape", "backdrop", "colour", "outline", "seed", "objects",
                  "walkable", "walk_behinds", "scale", "actors", "entries", "windows", "emitters",
                  "made_by", "made_print", "improved_from", "base_print"},
                 ""))
        return bad();
    room_set out;
    if (!doc.contains("format")) {
        in.fail("", "'format' is needed (1)");
        return bad();
    }
    if (!sequence::whole_between(doc["format"], 1, latest_format)) {
        in.fail("", "'format' must be 1, 2 for a room with walking, 3 for one with entries or "
                    "exits, 4 for one with windows, or 5 for one with emitters (a later format is "
                    "read by a later version)");
        return bad();
    }
    out.format = doc["format"].get<int>();
    for (const char* key : {"walkable", "walk_behinds", "scale", "actors"})
        if (doc.contains(key) && out.format < 2) {
            in.fail("", std::string("'") + key +
                            "' came with the set file's format 2: say \"format\": 2");
            return bad();
        }
    // (What made the file and what a person has made of it since, for the studio's and the
    // generator's sake: the game does nothing with these.)
    for (const char* key : {"made_by", "made_print", "improved_from", "base_print"})
        if (const auto made = doc.find(key); made != doc.end() && !made->is_string()) {
            in.fail("", std::string("'") + key +
                            "' must be text, for example \"made_by\": \"tools/bridge_room.py\"");
            return bad();
        }
    out.space_given = doc.contains("space");
    if (!in.space(doc, out.space, ""))
        return bad();
    if (!in.words(doc, "backdrop", out.backdrop, "", false, true) ||
        !in.number(doc, "colour", 0, 255, out.colour, "") ||
        !in.flag(doc, "outline", out.outline, ""))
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
        object_reader r(in, out.format);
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
    if (!read_walking(doc, in, out))
        return bad();
    if (const auto entries = doc.find("entries"); entries != doc.end()) {
        if (out.format < 3) {
            in.fail("", "'entries' came with the set file's format 3: say \"format\": 3");
            return bad();
        }
        if (!entries->is_array() || entries->empty() ||
            entries->size() > static_cast<std::size_t>(ceilings::entries)) {
            in.fail("", "'entries' must be a list of 1 to " + std::to_string(ceilings::entries) +
                            " entries (a technical ceiling)");
            return bad();
        }
        object_reader r(in, out.format);
        for (std::size_t i = 0; i < entries->size(); ++i) {
            entry_record one;
            const std::string where = "entries[" + std::to_string(i) + "]";
            if (!r.entry((*entries)[i], one, where))
                return bad();
            if (out.entry(one.id)) {
                in.fail(where, "there is an entry with the id " + in_quotes(one.id) + " already");
                return bad();
            }
            out.entries.push_back(std::move(one));
        }
    }
    if (!read_windows(doc, in, out) || !read_emitters(doc, in, out))
        return bad();
    return out;
}

const entry_record* room_set::entry(std::string_view id) const {
    const auto at = std::ranges::find(entries, id, &entry_record::id);
    return at == entries.end() ? nullptr : &*at;
}

} // namespace starspeed::games::room
