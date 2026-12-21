#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

/// The names from before the word for the games' peoples became "species". They are kept here, and only here, to
/// convert saved games of format version 1 and to refuse mods that still use them.
namespace starspeed::games::old_names {

/// The files of a data mod that have a new name: the old, then the new.
inline constexpr std::array<std::pair<std::string_view, std::string_view>, 2> files{
    {{"dialog/races.json", "dialog/species.json"}, {"dialog/hs_races.json", "dialog/hs_species.json"}}};

/// `name` with the old word, wherever it stands as a word of its own, made the new one ("trace" is left alone).
inline std::string renamed(std::string_view name) {
    constexpr std::string_view old = "race", now = "species";
    const auto letter = [&](std::size_t i) {
        return i < name.size() && std::isalpha(static_cast<unsigned char>(name[i])) != 0;
    };
    std::string out;
    for (std::size_t i = 0; i < name.size();) {
        if (name.compare(i, old.size(), old) == 0 && !(i > 0 && letter(i - 1))) {
            std::size_t end = i + old.size();
            if (end < name.size() && name[end] == 's')
                ++end;
            if (!letter(end)) {
                out += now;
                i = end;
                continue;
            }
        }
        out += name[i++];
    }
    return out;
}

/// What a variable named with the old word is called now (nothing: it is not so named).
inline std::optional<std::string> variable_now(std::string_view name) {
    if (!name.starts_with("race."))
        return std::nullopt;
    return "species." + std::string(name.substr(5));
}

/// The first old name a data mod's conversation graph or list uses (a key, or a string that is a name rather
/// than prose), or nothing.
inline std::string used_in(const nlohmann::json& document) {
    const auto old = [](const std::string& s) {
        return s.find(' ') == std::string::npos && renamed(s) != s;
    };
    if (document.is_string()) {
        const auto& s = document.get_ref<const std::string&>();
        return old(s) ? s : std::string();
    }
    if (document.is_object())
        for (const auto& [key, value] : document.items()) {
            if (key == "_comment" || key == "bin" || key == "pan") // (prose, and the names of the game's files)
                continue;
            // (A condition's or an effect's text is words of the game's, not a name.)
            if ((key == "value" || key == "set") && value.is_string() && document.contains("var"))
                continue;
            if (old(key))
                return key;
            if (auto found = used_in(value); !found.empty())
                return found;
        }
    if (document.is_array())
        for (const auto& value : document)
            if (auto found = used_in(value); !found.empty())
                return found;
    return {};
}

/// Gives a saved game of format version 1 the names of version 2.
inline void convert_version_1_save(nlohmann::json& save) {
    if (!save.is_object())
        return;
    const auto move = [](nlohmann::json& object, const std::string& from, const std::string& to) {
        if (const auto it = object.find(from); it != object.end()) {
            auto value = std::move(*it);
            object.erase(it);
            object[to] = std::move(value);
        }
    };
    if (const auto about = save.find("about"); about != save.end() && about->is_object())
        move(*about, "race_names", "species_names");
    const auto entities = save.find("entities");
    if (entities == save.end() || !entities->is_array())
        return;
    for (auto& entity : *entities) {
        if (!entity.is_object())
            continue;
        if (const auto info = entity.find("star_system_info"); info != entity.end() && info->is_object())
            move(*info, "race", "species");
        if (const auto vars = entity.find("variables"); vars != entity.end() && vars->is_object()) {
            auto out = nlohmann::json::object();
            for (auto& [name, value] : vars->items())
                out[renamed(name)] = std::move(value);
            *vars = std::move(out);
        }
    }
}

} // namespace starspeed::games::old_names
