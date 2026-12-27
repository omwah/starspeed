#include "studio/core/timeline_script.h"

#include "studio/core/ownership.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

namespace {

constexpr std::string_view table_start = "local timeline = ";
/// Tables inside each other, at the most.
constexpr int deepest = 32;

bool plain_key(std::string_view key) {
    constexpr std::array<std::string_view, 22> reserved{
        "and",      "break",  "do",   "else", "elseif", "end",  "false", "for",
        "function", "goto",   "if",   "in",   "local",  "nil",  "not",   "or",
        "repeat",   "return", "then", "true", "until",  "while"};
    if (key.empty() || std::isdigit(static_cast<unsigned char>(key[0])) ||
        std::ranges::find(reserved, key) != reserved.end())
        return false;
    return std::ranges::all_of(
        key, [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; });
}

std::string lua_quoted(std::string_view text) {
    std::string out = "\"";
    for (const char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (byte < 32 || byte == 127) {
            char coded[8];
            std::snprintf(coded, sizeof coded, "\\%03d", byte);
            out += coded;
        } else {
            out += c;
        }
    }
    return out + "\"";
}

/// The keys of a clip in the order they read best.
std::string key_of(const std::string& key) {
    return plain_key(key) ? key : "[" + lua_quoted(key) + "]";
}

class reader {
public:
    explicit reader(std::string_view text) : text_(text) {}

    core::result<json> value(int depth) {
        skip();
        if (depth > deepest || at_ >= text_.size())
            return wrong();
        const char c = text_[at_];
        if (c == '{')
            return table(depth);
        if (c == '"') {
            auto text = string();
            if (!text)
                return std::unexpected(text.error());
            return json(std::move(*text));
        }
        if (text_.substr(at_).starts_with("true")) {
            at_ += 4;
            return json(true);
        }
        if (text_.substr(at_).starts_with("false")) {
            at_ += 5;
            return json(false);
        }
        return number();
    }

private:
    std::string_view text_;
    std::size_t at_ = 0;

    std::unexpected<core::error> wrong() const {
        return core::fail(core::errc::bad_format,
                          "The studio cannot read the table of the timeline. It holds tables, "
                          "texts, numbers, true and false only.");
    }
    void skip() {
        while (at_ < text_.size() && std::isspace(static_cast<unsigned char>(text_[at_])))
            ++at_;
    }
    bool take(char c) {
        skip();
        if (at_ < text_.size() && text_[at_] == c) {
            ++at_;
            return true;
        }
        return false;
    }
    core::result<std::string> string() {
        std::string out;
        ++at_;
        while (at_ < text_.size() && text_[at_] != '"') {
            char c = text_[at_++];
            if (c == '\\' && at_ < text_.size()) {
                if (std::isdigit(static_cast<unsigned char>(text_[at_]))) {
                    int code = 0;
                    for (int k = 0; k < 3 && at_ < text_.size() &&
                                    std::isdigit(static_cast<unsigned char>(text_[at_]));
                         ++k)
                        code = code * 10 + (text_[at_++] - '0');
                    c = static_cast<char>(code);
                } else {
                    c = text_[at_++];
                }
            }
            out += c;
        }
        if (at_ >= text_.size())
            return wrong();
        ++at_;
        return out;
    }
    core::result<json> number() {
        const std::size_t from = at_;
        while (at_ < text_.size() && (std::isdigit(static_cast<unsigned char>(text_[at_])) ||
                                      text_[at_] == '-' || text_[at_] == '.'))
            ++at_;
        const std::string_view digits = text_.substr(from, at_ - from);
        const auto* const end = digits.data() + digits.size();
        if (digits.find('.') == std::string_view::npos) {
            std::int64_t whole = 0;
            const auto read = std::from_chars(digits.data(), end, whole);
            if (read.ec == std::errc() && read.ptr == end)
                return json(whole);
            return wrong();
        }
        const json read = json::parse(digits, nullptr, false);
        if (!read.is_number())
            return wrong();
        return read;
    }
    core::result<json> table(int depth) {
        ++at_;
        json list = json::array(), keyed = json::object();
        while (!take('}')) {
            skip();
            std::string key;
            const std::size_t from = at_;
            if (take('[')) {
                skip();
                if (at_ >= text_.size() || text_[at_] != '"')
                    return wrong();
                auto text = string();
                if (!text || !take(']') || !take('='))
                    return wrong();
                key = std::move(*text);
            } else {
                while (at_ < text_.size() &&
                       (std::isalnum(static_cast<unsigned char>(text_[at_])) || text_[at_] == '_'))
                    ++at_;
                const std::string_view word = text_.substr(from, at_ - from);
                if (!word.empty() && take('='))
                    key = std::string(word);
                else
                    at_ = from;
            }
            auto held = value(depth + 1);
            if (!held)
                return held;
            if (key.empty())
                list.push_back(std::move(*held));
            else
                keyed[key] = std::move(*held);
            if (!take(',')) {
                if (!take('}'))
                    return wrong();
                break;
            }
        }
        if (!keyed.empty() && !list.empty())
            return wrong();
        return keyed.empty() ? list : keyed;
    }
};

/// A list of clips, one to a line, indented by `indent`.
std::string clip_lines(const json& clips, const std::string& indent) {
    if (clips.empty())
        return "{}";
    std::string out = "{\n";
    for (const auto& clip : clips)
        out += indent + "  " + lua_value(clip) + ",\n";
    return out + indent + "}";
}

} // namespace

