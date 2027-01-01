#include "games/wide/supply/mesh_content.h"

#include "core/json_fault.h"
#include "core/words.h"
#include "games/wide/supply/flight_moves_json.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <nlohmann/json.hpp>
#include <set>
#include <utility>

namespace starspeed::games::supply {

namespace {

using nlohmann::json;

core::error bad(const std::string& where, const std::string& why) {
    return core::error{core::errc::invalid, where + ": " + why};
}

/// A plain file name ending in `ending`: letters, digits, '.', '-' and '_', not beginning with '.'.
bool plain_file(const std::string& name, std::string_view ending) {
    return name.size() > 4 && name.size() <= 64 && name.front() != '.' && name.ends_with(ending) &&
           std::ranges::all_of(name, [](char c) {
               return std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' ||
                      c == '_';
           });
}

/// Reads `lamp_glow` (see `read_mesh_list_json`) into `out`.
core::result<void> read_lamp_glow(const json& in, mesh_lamp_glow& out, const std::string& where) {
    if (!in.is_object())
        return std::unexpected(bad(where, core::tr("mesh_content.lamp_glow_must_object")));
    for (const auto& [key, value] : in.items()) {
        const auto whole = [&](int lo, int hi, int& into) -> core::result<void> {
            if (!value.is_number_integer() || value.get<long long>() < lo ||
                value.get<long long>() > hi)
                return std::unexpected(
                    bad(where, core::tr("mesh_content.lamp_glow_must_whole_number",
                                        {key, std::to_string(lo), std::to_string(hi)})));
            into = static_cast<int>(value.get<long long>());
            return {};
        };
        core::result<void> ok;
        if (key == "strength")
            ok = whole(0, 100, out.look.strength);
        else if (key == "reach")
            ok = whole(10, 400, out.look.reach);
        else if (key == "most")
            ok = whole(0, 1000, out.look.most);
        else if (key == "each") {
            if (!value.is_string() ||
                (value.get<std::string>() != "triangle" && value.get<std::string>() != "lamp"))
                return std::unexpected(
                    bad(where, core::tr("mesh_content.lamp_glow_each_must_triangle")));
            out.each_lamp = value.get<std::string>() == "lamp";
        } else
            return std::unexpected(bad(where, core::tr("mesh_content.lamp_glow_not_key", {key})));
        if (!ok)
            return ok;
    }
    return {};
}

/// Reads a mesh's `levels` into `out`.
core::result<void> read_levels(const json& in, std::vector<mesh_level_entry>& out,
                               const std::string& where, const std::string& here) {
    const auto wrong = [&] {
        return std::unexpected(
            bad(where, core::tr("mesh_content.levels_must_list_most_8", {here})));
    };
    if (!in.is_array() || in.size() > mesh_levels_most)
        return wrong();
    for (const auto& one : in) {
        if (!one.is_object() || one.size() != 2 || !one.contains("file") ||
            !one.contains("under") || !one.at("file").is_string() ||
            !plain_file(one.at("file").get<std::string>(), ".glb") ||
            !one.at("under").is_number_integer() || one.at("under").get<long long>() < 1 ||
            one.at("under").get<long long>() > 100000 ||
            (!out.empty() && one.at("under").get<long long>() >= out.back().under))
            return wrong();
        out.push_back({one.at("file").get<std::string>(),
                       static_cast<int>(one.at("under").get<long long>())});
    }
    return {};
}

/// Reads `marks` into `out`.
core::result<void> read_marks(const json& in, mesh_list& out, const std::string& where) {
    const auto wrong = [&](const std::string& here) {
        return std::unexpected(bad(where, core::tr("mesh_content.marks_must_be", {here})));
    };
    if (!in.is_object())
        return wrong("marks");
    for (const auto& [file, clips] : in.items()) {
        if (!plain_file(file, ".glb") || !clips.is_object())
            return wrong("marks: '" + file + "'");
        for (const auto& [clip, marks] : clips.items()) {
            const std::string here = "marks: '" + file + "': '" + clip + "'";
            if (!marks.is_array())
                return wrong(here);
            auto& to = out.marks[file][clip];
            for (const auto& mark : marks) {
                if (!mark.is_object() || !mark.contains("at") || !mark.at("at").is_number() ||
                    !mark.contains("name") || !mark.at("name").is_string() ||
                    mark.at("name").get<std::string>().empty() ||
                    (mark.contains("sound") && (!mark.at("sound").is_string() ||
                                                mark.at("sound").get<std::string>().empty())))
                    return wrong(here);
                for (const auto& [key, value] : mark.items())
                    if (key != "at" && key != "name" && key != "sound")
                        return wrong(here);
                const double at = mark.at("at").get<double>();
                // (A day: past any clip, and what is worked out from it stays a whole number.)
                if (!(at >= 0) || at > 86400)
                    return wrong(here);
                to.push_back({std::llround(at * 1e6), mark.at("name").get<std::string>(),
                              mark.value("sound", std::string())});
            }
            std::ranges::stable_sort(to, {}, &clip_mark::at);
        }
    }
    return {};
}

/// The furthest a shape is taken either way, in per cent: a guard alone.
constexpr long long most_level = 100000;

/// Whether `v` is a whole number from `lo` to `hi`.
bool whole_in(const json& v, long long lo, long long hi) {
    return v.is_number_integer() && v.get<double>() >= static_cast<double>(lo) &&
           v.get<double>() <= static_cast<double>(hi);
}

/// Reads a mesh's `expressions` into `out`; false where they are not as they must be.
bool read_expressions(const json& in, std::vector<face_expression>& out) {
    if (!in.is_object())
        return false;
    for (const auto& [name, shapes] : in.items()) {
        if (name.empty() || !shapes.is_object())
            return false;
        auto& made = out.emplace_back(face_expression{name, {}});
        for (const auto& [shape, level] : shapes.items()) {
            if (shape.empty() || !whole_in(level, -most_level, most_level))
                return false;
            made.shapes.emplace_back(shape, level.get<int>());
        }
    }
    return true;
}

/// Reads a mesh's `mouth` into `out`; false where it is not as it must be.
bool read_mouth(const json& in, model_mouth& out) {
    if (!in.is_object())
        return false;
    for (const auto& [key, value] : in.items()) {
        std::string* const name = key == "open"    ? &out.open
                                  : key == "wide"  ? &out.wide
                                  : key == "round" ? &out.round
                                  : key == "jaw"   ? &out.jaw
                                                   : nullptr;
        if (name) {
            if (!value.is_string() || value.get<std::string>().empty())
                return false;
            *name = value.get<std::string>();
        } else if (key == "turn") {
            if (!value.is_array() || value.size() != 3 ||
                !std::ranges::all_of(value, [](const json& v) { return whole_in(v, -360, 360); }))
                return false;
            out.turn = value.get<std::array<int, 3>>();
        } else if (key == "level") {
            if (!whole_in(value, 0, 1000))
                return false;
            out.level = value.get<int>();
        } else {
            return false;
        }
    }
    return out.any() && (!in.contains("turn") || !out.jaw.empty());
}

/// Reads a mesh's `actions` into `out`; false where they are not as they must be.
bool read_actions(const json& in, std::vector<model_action>& out) {
    if (!in.is_object())
        return false;
    for (const auto& [name, given] : in.items()) {
        // (A name a room can ask for: as a tag of a sprite.)
        if (name.empty() || name.size() > 32 || name.front() == '.' ||
            !std::ranges::all_of(name, [](char c) {
                return std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' ||
                       c == '_';
            }))
            return false;
        auto& made = out.emplace_back(model_action{name, {}});
        if (given.is_string()) {
            made.clip = given.get<std::string>();
        } else if (given.is_object()) {
            for (const auto& [key, value] : given.items()) {
                if (key == "clip" && value.is_string())
                    made.clip = value.get<std::string>();
                else if (key == "speed" && value != 0 &&
                         whole_in(value, -model_action::most_speed, model_action::most_speed))
                    made.speed = value.get<int>();
                else if (key == "loop" && value.is_boolean())
                    made.loop = value.get<bool>();
                else if (key == "blend" && whole_in(value, 0, 7000))
                    made.blend = value.get<int>();
                else
                    return false;
            }
        }
        if (made.clip.empty())
            return false;
    }
    return true;
}

/// Reads what of a set's list is not its meshes into `out`.
core::result<void> read_list_keys(const json& in, mesh_list& out, const std::string& where) {
    for (const auto& [key, value] : in.items())
        if (key == "lamp_glow") {
            if (auto read = read_lamp_glow(value, out.lamp_glow, where); !read)
                return read;
        } else if (key == "marks") {
            if (auto read = read_marks(value, out, where); !read)
                return read;
        } else if (key != "meshes")
            return std::unexpected(
                bad(where, core::tr("mesh_content.must_meshes_lamp_glow_neither", {key})));
    return {};
}

/// Reads one mesh of the list, which `here` names.
core::result<mesh_entry> read_entry(const json& entry, const std::string& where,
                                    const std::string& here) {
    if (!entry.is_object())
        return std::unexpected(bad(where, core::tr("mesh_content.must_object", {here})));
    for (const auto& [key, value] : entry.items())
        if (key != "name" && key != "file" && key != "scale" && key != "radius" &&
            key != "decal_gap" && key != "closed" && key != "smooth" && key != "ball" &&
            key != "ball_night" && key != "levels" && key != "clips" && key != "moves" &&
            key != "expressions" && key != "mouth" && key != "actions")
            return std::unexpected(bad(where, core::tr("mesh_content.not_key_mesh", {here, key})));
    mesh_entry made;
    if (!entry.contains("name") || !entry.at("name").is_string() ||
        entry.at("name").get<std::string>().empty() ||
        entry.at("name").get<std::string>().size() > 64)
        return std::unexpected(bad(where, core::tr("mesh_content.name_must_text_1_64", {here})));
    made.name = entry.at("name").get<std::string>();
    if (!entry.contains("file") || !entry.at("file").is_string() ||
        !plain_file(entry.at("file").get<std::string>(), ".glb"))
        return std::unexpected(
            bad(where, core::tr("mesh_content.file_must_plain_name_glb", {here})));
    made.file = entry.at("file").get<std::string>();
    if (entry.contains("scale")) {
        const auto& s = entry.at("scale");
        if (!s.is_number() || !(s.get<double>() > 0.0) || s.get<double>() > 1000.0)
            return std::unexpected(
                bad(where, core::tr("mesh_content.scale_must_number_above_0", {here})));
        made.scale = static_cast<float>(s.get<double>());
    }
    if (!entry.contains("radius") || !entry.at("radius").is_number_integer() ||
        entry.at("radius").get<long long>() < 1 || entry.at("radius").get<long long>() > 32767)
        return std::unexpected(
            bad(where, core::tr("mesh_content.radius_must_whole_number_from", {here})));
    made.radius = static_cast<int>(entry.at("radius").get<long long>());
    if (entry.contains("decal_gap")) {
        const auto& g = entry.at("decal_gap");
        if (!g.is_number() || !(g.get<double>() >= 0.0) || g.get<double>() > 1.0)
            return std::unexpected(
                bad(where, core::tr("mesh_content.decal_gap_must_number_from", {here})));
        made.decal_gap = g.get<double>();
    }
    if (entry.contains("closed")) {
        if (!entry.at("closed").is_boolean())
            return std::unexpected(
                bad(where, core::tr("mesh_content.closed_must_true_false_closed", {here})));
        made.closed = entry.at("closed").get<bool>();
    }
    if (entry.contains("smooth")) {
        if (!entry.at("smooth").is_boolean())
            return std::unexpected(
                bad(where, core::tr("mesh_content.smooth_must_true_false_smooth", {here})));
        made.smooth = entry.at("smooth").get<bool>();
    }
    if (entry.contains("ball")) {
        if (!entry.at("ball").is_string() ||
            !plain_file(entry.at("ball").get<std::string>(), ".png"))
            return std::unexpected(
                bad(where, core::tr("mesh_content.ball_must_plain_name_png", {here})));
        made.ball = entry.at("ball").get<std::string>();
    }
    if (entry.contains("ball_night")) {
        const auto& n = entry.at("ball_night");
        if (made.ball.empty() || !n.is_number_integer() || n.get<long long>() < 0 ||
            n.get<long long>() > 100)
            return std::unexpected(
                bad(where, core::tr("mesh_content.ball_night_must_per_cent", {here})));
        made.ball_night = n.get<int>();
    }
    if (entry.contains("levels"))
        if (auto read = read_levels(entry.at("levels"), made.levels, where, here); !read)
            return std::unexpected(read.error());
    if (entry.contains("clips")) {
        const auto& files = entry.at("clips");
        if (!files.is_array() || files.empty() || !std::ranges::all_of(files, [](const json& f) {
                return f.is_string() && plain_file(f.get<std::string>(), ".glb");
            }))
            return std::unexpected(bad(where, core::tr("mesh_content.clips_must_be", {here})));
        made.clips = files.get<std::vector<std::string>>();
    }
    if (entry.contains("expressions") &&
        !read_expressions(entry.at("expressions"), made.expressions))
        return std::unexpected(bad(where, core::tr("mesh_content.expressions_must_be", {here})));
    if (entry.contains("mouth") && !read_mouth(entry.at("mouth"), made.mouth.emplace()))
        return std::unexpected(bad(where, core::tr("mesh_content.mouth_must_be", {here})));
    if (entry.contains("actions") && !read_actions(entry.at("actions"), made.actions))
        return std::unexpected(bad(where, core::tr("mesh_content.actions_must_be", {here})));
    if (entry.contains("moves"))
        if (auto read = read_flight_moves(entry.at("moves"), made.moves, here); !read)
            return std::unexpected(bad(where, read.error().message));
    return made;
}

} // namespace

core::result<mesh_list> read_mesh_list_json(std::string_view text, const std::string& where) {
    const auto in = json::parse(text, nullptr, false);
    if (in.is_discarded())
        return std::unexpected(
            bad(where, core::tr("mesh_content.not_json", {core::json_fault_note(text)})));
    if (!in.is_object() || !in.contains("meshes") || !in.at("meshes").is_array())
        return std::unexpected(bad(where, core::tr("mesh_content.must_meshes")));
    mesh_list out;
    if (auto read = read_list_keys(in, out, where); !read)
        return std::unexpected(read.error());
    const auto& list = in.at("meshes");
    if (list.size() > mesh_list_most)
        return std::unexpected(bad(where, core::tr("mesh_content.meshes_has_more_than_128")));
    std::set<std::string> names;
    for (std::size_t i = 0; i < list.size(); ++i) {
        const std::string here = "mesh " + std::to_string(i);
        auto made = read_entry(list[i], where, here);
        if (!made)
            return std::unexpected(made.error());
        if (!names.insert(made->name).second)
            return std::unexpected(
                bad(where, core::tr("mesh_content.name_used_twice", {here, made->name})));
        out.entries.push_back(std::move(*made));
    }
    return out;
}

core::result<formats::gltf_model> read_mesh_file(std::span<const std::uint8_t> file, float scale) {
    auto model = formats::decode_gltf(file);
    if (!model)
        return model;
    for (const auto& mesh : model->meshes)
        for (const auto& point : mesh.positions)
            for (const float v : point)
                if (!(std::abs(static_cast<double>(v) * scale) <= farthest_point))
                    return core::fail(core::errc::bad_format,
                                      core::tr("mesh_content.mesh_has_point_too_far", {mesh.name}));
    return model;
}

core::result<model_moves> read_model_moves(std::span<const std::uint8_t> file, float scale) {
    auto read = formats::decode_gltf_motion(file);
    if (!read)
        return std::unexpected(read.error());
    model_moves out;
    out.scale = scale;
    out.fault = std::move(read->motion_fault);
    out.motion = std::move(read->motion);
    if (!out.motion)
        return out;
    std::set<std::string_view> clips, parts, shapes;
    for (const auto& clip : out.motion->clips)
        if (clips.insert(clip.name).second)
            out.clips.push_back(
                {clip.name, static_cast<std::int64_t>(std::llround(clip.seconds * 1e6))});
    for (const auto& node : out.motion->nodes)
        if (!node.name.empty() && parts.insert(node.name).second)
            out.parts.push_back(node.name);
    for (const auto& node : out.motion->nodes)
        for (const auto& shape : node.shapes)
            if (shapes.insert(shape).second)
                out.shapes.push_back(shape);
    out.mouth = mouth_by_names(out.shapes, out.parts);
    return out;
}

model_mouth mouth_by_names(const std::vector<std::string>& shapes,
                           const std::vector<std::string>& parts) {
    const auto find = [](const std::vector<std::string>& in,
                         std::initializer_list<std::string_view> names) -> std::string {
        for (const auto wanted : names)
            for (const auto& name : in) {
                std::string plain;
                for (const char c : name)
                    if (std::isalnum(static_cast<unsigned char>(c)))
                        plain += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                if (plain == wanted)
                    return name;
            }
        return {};
    };
    model_mouth out;
    out.open = find(shapes, {"mouthopen", "jawopen", "visemeaa"});
    if (out.open.empty())
        out.jaw = find(parts, {"jaw"});
    out.wide = find(shapes, {"mouthwide", "visemee"});
    out.round = find(shapes, {"mouthround", "visemeo"});
    return out;
}

namespace {

std::string listed(const std::vector<std::string>& names) {
    std::string out;
    for (const auto& name : names)
        out += (out.empty() ? "'" : ", '") + name + "'";
    return out.empty() ? core::tr("mesh_content.none_of_any") : out;
}

/// Gives `out` the looks and the mouth its list gives the model, without the shapes and the part it
/// has not, which `out` is told of.
void give_face(const mesh_entry& entry, model_moves& out) {
    const auto has = [&](const std::string& whose, const std::string& name, bool shape) {
        if (shape ? out.has_shape(name) : out.has_part(name))
            return true;
        out.left_out.push_back(core::tr(
            shape ? "mesh_content.face_names_no_shape" : "mesh_content.mouth_names_no_part",
            {whose, entry.name, name, listed(shape ? out.shapes : out.parts)}));
        return false;
    };
    for (const auto& one : entry.expressions) {
        auto& made = out.expressions.emplace_back(face_expression{one.name, {}});
        for (const auto& shape : one.shapes)
            if (has("expressions: '" + one.name + "'", shape.first, true))
                made.shapes.push_back(shape);
    }
    if (!entry.mouth)
        return;
    out.mouth = *entry.mouth;
    for (std::string* const shape : {&out.mouth.open, &out.mouth.wide, &out.mouth.round})
        if (!shape->empty() && !has("mouth", *shape, true))
            shape->clear();
    if (!out.mouth.jaw.empty() && !has("mouth", out.mouth.jaw, false))
        out.mouth.jaw.clear();
}

/// Gives `out` the actions its list gives the model, without those whose clip it has not, which
/// `out` is told of.
void give_actions(const mesh_entry& entry, model_moves& out) {
    for (const auto& one : entry.actions) {
        if (out.clip_of(one.clip)) {
            out.actions.push_back(one);
            continue;
        }
        std::vector<std::string> has;
        for (const auto& clip : out.clips)
            has.push_back(clip.name);
        out.left_out.push_back(core::tr("mesh_content.action_names_no_clip",
                                        {one.name, entry.name, one.clip, listed(has)}));
    }
}

/// Gives the clips of `out` that were read from `file` (empty: the model's own, which is `named`)
/// their marks. (One that an earlier clip of its name went before is not there to have any.)
void give_marks(const mesh_list& list, const std::string& file, const std::string& named,
                const formats::model_motion& held, model_moves& out) {
    const auto of_file = list.marks.find(named);
    if (of_file == list.marks.end())
        return;
    for (const auto& [name, marks] : of_file->second) {
        const auto* const clip = held.clip(name);
        if (!clip) {
            out.left_out.push_back(core::tr("mesh_content.mark_of_no_clip", {named, name}));
            continue;
        }
        const auto length = static_cast<std::int64_t>(std::llround(clip->seconds * 1e6));
        const auto one = std::ranges::find_if(out.clips, [&](const model_moves::clip& c) {
            return c.name == name && c.file == file;
        });
        for (const auto& mark : marks)
            if (mark.at > length)
                out.left_out.push_back(
                    core::tr("mesh_content.mark_past_end",
                             {named, name, mark.name, std::to_string(clip->seconds)}));
            else if (one != out.clips.end())
                one->marks.push_back(mark);
    }
}

} // namespace

std::shared_ptr<const formats::model_motion>
with_shared_clips(std::shared_ptr<const formats::model_motion> own, const mesh_list& list,
                  const mesh_entry& entry, const model_file_reader& read, model_moves& out) {
    if (!own || entry.clips.empty())
        return own;
    auto made = std::make_shared<formats::model_motion>(*own);
    for (const auto& file : entry.clips) {
        const auto refused = [&](const std::string& why) {
            out.left_out.push_back(
                core::tr("mesh_content.shared_clips_refused", {file, entry.name, why}));
        };
        const auto bytes = read(file);
        if (!bytes) {
            refused(bytes.error().message);
            continue;
        }
        auto held = formats::decode_gltf_motion(*bytes);
        if (!held) {
            refused(held.error().message);
            continue;
        }
        if (!held->motion) {
            refused(held->motion_fault);
            continue;
        }
        if (held->motion->clips.empty()) {
            refused(core::tr("mesh_content.shared_file_no_clips"));
            continue;
        }
        auto fitted = formats::clips_for(*own, *held->motion);
        if (!fitted) {
            refused(fitted.error().message);
            continue;
        }
        if (!fitted->lacking.empty())
            out.lacking.emplace_back(file, std::move(fitted->lacking));
        for (auto& clip : fitted->clips)
            if (!made->clip(clip.name)) {
                out.clips.push_back({clip.name,
                                     static_cast<std::int64_t>(std::llround(clip.seconds * 1e6)),
                                     {},
                                     file});
                made->clips.push_back(std::move(clip));
            }
        give_marks(list, file, file, *held->motion, out);
    }
    return made;
}

core::result<std::shared_ptr<const mesh_alone>> read_mesh_alone(const mesh_entry& entry,
                                                                const model_file_reader& read) {
    const auto file = read(entry.file);
    auto model = file ? read_mesh_file(*file, entry.scale) : std::unexpected(file.error());
    if (!model)
        return core::fail(model.error().code,
                          "models/" + entry.file + ": " + model.error().message);
    return std::make_shared<const mesh_alone>(entry, std::move(*model));
}

core::result<model_moves> moves_of_mesh(const mesh_list& list, const mesh_entry& entry,
                                        const model_file_reader& read) {
    const auto failed = [&entry](const core::error& e) {
        return core::fail(e.code, "models/" + entry.file + ": " + e.message);
    };
    const auto bytes = read(entry.file);
    if (!bytes)
        return failed(bytes.error());
    auto out = read_model_moves(*bytes, entry.scale);
    if (!out)
        return failed(out.error());
    if (out->motion) {
        give_marks(list, "", entry.file, *out->motion, *out);
        give_face(entry, *out);
        out->motion = with_shared_clips(out->motion, list, entry, read, *out);
    }
    give_actions(entry, *out);
    give_flight_moves(entry.moves, entry.name, *out);
    return out;
}

const mesh_entry* mesh_called(const mesh_list& list, std::string_view name) {
    // (The last of a name twice given, as a scene finds its mesh.)
    const auto named =
        std::ranges::find(list.entries.rbegin(), list.entries.rend(), name, &mesh_entry::name);
    if (named != list.entries.rend())
        return &*named;
    std::size_t number = 0;
    const auto* const end = name.data() + name.size();
    const auto read = std::from_chars(name.data(), end, number);
    return read.ec == std::errc{} && read.ptr == end && number < list.entries.size()
               ? &list.entries[number]
               : nullptr;
}

std::shared_ptr<const formats::model_catalog> stand_in_catalog(const mesh_list& list,
                                                               const std::string& name) {
    auto catalog = std::make_shared<formats::model_catalog>();
    catalog->name = name;
    for (const auto& entry : list.entries) {
        formats::model_lod lod;
        lod.limit = 0xFFFF;
        lod.body.radius = static_cast<std::uint16_t>(entry.radius);
        lod.body.part_count = 1;
        lod.body.lists.push_back(
            {}); // (one empty drawing list: the original's renderer draws nothing)
        catalog->objects.push_back({{std::move(lod)}});
    }
    return catalog;
}

} // namespace starspeed::games::supply
