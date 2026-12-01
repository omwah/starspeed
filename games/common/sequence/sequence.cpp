#include "games/common/sequence/sequence.h"

#include <algorithm>
#include <array>
#include <map>
#include <nlohmann/json.hpp>
#include <string>
#include <utility>

namespace starspeed::games::sequence {

namespace {

using nlohmann::json;

/// The longest a wait may be: about half an hour at 60 ticks a second.
constexpr int longest_wait = 100000;
/// The most steps a sequence may have.
constexpr std::size_t most_steps = 10000;

/// The key that says a step's kind, and the kind.
constexpr std::array<std::pair<std::string_view, step::kind>, 8> kinds{{
    {"label", step::kind::label},
    {"clear", step::kind::clear},
    {"picture", step::kind::picture},
    {"text", step::kind::text},
    {"sound", step::kind::sound},
    {"wait", step::kind::wait},
    {"input", step::kind::input},
    {"jump", step::kind::jump},
}};

/// Reads one step; false (with the reader told why) if it is wrong.
bool read_step(json_reader& in, const json& from, const std::string& where, step& out) {
    if (!from.is_object())
        return in.fail(where, "a step must be an object");
    int found = 0;
    for (const auto& [key, kind] : kinds)
        if (from.contains(key)) {
            out.what = kind;
            ++found;
        }
    if (found != 1)
        return in.fail(where, "a step must have one of 'label', 'clear', 'picture', 'text', "
                              "'sound', 'wait', 'input' or 'jump'");
    switch (out.what) {
    case step::kind::label:
        return in.keys(from, {"label"}, where) &&
               in.words(from, "label", out.name, where, true, true);
    case step::kind::clear:
        return in.keys(from, {"clear"}, where) &&
               in.number(from, "clear", 0, 255, out.number, where, true);
    case step::kind::picture:
        return in.keys(from, {"picture", "x", "y", "colours"}, where) &&
               in.words(from, "picture", out.name, where, true, true) &&
               in.number(from, "x", -4096, 4096, out.x, where) &&
               in.number(from, "y", -4096, 4096, out.y, where) &&
               in.flag(from, "colours", out.colours, where);
    case step::kind::text:
        out.number = 250; // (the toolkit's colour of text)
        return in.keys(from, {"text", "x", "y", "colour", "align"}, where) &&
               in.words(from, "text", out.name, where, true) &&
               in.number(from, "x", -4096, 4096, out.x, where) &&
               in.number(from, "y", -4096, 4096, out.y, where) &&
               in.number(from, "colour", 0, 255, out.number, where) &&
               in.alignment(from, "align", out.place, where);
    case step::kind::sound:
        return in.keys(from, {"sound"}, where) &&
               in.words(from, "sound", out.name, where, true, true);
    case step::kind::wait:
        return in.keys(from, {"wait"}, where) &&
               in.number(from, "wait", 0, longest_wait, out.number, where, true);
    case step::kind::input:
        return in.keys(from, {"input", "then"}, where) &&
               in.number(from, "input", 0, longest_wait, out.number, where, true) &&
               in.words(from, "then", out.then, where, false, true);
    case step::kind::jump:
        return in.keys(from, {"jump"}, where) &&
               in.words(from, "jump", out.name, where, true, true);
    }
    return false;
}

} // namespace

std::size_t sequence::label_at(std::string_view label) const {
    for (std::size_t i = 0; i < steps.size(); ++i)
        if (steps[i].what == step::kind::label && steps[i].name == label)
            return i;
    return steps.size();
}

std::vector<std::string> sequence::pictures() const {
    std::vector<std::string> names;
    for (const auto& s : steps)
        if (s.what == step::kind::picture && std::ranges::find(names, s.name) == names.end())
            names.push_back(s.name);
    return names;
}

core::result<sequence> read_sequence(std::string_view text, const std::string& file) {
    json_reader in(file);
    const auto parsed = json::parse(text.begin(), text.end(), nullptr, false);
    if (parsed.is_discarded())
        return core::fail(core::errc::invalid, file + ": is not JSON");
    sequence made;
    if (!in.keys(parsed, {"space", "shape", "steps"}, "") || !in.space(parsed, made.space, ""))
        return std::unexpected(in.error());
    const auto steps = parsed.find("steps");
    if (steps == parsed.end() || !steps->is_array() || steps->size() > most_steps)
        return core::fail(core::errc::invalid, file + ": 'steps' must be a list of at most " +
                                                   std::to_string(most_steps) + " steps");
    std::map<std::string, std::size_t, std::less<>> labels;
    for (std::size_t i = 0; i < steps->size(); ++i) {
        const auto where = "step " + std::to_string(i + 1);
        step s;
        if (!read_step(in, (*steps)[i], where, s))
            return std::unexpected(in.error());
        if (s.what == step::kind::label && !labels.emplace(s.name, i).second)
            return core::fail(core::errc::invalid,
                              file + ": " + where + ": there is already a label '" + s.name + "'");
        made.steps.push_back(std::move(s));
    }
    for (std::size_t i = 0; i < made.steps.size(); ++i) {
        const auto& s = made.steps[i];
        const std::string& to = s.what == step::kind::jump ? s.name : s.then;
        if (!to.empty() && !labels.contains(to))
            return core::fail(core::errc::invalid, file + ": step " + std::to_string(i + 1) +
                                                       ": there is no label '" + to + "'");
    }
    return made;
}

} // namespace starspeed::games::sequence
