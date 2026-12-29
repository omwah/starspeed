// A 3D scene's set file (see the header).
#include "games/wide/scene3d/scene3d_set.h"

#include "core/json_fault.h"
#include "games/common/sequence/front_json.h"
#include "games/wide/supply/boxes_layout_json.h"
#include "games/wide/supply/cinematic_layout_json.h"

#include <algorithm>
#include <set>
#include <utility>

namespace starspeed::games::scene3d {

namespace {

using json = nlohmann::json;

std::string quoted(std::string_view key) {
    return "'" + std::string(key) + "'";
}

/// What a later version reads: refused for now, with a word that it is to come.
constexpr std::string_view not_yet = "is not read yet by this version of the program";

class set_reader {
public:
    explicit set_reader(const std::string& file) : in_(file), file_(file) {}

    sequence::json_reader& in() { return in_; }

    bool name(const json& value, std::string& out, const std::string& where,
              std::string_view what) {
        if (!value.is_string() || !scene_name(value.get<std::string>()))
            return in_.fail(where, std::string(what) +
                                       " must be a name of 1 to 24 lower case letters, digits "
                                       "and '_', starting with a letter");
        out = value.get<std::string>();
        return true;
    }

    /// A place: three whole numbers within the world's range (a technical ceiling).
    bool place(const json& value, std::array<std::int64_t, 3>& out, const std::string& where,
               std::string_view key) {
        const auto fits = [](const json& v) {
            return sequence::whole_between(v, -ceilings::place, ceilings::place);
        };
        if (!value.is_array() || value.size() != 3 || !fits(value[0]) || !fits(value[1]) ||
            !fits(value[2]))
            return in_.fail(where, quoted(key) + " must be three whole numbers from " +
                                       std::to_string(-ceilings::place) + " to " +
                                       std::to_string(ceilings::place) +
                                       " (x, y, z; the world's range, a technical ceiling)");
        out = {value[0].get<std::int64_t>(), value[1].get<std::int64_t>(),
               value[2].get<std::int64_t>()};
        return true;
    }

    /// A body's id, of the scene or of its star system.
    bool body_id(const json& value, std::string& out, const std::string& where,
                 std::string_view what) {
        if (!value.is_string() || !body_name(value.get<std::string>()))
            return in_.fail(where,
                            std::string(what) +
                                " must name a body: a name of 1 to 24 lower case letters, "
                                "digits and '_', starting with a letter, or one of a star "
                                "system's (sys.world, sys.world_still, sys.second, sys.sun)");
        out = value.get<std::string>();
        return true;
    }

    /// A place in any of its forms (`place_ref`).
    bool place_form(const json& value, place_ref& out, const std::string& where,
                    std::string_view key) {
        out = {};
        if (value.is_array())
            return place(value, out.at, where, key);
        if (value.is_string() && value.get<std::string>() == "sys.arrival") {
            out.what = place_ref::kind::arrival;
            return true;
        }
        const std::string forms =
            quoted(key) + " must be a place: three whole numbers, \"sys.arrival\", {\"of\": a "
                          "body, \"at\": [x, y, z]}, {\"dock\": \"sys.<body>.dock\", \"offset\": "
                          "[x, y, z], \"turn\": \"dock\"} or {\"toward\": a body, \"distance\": n}";
        if (!value.is_object())
            return in_.fail(where, forms);
        const std::string inside =
            where.empty() ? std::string(key) : where + "." + std::string(key);
        if (value.contains("of")) {
            out.what = place_ref::kind::of;
            if (!in_.keys(value, {"of", "at", "optional"}, inside) ||
                !body_id(value["of"], out.body, inside, "'of'"))
                return false;
            if (value.contains("at") && !place(value["at"], out.at, inside, "at"))
                return false;
        } else if (value.contains("dock")) {
            out.what = place_ref::kind::dock;
            if (!in_.keys(value, {"dock", "offset", "turn", "optional"}, inside))
                return false;
            const std::string named =
                value["dock"].is_string() ? value["dock"].get<std::string>() : std::string();
            const std::string body =
                named.ends_with(".dock") ? named.substr(0, named.size() - 5) : std::string();
            if (!system_body_name(body))
                return in_.fail(inside, "'dock' must name a docking place of a star system's "
                                        "body: \"sys.<body>.dock\" (\"sys.second.dock\")");
            out.body = body;
            if (value.contains("offset") && !place(value["offset"], out.at, inside, "offset"))
                return false;
            if (const auto turn = value.find("turn"); turn != value.end()) {
                if (!turn->is_string() || turn->get<std::string>() != "dock")
                    return in_.fail(inside, "'turn' must be \"dock\" (the mark's attitude)");
                out.turn = true;
            }
        } else if (value.contains("toward")) {
            out.what = place_ref::kind::toward;
            if (!in_.keys(value, {"toward", "distance", "optional"}, inside) ||
                !body_id(value["toward"], out.body, inside, "'toward'"))
                return false;
            const auto distance = value.find("distance");
            if (distance == value.end() || !sequence::whole_between(*distance, 0, ceilings::place))
                return in_.fail(inside, "'distance' must be a whole number from 0 to " +
                                            std::to_string(ceilings::place) +
                                            " (whole units from the origin; the world's range)");
            out.distance = distance->get<std::int64_t>();
        } else {
            return in_.fail(where, forms);
        }
        return in_.flag(value, "optional", out.optional, inside);
    }

