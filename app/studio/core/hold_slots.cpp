#include "studio/core/hold_slots.h"

#include "studio/core/json_edit.h"
#include "studio/core/made_files.h"

#include <nlohmann/json.hpp>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

namespace {

constexpr const char* slots_at = "keepsakes/slots";

/// The most entries the game reads.
constexpr std::size_t most_slots = 16;

} // namespace

core::result<hold_slots> hold_slots_of(const project& pack, const held_game& game,
                                       const std::string& id) {
    hold_slots out;
    const auto text = game.texts->find(engine_room_file);
    if (text == game.texts->end())
        return out;
    const auto slots = json_at(text->second, slots_at);
    if (!slots || !slots->is_array())
        return out;
    out.there = true;
    out.full = slots->size() >= most_slots;
    int at = 0;
    for (const auto& one : *slots) {
        if (one.is_object() && one.value("item", std::string()) == id) {
            out.entry = at;
            out.pictured = one.value("picture", -1) >= 0;
        }
        ++at;
    }
    const auto makers = makers_of(pack);
    if (!makers)
        return std::unexpected(makers.error());
    for (const auto& one : *makers)
        if (!one.hold_slots && !tool_that_writes({one}, engine_room_file, {}).empty())
            out.tool = one.run;
    return out;
}

bool only_hold_slots_differ(std::string_view before, std::string_view after) {
    auto was = parse_json(before), is = parse_json(after);
    if (!was || !is)
        return false;
    const json::json_pointer at("/keepsakes/slots");
    for (auto* const doc : {&*was, &*is})
        if (doc->contains(at) && doc->at(at).is_array())
            doc->at(at) = json::array();
    return *was == *is;
}

std::string hold_slot_words(const std::string& name, const std::string& line) {
    if (name.empty() || !line.starts_with(name + ": "))
        return line;
    auto out = line.substr(name.size() + 2);
    if (!out.empty() && out[0] >= 'a' && out[0] <= 'z')
        out[0] = static_cast<char>(out[0] - 'a' + 'A');
    return out;
}

core::result<void> add_hold_slot(data_edit& edit, const std::string& id, const std::string& name,
                                 const std::string& line) {
    json made{{"item", id}, {"glyph", "plain"}, {"name", name}};
    if (!line.empty())
        made["about"] = hold_slot_words(name, line);
    made["count"] = true;
    return edit.append_alike(engine_room_file, slots_at, made);
}

core::result<void> change_hold_slot(data_edit& edit, int entry, const std::string& old_name,
                                    const std::string& old_line, const std::string& name,
                                    const std::string& line) {
    const auto at = std::string(slots_at) + "/" + std::to_string(entry);
    core::result<void> ok;
    if (edit.value(engine_room_file, at + "/name") == old_name)
        ok = edit.set(engine_room_file, at + "/name", name);
    if (ok && !old_line.empty() &&
        edit.value(engine_room_file, at + "/about") == hold_slot_words(old_name, old_line))
        ok = edit.set(engine_room_file, at + "/about", hold_slot_words(name, line));
    return ok;
}

core::result<void> remove_hold_slot(data_edit& edit, int entry) {
    return edit.remove(engine_room_file, std::string(slots_at) + "/" + std::to_string(entry));
}

std::string with_part_name(const std::string& words, const std::string& old_name,
                           const std::string& name) {
    if (old_name.empty() || name.empty())
        return words;
    const auto capital = [](char c) {
        return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
    };
    const auto small = [](char c) {
        return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    };
    const auto letter = [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
    };
    std::string out;
    for (std::size_t i = 0; i < words.size();) {
        const auto end = i + old_name.size();
        if (end > words.size() || small(words[i]) != small(old_name[0]) ||
            words.compare(i + 1, old_name.size() - 1, old_name, 1) != 0 ||
            (i > 0 && letter(words[i - 1])) || (end < words.size() && letter(words[end]))) {
            out += words[i++];
            continue;
        }
        const bool vowel = std::string_view("AEIOU").find(capital(name[0])) != std::string::npos;
        for (const std::string_view article : {"a ", "an "})
            if (out.ends_with(article) &&
                (out.size() == article.size() || !letter(out[out.size() - article.size() - 1]))) {
                out.erase(out.size() - article.size() + 1);
                out += vowel ? "n " : " ";
                break;
            }
        out += words[i] == small(words[i]) ? small(name[0]) : capital(name[0]);
        out += name.substr(1);
        i = end;
    }
    return out;
}

core::result<void> change_socket_words(data_edit& edit, const project& pack, const held_game& game,
                                       const std::string& old_name, const std::string& name) {
    const auto text = game.texts->find(engine_room_file);
    if (text == game.texts->end())
        return {};
    const auto makers = makers_of(pack);
    if (!makers)
        return std::unexpected(makers.error());
    for (const auto& one : *makers)
        if (!one.socket_words && !tool_that_writes({one}, engine_room_file, {}).empty())
            return {};
    const auto board = json_at(text->second, "board");
    if (!board || !board->is_array())
        return {};
    std::size_t number = 0;
    for (const auto& one : *board) {
        const auto at = "board/" + std::to_string(number++) + "/empty_about";
        if (!one.is_object() || !one.contains("empty_about") || !one["empty_about"].is_string())
            continue;
        const auto was = one["empty_about"].get<std::string>();
        const auto now = with_part_name(was, old_name, name);
        if (now != was)
            if (const auto ok = edit.set(engine_room_file, at, now); !ok)
                return ok;
    }
    return {};
}

bool only_socket_words_differ(std::string_view before, std::string_view after) {
    auto was = parse_json(before), is = parse_json(after);
    if (!was || !is)
        return false;
    for (auto* const doc : {&*was, &*is})
        if (doc->is_object() && doc->contains("board") && doc->at("board").is_array())
            for (auto& one : doc->at("board"))
                if (one.is_object() && one.contains("empty_about") &&
                    one["empty_about"].is_string())
                    one["empty_about"] = "";
    return *was == *is;
}

} // namespace starspeed::studio
