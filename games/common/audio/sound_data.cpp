#include "games/common/audio/sound_data.h"

#include "games/common/audio/embedded_sound.h"

#include <nlohmann/json.hpp>

namespace starspeed::games::sound_data {

namespace {
using json = nlohmann::json;
using K = audio::script_op::kind;

constexpr const char* kind_names[] = {"reset", "silence_all", "tune", "start", "stop_if_playing", "voice_byte", "jump",
                                      "laser", "laser_if_idle", "sweep", "end_sweep", "variant", "schedule", "closing",
                                      "rebase", "patch", "if_variant"};

json op_to_json(const audio::script_op& o) {
    json j = json::object();
    j["op"] = kind_names[static_cast<int>(o.what)];
    auto put = [&](const char* key, int v) { if (v != 0) j[key] = v; };
    put("voice", o.voice); put("field", o.field); put("a", o.a); put("seq", o.seq); put("loop", o.loop); put("value", o.value);
    if (o.require_playing) j["require_playing"] = true;
    if (o.loop_from_tick) j["loop_from_tick"] = true;
    if (o.only_if_idle) j["only_if_idle"] = true;
    if (!o.then.empty()) { j["then"] = json::array(); for (const auto& x : o.then) j["then"].push_back(op_to_json(x)); }
    if (!o.otherwise.empty()) { j["otherwise"] = json::array(); for (const auto& x : o.otherwise) j["otherwise"].push_back(op_to_json(x)); }
    return j;
}

json script_to_json(const audio::script& s) {
    json j = json::array();
    for (const auto& o : s) j.push_back(op_to_json(o));
    return j;
}

bool op_from_json(const json& j, audio::script_op& o, std::string& why) {
    if (!j.is_object() || !j.contains("op") || !j["op"].is_string()) { why = "an op has no name"; return false; }
    const std::string name = j["op"];
    int found = -1;
    for (int i = 0; i < static_cast<int>(std::size(kind_names)); ++i)
        if (name == kind_names[i]) found = i;
    if (found < 0) { why = "unknown op '" + name + "'"; return false; }
    o.what = static_cast<K>(found);
    auto get = [&](const char* key) { return j.value(key, 0); };
    o.voice = get("voice"); o.field = get("field"); o.a = get("a"); o.seq = get("seq"); o.loop = get("loop"); o.value = get("value");
    o.require_playing = j.value("require_playing", false);
    o.loop_from_tick = j.value("loop_from_tick", false);
    o.only_if_idle = j.value("only_if_idle", false);
    for (const char* key : {"then", "otherwise"}) {
        if (!j.contains(key)) continue;
        auto& into = std::string(key) == "then" ? o.then : o.otherwise;
        for (const auto& x : j[key]) {
            audio::script_op inner;
            if (!op_from_json(x, inner, why)) return false;
            into.push_back(std::move(inner));
        }
    }
    return true;
}

bool script_from_json(const json& j, audio::script& s, std::string& why) {
    if (!j.is_array()) { why = "a script is not a list"; return false; }
    for (const auto& x : j) {
        audio::script_op o;
        if (!op_from_json(x, o, why)) return false;
        s.push_back(std::move(o));
    }
    return true;
}

const char* layout_keys[] = {"data_paragraph", "instruments", "channel_operators", "operator_registers", "note_frequencies",
                             "level_registers", "rhythm_flags", "random_seed", "vibrato_seed", "sweep_frequency", "silence"};

std::uint16_t* layout_field(audio::sequencer_layout& l, int i) {
    std::uint16_t* f[] = {&l.data_paragraph, &l.instruments, &l.channel_operators, &l.operator_registers, &l.note_frequencies,
                          &l.level_registers, &l.rhythm_flags, &l.random_seed, &l.vibrato_seed, &l.sweep_frequency, &l.silence};
    return f[i];
}
} // namespace

core::result<description> parse(std::string_view text) {
    json doc = json::parse(text, nullptr, false);
    if (doc.is_discarded() || !doc.is_object()) return core::fail(core::errc::bad_format, "sound data is not JSON");
    description d;
    if (!doc.contains("layout") || !doc["layout"].is_object()) return core::fail(core::errc::bad_format, "sound data has no layout");
    for (int i = 0; i < static_cast<int>(std::size(layout_keys)); ++i) {
        if (!doc["layout"].contains(layout_keys[i])) return core::fail(core::errc::bad_format, std::string("layout lacks ") + layout_keys[i]);
        *layout_field(d.layout, i) = static_cast<std::uint16_t>(doc["layout"][layout_keys[i]].get<int>());
    }
    for (const char* key : {"effects", "callbacks"}) {
        if (!doc.contains(key) || !doc[key].is_array()) return core::fail(core::errc::bad_format, std::string("sound data lacks ") + key);
        auto& into = std::string(key) == "effects" ? d.scripts.effects : d.scripts.callbacks;
        for (const auto& s : doc[key]) {
            audio::script script;
            std::string why;
            if (!script_from_json(s, script, why)) return core::fail(core::errc::bad_format, why);
            into.push_back(std::move(script));
        }
    }
    d.layout.effects = static_cast<int>(d.scripts.effects.size());
    return d;
}

const description& shipped(std::string_view game) {
    static const description lightspeed = parse(embedded("lightspeed")).value_or(description{});
    static const description hyperspeed = parse(embedded("hyperspeed")).value_or(description{});
    static const description none;
    return game == "lightspeed" ? lightspeed : game == "hyperspeed" ? hyperspeed : none;
}

core::result<description> for_game(const vfs::vfs& files, std::string_view game) {
    if (files.exists("sound.json")) {
        auto bytes = files.read("sound.json");
        if (!bytes)
            return std::unexpected(bytes.error());
        auto parsed = parse(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()));
        if (!parsed)
            return core::fail(parsed.error().code, "sound.json: " + parsed.error().message);
        return parsed;
    }
    return shipped(game);
}

std::string write(const description& d) {
    description copy = d;
    std::string out = "{\n \"layout\": {";
    for (int i = 0; i < static_cast<int>(std::size(layout_keys)); ++i)
        out += std::string(i ? ", " : "") + "\"" + layout_keys[i] + "\": " + std::to_string(*layout_field(copy.layout, i));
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