    /// A star system: which, and what of it the scene shows.
    bool system(const json& one, system_record& out, const std::string& where) {
        if (!one.is_object())
            return in_.fail(where, "a star system is an object, with 'at'");
        if (!in_.keys(one, {"at", "hide", "fleet", "turned", "frozen", "lamps"}, where))
            return false;
        const auto at = one.find("at");
        if (at == one.end())
            return in_.fail(where, "'at' is needed: a system's name, {\"cluster\": n, \"index\": "
                                   "i}, \"here\", \"bound\" or \"trigger\"");
        if (at->is_string()) {
            const auto named = at->get<std::string>();
            if (named == "here")
                out.at = system_record::at_kind::here;
            else if (named == "bound")
                out.at = system_record::at_kind::bound;
            else if (named == "trigger")
                out.at = system_record::at_kind::trigger;
            else if (!named.empty()) {
                out.at = system_record::at_kind::name;
                out.name = named;
            } else {
                return in_.fail(where, "'at' must be a system's name (not empty), "
                                       "{\"cluster\": n, \"index\": i}, \"here\", \"bound\" or "
                                       "\"trigger\"");
            }
        } else if (at->is_object()) {
            const std::string inside = where.empty() ? "at" : where + ".at";
            if (!in_.keys(*at, {"cluster", "index"}, inside))
                return false;
            if (!at->contains("cluster") || !at->contains("index"))
                return in_.fail(inside, "'cluster' and 'index' are both needed");
            // (A cluster's number as the game's data takes it; a place as far as a whole number
            // goes.)
            if (!in_.number(*at, "cluster", 0, 1000000, out.cluster, inside) ||
                !in_.number(*at, "index", 0, 2147483647, out.index, inside))
                return false;
            out.at = system_record::at_kind::place;
        } else {
            return in_.fail(where, "'at' must be a system's name, {\"cluster\": n, \"index\": i}, "
                                   "\"here\", \"bound\" or \"trigger\"");
        }
        if (const auto hide = one.find("hide"); hide != one.end()) {
            if (!hide->is_array())
                return in_.fail(where, "'hide' must be a list of the system's bodies");
            for (const auto& id : *hide) {
                if (!id.is_string() || !system_body_name(id.get<std::string>()))
                    return in_.fail(where, "'hide' names a star system's bodies: sys.world, "
                                           "sys.world_still, sys.second or sys.sun");
                out.hide.push_back(id.get<std::string>());
            }
        }
        if (const auto fleet = one.find("fleet"); fleet != one.end()) {
            const std::string named = fleet->is_string() ? fleet->get<std::string>() : "";
            if (named == "default")
                return in_.fail(where, "'fleet' \"default\" " + std::string(not_yet));
            if (named != "none")
                return in_.fail(where, "'fleet' must be \"none\"");
        }
        if (const auto turned = one.find("turned"); turned != one.end()) {
            if (!turned->is_object())
                return in_.fail(where, "'turned' must be an object of the system's bodies' turns");
            for (const auto& [id, value] : turned->items()) {
                if (id != "sys.world" && id != "sys.second" && id != "sys.sun")
                    return in_.fail(where, "'turned' gives the turn of sys.world, sys.second or "
                                           "sys.sun, not of \"" +
                                               id + "\"");
                if (!sequence::whole_between(value, 0, 65535))
                    return in_.fail(where.empty() ? "turned" : where + ".turned",
                                    "'" + id +
                                        "' must be a whole number from 0 to 65535 (65536 to the "
                                        "turn)");
                out.turned[id] = value.get<int>();
            }
        }
        return in_.flag(one, "frozen", out.frozen, where) &&
               in_.flag(one, "lamps", out.lamps, where);
    }

