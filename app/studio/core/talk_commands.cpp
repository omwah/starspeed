#include "studio/core/talk_commands.h"

#include "studio/core/commands.h"
#include "studio/core/talk.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::studio::talk {

namespace fs = std::filesystem;
using result = core::result<json>;

namespace {

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

enum class type { text, whole, object, list, any };

struct argument {
    std::string_view name;
    type kind;
    bool required;
    std::string_view what;
};

struct command {
    std::string_view name;
    bool changes;
    std::string_view what;
    std::vector<argument> takes;
    result (*run)(studio_session&, const std::string&, const json&);
};

std::string text_arg(const json& args, const char* key) {
    return args.contains(key) ? args[key].get<std::string>() : std::string();
}

core::result<conversation> loaded(studio_session& on, const json& args) {
    return load(on.pack, text_arg(args, "talk"));
}

/// Holds the two files of a change as one step, and says what it did.
result hold(studio_session& on, const std::string& command, const conversation& talk,
            core::result<edited> made) {
    if (!made)
        return std::unexpected(made.error());
    step change{command, on.author, {}};
    json changed = json::array();
    if (made->words != talk.words_text) {
        change.changes.push_back({talk.at.words_file, std::nullopt, std::move(made->words)});
        changed.push_back(talk.at.words_file);
    }
    if (made->graph != talk.graph_text) {
        change.changes.push_back({talk.at.graph_file, std::nullopt, std::move(made->graph)});
        changed.push_back(talk.at.graph_file);
    }
    if (!change.changes.empty())
        if (auto ok = on.pack.stage(std::move(change)); !ok)
            return std::unexpected(ok.error());
    json out = std::move(made->note);
    out["changed"] = changed;
    return out;
}

/// A command that changes a conversation: it is read, `edit` makes the new texts, and they are
/// held.
template <auto edit>
result changed(studio_session& on, const std::string& name, const json& args) {
    const auto talk = loaded(on, args);
    if (!talk)
        return std::unexpected(talk.error());
    return hold(on, name, *talk, edit(*talk, args));
}

core::result<std::size_t> answer_arg(const json& args) {
    const auto at = args["answer"].get<std::int64_t>();
    if (at < 0)
        return refuse("An answer is numbered from 0, as talk.show gives them.");
    return static_cast<std::size_t>(at);
}

result render(studio_session& on, const json& args) {
    const auto talk = loaded(on, args);
    if (!talk)
        return std::unexpected(talk.error());
    if (!on.draw_talk)
        return refuse("This starspeed-studio was built without its window, so it cannot draw a "
                      "conversation. Use talk.play to read it through.");
    picture_request what{talk->at, text_arg(args, "state"),
                         args.value("values", json::object()), args.value("caption", -1)};
    const std::string name = text_arg(args, "out");
    const fs::path out(std::u8string(name.begin(), name.end()));
    if (auto ok = may_draw(on.pack, out); !ok)
        return std::unexpected(ok.error());
    if (auto ok = on.draw_talk(on.pack, what, out); !ok)
        return std::unexpected(ok.error());
    return json{{"pictures", json::array({name})}};
}

const std::vector<command>& commands() {
    static const argument talk{"talk", type::text, true, "the conversation's name"};
    static const argument state{"state", type::text, true, "the state's name"};
    static const argument answer{"answer", type::whole, true,
                                 "the answer's number, as talk.show gives it"};
    static const argument values{"values", type::object, true,
                                 "the keys to set; null takes one away"};
    static const std::vector<command> all{
        {"talk.list", false, "the pack's conversations", {},
         [](studio_session& on, const std::string&, const json&) -> result {
             const auto found = list(on.pack);
             if (!found)
                 return std::unexpected(found.error());
             json out = json::array();
             for (const auto& one : *found) {
                 const auto talk = load(on.pack, one.name);
                 out.push_back({{"talk", one.name},
                                {"speaker", talk ? talk->speaker : one.name},
                                {"species", one.species},
                                {"graph_file", one.graph_file},
                                {"words_file", one.words_file}});
             }
             return json{{"talks", out}};
         }},
        {"talk.show", false, "a conversation: what each state says and offers", {talk},
         [](studio_session& on, const std::string&, const json& a) -> result {
             const auto found = loaded(on, a);
             if (!found)
                 return std::unexpected(found.error());
             return describe(*found);
         }},
        {"talk.check", false, "states never reached, dead ends, long words and the like", {talk},
         [](studio_session& on, const std::string&, const json& a) -> result {
             const auto found = loaded(on, a);
             if (!found)
                 return std::unexpected(found.error());
             return json{{"warnings", warnings(on.pack, *found)}};
         }},
        {"talk.play",
         false,
         "walks the conversation: what is said, what is offered and what is left out",
         {talk,
          {"state", type::text, false, "the state to play from (else as the talk opens)"},
          {"values", type::object, false, "variables set by hand, as {\"ebb.day\": 12}"},
          {"picks", type::list, false, "the offers taken in turn, by their pick numbers"}},
         [](studio_session& on, const std::string&, const json& a) -> result {
             const auto found = loaded(on, a);
             if (!found)
                 return std::unexpected(found.error());
             played_from how{text_arg(a, "state"), a.value("values", json::object()), {}};
             for (const auto& one : a.value("picks", json::array())) {
                 if (!one.is_number_integer())
                     return refuse("The picks are a list of whole numbers, for example [0,1].");
                 how.picks.push_back(one.get<int>());
             }
             return play(*found, how);
         }},
        {"talk.render",
         false,
         "a picture of a state as the game shows the talk",
         {talk,
          {"state", type::text, false, "the state (else as the talk opens)"},
          {"values", type::object, false, "variables set by hand"},
          {"caption", type::whole, false, "which caption, from 0 (else the last, with replies)"},
          {"out", type::text, true, "the .png file"}},
         [](studio_session& on, const std::string&, const json& a) { return render(on, a); }},
        {"talk.set_words", true, "changes what a state says",
         {talk, state, {"text", type::text, true, "the words; a new line breaks them by hand"}},
         changed<[](const conversation& c, const json& a) {
             return set_words(c, text_arg(a, "state"), text_arg(a, "text"));
         }>},
        {"talk.set_answer", true, "changes an answer: its text, where it leads, what it does",
         {talk, state, answer, values},
         changed<[](const conversation& c, const json& a) -> core::result<edited> {
             const auto at = answer_arg(a);
             if (!at)
                 return std::unexpected(at.error());
             return set_answer(c, text_arg(a, "state"), *at, a["values"]);
         }>},
        {"talk.add_answer", true, "adds an answer to a state",
         {talk, state, {"kind", type::text, false, "line (the default) or button"}, values},
         changed<[](const conversation& c, const json& a) {
             return add_answer(c, text_arg(a, "state"),
                               a.contains("kind") ? text_arg(a, "kind") : std::string("line"),
                               a["values"]);
         }>},
        {"talk.remove_answer", true, "takes an answer away", {talk, state, answer},
         changed<[](const conversation& c, const json& a) -> core::result<edited> {
             const auto at = answer_arg(a);
             if (!at)
                 return std::unexpected(at.error());
             return remove_answer(c, text_arg(a, "state"), *at);
         }>},
        {"talk.add_state", true, "adds a state that says something and goes on",
         {talk, state, {"text", type::text, true, "the words it says"},
          {"then", type::text, false, "where it goes on: a state, $previous or $end (the default)"}},
         changed<[](const conversation& c, const json& a) {
             return add_state(c, text_arg(a, "state"), text_arg(a, "text"), text_arg(a, "then"));
         }>},
        {"talk.remove_state", true, "takes away a state nothing leads to", {talk, state},
         changed<[](const conversation& c, const json& a) {
             return remove_state(c, text_arg(a, "state"));
         }>},
        {"talk.rename_state", true, "gives a state another name, everywhere it is used",
         {talk, state, {"to", type::text, true, "the new name"}},
         changed<[](const conversation& c, const json& a) {
             return rename_state(c, text_arg(a, "state"), text_arg(a, "to"));
         }>},
        {"talk.set_state", true,
         "changes remember, continue, on_enter, actions, end, node, switch or entry of a state",
         {talk, state, values},
         changed<[](const conversation& c, const json& a) {
             return set_state(c, text_arg(a, "state"), a["values"]);
         }>},
        {"talk.set_start", true, "sets the rules that choose the first state",
         {talk, {"rules", type::list, true, "[{\"when\": [...], \"state\": name}, ...]"}},
         changed<[](const conversation& c, const json& a) { return set_start(c, a["rules"]); }>},
        {"talk.place", true, "where the graph's boxes are drawn",
         {talk, {"boxes", type::object, true, "{\"state\": [x, y], ...}"}},
         changed<[](const conversation& c, const json& a) { return set_boxes(c, a["boxes"]); }>}};
    return all;
}

std::string_view type_words(type kind) {
    return kind == type::text     ? "text"
           : kind == type::whole  ? "whole number"
           : kind == type::object ? "object"
           : kind == type::list   ? "list"
                                  : "any";
}

bool is_of(const json& value, type kind) {
    return kind == type::text     ? value.is_string()
           : kind == type::whole  ? value.is_number_integer()
           : kind == type::object ? value.is_object()
           : kind == type::list   ? value.is_array()
                                  : true;
}

} // namespace