std::string lua_value(const json& value) {
    if (value.is_string())
        return lua_quoted(value.get_ref<const std::string&>());
    if (value.is_boolean())
        return value.get<bool>() ? "true" : "false";
    if (value.is_number_integer())
        return std::to_string(value.get<std::int64_t>());
    if (value.is_number())
        return value.dump();
    std::string out;
    if (value.is_array())
        for (const auto& one : value)
            out += (out.empty() ? "" : ", ") + lua_value(one);
    else if (value.is_object())
        for (const auto& [key, one] : value.items())
            out += (out.empty() ? "" : ", ") + key_of(key) + " = " + lua_value(one);
    return out.empty() ? "{}" : "{ " + out + " }";
}

core::result<json> parse_lua_value(std::string_view text) {
    return reader(text).value(0);
}

std::string timeline_script(const std::string& scene, const json& timeline) {
    std::string body = "-- A scene on a timeline: its movements, camera shots, sounds and music.\n";
    body += std::string(table_start) + "{\n";
    body += "  tempo = " + lua_value(timeline.at("tempo")) + ",\n";
    body += "  beats = " + lua_value(timeline.at("beats")) + ",\n";
    for (const char* key : {"made_by", "made_print", "walk_args"})
        if (timeline.contains(key))
            body += "  " + std::string(key) + " = " + lua_value(timeline.at(key)) + ",\n";
    body += "  clips = " + clip_lines(timeline.at("clips"), "  ") + ",\n";
    body += "  patterns = ";
    if (timeline.at("patterns").empty()) {
        body += "{},\n";
    } else {
        body += "{\n";
        for (const auto& [name, pattern] : timeline.at("patterns").items())
            body += "    " + key_of(name) + " = { beats = " + lua_value(pattern.at("beats")) +
                    ", clips = " + clip_lines(pattern.at("clips"), "    ") + " },\n";
        body += "  },\n";
    }
    body += "}\n\n"
            "local player = require(\"starspeed.timeline\")\n"
            "starspeed.scene3d(\"" +
            scene +
            "\", player.options(timeline), function(s, args)\n"
            "  player.play(s, timeline, args)\n"
            "end)\n";
    return owned_script(body);
}

std::optional<json> read_timeline_script(std::string_view script) {
    std::string plain(script);
    std::erase(plain, '\r');
    const auto at = plain.find(table_start);
    if (at == std::string::npos ||
        plain.find("require(\"starspeed.timeline\")") == std::string::npos)
        return std::nullopt;
    auto read = parse_lua_value(std::string_view(plain).substr(at + table_start.size()));
    if (!read || !read->is_object() || !read->contains("tempo") || !read->contains("beats"))
        return std::nullopt;
    json& out = *read;
    if (!out.contains("clips") || !out["clips"].is_array())
        out["clips"] = json::array();
    if (!out.contains("patterns") || !out["patterns"].is_object())
        out["patterns"] = json::object();
    for (auto& [name, pattern] : out["patterns"].items())
        if (!pattern.is_object() || !pattern.contains("beats") || !pattern.contains("clips") ||
            !pattern["clips"].is_array())
            return std::nullopt;
    // (An empty table reads as a list: the values of a clip are an object.)
    const auto keyed = [](json& clips) {
        for (auto& clip : clips)
            if (clip.is_object() && clip.contains("params") && clip["params"].empty())
                clip["params"] = json::object();
    };
    keyed(out["clips"]);
    for (auto& [name, pattern] : out["patterns"].items())
        keyed(pattern["clips"]);
    return std::move(out);
}

namespace {

/// The body and the text at `key` of every clip of the kind `kind`.
std::vector<std::pair<std::string, std::string>> clips_naming(const json& timeline,
                                                              const char* kind, const char* key) {
    std::vector<std::pair<std::string, std::string>> out;
    const auto text = [](const json& clip, const char* of) {
        return clip.contains(of) && clip[of].is_string() ? clip[of].get<std::string>()
                                                         : std::string();
    };
    const auto look = [&](const json& clips) {
        for (const auto& clip : clips)
            if (clip.is_object() && text(clip, "kind") == kind)
                out.emplace_back(text(clip, "body"), text(clip, key));
    };
    look(timeline["clips"]);
    for (const auto& [name, pattern] : timeline["patterns"].items())
        look(pattern["clips"]);
    return out;
}

} // namespace