    /// The scene's own lighting.
    bool light(const json& one, supply::scene_light& out, const std::string& where) {
        if (!one.is_object())
            return in_.fail(where, "must be an object of strengths in per cent, for example "
                                   "{\"shade\": 140}");
        if (!in_.keys(one,
                      {"sun", "shade", "lamps", "shine", "particles", "shadow_edge", "sun_from"},
                      where))
            return false;
        const std::array<std::pair<const char*, std::optional<int>*>, 6> strengths{
            {{"sun", &out.sun},
             {"shade", &out.shade},
             {"lamps", &out.lamps},
             {"shine", &out.shine},
             {"particles", &out.particles},
             {"shadow_edge", &out.shadow_edge}}};
        for (const auto& [key, to] : strengths)
            if (one.contains(key) && !in_.number(one, key, 0, 200, to->emplace(), where))
                return false;
        const auto from = one.find("sun_from");
        if (from == one.end())
            return true;
        auto& way = out.sun_from.emplace();
        bool whole = from->is_array() && from->size() == 3;
        for (std::size_t k = 0; whole && k < 3; ++k)
            if ((whole = sequence::whole_between((*from)[k], -1000000, 1000000)))
                way[k] = (*from)[k].get<int>();
        if (!whole || way == std::array<int, 3>{})
            return in_.fail(where, "'sun_from' must be the way to the sun as three whole numbers "
                                   "from -1000000 to 1000000, not all zero, for example "
                                   "[-600, -500, 600]");
        return true;
    }

