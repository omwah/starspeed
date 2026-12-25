#include "games/wide/room/room_base.h"

#include "core/sha256.h"

#include <algorithm>
#include <cstdint>
#include <map>
#include <nlohmann/json.hpp>
#include <set>
#include <span>
#include <vector>

namespace starspeed::games::room {
namespace {

using nlohmann::json;

std::string sha256_of(const std::string& text) {
    return core::sha256_hex(
        std::span(reinterpret_cast<const std::uint8_t*>(text.data()), text.size()));
}

/// `text` with its line ends as LF, so that a fingerprint is the same on every system.
std::string plain(std::string_view text) {
    std::string out(text);
    std::erase(out, '\r');
    return out;
}

json parsed(std::string_view text) {
    json out = json::parse(text, nullptr, false);
    return out.is_object() ? out : json::object();
}

std::string text_of(const json& doc, const char* key) {
    const auto found = doc.find(key);
    return found != doc.end() && found->is_string() ? found->get<std::string>() : std::string();
}

/// The records of a set file's lists that have ids, by name (an entry may share an object's id).
std::map<std::string, json> things_of(const json& doc) {
    std::map<std::string, json> out;
    for (const char* list : {"objects", "actors", "entries"})
        if (const auto found = doc.find(list); found != doc.end() && found->is_array())
            for (const auto& one : *found)
                if (one.is_object())
                    out[(std::string(list) == "entries" ? "the entry " : "") + text_of(one, "id")] = one;
    return out;
}

std::string listed(const std::vector<std::string>& names) {
    std::string out;
    for (std::size_t i = 0; i < names.size(); ++i)
        out += (i == 0 ? "" : i + 1 == names.size() ? " and " : ", ") + names[i];
    return out;
}

/// What differs between two versions, as sentences; empty: nothing that means anything.
std::string differences(const json& was, const json& is) {
    const auto before = things_of(was), after = things_of(is);
    std::vector<std::string> changed, added, gone, own;
    for (const auto& [id, one] : after)
        if (const auto old = before.find(id); old == before.end())
            added.push_back(id);
        else if (old->second != one)
            changed.push_back(id);
    for (const auto& [id, one] : before)
        if (!after.contains(id))
            gone.push_back(id);
    std::set<std::string> keys;
    for (const auto* doc : {&was, &is})
        for (const auto& [key, value] : doc->items())
            keys.insert(key);
    for (const char* key :
         {"objects", "actors", "entries", "made_by", "made_print", "improved_from", "base_print"})
        keys.erase(key);
    for (const auto& key : keys)
        if (was.value(key, json()) != is.value(key, json()))
            own.push_back(key);
    std::string out;
    if (!changed.empty())
        out += " Changed: " + listed(changed) + ".";
    if (!added.empty())
        out += " Added: " + listed(added) + ".";
    if (!gone.empty())
        out += " Taken away: " + listed(gone) + ".";
    if (!own.empty())
        out += " The room's own values that changed: " + listed(own) + ".";
    return out;
}

} // namespace

bool changed_since_made(std::string_view text) {
    const json doc = parsed(text);
    if (!doc.contains("made_by") || !doc.contains("made_print"))
        return false;
    const std::string digits = text_of(doc, "made_print");
    std::string made = plain(text);
    const auto at = made.find("\"" + digits + "\"");
    if (digits.size() != 64 || at == std::string::npos)
        return true;
    // (The fingerprint was worked out with its own digits as zeros.)
    made.replace(at + 1, digits.size(), digits.size(), '0');
    return sha256_of(made) != digits;
}

std::string version_of(std::string_view text) {
    const std::string print = text_of(parsed(text), "made_print");
    return print.empty() ? sha256_of(plain(text)) : print;
}

std::optional<std::string> generated_moved_on(const std::string& path, std::string_view set,
                                              const std::optional<std::string>& base,
                                              std::string_view now) {
    const json mine = parsed(set);
    std::string from = text_of(mine, "improved_from"), origin = text_of(mine, "base_print");
    if (from.empty() && changed_since_made(set)) {
        from = text_of(mine, "made_by");
        origin = text_of(mine, "made_print");
    }
    if (from.empty() || origin.empty() || version_of(now) == origin)
        return std::nullopt;
    std::string what = " The version you started from was not kept, so which objects changed "
                       "cannot be told.";
    if (base && version_of(*base) == origin) {
        what = differences(parsed(*base), parsed(now));
        if (what.empty())
            return std::nullopt;
    }
    return path + " is your own version of what " + from +
           " wrote, and what that makes has changed since." + what +
           " Nothing is merged for you: copy what you want into your file from what is made now, "
           "then say you have looked with the studio's command room.seen_new.";
}

} // namespace starspeed::games::room
