#include "studio/core/hold_slots.h"

#include "studio/core/json_edit.h"
#include "studio/core/made_files.h"

#include <algorithm>
#include <nlohmann/json.hpp>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

namespace {

constexpr const char* slots_at = "keepsakes/slots";

/// The most entries the game reads.
constexpr std::size_t most_slots = 16;

constexpr const char* columns_at = "columns";

bool is_named(const json& column) {
    return column.is_object() && column.contains("tiers") && !column["tiers"].empty();
}
bool has_picture(const json& column) {
    return column.is_object() && column.contains("cells");
}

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

core::result<part_column> part_column_of(const project& pack, const held_game& game, int item) {
    part_column out;
    const auto text = game.texts->find(engine_room_file);
    if (text == game.texts->end() || !game.data().ship_layout)
        return out;
    const auto room = parse_json(text->second);
    if (!room || !room->is_object() || !room->contains("columns") ||
        !room->at("columns").is_array())
        return out;
    out.room = true;
    out.shows_plain = room->contains("unpictured") && room->contains("rack");
    const auto& parts = game.data().ship_layout->parts;
    out.place = static_cast<std::size_t>((item < 0 ? parts.end() : std::ranges::find(parts, item)) -
                                         parts.begin());
    const auto& columns = room->at("columns");
    out.within = out.place < columns.size();
    if (out.within) {
        out.named = is_named(columns[out.place]);
        out.pictured = has_picture(columns[out.place]);
    }
    const auto makers = makers_of(pack);
    if (!makers)
        return std::unexpected(makers.error());
    for (const auto& one : *makers)
        if (!one.part_columns && !tool_that_writes({one}, engine_room_file, {}).empty())
            out.tool = one.run;
    return out;
}

bool only_room_items_differ(std::string_view before, std::string_view after, bool slots,
                            bool columns, bool sockets) {
    auto was = parse_json(before), is = parse_json(after);
    if (!was || !is)
        return false;
    const json::json_pointer at("/keepsakes/slots"), in("/columns");
    const auto count = [&](const json& doc) {
        return doc.contains(in) && doc.at(in).is_array() ? doc.at(in).size() : 0;
    };
    // (With a column gone the picks name the later ones by other numbers.)
    if (columns && count(*was) > count(*is))
        for (auto* const doc : {&*was, &*is})
            if (doc->contains("picks") && doc->at("picks").is_array())
                for (auto& bay : doc->at("picks"))
                    for (auto& pick : bay)
                        if (pick.is_object())
                            pick.erase("column");
    if (sockets)
        for (auto* const doc : {&*was, &*is})
            if (doc->contains("board") && doc->at("board").is_array())
                for (auto& place : doc->at("board"))
                    if (place.is_object() && place.contains("empty_about") &&
                        place["empty_about"].is_string())
                        place["empty_about"] = "";
    for (auto* const doc : {&*was, &*is}) {
        if (slots && doc->contains(at) && doc->at(at).is_array())
            doc->at(at) = json::array();
        if (columns && doc->contains(in) && doc->at(in).is_array()) {
            json kept = json::array();
            for (const auto& one : doc->at(in))
                if (!one.empty() && (!is_named(one) || has_picture(one)))
                    kept.push_back(one);
            doc->at(in) = std::move(kept);
        }
    }
    return *was == *is;
}

std::string several_of(const std::string& name) {
    const auto ends = [&](std::string_view with) { return name.ends_with(with); };
    if (ends("s") || ends("x") || ends("z") || ends("ch") || ends("sh"))
        return name + "es";
    if (name.size() > 1 && ends("y") &&
        std::string_view("aeiou").find(name[name.size() - 2]) == std::string_view::npos)
        return name.substr(0, name.size() - 1) + "ies";
    return name + "s";
}

core::result<void> add_part_column(data_edit& edit, const part_column& column,
                                   const std::string& name, const std::string& line) {
    core::result<void> ok;
    // (The last parts may have none.)
    for (auto size = edit.value(engine_room_file, columns_at).size(); ok && size < column.place;
         ++size)
        ok = edit.append(engine_room_file, columns_at, json::object());
    if (!ok)
        return ok;
    json made{{"tiers", json::array()}};
    made["tiers"].push_back({{"one", name}, {"many", several_of(name)}});
    if (!line.empty())
        made["about"] = hold_slot_words(name, line);
    return edit.append_alike(engine_room_file, columns_at, made);
}

core::result<void> change_part_column(data_edit& edit, const part_column& column,
                                      const std::string& old_name, const std::string& old_line,
                                      const std::string& name, const std::string& line) {
    const auto at = std::string(columns_at) + "/" + std::to_string(column.place);
    core::result<void> ok;
    const auto change = [&](const std::string& place, const std::string& was,
                            const std::string& now) {
        if (ok && edit.value(engine_room_file, at + place) == was)
            ok = edit.set(engine_room_file, at + place, now);
    };
    change("/tiers/0/one", old_name, name);
    change("/tiers/0/many", several_of(old_name), several_of(name));
    if (!old_line.empty())
        change("/about", hold_slot_words(old_name, old_line), hold_slot_words(name, line));
    return ok;
}

core::result<void> remove_part_column(data_edit& edit, const part_column& column) {
    const auto at = std::string(columns_at) + "/";
    auto ok = edit.remove(engine_room_file, at + std::to_string(column.place));
    const auto picks = edit.value(engine_room_file, "picks");
    for (std::size_t b = 0; ok && b < picks.size(); ++b)
        for (std::size_t p = 0; ok && p < picks[b].size(); ++p) {
            const auto named = picks[b][p].value("column", -1);
            if (const auto place = static_cast<int>(column.place); named >= place)
                ok = edit.set(engine_room_file,
                              "picks/" + std::to_string(b) + "/" + std::to_string(p) + "/column",
                              named == place ? -1 : named - 1);
        }
    // (Those that stood empty before it, so that it had its place.)
    for (auto left = edit.value(engine_room_file, columns_at);
         ok && left.size() > 1 && left.back().empty(); left.erase(left.size() - 1))
        ok = edit.remove(engine_room_file, at + std::to_string(left.size() - 1));
    // (A person's own empty ones stay.)
    if (ok)
        edit.spell_as_before(engine_room_file, columns_at, [](const nlohmann::json& columns) {
            auto out = columns;
            while (!out.empty() && out.back().empty())
                out.erase(out.size() - 1);
            return out;
        });
    return ok;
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

} // namespace starspeed::studio