    bool body(const json& one, body_record& b, const std::string& where) {
        if (!one.is_object())
            return in_.fail(where, "a body is an object");
        for (const std::string_view later : {"species", "launch_type"})
            if (one.contains(later))
                return in_.fail(where, quoted(later) + " " + std::string(not_yet));
        if (!in_.keys(one, {"id", "model", "kind", "owner", "radius", "at", "turn", "shown",
                            "lights", "species", "eye", "launch_type"},
                      where))
            return false;
        if (!one.contains("id"))
            return in_.fail(where, "'id' is needed");
        if (!name(one["id"], b.id, where, "'id'"))
            return false;
        const auto model = one.find("model");
        if (model == one.end())
            return in_.fail(where, "'model' is needed");
        const std::string text = model->is_string() ? model->get<std::string>() : std::string();
        const auto colon = text.find(':');
        if (colon == std::string::npos || colon == 0 || colon + 1 == text.size() ||
            !sequence::plain_name(text.substr(0, colon)) ||
            text.find(':', colon + 1) != std::string::npos)
            return in_.fail(where, "'model' must be \"<set>:<mesh name or number>\" (\"ships:1\", "
                                   "\"fleet.hammers:hammer\")");
        b.set = text.substr(0, colon);
        b.entry = text.substr(colon + 1);
        if (const auto kind = one.find("kind"); kind != one.end()) {
            const std::string k = kind->is_string() ? kind->get<std::string>() : std::string();
            if (k == "ship")
                b.kind = body_kind::ship;
            else if (k == "craft")
                b.kind = body_kind::craft;
            else if (k == "missile")
                b.kind = body_kind::missile;
            else if (k == "shot")
                b.kind = body_kind::shot;
            else if (k == "scenery" || k == "sky")
                return in_.fail(where, "'kind' \"" + k + "\" " + std::string(not_yet));
            else
                return in_.fail(where,
                                "'kind' must be \"ship\", \"craft\", \"missile\" or \"shot\"");
        }
        if (const auto owner = one.find("owner"); owner != one.end()) {
            if (!owner->is_string() || owner->get<std::string>().empty() ||
                owner->get<std::string>().size() > 64)
                return in_.fail(where, "'owner' must be \"player\", a species' name or \"none\"");
            b.owner = owner->get<std::string>();
        }
        if (const auto radius = one.find("radius"); radius != one.end()) {
            if (!sequence::whole_between(*radius, 1, ceilings::place))
                return in_.fail(where, "'radius' must be a whole number from 1 to " +
                                           std::to_string(ceilings::place));
            b.radius = radius->get<std::int64_t>();
        }
        if (const auto at = one.find("at"); at != one.end()) {
            place_ref p;
            if (!place_form(*at, p, where, "at"))
                return false;
            if (p.optional)
                return in_.fail(where, "a body's 'at' is not 'optional': the body needs a place");
            b.at = p.at;
            if (p.what != place_ref::kind::point)
                b.place = std::move(p);
        }
        if (const auto turn = one.find("turn"); turn != one.end()) {
            const auto fits = [](const json& v) { return sequence::whole_between(v, -360, 360); };
            if (!turn->is_array() || turn->size() != 3 || !fits((*turn)[0]) ||
                !fits((*turn)[1]) || !fits((*turn)[2]))
                return in_.fail(where, "'turn' must be three whole numbers of degrees from -360 "
                                       "to 360 (heading, pitch, roll)");
            b.turn = {(*turn)[0].get<int>(), (*turn)[1].get<int>(), (*turn)[2].get<int>()};
        }
        if (const auto eye = one.find("eye"); eye != one.end()) {
            std::array<std::int64_t, 3> at{};
            if (!place(*eye, at, where, "eye"))
                return false;
            b.eye = at;
        }
        return in_.flag(one, "shown", b.shown, where) &&
               in_.number(one, "lights", 0, 255, b.lights, where);
    }

