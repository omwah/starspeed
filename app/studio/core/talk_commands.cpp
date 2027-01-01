#include "studio/core/talk_commands.h"

#include "studio/core/command_table.h"
#include "studio/core/commands.h"
#include "studio/core/strings.h"
#include "studio/core/talk.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <optional>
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
    if (made->words != talk.words_text) {
        change.changes.push_back({talk.at.words_file, std::nullopt, std::move(made->words)});
    }
    if (made->graph != talk.graph_text) {
        change.changes.push_back({talk.at.graph_file, std::nullopt, std::move(made->graph)});
    }
    const auto held = hold_step(on, std::move(change));
    if (!held)
        return held;
    json out = std::move(made->note);
    out.update(*held);
    return out;
}

/// Holds files as one step, each as its whole new text, and says what it did.
result hold_files(studio_session& on, const std::string& command, std::vector<file_text> files,
                  json note) {
    step change{command, on.author, {}};
    for (auto& [file, text] : files)
        change.changes.push_back({std::move(file), std::nullopt, std::move(text)});
    const auto held = hold_step(on, std::move(change));
    if (!held)
        return held;
    note.update(*held);
    return note;
}

/// A command that changes a conversation: it is read, `edit` makes the new texts, and they are
/// held.
template <auto edit> result changed(studio_session& on, const std::string& name, const json& args) {
    const auto talk = loaded(on, args);
    if (!talk)
        return std::unexpected(talk.error());
    return hold(on, name, *talk, edit(*talk, args));
}

core::result<std::size_t> answer_arg(const json& args) {
    const auto at = args["answer"].get<std::int64_t>();
    if (at < 0)
        return refuse(tr("talk.answer_numbered_from_0_talk"));
    return static_cast<std::size_t>(at);
}

result render(studio_session& on, const json& args) {
    const auto talk = loaded(on, args);
    if (!talk)
        return std::unexpected(talk.error());
    if (!on.draw_talk)
        return refuse(tr("talk.starspeed_studio_built_without_window"));
    picture_request what{talk->at, text_arg(args, "state"), args.value("values", json::object()),
                         args.value("caption", -1)};
    const std::string name = text_arg(args, "out");
    const fs::path out(std::u8string(name.begin(), name.end()));
    if (auto ok = may_draw(on.pack, out); !ok)
        return std::unexpected(ok.error());
    if (auto ok = on.draw_talk(on.pack, what, out); !ok)
        return std::unexpected(ok.error());
    return json{{"pictures", json::array({name})}};
}

