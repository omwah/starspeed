#include "games/dos16/audio/sound_data.h"

#include "core/words.h"

#include <nlohmann/json.hpp>

namespace starspeed::games::sound_data {

namespace {
using json = nlohmann::json;
using K = audio::script_op::kind;

constexpr const char* kind_names[] = {
    "reset",      "silence_all", "tune",     "start",         "stop_if_playing",
    "voice_byte", "jump",        "laser",    "laser_if_idle", "sweep",
    "end_sweep",  "variant",     "schedule", "closing",       "rebase",
    "patch",      "if_variant",  "drone",    "drone_off",     "if_drone_idle"};

json op_to_json(const audio::script_op& o) {
    json j = json::object();
    j["op"] = kind_names[static_cast<int>(o.what)];
    auto put = [&](const char* key, int v) {
        if (v != 0)
            j[key] = v;
    };
    put("voice", o.voice);
    put("field", o.field);
    put("a", o.a);
    put("seq", o.seq);
    put("loop", o.loop);
    put("value", o.value);
    if (o.require_playing)
        j["require_playing"] = true;
    if (o.loop_from_tick)
        j["loop_from_tick"] = true;
    if (o.only_if_idle)
        j["only_if_idle"] = true;
    if (!o.then.empty()) {
        j["then"] = json::array();
        for (const auto& x : o.then)
            j["then"].push_back(op_to_json(x));
    }
    if (!o.otherwise.empty()) {
        j["otherwise"] = json::array();
        for (const auto& x : o.otherwise)
            j["otherwise"].push_back(op_to_json(x));
    }
    return j;
}

json script_to_json(const audio::script& s) {
    json j = json::array();
    for (const auto& o : s)
        j.push_back(op_to_json(o));
    return j;
}

bool op_from_json(const json& j, audio::script_op& o, std::string& why) {
    if (!j.is_object() || !j.contains("op") || !j["op"].is_string()) {
        why = core::tr("sound_data.op_has_no_name");
        return false;
    }
    const std::string name = j["op"];
    int found = -1;
    for (int i = 0; i < static_cast<int>(std::size(kind_names)); ++i)
        if (name == kind_names[i])
            found = i;
    if (found < 0) {
        why = core::tr("sound_data.unknown_op", {name});
        return false;
    }
    o.what = static_cast<K>(found);
    auto get = [&](const char* key) { return j.value(key, 0); };
    o.voice = get("voice");
    o.field = get("field");
    o.a = get("a");
    o.seq = get("seq");
    o.loop = get("loop");
    o.value = get("value");
    o.require_playing = j.value("require_playing", false);
    o.loop_from_tick = j.value("loop_from_tick", false);
    o.only_if_idle = j.value("only_if_idle", false);
    for (const char* key : {"then", "otherwise"}) {
        if (!j.contains(key))
            continue;
        auto& into = std::string(key) == "then" ? o.then : o.otherwise;
        for (const auto& x : j[key]) {
            audio::script_op inner;
            if (!op_from_json(x, inner, why))
                return false;
            into.push_back(std::move(inner));
        }
    }
    return true;
}

bool script_from_json(const json& j, audio::script& s, std::string& why) {
    if (!j.is_array()) {
        why = core::tr("sound_data.script_not_list");
        return false;
    }
    for (const auto& x : j) {
        audio::script_op o;
        if (!op_from_json(x, o, why))
            return false;
        s.push_back(std::move(o));
    }
    return true;
}

bool scripts_from_json(const json& doc, audio::sound_scripts& scripts, std::string& why) {
    for (const char* key : {"effects", "callbacks"}) {
        if (!doc.contains(key) || !doc[key].is_array()) {
            why = core::tr("sound_data.sound_data_lacks", {key});
            return false;
        }
        auto& into = std::string(key) == "effects" ? scripts.effects : scripts.callbacks;
        for (const auto& s : doc[key]) {
            audio::script script;
            if (!script_from_json(s, script, why))
                return false;
            into.push_back(std::move(script));
        }
    }
    return true;
}

/// A script's place in a list, from a key of an object of changes.
bool place_of(const std::string& key, std::size_t count, std::size_t& at) {
    if (key.empty() || key.size() > 5 || (key.size() > 1 && key.front() == '0') ||
        key.find_first_not_of("0123456789") != std::string::npos)
        return false;
    at = static_cast<std::size_t>(std::stoul(key));
    return at < count;
}

/// A file without a layout: only the effects and callbacks it changes, each by its number.
bool apply_changes(const json& doc, audio::sound_scripts& scripts, std::string& why) {
    std::size_t changed = 0;
    for (const auto& [key, value] : doc.items()) {
        if (key != "effects" && key != "callbacks") {
            why = core::tr("sound_data.file_without_layout_gives_only", {key});
            return false;
        }
        if (!value.is_object()) {
            why = core::tr("sound_data.without_layout_must_object_changes", {key});
            return false;
        }
        auto& into = key == "effects" ? scripts.effects : scripts.callbacks;
        for (const auto& [number, script_json] : value.items()) {
            std::size_t at = 0;
            if (!place_of(number, into.size(), at)) {
                why = core::tr("sound_data.games_have_no_number", {key, number});
                return false;
            }
            audio::script script;
            if (!script_from_json(script_json, script, why))
                return false;
            into[at] = std::move(script);
            ++changed;
        }
    }
    if (changed == 0)
        why = core::tr("sound_data.file_changes_nothing");
    return changed != 0;
}

/// A game's description with each layer's `name` read over it, lowest first: a whole description
/// replaces what is beneath it, and a file of changes alters it.
template <class D>
core::result<D> layered(const vfs::vfs& files, const char* name, const D& shipped,
                        core::result<D> (*parse_it)(std::string_view)) {
    const auto layers = files.read_layers(name);
    if (!layers)
        return std::unexpected(layers.error());
    D now = shipped;
    for (const auto& layer : *layers) {
        const std::string_view text(reinterpret_cast<const char*>(layer.data.data()),
                                    layer.data.size());
        const std::string from = std::string(name) + " of " + layer.origin + ": ";
        const json doc = json::parse(text, nullptr, false);
        if (!doc.is_discarded() && doc.is_object() && !doc.contains("layout")) {
            std::string why;
            try {
                if (!apply_changes(doc, now.scripts, why))
                    return core::fail(core::errc::bad_format, from + why);
            } catch (const json::exception& e) {
                return core::fail(core::errc::bad_format, from + e.what());
            }
            continue;
        }
        auto parsed = parse_it(text);
        if (!parsed)
            return core::fail(parsed.error().code, from + parsed.error().message);
        now = std::move(*parsed);
    }
    return now;
}

const char* layout_keys[] = {"data_paragraph",     "instruments",      "channel_operators",
                             "operator_registers", "note_frequencies", "level_registers",
                             "rhythm_flags",       "random_seed",      "vibrato_seed",
                             "sweep_frequency",    "silence"};

std::uint16_t* layout_field(audio::sequencer_layout& l, int i) {
    std::uint16_t* f[] = {&l.data_paragraph,     &l.instruments,      &l.channel_operators,
                          &l.operator_registers, &l.note_frequencies, &l.level_registers,
                          &l.rhythm_flags,       &l.random_seed,      &l.vibrato_seed,
                          &l.sweep_frequency,    &l.silence};
    return f[i];
}
} // namespace

core::result<description> parse(std::string_view text) try {
    json doc = json::parse(text, nullptr, false);
    if (doc.is_discarded() || !doc.is_object())
        return core::fail(core::errc::bad_format, core::tr("sound_data.sound_data_not_json"));
    description d;
    if (!doc.contains("layout") || !doc["layout"].is_object())
        return core::fail(core::errc::bad_format, core::tr("sound_data.sound_data_has_no_layout"));
    for (int i = 0; i < static_cast<int>(std::size(layout_keys)); ++i) {
        if (!doc["layout"].contains(layout_keys[i]))
            return core::fail(core::errc::bad_format,
                              core::tr("sound_data.layout_lacks", {layout_keys[i]}));
        *layout_field(d.layout, i) =
            static_cast<std::uint16_t>(doc["layout"][layout_keys[i]].get<int>());
    }
    std::string why;
    if (!scripts_from_json(doc, d.scripts, why))
        return core::fail(core::errc::bad_format, why);
    d.layout.effects = static_cast<int>(d.scripts.effects.size());
    return d;
} catch (const json::exception& e) { // (a value of the wrong kind)
    return core::fail(core::errc::bad_format, e.what());
}

core::result<description> for_game(const vfs::vfs& files, const description& shipped) {
    return layered<description>(files, "sound.json", shipped, parse);
}

core::result<mt32_description> parse_mt32(std::string_view text) try {
    const json doc = json::parse(text, nullptr, false);
    if (doc.is_discarded() || !doc.is_object() || !doc.contains("layout") ||
        !doc["layout"].is_object())
        return core::fail(core::errc::bad_format, core::tr("sound_data.mt_32_sound_data_not"));
    const json& l = doc["layout"];
    mt32_description d;
    const std::pair<const char*, std::uint16_t*> words[] = {
        {"data_paragraph", &d.layout.data_paragraph},
        {"random_seed", &d.layout.random_seed},
        {"sysex_header", &d.layout.sysex_header},
        {"sysex_messages", &d.layout.sysex_messages},
        {"silence", &d.layout.silence}};
    for (const auto& [key, into] : words) {
        if (!l.contains(key) || !l[key].is_number_integer())
            return core::fail(core::errc::bad_format, core::tr("sound_data.layout_lacks", {key}));
        *into = static_cast<std::uint16_t>(l[key].get<int>());
    }
    const std::pair<const char*, bool*> flags[] = {
        {"releases_before_note", &d.layout.releases_before_note},
        {"keeps_held_chord_notes", &d.layout.keeps_held_chord_notes},
        {"centres_pan_at_sweep_end", &d.layout.centres_pan_at_sweep_end},
        {"silences_after_upload", &d.layout.silences_after_upload}};
    for (const auto& [key, into] : flags) {
        if (!l.contains(key) || !l[key].is_boolean())
            return core::fail(core::errc::bad_format, core::tr("sound_data.layout_lacks", {key}));
        *into = l[key].get<bool>();
    }
    if (!l.contains("first_tune") || !l["first_tune"].is_number_integer())
        return core::fail(core::errc::bad_format, core::tr("sound_data.layout_lacks_first_tune"));
    d.layout.first_tune = l["first_tune"].get<int>();
    if (!l.contains("channels") || !l["channels"].is_array() || l["channels"].empty() ||
        l["channels"].size() > 16)
        return core::fail(core::errc::bad_format,
                          core::tr("sound_data.layout_lacks_voices_channels"));
    for (const auto& c : l["channels"]) {
        if (!c.is_number_integer() || c.get<int>() < 0 || c.get<int>() > 15)
            return core::fail(core::errc::bad_format, core::tr("sound_data.channel_not_one_0_15"));
        d.layout.channels.push_back(c.get<int>());
    }
    std::string why;
    if (!scripts_from_json(doc, d.scripts, why))
        return core::fail(core::errc::bad_format, why);
    d.layout.effects = static_cast<int>(d.scripts.effects.size());
    return d;
} catch (const json::exception& e) {
    return core::fail(core::errc::bad_format, e.what());
}

core::result<mt32_description> mt32_for_game(const vfs::vfs& files,
                                             const mt32_description& shipped) {
    return layered<mt32_description>(files, "mt32.json", shipped, parse_mt32);
}

std::string write(const description& d) {
    description copy = d;
    std::string out = "{\n \"layout\": {";
    for (int i = 0; i < static_cast<int>(std::size(layout_keys)); ++i)
        out += std::string(i ? ", " : "") + "\"" + layout_keys[i] +
               "\": " + std::to_string(*layout_field(copy.layout, i));
    out += "},\n";
    for (const char* key : {"effects", "callbacks"}) {
        const auto& list = std::string(key) == "effects" ? d.scripts.effects : d.scripts.callbacks;
        out += std::string(" \"") + key + "\": [\n";
        for (std::size_t i = 0; i < list.size(); ++i)
            out += "  " + script_to_json(list[i]).dump() + (i + 1 < list.size() ? ",\n" : "\n");
        out += std::string(" ]") + (std::string(key) == "effects" ? ",\n" : "\n");
    }
    return out + "}\n";
}

} // namespace starspeed::games::sound_data