    /// A cockpit: its body is a name, and one of the set's where they are known.
    bool cockpit(const json& one, cockpit_record& c, const std::string& where,
                 const std::set<std::string, std::less<>>* bodies) {
        if (!one.is_object())
            return in_.fail(where, "a cockpit is an object");
        if (!in_.keys(one, {"of", "layout", "picture", "hud", "window", "fov", "ship", "craft"},
                      where))
            return false;
        const auto of = one.find("of");
        if (of == one.end())
            return in_.fail(where, "'of' is needed (the body looked out of)");
        if (!name(*of, c.of, where, "'of'"))
            return false;
        if (bodies && !bodies->contains(c.of))
            return in_.fail(where, "'of' names \"" + c.of + "\", which is no body of the set");
        if (const auto layout = one.find("layout"); layout != one.end()) {
            const std::string named = layout->is_string() ? layout->get<std::string>() : "";
            if (named == "ship") {
                c.layout = cockpit_record::layout_kind::ship;
            } else if (named == "craft") {
                c.layout = cockpit_record::layout_kind::craft;
            } else if (sequence::plain_name(named)) {
                c.layout = cockpit_record::layout_kind::named;
                c.layout_name = named;
            } else {
                return in_.fail(where, "'layout' must be \"ship\" (the game's cockpit), \"craft\" "
                                       "(a craft's panel) or the name of a file of "
                                       "layouts/cockpits/ (letters, digits, '.', '-' and '_', "
                                       "up to 64)");
            }
        }
        if (const auto picture = one.find("picture"); picture != one.end()) {
            if (c.layout != cockpit_record::layout_kind::named)
                return in_.fail(where, "'picture' is the picture of a layout of "
                                       "layouts/cockpits/, which the cockpit has not");
            if (!picture->is_string() || !sequence::plain_name(picture->get<std::string>()))
                return in_.fail(where, "'picture' must name a picture of pictures/");
            c.picture = picture->get<std::string>();
        }
        if (const auto hud = one.find("hud"); hud != one.end()) {
            const std::string named = hud->is_string() ? hud->get<std::string>() : "";
            if (named == "layout")
                c.hud = cockpit_record::hud_kind::layout;
            else if (named == "plain")
                c.hud = cockpit_record::hud_kind::plain;
            else if (named == "none")
                c.hud = cockpit_record::hud_kind::none;
            else
                return in_.fail(where, "'hud' must be \"layout\", \"plain\" or \"none\"");
            if (c.hud == cockpit_record::hud_kind::layout &&
                c.layout == cockpit_record::layout_kind::none)
                return in_.fail(where, "'hud' \"layout\" is the instruments of a layout, which "
                                       "the cockpit has not (give 'layout', or 'hud' \"plain\" "
                                       "or \"none\")");
        }
        if (!in_.number(one, "window", 0, 7, c.window, where))
            return false;
        if (one.contains("window") && c.layout == cockpit_record::layout_kind::none)
            return in_.fail(where, "'window' is a window of a layout, which the cockpit has not");
        if (one.contains("window") && c.layout == cockpit_record::layout_kind::craft)
            return in_.fail(where, "'window' is a window of the ship: a craft has none");
        if (!in_.number(one, "craft", 0, 7, c.craft, where))
            return false;
        if (one.contains("craft") && c.layout != cockpit_record::layout_kind::craft)
            return in_.fail(where, "'craft' is the kind of craft of 'layout' \"craft\"");
        if (!in_.number(one, "fov", 20, 120, c.fov, where))
            return false;
        if (const auto ship = one.find("ship"); ship != one.end()) {
            const std::string named = ship->is_string() ? ship->get<std::string>() : "";
            if (named != "current" && named != "new")
                return in_.fail(where, "'ship' must be \"current\" (the player's ship as it is) "
                                       "or \"new\" (a new ship's fitting)");
            c.new_ship = named == "new";
        }
        return true;
    }

    /// A body a camera names (`of`, `target`, `look`): a name, and one of the set's where they are
    /// known, or a star system's body where the set is in a star system (`in_system`: none, not
    /// known).
    bool camera_body(const json& one, std::string_view key, std::string& out,
                     const std::string& where, const std::set<std::string, std::less<>>* bodies,
                     std::optional<bool> in_system) {
        const auto value = one.find(key);
        if (value == one.end() || value->is_null())
            return true;
        if (value->is_string() && system_body_name(value->get<std::string>())) {
            out = value->get<std::string>();
            if (in_system && !*in_system)
                return in_.fail(where, quoted(key) + " names \"" + out +
                                           "\", a star system's body, and the set is in no star "
                                           "system (give 'system')");
            return true;
        }
        if (!name(*value, out, where, quoted(key)))
            return false;
        if (bodies && !bodies->contains(out))
            return in_.fail(where,
                            quoted(key) + " names \"" + out + "\", which is no body of the set");
        return true;
    }

