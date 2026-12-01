#include "audio/cue_map.h"

#include <algorithm>
#include <charconv>
#include <initializer_list>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <utility>

namespace starspeed::audio {

namespace {

using nlohmann::json;

/// Throws unless `entry` is an object with no field but these.
void only(const json& entry, const std::string& what,
          std::initializer_list<std::string_view> fields) {
    if (!entry.is_object())
        throw std::runtime_error(what + " must be an object");
    for (const auto& [key, value] : entry.items())
        if (std::find(fields.begin(), fields.end(), key) == fields.end())
            throw std::runtime_error(what + ": the field \"" + key + "\" is not read");
}

/// `<class>.<area>.<what>`, or `<class>.<what>`: at least two parts of lower-case letters, digits
/// and `_`.
cue_class class_of(const std::string& name) {
    const auto dot = name.find('.');
    const bool parts =
        dot != std::string::npos && name.back() != '.' && name.find("..") == std::string::npos &&
        std::all_of(name.begin(), name.end(), [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.';
        });
    const auto first = std::string_view(name).substr(0, parts ? dot : 0);
    if (first == "music")
        return cue_class::music;
    if (first == "effect")
        return cue_class::effect;
    if (first == "control")
        return cue_class::control;
    throw std::runtime_error("\"" + name +
                             "\" is no cue's name: it must be music, effect or control, a dot, "
                             "and lower-case words");
}

cue read_cue(const std::string& name, const json& entry) {
    cue c;
    c.name = name;
    c.kind = class_of(name);
    only(entry, name, {"class", "sources"});
    if (entry.contains("class")) {
        const auto& given = entry.at("class");
        if (given == "music")
            c.kind = cue_class::music;
        else if (given == "effect")
            c.kind = cue_class::effect;
        else if (given == "control")
            c.kind = cue_class::control;
        else
            throw std::runtime_error(name + ": there is no such class");
    }
    if (!entry.contains("sources") || !entry.at("sources").is_array() ||
        entry.at("sources").size() != 1)
        throw std::runtime_error(name + " needs \"sources\", a list of one source");
    const auto& source = entry.at("sources").front();
    only(source, name, {"driver", "effect", "argument"});
    if (!source.contains("driver") || source.at("driver") != "any")
        throw std::runtime_error(name + ": the source's \"driver\" must be \"any\"");
    const auto number = [&](const char* field, int otherwise) {
        if (!source.contains(field))
            return otherwise;
        const auto& value = source.at(field);
        if (!value.is_number_integer() || value.get<long long>() < 0 ||
            value.get<long long>() > 255)
            throw std::runtime_error(name + ": \"" + field + "\" must be a number from 0 to 255");
        return value.get<int>();
    };
    if (!source.contains("effect"))
        throw std::runtime_error(name + ": the source needs an \"effect\"");
    c.effect = number("effect", 0);
    c.argument = number("argument", 0);
    return c;
}

} // namespace

core::result<cue_map> cue_map::parse(std::string_view json_text) {
    try {
        const json parsed = json::parse(json_text);
        only(parsed, "the file", {"cues", "numbers"});
        cue_map out;
        if (!parsed.contains("cues") || !parsed.at("cues").is_object())
            throw std::runtime_error("the file needs \"cues\", an object");
        for (const auto& [name, entry] : parsed.at("cues").items())
            out.cues_.emplace(name, read_cue(name, entry));
        if (parsed.contains("numbers")) {
            if (!parsed.at("numbers").is_object())
                throw std::runtime_error("\"numbers\" must be an object");
            for (const auto& [key, value] : parsed.at("numbers").items()) {
                int n = -1;
                const auto [end, error] = std::from_chars(key.data(), key.data() + key.size(), n);
                if (error != std::errc{} || end != key.data() + key.size() || n < 0 || n > 255)
                    throw std::runtime_error("\"" + key + "\" is no effect number");
                if (!value.is_string() || !out.find(value.get<std::string>()))
                    throw std::runtime_error("number " + key + " names no cue");
                out.numbers_[n] = value.get<std::string>();
            }
        }
        return out;
    } catch (const std::exception& e) {
        return core::fail(core::errc::invalid, e.what());
    }
}

const cue* cue_map::find(std::string_view name) const {
    const auto at = cues_.find(name);
    return at == cues_.end() ? nullptr : &at->second;
}

const cue* cue_map::by_number(int effect) const {
    const auto at = numbers_.find(effect);
    return at == numbers_.end() ? nullptr : find(at->second);
}

std::vector<std::string> cue_map::names() const {
    std::vector<std::string> out;
    for (const auto& [name, c] : cues_)
        out.push_back(name);
    return out;
}

void cue_player::play(std::string_view name) {
    if (const auto* c = map_.find(name))
        send(*c);
    else if (unknown_.insert(std::string(name)).second && report_)
        report_(name);
}

void cue_player::play_number(int effect) {
    if (const auto* c = map_.by_number(effect))
        send(*c);
    else
        driver_.play(effect);
}

} // namespace starspeed::audio