std::vector<std::pair<std::string, std::string>> light_clips(const json& timeline) {
    return clips_naming(timeline, "light", "light");
}

std::vector<std::pair<std::string, std::string>> emitter_clips(const json& timeline) {
    return clips_naming(timeline, "particles", "emitter");
}

std::int64_t tick_of_beat(double beats, double tempo) {
    return static_cast<std::int64_t>(std::floor(beats * 4200 / tempo + 0.5));
}

bool same_beat(double a, double b) {
    return std::abs(a - b) < 1e-7;
}

bool is_shot(const nlohmann::ordered_json& clip) {
    const std::string kind = clip.value("kind", std::string());
    return kind == "camera" || kind == "cockpit" || kind == "camera_move";
}

bool played_with(const json& clip, const json& args) {
    if (!clip.contains("when"))
        return true;
    const json& when = clip["when"];
    const std::string arg = when.value("arg", std::string());
    const json value = args.is_object() && args.contains(arg) ? args[arg] : json();
    if (when.contains("is"))
        return value == when["is"];
    return value != when.value("is_not", json());
}

json scene_arguments(const json& timeline, const json& set, const json& given) {
    json out = json::object();
    const auto know = [&](const std::string& name, const json& value) {
        if (name.empty())
            return;
        json& values = out[name];
        if (values.is_null())
            values = json::array();
        if (value.is_null() || value.is_structured() ||
            std::ranges::find(values, value) != values.end())
            return;
        values.push_back(value);
        // (A flag has both its values.)
        if (value.is_boolean())
            values.push_back(!value.get<bool>());
    };
    const auto all_of = [&](const json& args) {
        if (args.is_object())
            for (const auto& [name, value] : args.items())
                know(name, value);
    };
    const auto clips_of = [&](const json& clips) {
        for (const auto& clip : clips) {
            if (clip.contains("when"))
                know(clip["when"].value("arg", std::string()),
                     clip["when"].contains("is") ? clip["when"]["is"]
                                                 : clip["when"].value("is_not", json()));
            if (clip.contains("values") && clip["values"].contains("compass") &&
                clip["values"]["compass"].is_object())
                know(clip["values"]["compass"].value("from_arg", std::string()), json());
        }
    };
    if (timeline.contains("walk_args"))
        for (const auto& args : timeline["walk_args"])
            all_of(args);
    if (timeline.contains("clips"))
        clips_of(timeline["clips"]);
    if (timeline.contains("patterns"))
        for (const auto& [name, pattern] : timeline["patterns"].items())
            clips_of(pattern["clips"]);
    if (set.is_object() && set.contains("system") && set["system"].is_object() &&
        set["system"].value("at", json()) == json("trigger"))
        know("system", json());
    all_of(given);
    return out;
}

namespace {

/// The first quarter of a beat after `beats`, and the last one before it.
double quarter_after(double beats) {
    return (std::floor(beats * 4 + 1e-6) + 1) / 4;
}
double quarter_before(double beats) {
    return (std::ceil(beats * 4 - 1e-6) - 1) / 4;
}

} // namespace

std::optional<cut_room> cut_of(const nlohmann::ordered_json& clips, std::int64_t id,
                               double length) {
    const nlohmann::ordered_json* shot = nullptr;
    for (const auto& clip : clips)
        if (clip.value("id", std::int64_t{0}) == id && is_shot(clip))
            shot = &clip;
    if (!shot)
        return std::nullopt;
    cut_room out{shot->value("at", 0.0), 0, 0};
    // (A movement that ends at the cut gives way with it; one that ends before it does not.)
    double least = -1, after = length;
    for (const auto& clip : clips) {
        if (!is_shot(clip))
            continue;
        const double at = clip.value("at", 0.0);
        const bool moving = clip.value("kind", std::string()) == "camera_move";
        const double end = at + (moving ? clip.value("beats", 0.0) : 0.0);
        if (same_beat(at, out.at)) {
            if (moving)
                after = std::min(after, end);
        } else if (at > out.at) {
            after = std::min(after, at);
        } else {
            const bool gap = moving && end < out.at && !same_beat(end, out.at);
            least = std::max(least, gap ? end : quarter_after(at));
        }
    }
    if (least < 0)
        return std::nullopt;
    out.least = least;
    out.most = quarter_before(after);
    return out;
}

} // namespace starspeed::studio