    bool camera(const json& one, camera_record& c, const std::string& where,
                const std::set<std::string, std::less<>>* bodies,
                std::optional<bool> in_system = std::nullopt) {
        if (!one.is_object())
            return in_.fail(where, "a camera is an object");
        for (const std::string_view own : {"id", "label", "mode", "for", "cycle", "auto"})
            if (one.contains(own))
                return in_.fail(where, "a 3D scene's camera has no " + quoted(own) +
                                           " (the script chooses when it is shown)");
        if (!camera_body(one, "of", c.of, where, bodies, in_system) ||
            !camera_body(one, "target", c.target, where, bodies, in_system) ||
            !camera_body(one, "look", c.look, where, bodies, in_system) ||
            !in_.flag(one, "optional", c.optional, where))
            return false;
        if (one.contains("look") && one.contains("look_at"))
            return in_.fail(where, "'look' and 'look_at' are two aims: give one of them");
        json view = one;
        for (const char* key : {"of", "target", "look", "optional"})
            view.erase(key);
        if (const auto from = one.find("cinematic"); from != one.end()) {
            // (The pack's view as it is: only what it is measured from and aimed at is the
            // scene's.)
            if (!from->is_string() || !sequence::plain_name(from->get<std::string>()))
                return in_.fail(where, "'cinematic' must name a view of layouts/cinematic.json");
            for (const auto& [key, value] : one.items())
                if (key != "cinematic" && key != "of" && key != "target" && key != "look" &&
                    key != "optional")
                    return in_.fail(where, "a camera made from a view of layouts/cinematic.json "
                                           "takes only 'of', 'target', 'look' and 'optional' "
                                           "beside 'cinematic', not " +
                                               quoted(std::string_view(key)));
            c.cinematic = from->get<std::string>();
            return true;
        }
        view["id"] = c.id;
        auto read =
            supply::read_cinematic_view(view, file_of(), where, static_cast<int>(ceilings::place));
        if (!read)
            return in_.fail("", strip_file(read.error().message));
        c.view = std::move(*read);
        if (const auto problem = camera_problem(c); !problem.empty())
            return in_.fail(where, problem);
        return true;
    }

    std::string file_of() const { return file_; }

private:
    /// A message of the cinematic view's reader, without the file's name it begins with.
    std::string strip_file(const std::string& message) const {
        const std::string head = file_ + ": ";
        return message.starts_with(head) ? message.substr(head.size()) : message;
    }