const std::vector<command>& commands() {
    static const argument talk{"talk", type::text, true, tr("talk.conversations_name")};
    static const argument state{"state", type::text, true, tr("talk.states_name")};
    static const argument answer{"answer", type::whole, true,
                                 tr("talk.answers_number_talk_show_gives")};
    static const argument values{"values", type::object, true, tr("talk.keys_set_null_takes_one")};
    static const std::vector<command> all{
        {"talk.list",
         false,
         tr("talk.packs_conversations"),
         {},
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
                                {"of", one.of},
                                {"graph_file", one.graph_file},
                                {"words_file", one.words_file}});
             }
             return json{{"talks", out}};
         }},
        {"talk.show",
         false,
         tr("talk.conversation_what_each_state_says"),
         {talk},
         [](studio_session& on, const std::string&, const json& a) -> result {
             const auto found = loaded(on, a);
             if (!found)
                 return std::unexpected(found.error());
             json out = describe(*found);
             // (Its entries in the index: a conversation may have several, one a cluster.)
             out["entries"] = entries_of(on.pack, found->at.name);
             out["look"] = look_of(on.pack, found->at.name);
             return out;
         }},
        {"talk.check",
         false,
         tr("talk.states_never_reached_dead_ends"),
         {talk},
         [](studio_session& on, const std::string&, const json& a) -> result {
             const auto found = loaded(on, a);
             if (!found)
                 return std::unexpected(found.error());
             return json{{"warnings", warnings(on.pack, *found)}};
         }},
        {"talk.play",
         false,
         tr("talk.walks_conversation_what_said_what"),
         {talk,
          {"state", type::text, false, tr("talk.state_play_from_else_talk")},
          {"values", type::object, false, tr("talk.variables_set_hand_ebb_day")},
          {"picks", type::list, false, tr("talk.offers_taken_turn_their_pick")}},
         [](studio_session& on, const std::string&, const json& a) -> result {
             const auto found = loaded(on, a);
             if (!found)
                 return std::unexpected(found.error());
             played_from how{text_arg(a, "state"), a.value("values", json::object()), {}};
             for (const auto& one : a.value("picks", json::array())) {
                 if (!one.is_number_integer())
                     return refuse(tr("talk.picks_list_whole_numbers_0"));
                 how.picks.push_back(one.get<int>());
             }
             return play(*found, how);
         }},
        {"talk.render",
         false,
         tr("talk.picture_state_game_shows_talk"),
         {talk,
          {"state", type::text, false, tr("talk.state_else_talk_opens")},
          {"values", type::object, false, tr("talk.variables_set_hand")},
          {"caption", type::whole, false, tr("talk.which_caption_from_0_else")},
          {"out", type::text, true, tr("talk.png_file")}},
         [](studio_session& on, const std::string&, const json& a) { return render(on, a); }},
        {"talk.create",
         true,
         tr("talk.makes_a_conversation"),
         {{"talk", type::text, true, tr("talk.new_talks_name")},
          {"text", type::text, true, tr("talk.first_words")},
          {"speaker", type::text, false, tr("talk.who_it_is_with")},
          {"values", type::object, false, tr("talk.entry_keys")}},
         [](studio_session& on, const std::string& name, const json& a) -> result {
             auto made = create(on.pack, text_arg(a, "talk"), text_arg(a, "speaker"),
                                text_arg(a, "text"), a.value("values", json::object()));
             if (!made)
                 return std::unexpected(made.error());
             return hold_files(on, name, std::move(*made), {{"talk", text_arg(a, "talk")}});
         }},
        {"talk.set_entry",
         true,
         tr("talk.changes_entry_in_list"),
         {talk, {"entry", type::whole, false, tr("talk.which_entry")}, values},
         [](studio_session& on, const std::string& name, const json& a) -> result {
             std::optional<std::size_t> place;
             if (a.contains("entry")) {
                 if (a["entry"].get<std::int64_t>() < 0)
                     return refuse(tr("talk.entry_from_0"));
                 place = a["entry"].get<std::size_t>();
             }
             auto made = set_entry(on.pack, text_arg(a, "talk"), place, a["values"]);
             if (!made)
                 return std::unexpected(made.error());
             return hold_files(on, name, {std::move(*made)}, json::object());
         }},
        {"talk.set_look",
         true,
         tr("talk.changes_how_it_looks"),
         {talk, values},
         [](studio_session& on, const std::string& name, const json& a) -> result {
             auto made = set_look(on.pack, text_arg(a, "talk"), a["values"]);
             if (!made)
                 return std::unexpected(made.error());
             const auto file = made->back().first;
             return hold_files(on, name, std::move(*made), {{"file", file}});
         }},
        {"talk.set_speaker",
         true,
         tr("talk.changes_who_it_is_with"),
         {talk, {"text", type::text, true, tr("talk.who_it_is_with")}},
         [](studio_session& on, const std::string& name, const json& a) -> result {
             auto made = set_speaker(on.pack, text_arg(a, "talk"), text_arg(a, "text"));
             if (!made)
                 return std::unexpected(made.error());
             return hold_files(on, name, {std::move(*made)}, json::object());
         }},
        {"talk.set_words",
         true,
         tr("talk.changes_what_state_says"),
         {talk, state, {"text", type::text, true, tr("talk.words_new_line_breaks_them")}},
         changed<[](const conversation& c, const json& a) {
             return set_words(c, text_arg(a, "state"), text_arg(a, "text"));
         }>},
        {"talk.set_answer",
         true,
         tr("talk.changes_answer_text_where_leads"),
         {talk, state, answer, values},
         changed<[](const conversation& c, const json& a) -> core::result<edited> {
             const auto at = answer_arg(a);
             if (!at)
                 return std::unexpected(at.error());
             return set_answer(c, text_arg(a, "state"), *at, a["values"]);
         }>},
        {"talk.add_answer",
         true,
         tr("talk.adds_answer_state"),
         {talk, state, {"kind", type::text, false, tr("talk.line_default_button")}, values},
         changed<[](const conversation& c, const json& a) {
             return add_answer(c, text_arg(a, "state"),
                               a.contains("kind") ? text_arg(a, "kind") : std::string("line"),
                               a["values"]);
         }>},
        {"talk.remove_answer",
         true,
         tr("talk.takes_answer_away"),
         {talk, state, answer},
         changed<[](const conversation& c, const json& a) -> core::result<edited> {
             const auto at = answer_arg(a);
             if (!at)
                 return std::unexpected(at.error());
             return remove_answer(c, text_arg(a, "state"), *at);
         }>},
        {"talk.add_state",
         true,
         tr("talk.adds_state_says_something_goes"),
         {talk,
          state,
          {"text", type::text, true, tr("talk.words_says")},
          {"then", type::text, false, tr("talk.where_goes_on_state_previous")}},
         changed<[](const conversation& c, const json& a) {
             return add_state(c, text_arg(a, "state"), text_arg(a, "text"), text_arg(a, "then"));
         }>},
        {"talk.remove_state",
         true,
         tr("talk.takes_away_state_nothing_leads"),
         {talk, state},
         changed<[](const conversation& c, const json& a) {
             return remove_state(c, text_arg(a, "state"));
         }>},
        {"talk.rename_state",
         true,
         tr("talk.gives_state_another_name_everywhere"),
         {talk, state, {"to", type::text, true, tr("talk.new_name_2")}},
         changed<[](const conversation& c, const json& a) {
             return rename_state(c, text_arg(a, "state"), text_arg(a, "to"));
         }>},
        {"talk.set_state",
         true,
         tr("talk.changes_remember_continue_on_enter"),
         {talk, state, values},
         changed<[](const conversation& c, const json& a) {
             return set_state(c, text_arg(a, "state"), a["values"]);
         }>},
        {"talk.set_start",
         true,
         tr("talk.sets_rules_choose_first_state"),
         {talk, {"rules", type::list, true, tr("talk.when_state_name")}},
         changed<[](const conversation& c, const json& a) { return set_start(c, a["rules"]); }>},
        {"talk.set_names",
         true,
         tr("talk.sets_inserts_speakers"),
         {talk, values},
         changed<[](const conversation& c, const json& a) { return set_names(c, a["values"]); }>},
        {"talk.place",
         true,
         tr("talk.where_graphs_boxes_drawn"),
         {talk, {"boxes", type::object, true, tr("talk.state_x_y")}},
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
        return core::fail(core::errc::not_found, tr("talk.there_no_command_named_command", {name}));
    if (!args.is_object())
        return refuse(tr("talk.commands_arguments_must_json_object"));
    // (A text that reads as a number or the like, typed on the command line, is still a text.)
    json given = args;
    for (auto& [key, value] : given.items()) {
        const auto takes =
            std::ranges::find_if(found->takes, [&](const argument& a) { return a.name == key; });
        if (takes == found->takes.end())
            return refuse(tr("talk.command_takes_no_argument_named", {name, key}));
        if (takes->kind == type::text && !value.is_string() && !value.is_structured())
            value = value.dump();
        if (!is_of(value, takes->kind))
            return refuse(tr("talk.argument_must_kind_command_describe",
                             {key, name, std::string(type_words(takes->kind))}));
    }
    for (const auto& a : found->takes)
        if (a.required && !given.contains(std::string(a.name)))
            return refuse(tr("talk.command_needs_argument_which",
                             {name, std::string(a.name), std::string(a.what)}));
    return found->run(on, name, given);
}

} // namespace starspeed::studio::talk
