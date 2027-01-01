// A room's set file (see the header).
#include "games/wide/room/room_set.h"

#include "core/json_fault.h"
#include "core/utf8.h"
#include "core/words.h"
#include "games/common/sequence/front_json.h"
#include "games/wide/room/room_figure.h"
#include "games/wide/room/window_glass.h"
#include "games/wide/scene3d/scene3d_hold.h"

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
constexpr int latest_format = 7;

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
            return in_.fail(where,
                            core::tr("room_set.must_list_3_corners_each", {std::to_string(most)}));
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
            return in_.fail(where, core::tr("room_set.facing_must_one_s_sw"));
        out = *f;
        return true;
    }

    /// The keys an object and an actor share: `baseline`, `walk_to` and `facing` (of format 2).
    bool walking(const json& one, object_record& out, const std::string& inside) {
        for (const auto key : walking_keys)
            if (one.contains(key) && format_ < 2)
                return in_.fail(inside,
                                core::tr("room_set.came_set_files_format_2", {std::string(key)}));
        if (const auto b = one.find("baseline"); b != one.end()) {
            if (!sequence::whole_between(*b, -ceilings::place, ceilings::place))
                return in_.fail(inside, core::tr("room_set.baseline_must_whole_number_from",
                                                 {std::to_string(-ceilings::place),
                                                  std::to_string(ceilings::place)}));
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

    /// How strongly the look `key` of `one` is drawn, 0 to 200 per cent (format 6).
    bool look(const json& one, const char* key, std::optional<int>& out,
              const std::string& inside) {
        const auto at = one.find(key);
        if (at == one.end())
            return true;
        if (format_ < 6)
            return in_.fail(inside, core::tr("room_set.came_set_files_format_6", {key}));
        if (!sequence::whole_between(*at, 0, ceilings::look_strength))
            return in_.fail(inside, core::tr("room_set.look_must_be_per_cent",
                                             {key, std::to_string(ceilings::look_strength)}));
        out = at->get<int>();
        return true;
    }

    /// How a person or a thing is drawn among the room's: its `shadow` and `light`.
    bool looks(const json& one, object_record& out, const std::string& inside) {
        return look(one, "shadow", out.shadow, inside) && look(one, "light", out.light, inside);
    }

    /// The sprite `named` of an object, or the 3D model where it has a colon in it: whether it may
    /// be one of the two.
    static bool sprite_name(const std::string& named) {
        const auto colon = named.find(':');
        if (colon == std::string::npos)
            return sequence::plain_name(named);
        return sequence::plain_name(named.substr(0, colon)) && names_model(named) &&
               named.size() <= 130;
    }

    /// What an object or an actor says of its 3D model (format 7).
    bool model(const json& one, object_record& out, const std::string& inside) {
        const bool is_model = names_model(out.sprite);
        if (is_model && format_ < 7)
            return in_.fail(inside, core::tr("room_set.models_came_format_7", {out.sprite}));
        for (const char* key : {"height", "origin", "turn", "held"})
            if (one.contains(key) && !is_model)
                return in_.fail(inside, core::tr("room_set.key_of_a_model_alone", {key}));
        if (!is_model)
            return true;
        auto& m = out.model;
        int number = 0;
        if (one.contains("height")) {
            if (!in_.number(one, "height", 1, ceilings::place, number, inside))
                return false;
            m.height = number;
        }
        if (one.contains("turn")) {
            if (!in_.number(one, "turn", -360, 360, number, inside))
                return false;
            m.turn = number;
        }
        if (const auto at = one.find("origin"); at != one.end()) {
            if (*at != "feet" && *at != "model")
                return in_.fail(inside, core::tr("room_set.origin_must_be"));
            m.own_origin = *at == "model";
        }
        if (const auto at = one.find("held"); at != one.end()) {
            auto read = scene3d::read_hold(*at, "'held'");
            if (!read)
                return in_.fail(inside, read.error().message);
            m.held = std::move(*read);
        }
        return true;
    }

    /// The set's `camera` and `light` (format 7).
    bool view(const json& doc, room_set& out) {
        for (const char* key : {"camera", "light"})
            if (doc.contains(key) && format_ < 7)
                return in_.fail("", core::tr("room_set.camera_came_format_7", {key}));
        if (const auto at = doc.find("camera"); at != doc.end()) {
            auto& c = out.camera;
            if (!at->is_object())
                return in_.fail("", core::tr("room_set.camera_must_be"));
            if (!in_.keys(*at, {"down", "scale", "wide", "pixels", "colours", "walk"}, "camera") ||
                !in_.number(*at, "down", -90, 90, c.down, "camera") ||
                !in_.number(*at, "scale", 1, 10000000, c.scale, "camera") ||
                !in_.number(*at, "wide", 0, 160, c.wide, "camera"))
                return false;
            if (const auto p = at->find("pixels"); p != at->end()) {
                if (*p != "room" && *p != "window")
                    return in_.fail("camera", core::tr("room_set.camera_pixels"));
                c.fine = *p == "window";
            }
            if (const auto p = at->find("colours"); p != at->end()) {
                if (*p != "palette" && *p != "full")
                    return in_.fail("camera", core::tr("room_set.camera_colours"));
                c.in_palette = *p == "palette";
            }
            if (const auto p = at->find("walk"); p != at->end()) {
                if (*p != "picture" && *p != "floor")
                    return in_.fail("camera", core::tr("room_set.camera_walk"));
                c.floor_walks = *p == "floor";
            }
        }
        if (const auto at = doc.find("light"); at != doc.end()) {
            if (!at->is_object())
                return in_.fail("", core::tr("room_set.light_must_be"));
            return read_light(in_, *at, out.light);
        }
        return true;
    }

    bool actor(const json& one, object_record& out, const std::string& where) {
        if (!one.is_object())
            return in_.fail(where, core::tr("room_set.actor_object_id_costume"));
        if (!in_.keys(one,
                      {"id", "name", "costume", "at", "facing", "speed", "player", "pilot", "layer",
                       "shown", "scaled", "scale_speed", "shadow", "light", "height", "origin",
                       "held"},
                      where))
            return false;
        const auto id = one.find("id");
        if (id == one.end())
            return in_.fail(where, core::tr("room_set.id_needed"));
        if (!name(*id, out.id, where, "'id'"))
            return false;
        const std::string inside = where + " (" + out.id + ")";
        if (const auto named = one.find("name"); named != one.end()) {
            if (!named->is_string() || named->get<std::string>().empty() ||
                !letters_within(named->get<std::string>(), ceilings::letters))
                return in_.fail(inside,
                                core::tr("room_set.name_must_words_1_what", {text_ceiling()}));
            out.name = named->get<std::string>();
        }
        const auto costume = one.find("costume");
        if (costume == one.end() || !costume->is_string() ||
            !sprite_name(costume->get<std::string>()))
            return in_.fail(inside, core::tr("room_set.costume_needed_sprite_sprites_letters"));
        out.sprite = costume->get<std::string>();
        if (!model(one, out, inside))
            return false;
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
            !in_.flag(one, "scale_speed", a.scale_speed, inside) || !looks(one, out, inside))
            return false;
        out.actor = a;
        return true;
    }

    /// An object's `exit`: "leave", or {"room": name, "entry": name}.
    bool exit(const json& value, object_record& out, const std::string& inside) {
        const std::string forms = core::tr("room_set.exit_must_leave_back_what");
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
            return in_.fail(where, core::tr("room_set.entry_object_id_name_x"));
        if (!in_.keys(one, {"id", "at", "facing"}, where))
            return false;
        const auto id = one.find("id");
        if (id == one.end())
            return in_.fail(where, core::tr("room_set.id_needed"));
        if (!name(*id, out.id, where, "'id'"))
            return false;
        const std::string inside = where + " (" + out.id + ")";
        const auto at = one.find("at");
        if (at == one.end())
            return in_.fail(inside, core::tr("room_set.needed_where_players_actor_put"));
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
            return in_.fail(where, core::tr("room_set.emitter_object_id_valve_effect"));
        if (!in_.keys(one, {"id", "effect", "at", "area", "facing", "baseline"}, where))
            return false;
        const auto id = one.find("id");
        if (id == one.end())
            return in_.fail(where, core::tr("room_set.id_needed_emitters_name_valve"));
        if (!name(*id, out.id, where, "'id'"))
            return false;
        const std::string inside = where + " (" + out.id + ")";
        const auto effect = one.find("effect");
        if (effect == one.end() || !effect->is_string() || effect->get<std::string>().empty())
            return in_.fail(inside, core::tr("room_set.effect_needed_name_kind_particles"));
        out.effect = effect->get<std::string>();
        const auto at = one.find("at");
        if (at == one.end())
            return in_.fail(inside, core::tr("room_set.needed_where_particles_leave_x"));
        if (!pair(*at, out.x, out.y, inside, "'at'"))
            return false;
        if (const auto from = one.find("area"); from != one.end())
            if (!area(*from, out.area.emplace(), inside, core::tr("room_set.emitters").c_str()))
                return false;
        if (const auto way = one.find("facing"); way != one.end()) {
            if (!pair(*way, out.facing[0], out.facing[1], inside, "'facing'"))
                return false;
            if (out.facing[0] == 0 && out.facing[1] == 0)
                return in_.fail(inside, core::tr("room_set.facing_0_0_which_no"));
        }
        if (const auto b = one.find("baseline"); b != one.end()) {
            if (!sequence::whole_between(*b, -ceilings::place, ceilings::place))
                return in_.fail(inside, core::tr("room_set.baseline_must_whole_number_from_y",
                                                 {std::to_string(-ceilings::place),
                                                  std::to_string(ceilings::place)}));
            out.baseline = b->get<int>();
        }
        return true;
    }

    bool name(const json& value, std::string& out, const std::string& where,
              std::string_view what) {
        if (!value.is_string() || !room_name(value.get<std::string>()))
            return in_.fail(where, core::tr("room_set.must_name_1_24_lower", {std::string(what)}));
        out = value.get<std::string>();
        return true;
    }

    bool tag_name(const json& value, std::string& out, const std::string& where,
                  std::string_view what) {
        if (!value.is_string() || value.get<std::string>().empty() ||
            value.get<std::string>().size() > 32 || !sequence::plain_name(value.get<std::string>()))
            return in_.fail(where,
                            core::tr("room_set.must_name_tag_sprite_letters", {std::string(what)}));
        out = value.get<std::string>();
        return true;
    }

    /// Two whole numbers within a place's range.
    bool pair(const json& value, int& x, int& y, const std::string& where, std::string_view what) {
        const auto fits = [](const json& v) {
            return sequence::whole_between(v, -ceilings::place, ceilings::place);
        };
        if (!value.is_array() || value.size() != 2 || !fits(value[0]) || !fits(value[1]))
            return in_.fail(where, core::tr("room_set.must_two_whole_numbers_from",
                                            {std::string(what), std::to_string(-ceilings::place),
                                             std::to_string(ceilings::place)}));
        x = value[0].get<int>();
        y = value[1].get<int>();
        return true;
    }

    bool area(const json& value, area_record& out, const std::string& where,
              const std::string& whose = core::tr("json.the_objects")) {
        const std::string forms = core::tr("room_set.area_must_box_x_y", {whose});
        if (!value.is_object() || value.size() != 1)
            return in_.fail(where, forms);
        const std::string inside = where + ".area";
        if (const auto box = value.find("box"); box != value.end()) {
            const auto fits = [](const json& v, long long low) {
                return sequence::whole_between(v, low, ceilings::place);
            };
            if (!box->is_array() || box->size() != 4 || !fits((*box)[0], -ceilings::place) ||
                !fits((*box)[1], -ceilings::place) || !fits((*box)[2], 1) || !fits((*box)[3], 1))
                return in_.fail(inside, core::tr("room_set.box_must_four_whole_numbers",
                                                 {std::to_string(-ceilings::place),
                                                  std::to_string(ceilings::place)}));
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
                return in_.fail(inside, core::tr("room_set.poly_must_list_3_corners",
                                                 {std::to_string(ceilings::points)}));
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
            return in_.fail(where, core::tr("room_set.object_object_id"));
        if (!in_.keys(one, {"id",     "name",   "sprite", "at",       "layer",   "shown",  "tag",
                            "states", "state",  "area",   "baseline", "walk_to", "facing", "exit",
                            "scaled", "shadow", "light",  "height",   "origin",  "turn",   "held"},
                      where))
            return false;
        const auto id = one.find("id");
        if (id == one.end())
            return in_.fail(where, core::tr("room_set.id_needed"));
        if (!name(*id, out.id, where, "'id'"))
            return false;
        const std::string inside = where + " (" + out.id + ")";
        if (const auto named = one.find("name"); named != one.end()) {
            if (!named->is_string() || named->get<std::string>().empty() ||
                !letters_within(named->get<std::string>(), ceilings::letters))
                return in_.fail(inside,
                                core::tr("room_set.name_must_words_1_what", {text_ceiling()}));
            out.name = named->get<std::string>();
        }
        if (one.contains("scaled") && format_ < 6)
            return in_.fail(inside, core::tr("room_set.came_set_files_format_6", {"scaled"}));
        if (!in_.flag(one, "scaled", out.scaled, inside) || !looks(one, out, inside))
            return false;
        if (const auto sprite = one.find("sprite"); sprite != one.end()) {
            if (!sprite->is_string() || !sprite_name(sprite->get<std::string>()))
                return in_.fail(inside, core::tr("room_set.sprite_must_name_sprite_sprites"));
            out.sprite = sprite->get<std::string>();
        }
        if (!model(one, out, inside))
            return false;
        if (const auto at = one.find("at");
            at != one.end() && !pair(*at, out.x, out.y, inside, "'at'"))
            return false;
        if (!in_.number(one, "layer", -ceilings::place, ceilings::place, out.layer, inside) ||
            !in_.flag(one, "shown", out.shown, inside) || !walking(one, out, inside))
            return false;
        if (const auto e = one.find("exit"); e != one.end()) {
            if (format_ < 3)
                return in_.fail(inside, core::tr("room_set.exit_came_set_files_format"));
            if (!exit(*e, out, inside))
                return false;
        }
        if (const auto area_at = one.find("area"); area_at != one.end()) {
            if (!area(*area_at, out.area, inside))
                return false;
        } else if (out.sprite.empty()) {
            return in_.fail(inside, core::tr("room_set.object_without_sprite_hotspot_needs"));
        }
        if (out.sprite.empty() && !out.name)
            return in_.fail(inside, core::tr("room_set.object_without_sprite_hotspot_which"));
        const auto states = one.find("states");
        const auto tag = one.find("tag");
        if (states != one.end() && tag != one.end())
            return in_.fail(inside, core::tr("room_set.give_states_tag_not_both"));
        if ((states != one.end() || tag != one.end() || one.contains("state")) &&
            out.sprite.empty())
            return in_.fail(inside, core::tr("room_set.states_state_tag_object_sprite"));
        if (states != one.end()) {
            if (!states->is_object() || states->empty() ||
                states->size() > static_cast<std::size_t>(ceilings::states))
                return in_.fail(inside, core::tr("room_set.states_must_object_1_states",
                                                 {std::to_string(ceilings::states)}));
            for (const auto& [key, value] : states->items()) {
                const std::string place = inside + ".states." + key;
                if (!room_name(key))
                    return in_.fail(inside,
                                    core::tr("room_set.states_no_name_state_1", {in_quotes(key)}));
                state_record s;
                if (!in_.keys(value, {"tag", "next"}, place))
                    return false;
                const auto t = value.find("tag");
                if (t == value.end())
                    return in_.fail(place, core::tr("room_set.tag_needed_tag_sprite_plays"));
                if (!tag_name(*t, s.tag, place, "'tag'"))
                    return false;
                if (const auto n = value.find("next"); n != value.end())
                    if (!name(*n, s.next, place, "'next'"))
                        return false;
                out.states.emplace(key, std::move(s));
            }
            for (const auto& [key, s] : out.states)
                if (!s.next.empty() && !out.states.contains(s.next))
                    return in_.fail(
                        inside + ".states." + key,
                        core::tr("room_set.next_names_state_which_object", {in_quotes(s.next)}));
            out.state = "idle";
            if (const auto first = one.find("state"); first != one.end())
                if (!name(*first, out.state, inside, "'state'"))
                    return false;
            if (!out.states.contains(out.state))
                return in_.fail(inside, core::tr("room_set.state_names_state_which_object",
                                                 {in_quotes(out.state)}));
        } else if (!out.sprite.empty()) {
            if (one.contains("state"))
                return in_.fail(inside, core::tr("room_set.state_object_states"));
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
    return core::tr("room_set.letters_bytes",
                    {std::to_string(ceilings::letters), std::to_string(ceilings::text_bytes)});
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

bool read_light(sequence::json_reader& in, const json& value, figure_light& out) {
    return in.keys(value, {"round", "up", "strength", "everywhere"}, "light") &&
           in.number(value, "round", -360, 360, out.round, "light") &&
           in.number(value, "up", -90, 90, out.up, "light") &&
           in.number(value, "strength", 0, 1000, out.strength, "light") &&
           in.number(value, "everywhere", 0, 100, out.everywhere, "light");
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
            return in.fail("", core::tr("room_set.walkable_must_list_one_more"));
        std::vector<walk_area> areas;
        for (std::size_t k = 0; k < walkable->size(); ++k) {
            const auto& one = (*walkable)[k];
            const std::string where = "walkable[" + std::to_string(k) + "]";
            if (!in.keys(one, {"outline", "holes"}, where))
                return false;
            walk_area area;
            const auto outline = one.find("outline");
            if (outline == one.end())
                return in.fail(where, core::tr("room_set.outline_needed_areas_corners_order"));
            if (!r.corners(*outline, area.outline, where + ".outline", walk_ceilings::corners))
                return false;
            if (const auto holes = one.find("holes"); holes != one.end()) {
                if (!holes->is_array() ||
                    holes->size() > static_cast<std::size_t>(walk_ceilings::holes))
                    return in.fail(where, core::tr("room_set.holes_must_list_most_holes",
                                                   {std::to_string(walk_ceilings::holes)}));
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
            return in.fail("", core::tr("room_set.walk_behinds_must_list_most",
                                        {std::to_string(ceilings::walk_behinds)}));
        long long area = 0;
        for (std::size_t k = 0; k < behinds->size(); ++k) {
            const auto& one = (*behinds)[k];
            const std::string where = "walk_behinds[" + std::to_string(k) + "]";
            if (!in.keys(one, {"poly", "baseline"}, where))
                return false;
            walk_behind_record wb;
            const auto poly = one.find("poly");
            if (poly == one.end())
                return in.fail(where, core::tr("room_set.poly_needed_part_backdrop"));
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
                               core::tr("room_set.boxes_about_walk_behinds_come",
                                        {std::to_string(ceilings::walk_behind_area)}));
            if (!in.number(one, "baseline", -ceilings::place, ceilings::place, wb.baseline, where,
                           true))
                return false;
            out.walk_behinds.push_back(std::move(wb));
        }
    }
    if (const auto scale = doc.find("scale"); scale != doc.end()) {
        const std::string forms =
            core::tr("room_set.scale_must_far_y_percent", {std::to_string(ceilings::percent)});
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
            return in.fail("", core::tr("room_set.actors_must_list_actors_objects",
                                        {std::to_string(ceilings::objects)}));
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
                return in.fail(where, core::tr("room_set.there_object_actor_id_already", {one.id}));
            if (one.actor->player && std::exchange(player, true))
                return in.fail(where + " (" + one.id + ")",
                               core::tr("room_set.room_has_one_players_actor"));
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
        return in.fail("", core::tr("room_set.windows_came_set_files_format"));
    if (!windows->is_array() || windows->size() > static_cast<std::size_t>(ceilings::windows))
        return in.fail("", core::tr("room_set.windows_must_list_most_windows",
                                    {std::to_string(ceilings::windows)}));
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
            return in.fail(where, core::tr("room_set.id_needed_windows_name_1"));
        w.id = id->get<std::string>();
        for (const auto& other : out.windows)
            if (other.id == w.id)
                return in.fail(where,
                               core::tr("room_set.there_window_id_already", {in_quotes(w.id)}));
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
            return in.fail(where, core::tr("room_set.corners_needed_panes_four_corners"));
        if (auto why = corners_fault(w.corners); !why.empty())
            return in.fail(where, why);
        const auto box = box_of(w.corners);
        const auto too_large = [&in, &where] {
            return in.fail(where, core::tr("room_set.box_about_corners_view_drawn",
                                           {std::to_string(ceilings::window_side),
                                            std::to_string(ceilings::window_area)}));
        };
        if (box.w > ceilings::window_side || box.h > ceilings::window_side)
            return too_large();
        if (!in.words(one, "glass", w.glass, where, false, true) ||
            !in.words(one, "on", w.on, where) || !in.words(one, "system", w.system, where))
            return false;
        if (!window_host(w.on))
            return in.fail(where, core::tr("room_set.on_must_ship_players_ship"));
        std::array<int, 2> faces{};
        if (!numbers(one, "eye", 3, ceilings::window_eye, w.eye.data(), where,
                     core::tr("room_set.eye_must_three_whole_numbers",
                              {std::to_string(ceilings::window_eye)})) ||
            !numbers(one, "faces", 2, 180, faces.data(), where,
                     core::tr("room_set.faces_must_two_whole_numbers")))
            return false;
        if (faces[1] < -90 || faces[1] > 90)
            return in.fail(where, core::tr("room_set.faces_looks_up_degrees_second",
                                           {std::to_string(faces[1])}));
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
        return in.fail("", core::tr("room_set.emitters_came_set_files_format"));
    if (!emitters->is_array() || emitters->size() > static_cast<std::size_t>(ceilings::emitters))
        return in.fail("", core::tr("room_set.emitters_must_list_most_emitters",
                                    {std::to_string(ceilings::emitters)}));
    object_reader r(in, out.format);
    for (std::size_t i = 0; i < emitters->size(); ++i) {
        emitter_record one;
        const std::string where = "emitters[" + std::to_string(i) + "]";
        if (!r.emitter((*emitters)[i], one, where))
            return false;
        if (std::ranges::find(out.emitters, one.id, &emitter_record::id) != out.emitters.end())
            return in.fail(where,
                           core::tr("room_set.there_emitter_id_already", {in_quotes(one.id)}));
        out.emitters.push_back(std::move(one));
        std::set<int> lines;
        for (const auto& e : out.emitters)
            if (e.baseline)
                lines.insert(*e.baseline);
        if (lines.size() > static_cast<std::size_t>(ceilings::emitter_lines))
            return in.fail(where, core::tr("room_set.baseline_one_depth_line_too",
                                           {std::to_string(ceilings::emitter_lines),
                                            std::to_string(*lines.begin())}));
    }
    return true;
}

/// The lamps (format 6).
bool read_lamps(const json& doc, sequence::json_reader& in, room_set& out) {
    const auto lamps = doc.find("lamps");
    if (lamps == doc.end())
        return true;
    if (!lamps->is_array())
        return in.fail("", core::tr("room_set.lamps_must_be_list"));
    object_reader r(in, out.format);
    std::set<std::string, std::less<>> ids;
    for (std::size_t i = 0; i < lamps->size(); ++i) {
        const auto& one = (*lamps)[i];
        const std::string where = "lamps[" + std::to_string(i) + "]";
        if (!one.is_object())
            return in.fail(where, core::tr("room_set.lamp_must_be_object"));
        if (!in.keys(one, {"id", "at", "colour", "reach", "strength", "flicker"}, where))
            return false;
        lamp_record made;
        const auto id = one.find("id");
        if (id == one.end())
            return in.fail(where, core::tr("room_set.lamp_needs_id"));
        if (!r.name(*id, made.id, where, "'id'"))
            return false;
        const std::string inside = where + " (" + made.id + ")";
        if (!ids.insert(made.id).second)
            return in.fail(inside, core::tr("room_set.lamp_id_twice"));
        const auto at = one.find("at");
        if (at == one.end())
            return in.fail(inside, core::tr("room_set.lamp_needs_at"));
        if (!r.pair(*at, made.x, made.y, inside, "'at'"))
            return false;
        const auto colour = one.find("colour");
        bool three = colour != one.end() && colour->is_array() && colour->size() == 3;
        for (std::size_t c = 0; three && c < 3; ++c) {
            three = sequence::whole_between((*colour)[c], 0, 255);
            if (three)
                made.colour[c] = static_cast<std::uint8_t>((*colour)[c].get<int>());
        }
        if (!three)
            return in.fail(inside, core::tr("room_set.lamp_needs_colour"));
        const auto reach = one.find("reach");
        if (reach == one.end() || !sequence::whole_between(*reach, 1, ceilings::place))
            return in.fail(
                inside, core::tr("room_set.lamp_needs_reach", {std::to_string(ceilings::place)}));
        made.reach = reach->get<int>();
        if (!in.number(one, "strength", 0, ceilings::look_strength, made.strength, inside) ||
            !in.number(one, "flicker", 0, 100, made.flicker, inside))
            return false;
        out.lamps.push_back(std::move(made));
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

core::result<room_set> read_set(std::string_view text, const std::string& file,
                                const ui::colour_names* names) {
    if (text.size() > ceilings::file_bytes)
        return core::fail(core::errc::invalid,
                          core::tr("room_set.file_larger_than_mib_technical",
                                   {file, std::to_string(ceilings::file_bytes >> 20)}));
    if (depth_of(text, ceilings::nesting) > ceilings::nesting)
        return core::fail(core::errc::invalid, core::tr("room_set.objects_lists_go_more_than",
                                                        {file, std::to_string(ceilings::nesting)}));
    json doc;
    try {
        doc = json::parse(text.begin(), text.end());
    } catch (const json::exception&) {
        return core::fail(core::errc::invalid,
                          core::tr("room_set.not_json", {file, core::json_fault_note(text)}));
    }
    sequence::json_reader in(file, names);
    const auto bad = [&]() -> core::result<room_set> { return std::unexpected(in.error()); };
    if (!in.keys(doc, {"format",     "space",         "shape",      "backdrop", "colour",
                       "outline",    "seed",          "objects",    "walkable", "walk_behinds",
                       "scale",      "actors",        "entries",    "windows",  "emitters",
                       "arrows",     "font",          "made_by",    "people",   "lamps",
                       "made_print", "improved_from", "base_print", "camera",   "light"},
                 ""))
        return bad();
    room_set out;
    if (!doc.contains("format")) {
        in.fail("", core::tr("room_set.format_needed_1"));
        return bad();
    }
    if (!sequence::whole_between(doc["format"], 1, latest_format)) {
        in.fail("", core::tr("room_set.format_must_1_2_room"));
        return bad();
    }
    out.format = doc["format"].get<int>();
    for (const char* key : {"walkable", "walk_behinds", "scale", "actors"})
        if (doc.contains(key) && out.format < 2) {
            in.fail("", core::tr("room_set.came_set_files_format_2", {key}));
            return bad();
        }
    for (const char* key : {"arrows", "font", "people", "lamps"})
        if (doc.contains(key) && out.format < 6) {
            in.fail("", core::tr("room_set.came_set_files_format_6", {key}));
            return bad();
        }
    if (!object_reader(in, out.format).view(doc, out))
        return bad();
    if (const auto people = doc.find("people"); people != doc.end()) {
        object_reader r(in, out.format);
        if (!people->is_object()) {
            in.fail("", core::tr("room_set.people_must_be_object"));
            return bad();
        }
        if (!in.keys(*people, {"shadow", "light"}, "people") ||
            !r.look(*people, "shadow", out.people_shadow, "people") ||
            !r.look(*people, "light", out.people_light, "people"))
            return bad();
    }
    if (const auto arrows = doc.find("arrows"); arrows != doc.end()) {
        if (*arrows != "walk" && *arrows != "things" && *arrows != "play") {
            in.fail("", core::tr("room_set.arrows_must_walk_things"));
            return bad();
        }
        out.keys_play = *arrows == "play";
        if (out.keys_play && out.format < models_format) {
            in.fail("", core::tr("room_set.arrows_play_came_format_7"));
            return bad();
        }
        out.arrows_walk = out.keys_play || *arrows == "walk";
    }
    if (const auto font = doc.find("font"); font != doc.end()) {
        if (!font->is_string() || !sequence::plain_name(font->get<std::string>())) {
            in.fail("", core::tr("room_set.font_must_name_font"));
            return bad();
        }
        out.font = font->get<std::string>();
    }
    // (What made the file and what a person has made of it since, for the studio's and the
    // generator's sake: the game does nothing with these.)
    for (const char* key : {"made_by", "made_print", "improved_from", "base_print"})
        if (const auto made = doc.find(key); made != doc.end() && !made->is_string()) {
            in.fail("", core::tr("room_set.must_text_made_tools_bridge", {key}));
            return bad();
        }
    out.space_given = doc.contains("space");
    if (!in.space(doc, out.space, ""))
        return bad();
    if (!in.words(doc, "backdrop", out.backdrop, "", false, true) ||
        !in.colour(doc, "colour", out.colour, "") || !in.flag(doc, "outline", out.outline, ""))
        return bad();
    if (const auto seed = doc.find("seed"); seed != doc.end()) {
        if (!sequence::whole_between(*seed, 0, 2147483647)) {
            in.fail("", core::tr("room_set.seed_must_whole_number_from"));
            return bad();
        }
        out.seed = seed->get<std::int64_t>();
    }
    if (const auto objects = doc.find("objects"); objects != doc.end()) {
        if (!objects->is_array()) {
            in.fail("", core::tr("room_set.objects_must_list_objects"));
            return bad();
        }
        if (objects->size() > static_cast<std::size_t>(ceilings::objects)) {
            in.fail("", core::tr("room_set.objects_more_than_objects_technical",
                                 {std::to_string(ceilings::objects)}));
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
                in.fail(where, core::tr("room_set.there_object_id_already", {in_quotes(one.id)}));
                return bad();
            }
            out.objects.push_back(std::move(one));
        }
    }
    if (!read_walking(doc, in, out))
        return bad();
    if (const auto entries = doc.find("entries"); entries != doc.end()) {
        if (out.format < 3) {
            in.fail("", core::tr("room_set.entries_came_set_files_format"));
            return bad();
        }
        if (!entries->is_array() || entries->empty() ||
            entries->size() > static_cast<std::size_t>(ceilings::entries)) {
            in.fail("", core::tr("room_set.entries_must_list_1_entries",
                                 {std::to_string(ceilings::entries)}));
            return bad();
        }
        object_reader r(in, out.format);
        for (std::size_t i = 0; i < entries->size(); ++i) {
            entry_record one;
            const std::string where = "entries[" + std::to_string(i) + "]";
            if (!r.entry((*entries)[i], one, where))
                return bad();
            if (out.entry(one.id)) {
                in.fail(where, core::tr("room_set.there_entry_id_already", {in_quotes(one.id)}));
                return bad();
            }
            out.entries.push_back(std::move(one));
        }
    }
    if (!read_windows(doc, in, out) || !read_emitters(doc, in, out) || !read_lamps(doc, in, out))
        return bad();
    return out;
}

const entry_record* room_set::entry(std::string_view id) const {
    const auto at = std::ranges::find(entries, id, &entry_record::id);
    return at == entries.end() ? nullptr : &*at;
}

} // namespace starspeed::games::room