    sequence::json_reader in_;
    std::string file_;
};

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

} // namespace

bool system_body_name(std::string_view id) {
    return id == "sys.world" || id == "sys.world_still" || id == "sys.second" || id == "sys.sun";
}

bool body_name(std::string_view id) {
    return scene_name(id) || system_body_name(id);
}

bool scene_name(std::string_view name) {
    return !name.empty() && name.size() <= 24 && name.front() >= 'a' && name.front() <= 'z' &&
           std::ranges::all_of(name, [](char c) {
               return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
           });
}

std::string set_path(std::string_view name) {
    return "scenes/3d/" + std::string(name) + ".json";
}

core::result<set_record> read_set(std::string_view text, const std::string& file) {
    if (text.size() > ceilings::file_bytes)
        return core::fail(core::errc::invalid,
                          file + ": the file is larger than " +
                              std::to_string(ceilings::file_bytes >> 20) +
                              " MiB (a technical ceiling of a 3D scene's set file)");
    if (depth_of(text, ceilings::nesting) > ceilings::nesting)
        return core::fail(core::errc::invalid,
                          file + ": its objects and lists go more than " +
                              std::to_string(ceilings::nesting) +
                              " deep inside each other (a technical ceiling of a 3D scene's set "
                              "file)");
    json doc;
    nlohmann::ordered_json ordered;
    try {
        doc = json::parse(text.begin(), text.end());
        ordered = nlohmann::ordered_json::parse(text.begin(), text.end());
    } catch (const json::exception&) {
        return core::fail(core::errc::invalid,
                          file + ": is not JSON" + core::json_fault_note(text));
    }
    set_reader r(file);
    auto& in = r.in();
    set_record out;
    const auto bad = [&]() -> core::result<set_record> { return std::unexpected(in.error()); };
    for (const std::string_view script : {"timeline", "choices", "on_skip", "length", "skip",
                                          "music", "music_after"})
        if (doc.is_object() && doc.contains(script)) {
            in.fail("", quoted(script) + " is the script's to say, not the set file's (see "
                                         "ss.scene3d)");
            return bad();
        }
    if (!in.keys(doc,
                 {"format", "seed", "sky", "space", "shape", "palette_species", "bodies", "cameras",
                  "paths", "system", "cockpits", "boxes", "light"},
                 ""))
        return bad();
    if (!doc.contains("format")) {
        in.fail("", "'format' is needed (1)");
        return bad();
    }
    if (!in.number(doc, "format", 1, 1, out.format, ""))
        return bad();
    if (const auto seed = doc.find("seed"); seed != doc.end()) {
        if (!sequence::whole_between(*seed, 0, 2147483647)) {
            in.fail("", "'seed' must be a whole number from 0 to 2147483647");
            return bad();
        }
        out.seed = seed->get<std::int64_t>();
    }
    if (const auto sky = doc.find("sky"); sky != doc.end()) {
        if (!in.keys(*sky, {"stars", "dust"}, "sky") || !in.flag(*sky, "stars", out.stars, "sky") ||
            !in.flag(*sky, "dust", out.dust, "sky"))
            return bad();
    }
    if (doc.contains("space") || doc.contains("shape")) {
        core::layout_space space;
        if (!in.space(doc, space, ""))
            return bad();
        out.space = space;
    }
    if (!in.words(doc, "palette_species", out.palette_species, ""))
        return bad();
    if (const auto system = doc.find("system"); system != doc.end()) {
        system_record read;
        if (!r.system(*system, read, "system"))
            return bad();
        out.system = std::move(read);
    }
    if (const auto light = doc.find("light"); light != doc.end()) {
        supply::scene_light read;
        if (!r.light(*light, read, "light"))
            return bad();
        out.light = read;
    }
    // (The words and choice boxes: the records of layouts/boxes.json.)
    if (const auto boxes = doc.find("boxes"); boxes != doc.end()) {
        auto read = supply::read_boxes(*boxes, file, "boxes");
        if (!read)
            return std::unexpected(read.error());
        out.boxes = std::move(*read);
    }
    std::set<std::string, std::less<>> ids;
    if (const auto bodies = doc.find("bodies"); bodies != doc.end()) {
        if (!bodies->is_array()) {
            in.fail("", "'bodies' must be a list of bodies");
            return bad();
        }
        for (std::size_t i = 0; i < bodies->size(); ++i) {
            const std::string where = "bodies[" + std::to_string(i) + "]";
            body_record b;
            if (!r.body((*bodies)[i], b, where))
                return bad();
            if (b.place && b.place->what != place_ref::kind::arrival) {
                const auto& named = b.place->body;
                if (system_body_name(named) && !out.system) {
                    in.fail(where, "'at' names \"" + named +
                                       "\", a star system's body, and the set is in no star "
                                       "system (give 'system')");
                    return bad();
                }
                if (!system_body_name(named) && !ids.contains(named)) {
                    in.fail(where, "'at' names \"" + named +
                                       "\", which is no body of the set before this one");
                    return bad();
                }
            }
            if (b.place && b.place->what == place_ref::kind::arrival && !out.system) {
                in.fail(where, "'at' \"sys.arrival\" is a star system's place, and the set is in "
                               "no star system (give 'system')");
                return bad();
            }
            if (!ids.insert(b.id).second) {
                in.fail(where, "the id \"" + b.id + "\" is given to two bodies");
                return bad();
            }
            out.bodies.push_back(std::move(b));
        }
    }
    if (const auto cameras = ordered.find("cameras"); cameras != ordered.end()) {
        if (!cameras->is_object()) {
            in.fail("", "'cameras' must be an object of cameras by their names");
            return bad();
        }
        if (cameras->size() > ceilings::cameras) {
            in.fail("", "more than " + std::to_string(ceilings::cameras) +
                            " cameras (a technical ceiling)");
            return bad();
        }
        for (const auto& [id, value] : cameras->items()) {
            const std::string where = "cameras." + id;
            camera_record c;
            if (!r.name(json(id), c.id, where, "a camera's name"))
                return bad();
            if (!r.camera(json::parse(value.dump()), c, where, &ids, out.system.has_value()))
                return bad();
            out.cameras.push_back(std::move(c));
        }
    }
    if (const auto cockpits = ordered.find("cockpits"); cockpits != ordered.end()) {
        if (!cockpits->is_object()) {
            in.fail("", "'cockpits' must be an object of cockpits by their names");
            return bad();
        }
        if (cockpits->size() > ceilings::cockpits) {
            in.fail("", "more than " + std::to_string(ceilings::cockpits) +
                            " cockpits (a technical ceiling)");
            return bad();
        }
        for (const auto& [id, value] : cockpits->items()) {
            const std::string where = "cockpits." + id;
            cockpit_record c;
            if (!r.name(json(id), c.id, where, "a cockpit's name"))
                return bad();
            if (!r.cockpit(json::parse(value.dump()), c, where, &ids))
                return bad();
            out.cockpits.push_back(std::move(c));
        }
    }
    if (const auto paths = doc.find("paths"); paths != doc.end()) {
        if (!paths->is_object()) {
            in.fail("", "'paths' must be an object of paths by their names");
            return bad();
        }
        for (const auto& [id, points] : paths->items()) {
            const std::string where = "paths." + id;
            std::string named;
            if (!r.name(json(id), named, where, "a path's name"))
                return bad();
            if (!points.is_array() || points.size() < 2) {
                in.fail(where, "a path is a list of 2 or more places");
                return bad();
            }
            if (points.size() > ceilings::path_points) {
                in.fail(where, "more than " + std::to_string(ceilings::path_points) +
                                   " points (a technical ceiling)");
                return bad();
            }
            auto& list = out.paths[named];
            for (std::size_t i = 0; i < points.size(); ++i) {
                std::array<std::int64_t, 3> p{};
                if (!r.place(points[i], p, where, "[" + std::to_string(i) + "]"))
                    return bad();
                list.push_back(p);
            }
        }
    }
    return out;
}

core::result<body_record> read_body(const nlohmann::json& one, const std::string& where) {
    set_reader r("s.spawn");
    body_record b;
    if (!r.body(one, b, where))
        return std::unexpected(r.in().error());
    return b;
}

core::result<system_record> read_system(const nlohmann::json& one, const std::string& where) {
    set_reader r("s.system");
    system_record out;
    if (!r.system(one, out, where))
        return std::unexpected(r.in().error());
    return out;
}

core::result<place_ref> read_place(const nlohmann::json& one, const std::string& call,
                                   const std::string& key) {
    set_reader r(call);
    place_ref out;
    if (!r.place_form(one, out, "", key))
        return std::unexpected(r.in().error());
    return out;
}

core::result<cockpit_record> read_cockpit(const nlohmann::json& one, const std::string& id,
                                          const std::string& where) {
    set_reader r("s.new_cockpit");
    cockpit_record c;
    c.id = id;
    if (!r.cockpit(one, c, where, nullptr))
        return std::unexpected(r.in().error());
    return c;
}

std::string camera_problem(const camera_record& c) {
    using screens::cinematic_frame;
    using screens::cinematic_motion_kind;
    const auto kind = c.view.motion.kind;
    if (c.of.empty() &&
        (kind == cinematic_motion_kind::chase || kind == cinematic_motion_kind::flyby))
        return std::string("a \"") +
               std::string(screens::cinematic_motion_names[static_cast<std::size_t>(kind)]) +
               "\" camera follows a body: it needs 'of'";
    const bool framing = c.view.frame == cinematic_frame::ship_and_target;
    if (framing && (c.of.empty() || c.target.empty()))
        return "a camera with 'frame' \"ship_and_target\" needs 'of' and 'target' (the two bodies "
               "it frames)";
    if (!c.target.empty() && !framing)
        return "'target' is the second body of 'frame' \"ship_and_target\", which the camera has "
               "not";
    if (!c.target.empty() && c.target == c.of)
        return "'target' names the body the camera is of";
    if (!c.look.empty() && !c.target.empty())
        return "'look' and 'target' are two aims: give one of them";
    return {};
}

core::result<camera_record> read_camera(const nlohmann::json& one, const std::string& id,
                                        const std::string& where) {
    set_reader r("s.new_camera");
    camera_record c;
    c.id = id;
    if (!r.camera(one, c, where, nullptr))
        return std::unexpected(r.in().error());
    return c;
}

} // namespace starspeed::games::scene3d