json command_list() {
    json out = json::array();
    for (const auto& c : commands()) {
        json takes = json::array();
        for (const auto& a : c.takes)
            takes.push_back({{"name", a.name},
                             {"type", type_words(a.kind)},
                             {"required", a.required},
                             {"what", a.what}});
        out.push_back(
            {{"command", c.name}, {"changes", c.changes}, {"what", c.what}, {"args", takes}});
    }
    return out;
}

result run_command(studio_session& on, const std::string& name, const json& args) {
    const auto& all = commands();
    const auto found = std::ranges::find_if(all, [&](const command& c) { return c.name == name; });
    if (found == all.end())
        return core::fail(core::errc::not_found, "There is no command named '" + name +
                                                     "'. The command describe lists the commands.");
    if (!args.is_object())
        return refuse("A command's arguments must be a JSON object, for example "
                      "{\"talk\": \"warden\"}.");
    // (A text that reads as a number or the like, typed on the command line, is still a text.)
    json given = args;
    for (auto& [key, value] : given.items()) {
        const auto takes =
            std::ranges::find_if(found->takes, [&](const argument& a) { return a.name == key; });
        if (takes == found->takes.end())
            return refuse("The command " + name + " takes no argument named '" + key +
                          "'. The command describe lists what each command takes.");
        if (takes->kind == type::text && !value.is_string() && !value.is_structured())
            value = value.dump();
        if (!is_of(value, takes->kind))
            return refuse("The argument '" + key + "' of " + name +
                          " must be of this kind: " + std::string(type_words(takes->kind)) +
                          ". The command describe lists what each command takes.");
    }
    for (const auto& a : found->takes)
        if (a.required && !given.contains(std::string(a.name)))
            return refuse("The command " + name + " needs the argument '" + std::string(a.name) +
                          "', which is " + std::string(a.what) + ".");
    return found->run(on, name, given);
}

} // namespace starspeed::studio::talk
